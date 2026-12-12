// MW2_SCENE_DYNAMIC: the scene drawn smaller while the graphics chip is late.
//
// The title makes its surfaces once, so a scene that follows the load cannot
// be the title's: its surfaces keep their size and the renderer draws into a
// part of them, from the first pixel. Every pass on a surface of the scene's
// pitch has its viewport and scissor taken to that part, and a resolve out
// of such a surface stretches the part over the rectangle the title names,
// so every texture the title reads back is the size it expects and nothing
// after the scene knows. The frame, with the HUD and the menus, is another
// surface and keeps its pixels.
//
// The share is stepped once a window of frames by what those frames took of
// the graphics chip, by its own clock (gpu_time.h): down when a frame takes
// more than the display gives it and the chip was at work for most of the
// window (not when the processor is late), up again when the step above
// would fit with room to spare. A Retroid Pocket Flip 2 (Adreno 650) in Modern Warfare
// 2's flight to the Gulag draws the 832x480 scene in 17 to 22 ms where the
// display gives 16.7 (46 to 58 frames a second), and a 640x368 one in 15 to
// 18 (55 to 60): the scene's pixels are what is left to give there
// (docs/android.md). It was on for that class of chip alone; under Android it
// is on for every chip now, since what decides it is the chip's time and not
// its name, and a chip with time in hand never leaves the first step. Where
// the sun's shadows are the runtime's to choose they go before the first
// pixel does (adaptive.h).
#include "renderer_state.h"
#include "gpu_time.h"
#include "../../adaptive.h"
#include "../../frame_rate.h"
#include "../../log.h"
#include "../../render_size.h"
#include "../../report.h"
#ifdef MW2_ANDROID
#include "../../android/android.h"
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>

#ifdef MW2_HAVE_VULKAN

namespace vk::renderer::detail
{
    namespace
    {
        constexpr uint32_t kSmallMaliFloor = 50;
        // A window is long enough for the chip's times to have come back
        // (they are read a frame or two after the frame) and short enough to
        // follow a view that turns towards a city: a sixth of a second at 60.
        constexpr uint32_t kWindow = 10;
        // Frames left out after a step, whose times are still the old size's.
        constexpr uint32_t kSettle = 4;
        // Windows in a row with room for the step above before it is taken:
        // a second and a half, so the size does not pump at a view's edge.
        constexpr uint32_t kCalm = 9;
        // The share of a window's time the chip must be at work for its
        // frames to be the chip's (adaptive::Governor::kChipLate's share).
        constexpr double kChipFull = adaptive::Governor::kChipLate;

        void Draw(uint32_t level)
        {
            State::Scene& scene = g.scene;
            scene.level = level;
            scene.drawnWidth = scene_share::Part(scene.width, level);
            scene.drawnHeight = scene_share::Part(scene.height, level);
        }

        // What a frame is given: the display's period, or the limit's where
        // that is longer.
        double FrameNanoseconds()
        {
            const double hz = frame_rate::DisplayHz();
            const double limit = double(frame_rate::Limit());
            double rate = limit > 0 && (hz <= 0 || limit < hz) ? limit : hz;
            return 1e9 / (rate > 0 ? rate : double(frame_rate::kConsole));
        }

        double Pixels(uint32_t level)
        {
            const float share = scene_share::kShares[level];
            return double(share) * double(share);
        }
    }

    bool Stretches(VkFormat format, bool depth)
    {
        VkFormatProperties properties{};
        vkGetPhysicalDeviceFormatProperties(g.physical, format, &properties);
        VkFormatFeatureFlags wanted = VK_FORMAT_FEATURE_BLIT_SRC_BIT | VK_FORMAT_FEATURE_BLIT_DST_BIT;
        // Depth goes through as it is; colour is filtered.
        if (!depth) wanted |= VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
        return (properties.optimalTilingFeatures & wanted) == wanted;
    }

    bool StartScene()
    {
        State::Scene& scene = g.scene;
        const char* const asked = env::Text("MW2_SCENE_DYNAMIC");
        bool on = asked ? env::Flag("MW2_SCENE_DYNAMIC") : false;
        // Wherever the run follows what the device sustains: under Android.
        if (!asked) on = adaptive::On();
        // Diagnostic, MW2_SCENE_SHARE=<percent>[,<frames>]: that share for the
        // whole run, or it and the whole scene in turn, so many frames each
        // -- two pictures of one view, to compare. The Android app gives it
        // on a Mali for a Resolution scale below the scene's usual size
        // under a scene that does not follow the load.
        unsigned fixed = 0, turn = 0;
        if (const char* const share = env::Text("MW2_SCENE_SHARE")) std::sscanf(share, "%u,%u", &fixed, &turn);
        // MW2_SCENE_CEILING=<percent>: the most the scene is drawn at, where
        // it starts and where it steps up to again. Where nothing steps it,
        // that is the share it is drawn at all the time.
        const uint64_t ceiling = env::Number("MW2_SCENE_CEILING", 0);
        if (!on && !fixed && ceiling && ceiling < 100) fixed = unsigned(ceiling);
        if (!on && !fixed) return false;
        const render::Size size = render::SceneAsked(), frame = render::Frame();
        // A surface is a whole number of EDRAM tiles wide, and the scene's
        // are told from the frame's by that width.
        const uint32_t pitch = (size.width + 79) / 80 * 80;
        if (pitch == (frame.width + 79) / 80 * 80 || g.scale != 1)
        {
            LOGI("renderer: the scene keeps its size: %s", g.scale != 1 ? "MW2_SCALE draws it larger"
                                                                         : "its surfaces are as wide as the frame's");
            return false;
        }
        scene.on = true;
        scene.pitch = pitch;
        scene.width = size.width;
        scene.height = size.height;
        // The frame stays 960x540 on a small Mali; CoD4's measured 50% step
        // is only for its scene. Steps below the usual floor still need
        // severe pressure, and an explicit ceiling can hold a lower step.
        {
            constexpr uint32_t kArm = 0x13B5;
            VkPhysicalDeviceProperties device{};
            vkGetPhysicalDeviceProperties(g.physical, &device);
            bool adrenoGen1 = false;
#ifdef MW2_ANDROID
            adrenoGen1 = android::perf::Adreno6xxGen1();
#endif
            const uint64_t defaultFloor = g.smallMaliFrame ? kSmallMaliFloor :
                scene_share::DefaultFloor(adrenoGen1, device.vendorID == kArm, frame == render::kSmallFrame);
            const uint64_t floor = env::Number("MW2_SCENE_FLOOR", defaultFloor);
            scene.usualLevels = g.smallMaliFrame ? scene_share::LevelFor(kSmallMaliFloor) + 1 :
                scene_share::kUsualLevels;
            const scene_share::Steps steps = scene_share::Plan(floor, uint32_t(std::min<uint64_t>(ceiling, 100)));
            scene.levels = steps.levels;
            scene.top = steps.top;
        }
        Draw(scene.top);
        if (fixed)
        {
            const uint32_t level = scene_share::LevelFor(fixed);
            scene.fixed = level;
            scene.top = 0;
            scene.levels = std::max(scene.levels, level + 1);
            scene.turn = turn;
            scene.stepping = false;
            Draw(level);
        }
        const uint32_t last = scene.levels - 1;
        LOGI("renderer: the %ux%u scene is drawn smaller while the graphics chip is late, down to %ux%u%s;"
             " MW2_SCENE_DYNAMIC=0 keeps its size",
             scene.width, scene.height, scene_share::Part(scene.width, last), scene_share::Part(scene.height, last),
             scene.stepping ? "" : " (MW2_SCENE_SHARE says when instead)");
        if (scene.level)
            LOGI("renderer: the scene starts at %u%% of its width, %ux%u, and %s (%s)",
                 scene_share::Percent(scene.level), scene.drawnWidth, scene.drawnHeight,
                 scene.stepping ? "is drawn at most at that" : "is drawn at that share",
                 scene.stepping ? "MW2_SCENE_CEILING" : "MW2_SCENE_SHARE");
        return true;
    }

    void SceneFrame(bool world)
    {
        State::Scene& scene = g.scene;
        if (!scene.on) return;
        if (!world)
        {
            // A menu or a loading screen says nothing of the scene.
            scene.frames = 0;
            scene.settle = kSettle;
            return;
        }
        scene.framesAt[scene.level]++;
        report::Scene(scene_share::Percent(scene.level));
        if (!scene.stepping)
        {
            if (scene.turn && ++scene.frames >= scene.turn)
            {
                scene.frames = 0;
                Draw(scene.level ? 0 : scene.fixed);
            }
            return;
        }
        if (scene.settle)
        {
            if (!--scene.settle)
            {
                scene.busyAt = vk::gpu_time::Busy();
                scene.startedAt = std::chrono::steady_clock::now();
                scene.frames = 0;
            }
            return;
        }
        if (++scene.frames < kWindow) return;
        const uint64_t busy = vk::gpu_time::Busy();
        const auto now = std::chrono::steady_clock::now();
        const double taken = double(busy - scene.busyAt) / double(kWindow);
        // The share of the window's own time the chip was at work. A chip
        // with time to spare between frames is not what they waited for,
        // however long each one took it, and fewer pixels bring them no
        // sooner: Black Ops III's The Giant on an AYN Thor at 120 came at
        // 104 to 118 frames a second with the chip at work about 70% of
        // the time (6.3 to 6.6 ms a frame), and the scene stepped down to
        // 58% of its width while the chip's time a frame went from 6.6 ms
        // at 84% to 6.3 at 58%.
        const double wall = std::chrono::duration<double, std::nano>(now - scene.startedAt).count();
        const bool chipFull = wall > 0 && double(busy - scene.busyAt) >= kChipFull * wall;
        scene.busyAt = busy;
        scene.startedAt = now;
        scene.frames = 0;

        const double given = FrameNanoseconds();
        // What the frame would take with the chip's clock at its fastest: the
        // governor holds the clock down while there is time in hand, and a
        // frame that only looks long for that is not a reason to draw less.
        double atFull = taken;
#ifdef MW2_ANDROID
        atFull *= android::perf::AdrenoClockShare();
#endif
        // Below this device's usual shares only while the chip is half a
        // frame and more behind.
        const uint32_t last = atFull > 1.5 * given ? scene.levels - 1
                                                   : std::min(scene.levels, scene.usualLevels) - 1;
        if ((taken > 0.97 * given || atFull > 0.90 * given) && chipFull && scene.level < last)
        {
            // The sun's shadows before the scene's pixels, where they are the
            // runtime's choice and on: the title takes a few frames to stop
            // drawing them, and the windows after that say what is left.
            if (adaptive::GiveUpShadows())
            {
                scene.settle = 3 * kSettle;
                scene.calm = 0;
                return;
            }
            // Two steps where one would still leave it late.
            Draw(std::min(last, scene.level + (atFull > 1.12 * given ? 2u : 1u)));
            scene.settle = kSettle;
            scene.calm = 0;
            return;
        }
        // Nothing above the step the run starts at.
        if (scene.level <= scene.top) return;
        // The step above, were everything the frame takes its pixels: at
        // most half of it is (the rest is vertices and the frame's own
        // passes), so this is on the careful side. Measured against the
        // frames' own period where the chip had time to spare in it: with
        // the processor late the chip has that much more time, and The
        // Giant on the Thor stayed at 58% for seconds at 91 to 100 frames a
        // second with its chip at 7.0 to 7.7 ms a frame, 1.0 ms less than at
        // the whole scene.
        const double room = chipFull ? given : std::max(given, wall / double(kWindow));
        const double above = atFull * (0.5 + 0.5 * Pixels(scene.level - 1) / Pixels(scene.level));
        scene.calm = above < 0.82 * room ? scene.calm + 1 : 0;
        if (scene.calm >= kCalm)
        {
            Draw(scene.level - 1);
            scene.settle = kSettle;
            scene.calm = 0;
        }
    }

    adaptive::Scene SceneNow()
    {
        const State::Scene& scene = g.scene;
        adaptive::Scene now;
        // A fixed share (MW2_SCENE_SHARE) follows nothing.
        now.dynamic = scene.on && scene.stepping;
        // The steps are counted from where the run starts: a scene that
        // starts at its ceiling is whole as far as the rate's rule goes
        // (it is never drawn larger), and its floor is the last step.
        now.level = scene.level - scene.top;
        // The rate's rule uses the usual floor, or the current step if the
        // renderer has already gone lower under severe pressure.
        now.levels = std::min(scene.levels, std::max(scene.usualLevels, scene.level + 1)) - scene.top;
        now.percent = scene.on ? scene_share::Percent(scene.level) : 100;
        return now;
    }

    void SceneReport()
    {
        const State::Scene& scene = g.scene;
        uint64_t frames = 0;
        for (const uint64_t at : scene.framesAt) frames += at;
        if (!scene.on || !frames) return;
        char line[State::Scene::kLevels * 32];
        int length = 0;
        for (uint32_t level = scene.top; level < scene.levels; level++)
            length += std::snprintf(line + length, sizeof line - size_t(length), "%s%.0f%% of its width in %.1f%%",
                                    level > scene.top ? ", " : "", double(scene_share::kShares[level]) * 100.0,
                                    100.0 * double(scene.framesAt[level]) / double(frames));
        LOGI("renderer: the %ux%u scene was drawn at %s of the world's %llu frames", scene.width, scene.height,
             line, (unsigned long long)frames);
    }

    void ToDrawnScene(VkViewport& viewport, VkRect2D& scissor)
    {
        const float across = float(g.scene.drawnWidth) / float(g.scene.width);
        const float down = float(g.scene.drawnHeight) / float(g.scene.height);
        viewport.x *= across;
        viewport.width *= across;
        viewport.y *= down;
        viewport.height *= down;
        // Outwards: a scissor of the whole scene is the whole part.
        const int32_t right = int32_t(std::ceil(float(scissor.offset.x + int64_t(scissor.extent.width)) * across));
        const int32_t bottom = int32_t(std::ceil(float(scissor.offset.y + int64_t(scissor.extent.height)) * down));
        scissor.offset.x = int32_t(std::floor(float(scissor.offset.x) * across));
        scissor.offset.y = int32_t(std::floor(float(scissor.offset.y) * down));
        scissor.extent.width = uint32_t(std::max(0, right - scissor.offset.x));
        scissor.extent.height = uint32_t(std::max(0, bottom - scissor.offset.y));
    }

    VkImageBlit SceneBlit(const Target& from, VkImageAspectFlags aspect, VkOffset2D at, VkOffset2D into,
                          uint32_t width, uint32_t height)
    {
        const float across = float(from.drawnWidth) / float(g.scene.width);
        const float down = float(from.drawnHeight) / float(g.scene.height);
        // Which of the part is stretched over the rectangle: the share of its
        // columns and of its rows (scene_share::PartSpan).
        const scene_share::Span x = scene_share::PartSpan(uint32_t(at.x), width, g.scene.width, from.drawnWidth, across,
                                                          scene_share::kTileColumns);
        const scene_share::Span y = scene_share::PartSpan(uint32_t(at.y), height, g.scene.height, from.drawnHeight, down,
                                                          scene_share::kTileRows);
        VkImageBlit blit{};
        blit.srcSubresource = { aspect, 0, 0, 1 };
        blit.srcOffsets[0] = { x.from, y.from, 0 };
        blit.srcOffsets[1] = { x.to, y.to, 1 };
        blit.dstSubresource = blit.srcSubresource;
        blit.dstOffsets[0] = { into.x, into.y, 0 };
        blit.dstOffsets[1] = { into.x + int32_t(width), into.y + int32_t(height), 1 };
        return blit;
    }
}

#endif  // MW2_HAVE_VULKAN
