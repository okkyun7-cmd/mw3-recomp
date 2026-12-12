#pragma once
// MW2_FPS_LIMIT: how many frames a second the title draws at most.
//
// Unset or 60 is the console's pacing: D3D retires a frame at the guest's
// blank and the title's own limiter (com_maxfps) is at its 60 (Advanced
// Warfare on a 60 Hz display excepted: Mode). 30 is the
// console's pacing too, a frame held for two of the guest's blanks, which is
// D3D's own half-rate interval (d3d_hooks.cpp): every frame is as long as the
// last, where a limiter counting 33 ms against blanks 33.3 ms apart shows a
// frame for one blank or three every second or so. The window shows each
// frame for two of the display's blanks there, and the renderer waits for
// it (vk::renderer::Swap). 20 is the console's pacing as well, D3D's interval
// of three: a frame held for three blanks, for a device that does not reach
// 30 and would show its frames for two blanks and three by turns under it.
// Any other number takes
// the title off the blank the way the console's D3D offers it, and what
// paces it then depends on the display:
//
//   * the number is the display's refresh rate or above it (120 on a 120 Hz
//     panel, and 120 on one the system holds at 60): the display paces it.
//     The title's limiter is off, every frame is shown, and the renderer
//     waits for the window to have taken a frame before it finishes the
//     next, so there is one frame a blank whatever the panel's real rate is
//     -- a "120 Hz" panel may run at 118.4.
//   * a number under it: the title's limiter paces it, with that number as
//     com_maxfps; 0 is no limit. The limiter counts whole milliseconds a
//     frame, so the rate it keeps is 1000 over a whole number: 45 gives 45.5.
//     Call of Duty 4's, World at War's, Black Ops' and Black Ops III's
//     limiters do not hold a limit, and the runtime holds their presents to
//     the limit's period instead (d3d_hooks.cpp): 45.0.
//     The window shows the newest frame at each blank.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "diagnostics.h"
#include "env.h"

namespace frame_rate
{
    constexpr uint32_t kConsole = 60;

    namespace detail
    {
        constexpr uint32_t kMost = 1000, kUnread = ~0u;
        inline std::atomic<uint32_t> g_limit{ kUnread };
    }

    // com_maxfps: 0 is no limit, and 1000 is the most the title takes. The
    // switch's value until SetLimit gives another.
    inline uint32_t Limit()
    {
        uint32_t limit = detail::g_limit.load(std::memory_order_relaxed);
        if (limit != detail::kUnread) return limit;
        const uint32_t asked = uint32_t(std::min<uint64_t>(env::Number("MW2_FPS_LIMIT", kConsole), detail::kMost));
        // A limit set while this read the switch is the newer of the two.
        return detail::g_limit.compare_exchange_strong(limit, asked, std::memory_order_relaxed) ? asked : limit;
    }

    // Another limit under a running title (live_options.h): everything here
    // is asked again at each frame, so the pacing follows at the next present.
    inline void SetLimit(uint32_t limit)
    {
        detail::g_limit.store(std::min(limit, detail::kMost), std::memory_order_relaxed);
    }

    // How many of the guest's 60 blanks a frame is held for where the
    // console's own pacing keeps the limit: one at 60, two at 30, three at
    // 20. 0 where the limit is not the console's to keep.
    inline uint32_t ConsoleBlanks()
    {
        const uint32_t limit = Limit();
        return limit == kConsole ? 1 : limit * 2 == kConsole ? 2 : limit * 3 == kConsole ? 3 : 0;
    }

    // Frames are retired at the guest's blank, as on the console.
    inline bool Console() { return ConsoleBlanks() != 0; }

    // The display the window is on, as the presenter knows it: the rate its
    // mode gives, which the pacing is chosen by, and its blank's period, which
    // is that rate's until the presents reaching the screen have measured it.
    // Both are 0 with no window.
    namespace detail
    {
        inline std::atomic<double> g_displayHz{ 0.0 }, g_displayPeriodNs{ 0.0 };
    }
    inline void SetDisplay(double hz, double periodNs)
    {
        detail::g_displayHz.store(hz, std::memory_order_relaxed);
        detail::g_displayPeriodNs.store(periodNs, std::memory_order_relaxed);
    }
    inline double DisplayHz() { return detail::g_displayHz.load(std::memory_order_relaxed); }
    inline double DisplayPeriodNs() { return detail::g_displayPeriodNs.load(std::memory_order_relaxed); }

    // The rate of the display mode a limit is shown at: the slowest mode that
    // shows `asked` frames a second evenly (a 120 Hz mode shows 60 as well as
    // a 60 Hz one), else the slowest that is fast enough, else `asked` itself
    // (above the fastest mode, or no modes given). The same rule as the app's
    // (FrameRates.kt modeRate), which asks the system for that mode.
    //
    // This, and not the limit, is what the surface votes for. A vote of 90 on
    // a panel with a 60 and a 120 Hz mode scores the two alike in
    // SurfaceFlinger (Android 13's RefreshRateConfigs: an explicit vote of a
    // rate between two modes is shown at every blank of the slower and every
    // second blank of the faster), and a tie goes to the slower; which one the
    // panel stood at then depended on what else the app's layers had just
    // drawn, and on an AYN Thor 3 starts in 46 stood at 60 and flipped back
    // and forth every second and a half. A vote of 120 is not a tie.
    inline uint32_t ModeRate(uint32_t asked, const std::vector<uint32_t>& modes)
    {
        if (!asked) return 0;   // no limit, and no preference
        uint32_t evenly = 0, fast = 0;
        for (const uint32_t mode : modes)
        {
            if (double(mode) < double(asked) * 0.97) continue;
            if (!fast || mode < fast) fast = mode;
            const double times = double(mode) / double(asked);
            if (std::fabs(times - std::round(times)) < 0.03 && (!evenly || mode < evenly)) evenly = mode;
        }
        return evenly ? evenly : fast ? fast : asked;
    }

    // MW2_DISPLAY_MODES, "60,120": the rates of the screen's modes, from the
    // app. Without it (a Windows run, an older app) the limit is its own mode.
    inline uint32_t ModeRate(uint32_t asked)
    {
        static const std::vector<uint32_t> modes = [] {
            std::vector<uint32_t> rates;
            if (const char* text = env::Text("MW2_DISPLAY_MODES"))
            {
                for (const char* at = text; *at;)
                {
                    char* end = nullptr;
                    const unsigned long rate = std::strtoul(at, &end, 10);
                    if (end == at) break;
                    if (rate >= 20 && rate <= 1000) rates.push_back(uint32_t(rate));
                    at = *end ? end + 1 : end;
                }
            }
            return rates;
        }();
        return ModeRate(asked, modes);
    }

    enum Pacing { kByConsole, kByDisplay, kByLimiter };

    // MW2_PACING=console|display|limiter (a diagnostics switch): what paces
    // the title whatever the limit and the display say, to tell the three
    // apart in one scene on one build. The limit's own arithmetic is left
    // alone (ConsoleBlanks, BlanksAFrame): `limiter` at 60 on a 60 Hz mode is
    // the runtime's limiter held to 16.67 ms beside the window's blank, and
    // `console` at 90 retires the frames at the guest's 60 a second. -1 when
    // unset or not one of the three.
    inline int ForcedPacing()
    {
        static const int forced = [] {
            const char* asked = diag::Text("MW2_PACING");
            if (!asked) return -1;
            return !std::strcmp(asked, "console") ? int(kByConsole)
                 : !std::strcmp(asked, "display") ? int(kByDisplay)
                 : !std::strcmp(asked, "limiter") ? int(kByLimiter) : -1;
        }();
        return forced;
    }

    // A mode that calls itself 120 may be 119.88 or 118.4: 3% takes them all
    // and leaves 90 against 120 or 144 well apart. The mode's rate decides,
    // not the measured period, which moves a little as it is measured and
    // must not move the title between two pacings. A limit above the
    // display's rate is the display's too: an AYN Thor whose system setting
    // holds the panel at 60 was drawn 125 frames a second under the limit of
    // 120 it starts at, to show 60 of them at uneven steps of the game's time.
    //
    // Advanced Warfare at the console's 60 is the display's as well, where
    // the display runs at 60: retired at the guest's blank, a fifth of this
    // title's frames come a millisecond or more after they are due, whatever
    // the GPU has left (a multiplayer match at 6.5 ms of GPU a frame as much
    // as the campaign at 13). Seoul's drop pod on a Retroid Pocket Flip 2:
    // 79% of the frames within 1.05 periods of the one before under the
    // console's pacing, 95% under the display's, 59.6 a second either way.
    // The half rate stays the console's, and so does 60 on a faster display,
    // which would show every frame the title can make.
    inline Pacing Mode()
    {
        if (const int forced = ForcedPacing(); forced >= 0) return Pacing(forced);
        const double hz = DisplayHz();
        const uint32_t limit = Limit();
#if defined(AW_TITLE)
        if (limit == kConsole && hz > 0 && double(limit) >= 0.97 * hz && double(limit) <= 1.03 * hz)
            return kByDisplay;
#endif
        if (Console()) return kByConsole;
        return limit && hz > 0 && double(limit) >= 0.97 * hz ? kByDisplay : kByLimiter;
    }

    // How many of the display's blanks a frame is due to stay on screen: one,
    // or more where the limit is a fraction of the display's rate (60 on a
    // 120 Hz panel is two).
    inline uint32_t BlanksAFrame()
    {
        const double hz = DisplayHz();
        const uint32_t limit = Limit();
        if (!limit || hz <= 0) return 1;
        return uint32_t(std::max(1L, std::lround(hz / double(limit))));
    }
}
