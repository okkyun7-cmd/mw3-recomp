// A draw: the render target and pass it goes into, its constants and
// textures, the fixed-function state, and the command itself.
#include "renderer_state.h"
#include "bind_state.h"
#include "miss_budget.h"
#include "vertex_window.h"
#include "../../diagnostics.h"
#include "texture_cache.h"
#include "../texture.h"
#include "../../guest.h"
#include "../../kernel/physical.h"
#include "../../log.h"
#include "../internal.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

#ifdef MW2_HAVE_VULKAN

namespace vk::renderer::detail
{
    void ScissorOf(const gpu::RegisterFile& r, VkRect2D& scissor)
    {
        const gpu::ScissorCorner topLeft{ r[gpu::PA_SC_WINDOW_SCISSOR_TL] };
        const gpu::ScissorCorner bottomRight{ r[gpu::PA_SC_WINDOW_SCISSOR_BR] };
        scissor.offset = { int32_t(topLeft.X()), int32_t(topLeft.Y()) };
        scissor.extent = { bottomRight.X() > topLeft.X() ? bottomRight.X() - topLeft.X() : 0,
                           bottomRight.Y() > topLeft.Y() ? bottomRight.Y() - topLeft.Y() : 0 };
    }

    // The viewport is a scale and an offset rather than a rectangle, and
    // PA_CL_VTE_CNTL says which of the six terms apply at all.
    void ViewportOf(const gpu::RegisterFile& r, const VkRect2D& scissor, VkViewport& viewport)
    {
        auto asFloat = [&](uint32_t index) { return std::bit_cast<float>(r[index]); };
        const gpu::ViewportControl control{ r[gpu::PA_CL_VTE_CNTL] };

        // The hardware's transform is `screen = offset + ndc * scale`; Vulkan's is
        // `screen = y + (ndc + 1)/2 * height`, so height = 2*scale and y = offset -
        // scale.
        //
        // Keeping the sign is the whole point. Xenos puts +Y up in clip space and
        // expresses that as a negative Y scale; Vulkan puts +Y down. Taking the
        // magnitude gives a viewport of the right size that draws upside down -- and
        // reverses every triangle's winding with it, so culling discards the frame.
        //
        // A term that is switched off is not absent, it is one: the hardware
        // computes `window = ndc * 1 + 0` and the shader is expected to have
        // emitted window coordinates itself. That is what a pre-transformed
        // vertex is -- D3D9's XYZRHW -- and MW2 clears EDRAM with one. Filling
        // the target's size in instead maps [-1,1] across the whole surface, so
        // a vertex at pixel 1024 lands at NDC 1024 and the primitive is clipped
        // away entirely. Follows Xenia's GetViewportInfo (BSD-3).
        const float xScale = control.XScale() ? asFloat(gpu::PA_CL_VPORT_XSCALE) : 1.0f;
        const float yScale = control.YScale() ? asFloat(gpu::PA_CL_VPORT_XSCALE + 2) : 1.0f;
        const float xOffset = control.XOffset() ? asFloat(gpu::PA_CL_VPORT_XSCALE + 1) : 0.0f;
        const float yOffset = control.YOffset() ? asFloat(gpu::PA_CL_VPORT_XSCALE + 3) : 0.0f;
        float x = xOffset - xScale, y = yOffset - yScale;
        float w = 2.0f * xScale, h = 2.0f * yScale;
        // A viewport of no width is not a transform, it is an unset register.
        if (w == 0.0f || h == 0.0f) { x = float(scissor.offset.x); y = float(scissor.offset.y);
                                      w = float(scissor.extent.width); h = float(scissor.extent.height); }

        viewport.x = x;
        viewport.y = y;
        viewport.width = w;
        viewport.height = h;
        const float zScale = control.ZScale() ? asFloat(gpu::PA_CL_VPORT_XSCALE + 4) : 1.0f;
        const float zOffset = control.ZOffset() ? asFloat(gpu::PA_CL_VPORT_XSCALE + 5) : 0.0f;
        viewport.minDepth = std::clamp(std::min(zOffset, zOffset + zScale), 0.0f, 1.0f);
        viewport.maxDepth = std::clamp(std::max(zOffset, zOffset + zScale), 0.0f, 1.0f);
    }

    // Where a fetch's answer goes in State::recentTextures.
    uint32_t RecentTexture(const uint32_t (&fetch)[6])
    {
        uint64_t h = 0;
        for (uint32_t word : fetch) h = (h ^ word) * 0x9E3779B97F4A7C15ull;
        static_assert(sizeof(State::recentTextures) / sizeof(State::TextureSlot) == size_t(1) << 10,
                      "the place is the hash's top ten bits");
        return uint32_t(h >> 54);
    }

    // What the draw's record holds for each slot a shader samples
    // (vk::textures::Handle), in the stage's own words (bindings.h), each
    // with the kind that stage declares the slot as; slots neither names are
    // left as they are. Where the pixel shaders read the arena as texels a
    // pixel slot is a texel instead, with what else the pixel shader samples
    // it with (bindings::kRecordPixelTexels).
    //
    // `scaled` gets a bit for each slot bound to a resolve's copy, whose image
    // is a whole number of times the size the title gave it: [0] for the
    // frame's scale, [1] for the shadow maps' where it differs.
    //
    // `fetches` is the texture fetch window, six dwords a slot: the register
    // file's, or the one a stand-in was last drawn with (State::Drawn).
    //
    // Returns the slots the pixel program samples a copy in that is read
    // back through the console's gamma curve and does not undo the curve in
    // (NoteReadBack): there the copy is bound through its sRGB view.
    uint32_t TexturesFor(const uint32_t* fetches, const shader::Translation& vertex,
                         const shader::Translation& pixel, uint32_t* record, uint32_t (&scaled)[2])
    {
        const uint32_t mask = vertex.textureMask | pixel.textureMask;
        scaled[0] = scaled[1] = 0;
        // A bit for each slot whose copy the program linearises itself
        // (bindings::kPiecewiseReadBack), and for each it would have to.
        uint32_t piecewise = 0, sampledAsSrgb = 0;
        const auto note = [&](uint32_t slot, uint32_t copyScale, bool readBack, bool undone) {
            if (copyScale) scaled[copyScale == g.scale ? 0 : 1] |= 1u << slot;
            if (undone) piecewise |= 1u << slot;
            else if (readBack) sampledAsSrgb |= 1u << slot;
        };
        Stopwatch watch(g.textureNanoseconds);
        uint64_t ids[vk::textures::kSlots]{};
        const uint64_t epoch = vk::textures::Epoch();
        for (uint32_t bits = mask; bits; bits &= bits - 1)
        {
            const uint32_t slot = uint32_t(std::countr_zero(bits));
            gpu::TextureFetch fetch;
            for (uint32_t i = 0; i < 6; i++)
                fetch.d[i] = fetches[slot * 6 + i];
            if (!fetch.IsTexture() || (!fetch.BaseAddress() && !fetch.MipAddress())) continue;

            // The same six dwords as the last draw that bound this slot, with
            // nothing since that could make the lookup answer otherwise or
            // have more to do (vk::textures::Epoch, a resolve): that draw's
            // answer. Most draws keep most of their textures, and the lookup
            // -- two hash tables, the watch -- was a tenth of the consumer.
            //
            // Then the same for any slot: an answer is the fetch's, not the
            // slot's, and within a segment a draw often binds in one slot what
            // an earlier draw bound in another, which the slot's own memory
            // has no way to know.
            State::TextureSlot& kept = g.textureSlots[slot];
            // A copy read back through the console's curve is bound as the
            // program reads it: an answer for a program that undoes the
            // curve in the slot is none for one that does not.
            const bool undoes = pixel.readBack >> slot & 1;
            // How an entry stands for this fetch: 2, as it is; 1, once its
            // image is bound again (below); 0, not at all.
            const auto answers = [&](const State::TextureSlot& entry) -> uint32_t {
                if (!entry.valid || std::memcmp(entry.fetch, fetch.d, sizeof entry.fetch) != 0 ||
                    (entry.readBack && entry.piecewise != undoes))
                    return 0;
                if (entry.epoch == epoch && entry.resolveEpoch == g.resolveEpoch) return 2;
                return entry.plain && entry.named == vk::textures::NameOf(entry.id) &&
                       entry.destinations == g.resolveDestinations ? 1 : 0;
            };
            uint32_t known = 0;
            if (!g.drawRecord)
            {
                known = answers(kept);
                if (!known)
                    if (const State::TextureSlot& recent = g.recentTextures[RecentTexture(fetch.d)];
                        (known = answers(recent)) != 0)
                        kept = recent;
            }
            if (known == 1)
            {
                // An epoch has moved -- a new segment or frame, a write to
                // guest memory, a resolve, another image let go -- but this
                // image has not lost its names since, so the fetch is still
                // its, and no resolve has gone to a new address, so there
                // is still no copy at this one: what the lookup below would
                // do is bind the image again, and that is done without it.
                vk::textures::Rebind(kept.id);
                kept.epoch = epoch;
                kept.resolveEpoch = g.resolveEpoch;
                g.recentTextures[RecentTexture(fetch.d)] = kept;
                g.textureSlotsBoundAgain++;
            }
            if (known)
            {
                if (known == 2) g.textureSlotsKept++;
                ids[slot] = kept.id;
                note(slot, kept.copyScale, kept.readBack, kept.piecewise);
                if constexpr (diag::kOn)
                    if (!kept.copyScale && ids[slot] && g.currentSamples > 1)
                        ids[slot] = vk::textures::NoteDrawnInWorld(ids[slot]);
                continue;
            }
            g.textureSlotsLookedUp++;
            const auto keep = [&](uint64_t id, uint32_t copyScale, bool readBack, bool undone, bool plain) {
                std::memcpy(kept.fetch, fetch.d, sizeof kept.fetch);
                kept.id = id;
                kept.copyScale = copyScale;
                kept.readBack = readBack;
                kept.piecewise = undone;
                kept.epoch = epoch;
                kept.resolveEpoch = g.resolveEpoch;
                kept.valid = true;
                kept.plain = plain;
                kept.named = vk::textures::NameOf(id);
                kept.destinations = g.resolveDestinations;
                g.recentTextures[RecentTexture(fetch.d)] = kept;
            };

            // Where no resolve has gone to the fetch's page there is no copy
            // to find, and two hash tables are not asked for one.
            const uint32_t page = (fetch.BaseAddress() >> 12) & ((1u << 17) - 1);
            const ResolveRing* const ring =
                g.resolvedPages[page >> 6] >> (page & 63) & 1 ? ResolvedAt(fetch) : nullptr;
            const Resolved* newest = ring ? &ring->copies[ring->newest] : nullptr;
            if (newest && newest->view)
            {
                // A copy fetched as a tiled volume is given one from its
                // next resolve on (FillResolveVolume).
                const bool volume = !newest->depth && fetch.Tiled() &&
                                    fetch.Dimension() == gpu::TextureDimension::D3;
                if (volume)
                {
                    const VolumeShape shape{ fetch.Width(), fetch.Height(), fetch.Depth() };
                    VolumeShape& learned = g.fetchedVolume[fetch.BaseAddress()];
                    if (learned != shape)
                    {
                        learned = shape;
                        LOGI("renderer: the texture at %08X is fetched as a %ux%ux%u volume; its copies are"
                             " written into one as well from the next resolve", fetch.BaseAddress(),
                             shape.width, shape.height, shape.depth);
                    }
                }
                // The texture is as wide as the fetch says; the copy was made
                // as wide as the surface's pitch until a fetch said otherwise
                // (State::fetchedWidth).
                else if (!newest->depth && fetch.Width() < newest->width)
                {
                    uint32_t& learned = g.fetchedWidth[fetch.BaseAddress()];
                    if (learned != fetch.Width())
                    {
                        learned = fetch.Width();
                        LOGI("renderer: the texture at %08X is %u wide in a %u-wide surface; its copies are "
                             "made %u wide from the next resolve", fetch.BaseAddress(), learned, newest->width, learned);
                    }
                }
                // The key names the copy, not just the guest address: an id's
                // bindless entry is rewritten only once the GPU is done with the
                // view behind it (ForgetViews), and with a copy per frame slot a
                // shared id would change view every frame. The fetch says
                // whether the sampler linearises, and the two views of one copy
                // are different entries, so that is part of the key too.
                // And so is whether it is the depth's copy or the colour's
                // (ResolveKey), and the copy's volume.
                const bool linearise = !volume && !newest->depth && fetch.Linearises() && newest->gammaView;
                // Read back through the console's curve: sampled as stored,
                // the plain view, which is the entry a fetch that asks for
                // nothing has too, where the pixel program undoes the curve
                // in this slot; through the sRGB view until it does.
                const bool readBack = bindings::PiecewiseReadBack(bindings::kPiecewiseReadBack, fetch.Linearises(),
                                                                  newest->gammaView != VK_NULL_HANDLE, newest->depth,
                                                                  volume);
                const bool undone = readBack && undoes;
                const uint64_t key = ResolveKey(fetch.BaseAddress(), newest->depth) |
                                     (uint64_t(ring->newest + 1) << 32) |
                                     (uint64_t(linearise && !undone ? 1 : 0) << 34) |
                                     (uint64_t(volume ? 1 : 0) << 35);
                ids[slot] = volume
                    ? vk::textures::Adopt(key, newest->volumeView, fetch, fetch.Width() * newest->scale,
                                          fetch.Height() * newest->scale, newest->volumeDepth)
                    : vk::textures::Adopt(key, linearise && !undone ? newest->gammaView : newest->view, fetch,
                                          newest->width * newest->scale, newest->height * newest->scale);
                if (ids[slot])
                {
                    note(slot, newest->scale, readBack, undone);
                    keep(ids[slot], newest->scale, readBack, undone, false);
                    if (g.drawRecord) NoteDrawTexture(slot, fetch, ids[slot], true);
                    continue;
                }
            }
            ids[slot] = vk::textures::Upload(fetch, nullptr);
            keep(ids[slot], 0, false, false, ring == nullptr);
            // MW2_MARK_EMPTY: the world pass is the multisampled one; the
            // interface and the post chain are not. A texture read from an empty
            // block matters when a draw into the world binds it.
            if constexpr (diag::kOn)
                if (ids[slot] && g.currentSamples > 1)
                    ids[slot] = vk::textures::NoteDrawnInWorld(ids[slot]);
            if (g.drawRecord) NoteDrawTexture(slot, fetch, ids[slot], false);
        }
        const bool texels = vk::pipeline::PixelTexels();
        uint32_t* texel = record + bindings::kRecordPixelTexels;
        for (uint32_t bits = pixel.textureMask; bits; bits &= bits - 1)
        {
            const uint32_t slot = uint32_t(std::countr_zero(bits));
            const uint8_t kind = pixel.textureKinds[slot];
            if (!texels)
            {
                record[bindings::kRecordTextures + slot] = vk::textures::Handle(ids[slot], kind) |
                                                           (piecewise >> slot & 1 ? bindings::kHandlePiecewise : 0);
                continue;
            }
            const float* perTexel = nullptr;
            texel[0] = vk::textures::Handle(ids[slot], kind, &perTexel) |
                       (piecewise >> slot & 1 ? bindings::kHandlePiecewise : 0);
            // The fetch constant's LOD bias, ten bits of 32nds, and its
            // exponent adjust, six bits, both signed, as the title has them
            // whether or not it names a texture.
            const int32_t bias = int32_t(fetches[slot * 6 + 4] << 10) >> 22;
            const int32_t exponent = int32_t(fetches[slot * 6 + 3] << 13) >> 26;
            texel[1] = std::bit_cast<uint32_t>(float(bias) * (1.0f / 32.0f)) |
                       uint32_t(exponent + int32_t(bindings::kTexelExponentBias));
            // The size the title gave the texture: a resolve's copy is its
            // surface's scale times that each way.
            const float larger = (scaled[0] >> slot & 1) ? float(g.scale)
                               : (scaled[1] >> slot & 1) ? float(g.shadowScale) : 1.0f;
            const float size[2] = { perTexel[0] * larger, perTexel[1] * larger };
            std::memcpy(texel + 2, size, sizeof size);
            texel += 4;
            if (kind == 2)
            {
                texel[0] = std::bit_cast<uint32_t>(perTexel[2]);
                texel[1] = texel[2] = texel[3] = 0;
                texel += 4;
            }
        }
        const uint32_t vertexWords = texels ? bindings::kRecordTexelVertexTextures : bindings::kRecordVertexTextures;
        for (uint32_t bits = vertex.textureMask; bits; bits &= bits - 1)
        {
            const uint32_t slot = uint32_t(std::countr_zero(bits));
            record[vertexWords + slot] = vk::textures::Handle(ids[slot], vertex.textureKinds[slot]);
        }
        return sampledAsSrgb & pixel.textureMask;
    }

    // The draws the recorder holds back, to be made with one call; on the
    // recorder thread only. A run of indexed draws is one hardware draw, over
    // the indices of all of them; a run of draws without indices is an entry
    // each of one vkCmdDrawMultiEXT, which makes fewer draws than
    // maxMultiDrawCount, never as many.
    constexpr uint32_t kLongestRun = 2048;   // RADV's maxMultiDrawCount
    struct Gathering
    {
        VkCommandBuffer command = VK_NULL_HANDLE;
        uint32_t count = 0;
        bool indexed = false;
        uint32_t firstIndex = 0, indexCount = 0, table = 0;
        VkMultiDrawInfoEXT draws[kLongestRun];
        GatheredCounts counts;
        // What the command buffer `sentTo` was sent since its last hardware
        // draw, and what it was last sent of the state a Mali's draw is sent
        // again (bind_state.h, "Every hardware draw"): `have` is the DrawOp
        // bits of what it was sent at all.
        VkCommandBuffer sentTo = VK_NULL_HANDLE;
        vk::bind_state::Since since;
        struct Sent
        {
            uint32_t have = 0;
            VkPipeline pipeline = VK_NULL_HANDLE;
            float depthBias[2]{};
            VkCullModeFlags cullMode = 0;
            VkFrontFace frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
            DepthTests tests{};
            uint32_t stencil[2]{};
        } sent;
    };
    Gathering gathering;

    // A draw as the recorder thread makes it: the state that changed since the
    // last draw in the command buffer, and the draw. Which state changed is
    // decided here, on the consumer, against State::Bound. Everything else the
    // draw needs is in its record, which its entries in a draw table name;
    // the table is the hardware draw's base vertex, and each index says which
    // entry is its own (bindings.h).
    //
    // The draw itself is held back while the draws after it change nothing.
    // The GPU's cost is per hardware draw, whatever its size -- on Adreno
    // about 5 us each, most of a frame of 6,600 -- and an entry of a
    // vkCmdDrawMultiIndexedEXT is one. So a run of indexed draws is one
    // vkCmdDrawIndexed: their indices lie in a row in the index stream, each
    // draw's naming its own entries of the one table, and the run is the
    // first index of the first and the count of them all. Whether a draw
    // joins is the consumer's to say (`joins`, vk::renderer::Draw), which
    // knows where the indices lie; the recorder knows whether the run is
    // still open. Draws without indices have no indices to put in a row: a
    // run of them is one vkCmdDrawMultiEXT, each with its own entries as its
    // first vertex. A run ends at a draw that changes any state and at any
    // other call (MakeGatheredDraws, vk::record::Joining).
    struct DrawOp
    {
        enum : uint32_t
        {
            kPipeline = 1, kViewport = 2, kScissor = 4, kDepthBias = 8, kStencil = 16,
            kIndexBuffer = 32, kIndexed = 64, kFaces = 128, kDepthTests = 256, kPixelConstants = 512,
        };
        uint32_t set = 0;
        VkPipeline pipeline = VK_NULL_HANDLE;
        VkViewport viewport{};
        VkRect2D scissor{};
        float depthBias[2]{};
        uint32_t stencil[2]{};
        VkCullModeFlags cullMode = 0;
        VkFrontFace frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        DepthTests depthTests{};
        VkBuffer indexBuffer = VK_NULL_HANDLE;
        // The draw table: its start for a draw with indices, the draw's own
        // first entry for one without.
        uint32_t count = 0, firstIndex = 0, table = 0;
        // Set 2 and where in the slot's share the pixel constants are
        // (bindings::kPixelConstants).
        VkDescriptorSet memorySet = VK_NULL_HANDLE;
        uint32_t pixelConstants = 0;
        bool joins = false;

        static void SendBias(VkCommandBuffer command, const float* bias)
        {
            vkCmdSetDepthBias(command, bias[0], 0.0f, bias[1]);
        }
        static void SendFaces(VkCommandBuffer command, VkCullModeFlags cull, VkFrontFace front)
        {
            if (dispatch.setCullMode) dispatch.setCullMode(command, cull);
            if (dispatch.setFrontFace) dispatch.setFrontFace(command, front);
        }
        static void SendTests(VkCommandBuffer command, const DepthTests& d)
        {
            if (!dispatch.setDepthTestEnable) return;
            dispatch.setDepthTestEnable(command, d.depthTest);
            dispatch.setDepthWriteEnable(command, d.depthWrite);
            dispatch.setDepthCompareOp(command, d.depthCompare);
            dispatch.setStencilTestEnable(command, d.stencilTest);
            dispatch.setStencilOp(command, VK_STENCIL_FACE_FRONT_BIT, d.front.failOp,
                                  d.front.passOp, d.front.depthFailOp, d.front.compareOp);
            dispatch.setStencilOp(command, VK_STENCIL_FACE_BACK_BIT, d.back.failOp,
                                  d.back.passOp, d.back.depthFailOp, d.back.compareOp);
        }
        static void SendStencil(VkCommandBuffer command, const uint32_t* stencil)
        {
            const VkStencilFaceFlags faces[2] = { VK_STENCIL_FACE_FRONT_BIT, VK_STENCIL_FACE_BACK_BIT };
            for (uint32_t i = 0; i < 2; i++)
            {
                const gpu::StencilRefMask state{ stencil[i] };
                vkCmdSetStencilCompareMask(command, faces[i], state.Mask());
                vkCmdSetStencilWriteMask(command, faces[i], state.WriteMask());
                vkCmdSetStencilReference(command, faces[i], state.Reference());
            }
        }

        void operator()(VkCommandBuffer command) const
        {
            Gathering& run = gathering;
            const bool indexed = set & kIndexed;
            GatheredCounts::Add(run.counts.draws);
            // A draw that changes no state joins the run before it. The draws
            // held back before one that does were made under the state before
            // its own. Draws without indices are an entry each of one call,
            // with nothing sent between them: each is made alone where every
            // hardware draw is sent the tests (bind_state.h).
            if (!(set & ~uint32_t(kIndexed)) && run.count && run.command == command &&
                run.indexed == indexed &&
                (indexed ? joins
                         : !dispatch.stateAtDraws && run.count + 1 < std::min(dispatch.multiDraw, kLongestRun)))
            {
                Join(run);
                return;
            }
            MakeGatheredDraws();
            // Another command buffer: nothing is known of what it was sent.
            Gathering::Sent& sent = run.sent;
            if (run.sentTo != command)
            {
                run.sentTo = command;
                run.since.Begin();
                sent.have = 0;
            }
            if (!(set & ~uint32_t(kIndexed))) GatheredCounts::Add(run.counts.bare);
            if (set & kPipeline)
            {
                vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
                run.since.Bound();
                sent.pipeline = pipeline;
            }
            if (set & kViewport) vkCmdSetViewport(command, 0, 1, &viewport);
            if (set & kScissor) vkCmdSetScissor(command, 0, 1, &scissor);
            if (set & kDepthBias)
            {
                SendBias(command, depthBias);
                std::memcpy(sent.depthBias, depthBias, sizeof depthBias);
            }
            if (set & kFaces)
            {
                SendFaces(command, cullMode, frontFace);
                sent.cullMode = cullMode;
                sent.frontFace = frontFace;
            }
            if (set & kDepthTests)
            {
                SendTests(command, depthTests);
                sent.tests = depthTests;
                run.since.Tests();
            }
            if (set & kStencil)
            {
                SendStencil(command, stencil);
                std::memcpy(sent.stencil, stencil, sizeof stencil);
            }
            sent.have |= set & (kPipeline | kDepthBias | kFaces | kDepthTests | kStencil);
            // The whole arena, as 32-bit indices (EncodeIndices16).
            if (set & kIndexBuffer) vkCmdBindIndexBuffer(command, indexBuffer, 0, VK_INDEX_TYPE_UINT32);
            if (set & kPixelConstants)
                vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                        static_cast<VkPipelineLayout>(vk::pipeline::Layout()),
                                        bindings::kArenaSet, 1, &memorySet, 1, &pixelConstants);
            // A hardware draw begins here. On a Mali it is not made without
            // the tests sent since the draw before it (bind_state.h, "Every
            // hardware draw"): where this draw sent none they go again, as
            // the command buffer was last given them -- alone (1), with the
            // other sections a bind's draw sets again (2), or after the
            // pipeline bound again (3).
            if (const uint32_t level = dispatch.stateAtDraws; run.since.Owed(level != 0))
            {
                if (level >= 3 && (sent.have & kPipeline))
                    vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, sent.pipeline);
                if (level >= 2 && (sent.have & kDepthBias)) SendBias(command, sent.depthBias);
                if (level >= 2 && (sent.have & kFaces)) SendFaces(command, sent.cullMode, sent.frontFace);
                SendTests(command, sent.tests);
                if (level >= 2 && (sent.have & kStencil)) SendStencil(command, sent.stencil);
                run.since.Tests();
                GatheredCounts::Add(run.counts.testsAgain);
            }
            run.command = command;
            run.indexed = indexed;
            Join(run);
        }

        void Join(Gathering& run) const
        {
            if (!run.indexed) run.draws[run.count] = { table, count };
            else if (run.count) run.indexCount += count;
            else
            {
                run.firstIndex = firstIndex;
                run.indexCount = count;
                run.table = table;
            }
            run.count++;
        }
    };
}

void vk::renderer::detail::MakeGatheredDraws()
{
    Gathering& run = gathering;
    if (!run.count) return;
    if (run.count == 1) GatheredCounts::Add(run.counts.alone);
    else
    {
        GatheredCounts::Add(run.counts.runs);
        GatheredCounts::Add(run.counts.inRuns, run.count);
    }
    // The table goes in as the base vertex, which the vertex shader takes
    // away from the vertex index again.
    if (run.indexed)
        vkCmdDrawIndexed(run.command, run.indexCount, 1, run.firstIndex, int32_t(run.table), 0);
    else if (run.count == 1)
        vkCmdDraw(run.command, run.draws[0].vertexCount, 1, run.draws[0].firstVertex, 0);
    else
        dispatch.drawMulti(run.command, run.count, run.draws, 1, 0, sizeof(VkMultiDrawInfoEXT));
    run.count = 0;
    run.since.Drawn();
}

// Before every other call the recorder makes: the draws held back are made,
// and whatever the call is -- a rendering instance begun or ended, a copy, a
// barrier -- the tests sent before it are not taken to stand for the draw
// after it (bind_state.h, "Every hardware draw").
void vk::renderer::detail::SettleGatheredDraws()
{
    MakeGatheredDraws();
    gathering.since.Bound();
}

const vk::renderer::detail::GatheredCounts& vk::renderer::detail::Gathered() { return gathering.counts; }

using namespace vk::renderer::detail;

namespace vk::renderer::detail
{
    // One attempt at a draw, in the frame slot being recorded. `full` comes
    // back set when the slot's share of the arena had no room for something
    // the draw copies; nothing of the draw was recorded then, and what it
    // had copied is left where it lies (vk::renderer::Draw).
    void DrawInSlot(const gpu::RegisterFile& r, const DrawCall& call, bool& full);

    // MW2_TRACE_CLEARS: a rectangle list in window coordinates as the title drew it: the
    // surfaces it names, the state that says what a sample is left holding, and its corners
    // (three a rectangle; x, y, z, then the colour the title clears to).
    void TraceRectangles(const gpu::RegisterFile& r, const DrawCall& call, const shader::Translation& vertex,
                         const char* what)
    {
        const gpu::SurfaceInfo surface{ r[gpu::RB_SURFACE_INFO] };
        const gpu::ColorInfo colour{ r[gpu::RB_COLOR_INFO] };
        const gpu::DepthInfo depthInfo{ r[gpu::RB_DEPTH_INFO] };
        const uint32_t slot = uint32_t(std::countr_zero(vertex.vertexFetchPairs[0]));
        const uint32_t stride = slot < 32 ? vertex.vertexFetchStride[slot] : 0;
        const uint32_t* fetch = &r.values[gpu::kConstantBaseFetch + (slot & 31) * 2];
        const uint32_t va = (fetch[0] & 3) == 3 ? kernel::FromPhysical(fetch[0] & ~3u) : 0;
        VkRect2D scissor{};
        ScissorOf(r, scissor);
        LOGK("clear: frame %llu draw %llu, %s: mode %u, colour tile %u format %u, pitch %u %ux, mask %X, depth tile %u"
             " %s, depthcontrol %08X, stencil %08X, blend %08X, viewport terms %08X z %g/%g, clip control %08X,"
             " scissor %d,%d %ux%u, %u corners of %u dwords at %08X",
             (unsigned long long)g.frames, (unsigned long long)g.draws, what, r[gpu::RB_MODECONTROL] & 7,
             colour.BaseTile(), colour.Format(), surface.Pitch(), 1u << surface.MsaaSamples(), r[gpu::RB_COLOR_MASK],
             depthInfo.BaseTile(), gpu::DepthTargetFormatName(depthInfo.Format()), r[gpu::RB_DEPTHCONTROL],
             r[gpu::RB_STENCILREFMASK], r[gpu::RB_BLENDCONTROL0], r[gpu::PA_CL_VTE_CNTL],
             double(std::bit_cast<float>(r[gpu::PA_CL_VPORT_XSCALE + 4])),
             double(std::bit_cast<float>(r[gpu::PA_CL_VPORT_XSCALE + 5])), r[gpu::PA_CL_CLIP_CNTL],
             scissor.offset.x, scissor.offset.y, scissor.extent.width, scissor.extent.height, call.indexCount, stride,
             va);
        // From the draw's first vertex, which the chip counts from the vertex
        // index offset and holds between its bounds (vertex_window.h).
        const uint32_t first = vertex_window::Index(
            0, DrawIndexOffset(r), r[gpu::VGT_MIN_VTX_INDX], r[gpu::VGT_MAX_VTX_INDX]);
        for (uint32_t corner = 0; va && !call.indexed && stride && stride <= 16 && corner < std::min(call.indexCount, 12u);
             corner++)
        {
            uint32_t words[16]{};
            std::memcpy(words, guest::Base() + va + uint64_t(first + corner) * stride * 4, stride * 4);
            char line[400];
            int n = std::snprintf(line, sizeof line, "clear:   v%u", corner);
            for (uint32_t w = 0; w < stride; w++)
                n += std::snprintf(line + n, sizeof line - n, " %.9g",
                                   double(std::bit_cast<float>(__builtin_bswap32(words[w]))));
            LOGK("%s", line);
        }
    }

    // 1: the clearing rectangles; 2: every rectangle list in window coordinates. Up to 48 a run.
    bool TracingClears(uint32_t level)
    {
        if constexpr (!diag::kOn) return false;
        static const uint64_t asked = diag::Number("MW2_TRACE_CLEARS");
        static uint32_t told = 0;
        if (asked < level || !DiagnoseHere() || told >= 48) return false;
        told++;
        return true;
    }

    // The alpha function a draw is made with, 7 (always) for none: the title's when its alpha
    // test is on, and none in depth-only mode, where the console runs no pixel shader.
    //
    // Nothing is added to what the title set. World at War's palms have a depth prepass with
    // every colour channel masked, the test off and the function of the draws before it left
    // in the register; it cuts the leaves out by its program's own kill (waw-recomp#1), and
    // was once tested here under that left-over function, before that kill was built.
    uint32_t AlphaFunction(const gpu::RegisterFile& r, gpu::EdramMode mode)
    {
        if (mode == gpu::EdramMode::DepthOnly) return 7;
        const gpu::ColorControl control{ r[gpu::RB_COLORCONTROL] };
        return control.AlphaTest() ? control.AlphaFunc() : 7;
    }

    // Whether a draw leaves no colour behind, whatever its pixel shader
    // computes. In depth-only mode the console runs no pixel shader at all.
    // With every channel masked it runs one, and that still decides which
    // pixels there are when it kills some, when the alpha test or alpha to
    // coverage reads what it wrote, and when it writes the depth itself or
    // memory: such a draw keeps its shader.
    bool WritesNoColour(const gpu::RegisterFile& r, gpu::EdramMode mode, const shader::Translation& pixel)
    {
        if (mode == gpu::EdramMode::DepthOnly) return true;
        if (r[gpu::RB_COLOR_MASK] & 0xF) return false;
        const gpu::ColorControl control{ r[gpu::RB_COLORCONTROL] };
        return !pixel.kills && !pixel.writesDepth && !pixel.writesMemory && !control.AlphaToMask() &&
               AlphaFunction(r, mode) == 7;
    }

    bool ColourOnlyFrameDraw(const gpu::RegisterFile& r, uint32_t pitch, uint32_t samples,
                             const shader::Translation& pixel)
    {
#if !defined(COD4_TITLE) || defined(COD4_TITLE_MP)
        return false;
#endif
        if (pitch != g.maliFramePitch || samples || pixel.writesDepth) return false;
        const gpu::DepthControl depth{ r[gpu::RB_DEPTHCONTROL] };
        // The format also determines the units of depth bias, even with
        // depth testing off: don't remove it from a draw that asks for bias.
        const gpu::ModeCntl mode{ r[gpu::PA_SU_SC_MODE_CNTL] };
        return !depth.ZEnable() && !depth.ZWrite() && !depth.StencilEnable() &&
               !mode.PolyOffsetFront() && !mode.PolyOffsetBack() && !mode.PolyOffsetPara();
    }

    // Why the shaders an object was drawn with, `beforeVertex` and
    // `beforePixel`, cannot be drawn in place of this draw's, or null when
    // they can. They read the vertex constants and fetch window written
    // again for them, and the pixel constants, booleans, loop counts and
    // texture fetch constants of the object's last draw (State::Drawn), so
    // any slots they sample are theirs, those this draw's shaders do not
    // sample too (the held weapon's old pair samples one more as its
    // lighting changes). They fetch the vertices as this draw's vertex
    // shader does, from the same slots with the same strides (the object's
    // own buffers, read as before), and decide the same pixels and targets.
    const char* NoStandIn(const shader::Translation& beforeVertex, const shader::Translation& beforePixel,
                          const shader::Translation& vertex, const shader::Translation& pixel)
    {
        if (beforeVertex.writesMemory || beforePixel.writesMemory || vertex.writesMemory || pixel.writesMemory)
            return "one of them writes memory";
        if (!std::equal(std::begin(beforeVertex.vertexFetchSubs), std::end(beforeVertex.vertexFetchSubs),
                        std::begin(vertex.vertexFetchSubs)) ||
            !std::equal(std::begin(beforeVertex.vertexFetchTexels), std::end(beforeVertex.vertexFetchTexels),
                        std::begin(vertex.vertexFetchTexels)) ||
            !std::equal(std::begin(beforeVertex.vertexFetchStride), std::end(beforeVertex.vertexFetchStride),
                        std::begin(vertex.vertexFetchStride)))
            return "they fetch the vertices otherwise";
        if (beforePixel.kills != pixel.kills) return "one of them kills pixels";
        if (beforePixel.writesDepth != pixel.writesDepth) return "one of them writes the depth";
        if (beforePixel.colourMask != pixel.colourMask) return "they write other targets";
        return nullptr;
    }

    // The last draw of object `id` in the frame before this one
    // (State::drawn), or null when it was not drawn in it.
    const State::Drawn* DrawnBefore(uint64_t id)
    {
        State::DrawnFrame& before = g.drawn[g.drawnNow ^ 1];
        if (before.draws.empty()) return nullptr;
        if (before.index.empty())
        {
            before.index.assign(std::bit_ceil(before.draws.size() * 2), 0);
            const size_t mask = before.index.size() - 1;
            for (uint32_t draw = 0; draw < before.draws.size(); draw++)
            {
                const uint64_t object = before.draws[draw].id;
                size_t place = (object >> 32) & mask;
                while (before.index[place] && before.draws[before.index[place] - 1].id != object)
                    place = (place + 1) & mask;
                before.index[place] = draw + 1;
            }
        }
        const size_t mask = before.index.size() - 1;
        for (size_t place = (id >> 32) & mask; before.index[place]; place = (place + 1) & mask)
            if (before.draws[before.index[place] - 1].id == id) return &before.draws[before.index[place] - 1];
        return nullptr;
    }

    // A draw's pipeline, named: its shaders, the formats and sample count of
    // the targets it is drawn into, its topology, and what the registers say
    // of the blend and the write mask (and, where they are not set per draw,
    // of the depth and stencil tests and the culling). One naming for the
    // draw (DrawInSlot) and for the draw foreseen (vk::renderer::Foresee), so
    // that what is built ahead is what is then asked for.
    struct Named
    {
        PipelineKey key;
        // What the draw sets per draw, and what its pipeline is recorded with.
        uint32_t depthControl = 0, modeCntl = 0;
        // It leaves no colour behind: its pipeline is the vertex shader's alone.
        bool noColour = false;
    };
    Named NameOf(const gpu::RegisterFile& r, uint64_t vertexShader, uint64_t pixelShader, bool depthOnly,
                 VkFormat colourFormat, VkFormat depthFormat, VkSampleCountFlagBits samples,
                 VkPrimitiveTopology topology)
    {
        Named named;
        PipelineKey& key = named.key;
        key.vertexShader = vertexShader;
        key.pixelShader = depthOnly ? NoPixelHash() : pixelShader;
        key.colourFormat = uint32_t(colourFormat);
        key.depthFormat = uint32_t(depthFormat);
        key.topology = uint32_t(topology);
        // A shader writing nothing and a depth test rejecting everything leave the
        // same surface behind; MW2_NO_DEPTH_TEST tells them apart in one run.
        static const bool noDepth = diag::Flag("MW2_NO_DEPTH_TEST");
        named.depthControl = noDepth ? 0 : r[gpu::RB_DEPTHCONTROL];
        named.modeCntl = r[gpu::PA_SU_SC_MODE_CNTL];
        // One colour target, so four bits of the mask; and with none of them
        // set the blend says nothing, so such a draw's pipeline is made with
        // one blend (the title's prepass shaders came with two).
        key.colourMask = depthOnly ? 0 : r[gpu::RB_COLOR_MASK] & 0xF;
        named.noColour = DepthOnlyPipelines() && !key.colourMask;
        key.blendControl = named.noColour ? kPassThroughBlend : r[gpu::RB_BLENDCONTROL0];
        key.samples = samples;
        if (vk::pipeline::LegacyMode())
        {
            key.depthControl = named.depthControl;
            key.modeCntl = named.modeCntl;
        }
        return named;
    }

    // The surface a clearing rectangle is drawn into (DrawInSlot has why):
    // where the half before it went when it is the wide half of a pair, else
    // the one of its row with the lowest sample count that is there, or the
    // one its registers name. `half` is the clearing rectangle before this one
    // in the caller's order and becomes this one, `draw` this one's place in
    // that order. One answer for the draw (State::clearHalf, State::draws) and
    // for the draw foreseen (vk::renderer::Foresee, with State::Ahead's own),
    // whose pipeline has that surface's sample count.
    struct ClearedSurface
    {
        uint32_t pitch, samples;
        // The lowest sample count's surface of the row, and whether the half
        // before this one decided in its place.
        uint32_t lowestPitch, lowestSamples;
        bool paired;
    };
    ClearedSurface SurfaceOfClear(const gpu::RegisterFile& r, State::ClearHalf& half, uint64_t draw)
    {
        const gpu::SurfaceInfo surface{ r[gpu::RB_SURFACE_INFO] };
        const gpu::ColorInfo colour{ r[gpu::RB_COLOR_INFO] };
        const gpu::DepthInfo depthInfo{ r[gpu::RB_DEPTH_INFO] };
        ClearedSurface use{ surface.Pitch(), surface.MsaaSamples(), surface.Pitch(), surface.MsaaSamples(), false };
        const uint32_t row = surface.Pitch() << surface.MsaaSamples();
        const uint32_t format = uint32_t(ColourFormatFor(colour.Format()));
        // A surface with one sample a pixel is described at 4x too, at half
        // its pitch: 4x doubles the columns as well as the rows. A title's
        // split screen clears the surface its half-size effects are drawn
        // into so (pitch 560 at 1x, 280 at 4x); left to an image of its
        // own, the clear never reached the surface, and each view was what
        // the effects of every frame so far had added up to: white.
        const auto sameRow = [&](uint32_t pitch, uint32_t samples) {
            return (pitch << samples) == row ||
                   (samples == 0 && surface.MsaaSamples() == 2 && pitch == surface.Pitch() * 2);
        };
        for (const auto& [key, target] : g.targets)
            if (!key.depth && key.baseTile == colour.BaseTile() && key.format == format &&
                key.samples < use.lowestSamples && sameRow(key.pitch, key.samples) &&
                key.scale == PassScale(r[gpu::RB_DEPTH_INFO], key.samples))
            {
                use.lowestPitch = key.pitch;
                use.lowestSamples = key.samples;
            }
        use.paired = half.draw + 1 == draw && half.colourTile == colour.BaseTile() &&
                     half.depthTile == depthInfo.BaseTile() && half.format == format &&
                     half.samples < surface.MsaaSamples() && sameRow(half.pitch, half.samples);
        use.pitch = use.paired ? half.usedPitch : use.lowestPitch;
        use.samples = use.paired ? half.usedSamples : use.lowestSamples;
        if (use.samples == 0 && (use.pitch << use.samples) != row)
        {
            static bool said = false;
            if (!said)
            {
                said = true;
                LOGI("renderer: a 4x clear of pitch %u at tile %u is drawn into the 1x surface of"
                     " pitch %u there", surface.Pitch(), colour.BaseTile(), use.pitch);
            }
        }
        half = { draw, colour.BaseTile(), depthInfo.BaseTile(), format, surface.Pitch(),
                 surface.MsaaSamples(), use.pitch, use.samples };
        return use;
    }

    // A rectangle list in window coordinates drawn with the title's clipping
    // off (PA_CL_CLIP_CNTL): it is drawn with its vertex program's depth
    // clamped (bindings::UnclippedProgram; DrawInSlot has why). One answer
    // for the draw and for the draw foreseen, whose pipeline is that
    // program's.
    bool DrawnUnclipped(const gpu::RegisterFile& r, uint32_t primitive)
    {
        const gpu::ViewportControl viewportControl{ r[gpu::PA_CL_VTE_CNTL] };
        return primitive == 8 && !viewportControl.XScale() && !viewportControl.YScale() &&
               (r[gpu::PA_CL_CLIP_CNTL] & 0x10000);
    }

    // The temporary the title has the console put a pixel program's
    // generated parameter in for this draw (SQ_PROGRAM_CNTL bit 18,
    // SQ_CONTEXT_MISC bits 8 to 15), where the program reads that temporary
    // and is run at all (not in depth-only mode); kNoParamGen for any other
    // draw, whose program is the one without. One answer for the draw and
    // for the draw foreseen, as DrawnUnclipped's.
    uint32_t ParamGenOf(const gpu::RegisterFile& r, uint32_t interpolatorMask)
    {
        if (!g.paramGen || !(r[gpu::SQ_PROGRAM_CNTL] >> 18 & 1) ||
            gpu::EdramMode(r[gpu::RB_MODECONTROL] & 7) != gpu::EdramMode::ColorDepth)
            return shader::kNoParamGen;
        const uint32_t reg = r[gpu::SQ_CONTEXT_MISC] >> 8 & 0xFF;
        return reg < 16 && (interpolatorMask >> reg & 1) ? reg : shader::kNoParamGen;
    }

    // A pixel program a cache's note says is superseded, drawn with the
    // generated parameter: the program with it, found without making the one
    // without (superseded_records.h). Null where the note does not answer
    // (no note, a read-back, or the draw does not ask for it), and the draw
    // goes the way it always went. `paramGen`: the temporary.
    const Shader* PixelFromNote(const gpu::RegisterFile& r, const DrawCall& call, uint64_t& pixelName, uint32_t& paramGen)
    {
        uint32_t mask = 0;
        if (!vk::renderer::detail::SupersededMask(call.pixelHash, mask)) return nullptr;
        const uint32_t reg = ParamGenOf(r, mask);
        if (reg == shader::kNoParamGen) return nullptr;
        const uint64_t name = bindings::ParamGenProgram(call.pixelHash, reg);
        const Shader* generated = ShaderFor(shader::Type::Pixel, name, call.pixelCode, call.pixelWords);
        if (!generated) return nullptr;
        pixelName = name;
        paramGen = reg;
        return generated;
    }

    // MW2_TRACE_PARAM_GEN: each pixel program a draw asks the generated
    // parameter for, once for each temporary, primitive and mode it is asked
    // with: which of a title's programs read the pixel's position.
    void TraceParamGen(const gpu::RegisterFile& r, const DrawCall& call, const shader::Translation& pixel)
    {
        static const bool traced = diag::Flag("MW2_TRACE_PARAM_GEN");
        if (!traced || !(r[gpu::SQ_PROGRAM_CNTL] >> 18 & 1)) return;
        const uint32_t reg = r[gpu::SQ_CONTEXT_MISC] >> 8 & 0xFF, mode = r[gpu::RB_MODECONTROL] & 7;
        static std::unordered_set<uint64_t> told;
        const uint64_t key = call.pixelHash ^ uint64_t(reg) << 56 ^ uint64_t(call.primitive) << 48 ^ uint64_t(mode) << 44;
        if (told.size() >= 8192 || !told.insert(key).second) return;
        const gpu::SurfaceInfo surface{ r[gpu::RB_SURFACE_INFO] };
        const char* primitive = gpu::PrimitiveName(call.primitive);
        LOGI("param gen: pixel %016llX (vertex %016llX) is asked for with it in r%u, %s, %s, pitch %u %ux;"
             " the program %s that temporary", (unsigned long long)call.pixelHash,
             (unsigned long long)call.vertexHash, reg, primitive ? primitive : "unknown primitive",
             gpu::EdramModeName(gpu::EdramMode(mode)), surface.Pitch(), 1u << surface.MsaaSamples(),
             reg < 16 && (pixel.interpolatorMask >> reg & 1) ? "reads" : "does not read");
    }
}

void vk::renderer::detail::DrawInSlot(const gpu::RegisterFile& r, const DrawCall& call, bool& full)
{
    // The draw's set-up: its shaders, and the pass and targets that go with it.
    const auto setupFrom = Timing() ? std::chrono::steady_clock::now()
                                    : std::chrono::steady_clock::time_point{};

    const VkPrimitiveTopology topology = TopologyFor(call.primitive);
    if (topology == VK_PRIMITIVE_TOPOLOGY_MAX_ENUM) { Skip("primitive type"); return; }

    gpu::detail::SetCurrentDrawStage("Draw_ShaderFor");
    const Shader* vertex = ShaderFor(shader::Type::Vertex, call.vertexHash,
                                     call.vertexCode, call.vertexWords);
    uint64_t pixelName = call.pixelHash;
    uint32_t paramGen = shader::kNoParamGen;
    const Shader* pixel = PixelFromNote(r, call, pixelName, paramGen);
    const bool fromNote = pixel != nullptr;
    if (!fromNote) pixel = ShaderFor(shader::Type::Pixel, call.pixelHash, call.pixelCode, call.pixelWords);
    if (!vertex || !pixel) { Skip("shader not translated"); return; }
    // A pixel program whose draws read a copy back through the console's
    // gamma curve is drawn with the one built to undo the curve in those
    // slots (bindings::ReadBackProgram); were that one not usable, with its
    // own, which reads the copy through the sRGB view.
    if (!fromNote && pixel->readBack)
    {
        const uint64_t name = bindings::ReadBackProgram(call.pixelHash, pixel->readBack);
        if (const Shader* undoes = ShaderFor(shader::Type::Pixel, name, call.pixelCode, call.pixelWords))
        {
            pixel = undoes;
            pixelName = name;
        }
    }
    // And one that reads the generated parameter, with the one built to
    // find it in the temporary the title names (bindings::ParamGenProgram).
    if (!fromNote)
    {
        if constexpr (diag::kOn) TraceParamGen(r, call, pixel->translation);
        paramGen = ParamGenOf(r, pixel->translation.interpolatorMask);
        if (paramGen != shader::kNoParamGen)
        {
            const uint64_t name = bindings::ParamGenProgram(pixelName, paramGen);
            if (const Shader* generated = ShaderFor(shader::Type::Pixel, name, call.pixelCode, call.pixelWords))
            {
                pixel = generated;
                pixelName = name;
            }
            else paramGen = shader::kNoParamGen;
        }
    }
    // A vertex program that samples a texture: barriers name its stage from
    // here on (State::readStages).
    if (vertex->translation.textureMask && g.readStages != kShaderStages)
    {
        g.readStages = kShaderStages;
        vk::textures::ReadBy(g.readStages);
        LOGI("renderer: a vertex program samples a texture; barriers name the vertex stage too from here on");
    }
    // A program that discards nothing of its own, drawn with the alpha test
    // off or `always` (or in depth-only mode, where the test is not run), is
    // drawn with the one built without the test (bindings::UntestedProgram)
    // where the device is given those (State::untestedPrograms).
    if (g.untestedPrograms)
    {
        const bool tested = AlphaFunction(r, gpu::EdramMode(r[gpu::RB_MODECONTROL] & 7)) != 7;
        if (pixel->translation.kills) PassTimesCount("draws of a pixel program with a kill of its own");
        else if (tested) PassTimesCount("draws with the alpha test on");
        else
        {
            PassTimesCount("draws with the alpha test off, their program built without it");
            const uint64_t name = bindings::UntestedProgram(pixelName);
            if (const Shader* plain = ShaderFor(shader::Type::Pixel, name, call.pixelCode, call.pixelWords))
            {
                pixel = plain;
                pixelName = name;
            }
        }
    }
    for (uint32_t watched = 0; watched < g.watchedShaderCount; watched++)
    {
        State::WatchedShader& shader = g.watchedShaders[watched];
        if (shader.hash != call.pixelHash) continue;
        shader.asked++;
        const uint32_t base = std::min(gpu::ConstantWindow{ r[gpu::SQ_PS_CONST] }.Base(), 256u);
        for (uint32_t row = 0; row < 4; row++)
            std::memcpy(shader.constants + row * 4,
                        &r.values[gpu::kConstantBaseAlu + (base + g.watchedConstants[row]) * 4], 16);
    }

    VkRect2D scissor{};
    ScissorOf(r, scissor);
    if (!scissor.extent.width || !scissor.extent.height) { Skip("empty scissor"); return; }

    const gpu::SurfaceInfo surface{ r[gpu::RB_SURFACE_INFO] };
    const gpu::ColorInfo colour{ r[gpu::RB_COLOR_INFO] };
    const gpu::DepthInfo depthInfo{ r[gpu::RB_DEPTH_INFO] };
    const gpu::DepthControl depthState{ r[gpu::RB_DEPTHCONTROL] };
    const gpu::ViewportControl viewportControl{ r[gpu::PA_CL_VTE_CNTL] };
    const gpu::EdramMode edramMode = gpu::EdramMode(r[gpu::RB_MODECONTROL] & 7);
    if (!surface.Pitch()) { Skip("no surface pitch"); return; }

    // A draw that writes no colour is drawn with a pixel shader that does
    // nothing and one blend and mask, whatever the title left loaded. The
    // pipeline is then the vertex shader's alone. Named after the leftovers
    // it was a new pipeline at every change of them: under
    // MW2_ASYNC_PIPELINES the sun's shadow casters and the depth prepass
    // were skipped for the frames it compiled in, and the models drawn
    // against that prepass with them.
    const bool depthOnly = DepthOnlyPipelines() && WritesNoColour(r, edramMode, pixel->translation);
    if (depthOnly)
    {
        pixel = ShaderFor(shader::Type::Pixel, NoPixelHash(), vk::shaders::kNoPixelCode,
                          std::size(vk::shaders::kNoPixelCode));
        if (!pixel) { Skip("shader not translated"); return; }
    }

    // MW2 clears EDRAM by drawing rectangles with the depth test ALWAYS, depth
    // writes on and the viewport transform off (see ClearAliasedDepth).
    const bool clearRectangles = call.primitive == 8 && depthState.ZWrite() &&
                                 depthState.ZFunc() == 7 &&
                                 !viewportControl.XScale() && !viewportControl.YScale();
    // Modern Warfare 2 and 3 set the scene's stencil once a frame the same
    // way: a rectangle with the viewport transform off over all 1,728 rows of
    // the surface, the stencil written whatever it held, no depth test and
    // no colour. Under tight passes it is drawn like a clearing rectangle,
    // over the rows anything else reaches (below): counted as a draw it
    // made every instance over the scene's surfaces load and store four
    // times the rows the scene has.
    const bool stencilRectangle = call.primitive == 8 && depthState.StencilEnable() && !depthState.ZEnable() &&
                                  depthState.StencilFunc() == 7 &&
                                  !viewportControl.XScale() && !viewportControl.YScale() &&
                                  WritesNoColour(r, edramMode, pixel->translation);

    // The depth-only form. Answered before the targets are sized, because the
    // rectangle's scissor is left at its reset value -- 8192 square -- and
    // letting that decide how tall a surface is makes every depth buffer in the
    // frame the largest one this runtime allows.
    //
    // Not every such rectangle empties EDRAM. D3D's Clear of part of a depth
    // surface is drawn the same way -- the tiles it covers whole as one
    // rectangle of a surface half as wide at 4x, the columns and rows round
    // them as strips of the surface itself -- and with the depth it was asked
    // for. Advanced Warfare writes the nearest depth so into the middle of the
    // sun's far shadow map, the part the near map is read for, to have the
    // casters there fail the depth test: once in the pass' command buffer
    // before the casters, and once more after the buffer has run, before the
    // casters a worker did not get to record, which the title then draws
    // itself. Answered by emptying every depth image, the second emptied the
    // map the buffer's casters had just been drawn into: the far shadows were
    // those of the casters drawn after it, none in most frames and all of
    // them in a frame whose buffer was not ready, and they came and went with
    // the workers' timing. Such a rectangle is left undrawn: a depth other
    // than the cleared one, in columns short of the row's ends, where a depth
    // surface is. The casters are then drawn into that part too, which costs
    // their fill and changes nothing the title reads. Advanced Warfare only:
    // the other titles' frames have not been looked at for such rectangles
    // with their sun shadows on, and what one of theirs means is not known.
    const auto masksDepthSurface = [&] {
#if defined(AW_TITLE)
        if (call.indexed || call.indexCount < 3) return false;
        const uint32_t slot = uint32_t(std::countr_zero(vertex->translation.vertexFetchPairs[0]));
        const uint32_t stride = slot < 32 ? vertex->translation.vertexFetchStride[slot] : 0;
        const uint32_t* fetch = &r.values[gpu::kConstantBaseFetch + (slot & 31) * 2];
        const uint32_t va = stride >= 3 && (fetch[0] & 3) == 3 ? kernel::FromPhysical(fetch[0] & ~3u) : 0;
        if (!va || ((fetch[1] >> 2) & 0xFFFFFF) < call.indexCount * stride) return false;
        const bool surfaceThere = std::any_of(g.targets.begin(), g.targets.end(), [&](const auto& entry) {
            return entry.first.depth && entry.first.baseTile == depthInfo.BaseTile();
        });
        if (!surfaceThere) return false;
        float left = 1e30f, right = -1e30f;
        bool cleared = true;
        for (uint32_t corner = 0; corner < call.indexCount; corner++)
        {
            uint32_t words[3];
            std::memcpy(words, guest::Base() + va + corner * stride * 4, sizeof words);
            const float x = std::bit_cast<float>(__builtin_bswap32(words[0]));
            cleared &= words[2] == 0;
            left = std::min(left, x); right = std::max(right, x);
        }
        return !cleared && left > 0.0f && right < float(surface.Pitch());
#else
        return false;
#endif
    };
    if (clearRectangles && edramMode == gpu::EdramMode::DepthOnly && masksDepthSurface())
    {
        Skip("depth written into part of a surface");
        return;
    }
    if (clearRectangles && edramMode == gpu::EdramMode::DepthOnly)
    {
        if (!BeginFrame()) { Skip("no command buffer"); return; }
        const bool traced = TracingClears(1);
        if (traced) TraceRectangles(r, call, vertex->translation, "depth-only clear");
        ClearAliasedDepth(depthInfo.BaseTile());
        // What the rectangle leaves in the tiles, for a colour surface that
        // lives in them (ClearAliasedColour). The depth is the rectangle's
        // own: D3D's shader for it passes the position through, three floats
        // at the start of each vertex.
        const gpu::StencilRefMask stencil{ r[gpu::RB_STENCILREFMASK] };
        const uint32_t slot = uint32_t(std::countr_zero(vertex->translation.vertexFetchPairs[0]));
        const uint32_t stride = slot < 32 ? vertex->translation.vertexFetchStride[slot] : 0;
        const uint32_t* fetch = &r.values[gpu::kConstantBaseFetch + (slot & 31) * 2];
        const uint32_t va = stride >= 3 && (fetch[0] & 3) == 3 ? kernel::FromPhysical(fetch[0] & ~3u) : 0;
        // Its three corners, from the draw's first vertex: the buffer's, but
        // under a vertex index offset the chip clamps to its bounds
        // (vertex_window.h).
        const uint32_t first = vertex_window::Index(
            0, DrawIndexOffset(r), r[gpu::VGT_MIN_VTX_INDX], r[gpu::VGT_MAX_VTX_INDX]);
        if (va && call.indexCount == 3 && !call.indexed && depthInfo.Format() == 0 &&
            ((fetch[1] >> 2) & 0xFFFFFF) >= uint64_t(first + 3) * stride &&
            depthState.StencilEnable() && depthState.StencilFunc() == 7 &&
            depthState.StencilZPass() == 2 && stencil.WriteMask() == 0xFF)
        {
            float left = 1e30f, top = 1e30f, right = -1e30f, bottom = -1e30f, z = 0.0f;
            for (uint32_t corner = 0; corner < 3; corner++)
            {
                uint32_t words[3];
                std::memcpy(words, guest::Base() + va + uint64_t(first + corner) * stride * 4, sizeof words);
                const float x = std::bit_cast<float>(__builtin_bswap32(words[0]));
                const float y = std::bit_cast<float>(__builtin_bswap32(words[1]));
                z = std::bit_cast<float>(__builtin_bswap32(words[2]));
                left = std::min(left, x); right = std::max(right, x);
                top = std::min(top, y); bottom = std::max(bottom, y);
            }
            if (viewportControl.ZScale()) z *= std::bit_cast<float>(r[gpu::PA_CL_VPORT_XSCALE + 4]);
            if (viewportControl.ZOffset()) z += std::bit_cast<float>(r[gpu::PA_CL_VPORT_XSCALE + 5]);
            // A tile is 80 samples by 16; 2x doubles the rows, 4x the columns too. The
            // rectangle is from the surface's first sample; how far it reaches is the
            // part of a colour image there it clears (D3D's Clear of a surface that is
            // not a whole number of tiles covers the whole ones so).
            const uint32_t wide = surface.MsaaSamples() == 2 ? 1 : 0, tall = surface.MsaaSamples() ? 1 : 0;
            const uint32_t tilesPerRow = ((surface.Pitch() << wide) + 79) / 80;
            if (left <= 0.0f && top <= 0.0f && right > 0.0f && bottom > 0.0f && bottom <= 8192.0f)
            {
                const uint32_t across = uint32_t(std::min(right, float(surface.Pitch()))) << wide;
                const uint32_t down = uint32_t(bottom) << tall;
                const uint32_t depth = uint32_t(std::lround(double(std::clamp(z, 0.0f, 1.0f)) * 0xFFFFFF));
                const AliasedClears cleared =
                    ClearAliasedColour(depthInfo.BaseTile(), tilesPerRow, across, down,
                                       right >= float(surface.Pitch()), depth << 8 | stencil.Reference());
                g.coloursClearedWhole += cleared.whole;
                g.coloursClearedAnew += cleared.anew;
                g.coloursClearedInPart += cleared.part;
                if (traced)
                    LOGK("clear:   %08X over %ux%u samples: %u colour image(s) there cleared whole, %u in part",
                         depth << 8 | stencil.Reference(), across, down, cleared.whole, cleared.part);
            }
        }
        Skip("EDRAM depth clear");
        return;
    }

    // The colour-and-depth form comes in pairs that describe one row of EDRAM
    // two ways: the bulk of it as a surface half as wide with twice the sample
    // count, the columns left over at the surface's own count, because a tile
    // is eighty samples wide and a surface is not a whole number of tiles. On
    // the console the pair covers the row exactly once.
    //
    // A target here is an image per sample count, so the wide half would land
    // in an image nothing else draws into, and the world surface would be
    // cleared over the sixty-four columns the other half names and nowhere
    // else. Both halves span the same row of EDRAM, and the rectangle carries
    // clip coordinates its own shader normalised by its own pitch, so drawing
    // it into the surface the world uses, with that surface's viewport, puts it
    // over exactly the columns it names on the hardware. That surface is the
    // one with the *lowest* sample count: the idiom doubles the count to halve
    // the pitch.
    //
    // Unless the half before it says otherwise. The pair is two consecutive
    // draws, the columns left over first, and those name the surface the
    // title is clearing: World at War's scene is 2x at tile 0 with pitch 1040,
    // where its shadow maps' 1x surface of the same pitch also is, and the
    // wide half of the scene's clear went into the shadow maps' (a rendering
    // instance a frame over a surface nothing reads, with a depth image made
    // for it alone) while the scene's own was cleared over its last
    // sixty-four columns. The wide half goes where the half before it went.
    uint32_t usePitch = surface.Pitch();
    uint32_t useSamples = surface.MsaaSamples();
    uint32_t lowestPitch = usePitch, lowestSamples = useSamples;
    bool paired = false;
    if (clearRectangles && g.clearHalf.draw == g.draws)
    {
        // Made again in the next slot (Draw): where it was going.
        usePitch = g.clearHalf.usedPitch;
        useSamples = g.clearHalf.usedSamples;
    }
    else if (clearRectangles)
    {
        const ClearedSurface into = SurfaceOfClear(r, g.clearHalf, g.draws);
        usePitch = into.pitch;
        useSamples = into.samples;
        lowestPitch = into.lowestPitch;
        lowestSamples = into.lowestSamples;
        paired = into.paired;
        if (paired)
        {
            g.clearsPaired++;
            if (usePitch != lowestPitch || useSamples != lowestSamples) g.clearsPairedElsewhere++;
        }
    }

    // MW2_TRACE_CLEARS=1: what each clearing rectangle names and where it goes; =2: every
    // rectangle list in window coordinates (the strips D3D's Clear draws round the tiles it
    // clears whole are such, in colour).
    if (clearRectangles ? TracingClears(1)
                        : call.primitive == 8 && !viewportControl.XScale() && !viewportControl.YScale() &&
                          TracingClears(2))
    {
        TraceRectangles(r, call, vertex->translation, clearRectangles ? "colour+depth clear" : "rectangles");
        if (clearRectangles && paired && (usePitch != lowestPitch || useSamples != lowestSamples))
            LOGK("clear:   drawn into pitch %u %ux, where the half before it went (the lowest sample count's"
                 " surface of the row: pitch %u %ux)", usePitch, 1u << useSamples, lowestPitch, 1u << lowestSamples);
        else if (clearRectangles)
            LOGK("clear:   drawn into pitch %u %ux%s", usePitch, 1u << useSamples,
                 paired ? ", where the half before it went" : "");
    }

    // A surface has a pitch but no height: how tall it is only shows in the region
    // the draws cover. Clamped, because a scissor left at its reset value asks for
    // a target taller than any display.
#if defined(MW2_ANDROID) || defined(__ANDROID__)
    // A phone's memory: half the desktop's limit each way, and never taller
    // than the rows of EDRAM left below the surface's base tile.
    const uint32_t maxTiles = (2048u > colour.BaseTile()) ? (2048u - colour.BaseTile()) : 0u;
    const uint32_t tilesPerRow = (usePitch + 79u) / 80u;
    const uint32_t maxEdramLines = tilesPerRow ? ((maxTiles / tilesPerRow) * 16u) : 2048u;
    const uint32_t maxWidth = 2048u;
    const uint32_t maxHeight = std::min(2048u, std::max(32u, maxEdramLines));
#else
    const uint32_t maxWidth = 4096u, maxHeight = 4096u;
#endif
    const uint32_t width = std::min(usePitch, maxWidth);
    const uint32_t asked = uint32_t(scissor.offset.y) + scissor.extent.height;
    uint32_t colourHeight = std::clamp(asked, 32u, maxHeight), depthHeight = colourHeight;

    // The shadow maps' scale or the frame's, for both targets.
    const uint32_t passScale = PassScale(r[gpu::RB_DEPTH_INFO], useSamples);
    const TargetKey colourKey{ colour.BaseTile(), usePitch, uint32_t(ColourFormatFor(colour.Format())),
                               useSamples, false, passScale };
    const TargetKey depthKey = DepthKey(depthInfo.BaseTile(), uint32_t(g.depthFormat), useSamples, passScale);
    // A scissor at its reset value says nothing of the surface's height,
    // and a draw under one is drawn into the surface as it is: as tall as
    // the draws with a scissor made it and the resolves have read of it,
    // or as its partner in this pass where it is new. Advanced Warfare
    // draws its blur passes so, rectangles in window coordinates, into a
    // surface 150 rows tall: grown to the limit, each of the eight passes a
    // frame loaded and stored two attachments of 2048 rows for them.
    if (asked > maxHeight)
    {
        const Target* const hasColour = FindTarget(colourKey);
        const Target* const hasDepth = FindTarget(depthKey);
        const auto rows = [&](const Target* target) {
            return std::clamp(std::max(target->height, target->rowsRead), 32u, maxHeight);
        };
        if (hasColour) colourHeight = rows(hasColour);
        if (hasDepth) depthHeight = rows(hasDepth);
        if (hasColour && !hasDepth) depthHeight = colourHeight;
        if (hasDepth && !hasColour) colourHeight = depthHeight;
    }
    // A shadow map's surface is as tall as the title made it. The title also
    // draws a stencil rectangle into it in depth-only mode with the scissor
    // at its 8192 reset value, which would make it 4096 tall: at the shadow
    // maps' scale, twice the memory for rows nothing reads.
    if (passScale != g.scale)
    {
        colourHeight = std::min(colourHeight, shadows::SurfaceHeight());
        depthHeight = std::min(depthHeight, shadows::SurfaceHeight());
    }

    gpu::detail::SetCurrentDrawStage("Draw_EnsureTarget");
    Target* colourTarget = EnsureTarget(colourKey, width, colourHeight, colour.Format());
    Target* depthTarget = EnsureTarget(depthKey, width, depthHeight, depthInfo.Format());
    if (!colourTarget || !depthTarget) return;
    const bool colourOnly = ColourOnlyFrameDraw(r, surface.Pitch(), surface.MsaaSamples(), pixel->translation);
    // CoD4 brackets the frame with point draws that leave no pixels or
    // memory writes. Don't open a pass just for those; keep any points the
    // guest is counting in an occlusion query.
    if (colourOnly && edramMode == gpu::EdramMode::ColorDepth && !g.guestCounting &&
        topology == VK_PRIMITIVE_TOPOLOGY_POINT_LIST && !r[gpu::RB_COLOR_MASK] &&
        !vertex->translation.writesMemory && !pixel->translation.writesMemory)
    {
        PassTimesCount("inert frame-target points left undrawn");
        return;
    }

    // A draw that writes no colour, in an instance over its own depth
    // surface and a colour surface of the same shape, is drawn there, not
    // in one of its own: the title names another colour surface for the
    // depth-only draws it makes between the scene's (Modern Warfare 3: a
    // dozen a frame, and with them twenty-five instances over the scene's
    // surfaces where three would do), and each change of surface is every
    // tile of both stored and loaded again.
    TargetKey passColourKey = colourKey;
    if (g.depthOnlyStays && depthOnly && !clearRectangles && g.currentColour &&
        depthTarget->view == g.currentDepth && colourTarget->view != g.currentColour)
    {
        Target* const open = FindTarget(g.currentColourKey);
        if (open && open->view == g.currentColour && open->format == colourTarget->format &&
            open->samples == colourTarget->samples && open->scale == colourTarget->scale &&
            open->width == colourTarget->width && open->height == colourTarget->height &&
            g.currentColourKey.pitch == colourKey.pitch)
        {
            colourTarget = open;
            passColourKey = g.currentColourKey;
            PassTimesCount("draws that write no colour made in the instance open");
        }
    }

    if (!BeginFrame()) { Skip("no command buffer"); return; }

    // Both keys carry the surface's sample count, so the two agree unless a
    // depth image made under another count is reused; a framebuffer cannot mix
    // them.
    if (colourTarget->samples != depthTarget->samples) { Skip("sample counts differ"); return; }
    const uint32_t passWidth = std::min(colourTarget->width, depthTarget->width);
    const uint32_t passHeight = std::min(colourTarget->height, depthTarget->height);
    // A surface of the scene's is drawn in this frame's part of it
    // (renderer_scene.cpp), its depth with it: single-sampled ones that a
    // resolve can stretch out of, at the title's own size.
    const bool ofScene = g.scene.on && usePitch == g.scene.pitch && passScale == 1 &&
                         colourTarget->samples == VK_SAMPLE_COUNT_1_BIT && colourTarget->stretches &&
                         depthTarget->stretches;
    colourTarget->drawnWidth = depthTarget->drawnWidth = ofScene ? g.scene.drawnWidth : 0;
    colourTarget->drawnHeight = depthTarget->drawnHeight = ofScene ? g.scene.drawnHeight : 0;
    const VkImageView passDepth = colourOnly ? VK_NULL_HANDLE : depthTarget->view;
    if (colourTarget->view != g.currentColour || passDepth != g.currentDepth)
    {
        gpu::detail::SetCurrentDrawStage("Draw_BeginRendering");
        if (diag::kOn && TracePasses() && DiagnoseHere() && g.passFrames <= TracePasses())
            LOGK("pass: %ux%u colour at tile %u, %ux drawn %ux, mask %08X, depth %08X, mode %u,"
                 " scissor %d,%d %ux%u, after %llu draws; depth tile %u %ux, %llu draws,"
                 " cleared %s",
                 colourTarget->width, colourTarget->height, colour.BaseTile(),
                 1u << surface.MsaaSamples(), unsigned(colourTarget->samples), r[gpu::RB_COLOR_MASK],
                 r[gpu::RB_DEPTHCONTROL], unsigned(edramMode),
                 scissor.offset.x, scissor.offset.y, scissor.extent.width,
                 scissor.extent.height, (unsigned long long)g.drawsRecorded,
                 depthInfo.BaseTile(), unsigned(depthTarget->samples),
                 (unsigned long long)depthTarget->draws,
                 depthTarget->depthClearedIn == g.frames ? "this frame" : "not this frame");
        if (!colourOnly) depthTarget->depthEmpty = false;
        g.currentColourKey = passColourKey;
        BeginRendering(*colourTarget, colourOnly ? nullptr : depthTarget, passWidth, passHeight);
    }
    else if (g.passUnsure) ResumeRendering();

    if (Timing())
        g.setupNanoseconds += uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now() - setupFrom).count());

    // Before the constants, because the highest index in the run is what says how
    // much of the vertex buffer the fetch constants have to bring across. The
    // chip adds an offset to every index, read or counted, before the vertex
    // program has it (vertex_window.h): the vertices are the indices and that.
    DrawPlace place;
    const int32_t indexOffset = DrawIndexOffset(r);
    const uint32_t least = r[gpu::VGT_MIN_VTX_INDX], most = r[gpu::VGT_MAX_VTX_INDX];
    uint32_t lowestVertex = 0;
    uint32_t highestVertex = call.indexCount ? call.indexCount - 1 : 0;
    bool nonlinear = false;
    if (call.indexed)
    {
        if (!call.indexAddress || !call.indexCount) { Skip("indexed draw with no indices"); return; }
        Stopwatch indices(g.indexNanoseconds);
        place = WriteIndices(r, call.indexAddress, call.indexCount, call.index32,
                             lowestVertex, highestVertex);
        nonlinear = place.nonlinear;
        if (place.refused == kArenaFull) { full = true; return; }
        if (place.refused) { Skip(place.refused); return; }
    }
    else if (!vertex_window::Reach(lowestVertex, highestVertex, indexOffset, least, most))
        // The offset clamps or wraps the vertices the chip counts: they do not
        // map consecutively, so a draw without indices is given an index
        // buffer of the mapped vertices below (WriteCountedIndices).
        nonlinear = true;
    // The chip holds a vertex's index between two bounds the title sets and
    // wraps it through 24 bits, which is done here (vertex_window::Index):
    // counted where the offset is applied, so that a run says whether any draw
    // of its title depends on it.
    if constexpr (diag::kOn)
        if (g.indexOffset && nonlinear) g.drawsPastIndexBounds++;

    // Three vertices a rectangle, and the fourth corner is written into the arena
    // beside them: without it a clear covers the triangle it names and the rest of
    // the surface keeps what earlier frames left there.
    const uint32_t rectangles =
        (call.primitive == 8 && !call.indexed) ? call.indexCount / 3 : 0;
    if (call.primitive == 8 && !rectangles) { Skip("rectangle list this pass cannot expand"); return; }

    // Written again for the shaders an object had the frame before, when
    // they stand in for this draw's (below).
    ConstantOffsets constants =
        [&] { Stopwatch watch(g.constantsNanoseconds);
              return WriteConstants(r, vertex->translation, pixel->translation,
                                    lowestVertex, highestVertex, rectangles); }();
    if (!constants.ok) { full = true; return; }
    // From here to the first command recorded: the pipeline key, the texture
    // handles and the viewport.
    const auto stateFrom = Timing() ? std::chrono::steady_clock::now()
                                    : std::chrono::steady_clock::time_point{};

    // A rectangle list's indices are made here, over a copy of its vertices
    // that is its own and counts from nought. A draw without indices whose
    // vertices map consecutively counts them from its own first entry of the
    // draw table; one the offset clamps or wraps through 24 bits is given an
    // index buffer of the mapped vertices instead (WriteCountedIndices).
    if (!call.indexed)
    {
        place = rectangles ? WriteRectangleIndices(rectangles)
                : nonlinear ? WriteCountedIndices(r, call.indexCount, lowestVertex, highestVertex)
                            : PlaceInTable(highestVertex - lowestVertex, lowestVertex);
        if (place.refused == kArenaFull) { full = true; return; }
        if (place.refused) { Skip(place.refused); return; }
    }

    // Where the offset makes a draw's vertex mapping not a single sum -- it
    // clamps to the chip's bounds or wraps through its 24 bits -- the draw is
    // mapped per index (WriteIndices/WriteCountedIndices) and counted here, so
    // a run says which of its draws depend on the offset. MW2_TRACE_INDEX_WINDOWS
    // traces each such draw's offset, bounds and mapped vertex range.
    if constexpr (diag::kOn)
    {
        static const bool traceIndexWindows = diag::Flag("MW2_TRACE_INDEX_WINDOWS");
        if (traceIndexWindows && indexOffset)
            LOGI("index-window: draw=%llu frame=%llu offset=%d bounds=%u..%u vertices=%u..%u"
                 " %s%s",
                 (unsigned long long)g.draws, (unsigned long long)g.frames, indexOffset,
                 least, most, lowestVertex, highestVertex,
                 nonlinear ? "mapped per index" : "consecutive",
                 place.indexed ? " indexed" : " counted");
    }

    // MW2_TRACE_SHADER_VERTS=<hex> dumps what a draw actually hands the GPU: the
    // fetch constants after rewriting, the vertices they name, and the first
    // float constants. A sprite the title projects on the CPU carries its clip
    // positions in the vertex data itself, so "why is this quad a fifth of the
    // screen" is answered here, without a capture. MW2_TRACE_SHADER_CONSTANTS=1
    // adds every other float constant either program reads (`c` the vertex
    // window's, `p` the pixel window's); MW2_TRACE_SHADER_VERTS_MAX=<n> is how
    // many draws are told (24).
    const bool named = diag::kOn && TracedShaders().Names(call.vertexHash, call.pixelHash);
    if (named) g.vertsMatched++;
    static const uint64_t tracedMost = diag::kOn ? diag::Number("MW2_TRACE_SHADER_VERTS_MAX", 24) : 0;
    if (named && DiagnoseHere() && g.vertsTraced < tracedMost)
    {
        g.vertsTraced++;
        const auto viewportTerm = [&](uint32_t i) {
            return std::bit_cast<float>(r[gpu::PA_CL_VPORT_XSCALE + i]);
        };
        LOGK("verts: colour tile %u %ux %ux%u, depth tile %u, mask %08X, mode %u,"
             " depthcontrol %08X, %u rectangle(s), viewport scale/offset"
             " x %.1f/%.1f y %.1f/%.1f z %.4f/%.4f, scissor %d,%d %ux%u",
             colour.BaseTile(), 1u << surface.MsaaSamples(),
             colourTarget->width, colourTarget->height, depthInfo.BaseTile(),
             r[gpu::RB_COLOR_MASK], unsigned(edramMode), r[gpu::RB_DEPTHCONTROL],
             rectangles, viewportTerm(0), viewportTerm(1), viewportTerm(2), viewportTerm(3),
             viewportTerm(4), viewportTerm(5),
             scissor.offset.x, scissor.offset.y, scissor.extent.width, scissor.extent.height);
        if (g.vertsTraced == 1)
            LOGK("verts: the shader itself: %s",
                 shader::Describe(vertex->translation).c_str());
        LOGK("verts: %016llX/%016llX primitive %u, %u %sindices, vertices %u..%u",
             (unsigned long long)call.vertexHash, (unsigned long long)call.pixelHash,
             call.primitive, call.indexCount, call.indexed ? "" : "auto ",
             lowestVertex, highestVertex);
        const uint32_t window = std::min(gpu::ConstantWindow{ r[gpu::SQ_VS_CONST] }.Base(), 256u);
        const float* c = reinterpret_cast<const float*>(&r.values[gpu::kConstantBaseAlu + window * 4]);
        for (uint32_t row = 0; row < 8; row++)
            LOGK("verts:   c%-2u %9.4f %9.4f %9.4f %9.4f", row,
                 c[row * 4], c[row * 4 + 1], c[row * 4 + 2], c[row * 4 + 3]);
        if (diag::Flag("MW2_TRACE_SHADER_CONSTANTS"))
        {
            const auto rows = [&](const char* letter, const float* values, uint32_t from, uint32_t to) {
                for (uint32_t row = from; row < to; row++)
                    LOGK("verts:   %s%-3u %.9g %.9g %.9g %.9g", letter, row, double(values[row * 4]),
                         double(values[row * 4 + 1]), double(values[row * 4 + 2]), double(values[row * 4 + 3]));
            };
            rows("c", c, 8, std::min(vertex->translation.constantsRead, 256u - window));
            const uint32_t pixelWindow = std::min(gpu::ConstantWindow{ r[gpu::SQ_PS_CONST] }.Base(), 256u);
            rows("p", reinterpret_cast<const float*>(&r.values[gpu::kConstantBaseAlu + pixelWindow * 4]), 0,
                 std::min(pixel->translation.constantsRead, 512u - pixelWindow));
        }
        const uint32_t* fetch = reinterpret_cast<const uint32_t*>(ArenaAt(constants.fetch));
        for (uint32_t slot = 0; slot < 96; slot++)
        {
            // The arena holds only the pairs the programs read (WriteConstants).
            const uint32_t read = vertex->translation.fetchPairsRead[slot / 32] |
                                  pixel->translation.fetchPairsRead[slot / 32];
            if (!(read & (1u << (slot % 32)))) continue;
            const uint32_t* entry = fetch + slot * 4;
            if ((entry[0] & 3) != 3 || !entry[1]) continue;
            const uint32_t stride = vertex->translation.vertexFetchStride[slot];
            LOGK("verts:   fetch slot %u: arena %08X, %u dwords declared, stride %u",
                 slot, entry[0] & ~3u, (entry[1] >> 2) & 0xFFFFFF, stride);
            if (!stride || stride > 32) continue;
            // Past the last vertex by the rectangle count: the fourth corner of
            // each rectangle is written after the vertices the title gave, in a
            // copy that counts from nought.
            const uint32_t from = rectangles ? 0 : lowestVertex;
            const uint32_t last = (rectangles ? highestVertex - lowestVertex : highestVertex) + rectangles;
            for (uint32_t v = from; v <= last && v < from + 8; v++)
            {
                const uint32_t at = (entry[0] & ~3u) + v * stride * 4;
                if (at + stride * 4 > g.arenaBytes) break;
                // Hex as well as float: several of a vertex's dwords are packed
                // attributes, which read as floats are nonsense. The copy holds
                // the guest's big-endian bytes, or the host's where the
                // renderer exchanges them (shader::VertexOrder).
                const uint32_t* u = reinterpret_cast<const uint32_t*>(ArenaAt(at));
                char line[512];
                int n = std::snprintf(line, sizeof line, "verts:     v%-3u", v);
                for (uint32_t w = 0; w < stride && w < 8; w++)
                    n += std::snprintf(line + n, sizeof line - n, " %08X", u[w]);
                n += std::snprintf(line + n, sizeof line - n, "  |");
                for (uint32_t w = 0; w < stride && w < 4; w++)
                    n += std::snprintf(line + n, sizeof line - n, " %11.4f",
                                       std::bit_cast<float>(vk::pipeline::HostOrderVertices()
                                                                ? u[w] : __builtin_bswap32(u[w])));
                LOGK("%s", line);
            }
        }
    }

    if constexpr (diag::kOn)
    {
        if (!OnlyShaders().hashes.empty() && !OnlyShaders().Names(call.vertexHash, call.pixelHash))
        { Skip("not the shader asked for"); return; }
        if (SkipShaders().Names(call.vertexHash, call.pixelHash))
        { Skip("the shader asked to be skipped"); return; }
    }

    // A rectangle list in window coordinates drawn with the title's clipping off
    // (PA_CL_CLIP_CNTL) is drawn with its vertex program's depth clamped into the clip
    // volume (bindings::UnclippedProgram): the console clips nothing then and clamps the
    // depth to the viewport's range, and here a depth outside it takes the rectangle
    // with it. D3D's Clear is such: the strips it draws in colour round the tiles it
    // clears whole are at a depth a rounding below nought.
    uint64_t vertexName = call.vertexHash;
    if (DrawnUnclipped(r, call.primitive))
    {
        const uint64_t name = bindings::UnclippedProgram(call.vertexHash);
        if (const Shader* unclipped = ShaderFor(shader::Type::Vertex, name, call.vertexCode, call.vertexWords))
        {
            vertex = unclipped;
            vertexName = name;
        }
        g.unclippedRectangles++;
        if constexpr (diag::kOn)
        {
            // Those the clamp changes: a corner's depth outside 0..1, read as D3D's
            // Clear lays a vertex out (the position first).
            const uint32_t slot = uint32_t(std::countr_zero(vertex->translation.vertexFetchPairs[0]));
            const uint32_t stride = slot < 32 ? vertex->translation.vertexFetchStride[slot] : 0;
            const uint32_t* fetch = &r.values[gpu::kConstantBaseFetch + (slot & 31) * 2];
            const uint32_t va = stride >= 3 && (fetch[0] & 3) == 3 ? kernel::FromPhysical(fetch[0] & ~3u) : 0;
            bool outside = false;
            for (uint32_t corner = 0; va && !call.indexed && corner < call.indexCount &&
                                      ((fetch[1] >> 2) & 0xFFFFFF) >= uint64_t(lowestVertex + corner + 1) * stride;
                 corner++)
            {
                uint32_t word;
                std::memcpy(&word, guest::Base() + va + (uint64_t(lowestVertex + corner) * stride + 2) * 4, sizeof word);
                const float z = std::bit_cast<float>(__builtin_bswap32(word));
                outside |= !(z >= 0.0f && z <= 1.0f);
            }
            if (outside) g.unclippedOutside++;
        }
    }
    if (vertex->translation.unwrittenActs || pixel->translation.unwrittenActs) g.unwrittenActDraws++;

    // Named as a draw foreseen is (NameOf), from the targets it is drawn into.
    const Named pipelineName = NameOf(r, vertexName, pixelName, depthOnly, colourTarget->format,
                                      colourOnly ? VK_FORMAT_UNDEFINED : depthTarget->format,
                                      colourTarget->samples, topology);
    const PipelineKey& key = pipelineName.key;
    // The depth and stencil tests and the culling are set per draw (below),
    // not built into the pipeline.
    const uint32_t depthControl = pipelineName.depthControl;
    const uint32_t modeCntl = pipelineName.modeCntl;
    const bool noColour = pipelineName.noColour;
    gpu::detail::SetCurrentDrawStage("Draw_EnsurePipeline");
    bool newPipeline = false;
    VkPipeline built = VK_NULL_HANDLE;
    // MW2_ASYNC_PIPELINES: a draw whose pipeline is not built yet is skipped
    // while the workers compile it (PipelineWhenReady). A pair with
    // libraries is linked here all the same: that takes well under a
    // millisecond, and loses no draw. So is a draw that writes no colour
    // built here, its own pixel shader's or not: what it leaves out is not
    // a surface that comes late but the shadows of a frame, or everything
    // drawn against its depth, and its pipelines are a few in a map.
    //
    // The skip leaves nothing behind for the draws after it. No command was
    // queued and nothing in g.bound was touched, so the next draw sets what
    // it would have set anyway; and the indices this draw wrote lie between
    // bound.runEnd and the next draw's, so the next cannot join the run
    // before as though it followed it.
    //
    // Nor is an object that was on screen the frame before skipped when its
    // shaders are new (State::drawn): it is drawn with the ones it had,
    // until its own pipeline is built. The held weapon takes a new vertex
    // and pixel shader for all its parts at once as its lighting changes,
    // seven pipelines on Advanced Warfare's Solar, and was gone for the
    // frames they took; waited for one by one they were 30 to 90 ms each.
    // The stand-in samples this draw's textures and fetches its vertices
    // (NoStandIn), with the vertex constants as they are now -- the object
    // in its own place -- and the pixel constants, booleans, loop counts and
    // textures it was last drawn with (State::Drawn): its material and
    // lighting by the arithmetic of its last frame. Objects of the scene
    // only, depth tested and indexed: the indices are what tell one object
    // from another, where the screen's passes and the interface share theirs.
    //
    // The texture fetch window the draw samples through: the register
    // file's, or for a stand-in the slots its object sampled as they were.
    const uint32_t* fetches = &r.values[gpu::kConstantBaseFetch];
    uint32_t keptFetches[32 * 6];
    if (AsyncPipelines() && !noColour && !(vertex->library && pixel->library))
    {
        const bool object = call.indexed && depthState.ZEnable();
        uint64_t drawnId = 0;
        if (object)
        {
            // An object is its indices and, where one index buffer draws
            // several from different first vertices, its offset.
            const uint64_t words[] = {
                (uint64_t(call.indexAddress) | uint64_t(call.indexCount) << 32) ^
                    uint64_t(uint32_t(indexOffset)) * 0x9E3779B97F4A7C15ull,
                uint64_t(key.colourFormat) | uint64_t(key.depthFormat) << 32,
                uint64_t(key.blendControl) | uint64_t(key.colourMask) << 32 | uint64_t(key.topology) << 36 |
                    uint64_t(key.samples) << 48,
                uint64_t(key.depthControl) | uint64_t(key.modeCntl) << 32 };
            for (const uint64_t word : words) drawnId = (drawnId ^ word) * 0x9E3779B97F4A7C15ull;
        }
        if (g.missShare)
        {
            if (g.missBudget.frame != g.frames)
            {
                g.missBudget = { g.frames, 0, 0 };
                EndMissNotice();
            }
            g.missBudget.seen++;
        }
        bool compiling = false;
        {
            Stopwatch watch(g.pipelineNanoseconds);
            built = PipelineWhenReady(key, depthControl, modeCntl, false, compiling);
        }
        if (compiling)
        {
            // A pipeline the look-ahead has not named (State::lookAhead): the
            // stream is read on from this draw, and what the draws after it
            // will ask for is built while this one is skipped or waited for.
            if (g.lookAhead && g.ahead.seen.insert(key).second)
            {
                g.ahead.unforeseen++;
                TraceUnforeseen(key, pixelName != call.pixelHash);
                // The reading begins at the draw after this one, which is the
                // wide half of a clearing pair where this is its other half:
                // the reading is given this draw's half, at this draw's place
                // in its own order (SurfaceOfClear).
                g.ahead.clearHalf = g.clearHalf;
                g.ahead.clearHalf.draw = g.ahead.passed - (g.draws - g.clearHalf.draw);
                gpu::detail::LookAhead(true);
            }
            // Only now is the frame before looked into: a draw with a
            // stand-in does not wait for its own pipeline, any other may.
            const State::Drawn* const before = object ? DrawnBefore(drawnId) : nullptr;
            const bool onScreen = before && (before->vertex != vertex || before->pixel != pixel);
            const char* const noStandIn =
                !onScreen     ? ""
                : !StandIns() ? "MW2_STAND_IN=0"
                              : NoStandIn(before->vertex->translation, before->pixel->translation,
                                          vertex->translation, pixel->translation);
            const bool standIn = !noStandIn;
            if (!standIn)
            {
                Stopwatch watch(g.pipelineNanoseconds);
                built = PipelineWhenReady(key, depthControl, modeCntl, true, compiling);
            }
            // A Mali's frame that has skipped its share of what it draws
            // (miss_budget.h) stands still for this pipeline, asked for before
            // the others: a level's first frames miss most of their draws and
            // are grey where the skipped ones would have drawn, and a frame
            // that misses a few in play is not. One that does not come in
            // time is skipped, and waited for no more.
            if (compiling && !standIn && g.missShare)
            {
                State::MissBudget& budget = g.missBudget;
                if (vk::miss_budget::MaySkip(g.missShare, budget.seen, budget.missed, object, g.missUiWaits))
                {
                    budget.missed++;
                    g.missSkipped++;
                }
                else
                {
                    VkPipeline arrived = VK_NULL_HANDLE;
                    if (WaitForMissedPipeline(key, depthControl, modeCntl, arrived))
                    {
                        built = arrived;
                        compiling = false;
                    }
                    else
                        budget.missed++;
                }
            }
            if (compiling && onScreen && g.awaited.onScreen.insert(key).second)
                LOGI("renderer: %016llX/%016llX is new for an object on screen: %s%s",
                     (unsigned long long)key.vertexShader, (unsigned long long)key.pixelShader,
                     standIn ? "drawn with the shaders it had until its own pipeline is built" : "skipped: ",
                     standIn ? "" : noStandIn);
            if (standIn)
            {
                vertex = before->vertex;
                pixel = before->pixel;
                built = before->pipeline;
                // The slots it sampled as they were then, the others as now.
                std::memcpy(keptFetches, fetches, sizeof keptFetches);
                const uint32_t* kept = g.drawn[g.drawnNow ^ 1].fetches.data() + before->fetches;
                for (uint32_t bits = before->textureMask; bits; bits &= bits - 1, kept += 6)
                    std::memcpy(&keptFetches[std::countr_zero(bits) * 6], kept, 6 * 4);
                fetches = keptFetches;
                {
                    Stopwatch watch(g.constantsNanoseconds);
                    constants = WriteConstants(r, vertex->translation, pixel->translation, lowestVertex,
                                               highestVertex, rectangles);
                    // Its own frame's slot is not begun again yet: copied from
                    // there into this one's, and from this copy the next frame.
                    // The pixel constants' whole window, as a uniform block
                    // reads it: a slot's share ends 4 KB short of its memory
                    // (renderer.cpp).
                    if (constants.ok && before->slotBegin + kFrameSlots > g.slotBegins)
                    {
                        const auto copy = [](uint32_t from, uint32_t bytes) {
                            const uint32_t at = Allocate(bytes, kArenaConstants);
                            if (at != UINT32_MAX) std::memcpy(ArenaAt(at), g.arenaMapped + from, bytes);
                            return at;
                        };
                        if (pixel->translation.constantsRead || pixel->translation.addressedConstants)
                            constants.pixelFloats = copy(before->pixelFloats, bindings::kFloatConstants * 16);
                        constants.booleans = copy(before->booleans, 8 * 4);
                        constants.loops = copy(before->loops, 32 * 4);
                        constants.ok = constants.pixelFloats != UINT32_MAX && constants.booleans != UINT32_MAX &&
                                       constants.loops != UINT32_MAX;
                    }
                }
                if (!constants.ok) { full = true; return; }
                g.drawsAsBefore++;
            }
            else if (compiling)
            {
                g.drawsAwaitingPipelines++;
                g.onScreenDrawsSkipped += onScreen;
                if (!key.colourMask || edramMode == gpu::EdramMode::DepthOnly) g.depthDrawsAwaitingPipelines++;
                Skip("pipeline compiling in the background");
                return;
            }
        }
        if (object && built)
        {
            State::DrawnFrame& now = g.drawn[g.drawnNow];
            const uint32_t sampled = vertex->translation.textureMask | pixel->translation.textureMask;
            if (now.fetches.size() < now.fetchWords + 32 * 6)
                now.fetches.resize(std::max<size_t>(now.fetches.size() * 2, 1 << 16));
            now.draws.push_back({ drawnId, vertex, pixel, built, g.slotBegins, g.arenaBase + constants.pixelFloats,
                                  g.arenaBase + constants.booleans, g.arenaBase + constants.loops, sampled,
                                  now.fetchWords });
            for (uint32_t bits = sampled; bits; bits &= bits - 1, now.fetchWords += 6)
                std::memcpy(now.fetches.data() + now.fetchWords, &fetches[std::countr_zero(bits) * 6], 6 * 4);
        }
    }
    else
    {
        Stopwatch watch(g.pipelineNanoseconds);
        built = EnsurePipeline(key, *vertex, *pixel, &newPipeline);
    }
    if (!built) { Skip("pipeline rejected"); return; }
    if (newPipeline && ShaderCachePath())
        RecordPipeline({ key.vertexShader, key.pixelShader,
                         uint32_t(colourTarget->format), uint32_t(depthTarget->format),
                         key.topology, depthControl, key.blendControl,
                         key.colourMask, modeCntl, key.samples });

    // The draw's record (bindings.h), filled from here on and written into
    // the arena just before the draw, as far as the highest slot sampled.
    // The vertex shader's texture words are there only when it samples a
    // texture.
    const uint32_t pixelTextures = pixel->translation.textureMask;
    const uint32_t vertexTextures = vertex->translation.textureMask;
    const bool pixelTexels = vk::pipeline::PixelTexels();
    // Where the pixel shader's slots end: its words, or its texels.
    const uint32_t pixelWords =
        pixelTexels ? bindings::kRecordPixelTexels + 4 * pixel->translation.textureTexels
                    : bindings::kRecordTextures + (pixelTextures ? 32 - uint32_t(std::countl_zero(pixelTextures)) : 0);
    const uint32_t recordWords =
        vertexTextures ? (pixelTexels ? bindings::kRecordTexelVertexTextures : bindings::kRecordVertexTextures) +
                             32 - uint32_t(std::countl_zero(vertexTextures))
                       : pixelWords;
    uint32_t values[bindings::kRecordMostWords];
    std::memset(values, 0, recordWords * 4);
    uint32_t scaledSlots[2]{};
    gpu::detail::SetCurrentDrawStage("Draw_TexturesFor");
    if (const uint32_t sampledAsSrgb = TexturesFor(fetches, vertex->translation, pixel->translation, values,
                                                   scaledSlots))
        NoteReadBack(*pixel, sampledAsSrgb);

    VkViewport viewport{};
    ViewportOf(r, scissor, viewport);

    if (scissor.offset.x < 0)
    {
        if (int32_t(scissor.extent.width) + scissor.offset.x <= 0) { Skip("scissor off-screen"); return; }
        scissor.extent.width = uint32_t(int32_t(scissor.extent.width) + scissor.offset.x);
        scissor.offset.x = 0;
    }
    if (scissor.offset.y < 0)
    {
        if (int32_t(scissor.extent.height) + scissor.offset.y <= 0) { Skip("scissor off-screen"); return; }
        scissor.extent.height = uint32_t(int32_t(scissor.extent.height) + scissor.offset.y);
        scissor.offset.y = 0;
    }
    if (uint32_t(scissor.offset.x) >= g.currentWidth || uint32_t(scissor.offset.y) >= g.currentHeight)
    { Skip("scissor outside target"); return; }

    scissor.extent.width = std::min(scissor.extent.width,
                                    g.currentWidth - uint32_t(scissor.offset.x));
    scissor.extent.height = std::min(scissor.extent.height,
                                     g.currentHeight - uint32_t(scissor.offset.y));
    if (!scissor.extent.width || !scissor.extent.height) { Skip("empty scissor"); return; }

    State::Bound& bound = g.bound;
    DrawOp op;

    // Window coordinates to clip space, which the translated vertex epilogue
    // applies from these four floats. The identity for every ordinary draw.
    //
    // When PA_CL_VTE_CNTL switches the X and Y scale terms off, the program has
    // emitted window coordinates itself and the hardware writes them through
    // unchanged. Vulkan clips against w first, so a vertex at window x = 960 with
    // w = 1 would be thrown out and the primitive with it -- which is how MW2's
    // EDRAM clears came to clear nothing.
    //
    // x is normalised by the pitch the *title* named rather than by the surface
    // this draw may have been redirected to, so the wide half of a clear pair --
    // half the pitch at twice the sample count -- still lands over the EDRAM it
    // names. y and the viewport share the target's height, which makes y an
    // identity, but for a rectangle of a 4x surface drawn into the 1x one of
    // the same row (above): its rows are two of that surface's each.
    {
        float ndc[4] = { 1.0f, 1.0f, 0.0f, 0.0f };
        if (!viewportControl.XScale() && !viewportControl.YScale() &&
            g.currentWidth && g.currentHeight)
        {
            ndc[0] = 2.0f / float(surface.Pitch());
            const bool rowsDoubled = clearRectangles && surface.MsaaSamples() == 2 && useSamples == 0 &&
                                     usePitch == surface.Pitch() * 2;
            ndc[1] = (rowsDoubled ? 4.0f : 2.0f) / float(g.currentHeight);
            ndc[2] = -1.0f;
            ndc[3] = -1.0f;
            viewport.x = 0.0f;
            viewport.y = 0.0f;
            viewport.width = float(g.currentWidth);
            viewport.height = float(g.currentHeight);
        }
        std::memcpy(values + bindings::kRecordNdc, ndc, sizeof ndc);
    }
    // The generated parameter's: a pixel of the image to the title's, and
    // what the primitive is. Nought for a program without one, so that its
    // draws go on sharing a record.
    if (paramGen != shader::kNoParamGen)
    {
        const bool smaller = ofScene && DrawnSmaller(*colourTarget);
        const bindings::ParamGenPixel pixelOf = bindings::ParamGenPixelFor(
            passScale, g.scene.width, g.scene.height, smaller ? colourTarget->drawnWidth : 0,
            smaller ? colourTarget->drawnHeight : 0);
        const struct { float x, y; uint32_t flags; } generated{ pixelOf.x, pixelOf.y,
                                                                bindings::ParamGenFlags(call.primitive) };
        std::memcpy(values + bindings::kRecordParamGen, &generated, sizeof generated);
    }

    if (g.scale > 1 || g.shadowScale > 1)
    {
        const struct { uint32_t slots[2]; float factors[2]; } scaled{
            { scaledSlots[0], scaledSlots[1] },
            { 1.0f / float(g.scale), 1.0f / float(g.shadowScale) } };
        std::memcpy(values + bindings::kRecordScaled, &scaled, sizeof scaled);
    }

    // In dwords, in the order bindings.h numbers the blocks.
    const uint32_t offsets[bindings::kConstantBlocks] = {
        constants.vertexFloats / 4, constants.fetch / 4, constants.booleans / 4, constants.loops / 4,
        constants.pixelFloats / 4 };
    std::memcpy(values + bindings::kRecordOffsets, offsets, sizeof offsets);

    // The alpha test. Vulkan has no fixed-function form, so the translated pixel
    // shader does the comparison and these are what it compares with; `always`
    // when the title has the test off, which the shader's mask makes free.
    //
    // Also `always` in depth-only mode, where the console does not run the pixel
    // shader at all (Xenia's reading too), so nothing it computes can discard.
    // The sun shadow casters depend on it: their technique has no pixel shader,
    // for which D3D9 loads nothing, and the draws run under whatever shader the
    // command stream loaded last.
    {
        const uint32_t alphaFunction = AlphaFunction(r, edramMode);
        // Two to the power of the target's exponent bias, built by moving the
        // exponent of 1.0f rather than by calling powf on the draw path.
        const int32_t bias = std::clamp(colour.ExpBias(), -31, 31);
        const float scale = std::bit_cast<float>(uint32_t(0x3F800000) + (bias << 23));
        const bool gammaTarget = colour.Format() == 1;
        // MW2_TEST_MASKED_TEST_LOST=1, in a build with diagnostics: a draw with every
        // colour channel masked passes the alpha test everywhere, which is what a
        // driver that writes such a draw's depth without its pixel shader's discard
        // leaves behind (mw2-recomp #2): to see that picture on a device that tests.
        static const bool maskedTestLost = diag::Flag("MW2_TEST_MASKED_TEST_LOST");
        struct { uint32_t function; float reference; float scale; uint32_t gamma; } test{
            maskedTestLost && !(r[gpu::RB_COLOR_MASK] & 0xF) ? 7u : alphaFunction,
            std::bit_cast<float>(r[gpu::RB_ALPHA_REF]),
            scale,
            gammaTarget ? 1u : 0u };
        std::memcpy(values + bindings::kRecordPixel, &test, sizeof test);
    }

    // The record. Draws come in runs with the same state, and a run shares
    // one.
    bool pixelStateChanged = false;
    {
        const uint32_t words = recordWords;
        if (CountingPrimitives())
            pixelStateChanged = !bound.recordValid ||
                std::memcmp(bound.record + bindings::kRecordPixel, values + bindings::kRecordPixel, 16) ||
                std::memcmp(bound.record + bindings::kRecordTextures, values + bindings::kRecordTextures,
                            (pixelWords - bindings::kRecordTextures) * 4);
        if (!bound.recordValid || bound.recordWords != words ||
            std::memcmp(bound.record, values, words * 4))
        {
            const uint32_t at = Allocate(words * 4, kArenaConstants);
            if (at == UINT32_MAX) { full = true; return; }
            std::memcpy(ArenaAt(at), values, words * 4);
            std::memcpy(bound.record, values, words * 4);
            bound.recordWords = words;
            bound.recordAt = at / 4;
            bound.recordValid = true;
        }
        WriteDrawTable(place, bound.recordAt, vertex->translation);
    }

    if (Timing())
        g.stateNanoseconds += uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now() - stateFrom).count());

    Stopwatch record(g.recordNanoseconds);
    // On a Mali the draw that binds it sets the tests again (bind_state.h).
    if (vk::bind_state::Bind(bound, built, g.stateAfterBind))
    {
        op.set |= DrawOp::kPipeline;
        op.pipeline = built;
    }

    // The title's pixels up to here, the images' from here: the part of the
    // scene this frame draws, then the pass's scale.
    if (ofScene && DrawnSmaller(*colourTarget)) ToDrawnScene(viewport, scissor);
    viewport.x *= float(passScale);
    viewport.y *= float(passScale);
    viewport.width *= float(passScale);
    viewport.height *= float(passScale);
    scissor = { Scaled(scissor.offset, passScale), Scaled(scissor.extent, passScale) };
    if (g.currentWidth && g.currentHeight)
    {
        scissor.offset.x = std::max(0, scissor.offset.x);
        scissor.offset.y = std::max(0, scissor.offset.y);
        const int32_t maxX = int32_t(g.currentWidth * passScale);
        const int32_t maxY = int32_t(g.currentHeight * passScale);
        if (scissor.offset.x >= maxX || scissor.offset.y >= maxY)
        {
            scissor.offset = { 0, 0 };
            scissor.extent = { 0, 0 };
        }
        else
        {
            scissor.extent.width = std::min(scissor.extent.width, uint32_t(maxX - scissor.offset.x));
            scissor.extent.height = std::min(scissor.extent.height, uint32_t(maxY - scissor.offset.y));
        }
    }

    // Tight passes (renderer_targets.cpp, BeginRendering). A clearing
    // rectangle under a scissor at its reset value reaches every row the
    // image has, 2,048 of them where it was the first thing drawn there;
    // only the rows something else draws or a resolve reads are ever seen,
    // so it is drawn over those, or over the part of the scene this frame
    // draws.
    if (g.tightPasses && scissor.extent.width && scissor.extent.height)
    {
        uint32_t right = uint32_t(scissor.offset.x) + scissor.extent.width;
        uint32_t bottom = uint32_t(scissor.offset.y) + scissor.extent.height;
        // Triangles are clipped to the viewport, so one under a scissor at
        // its reset value reaches no further than its viewport does.
        if (topology == VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST || topology == VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP ||
            topology == VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN)
        {
            const float across = std::ceil(std::max(viewport.x, viewport.x + viewport.width));
            const float down = std::ceil(std::max(viewport.y, viewport.y + viewport.height));
            right = std::min(right, uint32_t(std::clamp(across, 0.0f, 16384.0f)));
            bottom = std::min(bottom, uint32_t(std::clamp(down, 0.0f, 16384.0f)));
        }
        if (clearRectangles || stencilRectangle)
        {
            uint32_t rows = 0;
            if (ofScene && DrawnSmaller(*colourTarget)) rows = colourTarget->drawnHeight;
            else if (colourTarget->liveHeight)
                rows = std::max({ colourTarget->liveHeight, colourTarget->rowsRead * passScale,
                                  depthTarget->rowsRead * passScale });
            if (rows && bottom > rows)
            {
                // Wholly below them: nothing of it is drawn, as a scissor outside the target's.
                if (uint32_t(scissor.offset.y) >= rows) scissor = {};
                else scissor.extent.height = rows - uint32_t(scissor.offset.y);
                bottom = rows;
            }
        }
        else
        {
            static uint32_t said = 0;
            if (diag::kOn && said < 6 && colourTarget->liveHeight && bottom > colourTarget->liveHeight * 3 / 2)
            {
                said++;
                LOGI("renderer: a draw reaches row %u of a target drawn to row %u so far: primitive %u, %u indices,"
                     " viewport %s (%.0f,%.0f %.0fx%.0f), scissor %d,%d %ux%u, depth %08X, mode %u, mask %X,"
                     " shaders %016llX/%016llX",
                     bottom, colourTarget->liveHeight, unsigned(call.primitive), unsigned(call.indexCount),
                     viewportControl.XScale() || viewportControl.YScale() ? "on" : "off", viewport.x, viewport.y,
                     viewport.width, viewport.height, scissor.offset.x, scissor.offset.y, scissor.extent.width,
                     scissor.extent.height, r[gpu::RB_DEPTHCONTROL], unsigned(edramMode), r[gpu::RB_COLOR_MASK] & 0xF,
                     (unsigned long long)call.vertexHash, (unsigned long long)call.pixelHash);
            }
            colourTarget->liveHeight = std::max(colourTarget->liveHeight, bottom);
            depthTarget->liveHeight = std::max(depthTarget->liveHeight, bottom);
        }
        if (scissor.extent.height && right && bottom) NotePassArea(*colourTarget, right, bottom);
    }

    if (!bound.viewportValid || std::memcmp(&bound.viewport, &viewport, sizeof viewport))
    {
        op.set |= DrawOp::kViewport;
        op.viewport = viewport;
        bound.viewport = viewport;
        bound.viewportValid = true;
    }

    if (!bound.scissorValid || std::memcmp(&bound.scissor, &scissor, sizeof scissor))
    {
        op.set |= DrawOp::kScissor;
        op.scissor = scissor;
        bound.scissor = scissor;
        bound.scissorValid = true;
    }

    // The guest's polygon offset is Direct3D 9's: an absolute depth offset.
    // Vulkan's constant factor counts steps of the smallest resolvable depth
    // difference instead, so the offset is converted as Xenia does it -- for a
    // float24 guest, in float24 steps (2^21 in the [0.5, 1) range) of 8
    // float32 steps each -- and the slope from 1/16 pixel units to pixels.
    {
        const gpu::ModeCntl mode{ modeCntl };
        // Triangles, fans, strips, quads and polygons; not points, lines or
        // rectangles.
        const bool polygonal = call.primitive < 16 && ((0xE0F0u >> call.primitive) & 1);
        float scale = 0.0f, offset = 0.0f;
        auto asFloat = [&](uint32_t reg) { return std::bit_cast<float>(r[reg]); };
        if (polygonal)
        {
            // Front first: it is the face that is drawn, bar shadow volumes.
            if (mode.PolyOffsetFront() && !mode.CullFront())
            {
                scale = asFloat(gpu::PA_SU_POLY_OFFSET_FRONT_SCALE);
                offset = asFloat(gpu::PA_SU_POLY_OFFSET_FRONT_OFFSET);
                if (scale)
                {
                    // To the nearest order of magnitude, as Xenia does.
                    const double order = std::pow(10.0, std::floor(std::log10(std::fabs(scale))));
                    scale = float(std::round(scale / order) * order);
                }
            }
            if (mode.PolyOffsetBack() && !mode.CullBack() && !scale && !offset)
            {
                scale = asFloat(gpu::PA_SU_POLY_OFFSET_BACK_SCALE);
                offset = asFloat(gpu::PA_SU_POLY_OFFSET_BACK_OFFSET);
            }
        }
        else if (mode.PolyOffsetPara())
        {
            scale = asFloat(gpu::PA_SU_POLY_OFFSET_FRONT_SCALE);
            offset = asFloat(gpu::PA_SU_POLY_OFFSET_FRONT_OFFSET);
        }
        const float bias[2] = {
            offset * (depthInfo.Format() ? float(1u << 24) : float((1u << 24) - 1)),
            // A slope is depth per pixel, and the images' pixels are smaller
            // than the title's.
            scale * (1.0f / 16.0f) * float(passScale),
        };
        if (!bound.depthBiasValid || std::memcmp(bound.depthBias, bias, sizeof bias))
        {
            op.set |= DrawOp::kDepthBias;
            std::memcpy(op.depthBias, bias, sizeof bias);
            std::memcpy(bound.depthBias, bias, sizeof bias);
            bound.depthBiasValid = true;
        }
    }

    // Culling and winding, and the depth and stencil tests: dynamic state, so
    // one pipeline serves every combination the title draws a pair of shaders
    // with, and a shader compiled on its own fits them all.
    if (!bound.facesValid || bound.modeCntl != modeCntl)
    {
        op.set |= DrawOp::kFaces;
        FacesFor(modeCntl, op.cullMode, op.frontFace);
        bound.modeCntl = modeCntl;
        bound.facesValid = true;
    }
    if (!bound.depthTestsValid || bound.depthControl != depthControl)
    {
        op.set |= DrawOp::kDepthTests;
        op.depthTests = DepthTestsFor(depthControl);
        bound.depthControl = depthControl;
        bound.depthTestsValid = true;
    }

    // The stencil reference and masks. Every pipeline declares them dynamic, so
    // they are set whether this draw tests stencil or not.
    {
        const uint32_t front = r[gpu::RB_STENCILREFMASK];
        const uint32_t stencil[2] = { front, depthState.BackfaceEnable()
                                                 ? r[gpu::RB_STENCILREFMASK_BF] : front };
        if (!bound.stencilValid || std::memcmp(bound.stencil, stencil, sizeof stencil))
        {
            op.set |= DrawOp::kStencil;
            std::memcpy(op.stencil, stencil, sizeof stencil);
            std::memcpy(bound.stencil, stencil, sizeof stencil);
            bound.stencilValid = true;
        }
    }

    // A pixel shader's float constants, where they are a uniform block: set 2
    // again, at this draw's, when a shader that reads any is given others
    // than the last. That ends the run of draws before it; on S.S.D.D. one
    // draw in thirty that would have joined does not.
    if (vk::pipeline::UniformPixelConstants() && bound.pixelConstants != constants.pixelFloats &&
        (pixel->translation.constantsRead || pixel->translation.addressedConstants))
    {
        op.set |= DrawOp::kPixelConstants;
        op.memorySet = g.slots[g.slot].memorySet;
        op.pixelConstants = constants.pixelFloats;
        bound.pixelConstants = constants.pixelFloats;
    }

    if (call.indexed || rectangles || place.indexed)
    {
        // The whole arena is bound once, and each draw names where its
        // indices start: a new binding every draw made the driver emit it
        // again every draw. The index stream's chunks are the arena
        // allocator's, whose alignment keeps every offset a whole number of
        // indices.
        if (bound.indexBuffer != g.arena)
        {
            op.set |= DrawOp::kIndexBuffer;
            op.indexBuffer = g.arena;
            bound.indexBuffer = g.arena;
        }
        op.set |= DrawOp::kIndexed;
        op.count = rectangles ? rectangles * 6 : call.indexCount;
        // The index buffer is the whole arena, so its offsets are whole-buffer ones.
        op.firstIndex = (g.arenaBase + place.indices) / 4;
        op.table = place.table;
        // One hardware draw with the draw before (DrawOp): it changes no
        // state, and its indices follow that draw's, for the same table. A
        // draw skipped between the two after its indices were written left
        // a gap, and a new command buffer has every state to set.
        op.joins = MergingDraws() && !(op.set & ~uint32_t(DrawOp::kIndexed)) &&
                   bound.runEnd == op.firstIndex && bound.runTable == op.table;
        // MW2_DEBUG_CUT_RUNS: every nth of them begins a hardware draw of its
        // own all the same, sent nothing.
        if (static uint32_t joined = 0; op.joins && CutRuns() && ++joined % CutRuns() == 0) op.joins = false;
        // Only a list of whole primitives can be run on from: a strip or a
        // fan would go on into the next draw's vertices, and a list cut
        // short would take its last corners from them.
        const uint32_t corners = topology == VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST ? 3
                               : topology == VK_PRIMITIVE_TOPOLOGY_LINE_LIST ? 2
                               : topology == VK_PRIMITIVE_TOPOLOGY_POINT_LIST ? 1 : 0;
        bound.runEnd = corners && op.count % corners == 0 ? op.firstIndex + op.count : UINT32_MAX;
        bound.runTable = op.table;
    }
    else
    {
        op.count = call.indexCount;
        op.table = place.table + place.slot * TableWords();
        bound.runEnd = UINT32_MAX;
    }
    // A hardware draw of a cutout that writes its depth and sends no tests of
    // its own: the draw a Mali's driver gets wrong unless the recorder sends
    // them again (bind_state.h, "Every hardware draw"). Counted for the
    // report: how often a run had what makes a black patch.
    if (!op.joins && !(op.set & DrawOp::kDepthTests) && (depthControl & 6) == 6 &&
        (pixel->translation.kills || AlphaFunction(r, edramMode) != 7))
    {
        g.cutoutsOwed++;
        if (g.cutoutsOwedFrame != g.frames)
        {
            g.cutoutsOwedFrame = g.frames;
            g.cutoutsOwedFrames++;
        }
    }
    if (vk::pipeline::ShaderStats()) NoteVertexWeight(call.vertexHash, vertex->translation, op.count);
    if (CountingPrimitives())
        NotePrimitives(topology, op.count, modeCntl, edramMode == gpu::EdramMode::DepthOnly, op.joins,
                       pixelStateChanged);
    gpu::detail::SetCurrentDrawStage("Draw_Record");
    vk::record::Joining(op);
    colourTarget->draws++;
    // The depth target too, so a dump can tell a depth buffer some pass is
    // testing against from one no pass has ever bound.
    if (!colourOnly) depthTarget->draws++;
    if (edramMode == gpu::EdramMode::ColorDepth && key.colourMask &&
        !colourTarget->colourDrawsThisFrame++)
        colourTarget->framesWithColour++;
    g.drawsRecorded++;
    for (uint32_t watched = 0; watched < g.watchedShaderCount; watched++)
        if (g.watchedShaders[watched].hash == call.pixelHash) g.watchedShaders[watched].recorded++;
    g.segmentDraws = true;
    gpu::detail::SetCurrentDrawStage("idle");
}

// The pipeline DrawInSlot would ask for, were this draw made with the
// registers as `r` holds them: named as it names it (NameOf), from the
// registers alone. No target is made or looked up -- a surface's format and
// sample count are what its registers say -- no pass begun, nothing written
// into the frame. A draw DrawInSlot would not ask for one for is passed over
// where the registers show it (an EDRAM clear, a primitive not drawn, a draw
// that writes no colour or links libraries, whose pipelines are made at the
// draw); one it skips for what only the frame knows (an empty scissor, a full
// arena, a clear drawn into another surface of its row) is named all the
// same, and costs a pipeline built that nothing draws with. The wide half of
// a clearing pair is named with the surface of the half before it, as
// DrawInSlot draws it into that one: the half foreseen before it, or the one
// the consumer drew where the reading began between the two
// (State::Ahead::clearHalf).
void vk::renderer::Foresee(const gpu::RegisterFile& r, const DrawCall& call)
{
    using namespace detail;
    if (!g.device || !g.lookAhead) return;
    State::Ahead& ahead = g.ahead;
    // Every draw the reading passes has a place in its order, drawn or not,
    // as every draw the consumer makes has one in State::draws: the two
    // halves of a clearing pair are next to each other in it.
    ahead.passed++;
    const VkPrimitiveTopology topology = TopologyFor(call.primitive);
    if (topology == VK_PRIMITIVE_TOPOLOGY_MAX_ENUM) return;

    ahead.draws++;
    // The EDRAM clear's rectangles are answered with clears; a clearing
    // rectangle of colour and depth is drawn into the surface of its row that
    // is there, or where the half foreseen before it would go, at that
    // surface's sample count.
    const gpu::DepthControl depthState{ r[gpu::RB_DEPTHCONTROL] };
    const gpu::ViewportControl viewportControl{ r[gpu::PA_CL_VTE_CNTL] };
    const bool clearRectangles = call.primitive == 8 && depthState.ZWrite() && depthState.ZFunc() == 7 &&
                                 !viewportControl.XScale() && !viewportControl.YScale();
    // What a name is made of: the same as the last draw foreseen had is the
    // same pipeline, and a frame's draws come in runs of one. Not a clearing
    // rectangle, which is also the half the one after it may go by.
    const uint32_t state[std::size(ahead.lastState)] = {
        r[gpu::RB_SURFACE_INFO], r[gpu::RB_COLOR_INFO], r[gpu::RB_DEPTH_INFO], r[gpu::RB_MODECONTROL],
        r[gpu::RB_COLOR_MASK], r[gpu::RB_BLENDCONTROL0], r[gpu::RB_COLORCONTROL], r[gpu::RB_DEPTHCONTROL],
        r[gpu::PA_SU_SC_MODE_CNTL], r[gpu::PA_CL_VTE_CNTL],
        // With whether the pixel program is given the generated parameter, and where.
        (r[gpu::PA_CL_CLIP_CNTL] & 0x10000) | (r[gpu::SQ_PROGRAM_CNTL] & 0x40000) | (r[gpu::SQ_CONTEXT_MISC] & 0xFF00),
        call.primitive };
    if (!clearRectangles && ahead.lastValid && ahead.lastVertex == call.vertexHash &&
        ahead.lastPixel == call.pixelHash && !std::memcmp(state, ahead.lastState, sizeof state))
        return;
    ahead.lastVertex = call.vertexHash;
    ahead.lastPixel = call.pixelHash;
    std::memcpy(ahead.lastState, state, sizeof state);
    ahead.lastValid = true;

    const Shader* vertex = ShaderFor(shader::Type::Vertex, call.vertexHash, call.vertexCode, call.vertexWords);
    uint64_t pixelName = call.pixelHash;
    uint32_t noted = shader::kNoParamGen;
    const Shader* pixel = PixelFromNote(r, call, pixelName, noted);
    const bool fromNote = pixel != nullptr;
    if (!fromNote) pixel = ShaderFor(shader::Type::Pixel, call.pixelHash, call.pixelCode, call.pixelWords);
    if (!vertex || !pixel) return;
    // The vertex program the draw is made with, as DrawInSlot chooses it.
    uint64_t vertexName = call.vertexHash;
    if (DrawnUnclipped(r, call.primitive))
    {
        const uint64_t name = bindings::UnclippedProgram(call.vertexHash);
        if (const Shader* unclipped = ShaderFor(shader::Type::Vertex, name, call.vertexCode, call.vertexWords))
        {
            vertex = unclipped;
            vertexName = name;
        }
    }
    // The pixel program the draw is made with, as DrawInSlot chooses it.
    if (!fromNote && pixel->readBack)
    {
        const uint64_t name = bindings::ReadBackProgram(call.pixelHash, pixel->readBack);
        if (const Shader* undoes = ShaderFor(shader::Type::Pixel, name, call.pixelCode, call.pixelWords))
        {
            pixel = undoes;
            pixelName = name;
        }
    }
    if (const uint32_t paramGen = fromNote ? shader::kNoParamGen : ParamGenOf(r, pixel->translation.interpolatorMask);
        paramGen != shader::kNoParamGen)
    {
        const uint64_t name = bindings::ParamGenProgram(pixelName, paramGen);
        if (const Shader* generated = ShaderFor(shader::Type::Pixel, name, call.pixelCode, call.pixelWords))
        {
            pixel = generated;
            pixelName = name;
        }
    }
    const gpu::EdramMode edramMode = gpu::EdramMode(r[gpu::RB_MODECONTROL] & 7);
    if (g.untestedPrograms && !pixel->translation.kills && AlphaFunction(r, edramMode) == 7)
    {
        const uint64_t name = bindings::UntestedProgram(pixelName);
        if (const Shader* plain = ShaderFor(shader::Type::Pixel, name, call.pixelCode, call.pixelWords))
        {
            pixel = plain;
            pixelName = name;
        }
    }

    const gpu::SurfaceInfo surface{ r[gpu::RB_SURFACE_INFO] };
    if (!surface.Pitch()) return;
    const bool depthOnly = DepthOnlyPipelines() && WritesNoColour(r, edramMode, pixel->translation);
    if (clearRectangles && edramMode == gpu::EdramMode::DepthOnly) return;
    const VkFormat colourFormat = ColourFormatFor(gpu::ColorInfo{ r[gpu::RB_COLOR_INFO] }.Format());
    if (colourFormat == VK_FORMAT_UNDEFINED) return;
    const uint32_t samples = clearRectangles ? SurfaceOfClear(r, ahead.clearHalf, ahead.passed).samples
                                             : surface.MsaaSamples();

    const bool colourOnly = ColourOnlyFrameDraw(r, surface.Pitch(), samples, pixel->translation);
    const Named named = NameOf(r, vertexName, pixelName, depthOnly, colourFormat,
                               colourOnly ? VK_FORMAT_UNDEFINED : g.depthFormat, HostSamples(samples), topology);
    // The pipelines the consumer makes at the draw are not asked of the workers.
    if (!AsyncPipelines() || named.noColour || (vertex->library && pixel->library)) return;
    if (!ahead.seen.insert(named.key).second) return;
    AskAhead(named.key, named.depthControl, named.modeCntl);
}

void vk::renderer::Draw(const gpu::RegisterFile& r, const DrawCall& call)
{
    struct StageScope
    {
        StageScope() { gpu::detail::SetCurrentDrawStage("Draw_Start"); }
        ~StageScope() { gpu::detail::SetCurrentDrawStage("Draw_Idle"); }
    } stageScope;

    Stopwatch watch(g.drawNanoseconds);
    if (!g.device) return;
    // A flash hunt's record of this draw, open until it returns however it does.
    if constexpr (diag::kOn)
        g.drawRecord = BeginDrawRecord(r, call.vertexHash, call.pixelHash, call.primitive,
                                       call.indexCount, call.indexed ? call.indexAddress : 0);
    struct CloseRecord {
        ~CloseRecord() {
            g.drawRecord = nullptr;
            gpu::detail::SetCurrentDrawStage("idle");
        }
    } closeRecord;
    g.draws++;

    // A draw the slot's share has no room for is not dropped: what the frame
    // has recorded so far is submitted and the draw made again in the next
    // slot, whose share is empty but for the vertex data it keeps. A frame
    // that copies more than a share holds -- Team Player's, 116 MB of vertex
    // windows in a frame whose slot keeps none of them yet, of a 128 MB
    // share -- is then two submissions, where it was a frame with a few
    // thousand draws missing: the far buildings.
    //
    // What a slot keeps stays when its frame's own copies run out of room:
    // letting it go made the next frames copy all of it again, and run out
    // again. It goes only where it alone leaves a draw no room, in a share
    // the draw is the first to copy into; so a draw is skipped only when a
    // share with nothing kept cannot hold it either.
    for (;;)
    {
        const bool first = !g.recording || !g.arenaUsed;
        bool full = false;
        DrawInSlot(r, call, full);
        if (!full) return;
        State::Slot& slot = g.slots[g.slot];
        if (first && !slot.keptBytes) { Skip(kArenaFull); return; }
        if (first) slot.keptLet = State::Slot::Let::All;
        if (!Submit()) { Skip(kArenaFull); return; }
        g.arenaSpills++;
    }
}

#endif  // MW2_HAVE_VULKAN
