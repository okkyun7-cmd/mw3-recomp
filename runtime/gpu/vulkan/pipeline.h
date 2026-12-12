#pragma once
#include <cstdint>
#include <cstddef>
#include <mutex>
#include <string>

#include "device_commands.h"

// The Vulkan device the runtime draws on, the pipeline layout every translated
// shader is built against, and the pipeline cache. The translator emits a fixed
// interface (bindings.h), so one layout serves every shader and no reflection
// is needed at bind time. Pipeline *state* is absent: it is decided by the
// register file and the render target, in the renderer.
namespace vk::pipeline
{
    // Brings up a headless device of its own when `device` is null, which is what
    // the offline tools use to put a translated shader in front of a real driver.
    // A borrowed device comes with its instance, which RenderDoc needs to name
    // the device a capture is of; it stays the lender's to destroy.
    bool Initialise(void* device = nullptr, void* physical = nullptr,
                    void* queue = nullptr, uint32_t queueFamily = 0,
                    void* instance = nullptr);
    void Shutdown();
    bool Ready();

    // Creates the device the runtime draws on, with the features and extensions
    // the renderer depends on, plus the caller's own (the swapchain, for the
    // window). Both the presenter's device and the headless one come from here.
    // Opaque handles: a VkPhysicalDevice in, a VkDevice and its VkQueue out.
    // `instanceVersion` is the apiVersion the device's instance was created
    // with: a device works at the lower of that and its own (device_commands.h),
    // and which commands and feature structures it may be given depends on it.
    // `features` is a pNext chain of feature structures the caller's
    // extensions need, or null.
    bool CreateDevice(void* physical, uint32_t queueFamily, uint32_t instanceVersion,
                      const char* const* extraExtensions, uint32_t extraCount,
                      void** device, void** queue, void* features = nullptr);
    // What the device CreateDevice made was created with, which says by which
    // names its dynamic rendering and dynamic state commands may be asked for
    // (device_commands.h).
    device_commands::Route CommandRoute();
    // One of those commands, asked of `device` (a VkDevice) by the names it was
    // created for; null where the driver did not give it.
    device_commands::Function DeviceCommand(void* device, device_commands::Id id);
    // The Vulkan version the device works at (VK_MAKE_API_VERSION): the
    // lower of its instance's and its own.
    uint32_t ApiVersion();
    // Whether the physical device (a VkPhysicalDevice) offers a device extension.
    bool DeviceHasExtension(void* physical, const char* name);
    // Its first queue family that can draw; UINT32_MAX if none.
    uint32_t GraphicsFamily(void* physical);

    // The file the pipeline cache is read from at Initialise and written back
    // to at Shutdown (MW2_PIPELINE_CACHE overrides it). The launcher fills it
    // with every shader of the game (launcher/precompile.cpp).
    void SetCachePath(const char* path);
    // Whether Initialise found a cache there the driver took.
    bool CacheLoaded();
    // Whether this run's cache is written back to that file for the next
    // (pipeline_cache_rules.h: not under a Mali driver older than r38).
    bool CacheKept();

    // A device's VkPhysicalDeviceIDProperties::deviceUUID, in hex: which of
    // the machine's devices it is. `physical` is a VkPhysicalDevice.
    std::string DeviceId(void* physical);
    // The device a headless Initialise brings up from `instance` (a
    // VkInstance): the one `id` names, or with none, the one the game's window
    // would draw on. Its graphics queue family in `family`; null if none.
    void* ChooseDevice(void* instance, const std::string& id, uint32_t* family);
    // The device the next headless Initialise brings up, by DeviceId; empty
    // for ChooseDevice's own choice.
    void SetDevice(const std::string& id);
    // Whether a pipeline's creation can say if it came out of the cache
    // (VK_EXT_pipeline_creation_feedback).
    bool CreationFeedback();
    // Whether MW2_SHADER_STATS=1 is set and the device took
    // VK_KHR_pipeline_executable_properties: pipelines are then created with
    // VK_PIPELINE_CREATE_CAPTURE_STATISTICS_BIT_KHR and handed to LogShaderStats.
    bool ShaderStats();
    // The capture bits a pipeline is created with for LogShaderStats: the
    // statistics, and under MW2_SHADER_IR the internal representations too.
    uint32_t CaptureFlags();
    // Logs the driver's statistics for each executable of a pipeline (a
    // VkPipeline) made with the capture bit, one "shaderstats:" line per stage,
    // tagged with the vertex and pixel shader hashes it was built from.
    void LogShaderStats(void* pipeline, uint64_t vertexHash, uint64_t pixelHash);

    const char* DeviceName();
    // The driver's name ("turnip Mesa driver") and what it says of its
    // version ("Mesa 25.3.0"; the version's number where it says nothing),
    // for a performance report (docs/perf-reports.md); empty before the device.
    std::string DriverName();
    std::string DriverVersion();
    // Opaque, so this header stays free of the Vulkan headers: a VkInstance,
    // VkDevice, VkPhysicalDevice and VkQueue, and the queue's family index.
    void*    Instance();
    void*    Device();
    void*    PhysicalDevice();
    void*    Queue();
    uint32_t QueueFamily();
    // Whether an occlusion query may be asked for an exact sample count rather
    // than only "some passed".
    bool     PreciseOcclusionQueries();
    // The most a sampler may filter anisotropically; 1 when the device cannot.
    float    MaxAnisotropy();
    // Whether a sampler may filter a cube's faces apart, as Direct3D 9 does.
    bool     NonSeamlessCubes();
    // The most draws one vkCmdDrawMulti*EXT call may make; 0 without
    // VK_EXT_multi_draw.
    uint32_t MultiDraw();
    // The most samplers the texture cache may make: the set's slots or the
    // device's allocation limit, whichever is lower.
    uint32_t Samplers();
    // Whether shaders can be compiled on their own as pipeline libraries and
    // linked quickly (VK_EXT_graphics_pipeline_library with fast linking).
    bool     PipelineLibraries();
    // Whether the device supports dynamic rendering (VK_KHR_dynamic_rendering or core 1.3).
    bool     HasDynamicRendering();
    // Whether the device supports extended dynamic state (VK_EXT_extended_dynamic_state or core 1.3).
    bool     HasExtendedDynamicState();
    // Whether the device runs under the legacy Vulkan 1.1 fallback path (traditional VkRenderPass/VkFramebuffer).
    bool     LegacyMode();
    // Whether the device supports BC texture compression (BC1..BC5).
    bool     TextureCompressionBC();
    // Whether a pixel shader takes one draw record for its whole subgroup
    // (shader::PixelRecord): where the device has subgroup ballot in the
    // fragment stage and is not a Mali, or as MW2_PIXEL_RECORDS says. Without
    // it each pixel reads its own.
    bool     SubgroupPixelRecords();
    // The length of set 1's image array: bindings::kImageCount, or
    // bindings::kSmallerImageCount where the app's self-test found the
    // driver draws textures only out of a smaller set (MW2_DRIVER_FORM).
    uint32_t ImageCount();
    // Whether pixel shaders take their float constants as a uniform block the
    // renderer binds at each draw's own (shader::PixelConstants::Uniform, and
    // set 2's third binding): by default where there are no subgroup pixel
    // records and on any Adreno or Mali, and as MW2_PIXEL_UNIFORMS says.
    bool     UniformPixelConstants();
    // Whether vertex shaders take vertex data in host byte order, as the
    // renderer then copies it (shader::VertexOrder::Host): everywhere but
    // with a shadow of guest memory, which holds the guest's bytes and is
    // read where it lies. The renderer says which it has each time it makes
    // its arena (ArenaHasShadow), before any shader is built, so a shader
    // and the copies it reads are always of one mind.
    // MW2_HOST_ORDER=0 keeps the exchange in the shaders.
    bool     HostOrderVertices();
    void     ArenaHasShadow(bool has);
    // Whether vertex shaders read the arena through texel buffer views too
    // (shader::VertexArena::Texels, set 2's last two bindings, draw table
    // entries of bindings::kTableTexelWords): by default on an Adreno under
    // Turnip, whose 6xx loads a storage buffer a dword at a time and whose
    // 7xx is faster with them too, and as MW2_VERTEX_TEXELS says where the
    // device has such views.
    bool     VertexTexels();
    // Whether pixel shaders read their draw's record and what they sample a
    // slot with as texels of the same views (shader::PixelArena::Texels; a
    // record then holds bindings::kRecordPixelTexels): by default on an
    // Adreno under Turnip, and as MW2_PIXEL_TEXELS says where the device
    // has such views.
    bool     PixelTexels();
    // Whether vertex shaders turn a position with a NaN in it into one far
    // outside the clip volume (shader::Translate's finitePosition): by
    // default on a Mali (vendor 0x13B5), whose compiler at r32p1 aborts on
    // the constant NaN a title's discarded vertex folds to (aw-recomp #2),
    // and as MW2_FINITE_POSITION=0|1 says, either way, anywhere.
    bool     FinitePosition();
    // Whether pixel shaders' colour arithmetic is marked RelaxedPrecision
    // (shader::Translate's relaxed): as MW2_RELAXED_PIXELS=0|1 says; off
    // without it.
    bool     RelaxedPixels();
    // Whether a sampler may be made with the mirror-once address mode
    // (VK_KHR_sampler_mirror_clamp_to_edge).
    bool     MirrorClampToEdge();

    // One thing the device did not have and what is done in its place, for
    // the line LogDeviceSummary writes: CreateDevice notes its own, and the
    // renderer the ones it decides (the depth format, the arena's shadow).
    void     NoteFallback(const char* what);
    // "device: <whose chip, which driver, which Vulkan>; fallbacks: ...": the
    // one line of the log that says what kind of device this is and what it
    // is doing without (docs/TESTING-MALI.md).
    void     LogDeviceSummary();
    // The same without "device: ", for the performance report a player
    // shares (adaptive.h); "no device" before there is one.
    std::string DeviceSummary();
    // What CreateDevice refused the device for ("descriptor indexing"), for
    // the message the app shows instead of a black screen; "" when it did
    // not refuse it.
    const char* Refusal();

    // The device has one queue, and the window thread and the GPU thread both
    // submit to it; Vulkan requires a queue to be externally synchronised.
    std::mutex& QueueMutex();

    // A VkResult that is not VK_SUCCESS. VK_ERROR_DEVICE_LOST also ends the run,
    // once, saying so: after the driver resets the GPU nothing submitted again
    // will finish, and a window left waiting on it stops answering its close
    // button. `where` names what was being waited for or submitted.
    bool Failed(int vkResult, const char* where);
    // What ending the run means is the runtime's business, not this file's --
    // the offline tools link it too. Without a handler a lost device is only
    // reported.
    void OnDeviceLost(void (*handler)(const char* why));

    // Opaque: VkDescriptorSetLayout, VkPipelineLayout.
    void* SetLayout(uint32_t set);
    void* Layout();

    // Creates one graphics pipeline through the pipeline cache: `createInfo`
    // is a VkGraphicsPipelineCreateInfo, `pipeline` a VkPipeline to fill, and
    // the answer a VkResult. The cache is several of the driver's, one still
    // added to and the ones closed before it (pipeline.cpp), so a creation is
    // first asked of each without compiling
    // (VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT) and compiled
    // only when none holds it. `fromCache`: 1 one of them held it, 0 the
    // driver compiled it, -1 not asked -- the device cannot be, there is no
    // cache, or the creation compiles nothing (a library of state alone, a
    // fast link). Any thread; on the phones one creation at a time, with the
    // cache to itself.
    int CreateGraphicsPipeline(const void* createInfo, void* pipeline, int* fromCache = nullptr);
    void SaveCache();
    // Whether the driver is given one creation at a time (a phone's, unless
    // it is Turnip): threads compiling side by side then only wait in turn.
    bool OneCreation();
    // Whether a first visit's pipelines are built side by side, with the
    // look-ahead (parallel_pipelines.h): a Mali under driver r41 with
    // threads to spare, unless MW2_PARALLEL_PIPELINES says otherwise.
    bool ParallelBuild();
    // Whether the device's driver is Mesa's Turnip (an Adreno's, the one the
    // app bundles): it builds whole pipelines, several at once.
    bool Turnip();

    // Creates and destroys a shader module: a stronger check than spirv-val,
    // because it is the compiler that will actually run the shader.
    bool CreateModule(const uint32_t* spirv, size_t words, const char** error);
}
