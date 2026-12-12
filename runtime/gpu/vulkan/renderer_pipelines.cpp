// Translated shaders, the pipelines built from them, and the shader cache that
// rebuilds a previous run's pipelines before the title asks for them.
#include "renderer_state.h"
#include "known_pipelines.h"
#include "shader_build.h"
#include "miss_budget.h"
#include "parallel_pipelines.h"
#include "superseded_records.h"
#include "warmup_progress.h"
#include "../internal.h"
#include "../../diagnostics.h"
#include "../../frame_rate.h"
#include "../../file_commit.h"
#include "../../log.h"
#include "../../platform.h"
#include "../../report.h"
#include "../../said_once.h"
#include "../../title_pulse.h"
#include "pipeline.h"

#include <bit>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#ifdef MW2_ANDROID
#include <sys/resource.h>
#include "../../android/android.h"
#endif

#ifdef MW2_HAVE_VULKAN

namespace vk::renderer::detail
{
    std::mutex g_pipelinesMutex;
    namespace
    {
        std::mutex g_shadersMutex;
        // The run's list of pipelines (g.recorded) is added to by the
        // consumer and written out by the saver thread: a push, and the
        // saver's copy, hold this.
        std::mutex g_recordedMutex;
        // The pixel programs' names a program with the generated parameter
        // has taken the place of (Supersede). Under g_recordedMutex.
        vk::superseded::Names g_superseded;
        // The vertex programs of the records that left with them; the cache
        // is written without them unless a remaining record names one
        // (vk::superseded::Unwritten). Under g_recordedMutex.
        vk::superseded::Names g_supersededVertices;
        // What the cache's file said of the superseded programs
        // (PrewarmFromCache). Under g_recordedMutex.
        vk::superseded::Notes g_supersededNotes;
        bool Superseded(uint64_t pixel)
        {
            std::lock_guard lock(g_recordedMutex);
            return g_superseded.contains(pixel);
        }
        void Supersede(uint64_t pixel, uint64_t by);
        // Set on the threads that build pipelines beside the consumer.
        thread_local bool t_warmupThread = false;
        // How many entries g.pipelines has been given, counted after each is
        // in the map. A draw waiting for a worker (PipelineWhenReady)
        // looks in the map again only when this has moved.
        std::atomic<uint64_t> g_pipelinesPublished{ 0 };
        // The pipelines the workers built because a draw was waiting for them.
        std::atomic<uint64_t> g_pipelinesBuiltForDraws{ 0 };
        // The pipelines a worker is building now (g_pipelinesMutex): the
        // same one can be in the warm-up's queue and asked for by a draw.
        std::unordered_set<PipelineKey, WordsHash> g_building;
        // For whoever watches the consumer from outside (the hang monitor,
        // vk::renderer::StoodForPipelines): the time it has stood still for
        // pipelines so far -- built at the draw, or waited for from a worker
        // -- how many times, and when the one under way began (0: none),
        // in microseconds of the steady clock.
        std::atomic<uint64_t> g_stoodMicroseconds{ 0 }, g_stoodTimes{ 0 };
        std::atomic<int64_t> g_standingSince{ 0 };
        // What the driver has taken for pipelines so far, on whichever
        // thread asked: those it compiled, with the longest, and those it
        // had in its cache (microseconds; the report's cost of a pipeline,
        // which with several threads is their time and not the clock's).
        std::atomic<uint64_t> g_compiled{ 0 }, g_compileMicroseconds{ 0 }, g_compileLongest{ 0 };
        std::atomic<uint64_t> g_cached{ 0 }, g_cachedMicroseconds{ 0 };
        int64_t SteadyMicroseconds()
        {
            return std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count();
        }
        // The consumer standing still for a pipeline, for as long as this lives.
        struct Standing
        {
            const int64_t from = SteadyMicroseconds();
            Standing() { g_standingSince.store(from, std::memory_order_relaxed); }
            ~Standing()
            {
                g_stoodMicroseconds.fetch_add(uint64_t(SteadyMicroseconds() - from), std::memory_order_relaxed);
                g_stoodTimes.fetch_add(1, std::memory_order_relaxed);
                g_standingSince.store(0, std::memory_order_relaxed);
            }
            Standing(const Standing&) = delete;
            Standing& operator=(const Standing&) = delete;
        };

        PipelineKey KeyOf(const Recorded& recorded)
        {
            PipelineKey key;
            key.vertexShader = recorded.vertexShader;
            key.pixelShader = recorded.pixelShader;
            key.colourFormat = recorded.colourFormat;
            key.depthFormat = recorded.depthFormat;
            key.topology = recorded.topology;
            key.blendControl = recorded.blendControl;
            // One colour target, so four bits of the mask: a list recorded
            // before the key was cut to them names the same pipelines.
            key.colourMask = recorded.colourMask & 0xF;
            key.samples = recorded.samples;
            if (vk::pipeline::LegacyMode())
            {
                key.depthControl = recorded.depthControl;
                key.modeCntl = recorded.modeCntl;
            }
            return key;
        }
    }

    // Under g_shadersMutex: draws of the pixel program `program` were seen
    // to read a copy back through the console's curve in `slots`.
    uint32_t AddReadBack(uint64_t program, uint32_t slots)
    {
        uint32_t& known = g.readBackSlots[program];
        known |= slots;
        if (const auto loaded = g.shaders.find(program); loaded != g.shaders.end()) loaded->second.readBack = known;
        return known;
    }

    void NoteReadBack(const Shader& pixel, uint32_t slots)
    {
        const uint64_t program = vk::renderer::ShaderHash(pixel.code.data(), pixel.code.size());
        slots |= pixel.translation.readBack;
        std::lock_guard lock(g_shadersMutex);
        if (const auto known = g.readBackSlots.find(program);
            known != g.readBackSlots.end() && !(slots & ~known->second))
            return;
        const uint32_t all = AddReadBack(program, slots);
        LOGI("renderer: pixel shader %016llX reads a copy back through the console's gamma curve in slots %08X:"
             " built again to undo it there, as %016llX", (unsigned long long)program, all,
             (unsigned long long)bindings::ReadBackProgram(program, all));
    }

    // A shader the title has not drawn with before here: taken from the ones
    // compiled when it was loaded (TakePrepared), or translated and compiled
    // now -- a stall, which is why the load-time path exists. `hash` is the
    // microcode's, or for a pixel program built to undo the console's gamma
    // curve in some slots the name that says which (bindings::ReadBackProgram):
    // from a draw of a program known to read such a copy (Shader::readBack),
    // or from the shader cache, which then tells the program as loaded. A
    // vertex program's is the microcode's, or that of the one built with its
    // depth clamped (bindings::UnclippedProgram). A pixel program's may also
    // be that of the one built with the generated parameter in a temporary
    // (bindings::ParamGenProgram), with or without the alpha test.
    const Shader* ShaderFor(shader::Type type, uint64_t hash, const uint32_t* code, size_t words)
    {
        if (!code || !words) return nullptr;
        auto& last = g.lastShader[type == shader::Type::Pixel][hash % State::kRecentShaders];
        if (last.shader && last.hash == hash) return last.shader;
        {
            const Shader* made = nullptr;
            uint32_t ahead = shader::kNoParamGen;
            {
                std::lock_guard lock(g_shadersMutex);
                auto found = g.shaders.find(hash);
                if (found != g.shaders.end())
                {
                    if (!found->second.module) return nullptr;
                    made = &found->second;
                    std::swap(ahead, found->second.paramGenAhead);
                }
            }
            if (made)
            {
                // Built with the generated parameter by the warm-up for the
                // level's list (ShaderAhead): what the end of this routine
                // does for one it builds, done by its first draw, on the
                // consumer's thread as Supersede has to be.
                if (ahead != shader::kNoParamGen && g.paramGen)
                    Supersede(bindings::ParamGenProgram(hash, ahead), hash);
                last = { hash, made };
                return made;
            }
        }

        static const bool traced = diag::Flag("MW2_TRACE_SHADER_LOADS");
        if (traced)
            LOGI("shader drawn: %s %016llX%s", type == shader::Type::Pixel ? "pixel" : "vertex", (unsigned long long)hash,
                 type == shader::Type::Pixel && Superseded(hash) ? " (superseded by the generated parameter's program)" : "");
        uint32_t readBack = 0, paramGen = shader::kNoParamGen;
        bool untested = false;
        const uint64_t program = vk::renderer::ShaderHash(code, words);
        const bool unclipped = type == shader::Type::Vertex && hash == bindings::UnclippedProgram(program);
        if (type == shader::Type::Pixel)
        {
            // A name of the program with the alpha test, or of the one
            // without it (bindings::UntestedProgram).
            const auto named = [&](uint64_t name) {
                untested = !bindings::ReadBackSlots(name, program, readBack) &&
                           bindings::ReadBackSlots(bindings::UntestedProgram(name), program, readBack);
                return untested || bindings::ReadBackSlots(name, program, readBack);
            };
            bool known = named(hash);
            // Or either of those with the generated parameter in a temporary.
            for (uint32_t reg = 0; reg < 16 && !known; reg++)
                if ((known = named(bindings::ParamGenProgram(hash, reg)))) paramGen = reg;
            // Or of other microcode.
            if (!known) { readBack = 0; untested = false; }
        }
        Shader entry;
        if (readBack || untested || unclipped || paramGen != shader::kNoParamGen || !TakePrepared(hash, entry))
        {
            stutters::Timed timed(stutters::kShaders);
            const auto translateStart = std::chrono::steady_clock::now();
            entry = BuildShader(type, code, words, readBack, untested, unclipped, paramGen);
            const uint64_t took = uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now() - translateStart).count());
            g.translateMicroseconds += took;
            report::Add(report::kShader, took);
            g.shadersBuiltAtDraw++;
        }
        const bool ok = entry.module != VK_NULL_HANDLE;
        if (!ok)
            LOGW("renderer: %s shader %016llX not usable: %s",
                 type == shader::Type::Vertex ? "vertex" : "pixel",
                 (unsigned long long)hash,
                 entry.translation.ok ? "driver refused the module"
                                      : entry.translation.error.c_str());
        if constexpr (diag::kOn)
            if (ok && entry.translation.unwrittenActs)
                LOGI("renderer: %s program %016llX has %u vector kill(s) or predicate push(es) that name no register",
                     type == shader::Type::Vertex ? "vertex" : "pixel", (unsigned long long)hash,
                     entry.translation.unwrittenActs);
        Shader* stored = nullptr;
        {
            std::lock_guard lock(g_shadersMutex);
            stored = &g.shaders.emplace(hash, std::move(entry)).first->second;
            if (readBack) AddReadBack(program, readBack);
            else if (const auto known = g.readBackSlots.find(hash); known != g.readBackSlots.end())
                stored->readBack = known->second;
        }
        // The same microcode without the parameter is drawn by nothing from
        // here on, and its recorded pipelines with it (Supersede). Not with
        // the parameter switched off, whose draws are that program's.
        if (ok && paramGen != shader::kNoParamGen && g.paramGen)
            Supersede(bindings::ParamGenProgram(hash, paramGen), hash);
        return ok ? stored : nullptr;
    }

    VkCompareOp CompareOp(uint32_t function)
    {
        switch (function & 7)
        {
        case 0: return VK_COMPARE_OP_NEVER;
        case 1: return VK_COMPARE_OP_LESS;
        case 2: return VK_COMPARE_OP_EQUAL;
        case 3: return VK_COMPARE_OP_LESS_OR_EQUAL;
        case 4: return VK_COMPARE_OP_GREATER;
        case 5: return VK_COMPARE_OP_NOT_EQUAL;
        case 6: return VK_COMPARE_OP_GREATER_OR_EQUAL;
        default: return VK_COMPARE_OP_ALWAYS;
        }
    }

    // Xenos's stencil operations are Vulkan's, in the same order.
    VkStencilOp StencilOp(uint32_t op)
    {
        constexpr VkStencilOp kOps[8] = {
            VK_STENCIL_OP_KEEP, VK_STENCIL_OP_ZERO, VK_STENCIL_OP_REPLACE,
            VK_STENCIL_OP_INCREMENT_AND_CLAMP, VK_STENCIL_OP_DECREMENT_AND_CLAMP,
            VK_STENCIL_OP_INVERT, VK_STENCIL_OP_INCREMENT_AND_WRAP, VK_STENCIL_OP_DECREMENT_AND_WRAP,
        };
        return kOps[op & 7];
    }

    VkBlendFactor BlendFactor(uint32_t factor)
    {
        switch (factor)
        {
        case 0:  return VK_BLEND_FACTOR_ZERO;
        case 1:  return VK_BLEND_FACTOR_ONE;
        case 4:  return VK_BLEND_FACTOR_SRC_COLOR;
        case 5:  return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
        case 6:  return VK_BLEND_FACTOR_SRC_ALPHA;
        case 7:  return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        case 8:  return VK_BLEND_FACTOR_DST_COLOR;
        case 9:  return VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
        case 10: return VK_BLEND_FACTOR_DST_ALPHA;
        case 11: return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
        case 12: return VK_BLEND_FACTOR_CONSTANT_COLOR;
        case 13: return VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR;
        case 14: return VK_BLEND_FACTOR_CONSTANT_ALPHA;
        case 15: return VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA;
        case 16: return VK_BLEND_FACTOR_SRC_ALPHA_SATURATE;
        default: return VK_BLEND_FACTOR_ONE;
        }
    }

    VkBlendOp BlendOp(uint32_t op)
    {
        switch (op & 7)
        {
        case 1:  return VK_BLEND_OP_SUBTRACT;
        case 2:  return VK_BLEND_OP_MIN;
        case 3:  return VK_BLEND_OP_MAX;
        case 4:  return VK_BLEND_OP_REVERSE_SUBTRACT;
        default: return VK_BLEND_OP_ADD;
        }
    }

    VkPrimitiveTopology TopologyFor(uint32_t primitive)
    {
        switch (primitive)
        {
        case 1:  return VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
        case 2:  return VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
        case 3:  return VK_PRIMITIVE_TOPOLOGY_LINE_STRIP;
        case 4:  return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        case 5:  return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN;
        case 6:  return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
        // A rectangle list is expanded into two triangles a rectangle before the
        // draw, so by here it is an ordinary triangle list.
        case 8:  return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        case 12: return VK_PRIMITIVE_TOPOLOGY_LINE_STRIP;      // line loop
        default: return VK_PRIMITIVE_TOPOLOGY_MAX_ENUM;
        }
    }

    DepthTests DepthTestsFor(uint32_t control)
    {
        const gpu::DepthControl depthControl{ control };
        DepthTests tests;
        tests.depthTest = depthControl.ZEnable();
        tests.depthWrite = depthControl.ZWrite();
        tests.depthCompare = CompareOp(depthControl.ZFunc());
        // The reference and the masks are set on their own. Back faces share
        // the front's operations unless the title gives them their own.
        // MW2_NO_STENCIL_TEST=1 takes the stencil test out of every draw, as
        // MW2_NO_DEPTH_TEST takes the depth test: for telling whether what is
        // missing was drawn and failed it. Diagnostics only.
        static const bool noStencil = diag::Flag("MW2_NO_STENCIL_TEST");
        tests.stencilTest = depthControl.StencilEnable() && !noStencil;
        tests.front = { StencilOp(depthControl.StencilFail()), StencilOp(depthControl.StencilZPass()),
                        StencilOp(depthControl.StencilZFail()), CompareOp(depthControl.StencilFunc()),
                        0, 0, 0 };
        tests.back = tests.front;
        if (depthControl.BackfaceEnable())
            tests.back = { StencilOp(depthControl.StencilFailBack()),
                           StencilOp(depthControl.StencilZPassBack()),
                           StencilOp(depthControl.StencilZFailBack()),
                           CompareOp(depthControl.StencilFuncBack()), 0, 0, 0 };
        return tests;
    }

    void FacesFor(uint32_t modeCntl, VkCullModeFlags& cull, VkFrontFace& front)
    {
        const gpu::ModeCntl mode{ modeCntl };
        // A whole class of geometry missing and nothing else wrong is what a
        // winding read backwards looks like, so it is worth being able to take
        // the culling away in one run.
        static const bool noCull = diag::Flag("MW2_NO_CULL");
        cull = noCull ? 0u
                      : ((mode.CullFront() ? VK_CULL_MODE_FRONT_BIT : 0u) |
                         (mode.CullBack() ? VK_CULL_MODE_BACK_BIT : 0u));
        front = mode.FrontIsClockwise() ? VK_FRONT_FACE_CLOCKWISE : VK_FRONT_FACE_COUNTER_CLOCKWISE;
    }

    PipelineState::PipelineState(const PipelineKey& key)
    {
        // Xenos has no fixed-function vertex input at all: the shader fetches its
        // own attributes out of set 2.
        assembly.topology = VkPrimitiveTopology(key.topology);
        static constexpr VkViewport kDummyViewport{ 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f };
        static constexpr VkRect2D kDummyScissor{ {0, 0}, {1, 1} };
        viewport.viewportCount = 1;
        viewport.scissorCount = 1;
        viewport.pViewports = &kDummyViewport;
        viewport.pScissors = &kDummyScissor;

        raster = vk::shaders::Rasterisation();
        // A bias without a depth attachment means nothing, and a render pass
        // without one is not to be given it.
        raster.depthBiasEnable = (key.depthFormat != VK_FORMAT_UNDEFINED) ? VK_TRUE : VK_FALSE;

        multisample.rasterizationSamples = VkSampleCountFlagBits(std::max(key.samples, 1u));
        // The tests themselves are set per draw (DepthTestsFor); `depth` stays empty.

        if (key.colourFormat != VK_FORMAT_UNDEFINED)
        {
            const gpu::BlendControl blend{ key.blendControl };
            attachment.blendEnable = !blend.IsPassThrough();
            attachment.srcColorBlendFactor = BlendFactor(blend.ColorSource());
            attachment.dstColorBlendFactor = BlendFactor(blend.ColorDestination());
            attachment.colorBlendOp = BlendOp(blend.ColorOp());
            attachment.srcAlphaBlendFactor = BlendFactor(blend.AlphaSource());
            attachment.dstAlphaBlendFactor = BlendFactor(blend.AlphaDestination());
            attachment.alphaBlendOp = BlendOp(blend.AlphaOp());
            // Four bits per target, ARGB on the console and RGBA here.
            const uint32_t mask = key.colourMask & 0xF;
            attachment.colorWriteMask =
                ((mask & 1) ? VK_COLOR_COMPONENT_R_BIT : 0u) |
                ((mask & 2) ? VK_COLOR_COMPONENT_G_BIT : 0u) |
                ((mask & 4) ? VK_COLOR_COMPONENT_B_BIT : 0u) |
                ((mask & 8) ? VK_COLOR_COMPONENT_A_BIT : 0u);
            blending.attachmentCount = 1;
            blending.pAttachments = &attachment;
        }
        else
        {
            blending.attachmentCount = 0;
            blending.pAttachments = nullptr;
        }

        // Without extended dynamic state, culling, winding and the depth and
        // stencil tests are part of the pipeline (and of its key).
        static constexpr VkDynamicState kDynamicLegacy[] = {
            VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_DEPTH_BIAS,
            VK_DYNAMIC_STATE_STENCIL_COMPARE_MASK, VK_DYNAMIC_STATE_STENCIL_WRITE_MASK,
            VK_DYNAMIC_STATE_STENCIL_REFERENCE };

        if (vk::pipeline::LegacyMode())
        {
            dynamic.dynamicStateCount = uint32_t(std::size(kDynamicLegacy));
            dynamic.pDynamicStates = kDynamicLegacy;

            FacesFor(key.modeCntl, raster.cullMode, raster.frontFace);

            if (key.depthFormat != VK_FORMAT_UNDEFINED)
            {
                const DepthTests tests = DepthTestsFor(key.depthControl);
                depth.depthTestEnable = tests.depthTest ? VK_TRUE : VK_FALSE;
                depth.depthWriteEnable = tests.depthWrite ? VK_TRUE : VK_FALSE;
                depth.depthCompareOp = tests.depthCompare;
                depth.stencilTestEnable = tests.stencilTest ? VK_TRUE : VK_FALSE;
                depth.front.failOp = tests.front.failOp;
                depth.front.passOp = tests.front.passOp;
                depth.front.depthFailOp = tests.front.depthFailOp;
                depth.front.compareOp = tests.front.compareOp;
                depth.back.failOp = tests.back.failOp;
                depth.back.passOp = tests.back.passOp;
                depth.back.depthFailOp = tests.back.depthFailOp;
                depth.back.compareOp = tests.back.compareOp;
            }
        }
        else
        {
            dynamic.dynamicStateCount = vk::shaders::kDynamicStateCount;
            dynamic.pDynamicStates = vk::shaders::kDynamicStates;

            // Dynamic rendering: the formats of the targets stand where a render
            // pass would.
            colourFormat = VkFormat(key.colourFormat);
            rendering.colorAttachmentCount = (key.colourFormat != VK_FORMAT_UNDEFINED) ? 1 : 0;
            rendering.pColorAttachmentFormats = (key.colourFormat != VK_FORMAT_UNDEFINED) ? &colourFormat : nullptr;
            rendering.depthAttachmentFormat = VkFormat(key.depthFormat);
            rendering.stencilAttachmentFormat = VkFormat(key.depthFormat);
        }
    }

    // The whole pipeline in one call, both shaders compiled for it: what a
    // device without pipeline libraries gets.
    VkPipeline BuildPipeline(const PipelineKey& key, const Shader& vertex, const Shader& pixel)
    {
        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = vertex.module;
        stages[0].pName = "main";
        stages[1] = stages[0];
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = pixel.module;

        const PipelineState state(key);
        VkGraphicsPipelineCreateInfo info{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
        info.pNext = vk::pipeline::LegacyMode() ? nullptr : &state.rendering;

        // The stage is the consumer's (the hang monitor reads where it is): a
        // worker building beside it says nothing of it. Named by a worker, a
        // frame the consumer stood still in read as "idle" or as whatever
        // stage it reached after, and as a hang in it.
        const auto stage = [](const char* name) { if (!t_warmupThread) gpu::detail::SetCurrentDrawStage(name); };
        stage("Draw_EnsurePipeline_GetRenderPass");
        VkRenderPass renderPass = vk::pipeline::LegacyMode()
            ? GetRenderPass(VkFormat(key.colourFormat), VkFormat(key.depthFormat),
                            VkSampleCountFlagBits(std::max(key.samples, 1u)))
            : VK_NULL_HANDLE;

        if (vk::pipeline::LegacyMode() && !renderPass)
        {
            LOGE("renderer: legacy mode has no renderPass for pipeline %016llX/%016llX (c=%d, d=%d, s=%u)",
                 (unsigned long long)key.vertexShader, (unsigned long long)key.pixelShader,
                 key.colourFormat, key.depthFormat, key.samples);
            return VK_NULL_HANDLE;
        }

        info.renderPass = renderPass;
        info.subpass = 0;
        info.stageCount = 2;
        info.pStages = stages;
        info.pVertexInputState = &state.input;
        info.pInputAssemblyState = &state.assembly;
        info.pViewportState = &state.viewport;
        info.pRasterizationState = &state.raster;
        info.pMultisampleState = &state.multisample;
        info.pDepthStencilState = (key.depthFormat != VK_FORMAT_UNDEFINED) ? &state.depth : nullptr;
        info.pColorBlendState = (key.colourFormat != VK_FORMAT_UNDEFINED) ? &state.blending : nullptr;
        info.pDynamicState = &state.dynamic;
        info.layout = static_cast<VkPipelineLayout>(vk::pipeline::Layout());

        info.flags |= vk::pipeline::CaptureFlags();
        // MW2_PIPELINE_NO_OPT=1 asks the driver not to optimise what it
        // compiles (VK_PIPELINE_CREATE_DISABLE_OPTIMIZATION_BIT): for measuring
        // what that takes off a creation on a driver, and what it costs a frame.
        static const bool unoptimised = env::Flag("MW2_PIPELINE_NO_OPT");
        if (unoptimised) info.flags |= VK_PIPELINE_CREATE_DISABLE_OPTIMIZATION_BIT;

        stage("Draw_EnsurePipeline_vkCreateGraphicsPipelines");
        const auto compileStart = std::chrono::steady_clock::now();
        LOGI("renderer: building pipeline %016llX/%016llX (c=%d, d=%d, topo=%u, s=%u, blend=%08X, mask=%X, depth=%08X, mode=%08X, pass=%p)...",
             (unsigned long long)key.vertexShader, (unsigned long long)key.pixelShader,
             key.colourFormat, key.depthFormat, key.topology, key.samples,
             key.blendControl, key.colourMask, key.depthControl, key.modeCntl,
             (void*)renderPass);

        VkPipeline built = VK_NULL_HANDLE;
        int fromCache = -1;
        const VkResult res = VkResult(vk::pipeline::CreateGraphicsPipeline(&info, &built, &fromCache));
        const uint64_t tookMicroseconds = uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now() - compileStart).count());
        const uint64_t tookMs = tookMicroseconds / 1000;
        stage("idle");
        if (res != VK_SUCCESS)
        {
            LOGE("renderer: vkCreateGraphicsPipelines failed: %d (colour=%d, depth=%d, topo=%u, samples=%u) in %llu ms",
                 res, key.colourFormat, key.depthFormat, key.topology, key.samples, (unsigned long long)tookMs);
            return VK_NULL_HANDLE;
        }
        vk::pipeline::LogShaderStats((void*)built, key.vertexShader, key.pixelShader);
        report::PipelineBuilt(fromCache);
        // Out of the cache where the driver says so, and where it does not
        // say, by the time: a compile is ten times the three milliseconds
        // and more (warmup::kCompiledMs).
        if (fromCache == 1 || (fromCache < 0 && tookMicroseconds < 3000))
        {
            g_cached.fetch_add(1, std::memory_order_relaxed);
            g_cachedMicroseconds.fetch_add(tookMicroseconds, std::memory_order_relaxed);
        }
        else
        {
            g_compiled.fetch_add(1, std::memory_order_relaxed);
            g_compileMicroseconds.fetch_add(tookMicroseconds, std::memory_order_relaxed);
            uint64_t longest = g_compileLongest.load(std::memory_order_relaxed);
            while (tookMicroseconds > longest &&
                   !g_compileLongest.compare_exchange_weak(longest, tookMicroseconds, std::memory_order_relaxed)) {}
        }
        LOGI("renderer: built pipeline %016llX/%016llX in %llu ms%s (handle=%p)",
             (unsigned long long)key.vertexShader, (unsigned long long)key.pixelShader,
             (unsigned long long)tookMs, fromCache == 1 ? ", out of the pipeline cache" : fromCache == 0 ? ", compiled" : "",
             (void*)built);
        return built;
    }

    VkPipeline EnsurePipeline(const PipelineKey& key, const Shader& vertex, const Shader& pixel,
                              bool* made)
    {
        TakeOptimisedPipelines();
        // The last answer is the consumer's alone: the warm-up worker neither
        // reads nor replaces it.
        if (!t_warmupThread && g.lastPipeline && g.lastPipelineSwaps == g.pipelinesOptimised &&
            key == g.lastPipelineKey)
            return g.lastPipeline;
        {
            std::lock_guard lock(g_pipelinesMutex);
            auto found = g.pipelines.find(key);
            if (found != g.pipelines.end())
            {
                if (!t_warmupThread)
                {
                    g.lastPipelineKey = key;
                    g.lastPipeline = found->second;
                    g.lastPipelineSwaps = g.pipelinesOptimised;
                }
                return found->second;
            }
        }
        if (made) *made = true;
        // A draw of the title's asks for something new: its frames have not
        // stopped, however long the driver takes over this (title_pulse.h).
        if (!t_warmupThread) title_pulse::Sign();
        LOGI("renderer: pipeline miss for %016llX/%016llX (c=%d, d=%d, topo=%u, blend=%08X, mask=%X, depth=%08X, mode=%08X)",
             (unsigned long long)key.vertexShader, (unsigned long long)key.pixelShader,
             key.colourFormat, key.depthFormat, key.topology,
             key.blendControl, key.colourMask, key.depthControl, key.modeCntl);

        const auto compileStart = std::chrono::steady_clock::now();
        // A stutter's cost only on the consumer: the worker's compiling holds
        // no frame up.
        std::optional<stutters::Timed> timed;
        std::optional<Standing> standing;
        if (!t_warmupThread)
        {
            timed.emplace(stutters::kPipelines);
            standing.emplace();
        }
        // Linked from the two shaders' libraries, compiled when the title
        // loaded them, in well under a millisecond; or the whole pipeline
        // compiled here, on a device that cannot.
        VkPipeline built = vertex.library && pixel.library ? LinkPipeline(key, vertex, pixel)
                                                           : BuildPipeline(key, vertex, pixel);
        const uint64_t took = uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now() - compileStart).count());
        g.compileMicroseconds += took;
        report::Add(report::kPipeline, took);
        if (!t_warmupThread)
        {
            g.pipelinesAtDraw++;
            g.pipelineAtDrawMicroseconds += took;
        }
        if (!built)
            LOGW("renderer: pipeline for %016llX/%016llX rejected",
                 (unsigned long long)key.vertexShader, (unsigned long long)key.pixelShader);

        {
            std::lock_guard lock(g_pipelinesMutex);
            g.pipelines[key] = built;   // a failure is remembered, so it fails once
        }
        // After the map has it, and the handle is whole before either: a
        // draw that sees the count moved finds a pipeline it can record.
        g_pipelinesPublished.fetch_add(1, std::memory_order_release);
        if (built) NoteUnsaved();
        return built;
    }

    // A program built before any draw is made with it, by a thread of the
    // warm-up's, for a pipeline the level is known to be drawn with
    // (known_pipelines.h): what ShaderFor does for a draw, without the
    // consumer's memory of its last answers, and without telling the program
    // as loaded which slots its draws read back in -- a draw finds that out
    // as it did, and the name it then asks for is here. One with the
    // generated parameter leaves the program without it to be superseded by
    // its first draw (Shader::paramGenAhead). Null where `name` is not one of
    // this microcode's or the program cannot be built.
    const Shader* ShaderAhead(shader::Type type, uint64_t name, const uint32_t* code, size_t words)
    {
        static_assert(vk::known::Variant{}.paramGen == shader::kNoParamGen, "a list's name says the same of the parameter");
        {
            std::lock_guard lock(g_shadersMutex);
            if (const auto found = g.shaders.find(name); found != g.shaders.end())
                return found->second.module ? &found->second : nullptr;
        }
        const vk::known::Variant variant =
            vk::known::VariantOf(type == shader::Type::Pixel, name, vk::renderer::ShaderHash(code, words));
        if (!variant.named) return nullptr;
        // Without the parameter where it is switched off (MW2_NO_PARAM_GEN),
        // whose draws never ask for such a name.
        if (variant.paramGen != shader::kNoParamGen && !g.paramGen) return nullptr;
        // Never the form without the alpha test: no list has its names
        // (VariantOf), and StartKnown uses no list where draws ask for them.
        Shader entry = BuildShader(type, code, words, variant.readBack, false, variant.unclipped, variant.paramGen);
        const auto drop = [&] {
            if (entry.library) vkDestroyPipeline(g.device, entry.library, nullptr);
            if (entry.module) vkDestroyShaderModule(g.device, entry.module, nullptr);
        };
        // The slots a name says are read back in are slots the program
        // samples (TexturesFor): a name that says others is another
        // program's, whose hash is within 32 bits of this one's.
        if (!entry.module || entry.translation.readBack != variant.readBack)
        {
            drop();
            return nullptr;
        }
        std::lock_guard lock(g_shadersMutex);
        const auto [stored, fresh] = g.shaders.try_emplace(name);
        if (!fresh)
        {
            // A draw came to it first.
            drop();
            return stored->second.module ? &stored->second : nullptr;
        }
        stored->second = std::move(entry);
        stored->second.paramGenAhead = variant.paramGen;
        if (!variant.readBack)
            if (const auto slots = g.readBackSlots.find(name); slots != g.readBackSlots.end())
                stored->second.readBack = slots->second;
        return &stored->second;
    }

    // The pipelines the level is known to be drawn with (known_pipelines.h):
    // the programs of the list the title's loader has handed over
    // (vk::renderer::LoadedShader), and which of the list's pipelines the
    // warm-up has been asked for.
    namespace known
    {
        struct Program
        {
            shader::Type type = shader::Type::Vertex;
            // The microcode as the loader handed it over: one copy for all
            // the names the list has for it.
            std::shared_ptr<const std::vector<uint32_t>> code;
            // Not buildable under this name (ShaderAhead): tried once.
            bool refused = false;
        };
        std::mutex g_lock;
        bool g_indexed = false;
        std::span<const vk::known::Pipeline> g_list;
        vk::known::Names g_names;
        // The list's pipelines by each of their two programs' names.
        std::unordered_multimap<uint64_t, uint32_t> g_named;
        std::unordered_map<uint64_t, Program> g_programs;   // by name
        // A pipeline of the list: 0 not yet asked for, kAsked the warm-up has
        // it, kLeftOut drawn only with the sun's shadows on where they
        // cannot come on (g_shadows).
        enum : uint8_t { kAsked = 1, kLeftOut = 2 };
        std::vector<uint8_t> g_asked;
        // Whether the entries drawn only with the sun's shadows on are asked
        // for (State::knownShadows, set by StartKnown).
        bool g_shadows = false;
        // Whether the list is used. Not known before the device is
        // (StartKnown), and not while the renderer is down: the programs
        // handed over then are kept for when it is up.
        enum : int { kWaiting, kOn, kOff };
        std::atomic<int> g_use{ kWaiting };
        std::atomic<uint32_t> g_handed{ 0 }, g_pipelinesAsked{ 0 }, g_built{ 0 }, g_refused{ 0 }, g_leftOut{ 0 };
        // Every program the loader handed over, the list's or not: vertex, pixel.
        std::atomic<uint32_t> g_loaded[2]{};
        // Every time the title made or bound one (LoadsWanted): vertex, pixel.
        std::atomic<uint32_t> g_bound[2]{};
        // Of those the loader handed over, the ones the list has no name for: vertex, pixel.
        std::atomic<uint32_t> g_unnamed[2]{};

        // An entry of the list as the warm-up builds it, with the registers a
        // pipeline of dynamic rendering does not hold left at nought.
        Recorded RecordedOf(const vk::known::Pipeline& pipeline)
        {
            return { pipeline.vertexShader, pipeline.pixelShader, pipeline.colourFormat, pipeline.depthFormat,
                     pipeline.topology, 0, pipeline.blendControl, pipeline.colourMask, 0, pipeline.samples };
        }

        // Under g_lock.
        void Index()
        {
            if (g_indexed) return;
            g_indexed = true;
            g_list = vk::known::List();
            g_names = vk::known::Names(g_list);
            g_asked.assign(g_list.size(), 0);
            for (uint32_t i = 0; i < g_list.size(); i++)
            {
                g_named.emplace(g_list[i].vertexShader, i);
                g_named.emplace(g_list[i].pixelShader, i);
            }
        }

        // A program of the list by its name, built if the loader has handed
        // it over and no draw has come to it; null if it has not, or the
        // name is not the microcode's. A warm-up thread's to call.
        const Shader* Made(uint64_t name)
        {
            Program program;
            {
                std::lock_guard lock(g_lock);
                const auto found = g_programs.find(name);
                if (found == g_programs.end() || found->second.refused) return nullptr;
                program = found->second;
            }
            const Shader* const made = ShaderAhead(program.type, name, program.code->data(), program.code->size());
            if (made)
            {
                g_built.fetch_add(1, std::memory_order_relaxed);
                return made;
            }
            std::lock_guard lock(g_lock);
            g_programs[name].refused = true;
            g_refused.fetch_add(1, std::memory_order_relaxed);
            return nullptr;
        }
    }

    namespace warmup
    {
        struct QueueItem
        {
            Recorded recorded;
            // A draw is standing still for it (WaitForMissedPipeline).
            bool urgent = false;
        };

        std::mutex g_warmupMutex;
        std::condition_variable g_warmupCv;
        // A previous run's pipelines, built when there is time for them.
        std::deque<QueueItem> g_warmupQueue;
        // The pipelines of the level's list the warm-up has been asked for
        // (known::Ask), by their place in the list, built before a previous
        // run's: the level's being loaded, where those are every level's
        // the title ever drew. The lowest first, which is the order the
        // list's first run drew with them: the loader hands the programs
        // over in the order of the level's files, and where its loading
        // screen is too short for the whole list (a K56 builds eight to ten
        // a second), what is left at the first frame is then what play
        // comes to last.
        std::set<uint32_t> g_knownQueue;
        // The pipelines draws are being skipped for (PipelineWhenReady), in
        // the order they were first asked for.
        std::deque<QueueItem> g_demandQueue;
        // Something for the warm-up, of the list's or a previous run's. Under
        // g_warmupMutex.
        bool WarmupWaiting() { return !g_knownQueue.empty() || !g_warmupQueue.empty(); }
        // When the renderer's thread last put a pipeline it stands still for at
        // the front of the demand queue (WaitForMissedPipeline), in
        // microseconds of the steady clock; 0 before the first.
        std::atomic<int64_t> g_lastUrgentUs{ 0 };
        int64_t NowUs()
        {
            return std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count();
        }
        // Within the last 25 ms: a run of waits has the next one asked for sooner.
        bool UrgentRecently()
        {
            const int64_t at = g_lastUrgentUs.load(std::memory_order_relaxed);
            return at && NowUs() - at < 25'000;
        }
        // One thread for the warm-up and CompileThreads for the draws. A
        // thread that has lowered its priority cannot be given it back
        // (platform.h), and a draw is lost every frame its pipeline is not
        // there: the demand queue's threads keep the priority they were made
        // with, on the performance cores.
        std::thread g_warmupThread;
        std::vector<std::thread> g_demandThreads;
        std::atomic<bool> g_warmupRunning{ false };
        std::atomic<bool> g_warmupStopping{ false };
        std::atomic<bool> g_cutsceneActive{ false };
        // When the world was last begun to be drawn after a stretch without
        // it -- a level's first frame -- by the steady clock, in
        // milliseconds; 0 before any (Sprinting).
        std::atomic<int64_t> g_worldSinceMs{ 0 };
        std::atomic<uint32_t> g_sprinted{ 0 };

        std::atomic<uint32_t> g_statQueued{ 0 };
        std::atomic<uint32_t> g_statCompleted{ 0 };
        std::atomic<uint32_t> g_statMisses{ 0 };
        std::atomic<uint32_t> g_statLastCompileMs{ 0 };
        // The compile before the first frame (PrewarmFromCache, with
        // MW2_SHADER_PREWARM_ALL): what the app shows over the black screen.
        std::atomic<uint32_t> g_bootTotal{ 0 };
        std::atomic<uint32_t> g_bootDone{ 0 };
        // What the app's counter shows (warmup_progress.h): every item put on a
        // queue, or built before the first frame, and every one dealt with. The
        // two above are the log's: what was asked for and what a worker compiled.
        progress::WarmupProgress g_progress;
        // When each worker's pipeline under way began (steady_clock
        // nanoseconds, 0: none), for the log's line about a window that has
        // had no frame for a while (vk::renderer::PipelineWork). A slot a
        // worker: the scheduler and at most eight for the draws.
        constexpr uint32_t kBuildSlots = 9;
        std::atomic<int64_t> g_buildingSince[kBuildSlots]{};
        std::atomic<uint32_t> g_buildSlotsTaken{ 0 };

        // Millisecond timestamp (steady_clock epoch) of the last render-thread
        // vkQueueSubmit. The warmup worker reads this to back off when the GPU
        // is busy serving render frames -- preventing the queue-saturation stalls
        // that trigger the device's ANR watchdog (Oppo Athena).
        std::atomic<int64_t> g_lastRenderSubmitMs{ 0 };

        // Records the render thread's submission time. Called from renderer_frame.cpp.
        void NoteRenderSubmit()
        {
            using namespace std::chrono;
            const int64_t ms = duration_cast<milliseconds>(
                steady_clock::now().time_since_epoch()).count();
            g_lastRenderSubmitMs.store(ms, std::memory_order_relaxed);
        }

        // True if the render thread has submitted a frame recently enough that the
        // GPU is likely still busy with rendering work.
        bool RenderActive()
        {
            using namespace std::chrono;
            const int64_t nowMs = duration_cast<milliseconds>(
                steady_clock::now().time_since_epoch()).count();
            const int64_t lastMs = g_lastRenderSubmitMs.load(std::memory_order_relaxed);
            // 150 ms: about 9 frames at 60 FPS. If we haven't heard from the
            // render thread in that window, assume it is idling (cutscene load).
            return (nowMs - lastMs) < 150;
        }

        // Whether the warm-up goes on at a loading screen's pace though the
        // world is drawn: for kSprintMs from a level's first frame, where a
        // list of known pipelines is in use (known_pipelines.h). The list is
        // not always through when play begins. Modern Warfare 3's
        // multiplayer hands a map's programs over fourteen seconds before
        // its first frame; 120 of the list's pipelines are built in them and
        // 170 are left, which the pauses of play (200 ms and half a
        // compile's time after each) spread over the next sixty seconds,
        // well into the match -- where five draws in a minute came to one
        // of them before the warm-up had, and the renderer's thread stood
        // still 32 to 74 ms for each: five of the match's eight longest
        // frames. Black Ops' campaign was through its list 150 s after its
        // first frame, a second before the cutscene ends and play begins (a
        // K56, 4 December 2026). At 10 ms apart the match's are through in
        // under twenty seconds, most of them the countdown's. The same
        // pipelines, built in the same order, one at a time as before; what
        // a level's first two minutes lose is the pause between two
        // compiles, on a thread of lowered priority.
        // MW2_WARMUP_SPRINT=0|1 says otherwise.
        constexpr int64_t kSprintMs = 120000;
        bool Sprinting()
        {
            static const int asked = env::Text("MW2_WARMUP_SPRINT") ? (env::Flag("MW2_WARMUP_SPRINT") ? 1 : 0) : -1;
            if (asked == 0 || (asked < 0 && known::g_use.load(std::memory_order_relaxed) != known::kOn)) return false;
            const int64_t since = g_worldSinceMs.load(std::memory_order_relaxed);
            if (!since) return false;
            using namespace std::chrono;
            const int64_t nowMs = duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
            return nowMs - since < kSprintMs;
        }

        // How many threads compile the pipelines draws are waiting for. The
        // consumer compiles none of them (PipelineWhenReady), so how long a
        // first visit's surfaces stay undrawn is how fast these get through
        // them: one thread took a first Seatown match's 440 pipelines at 25
        // to 35 ms each, eleven seconds and more of them. Where threads are
        // held to cores (a phone), all but one of the performance and efficiency
        // cores, six at most; elsewhere a quarter of the processor's
        // threads, three at most (parallel_pipelines::DefaultThreads); one
        // where the driver takes one creation at a time anyway.
        // MW2_COMPILE_THREADS=<n> says otherwise.
        uint32_t CompileThreads()
        {
            static const uint32_t threads = [] {
                if (const uint64_t asked = env::Number("MW2_COMPILE_THREADS"))
                    return uint32_t(std::min<uint64_t>(asked, 8));
                if (vk::pipeline::OneCreation()) return 1u;
                return vk::parallel_pipelines::DefaultThreads(
                    platform::CoreCount(platform::ThreadAffinityRole::SpareCore), std::thread::hardware_concurrency());
            }();
            return threads;
        }

        // A creation the driver answers out of its cache takes well under
        // this; one it compiles takes ten times it and more.
        constexpr uint32_t kCompiledMs = 3;

        // The warm-up's run since its queue was last empty: how many
        // pipelines, how many of them the driver compiled, how many are
        // being built this moment, and from when. Under g_warmupMutex.
        uint32_t g_run = 0, g_runCompiled = 0, g_runBuilding = 0;
        std::chrono::steady_clock::time_point g_runStart{};

        // One pipeline taken off a queue: built, unless it is built already,
        // another thread is building it (whose publishing it is what a draw
        // waiting for it sees), or its shaders are not both loaded. `warming`:
        // off the warm-up's queue, nothing waits for it; `slot`: the caller's
        // entry of g_buildingSince (kBuildSlots: it has none). What a worker
        // does with each item it takes, and the consumer with the ones it
        // builds while it stands still (HelpWorkers).
        struct Taken
        {
            bool made = false;   // the driver was asked for it and gave it
            uint32_t tookMs = 0;
        };
        Taken BuildTaken(const QueueItem& item, bool warming, uint32_t slot)
        {
            const PipelineKey key = KeyOf(item.recorded);

            // Finished on every way out, however the pipeline came out
            // (warmup_progress.h), and before the caller's pause.
            progress::Settling settling(g_progress);

            // One of a program the generated parameter's has taken the
            // place of since it was queued (Supersede): nothing draws it.
            if (warming && Superseded(item.recorded.pixelShader)) return {};

            {
                std::lock_guard lock(g_pipelinesMutex);
                if (g.pipelines.contains(key) || !g_building.insert(key).second) return {};
            }

            // The shaders where they are, not copies made under the
            // lock: none leaves g.shaders before Shutdown, which stops
            // these threads first, and a copy was the microcode and the
            // translation of both with the consumer waiting.
            const Shader* vertex = nullptr;
            const Shader* pixel = nullptr;
            const auto loaded = [&] {
                std::lock_guard lock(g_shadersMutex);
                auto vIt = g.shaders.find(key.vertexShader);
                auto pIt = g.shaders.find(key.pixelShader);
                if (vIt != g.shaders.end() && vIt->second.module &&
                    pIt != g.shaders.end() && pIt->second.module)
                {
                    vertex = &vIt->second;
                    pixel = &pIt->second;
                }
            };
            loaded();
            // One the level is known to be drawn with, whose programs the
            // title has loaded and no draw has been made with: they are
            // built here, from what its loader handed over.
            if (!vertex && warming && known::Made(key.vertexShader) && known::Made(key.pixelShader)) loaded();
            // Asked for again by the draw on every frame it is skipped:
            // said once per pipeline, and for at most 256 of them.
            static SaidOnce<PipelineKey, WordsHash> s_unloaded(256);
            if (!vertex && !warming && s_unloaded.First(key))
                LOGW("renderer: MW2_ASYNC_PIPELINES: %016llX/%016llX asked for by a draw, its shaders not both "
                     "loaded: not built (said once per pipeline)", (unsigned long long)key.vertexShader,
                     (unsigned long long)key.pixelShader);

            const auto start = std::chrono::steady_clock::now();
            if (slot < kBuildSlots)
                g_buildingSince[slot].store(std::chrono::duration_cast<std::chrono::nanoseconds>(
                    start.time_since_epoch()).count(), std::memory_order_relaxed);
            bool made = false;
            const VkPipeline built = vertex ? EnsurePipeline(key, *vertex, *pixel, &made) : VK_NULL_HANDLE;
            const uint32_t tookMs = uint32_t(std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - start).count());
            if (slot < kBuildSlots) g_buildingSince[slot].store(0, std::memory_order_relaxed);
            {
                std::lock_guard lock(g_pipelinesMutex);
                g_building.erase(key);
            }
            return { built && made, tookMs };
        }

        void Worker(bool demanded)
        {
            t_warmupThread = true;
            const uint32_t slot = g_buildSlotsTaken.fetch_add(1, std::memory_order_relaxed);
            // The warm-up on the little cores, out of the title's way, but at
            // the priority it was made with: it takes the locks the consumer
            // takes at every change of shader or pipeline, and held back with
            // one -- the little cores are busy too, and a lowered thread is
            // the last they run -- it held the consumer for as long. A ring
            // batch of a hundred dwords took up to three seconds that way.
            //
            // The pipelines draws wait for on the performance and the
            // efficiency cores alike. Held to the performance cores, which
            // the title's own threads are held to, two of them compiling a
            // first visit's pipelines left the title a core short where a
            // level cuts to a new view: Modern Warfare 3's Mind the Gap on a
            // Retroid Pocket Flip 2 (three performance cores) ran at 41 to 45
            // frames a second for five seconds there, 66 frames late, and
            // with six threads on all seven cores at 58 to 60, 9 to 12 late,
            // its surfaces 3.6 s in coming for 3.0 (docs/android.md).
            platform::SetThreadAffinity(demanded ? platform::ThreadAffinityRole::SpareCore
                                                 : platform::ThreadAffinityRole::WorkerCore);
            LOGI("warmup: %s worker thread started", demanded ? "demand" : "scheduler");
            // Whether the pipeline in hand came off the warm-up's queue.
            bool warming = false;
            // While the world is not drawn -- a menu, a loading screen -- the
            // draws' threads have nothing to do, and take the warm-up's queue
            // with it: a recorded list the driver's cache has nothing of (a
            // new driver chosen, a cache thrown away, a driver that keeps
            // none) was one thread's work on a little core, and a match
            // started before it was through drew its first seconds with the
            // surfaces coming in one by one, though every pipeline of them
            // was known.
            const auto helps = [demanded] {
                return demanded && g_cutsceneActive.load(std::memory_order_relaxed) && WarmupWaiting();
            };
            while (!g_warmupStopping.load(std::memory_order_relaxed))
            {
                QueueItem item{};
                bool held = false;
                {
                    std::unique_lock lock(g_warmupMutex);
                    if (warming) g_runBuilding--;
                    if (!WarmupWaiting() && g_run && !g_runBuilding)
                    {
                        LOGI("warmup: %u recorded pipelines ready in %lld ms, %u of them compiled by the driver",
                             g_run, (long long)std::chrono::duration_cast<std::chrono::milliseconds>(
                                        std::chrono::steady_clock::now() - g_runStart).count(), g_runCompiled);
                        g_run = g_runCompiled = 0;
                    }
                    g_warmupCv.wait(lock, [&] {
                        return g_warmupStopping.load(std::memory_order_relaxed) ||
                               (demanded ? !g_demandQueue.empty() : WarmupWaiting()) || helps();
                    });

                    if (g_warmupStopping.load(std::memory_order_relaxed))
                        break;

                    // While the renderer's thread is standing still for pipelines
                    // one by one (WaitForMissedPipeline), the next of them is
                    // asked for within a draw or two of the last coming in: a
                    // pipeline a draw was skipped for, taken in that gap, is
                    // another compile's time for each of them. Held for a
                    // moment, the single thread finds the next one asked for
                    // first; with several, another is free for it.
                    if (demanded && CompileThreads() == 1 && !g_demandQueue.empty() &&
                        !g_demandQueue.front().urgent && UrgentRecently())
                    {
                        warming = false;
                        held = true;
                    }
                    else
                    {
                        // A draw's pipeline before any nothing is waiting for,
                        // and of those the level's list's before a previous
                        // run's (g_knownQueue).
                        warming = !demanded || g_demandQueue.empty();
                        if (!warming)
                        {
                            item = g_demandQueue.front();
                            g_demandQueue.pop_front();
                        }
                        else if (!g_knownQueue.empty())
                        {
                            item = { known::RecordedOf(known::g_list[*g_knownQueue.begin()]) };
                            g_knownQueue.erase(g_knownQueue.begin());
                        }
                        else
                        {
                            item = g_warmupQueue.front();
                            g_warmupQueue.pop_front();
                        }
                        if (warming)
                        {
                            if (!g_run && !g_runBuilding) g_runStart = std::chrono::steady_clock::now();
                            g_runBuilding++;
                        }
                    }
                }
                if (held)
                {
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                    continue;
                }

                const Taken taken = BuildTaken(item, warming, slot);
                if (!taken.made) continue;
                const uint32_t tookMs = taken.tookMs;
                g_statCompleted.fetch_add(1, std::memory_order_relaxed);
                g_statLastCompileMs.store(tookMs, std::memory_order_relaxed);

                // No pause after a pipeline a draw is waiting for: its
                // surface is undrawn every frame until it is there. The
                // pauses below pace the ones nothing is waiting for.
                if (!warming)
                {
                    g_pipelinesBuiltForDraws.fetch_add(1, std::memory_order_relaxed);
                    continue;
                }

                // Nor after one the driver had in its cache, which is every
                // one of a level played before: it cost a millisecond and
                // nothing of the GPU's. Paced like a compile, 200 ms apart in
                // play, a multiplayer's 1500 recorded pipelines took five
                // minutes to be there, and the draws that came first each
                // waited for theirs.
                {
                    std::lock_guard lock(g_warmupMutex);
                    g_run++;
                    if (tookMs >= kCompiledMs) g_runCompiled++;
                }
                // Nor on the draws' threads, which are here only while no
                // world is drawn and leave the moment one is.
                if (demanded || tookMs < kCompiledMs) continue;

                // Backpressure: when the render thread is actively submitting
                // frames the GPU command queue is shared and can saturate,
                // causing vkQueueSubmit on the render thread to block for 100-
                // 700 ms -- which trips the OS ANR watchdog on this device.
                //
                // Strategy:
                //  - Cutscene / loading (no render submissions): compile fast,
                //    sleep only 10 ms between pipelines.
                //  - Active gameplay (render submitting within last 150 ms):
                //    sleep at least 200 ms regardless of compile time, to give
                //    the GPU time to drain its render work between compilations.
                //    If the last compilation was especially heavy (>150 ms on
                //    the CPU side -- a sign the GPU was busy too), add an extra
                //    cooldown proportional to that time.
                //  - Default (render not recently active but not in cutscene):
                //    sleep 35 ms.
                int sleepMs;
                if (warmup::g_cutsceneActive.load(std::memory_order_relaxed))
                {
                    sleepMs = 10;
                }
                else if (RenderActive())
                {
                    // Base 200 ms + half the compile time so a 500 ms compile
                    // gives 450 ms of recovery rather than hammering immediately;
                    // a loading screen's pause in a level's first seconds
                    // (Sprinting).
                    if (Sprinting())
                    {
                        sleepMs = 10;
                        g_sprinted.fetch_add(1, std::memory_order_relaxed);
                    }
                    else sleepMs = 200 + int(tookMs / 2);
                }
                else
                {
#ifdef MW2_ANDROID
                    // On mobile SoCs, allow 120 ms thermal dissipation between cold compilations
                    // to prevent aggressive OS thermal throttling (e.g. MediaTek/Realme horae at 44C+).
                    sleepMs = 120;
#else
                    sleepMs = 35;
#endif
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(sleepMs));
            }
            LOGI("warmup: %s worker thread exiting", demanded ? "demand" : "scheduler");
        }
    }

    // The recorded pipelines and the driver's cache, written from a thread
    // of their own while something in them is new. They were written by
    // whoever made the twenty-fifth new pipeline -- the consumer, in the
    // middle of a frame, a megabyte of shaders and several of cache to the
    // phone's storage -- and otherwise only at a clean end, which a game
    // swiped away or killed by the system for its memory never reaches: now
    // a run that ends any way has lost kSaveEvery of what it compiled at most.
    namespace saver
    {
        constexpr auto kSaveEvery = std::chrono::seconds(10);
        std::mutex g_lock;
        std::condition_variable g_wake;
        std::thread g_thread;
        bool g_stopping = false;
        std::atomic<bool> g_started{ false };
        std::atomic<bool> g_unsaved{ false };
        // One writer of the two files at a time: the thread, or whoever
        // says the game is going away (SaveCaches).
        std::mutex g_writing;

        // `whole`: the list is written whether or not it has changed (the
        // run's end). The driver's cache is asked every time: it knows
        // itself whether it has grown, and what was found in its closed
        // files is counted there whatever was built.
        void Save(bool whole = false)
        {
            std::lock_guard writing(g_writing);
            if (!g.ready && !whole) return;
            if (g_unsaved.exchange(false, std::memory_order_acq_rel) || whole) WriteShaderCache();
            vk::pipeline::SaveCache();
        }

        void Work()
        {
            // At the priority it was made with: it holds the shaders' and
            // the list's locks while it copies them, and a thread held back
            // with one of those is the consumer held back.
            platform::SetThreadName("cache saver");
            std::unique_lock lock(g_lock);
            while (!g_wake.wait_for(lock, kSaveEvery, [] { return g_stopping; }))
            {
                lock.unlock();
                Save();
                lock.lock();
            }
        }

        void Stop()
        {
            {
                std::lock_guard lock(g_lock);
                g_stopping = true;
            }
            g_wake.notify_all();
            if (g_thread.joinable()) g_thread.join();
            std::lock_guard lock(g_lock);
            g_stopping = false;
            g_started.store(false, std::memory_order_release);
        }
    }

    void NoteUnsaved()
    {
        saver::g_unsaved.store(true, std::memory_order_release);
        if (saver::g_started.load(std::memory_order_acquire)) return;
        std::lock_guard lock(saver::g_lock);
        if (saver::g_started.exchange(true, std::memory_order_acq_rel)) return;
        saver::g_thread = std::thread(saver::Work);
    }

    void RecordPipeline(const Recorded& recorded)
    {
        {
            std::lock_guard lock(g_recordedMutex);
            g.recorded.push_back(recorded);
        }
        NoteUnsaved();
    }

    void StartWarmupScheduler()
    {
        std::lock_guard lock(warmup::g_warmupMutex);
        if (warmup::g_warmupRunning.load()) return;
        warmup::g_warmupStopping.store(false);
        warmup::g_warmupRunning.store(true);
        warmup::g_warmupThread = std::thread(warmup::Worker, false);
        if (!AsyncPipelines()) return;
        const uint32_t threads = warmup::CompileThreads();
        for (uint32_t i = 0; i < threads; i++) warmup::g_demandThreads.emplace_back(warmup::Worker, true);
        LOGI("warmup: %u thread%s for the pipelines draws wait for", threads, threads == 1 ? "" : "s");
    }

    namespace known
    {
        // Under g_lock, and only while the list is in use (kOn): the
        // pipelines of the list that name `name`, or all of it (`name` 0),
        // go to the warm-up where both of their programs have been handed
        // over and it has not been asked for them, by their place in the
        // list (warmup::g_knownQueue). An entry drawn only with the sun's
        // shadows on is left out where they cannot come on (g_shadows), once.
        // Asked under the lock, so that a renderer going down (StopKnown) has
        // either been asked before it stops the warm-up's threads or is not
        // asked at all.
        void Ask(uint64_t name)
        {
            std::vector<uint32_t> ready;
            const auto consider = [&](uint32_t index) {
                const vk::known::Pipeline& pipeline = g_list[index];
                if (g_asked[index] || !g_programs.contains(pipeline.vertexShader) ||
                    !g_programs.contains(pipeline.pixelShader))
                    return;
                if ((pipeline.flags & vk::known::kShadowsOnly) && !g_shadows)
                {
                    g_asked[index] = kLeftOut;
                    g_leftOut.fetch_add(1, std::memory_order_relaxed);
                    return;
                }
                g_asked[index] = kAsked;
                ready.push_back(index);
            };
            if (name)
                for (auto [at, end] = g_named.equal_range(name); at != end; ++at) consider(at->second);
            else
                for (uint32_t index = 0; index < g_list.size(); index++) consider(index);
            if (ready.empty()) return;
            {
                std::lock_guard lock(warmup::g_warmupMutex);
                for (const uint32_t index : ready)
                {
                    warmup::g_progress.Expect();
                    warmup::g_knownQueue.insert(index);
                    warmup::g_statQueued.fetch_add(1, std::memory_order_relaxed);
                }
            }
            g_pipelinesAsked.fetch_add(uint32_t(ready.size()), std::memory_order_relaxed);
            StartWarmupScheduler();
            warmup::g_warmupCv.notify_all();
        }
    }

    void StartKnown()
    {
        std::lock_guard lock(known::g_lock);
        known::Index();
        // A list holds the formats of the device its runs were made on: one
        // made with another depth format names pipelines no draw here asks
        // for. And its names are of the programs as they are built with the
        // alpha test: a run that draws with the ones built without it
        // (MW2_UNTESTED_PROGRAMS) asks for other names.
        uint32_t fitting = 0;
        for (const vk::known::Pipeline& pipeline : known::g_list)
            fitting += !pipeline.depthFormat || pipeline.depthFormat == uint32_t(g.depthFormat);
        const bool whole = !vk::pipeline::LegacyMode() && !vk::pipeline::PipelineLibraries();
        const bool on = g.knownPipelines && fitting == known::g_list.size() && fitting && whole && !g.untestedPrograms;
        known::g_use.store(on ? known::kOn : known::kOff, std::memory_order_release);
        const char* const asked = env::Text("MW2_KNOWN_PIPELINES");
        if (!on)
        {
            // Said where the title has a list, or the switch asks for one:
            // why this run compiles every pipeline at its first draw, as
            // before.
            if (!known::g_list.empty() || (asked && g.knownPipelines))
                LOGI("renderer: the level's known pipelines are not compiled ahead: %s",
                     known::g_list.empty() ? "this title has no list of them"
                     : !AsyncPipelines() ? "pipelines are not compiled by the workers here (MW2_ASYNC_PIPELINES)"
                     : !g.knownPipelines && asked ? "MW2_KNOWN_PIPELINES=0"
                     : !g.knownPipelines ? "the lists are measured on a Mali of one or two shader cores and on Adrenos"
                                           " under Turnip, and this device is neither; MW2_KNOWN_PIPELINES=1 to try it"
                     : !whole ? "the device links pipelines from libraries, or has no dynamic rendering"
                     : g.untestedPrograms ? "the run draws with the programs built without the alpha test"
                                            " (MW2_UNTESTED_PROGRAMS), which the list does not name"
                     : "the list is of a device with another depth format");
            known::g_programs.clear();
            return;
        }
        uint32_t shadowsOnly = 0;
        for (const vk::known::Pipeline& pipeline : known::g_list)
            shadowsOnly += (pipeline.flags & vk::known::kShadowsOnly) != 0;
        known::g_shadows = g.knownShadows;
        LOGI("renderer: the %zu pipelines this title's levels are known to be drawn with are compiled as its"
             " loader hands over their programs, %zu programs so far (%s); %u of them were drawn only with the"
             " sun's shadows on and are %s", known::g_list.size(), known::g_programs.size(),
             asked                  ? "MW2_KNOWN_PIPELINES"
             : vk::pipeline::Turnip() ? "an Adreno under Turnip"
                                      : "a Mali of one or two shader cores",
             shadowsOnly,
             g.knownShadows ? "compiled with the others"
                            : "left out: the shadows cannot come on here (MW2_SHADOWS=0, or unset on a Mali of one or two"
                              " shader cores)");
        known::Ask(0);
    }

    void StopKnown()
    {
        std::lock_guard lock(known::g_lock);
        if (known::g_use.load(std::memory_order_relaxed) != known::kOn) return;
        // Nothing more is asked of the warm-up, whose threads the caller
        // stops next; a renderer started again asks for the list afresh, and
        // what it was asked for and had not begun is finished unbuilt, so
        // that the counter's total and its done count stay of one mind.
        known::g_use.store(known::kWaiting, std::memory_order_release);
        std::fill(known::g_asked.begin(), known::g_asked.end(), uint8_t(0));
        std::lock_guard queue(warmup::g_warmupMutex);
        warmup::g_progress.Finish(uint32_t(warmup::g_knownQueue.size()));
        warmup::g_knownQueue.clear();
    }

    void ReportKnown()
    {
        std::lock_guard lock(known::g_lock);
        const uint32_t sprinted = warmup::g_sprinted.load();
        // Where no list is in use the run's start has said why (StartKnown).
        const bool used = known::g_use.load(std::memory_order_relaxed) != known::kOff && !known::g_list.empty();
        if (used || sprinted)
            LOGI("renderer: MW2_WARMUP_SPRINT: %u of the warm-up's pipelines were followed by a loading screen's"
                 " pause while the world was drawn, in a level's first %lld s",
                 sprinted, (long long)(warmup::kSprintMs / 1000));
        if (!used) return;
        uint32_t there = 0;
        {
            std::lock_guard pipelines(g_pipelinesMutex);
            for (const vk::known::Pipeline& pipeline : known::g_list)
            {
                PipelineKey key;
                key.vertexShader = pipeline.vertexShader;
                key.pixelShader = pipeline.pixelShader;
                key.colourFormat = pipeline.colourFormat;
                key.depthFormat = pipeline.depthFormat;
                key.topology = pipeline.topology;
                key.blendControl = pipeline.blendControl;
                key.colourMask = pipeline.colourMask & 0xF;
                key.samples = pipeline.samples;
                const auto found = g.pipelines.find(key);
                there += found != g.pipelines.end() && found->second;
            }
        }
        LOGI("renderer: MW2_KNOWN_PIPELINES: %zu pipelines in the list, %u of them built by the run's end; the"
             " title made or bound %u vertex and %u pixel programs, its loader handed over %u and %u that were"
             " not the last one's bytes again, %u names of the list's among them and %u vertex and %u pixel"
             " programs it has no name for;"
             " %u pipelines were asked of the warm-up before a draw asked, %u left out as drawn only with the"
             " sun's shadows on, %u programs were there or built for them and %u were not buildable under the name",
             known::g_list.size(), there, known::g_bound[0].load(), known::g_bound[1].load(),
             known::g_loaded[0].load(), known::g_loaded[1].load(),
             known::g_handed.load(), known::g_unnamed[0].load(), known::g_unnamed[1].load(),
             known::g_pipelinesAsked.load(), known::g_leftOut.load(), known::g_built.load(), known::g_refused.load());
    }

    // A pipeline for the threads that build the ones draws wait for. `ahead`
    // where the look-ahead is on (State::lookAhead), for one it names or a
    // draw misses: behind the ones asked for so before it, which is the order
    // the frame comes to them in, and before any nothing was said of. Without
    // it, last, as before. The consumer's to call.
    static void AskWorkers(const Recorded& recorded, bool ahead)
    {
        {
            std::lock_guard lock(warmup::g_warmupMutex);
            warmup::g_progress.Expect();
            std::deque<warmup::QueueItem>& queue = warmup::g_demandQueue;
            if (!ahead) queue.push_back({ recorded });
            else
                queue.insert(std::find_if(queue.begin(), queue.end(),
                                          [](const warmup::QueueItem& item) { return !item.urgent; }),
                             { recorded, true });
            warmup::g_statQueued.fetch_add(1, std::memory_order_relaxed);
        }
        StartWarmupScheduler();
        warmup::g_warmupCv.notify_all();
    }

    namespace
    {
        // The pixel program `by`, built with the generated parameter, takes
        // the place of `pixel`, the same microcode without it
        // (bindings::ParamGenProgram of `by`, which undoes itself): a title
        // asks for the parameter with the program, so the pipelines a run
        // from before the parameter recorded under `pixel` are drawn by
        // nothing from here on. They leave the list, so the next start does
        // not build them; the warm-up passes by the ones it has not reached
        // (BuildTaken); and each is asked of it under the name that took its
        // place, the same states, which the title is about to draw. Recorded
        // again only when a draw asks for them (PipelineWhenReady). Nothing
        // is read out of the cache for this: a title that never asks builds
        // no such program and loses no record (superseded_records.h). On the
        // consumer's thread, as ShaderFor is.
        void Supersede(uint64_t pixel, uint64_t by)
        {
            std::vector<Recorded> dropped;
            {
                std::lock_guard lock(g_recordedMutex);
                vk::superseded::Supersede(g_superseded, g.recorded, pixel, dropped);
                vk::superseded::NoteVertices(g_supersededVertices, dropped);
            }
            if (dropped.empty()) return;
            // A draw that did ask for one of them again would record it again.
            for (const Recorded& record : dropped) g.awaited.recorded.erase(KeyOf(record));
            NoteUnsaved();
            {
                std::lock_guard lock(warmup::g_warmupMutex);
                for (const Recorded& record : dropped)
                {
                    warmup::g_progress.Expect();
                    warmup::g_warmupQueue.push_back({ vk::superseded::Renamed(record, by) });
                    warmup::g_statQueued.fetch_add(1, std::memory_order_relaxed);
                }
            }
            StartWarmupScheduler();
            warmup::g_warmupCv.notify_all();
            LOGI("renderer: pixel program %016llX is drawn with the generated parameter: %zu recorded pipeline%s of it"
                 " without leave%s the list and %s asked of the warm-up as %016llX",
                 (unsigned long long)pixel, dropped.size(), dropped.size() == 1 ? "" : "s",
                 dropped.size() == 1 ? "s" : "", dropped.size() == 1 ? "is" : "are", (unsigned long long)by);
        }
    }

    // MW2_ASYNC_PIPELINES: the pipeline for a draw if it is built, and
    // otherwise null with `compiling` set, once the workers have been asked
    // for it. Null without it is a pipeline the driver refused. The
    // consumer never builds one itself: it did once a draw had been skipped
    // for twenty frames, one a frame, and a first visit's hundreds were then
    // 25 to 35 ms of every frame for as long as they lasted, behind the
    // worker compiling the same ones -- 193 of an AYN Thor's 201 logged
    // stutters in a multiplayer match, back to back. The surfaces stayed
    // undrawn for as long either way; how soon they come is the workers'
    // number (CompileThreads). The consumer's alone, and on its path for
    // every draw: a run of draws with a built pipeline stops at the first
    // comparison, a run waiting for one at the second, and only a change of
    // pipeline takes the lock.
    VkPipeline PipelineWhenReady(const PipelineKey& key, uint32_t depthControl, uint32_t modeCntl,
                                 bool mayWait, bool& compiling)
    {
        compiling = false;
        TakeOptimisedPipelines();
        if (g.lastPipeline && g.lastPipelineSwaps == g.pipelinesOptimised && key == g.lastPipelineKey)
            return g.lastPipeline;
        State::RecentPipeline& recent = g.recentPipelines[
            ((key.vertexShader ^ std::rotl(key.pixelShader, 21) ^ key.blendControl ^ (uint64_t(key.colourMask) << 32) ^
              (uint64_t(key.topology) << 40) ^ (uint64_t(key.colourFormat) << 44) ^ (uint64_t(key.samples) << 52)) *
             0x9E3779B97F4A7C15ull) >> 54];
        static_assert(State::kRecentPipelines == 1u << 10, "the place is the hash's top ten bits");
        if (recent.pipeline && recent.swaps == g.pipelinesOptimised && recent.key == key)
        {
            g.lastPipelineKey = key;
            g.lastPipeline = recent.pipeline;
            g.lastPipelineSwaps = g.pipelinesOptimised;
            return recent.pipeline;
        }

        State::Awaited& awaited = g.awaited;
        // Read before the map is: a pipeline published after this is either
        // found below or moves the count past what is remembered here.
        const uint64_t published = g_pipelinesPublished.load(std::memory_order_acquire);
        if (!awaited.lastValid || awaited.lastPublished != published || key != awaited.lastKey)
        {
            VkPipeline ready = VK_NULL_HANDLE;
            bool there = false;
            {
                std::lock_guard lock(g_pipelinesMutex);
                if (awaited.settledAt != published)
                {
                    // Something was published: the waits that ended with it.
                    awaited.settledAt = published;
                    for (auto waiting = awaited.since.begin(); waiting != awaited.since.end();)
                    {
                        if (!g.pipelines.contains(waiting->first)) { ++waiting; continue; }
                        g.longestPipelineWait = std::max(g.longestPipelineWait, g.frames - waiting->second);
                        waiting = awaited.since.erase(waiting);
                    }
                }
                const auto found = g.pipelines.find(key);
                if (found != g.pipelines.end())
                {
                    ready = found->second;
                    there = true;
                }
            }
            const Recorded recorded{ key.vertexShader, key.pixelShader, key.colourFormat, key.depthFormat,
                                     key.topology, depthControl, key.blendControl, key.colourMask,
                                     modeCntl, key.samples };
            const auto record = [&] {
                if (!ShaderCachePath()) return;
                // Once in the cache each, the ones a previous run left
                // there and the worker has not reached included.
                if (!awaited.recordedSeeded)
                {
                    awaited.recordedSeeded = true;
                    for (const Recorded& known : g.recorded) awaited.recorded.insert(KeyOf(known));
                }
                if (awaited.recorded.insert(key).second) RecordPipeline(recorded);
            };
            // One the look-ahead asked for before any draw did (AskAhead): a
            // draw is made with it now, so it is in the next run's list too.
            const bool foreseen = !g.ahead.unrecorded.empty() && g.ahead.unrecorded.erase(key);
            if (foreseen)
            {
                g.ahead.used++;
                record();
            }
            if (there)
            {
                g.lastPipelineKey = key;
                g.lastPipeline = ready;
                g.lastPipelineSwaps = g.pipelinesOptimised;
                recent = { key, ready, g.pipelinesOptimised };
                return ready;
            }
            const bool first = awaited.since.emplace(key, g.frames).second;
            // Asked of the workers once: one the look-ahead asked for is with them.
            if (first && !foreseen)
            {
                record();
                AskWorkers(recorded, g.lookAhead);
            }
            awaited.lastKey = key;
            awaited.lastPublished = published;
            awaited.lastValid = true;
        }
        // Not skipped at once: an object already on screen that changes
        // its shaders (the held weapon as its lighting changes) is gone for
        // the frames its new pipeline compiles in, and a frame late is seen
        // far less than a weapon that blinks. One that can be drawn as it
        // was the frame before (State::drawn) is, without a wait.
        VkPipeline built = VK_NULL_HANDLE;
        if (mayWait && WaitForPipeline(key, built))
        {
            g.lastPipelineKey = key;
            g.lastPipeline = built;
            g.lastPipelineSwaps = g.pipelinesOptimised;
            recent = { key, built, g.pipelinesOptimised };
            return built;
        }
        compiling = true;
        return VK_NULL_HANDLE;
    }

    namespace
    {
        // MW2_TRACE_LOOKAHEAD=1: each pipeline the look-ahead names, each one a
        // draw misses that it had not named, and at the run's end those it
        // named that no draw asked for: for laying its naming beside the
        // draws' (vk::renderer::Foresee against DrawInSlot).
        bool TracedAhead()
        {
            static const bool traced = env::Flag("MW2_TRACE_LOOKAHEAD");
            return traced;
        }
        void SayAhead(const char* what, const PipelineKey& key)
        {
            LOGI("look-ahead: %s %016llX/%016llX c=%u d=%u topo=%u s=%u blend=%08X mask=%X (frame %llu)", what,
                 (unsigned long long)key.vertexShader, (unsigned long long)key.pixelShader, key.colourFormat,
                 key.depthFormat, key.topology, key.samples, key.blendControl, key.colourMask,
                 (unsigned long long)g.frames);
        }
    }

    void AskAhead(const PipelineKey& key, uint32_t depthControl, uint32_t modeCntl)
    {
        // One a draw has asked for is with the workers; one built is built.
        if (g.awaited.since.contains(key)) return;
        {
            std::lock_guard lock(g_pipelinesMutex);
            if (g.pipelines.contains(key)) return;
        }
        g.ahead.unrecorded.insert(key);
        g.ahead.asked++;
        AskWorkers({ key.vertexShader, key.pixelShader, key.colourFormat, key.depthFormat, key.topology,
                     depthControl, key.blendControl, key.colourMask, modeCntl, key.samples }, true);
        if (TracedAhead()) SayAhead("named:", key);
    }

    void TraceUnforeseen(const PipelineKey& key, bool variant)
    {
        if (!TracedAhead()) return;
        SayAhead(!gpu::detail::LookAheadReadHere() ? "not named:"
                 : variant ? "not named where a reading had passed, its pixel program made since for the copies"
                             " it reads back:"
                           : "not named where a reading had passed:", key);
        for (const PipelineKey& named : g.ahead.unrecorded)
            if (named.vertexShader == key.vertexShader)
                SayAhead("  named for its vertex shader and not drawn with:", named);
    }

    // MW2_PIPELINE_WAIT_MS=<n>: how long the consumer may stand still for
    // pipelines the workers are compiling; 0 never waits. Unless said, two
    // display periods and no more than 32 ms: 32 ms at 60 Hz, 16.7 at 120. A
    // wait that ends with nothing is that many blanks lost for no pipeline, and
    // on a Turnip phone, which builds whole pipelines (a median of 66 ms in
    // Black Ops's Operation 40 on an AYN Thor), a 32 ms wait met the pipeline
    // in 16 of 37 tries and was four blanks at 120 Hz each time.
    uint64_t PipelineWaitMicroseconds()
    {
        static const bool asked = env::Text("MW2_PIPELINE_WAIT_MS") != nullptr;
        static const uint64_t said = env::Number("MW2_PIPELINE_WAIT_MS", 32) * 1000;
        if (asked) return said;
        const double hz = frame_rate::DisplayHz();
        return hz > 0 ? std::min<uint64_t>(32000, uint64_t(2e6 / hz)) : 32000;
    }

    // Stands still until the workers have built `key`, for as long as the
    // allowance holds, and says whether they did (`built` is then the
    // pipeline, null for one the driver refused).
    //
    // Two things keep a first visit as it was. No wait is begun while more
    // pipelines are awaited than there are threads compiling them: a wait
    // then ends with nothing, and of a first visit's hundreds that was two
    // in three. And the allowance: PipelineWaitMicroseconds at most, coming
    // back a millisecond a frame and drawn on only when half of it is
    // there. So a pipeline or two alone, as in play, are waited for and
    // their draws made in their own frame, and a crowd is skipped as before.
    bool WaitForPipeline(const PipelineKey& key, VkPipeline& built)
    {
        State::PipelineWait& wait = g.pipelineWait;
        const uint64_t most = PipelineWaitMicroseconds();
        wait.left = wait.begun ? std::min(most, wait.left + (g.frames - wait.frame) * 1000) : most;
        wait.begun = true;
        wait.frame = g.frames;
        if (!most || wait.left < most / 2 || g.awaited.since.size() > warmup::CompileThreads()) return false;

        stutters::Timed timed(stutters::kPipelines);
        Standing standing;
        const auto from = std::chrono::steady_clock::now();
        const auto until = from + std::chrono::microseconds(wait.left);
        uint64_t seen = g_pipelinesPublished.load(std::memory_order_acquire);
        bool found = false;
        while (!found && std::chrono::steady_clock::now() < until)
        {
            std::this_thread::sleep_for(std::chrono::microseconds(250));
            const uint64_t published = g_pipelinesPublished.load(std::memory_order_acquire);
            if (published == seen) continue;
            seen = published;
            std::lock_guard lock(g_pipelinesMutex);
            const auto entry = g.pipelines.find(key);
            if (entry == g.pipelines.end()) continue;
            built = entry->second;
            found = true;
        }
        const uint64_t took = uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now() - from).count());
        wait.left -= std::min(wait.left, took);
        report::Add(report::kPipeline, took);
        g.pipelineWaits++;
        g.pipelineWaitsMet += found;
        g.pipelineWaitMicroseconds += took;
        return found;
    }

    // The consumer builds pipelines too while it stands still for one
    // (State::missHelp: where the look-ahead has put the frame's pipelines on
    // the queue in its order and the driver is given several creations at
    // once). It stands on one of the fastest cores and does nothing with it
    // meanwhile; on a chip with two of them that is half of what compiles
    // fast. In two cases and no other, since a build cannot be left: it goes
    // on for its whole time after the pipeline waited for has come.
    //   - The one it waits for, where nobody has begun it (every worker is at
    //     another): built here, at once (WaitForMissedPipeline).
    //   - The next one on the queue while the wait is young (HelpWindow): the
    //     one waited for has only just been begun by a worker, and this one
    //     will be done about when it is. A simulated 130 ms compile on six
    //     threads showed why not later: a wait that began a build 40 ms in
    //     ended 40 ms after its pipeline was there, every time.
    static void BuiltByConsumer(const warmup::QueueItem& item)
    {
        // As a worker builds it: the draw that uses it finds it built, as it
        // finds a worker's, and counts and records it then.
        t_warmupThread = true;
        const warmup::Taken taken = warmup::BuildTaken(item, false, warmup::kBuildSlots);
        t_warmupThread = false;
        if (!taken.made) return;
        warmup::g_statCompleted.fetch_add(1, std::memory_order_relaxed);
        g_pipelinesBuiltForDraws.fetch_add(1, std::memory_order_relaxed);
        g.ahead.helped++;
    }

    static bool HelpWorkers()
    {
        warmup::QueueItem item{};
        {
            std::lock_guard lock(warmup::g_warmupMutex);
            std::deque<warmup::QueueItem>& queue = warmup::g_demandQueue;
            if (queue.empty() || !queue.front().urgent) return false;
            item = queue.front();
            queue.pop_front();
        }
        BuiltByConsumer(item);
        return true;
    }

    // How young a wait is for the consumer to begin a build of its own in it:
    // an eighth of what the last compile took, 2 to 40 ms.
    static std::chrono::microseconds HelpWindow()
    {
        const uint32_t last = warmup::g_statLastCompileMs.load(std::memory_order_relaxed);
        return std::chrono::microseconds(std::clamp<uint32_t>(last * 125, 2000, 40000));
    }

    // A pipeline a draw is stood still for past its frame's share of skips
    // (miss_budget.h): put at the front of the demand queue, so that the
    // workers build it before the ones draws were skipped for, and waited for
    // as WaitForPipeline waits, without its allowance. One the workers have
    // not built in miss_budget::kWaitMilliseconds is given up on: its shaders
    // may not be loaded, and a draw waiting for it would wait for ever.
    bool WaitForMissedPipeline(const PipelineKey& key, uint32_t depthControl, uint32_t modeCntl, VkPipeline& built)
    {
        if (g.missGivenUp.contains(key)) return false;
        const Recorded recorded{ key.vertexShader, key.pixelShader, key.colourFormat, key.depthFormat,
                                 key.topology, depthControl, key.blendControl, key.colourMask,
                                 modeCntl, key.samples };
        // Nobody has begun it: the consumer's to build (BuiltByConsumer has
        // why). Otherwise at the front of the workers' queue.
        bool mine = false;
        if (g.missHelp)
        {
            std::lock_guard lock(g_pipelinesMutex);
            mine = !g.pipelines.contains(key) && !g_building.contains(key);
        }
        if (!mine)
        {
            std::lock_guard lock(warmup::g_warmupMutex);
            warmup::g_demandQueue.push_front({ recorded, true });
        }
        warmup::g_lastUrgentUs.store(warmup::NowUs(), std::memory_order_relaxed);
        if (!mine) warmup::g_warmupCv.notify_all();

        stutters::Timed timed(stutters::kPipelines);
        Standing standing;
        gpu::detail::SetCurrentDrawStage("Draw_EnsurePipeline_WaitForWorker");
        const auto from = std::chrono::steady_clock::now();
        const auto until = from + std::chrono::milliseconds(miss_budget::kWaitMilliseconds);
        if (mine)
        {
            warmup::g_progress.Expect();
            BuiltByConsumer({ recorded, true });
        }
        const auto young = from + HelpWindow();
        uint64_t seen = g_pipelinesPublished.load(std::memory_order_acquire);
        bool found = false;
        while (!found && std::chrono::steady_clock::now() < until)
        {
            {
                std::lock_guard lock(g_pipelinesMutex);
                const auto entry = g.pipelines.find(key);
                if (entry != g.pipelines.end())
                {
                    built = entry->second;
                    found = true;
                    break;
                }
            }
            // What the title writes while the consumer stands here is read
            // as it comes (the look-ahead): the pipelines of the rest of the
            // frame are asked for during this wait, not found one by one
            // after it.
            while (g_pipelinesPublished.load(std::memory_order_acquire) == seen &&
                   std::chrono::steady_clock::now() < until)
            {
                if (g.lookAhead) gpu::detail::LookAhead(false);
                std::this_thread::sleep_for(std::chrono::microseconds(250));
                // Then the map is looked into again: what it built may be
                // what was waited for.
                if (g.missHelp && std::chrono::steady_clock::now() < young &&
                    g_pipelinesPublished.load(std::memory_order_acquire) == seen && HelpWorkers())
                    break;
            }
            seen = g_pipelinesPublished.load(std::memory_order_acquire);
        }
        gpu::detail::SetCurrentDrawStage("Draw_EnsurePipeline");
        warmup::g_lastUrgentUs.store(warmup::NowUs(), std::memory_order_relaxed);
        const uint64_t took = uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now() - from).count());
        report::Add(report::kPipeline, took);
        g.pipelineWaits++;
        g.pipelineWaitsMet += found;
        g.pipelineWaitMicroseconds += took;
        g.missWaits++;
        g.missWaitsMet += found;
        g.missWaitMicroseconds += took;
        if (!found) g.missGivenUp.insert(key);
        NoteMissWait(took);
        return found;
    }

    void NoteMissWait(uint64_t tookMicroseconds)
    {
        const int64_t now = warmup::NowUs();
        if (now - g.missLastWaitUs > miss_budget::kNoticeGapMicroseconds) g.missRunMicroseconds = 0;
        g.missLastWaitUs = now;
        g.missRunMicroseconds += tookMicroseconds;
        // The app takes it down after ten seconds: said again before then while the run goes on.
        if ((g.missNoticeShown && now - g.missNoticeUs < 8'000'000) ||
            g.missRunMicroseconds < miss_budget::kNoticeAfterMicroseconds)
            return;
        g.missNoticeShown = true;
        g.missNoticeUs = now;
        LOGI("renderer: %s (the renderer's thread has stood still %llu ms for pipelines)", miss_budget::kNotice,
             (unsigned long long)(g.missRunMicroseconds / 1000));
#ifdef MW2_ANDROID
        android::Notice(miss_budget::kNotice);
#endif
    }

    void EndMissNotice()
    {
        if (!g.missNoticeShown || warmup::NowUs() - g.missLastWaitUs <= miss_budget::kNoticeGapMicroseconds) return;
        g.missNoticeShown = false;
#ifdef MW2_ANDROID
        android::Notice("");
#endif
    }

    void ReportAsyncPipelines()
    {
        if (!AsyncPipelines()) return;
        LOGI("renderer: MW2_ASYNC_PIPELINES: %llu pipelines built in the background on %u thread%s, %llu draws"
             " skipped while waiting for one (%llu of them writing no colour, %llu of objects on screen), the"
             " longest wait %llu frames; %llu draws made with the shaders their object had the frame before;"
             " %llu pipelines built at their draw in %llu ms; the renderer's thread stood still for one %llu times,"
             " %llu ms in all, and had it %llu times",
             (unsigned long long)g_pipelinesBuiltForDraws.load(std::memory_order_relaxed),
             warmup::CompileThreads(), warmup::CompileThreads() == 1 ? "" : "s",
             (unsigned long long)g.drawsAwaitingPipelines, (unsigned long long)g.depthDrawsAwaitingPipelines,
             (unsigned long long)g.onScreenDrawsSkipped, (unsigned long long)g.longestPipelineWait,
             (unsigned long long)g.drawsAsBefore, (unsigned long long)g.pipelinesAtDraw,
             (unsigned long long)(g.pipelineAtDrawMicroseconds / 1000), (unsigned long long)g.pipelineWaits,
             (unsigned long long)(g.pipelineWaitMicroseconds / 1000), (unsigned long long)g.pipelineWaitsMet);
        {
            // The cost split: the driver's part of a pipeline, and of the
            // shaders before it (their translation is this runtime's).
            const uint64_t compiled = g_compiled.load(std::memory_order_relaxed);
            const uint64_t compileMs = g_compileMicroseconds.load(std::memory_order_relaxed) / 1000;
            uint64_t shaders = 0, translating = 0, modules = 0;
            vk::shaders::BuildTimes(shaders, translating, modules);
            LOGI("renderer: the driver compiled %llu pipelines in %llu ms of the threads that asked (%llu ms each, the"
                 " longest %llu ms) and had %llu in its cache (%llu ms in all); %llu shaders were translated in"
                 " %llu ms and their modules made by the driver in %llu ms",
                 (unsigned long long)compiled, (unsigned long long)compileMs,
                 (unsigned long long)(compiled ? compileMs / compiled : 0),
                 (unsigned long long)(g_compileLongest.load(std::memory_order_relaxed) / 1000),
                 (unsigned long long)g_cached.load(std::memory_order_relaxed),
                 (unsigned long long)(g_cachedMicroseconds.load(std::memory_order_relaxed) / 1000),
                 (unsigned long long)shaders, (unsigned long long)(translating / 1000),
                 (unsigned long long)(modules / 1000));
        }
        if (g.missShare)
            LOGI("renderer: a frame skipped at most %u%% of its draws for a pipeline still compiling: %llu draws"
                 " skipped within that, the renderer's thread stood still past it for %llu pipelines, %llu ms in all,"
                 " and had %llu of them; %zu given up on",
                 g.missShare, (unsigned long long)g.missSkipped, (unsigned long long)g.missWaits,
                 (unsigned long long)(g.missWaitMicroseconds / 1000), (unsigned long long)g.missWaitsMet,
                 g.missGivenUp.size());
        if (g.lookAhead)
        {
            const gpu::detail::LookAheadCounts read = gpu::detail::LookAheadSoFar();
            LOGI("renderer: the look-ahead read the command stream on from %llu draws whose pipeline was not built"
                 " and carried on %llu times as the title wrote more (%llu packets, %llu draws and %llu frames' ends"
                 " in all, %llu readings cut short); it named %llu pipelines never built, which the workers were"
                 " asked for at once, and %llu of them have been drawn with; %llu draws missed a pipeline it had"
                 " not named, %llu of them where it had read past; the renderer's thread built %llu itself while"
                 " it stood still",
                 (unsigned long long)read.readings, (unsigned long long)read.carriedOn,
                 (unsigned long long)read.packets, (unsigned long long)read.draws, (unsigned long long)read.swaps,
                 (unsigned long long)read.cutShort, (unsigned long long)g.ahead.asked,
                 (unsigned long long)g.ahead.used, (unsigned long long)g.ahead.unforeseen,
                 (unsigned long long)read.passed, (unsigned long long)g.ahead.helped);
            if (TracedAhead())
            {
                uint32_t listed = 0;
                for (const PipelineKey& key : g.ahead.unrecorded)
                {
                    if (listed++ == 96) break;
                    SayAhead("named and never drawn with:", key);
                }
            }
        }
        // The pipelines draws were still being skipped for at the end: none
        // should be, a worker builds each one asked for. One here for long is
        // a surface that stayed undrawn.
        std::scoped_lock lock(g_pipelinesMutex, g_shadersMutex);
        uint32_t said = 0;
        for (const auto& [key, since] : g.awaited.since)
        {
            if (g.pipelines.contains(key)) continue;
            if (said++ == 8) break;
            const auto vertex = g.shaders.find(key.vertexShader), pixel = g.shaders.find(key.pixelShader);
            LOGW("renderer: MW2_ASYNC_PIPELINES: %016llX/%016llX (c=%u, blend=%08X, mask=%X) still awaited after "
                 "%llu frames%s; its shaders %s",
                 (unsigned long long)key.vertexShader, (unsigned long long)key.pixelShader, key.colourFormat,
                 key.blendControl, key.colourMask, (unsigned long long)(g.frames - since),
                 g_building.contains(key) ? ", a worker building it" : "",
                 vertex == g.shaders.end() || pixel == g.shaders.end() ? "not both loaded"
                 : !vertex->second.module || !pixel->second.module ? "loaded, a module missing" : "loaded");
        }
    }

    void StopWarmupScheduler()
    {
        // First, and whether or not the workers ever ran: what it would
        // write is written whole by the caller once everything has stopped.
        saver::Stop();
        {
            std::lock_guard lock(warmup::g_warmupMutex);
            if (!warmup::g_warmupRunning.load()) return;
            warmup::g_warmupStopping.store(true);
            warmup::g_warmupCv.notify_all();
        }
        if (warmup::g_warmupThread.joinable())
            warmup::g_warmupThread.join();
        for (std::thread& thread : warmup::g_demandThreads) thread.join();
        warmup::g_demandThreads.clear();
        warmup::g_warmupRunning.store(false);
        warmup::g_buildSlotsTaken.store(0, std::memory_order_relaxed);
    }

    void SetCutsceneActive(bool active)
    {
        if (warmup::g_cutsceneActive.exchange(active, std::memory_order_relaxed) == active) return;
        if (!active)
        {
            // The world is drawn again from here (warmup::Sprinting).
            using namespace std::chrono;
            warmup::g_worldSinceMs.store(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count(),
                                         std::memory_order_relaxed);
            return;
        }
        // The world has just stopped being drawn: the draws' threads may
        // take the warm-up's queue (warmup::Worker). Under the lock they
        // wait with, or one about to wait would not hear it.
        std::lock_guard lock(warmup::g_warmupMutex);
        warmup::g_warmupCv.notify_all();
    }

    void NoteRenderSubmit()
    {
        warmup::NoteRenderSubmit();
    }

    WarmupStats GetWarmupStats()
    {
        WarmupStats s;
        // The counter's, not the log's: what the warm-up was given and has dealt
        // with, which never shows more done than there is.
        const progress::WarmupProgress::Counts counts = warmup::g_progress.Read();
        s.queued = counts.total;
        s.completed = counts.done;
        s.misses = warmup::g_statMisses.load(std::memory_order_relaxed);
        s.lastCompileMs = warmup::g_statLastCompileMs.load(std::memory_order_relaxed);
        s.cutsceneActive = warmup::g_cutsceneActive.load(std::memory_order_relaxed);
        s.bootTotal = warmup::g_bootTotal.load(std::memory_order_relaxed);
        s.bootDone = warmup::g_bootDone.load(std::memory_order_relaxed);
        s.bootKept = vk::pipeline::CacheKept();
        return s;
    }

    // MW2_SHADER_CACHE=<file> records every pipeline a run needed and rebuilds
    // them at start-up on the next -- the "compiling shaders" pass the console
    // never needed. It cannot be built from the shaders alone: a pipeline is a
    // shader pair *and* the state it is drawn with, and a previous run is the only
    // place that state exists.
    const char* ShaderCachePath()
    {
        static const char* path = env::Text("MW2_SHADER_CACHE");
        return path;
    }

    constexpr uint32_t kCacheMagic = 0x32574D53;   // 'SMW2'
    constexpr uint32_t kCacheVersion = 5;   // 5: a pixel program runs once for
                                            // each record its subgroup holds

    // Any thread, one at a time (saver::Save, and Shutdown once the saver
    // has stopped): the list and the shaders are copied under their locks
    // and written without them, so the consumer waits for neither the
    // storage nor a megabyte of words. A shader is never taken out of
    // g.shaders before Shutdown and its words never change, so the pointers
    // stay good.
    bool SupersededMask(uint64_t pixel, uint32_t& interpolatorMask)
    {
        {
            std::lock_guard lock(g_recordedMutex);
            const auto note = g_supersededNotes.find(pixel);
            if (note == g_supersededNotes.end()) return false;
            interpolatorMask = note->second;
        }
        std::lock_guard lock(g_shadersMutex);
        return !g.readBackSlots.contains(pixel);
    }

    void WriteShaderCache()
    {
        const char* path = ShaderCachePath();
        if (!path) return;
        std::vector<Recorded> recorded;
        vk::superseded::Names unwritten, superseded;
        vk::superseded::Notes loadedNotes;
        {
            std::lock_guard lock(g_recordedMutex);
            recorded = g.recorded;
            superseded = g_superseded;
            loadedNotes = g_supersededNotes;
            unwritten = vk::superseded::Unwritten(g_superseded, g_supersededVertices, recorded);
        }
        if (recorded.empty()) return;
        std::vector<std::pair<uint64_t, const Shader*>> shaders;
        std::vector<std::pair<uint64_t, uint32_t>> notes;
        {
            std::lock_guard lock(g_shadersMutex);
            notes = vk::superseded::NotesToWrite(superseded, loadedNotes, [](uint64_t name, uint32_t& mask) {
                const auto found = g.shaders.find(name);
                if (found == g.shaders.end() || !found->second.module) return false;
                mask = found->second.translation.interpolatorMask;
                return true;
            });
            shaders.reserve(g.shaders.size());
            for (const auto& [hash, shader] : g.shaders)
                if (!unwritten.contains(hash)) shaders.emplace_back(hash, &shader);
        }
        const std::string tmpPath = std::string(path) + ".tmp";
        std::FILE* file = std::fopen(tmpPath.c_str(), "wb");
        if (!file) return;

        bool writeOk = true;
        const uint32_t header[4] = { kCacheMagic, kCacheVersion,
                                     uint32_t(shaders.size()), uint32_t(recorded.size()) };
        if (std::fwrite(header, sizeof header, 1, file) != 1) writeOk = false;
        for (const auto& [hash, shader] : shaders)
        {
            if (!writeOk) break;
            const std::vector<uint32_t>& code = shader->code;
            const uint32_t entry[2] = { uint32_t(shader->type == shader::Type::Pixel), uint32_t(code.size()) };
            if (std::fwrite(&hash, sizeof hash, 1, file) != 1 ||
                std::fwrite(entry, sizeof entry, 1, file) != 1 ||
                (code.size() && std::fwrite(code.data(), 4, code.size(), file) != code.size()))
            {
                writeOk = false;
                break;
            }
        }
        if (writeOk && std::fwrite(recorded.data(), sizeof(Recorded), recorded.size(), file) != recorded.size())
            writeOk = false;
        // Nothing, for a title that never asks: the file as it always was.
        if (writeOk)
        {
            const std::vector<uint8_t> bytes = vk::superseded::EncodeNotes(notes);
            if (!bytes.empty() && std::fwrite(bytes.data(), 1, bytes.size(), file) != bytes.size()) writeOk = false;
        }

        if (std::fclose(file) != 0) writeOk = false;

        if (writeOk)
        {
            std::error_code commitError;
            if (file_commit::Replace(tmpPath, path, commitError))
            {
                LOGI("renderer: wrote %zu shaders and %zu pipelines to %s",
                     shaders.size(), recorded.size(), path);
            }
            else
            {
                LOGW("renderer: failed to commit shader cache to %s (%s)", path, commitError.message().c_str());
                std::remove(tmpPath.c_str());
            }
        }
        else
        {
            LOGW("renderer: failed writing shader cache, removing temporary file");
            std::remove(tmpPath.c_str());
        }
    }

    // Work the draw path would otherwise do mid-frame, which is where a hitch
    // comes from -- the total is small, the moment it is paid is the problem.
    void PrewarmFromCache()
    {
        const char* path = ShaderCachePath();
        if (!path) return;
        std::FILE* file = std::fopen(path, "rb");
        if (!file) return;

        std::fseek(file, 0, SEEK_END);
        const long fileSize = std::ftell(file);
        std::fseek(file, 0, SEEK_SET);
        if (fileSize < 16) { std::fclose(file); return; }

        uint32_t header[4]{};
        if (std::fread(header, sizeof header, 1, file) != 1 ||
            header[0] != kCacheMagic || header[1] != kCacheVersion)
        {
            std::fclose(file);
            LOGW("renderer: %s is not a shader cache for this build, ignoring it", path);
            return;
        }

        // Sanity bound: max 50,000 shaders or pipelines
        if (header[2] > 50000 || header[3] > 50000)
        {
            std::fclose(file);
            LOGW("renderer: %s has invalid header counts (%u, %u), ignoring it", path, header[2], header[3]);
            return;
        }

        const auto start = std::chrono::steady_clock::now();
        for (uint32_t i = 0; i < header[2]; i++)
        {
            const long curPos = std::ftell(file);
            if (curPos < 0 || curPos + (long)(sizeof(uint64_t) + sizeof(uint32_t) * 2) > fileSize)
            {
                std::fclose(file);
                LOGW("renderer: %s truncated while reading shader header %u", path, i);
                return;
            }
            uint64_t hash = 0;
            uint32_t entry[2]{};
            if (std::fread(&hash, sizeof hash, 1, file) != 1 ||
                std::fread(entry, sizeof entry, 1, file) != 1) { std::fclose(file); return; }
            if (entry[1] > 256 * 1024) { std::fclose(file); return; } // Max 1 MB shader
            const long dataBytes = (long)entry[1] * 4;
            if (std::ftell(file) + dataBytes > fileSize)
            {
                std::fclose(file);
                LOGW("renderer: %s truncated payload for shader %u", path, i);
                return;
            }
            std::vector<uint32_t> code(entry[1]);
            if (entry[1] && std::fread(code.data(), 4, code.size(), file) != code.size())
            { std::fclose(file); return; }
            ShaderFor(entry[0] ? shader::Type::Pixel : shader::Type::Vertex,
                      hash, code.data(), code.size());
        }

        const long recBytes = (long)header[3] * (long)sizeof(Recorded);
        if (std::ftell(file) + recBytes > fileSize)
        {
            std::fclose(file);
            LOGW("renderer: %s truncated recorded pipeline records", path);
            return;
        }

        std::vector<Recorded> wanted(header[3]);
        if (header[3] && std::fread(wanted.data(), sizeof(Recorded), wanted.size(), file)
                             != wanted.size())
        { std::fclose(file); return; }
        // What follows the records: the notes of the superseded programs, in
        // a file written with some; anything else is ignored.
        {
            const long at = std::ftell(file);
            if (at > 0 && at < fileSize)
            {
                std::vector<uint8_t> rest(size_t(fileSize - at));
                if (std::fread(rest.data(), 1, rest.size(), file) == rest.size())
                {
                    std::lock_guard lock(g_recordedMutex);
                    vk::superseded::DecodeNotes(rest.data(), rest.size(), g_supersededNotes);
                }
            }
        }
        std::fclose(file);

        // Not the ones a program with the generated parameter has taken the
        // place of (Supersede): the file's shaders are all made by now, so
        // every such program the run that wrote it drew is known.
        {
            size_t superseded = 0;
            {
                std::lock_guard lock(g_recordedMutex);
                superseded = vk::superseded::Drop(g_superseded, wanted, g_supersededVertices);
            }
            if (superseded)
            {
                NoteUnsaved();
                LOGI("renderer: %zu recorded pipelines of pixel programs drawn with the generated parameter since"
                     " are left out of the warm-up and of the list", superseded);
            }
        }

        g.prewarmWanted = uint32_t(wanted.size());
        const bool hasFastLibraries = vk::pipeline::PipelineLibraries();
        // The whole recorded set, synchronously, when the player asked for it
        // in Settings (MW2_SHADER_PREWARM_ALL): slow boot, no warmup debt
        // afterwards. Otherwise the instant-boot budget, sized for this
        // device (android::perf::PrewarmBudget).
        const bool prewarmAll = env::Flag("MW2_SHADER_PREWARM_ALL");
        uint32_t maxSync = 15, deadlineMs = 250;
#ifdef MW2_ANDROID
        if (!prewarmAll) android::perf::PrewarmBudget(maxSync, deadlineMs);
#endif
        const auto syncDeadline = start + std::chrono::milliseconds(deadlineMs);
        uint32_t last = 0;
        LOGI("renderer: prewarming %u recorded pipelines%s", uint32_t(wanted.size()),
             prewarmAll ? ", all of them synchronously" : "");

        const auto shadersOf = [](const Recorded& want, const Shader*& vertex, const Shader*& pixel) {
            const auto v = g.shaders.find(want.vertexShader);
            const auto p = g.shaders.find(want.pixelShader);
            if (v == g.shaders.end() || p == g.shaders.end() || !v->second.module || !p->second.module)
                return false;
            vertex = &v->second;
            pixel = &p->second;
            return true;
        };
        // The list whole before the first of them is built: the saver
        // writes what is in it, and a list written halfway through this
        // would have lost the rest for good.
        {
            std::lock_guard lock(g_recordedMutex);
            const Shader* vertex = nullptr;
            const Shader* pixel = nullptr;
            for (const Recorded& want : wanted)
                if (shadersOf(want, vertex, pixel)) g.recorded.push_back(want);
        }

        if (prewarmAll) warmup::g_bootTotal.store(uint32_t(wanted.size()), std::memory_order_relaxed);
        for (size_t i = 0; i < wanted.size(); i++)
        {
            if (prewarmAll) warmup::g_bootDone.store(uint32_t(i), std::memory_order_relaxed);
            const Recorded& want = wanted[i];
            const Shader* vertex = nullptr;
            const Shader* pixel = nullptr;
            if (!shadersOf(want, vertex, pixel)) continue;
            const PipelineKey key = KeyOf(want);

            const bool syncCandidate = prewarmAll || ((i < maxSync) &&
                                       (hasFastLibraries || std::chrono::steady_clock::now() < syncDeadline));
            if (syncCandidate)
            {
                // Built before the first frame: expected and finished at once, so that the
                // counter's total is everything the warm-up was given (warmup_progress.h).
                warmup::g_progress.Expect();
                if (EnsurePipeline(key, *vertex, *pixel)) g.prewarmed++;
                warmup::g_progress.Finish();
                const uint32_t percent = 100 * uint32_t(i + 1) / uint32_t(wanted.size());
                const uint32_t step = prewarmAll ? 10 : 25;
                if (percent >= last + step) { LOGI("compiling shaders: %u%%", percent); last = percent; }
            }
            else
            {
                // Enqueue for background warmup scheduler
                std::lock_guard lock(warmup::g_warmupMutex);
                warmup::g_progress.Expect();
                warmup::g_warmupQueue.push_back({ want });
                warmup::g_statQueued.fetch_add(1, std::memory_order_relaxed);
            }
        }
        if (prewarmAll) warmup::g_bootDone.store(uint32_t(wanted.size()), std::memory_order_relaxed);

        if (!warmup::g_warmupQueue.empty())
        {
            LOGI("warmup: queued %u pipelines for background warmup during menus/cutscenes",
                 warmup::g_statQueued.load(std::memory_order_relaxed));
            StartWarmupScheduler();
            warmup::g_warmupCv.notify_all();
        }

        warmup::g_statCompleted.store(g.prewarmed, std::memory_order_relaxed);

        g.prewarmMicroseconds = uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now() - start).count());
        LOGI("renderer: prewarmed %u of %u pipelines over %zu shaders in %llu us",
             g.prewarmed, g.prewarmWanted, g.shaders.size(),
             (unsigned long long)g.prewarmMicroseconds);
    }

    void SaveCachesAtEnd() { saver::Save(true); }
}

void vk::renderer::SaveCaches() { detail::saver::Save(); }

bool vk::renderer::LoadsWanted(bool pixel)
{
    namespace kept = detail::known;
    // One load where no list is in use: a title asks this at its draws.
    if (kept::g_use.load(std::memory_order_acquire) == kept::kOff) return false;
    kept::g_bound[pixel].fetch_add(1, std::memory_order_relaxed);
    return true;
}

bool vk::renderer::LoadsDecided()
{
    return detail::known::g_use.load(std::memory_order_acquire) != detail::known::kWaiting;
}

bool vk::renderer::LoadedShader(bool pixel, const uint32_t* code, size_t words)
{
    // detail's own `known`, not the list's namespace of that name.
    namespace kept = detail::known;
    if (!code || !words || kept::g_use.load(std::memory_order_acquire) == kept::kOff) return false;
    kept::g_loaded[pixel].fetch_add(1, std::memory_order_relaxed);
    const uint64_t hash = ShaderHash(code, words);
    std::lock_guard lock(kept::g_lock);
    if (kept::g_use.load(std::memory_order_relaxed) == kept::kOff) return false;
    kept::Index();
    if (kept::g_list.empty())
    {
        kept::g_use.store(kept::kOff, std::memory_order_release);
        return false;
    }
    std::shared_ptr<const std::vector<uint32_t>> microcode;
    const size_t names = kept::g_names.Of(pixel, hash, [&](uint64_t name) {
        const auto [program, fresh] = kept::g_programs.try_emplace(name);
        if (!fresh) return;
        if (!microcode) microcode = std::make_shared<const std::vector<uint32_t>>(code, code + words);
        program->second.type = pixel ? shader::Type::Pixel : shader::Type::Vertex;
        program->second.code = microcode;
        kept::g_handed.fetch_add(1, std::memory_order_relaxed);
        // Before the renderer is up the programs wait (StartKnown).
        if (kept::g_use.load(std::memory_order_relaxed) == kept::kOn) kept::Ask(name);
    });
    // A program the list has no name for is not its to take: the caller has
    // it built, or leaves it to its first draw, as it does where there is no
    // list (shader_preload.cpp, vk::known::ToWorkers).
    if (!names) kept::g_unnamed[pixel].fetch_add(1, std::memory_order_relaxed);
    return names != 0;
}

void vk::renderer::PipelineWork(uint32_t& asked, uint32_t& built, uint64_t& longestBuildingMs)
{
    using namespace detail;
    asked = warmup::g_statQueued.load(std::memory_order_relaxed);
    built = warmup::g_statCompleted.load(std::memory_order_relaxed);
    const int64_t now = std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    int64_t oldest = 0;
    for (const auto& since : warmup::g_buildingSince)
    {
        const int64_t at = since.load(std::memory_order_relaxed);
        if (at && (!oldest || at < oldest)) oldest = at;
    }
    longestBuildingMs = oldest && now > oldest ? uint64_t((now - oldest) / 1000000) : 0;
}

void vk::renderer::StoodForPipelines(uint64_t& microseconds, uint64_t& times)
{
    using namespace detail;
    microseconds = g_stoodMicroseconds.load(std::memory_order_relaxed);
    times = g_stoodTimes.load(std::memory_order_relaxed);
    // The clock only for one under way: the consumer asks at every ring batch.
    const int64_t since = g_standingSince.load(std::memory_order_relaxed);
    if (!since) return;
    const int64_t now = SteadyMicroseconds();
    if (now > since) microseconds += uint64_t(now - since);
    times++;
}

#endif  // MW2_HAVE_VULKAN
