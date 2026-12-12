// The switches that look at what the renderer drew -- frame and target dumps,
// the flash recorder, the traces -- and the report.
#include "renderer_state.h"
#include "../../diagnostics.h"
#include "capture.h"
#include "display_table.h"
#include "host_read.h"
#include "texture_cache.h"
#include "../../player.h"
#include "../../log.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <deque>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <thread>
#include <utility>

#ifdef MW2_HAVE_VULKAN

namespace vk::renderer::detail
{
    // Which target each pass writes, and under what state, is what tells a depth
    // prepass from the world from the interface.
    uint64_t TracePasses()
    {
        static const uint64_t n = diag::Number("MW2_TRACE_PASSES");
        return n;
    }

    ShaderList::ShaderList(const char* variable)
    {
        for (const char* at = diag::Text(variable); at && *at; )
        {
            char* end = nullptr;
            const uint64_t hash = std::strtoull(at, &end, 16);
            if (end == at) break;
            hashes.push_back(hash);
            at = (*end == ',') ? end + 1 : end;
        }
    }

    const ShaderList& OnlyShaders()  { static const ShaderList l("MW2_ONLY_SHADER"); return l; }
    const ShaderList& SkipShaders()  { static const ShaderList l("MW2_SKIP_SHADER"); return l; }
    const ShaderList& TracedShaders() { static const ShaderList l("MW2_TRACE_SHADER_VERTS"); return l; }

    // The frame the traces start at. The draws before the menu are start-up,
    // which is not what a frame looks like.
    uint64_t TraceAfter()
    {
        static const uint64_t n = diag::Number("MW2_TRACE_RENDER_AFTER");
        return n;
    }

    // Where a trace should fire: standing where MW2_WALK_TO asked, or past the
    // frame MW2_TRACE_RENDER_AFTER names. Either is enough: the walk does not
    // always arrive.
    bool DiagnoseHere()
    {
        return (player::Walking() && player::Arrived()) ||
               (TraceAfter() && g.frames >= TraceAfter());
    }

    // The window shows the same image; this is how it is looked at when there
    // is no window, and the only way to compare two runs.
    const char* FrameDumpDirectory()
    {
        static const char* dir = diag::Text("MW2_DUMP_FRAMES");
        return dir;
    }

    // Frame numbers are not comparable between runs: the same second of the
    // level lands on a different frame every time, and a dump taken at a fixed
    // frame is a dump of whatever happened to be on screen. A dump taken at a
    // fixed second of the same scripted run is the same moment.
    bool FrameDumpDue()
    {
        static const double after = diag::Real("MW2_DUMP_FRAMES_AFTER_SECONDS");
        if (after <= 0.0) return true;
        static const std::chrono::steady_clock::time_point start =
            std::chrono::steady_clock::now();
        return std::chrono::duration<double>(
                   std::chrono::steady_clock::now() - start).count() >= after;
    }

    uint64_t FrameDumpEvery()
    {
        static const uint64_t n = std::max<uint64_t>(diag::Number("MW2_DUMP_FRAME_EVERY", 600), 1);
        return n;
    }

    // How an image in `layout` is written and used, for the barriers either
    // side of a copy out of it.
    struct LayoutUse { VkAccessFlags writes, accesses; VkPipelineStageFlags stages; };
    LayoutUse UseOf(VkImageLayout layout)
    {
        switch (layout)
        {
        case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
            return { VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                     VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                     VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT };
        case VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL:
            return { VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                     VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                         VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                     VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                         VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT };
        // A resolve: its copy's write was made visible to the shaders already.
        case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
            return { 0, VK_ACCESS_SHADER_READ_BIT, ReadStages() };
        // The frame's own copies and the display table's pass left it here.
        default:
            return { VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_SHADER_WRITE_BIT,
                     VK_ACCESS_TRANSFER_READ_BIT,
                     VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT };
        }
    }

    // RGBA pixels as a PNM in MW2_DUMP_FRAMES, saying how much of it is not black.
    void WriteDump(const char* name, const uint8_t* rgba, uint32_t width, uint32_t height)
    {
        char path[512];
        std::snprintf(path, sizeof path, "%s/%s.pnm", FrameDumpDirectory(), name);
        std::FILE* file = std::fopen(path, "wb");
        if (!file) return;
        std::fprintf(file, "P6\n%u %u\n255\n", width, height);
        const size_t pixels = size_t(width) * height;
        size_t lit = 0;
        for (size_t i = 0; i < pixels; i++)
        {
            std::fwrite(rgba + i * 4, 1, 3, file);
            lit += (rgba[i * 4] || rgba[i * 4 + 1] || rgba[i * 4 + 2]);
        }
        std::fclose(file);
        LOGI("renderer: wrote %s (%zu%% of pixels not black)", path, pixels ? lit * 100 / pixels : 0);
    }

    // Depth spends its whole range near one, so a linear ramp is a white page.
    // The picture is what the image holds, stretched over the range it uses.
    std::vector<uint8_t> DepthAsGrey(const uint8_t* texels, uint32_t width, uint32_t height,
                                     VkFormat format, const char* name)
    {
        const size_t pixels = size_t(width) * height;
        const bool packed = format == VK_FORMAT_D24_UNORM_S8_UINT ||
                            format == VK_FORMAT_X8_D24_UNORM_PACK32;
        std::vector<float> depth(pixels);
        float lo = 1e30f, hi = -1e30f;
        for (size_t i = 0; i < pixels; i++)
        {
            if (packed)
            {
                uint32_t bits;
                std::memcpy(&bits, texels + i * 4, 4);
                depth[i] = float(bits & 0xFFFFFF) / float(0xFFFFFF);
            }
            else std::memcpy(&depth[i], texels + i * 4, 4);
            lo = std::min(lo, depth[i]);
            hi = std::max(hi, depth[i]);
        }
        LOGI("renderer: %s depth spans %.6f..%.6f", name, lo, hi);
        const float span = hi > lo ? hi - lo : 1.0f;
        std::vector<uint8_t> grey(pixels * 4, 255);
        for (size_t i = 0; i < pixels; i++)
        {
            const uint8_t v = uint8_t(std::clamp((depth[i] - lo) / span, 0.0f, 1.0f) * 255.0f);
            grey[i * 4] = grey[i * 4 + 1] = grey[i * 4 + 2] = v;
        }
        return grey;
    }

    uint32_t TexelBytes(VkFormat format)
    {
        switch (format)
        {
        case VK_FORMAT_R16G16B16A16_SFLOAT: case VK_FORMAT_R16G16B16A16_SNORM:
        case VK_FORMAT_R32G32_SFLOAT:
            return 8;
        default:
            return 4;
        }
    }

    float HalfAsFloat(uint16_t half)
    {
        const uint32_t exponent = (half >> 10) & 31, mantissa = half & 1023;
        float value;
        if (exponent == 0) value = std::ldexp(float(mantissa), -24);
        else if (exponent == 31) value = mantissa ? 0.0f : 65504.0f;
        else value = std::ldexp(float(mantissa | 1024), int(exponent) - 25);
        return (half & 0x8000) ? -value : value;
    }

    // A colour image that is not four bytes a texel, as something to look at:
    // ten bits and floats are cut to 0..1, and the log says what range the
    // floats really span (a light accumulation is mostly above one).
    std::vector<uint8_t> ColourAsBytes(const uint8_t* texels, uint32_t width, uint32_t height,
                                       VkFormat format, const char* name)
    {
        const size_t pixels = size_t(width) * height;
        std::vector<uint8_t> out(pixels * 4, 255);
        float lo = 1e30f, hi = -1e30f;
        const auto put = [&](size_t i, int channel, float value) {
            lo = std::min(lo, value);
            hi = std::max(hi, value);
            out[i * 4 + channel] = uint8_t(std::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
        };
        for (size_t i = 0; i < pixels; i++)
        {
            if (format == VK_FORMAT_A2B10G10R10_UNORM_PACK32)
            {
                uint32_t bits;
                std::memcpy(&bits, texels + i * 4, 4);
                for (int c = 0; c < 3; c++) put(i, c, float((bits >> (10 * c)) & 1023) / 1023.0f);
            }
            else if (format == VK_FORMAT_R16G16B16A16_SFLOAT)
            {
                uint16_t half[4];
                std::memcpy(half, texels + i * 8, 8);
                for (int c = 0; c < 3; c++) put(i, c, HalfAsFloat(half[c]));
            }
            else if (format == VK_FORMAT_R32_SFLOAT)
            {
                float value;
                std::memcpy(&value, texels + i * 4, 4);
                for (int c = 0; c < 3; c++) put(i, c, value);
            }
            else if (format == VK_FORMAT_R16G16_SFLOAT)
            {
                uint16_t half[2];
                std::memcpy(half, texels + i * 4, 4);
                for (int c = 0; c < 2; c++) put(i, c, HalfAsFloat(half[c]));
                out[i * 4 + 2] = 0;
            }
            else std::memcpy(&out[i * 4], texels + i * 4, 4);
        }
        if (hi >= lo) LOGI("renderer: %s spans %.4f..%.4f", name, lo, hi);
        return out;
    }

    // Copies an image out and writes it, waiting for the copy. For the target
    // dumps, which are rare; the frame itself is copied inside its own command
    // buffer (RecordReadBack). `layout` is what the image is in and is left
    // in. A depth resolve is a depth/stencil image, and the colour aspect a
    // plain dump asks for does not exist on one: `aspect` says which to read
    // and `sourceFormat` how to turn what comes back into something to look at.
    //
    // The format also says how many bytes a texel is. The buffer was four
    // bytes a texel whatever the image: a copy out of Black Ops III's
    // 16_16_16_16_FLOAT surfaces wrote twice the buffer, the driver logged a
    // GPU error at the run's end (nvlddmkm, event 153), and the next start
    // of any build then hung in the driver before the renderer was ready,
    // in a process that could not be ended.
    void DumpImage(VkImage image, VkImageLayout layout, uint32_t width, uint32_t height,
                   const char* name, VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT,
                   VkFormat sourceFormat = VK_FORMAT_UNDEFINED)
    {
        const uint32_t bytes = width * height * (aspect == VK_IMAGE_ASPECT_COLOR_BIT ? TexelBytes(sourceFormat) : 4);
        VkBuffer buffer = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkBufferCreateInfo info{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
        info.size = bytes;
        info.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        if (vkCreateBuffer(g.device, &info, nullptr, &buffer) != VK_SUCCESS) return;
        VkMemoryRequirements needs{};
        vkGetBufferMemoryRequirements(g.device, buffer, &needs);
        const uint32_t type = FindMemory(needs.memoryTypeBits,
                                         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                         VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        VkMemoryAllocateInfo allocate{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
        allocate.allocationSize = needs.size;
        allocate.memoryTypeIndex = type;
        if (type == UINT32_MAX ||
            vkAllocateMemory(g.device, &allocate, nullptr, &memory) != VK_SUCCESS)
        {
            vkDestroyBuffer(g.device, buffer, nullptr);
            return;
        }
        vkBindBufferMemory(g.device, buffer, memory, 0);

        // Submitted from here, so after what the recorder thread still holds.
        vk::record::Drain();
        VkCommandBufferBeginInfo begin{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(g.setup, &begin);
        // After whatever wrote the image in the layout it is in, even when that
        // is already TRANSFER_SRC, and back afterwards for what uses it there.
        const LayoutUse use = UseOf(layout);
        // Depth and stencil change layout together; only the depth is read.
        const VkImageAspectFlags all = aspect == VK_IMAGE_ASPECT_DEPTH_BIT ? kDepthAspects : aspect;
        Barrier(g.setup, image, all, layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                use.writes, VK_ACCESS_TRANSFER_READ_BIT, use.stages, VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkBufferImageCopy region{};
        region.imageSubresource = { aspect, 0, 0, 1 };
        region.imageExtent = { width, height, 1 };
        vkCmdCopyImageToBuffer(g.setup, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                               buffer, 1, &region);
        if (layout != VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL)
            Barrier(g.setup, image, all, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, layout,
                    0, use.accesses, VK_PIPELINE_STAGE_TRANSFER_BIT, use.stages);
        vkEndCommandBuffer(g.setup);
        VkSubmitInfo submit{ VK_STRUCTURE_TYPE_SUBMIT_INFO };
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &g.setup;
        {
            std::lock_guard lock(vk::pipeline::QueueMutex());
            vkResetFences(g.device, 1, &g.setupFence);
            vkQueueSubmit(g.queue, 1, &submit, g.setupFence);
        }
        vk::pipeline::Failed(vkWaitForFences(g.device, 1, &g.setupFence, VK_TRUE, UINT64_MAX),
                             "the set-up fence");

        void* mapped = nullptr;
        if (vkMapMemory(g.device, memory, 0, bytes, 0, &mapped) == VK_SUCCESS)
        {
            const uint8_t* texels = static_cast<const uint8_t*>(mapped);
            if (aspect == VK_IMAGE_ASPECT_DEPTH_BIT)
                WriteDump(name, DepthAsGrey(texels, width, height, sourceFormat, name).data(),
                          width, height);
            else if (sourceFormat == VK_FORMAT_UNDEFINED || sourceFormat == VK_FORMAT_R8G8B8A8_UNORM)
                WriteDump(name, texels, width, height);
            else
                WriteDump(name, ColourAsBytes(texels, width, height, sourceFormat, name).data(), width, height);
            vkUnmapMemory(g.device, memory);
        }
        vkDestroyBuffer(g.device, buffer, nullptr);
        vkFreeMemory(g.device, memory, nullptr);
    }

    bool MakeReadBack()
    {
        if (g.readBack) return true;
        const VkDeviceSize bytes = VkDeviceSize(g.presentWidth) * g.presentHeight * 4;
        VkBufferCreateInfo info{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
        info.size = bytes;
        info.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        if (vkCreateBuffer(g.device, &info, nullptr, &g.readBack) != VK_SUCCESS) return false;
        VkMemoryRequirements needs{};
        vkGetBufferMemoryRequirements(g.device, g.readBack, &needs);
        // Cached if the device has it: the host reads every byte of it.
        const VkMemoryPropertyFlags visible = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                              VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        uint32_t type = FindMemory(needs.memoryTypeBits, visible | VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
        if (type == UINT32_MAX) type = FindMemory(needs.memoryTypeBits, visible);
        VkMemoryAllocateInfo allocate{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
        allocate.allocationSize = needs.size;
        allocate.memoryTypeIndex = type;
        void* mapped = nullptr;
        if (type == UINT32_MAX ||
            vkAllocateMemory(g.device, &allocate, nullptr, &g.readBackMemory) != VK_SUCCESS ||
            vkBindBufferMemory(g.device, g.readBack, g.readBackMemory, 0) != VK_SUCCESS ||
            vkMapMemory(g.device, g.readBackMemory, 0, bytes, 0, &mapped) != VK_SUCCESS)
        {
            LOGW("renderer: no buffer to read frames back into");
            return false;
        }
        g.readBackMapped = static_cast<const uint8_t*>(mapped);
        return true;
    }

    // The rectangle x0,y0 to x1,y1 of an RGBA image `width` wide.
    void WritePnm(const char* dir, const char* name, const std::vector<uint8_t>& rgba,
                  uint32_t width, uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1)
    {
        char path[512];
        std::snprintf(path, sizeof path, "%s/%s.pnm", dir, name);
        std::FILE* file = std::fopen(path, "wb");
        if (!file) return;
        std::fprintf(file, "P6\n%u %u\n255\n", x1 - x0, y1 - y0);
        for (uint32_t y = y0; y < y1; y++)
            for (uint32_t x = x0; x < x1; x++)
                std::fwrite(&rgba[(size_t(y) * width + x) * 4], 1, 3, file);
        std::fclose(file);
    }

    // The flash recorder, for flashes a person sees: the last
    // MW2_FLASH_FRAMES presented frames are kept, and F7 writes them all to
    // MW2_FLASH_DIR/mark_NN, named by both frame counters so each can be put
    // beside the texture lines of the same frame. The key comes a few hundred
    // milliseconds after the flash, which is why it is the frames *before* it.
    //
    // Keeping them reads every frame back and waits for it, which changes the
    // timing a race depends on; MW2_FLASH_FRAMES=0 keeps only the marks.
    struct FlashRecorder
    {
        struct Kept
        {
            std::vector<uint8_t> pixels;
            uint64_t frame = 0, textureFrame = 0;
            char stamp[24]{};
        };
        std::vector<Kept> ring;
        size_t next = 0;
        uint32_t width = 0, height = 0;
        uint32_t marks = 0;
    };
    FlashRecorder g_flashes;
    std::atomic<uint32_t> g_flashesSeen{ 0 };

    uint32_t FlashFramesKept()
    {
        static const uint32_t keep = uint32_t(diag::Number("MW2_FLASH_FRAMES"));
        return keep;
    }

    const char* FlashDirectory()
    {
        static const char* dir = diag::Text("MW2_FLASH_DIR") ?: "diagnosis/flashes";
        return dir;
    }

    void KeepFlashFrame(std::vector<uint8_t>&& rgba, uint32_t width, uint32_t height,
                        uint64_t frame)
    {
        FlashRecorder& f = g_flashes;
        if (rgba.size() < size_t(width) * height * 4) return;
        if (width != f.width || height != f.height)
        {
            f.ring.clear();
            f.next = 0;
            f.width = width;
            f.height = height;
        }
        if (f.ring.size() < FlashFramesKept()) f.ring.emplace_back();
        FlashRecorder::Kept& kept = f.ring[f.next];
        f.next = (f.next + 1) % FlashFramesKept();
        kept.pixels = std::move(rgba);
        kept.frame = frame;
        kept.textureFrame = vk::textures::FrameNumber();
        std::snprintf(kept.stamp, sizeof kept.stamp, "%s", mw2log::Stamp());
    }

    // MW2_FLASH_LONE=<percent>: a mark nobody pressed, at a frame unlike both
    // the one before it and the one after it over that share of the picture
    // (and those two alike there). A single wrong frame in several thousand
    // is found by no one watching, and its draws are gone a frame later.
    // Every eighth pixel of every eighth row is looked at.
    bool LoneFrameKept()
    {
        static const double share = diag::Real("MW2_FLASH_LONE", 0.0) / 100.0;
        const FlashRecorder& f = g_flashes;
        const size_t kept = f.ring.size();
        if (share <= 0.0 || kept < 3) return false;
        const uint8_t* after = f.ring[(f.next + kept - 1) % kept].pixels.data();
        const uint8_t* lone = f.ring[(f.next + kept - 2) % kept].pixels.data();
        const uint8_t* before = f.ring[(f.next + kept - 3) % kept].pixels.data();
        size_t looked = 0, unlike = 0;
        for (uint32_t y = 0; y < f.height; y += 8)
            for (uint32_t x = 0; x < f.width; x += 8, looked++)
            {
                const size_t at = (size_t(y) * f.width + x) * 4;
                int odd = 0, still = 0;
                for (int c = 0; c < 3; c++)
                {
                    odd = std::max(odd, std::min(std::abs(lone[at + c] - before[at + c]),
                                                 std::abs(lone[at + c] - after[at + c])));
                    still = std::max(still, std::abs(after[at + c] - before[at + c]));
                }
                unlike += odd > 24 && odd > 3 * still + 8;
            }
        return looked && double(unlike) / double(looked) >= share;
    }


    // The draw list kept beside the flash frames (see DrawRecord). Only while a
    // flash hunt keeps frames: every draw costs a record and a few hashes.
    struct DrawFrame
    {
        uint64_t frame = 0;
        bool world = false;
        std::vector<DrawRecord> draws;
        std::vector<DrawTexture> textures;
        std::vector<uint64_t> lateRestages;   // re-staged after the frame's draws were recorded
    };
    struct DrawLog
    {
        DrawFrame open;
        std::deque<DrawFrame> done;
        uint64_t lastVertexData = 0;
        uint32_t lastVertexAddress = 0;
    };
    DrawLog g_drawLog;

    bool RecordingDraws()
    {
        static const bool on = FlashFramesKept() > 0 &&
                               (diag::Flag("MW2_FLASH_HUNT") || diag::Flag("MW2_FLASH_DRAWS"));
        return on;
    }

    // Eight bytes at a time; a fingerprint, not a checksum anyone relies on.
    uint64_t Mix(uint64_t hash, const void* data, size_t size)
    {
        const uint8_t* bytes = static_cast<const uint8_t*>(data);
        hash ^= size * 0x9E3779B97F4A7C15ull;
        size_t at = 0;
        for (; at + 8 <= size; at += 8)
        {
            uint64_t word;
            std::memcpy(&word, bytes + at, 8);
            hash = (hash ^ word) * 0xFF51AFD7ED558CCDull;
            hash ^= hash >> 32;
        }
        for (; at < size; at++) hash = (hash ^ bytes[at]) * 0x100000001B3ull;
        return hash;
    }

    // A long window by its ends and its length: enough to tell another buffer
    // or a rewritten one, without hashing twenty megabytes a frame.
    uint64_t Sample(uint64_t hash, const uint8_t* bytes, size_t size)
    {
        constexpr size_t kEnd = 256;
        if (size <= 2 * kEnd) return Mix(hash, bytes, size);
        hash = Mix(hash, bytes, kEnd);
        hash = Mix(hash, bytes + size / 2 - kEnd / 2, kEnd);
        return Mix(hash, bytes + size - kEnd, kEnd) ^ size;
    }

    uint64_t WindowHash(const gpu::RegisterFile& r, uint32_t windowRegister, uint32_t needed)
    {
        const gpu::ConstantWindow window{ r[windowRegister] };
        const uint32_t base = std::min(window.Base(), 256u);
        const uint32_t first = gpu::kConstantBaseAlu + base * 4;
        return Mix(base, &r.values[first], size_t(std::min(needed, 512u - base)) * 16);
    }

    void WriteDrawFrame(const std::string& dir, const DrawFrame& f)
    {
        char name[640];
        std::snprintf(name, sizeof name, "%s/draws_r%06llu.txt", dir.c_str(),
                      (unsigned long long)f.frame);
        FILE* out = std::fopen(name, "w");
        if (!out) return;
        std::fprintf(out, "frame %llu world %d draws %zu\n", (unsigned long long)f.frame,
                     f.world ? 1 : 0, f.draws.size());
        std::fprintf(out, "late-restaged");
        for (uint64_t id : f.lateRestages) std::fprintf(out, " %llx", (unsigned long long)id);
        std::fprintf(out, "\n");
        for (size_t i = 0; i < f.draws.size(); i++)
        {
            const DrawRecord& d = f.draws[i];
            std::fprintf(out,
                         "%zu vs=%016llx ps=%016llx tgt=%u/%u/%u/%u prim=%u n=%u va=%08x ia=%08x"
                         " dc=%08x bl=%08x cm=%08x mc=%08x cc=%08x ci=%08x ar=%08x em=%u"
                         " vc=%016llx pc=%016llx fc=%016llx vd=%016llx ix=%016llx",
                         i, (unsigned long long)d.vertexShader, (unsigned long long)d.pixelShader,
                         d.colourTile, d.pitch, d.samples, d.depthTile, d.primitive, d.count,
                         d.vertexAddress, d.indexAddress,
                         d.depthControl, d.blend, d.colourMask, d.modeCntl, d.colourControl,
                         d.colourInfo, d.alphaRef, d.edramMode,
                         (unsigned long long)d.vertexConstants, (unsigned long long)d.pixelConstants,
                         (unsigned long long)d.fetchConstants, (unsigned long long)d.vertexData,
                         (unsigned long long)d.indices);
            for (uint32_t t = 0; t < d.textureCount; t++)
            {
                const DrawTexture& x = f.textures[d.textureFirst + t];
                std::fprintf(out, " t%u=%c:%08x:%u:%ux%u:%llx:v%u:w%08x,%08x,%08x,%08x,%08x,%08x", x.slot,
                             x.resolved ? 'R' : 'T', x.address, x.format, x.width, x.height,
                             (unsigned long long)x.id, x.version,
                             x.words[0], x.words[1], x.words[2], x.words[3], x.words[4], x.words[5]);
            }
            if (d.skipped) std::fprintf(out, " SKIPPED=\"%s\"", d.skipped);
            std::fprintf(out, "\n");
        }
        std::fclose(out);
    }

    // On the render thread, the frame after the key.
    void WriteFlashes()
    {
        const uint32_t seen = g_flashesSeen.load(std::memory_order_relaxed);
        FlashRecorder& f = g_flashes;
        if (seen == f.marks) return;
        f.marks = seen;
        player::Where here{};
        const bool located = player::Locate(here);
        LOGW("FLASH MARK %u: now at renderer frame %llu, texture frame %llu%s", seen,
             (unsigned long long)g.frames, (unsigned long long)vk::textures::FrameNumber(),
             located ? [&] { static char b[96];
                             std::snprintf(b, sizeof b, ", standing at %.1f %.1f %.1f yaw %.1f",
                                           here.x, here.y, here.z, here.yaw);
                             return b; }()
                     : "");
        if (f.ring.empty()) return;
        // Oldest first, written off this thread: a second of frames is a few
        // hundred megabytes and the game should not stop for it.
        std::vector<FlashRecorder::Kept> frames;
        frames.reserve(f.ring.size());
        for (size_t i = 0; i < f.ring.size(); i++)
            frames.push_back(std::move(f.ring[(f.next + i) % f.ring.size()]));
        f.ring.clear();
        f.next = 0;
        char dir[512];
        std::snprintf(dir, sizeof dir, "%s/mark_%02u", FlashDirectory(), seen);
        std::error_code ignored;
        std::filesystem::create_directories(dir, ignored);
        LOGW("FLASH MARK %u: writing %zu frames, renderer %llu..%llu, texture %llu..%llu, to %s",
             seen, frames.size(), (unsigned long long)frames.front().frame,
             (unsigned long long)frames.back().frame,
             (unsigned long long)frames.front().textureFrame,
             (unsigned long long)frames.back().textureFrame, dir);
        // The draw lists of the same frames, taken now: the ring moves on.
        std::vector<DrawFrame> draws;
        for (DrawFrame& d : g_drawLog.done)
            if (d.frame >= frames.front().frame && d.frame <= frames.back().frame)
                draws.push_back(std::move(d));
        g_drawLog.done.clear();
        std::thread([frames = std::move(frames), draws = std::move(draws), path = std::string(dir),
                     width = f.width, height = f.height] {
            for (const DrawFrame& d : draws) WriteDrawFrame(path, d);
            for (const FlashRecorder::Kept& kept : frames)
            {
                char name[96];
                std::snprintf(name, sizeof name, "r%06llu_t%06llu",
                              (unsigned long long)kept.frame,
                              (unsigned long long)kept.textureFrame);
                WritePnm(path.c_str(), name, kept.pixels, width, 0, 0, width, height);
            }
        }).detach();
    }

    // Kept as text because the report is written after the images are gone.
    void SummariseTargets()
    {
        g.targetSummary.clear();
        for (const auto& [key, target] : g.targets)
        {
            if (!target.depth && !target.draws && !target.presented) continue;
            char line[224];
            std::snprintf(line, sizeof line,
                          target.depth
                            ? "%ux%u DEPTH at tile %u, pitch %u, format %u, %ux MSAA drawn %ux:"
                              " %llu draws in %llu of %llu frames, presented %llu times"
                            : "%ux%u colour at tile %u, pitch %u, format %u, %ux MSAA drawn %ux:"
                              " %llu draws in %llu of %llu frames, presented %llu times",
                          target.width, target.height, key.baseTile, key.pitch, target.guestFormat,
                          1u << key.samples, unsigned(target.samples), (unsigned long long)target.draws,
                          (unsigned long long)target.framesWithColour,
                          (unsigned long long)g.frames,
                          (unsigned long long)target.presented);
            g.targetSummary.push_back(line);
        }
    }

    // MW2_DUMP_TARGETS: every colour target, depth target and resolve destination
    // beside the frame. A piece of world that does not appear was either never
    // submitted or rejected, and only the targets tell the two apart.
    void DumpTargets()
    {
        char name[96];
        for (const auto& [key, target] : g.targets)
        {
            if (target.depth || !target.draws || target.samples > 1) continue;
            std::snprintf(name, sizeof name, "frame_%06llu_tile%u_fmt%u_%ux%u_%ux",
                          (unsigned long long)g.frames, key.baseTile, target.guestFormat,
                          target.width, target.height, 1u << key.samples);
            DumpImage(target.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                      target.width * target.scale, std::min(target.height, 1024u) * target.scale, name,
                      VK_IMAGE_ASPECT_COLOR_BIT, target.format);
        }

        // A multisampled image cannot be copied out, so it is resolved into its
        // twin first, and every depth image is made ready to be copied from:
        // all of it recorded and submitted before the copies read what it wrote.
        struct Shot { VkImage image; uint32_t tile, samples; Target* target; };
        std::vector<Shot> shots;
        for (auto& [key, target] : g.targets)
        {
            if (!target.draws || (!target.depth && target.samples == 1)) continue;
            if (!BeginFrame()) break;
            const uint32_t tall = std::min(target.height, 1024u);
            VkImage image = target.depth ? BeginReadingDepth(target, { 0, 0 }, target.width, tall)
                                         : BeginReadingColour(target, { 0, 0 }, target.width, tall);
            if (image) shots.push_back({ image, key.baseTile, key.samples, &target });
        }
        if (!shots.empty()) Submit(true);
        for (const Shot& shot : shots)
        {
            const Target& target = *shot.target;
            const uint32_t tall = std::min(target.height, 1024u);
            if (target.depth)
                std::snprintf(name, sizeof name, "frame_%06llu_depth_tile%u_%ux%u_%ux",
                              (unsigned long long)g.frames, shot.tile, target.width, tall, 1u << shot.samples);
            else
                std::snprintf(name, sizeof name, "frame_%06llu_tile%u_fmt%u_%ux%u_%ux",
                              (unsigned long long)g.frames, shot.tile, target.guestFormat,
                              target.width, target.height, 1u << shot.samples);
            DumpImage(shot.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, target.width * target.scale,
                      tall * target.scale, name,
                      target.depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT,
                      target.depth ? g.depthFormat : target.format);
        }
        for (const Shot& shot : shots)
            if (shot.target->depth && BeginFrame()) EndReadingDepth(*shot.target);

        for (const auto& [address, ring] : g.resolvedTo)
        {
            const Resolved& resolved = ring.copies[ring.newest];
            if (!resolved.image) continue;
            std::snprintf(name, sizeof name, "frame_%06llu_resolve_%08X%s",
                          (unsigned long long)g.frames, address & ~1u,
                          resolved.depth ? "_depth" : "");
            DumpImage(resolved.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                      resolved.width * resolved.scale, resolved.height * resolved.scale, name,
                      resolved.depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT,
                      resolved.format);
        }
    }

    // MW2_DUMP_RESOLVES: in a frame that is dumped, what every resolve copied
    // out, in the frame's order, before the clear the resolve asks for. Black
    // Ops III's resolves clear what they read, so the surfaces at the frame's
    // end (MW2_DUMP_TARGETS) are all empty and say nothing of which pass
    // lost the picture. The frame is submitted and waited for at each.
    bool DumpingResolves()
    {
        if constexpr (!diag::kOn) return false;
        static const bool on = diag::Flag("MW2_DUMP_RESOLVES");
        return on && FrameDumpDirectory() && ((g.frames + 1) % FrameDumpEvery()) == 0 && FrameDumpDue();
    }

    void DumpResolve(const Resolved& into, uint32_t destination, const TargetKey& from)
    {
        static uint64_t frame = UINT64_MAX;
        static uint32_t ordinal = 0;
        if (std::exchange(frame, g.frames) != g.frames) ordinal = 0;
        if (!Submit(true)) return;
        char name[112];
        std::snprintf(name, sizeof name, "frame_%06llu_r%02u_%08X_%s_tile%u_pitch%u_%ux",
                      (unsigned long long)g.frames, ordinal++, destination, into.depth ? "depth" : "colour",
                      from.baseTile, from.pitch, 1u << from.samples);
        DumpImage(into.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                  into.width * into.scale, into.height * into.scale, name,
                  into.depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT, into.format);
        BeginFrame();
    }

    // MW2_FRAME_HASHES=<file>: a line for every finished frame, its number,
    // what its pixels sign as and whether it drew the world. Two runs over
    // the same recorded stream (gpu/stream.h) are compared by it: frames
    // that sign the same are the same to the bit.
    std::FILE* FrameHashFile()
    {
        static std::FILE* const file = [] {
            const char* path = diag::Text("MW2_FRAME_HASHES");
            return path ? std::fopen(path, "w") : nullptr;
        }();
        return file;
    }

    uint64_t SignFrame(const uint8_t* bytes, size_t size)
    {
        uint64_t hash = 0x9E3779B97F4A7C15ull ^ size;
        size_t at = 0;
        for (; at + 8 <= size; at += 8)
        {
            uint64_t word;
            std::memcpy(&word, bytes + at, 8);
            hash = (hash ^ word) * 0x9E3779B97F4A7C15ull;
            hash ^= hash >> 29;
        }
        for (; at < size; at++) hash = (hash ^ bytes[at]) * 0x100000001B3ull;
        return hash;
    }

    FrameReadBacks PlanReadBacks()
    {
        FrameReadBacks plan;
        if constexpr (!diag::kOn) return plan;
        plan.dump = FrameDumpDirectory() && ((g.frames + 1) % FrameDumpEvery()) == 0 &&
                    FrameDumpDue();
        plan.keep = FlashFramesKept() > 0;
        plan.hash = FrameHashFile() != nullptr;
        return plan;
    }

    void RecordReadBack(VkImage present)
    {
        if (!MakeReadBack()) return;
        VkBufferImageCopy region{};
        region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        region.imageExtent = { g.presentWidth, g.presentHeight, 1 };
        const VkBufferMemoryBarrier toHost = vk::host_read::AfterTransfer(g.readBack, 0, VK_WHOLE_SIZE);
        Record([=](VkCommandBuffer command) {
            vkCmdCopyImageToBuffer(command, present, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                   toHost.buffer, 1, &region);
            vkCmdPipelineBarrier(command, vk::host_read::kFrom, vk::host_read::kTo, 0, 0, nullptr, 1, &toHost,
                                 0, nullptr);
        });
    }

    void ExamineFrame(bool worldDrawn, const FrameReadBacks& plan)
    {
        if constexpr (!diag::kOn) return;
        if (TracePasses() && DiagnoseHere()) g.passFrames++;
        std::vector<uint8_t> frame;
        if (plan.Any() && g.readBackMapped)
            frame.assign(g.readBackMapped,
                         g.readBackMapped + size_t(g.presentWidth) * g.presentHeight * 4);
        if (plan.hash && !frame.empty())
        {
            std::fprintf(FrameHashFile(), "%llu %016llx %d\n", (unsigned long long)g.frames,
                         (unsigned long long)SignFrame(frame.data(), frame.size()), worldDrawn ? 1 : 0);
            std::fflush(FrameHashFile());
        }

        static const bool onlyWorld = diag::Flag("MW2_DUMP_WORLD_FRAMES");
        static const bool targetsToo = diag::Flag("MW2_DUMP_TARGETS");
        if (plan.dump && !frame.empty() && (!onlyWorld || worldDrawn))
        {
            char name[64];
            std::snprintf(name, sizeof name, "frame_%06llu", (unsigned long long)g.frames);
            WriteDump(name, frame.data(), g.presentWidth, g.presentHeight);
            if (targetsToo) DumpTargets();
        }
        if (plan.keep && !frame.empty())
        {
            KeepFlashFrame(std::move(frame), g.presentWidth, g.presentHeight, g.frames);
            if (LoneFrameKept()) vk::renderer::FlashSeen("MW2_FLASH_LONE");
        }
        // MW2_FLASH_MARK_AT=<seconds>: a mark nobody pressed, to test the
        // recorder in a run with no one watching.
        static const double markAt = diag::Real("MW2_FLASH_MARK_AT", 0.0);
        static const auto started = std::chrono::steady_clock::now();
        static bool marked = false;
        if (markAt > 0 && !marked &&
            std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count() >= markAt)
        {
            marked = true;
            vk::renderer::FlashSeen("MW2_FLASH_MARK_AT");
        }
        WriteFlashes();
    }
}


namespace vk::renderer::detail
{
    DrawRecord* BeginDrawRecord(const gpu::RegisterFile& r, uint64_t vertexShader,
                                uint64_t pixelShader, uint32_t primitive, uint32_t count,
                                uint32_t indexAddress)
    {
        if (!RecordingDraws()) return nullptr;
        DrawRecord& d = g_drawLog.open.draws.emplace_back();
        d.vertexShader = vertexShader;
        d.pixelShader = pixelShader;
        d.primitive = primitive;
        d.count = count;
        d.indexAddress = indexAddress;
        const gpu::SurfaceInfo surface{ r[gpu::RB_SURFACE_INFO] };
        d.colourTile = gpu::ColorInfo{ r[gpu::RB_COLOR_INFO] }.BaseTile();
        d.depthTile = gpu::DepthInfo{ r[gpu::RB_DEPTH_INFO] }.BaseTile();
        d.pitch = surface.Pitch();
        d.samples = surface.MsaaSamples();
        d.depthControl = r[gpu::RB_DEPTHCONTROL];
        d.blend = r[gpu::RB_BLENDCONTROL0];
        d.colourMask = r[gpu::RB_COLOR_MASK];
        d.modeCntl = r[gpu::PA_SU_SC_MODE_CNTL];
        d.colourControl = r[gpu::RB_COLORCONTROL];
        d.colourInfo = r[gpu::RB_COLOR_INFO];
        d.alphaRef = r[gpu::RB_ALPHA_REF];
        d.edramMode = r[gpu::RB_MODECONTROL] & 7;
        d.fetchConstants = Mix(0, &r.values[gpu::kConstantBaseFetch], 32 * 6 * 4);
        d.textureFirst = uint32_t(g_drawLog.open.textures.size());
        return &d;
    }

    void NoteDrawTexture(uint32_t slot, const gpu::TextureFetch& fetch, uint64_t id, bool resolved)
    {
        if (!g.drawRecord) return;
        DrawTexture texture{ slot, fetch.BaseAddress(), fetch.Format(),
                             fetch.Width(), fetch.Height(), id,
                             resolved ? 0u : vk::textures::Version(id), resolved };
        std::memcpy(texture.words, fetch.d, sizeof texture.words);
        g_drawLog.open.textures.push_back(texture);
        g.drawRecord->textureCount++;
    }

    void NoteVertexBuffer(uint32_t physical)
    {
        if (g.drawRecord && !g.drawRecord->vertexAddress) g.drawRecord->vertexAddress = physical;
    }

    void NoteVertexWindow(const uint8_t* bytes, size_t size)
    {
        if (!g.drawRecord) return;
        if (!bytes)
        {
            g.drawRecord->vertexData = g_drawLog.lastVertexData;
            g.drawRecord->vertexAddress = g_drawLog.lastVertexAddress;
            return;
        }
        g.drawRecord->vertexData = Sample(g.drawRecord->vertexData, bytes, size);
        g_drawLog.lastVertexData = g.drawRecord->vertexData;
        g_drawLog.lastVertexAddress = g.drawRecord->vertexAddress;
    }

    void NoteConstantWindows(const gpu::RegisterFile& r, uint32_t vertexNeeded, uint32_t pixelNeeded)
    {
        if (!g.drawRecord) return;
        g.drawRecord->vertexConstants = WindowHash(r, gpu::SQ_VS_CONST, vertexNeeded);
        g.drawRecord->pixelConstants = WindowHash(r, gpu::SQ_PS_CONST, pixelNeeded);
    }

    void NoteIndices(const uint8_t* bytes, size_t size)
    {
        if (g.drawRecord) g.drawRecord->indices = Sample(0, bytes, size);
    }

    void EndFrameDraws(uint64_t frame, bool worldDrawn)
    {
        // The frame's late re-stages are taken every frame, kept or not.
        if (!RecordingDraws())
        {
            std::vector<uint64_t> unkept;
            vk::textures::TakeLateRestages(unkept);
            return;
        }
        DrawFrame& f = g_drawLog.open;
        f.frame = frame;
        f.world = worldDrawn;
        vk::textures::TakeLateRestages(f.lateRestages);
        g_drawLog.done.push_back(std::move(f));
        g_drawLog.open = DrawFrame{};
        while (g_drawLog.done.size() > FlashFramesKept() + 4) g_drawLog.done.pop_front();
    }
}

namespace vk::renderer::detail
{
    namespace
    {
        struct VertexWeight { uint64_t draws = 0, vertices = 0; uint32_t loads[shader::kLoadKinds]{}; };
        // The ring consumer's alone, so no lock.
        std::unordered_map<uint64_t, VertexWeight> g_vertexWeight;
    }

    void NoteVertexWeight(uint64_t vertexHash, const shader::Translation& program, uint32_t vertices)
    {
        VertexWeight& weight = g_vertexWeight[vertexHash];
        if (!weight.draws) std::copy_n(program.loads, size_t(shader::kLoadKinds), weight.loads);
        weight.draws++;
        weight.vertices += vertices;
    }

    void ReportVertexWeight()
    {
        if (g_vertexWeight.empty()) return;
        std::vector<std::pair<uint64_t, VertexWeight>> ranked(g_vertexWeight.begin(), g_vertexWeight.end());
        const size_t shown = std::min<size_t>(ranked.size(), 40);
        std::partial_sort(ranked.begin(), ranked.begin() + shown, ranked.end(),
                          [](const auto& a, const auto& b) { return a.second.vertices > b.second.vertices; });
        // What the vertices drawn load from the arena, all programs together:
        // which kind of load a cheaper form would save the most of.
        uint64_t all[shader::kLoadKinds]{}, vertices = 0;
        for (const auto& [hash, weight] : ranked)
        {
            vertices += weight.vertices;
            for (uint32_t k = 0; k < shader::kLoadKinds; k++) all[k] += weight.vertices * weight.loads[k];
        }
        static const char* const kKinds[shader::kLoadKinds] = {
            "draw table", "record", "constant table", "constants", "fetch constants", "vertex data", "other" };
        char text[256];
        const auto describe = [&](auto&& per) {
            int n = 0;
            for (uint32_t k = 0; k < shader::kLoadKinds; k++)
                n += std::snprintf(text + n, sizeof text - size_t(n), "%s%.1f %s", k ? ", " : "", per(k), kKinds[k]);
        };
        if (vertices)
        {
            describe([&](uint32_t k) { return double(all[k]) / double(vertices); });
            LOGI("shaderstats: weight of %llu vertices, arena loads each: %s", (unsigned long long)vertices, text);
        }
        for (size_t i = 0; i < shown; ++i)
        {
            describe([&](uint32_t k) { return double(ranked[i].second.loads[k]); });
            LOGI("shaderstats: weight vs %016llx: %llu draws, %llu vertices, arena loads each: %s",
                 (unsigned long long)ranked[i].first, (unsigned long long)ranked[i].second.draws,
                 (unsigned long long)ranked[i].second.vertices, text);
        }
    }

    namespace
    {
        // The ring consumer's alone.
        struct Primitives
        {
            static constexpr uint32_t kSizes = 7;
            uint64_t firstFrame = 0, lastFrame = 0;
            uint64_t draws = 0, triangles = 0, depthOnly = 0;
            uint64_t byCull[4]{};                       // none, front, back, both
            uint64_t sizeDraws[kSizes]{}, sizeTriangles[kSizes]{};
            uint64_t joined = 0, joinedOtherPixelState = 0;
        } g_primitives;
        constexpr uint32_t kSizeLimits[Primitives::kSizes] = { 2, 8, 32, 128, 512, 2048, UINT32_MAX };
    }

    void NotePrimitives(VkPrimitiveTopology topology, uint32_t corners, uint32_t modeCntl, bool depthOnly,
                        bool joins, bool pixelStateChanged)
    {
        if (!g.worldFrames) return;
        Primitives& p = g_primitives;
        if (!p.firstFrame) p.firstFrame = g.worldFrames;
        p.lastFrame = g.worldFrames;
        const uint32_t triangles = topology == VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST ? corners / 3
                                 : topology == VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP ||
                                   topology == VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN ? (corners > 2 ? corners - 2 : 0)
                                 : 0;
        VkCullModeFlags cull = 0;
        VkFrontFace front{};
        FacesFor(modeCntl, cull, front);
        p.draws++;
        p.triangles += triangles;
        if (depthOnly) p.depthOnly += triangles;
        p.byCull[cull & 3] += triangles;
        uint32_t size = 0;
        while (triangles > kSizeLimits[size]) size++;
        p.sizeDraws[size]++;
        p.sizeTriangles[size] += triangles;
        if (joins)
        {
            p.joined++;
            if (pixelStateChanged) p.joinedOtherPixelState++;
        }
    }

    void ReportPrimitives()
    {
        const Primitives& p = g_primitives;
        if (!p.draws) return;
        const double frames = double(p.lastFrame - p.firstFrame + 1);
        const double all = double(std::max<uint64_t>(p.triangles, 1));
        LOGI("primitives: in play, %.0f draws and %.0f triangles a frame over %.0f frames; %.1f%% of the triangles"
             " drawn for depth alone; culled: %.1f%% back faces, %.1f%% front faces, %.1f%% both, %.1f%% neither",
             double(p.draws) / frames, double(p.triangles) / frames, frames, 100.0 * double(p.depthOnly) / all,
             100.0 * double(p.byCull[VK_CULL_MODE_BACK_BIT]) / all, 100.0 * double(p.byCull[VK_CULL_MODE_FRONT_BIT]) / all,
             100.0 * double(p.byCull[3]) / all, 100.0 * double(p.byCull[0]) / all);
        char text[320];
        int n = 0;
        for (uint32_t size = 0; size < Primitives::kSizes; size++)
        {
            char limit[24];
            if (kSizeLimits[size] == UINT32_MAX) std::snprintf(limit, sizeof limit, "more");
            else std::snprintf(limit, sizeof limit, "up to %u", kSizeLimits[size]);
            n += std::snprintf(text + n, sizeof text - size_t(n), "%s%s: %.0f draws, %.0f triangles", size ? "; " : "",
                               limit, double(p.sizeDraws[size]) / frames, double(p.sizeTriangles[size]) / frames);
        }
        LOGI("primitives: a frame's draws by their triangles: %s", text);
        LOGI("primitives: %.0f draws a frame joined the run before them, %.0f of those with other pixel textures"
             " or another alpha test than the draw before", double(p.joined) / frames,
             double(p.joinedOtherPixelState) / frames);
    }
}

using namespace vk::renderer::detail;

// From the window thread on F7, or the input poll on the pad's Y. Logged here,
// at the moment of the press, so the time on the line is the time the person
// reacted. Any thread: a count and a line.
void vk::renderer::FlashSeen(const char* how)
{
    const uint32_t n = g_flashesSeen.fetch_add(1, std::memory_order_relaxed) + 1;
    LOGW("FLASH MARK %u: %s pressed", n, how);
}

void vk::renderer::Report()
{
    ReportVertexWeight();
    ReportPrimitives();
    if constexpr (!diag::kOn) return;
    vk::capture::Report();
    vk::display::Report();
    if (!g.draws && !g.frames) return;
    if (g.device) { g.pipelineCount = g.pipelines.size(); g.shaderCount = g.shaders.size(); }
    LOGI("renderer: %llu frames, %llu of %llu draws recorded, %llu resolves (%llu of depth),"
         " %zu pipelines over %zu shaders",
         (unsigned long long)g.frames, (unsigned long long)g.drawsRecorded,
         (unsigned long long)g.draws, (unsigned long long)g.resolves,
         (unsigned long long)g.depthResolves, g.pipelineCount, g.shaderCount);
    if (const GatheredCounts& made = Gathered(); made.draws)
        LOGI("renderer: %llu draws made, %llu of them in %llu runs made with one call each,"
             " %llu on their own", (unsigned long long)made.draws.load(),
             (unsigned long long)made.inRuns.load(), (unsigned long long)made.runs.load(),
             (unsigned long long)made.alone.load());
    if (const GatheredCounts& made = Gathered(); made.bare || made.testsAgain)
        LOGI("renderer: %llu hardware draws were begun by a draw that set nothing (a run cut in two: a chunk of the"
             " index stream ended, another call came between, a draw was skipped); %llu hardware draws that sent no"
             " depth or stencil tests of their own were sent the last ones again (MW2_STATE_AT_DRAWS=%u)",
             (unsigned long long)made.bare.load(), (unsigned long long)made.testsAgain.load(), dispatch.stateAtDraws);
    if (g.cutoutsOwed)
        LOGI("renderer: %llu hardware draws of a cutout that writes its depth sent no tests of their own, in %llu of"
             " %llu frames: what a Mali's driver at r38 to r44 draws whole unless they are sent again"
             " (MW2_STATE_AT_DRAWS=%u)", (unsigned long long)g.cutoutsOwed, (unsigned long long)g.cutoutsOwedFrames,
             (unsigned long long)g.frames, dispatch.stateAtDraws);
    if (IndexChunk() != kIndexChunk)
        LOGI("renderer: the index stream's chunks were %u KB (MW2_DEBUG_INDEX_CHUNK)", IndexChunk() >> 10);
    if (CutRuns())
        LOGI("renderer: every %uth draw that would have gone into the hardware draw before it began one of its own"
             " (MW2_DEBUG_CUT_RUNS)", CutRuns());
    if (g.guestQueriesUnanswered)
        LOGI("renderer: %llu occlusion queries left without a count by the driver, counted as nothing",
             (unsigned long long)g.guestQueriesUnanswered);
    if (g.textureSlotsKept || g.textureSlotsLookedUp)
        LOGI("renderer: texture slots bound: %llu kept from the draw before, %llu bound again without a lookup,"
             " %llu looked up",
             (unsigned long long)g.textureSlotsKept, (unsigned long long)g.textureSlotsBoundAgain,
             (unsigned long long)g.textureSlotsLookedUp);
    if (g.drawNanoseconds || g.submitNanoseconds)
        LOGI("renderer: %llu ms in Draw (%llu ms of it binding textures), %llu ms in Resolve,"
             " %llu ms in Submit, %llu ms waiting for the queue",
             (unsigned long long)(g.drawNanoseconds / 1000000),
             (unsigned long long)(g.textureNanoseconds / 1000000),
             (unsigned long long)(g.resolveNanoseconds / 1000000),
             (unsigned long long)(g.submitNanoseconds / 1000000),
             (unsigned long long)(g.fenceNanoseconds / 1000000));
    if (g.constantsNanoseconds || g.recordNanoseconds)
        LOGI("renderer: of that, %llu ms on targets and passes, %llu ms on indices,"
             " %llu ms assembling constants, %llu ms on pipeline and texture state"
             " (%llu ms of it choosing pipelines), %llu ms recording commands",
             (unsigned long long)(g.setupNanoseconds / 1000000),
             (unsigned long long)(g.indexNanoseconds / 1000000),
             (unsigned long long)(g.constantsNanoseconds / 1000000),
             (unsigned long long)(g.stateNanoseconds / 1000000),
             (unsigned long long)(g.pipelineNanoseconds / 1000000),
             (unsigned long long)(g.recordNanoseconds / 1000000));
    stutters::Report();
    ReportPreparing();
    if (g.worldFrames > 1)
    {
        const double seconds =
            std::chrono::duration<double>(g.lastWorldAt - g.firstWorldAt).count();
        LOGI("renderer: %llu world frames in the %.1f s from the start of play to the last:"
             " %.1f a second in play", (unsigned long long)g.worldFrames, seconds,
             seconds > 0 ? double(g.worldFrames - 1) / seconds : 0.0);
    }
    if (g.submits)
        LOGI("renderer: %llu submissions, %llu us of waiting each, in %llu segments more:"
             " %llu at the %llu points the command processor reported work done, %llu"
             " because the image pool was about to copy over a texture the segment samples",
             (unsigned long long)g.submits,
             (unsigned long long)(g.fenceNanoseconds / g.submits / 1000),
             (unsigned long long)g.segments,
             (unsigned long long)(g.segments - g.streamWriteSegments),
             (unsigned long long)g.completions, (unsigned long long)g.streamWriteSegments);
    vk::record::Report();
    if (g.prewarmWanted)
        LOGI("renderer: %u of %u pipelines were ready before the first draw (%llu us)",
             g.prewarmed, g.prewarmWanted, (unsigned long long)g.prewarmMicroseconds);
    LOGI("renderer: %llu ms translating shaders, %llu ms compiling pipelines"
         " (%llu us each)",
         (unsigned long long)(g.translateMicroseconds / 1000),
         (unsigned long long)(g.compileMicroseconds / 1000),
         (unsigned long long)(g.pipelineCount ? g.compileMicroseconds / g.pipelineCount : 0));
    ReportAsyncPipelines();
    for (const std::string& line : g.targetSummary) LOGI("renderer: %s", line.c_str());
    if (g.resolveImagesMade)
        LOGI("renderer: %llu resolve destination images made (each after the first costs"
             " a device wait)", (unsigned long long)g.resolveImagesMade);
    if (g.luminanceWrites)
        LOGI("renderer: the scene's luminance was written back %llu times, %.1f frames after its"
             " resolve on average, with no wait",
             (unsigned long long)g.luminanceWrites,
             double(g.luminanceFramesLate) / double(g.luminanceWrites));
    if (g.frames)
    {
        // Per frame, because the arena is per frame: what matters is whether a
        // frame's copies fit, and which kind does not.
        LOGI("renderer: frame arena peak %u KB of %u KB, per frame:",
             g.arenaPeak >> 10, g.arenaBytes >> 10);
        for (uint32_t kind = 0; kind < kArenaKinds; kind++)
            LOGI("           %-12s %6llu KB copied, %6llu KB reused",
                 kArenaNames[kind],
                 (unsigned long long)(g.arenaWritten[kind] / g.frames >> 10),
                 (unsigned long long)(g.arenaReused[kind] / g.frames >> 10));
    }
    if (g.vertsMatched)
        LOGI("renderer: %llu draws ran the shader MW2_TRACE_SHADER_VERTS named,"
             " %llu of them where the dump was asked for",
             (unsigned long long)g.vertsMatched, (unsigned long long)g.vertsTraced);
    // Always said, so that a run with none of them says so too.
    LOGI("renderer: clears: %llu wide halves of a clearing pair were drawn where the half before them went,"
         " %llu of them elsewhere than the lowest sample count's surface of the row; a depth-only rectangle"
         " cleared a colour image over its tiles whole %llu times (%llu of them where the rule before this"
         " one left it) and in part %llu times",
         (unsigned long long)g.clearsPaired, (unsigned long long)g.clearsPairedElsewhere,
         (unsigned long long)g.coloursClearedWhole, (unsigned long long)g.coloursClearedAnew,
         (unsigned long long)g.coloursClearedInPart);
    LOGI("renderer: %llu rectangle lists in window coordinates were drawn with the title's clipping off,"
         " their depth clamped into the clip volume: %llu of them had a corner's depth outside 0..1;"
         " %llu draws were of a pixel program with a vector kill or predicate push that names no register",
         (unsigned long long)g.unclippedRectangles, (unsigned long long)g.unclippedOutside,
         (unsigned long long)g.unwrittenActDraws);
    if (g.keptPeak)
        LOGI("renderer: vertex data kept from frame to frame took %u KB of a slot's %u KB at most; a slot let"
             " what it had not drawn from lately go %llu times, all of it %llu times", g.keptPeak >> 10,
             g.arenaSlotBytes >> 10, (unsigned long long)g.keptStale, (unsigned long long)g.keptEmptied);
    if (g.arenaSpills)
        LOGI("renderer: %llu draws found their frame slot's share of the arena full and were made in the"
             " next slot's, after a submission", (unsigned long long)g.arenaSpills);
    if (g.windowsWrappedBase)
        LOGI("renderer: %llu copies of a vertex window have a biased byte base that wrapped below their"
             " frame slot's share: the vertex program adds the vertex's byte displacement before shifting"
             " to dwords, so its vertices are read right on every driver",
             (unsigned long long)g.windowsWrappedBase);
    // Always said, so that a run with none says so too.
    LOGI("renderer: %llu draws had vertex indices the chip clamps to its bounds or wraps through its 24"
         " bits, so the offset is not the same sum for each of them: they are mapped per index",
         (unsigned long long)g.drawsPastIndexBounds);
    std::vector<std::pair<uint64_t, const char*>> skipped;
    for (const auto& [why, count] : g.skipped) skipped.push_back({ count, why });
    std::sort(skipped.rbegin(), skipped.rend());
    for (const auto& [count, why] : skipped)
        LOGI("renderer:   %8llu draws skipped: %s", (unsigned long long)count, why);
}

#endif  // MW2_HAVE_VULKAN
