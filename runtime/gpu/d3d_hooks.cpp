// MW2's D3D9 is statically linked but not inlined: the engine reaches it
// through ordinary function calls, and a few of them are hooked here.
#include <ppc_recomp_shared.h>
#include "../pacing_trace.h"
#include "../stutters.h"
#include "title.h"
#include "gpu.h"
#include "internal.h"
#include "../diagnostics.h"
#include "../adaptive.h"
#include "../console.h"
#include "../env.h"
#include "../frame_rate.h"
#include "../live_options.h"
#include "../weapon_timing.h"
#include "../guest.h"
#include "../log.h"

#include <atomic>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <thread>

namespace
{
    // Whether the title's own limiter holds a limit. Call of Duty 4's does
    // not: its Com_Frame (sub_821DD008) keeps three clocks, one for every
    // third frame, and has each wait 1000 / com_maxfps ms for its own turn,
    // so three frames pass in that time wherever in it they fall. A limit of
    // 45 let 136 a second through, which the display then paced: 119 on a
    // 120 Hz panel. The console never asks it for less than its blank's rate.
    // World at War's and Black Ops' do not either (Windows, no window, a
    // limit of 45 with the title's own com_maxfps 45: 137 a second in World
    // at War's Dome match, 135 in Black Ops' Operation 40; the same figure as
    // Call of Duty 4's). Black Ops III's is not reached at all while its
    // vsync dvar is on (TitleVsync below). So the runtime holds the limit
    // in Call of Duty 4, World at War (both executables), Black Ops (both)
    // and Black Ops III (both). Modern Warfare 2, Modern Warfare 3, Ghosts
    // and Advanced Warfare hold theirs themselves (44 to 46 a second under
    // a limit of 45 on Windows, a limiter counting whole milliseconds keeps
    // 45.5) and are not touched.
#if defined(COD4_TITLE) || defined(WAW_TITLE) || defined(BO1_TITLE) || defined(T_DATA_VsyncDvar)
    constexpr bool kTitleLimits = false;
#else
    constexpr bool kTitleLimits = true;
#endif

#if defined(T_DATA_VsyncDvar)
    // Black Ops III's r_vsync, which its console cannot be asked for (its
    // dvars go by hashes): the title keeps a pointer to the dvar at
    // T_DATA_VsyncDvar, and a bool dvar (type 1 at +6) has its value in the
    // byte at +8. On, the swap callback it gives D3D (sub_824A2848 in the
    // multiplayer) holds every frame to the blank after the last one's, so
    // the frames come at the guest's 60 whatever the present interval asks:
    // 60.0 a second in a match on a 240 Hz display with no limit, and 237
    // with it off. Its com_maxfps is read only while it is on (Com_Frame,
    // sub_8264DFD0), so the runtime holds a limit under the display's rate
    // itself (HoldToLimit), as Call of Duty 4's. Written at every present
    // while the title is off the console's pacing, so a dvar the title sets
    // again (a map's or the settings' load) does not bring the blank back;
    // its own value again on the console's pacing.
    void TitleVsync(bool off)
    {
        static int own = -1;   // the title's value before the first write, or -1
        const uint32_t dvar = *GuestPtr<be32>(T_DATA_VsyncDvar);
        if (!dvar || *GuestPtr<uint8_t>(dvar + 6) != 1) return;
        uint8_t& value = *GuestPtr<uint8_t>(dvar + 8);
        if (off)
        {
            if (own < 0) own = value;
            value = 0;
        }
        else if (own >= 0)
        {
            value = uint8_t(own);
            own = -1;
        }
    }
#endif

    // Where the title's limiter does not hold, the limit is held here: the
    // present returns no sooner than the limit's period after the one
    // before, as the console's does at its blank, and the title's threads
    // behind it run at that. Counted from when the last was due, not from
    // when it came, so a late wake-up is not added to every frame after it.
    void HoldToLimit()
    {
        const uint32_t limit = frame_rate::Limit();
        if (kTitleLimits || !limit || frame_rate::Mode() != frame_rate::kByLimiter) return;
        static std::chrono::steady_clock::time_point due;   // the presenting thread's own
        const auto period = std::chrono::nanoseconds(1'000'000'000 / limit);
        const auto now = std::chrono::steady_clock::now();
        if (now < due)
        {
            std::this_thread::sleep_until(due);
            due += period;
        }
        else due = now + period;
    }

    // MW2_FPS_LIMIT (frame_rate.h) takes the title off the guest's blank
    // with what the console has for it. D3D's present puts the device's
    // D3DRS_PRESENTINTERVAL in the flip request, and its flip handler retires
    // a frame asked for with D3DPRESENT_INTERVAL_IMMEDIATE when the command
    // processor reaches it instead of queueing it for the blank. The title
    // never sets that state, but a state block put back restores it, so it is
    // set at every present. A limit of 30 stays on the blank and asks D3D for
    // its interval of two instead: its flip handler then retires a frame at
    // the second blank after the one before, as it does for a console title
    // that runs at 30; a limit of 20 asks for its interval of three. The
    // title's side is two settings of its own:
    // com_maxfps, its limiter, and r_vsync, which has it take a frame's
    // length from the blanks counted rather than from the clock.
    //
    // What com_maxfps is depends on what paces the frames, and that on the
    // display, whose mode a phone may change in the middle of a run, and on
    // the limit, which the app's menu may (frame_rate::SetLimit): the title
    // is told again whenever the pacing or the limit is another one. Back on
    // the console's pacing it is given its own interval and its own two
    // settings again.
    void Pace(uint32_t device)
    {
        const frame_rate::Pacing pacing = frame_rate::Mode();
        const uint32_t limit = frame_rate::Limit();
        constexpr uint32_t kPresentInterval = T_DEV_PresentInterval;   // in D3D9's device structure
        constexpr uint32_t kIntervalImmediate = 0x80000000;   // and D3D's interval of two is 2, of three 3
        // Presents come from one guest thread: the device's interval before
        // anything here wrote one, and whether anything has.
        static const uint32_t own = *GuestPtr<be32>(device + kPresentInterval);
        static bool written = false;
        const uint32_t blanks = frame_rate::ConsoleBlanks();
        const uint32_t interval = pacing != frame_rate::kByConsole ? kIntervalImmediate : blanks >= 2 ? blanks : own;
        if (interval != own) written = true;
        if (written) *GuestPtr<be32>(device + kPresentInterval) = interval;
#if defined(T_DATA_VsyncDvar)
        TitleVsync(pacing != frame_rate::kByConsole);
#endif

        static uint32_t told = ~0u;
        static bool limited = false;   // com_maxfps and r_vsync are not the title's own
        const uint32_t state = uint32_t(pacing) << 16 | limit;
        if (told == state) return;
        told = state;
        // The display's own blanks hold the frames to its rate; a limiter
        // counting whole milliseconds beside them would let 125 through
        // against 120 shown.
        const uint32_t maxFps = pacing == frame_rate::kByDisplay || !kTitleLimits ? 0 : limit;
        char how[160];
        if (pacing == frame_rate::kByConsole)
        {
            if (limited)
            {
#if !defined(T_DATA_VsyncDvar)
                console::RunNow("reset com_maxfps");
                console::RunNow("reset r_vsync");
#endif
                limited = false;
            }
            std::snprintf(how, sizeof how, blanks == 3
                              ? "the console's at a third of its rate: a frame retired at every third guest blank, 20 a second"
                              : blanks == 2
                              ? "the console's at half rate: a frame retired at every second guest blank, 30 a second"
                              : "the console's: a frame retired at every guest blank, 60 a second");
        }
        else
        {
#if !defined(T_DATA_VsyncDvar)
            char command[32];
            std::snprintf(command, sizeof command, "com_maxfps %u", maxFps);
            console::RunNow(command);
            console::RunNow("r_vsync 0");
#endif
            limited = true;
            if (pacing == frame_rate::kByDisplay)
                std::snprintf(how, sizeof how, "the display's: com_maxfps 0, every frame shown, one a blank");
            else if (limit && kTitleLimits)
                std::snprintf(how, sizeof how, "the title's limiter: com_maxfps %u, %u a second, the newest"
                              " frame shown at each blank", limit, 1000 / std::max(1u, 1000 / limit));
            else if (limit)
                std::snprintf(how, sizeof how, "the runtime's limiter: com_maxfps 0, a present held until %u"
                              " us after the one before, the newest frame shown at each blank",
                              1'000'000 / limit);
            else
                std::snprintf(how, sizeof how, "none: com_maxfps 0, the newest frame shown at each blank");
        }
        if (const double period = frame_rate::DisplayPeriodNs(); period > 0)
            LOGI("pacing: MW2_FPS_LIMIT %u on a display at %.2f Hz, a blank every %.1f us -- %s",
                 limit, frame_rate::DisplayHz(), period / 1000.0, how);
        else
            LOGI("pacing: MW2_FPS_LIMIT %u with no display -- %s", limit, how);
    }

    // MW2_SHADOWS=0: the sun casts no shadows (the title's sm_enable); 1
    // leaves them on. The shadow maps are a fifth of the GPU's frame in a
    // Modern Warfare 3 Survival level on an Adreno 650 -- 38 ms a frame with
    // them, 31 without -- and 6 ms of Modern Warfare 2's S.S.D.D., 45 frames
    // a second with them and 58 without (docs/android.md). Their passes are
    // three in ten of Modern Warfare 3's draws too, which the ring consumer
    // has no time for above 60 a second: on an AYN Thor (Adreno 740) under a
    // limit of 120 Survival ran at 107 with 39% of its frames on time, and
    // at 114.5 with 80% without them; Advanced Warfare's Seoul drop pod
    // there ran at 114.4 with 78% on time with them and 118.8 with 90%
    // without, and Modern Warfare 2's three heaviest views, Team Player's,
    // at 90, 82 and 80 with them and at 112, 102 and 102 without. Those two
    // devices are the ones measured, and unset used to be off for an Adreno
    // 6xx and for a limit above 60, which on a 60 Hz screen gave any other
    // chip the shadows the 740 has room for, unmeasured. Unset is now what
    // the play in front of the player has room for (adaptive.h, under
    // Android): off until thirty seconds of it held their rate with the chip
    // and the renderer's thread both a good half idle, and off again when
    // the frames come late with them. On everywhere else. Said once the
    // title presents,
    // when its console takes commands, and again whenever the answer is
    // another: the app's menu gives the switch another value
    // (live::SetSunShadows) or the measurement does.
    constexpr int kUnread = -2, kUnset = -1;
    std::atomic<int> g_shadowsAsked{ kUnread };

    const char* WhyNoShadows()
    {
#if defined(BO3_TITLE)
        // Black Ops III's console is not reached (its dvars go by hashes, and
        // sm_enable is none of them): its sun's shadows stay, and nothing is
        // said of a switch that would do nothing.
        return nullptr;
#else
        int asked = g_shadowsAsked.load(std::memory_order_relaxed);
        if (asked == kUnread)
        {
            const int given = !env::Text("MW2_SHADOWS") ? kUnset : env::Flag("MW2_SHADOWS") ? 1 : 0;
            // A value set while this read the switch is the newer of the two.
            if (g_shadowsAsked.compare_exchange_strong(asked, given, std::memory_order_relaxed)) asked = given;
        }
        if (asked != kUnset) return asked ? nullptr : "MW2_SHADOWS=0";
        return adaptive::WhyNoShadows();
#endif
    }

    void Shadows()
    {
        static std::atomic<bool> told{ true };   // the title starts with them
        const char* why = WhyNoShadows();
        if (told.exchange(!why, std::memory_order_relaxed) == !why) return;
        console::RunNow(why ? "sm_enable 0" : "sm_enable 1");
        if (why) LOGI("shadows: the sun casts none (sm_enable 0): %s", why);
        else LOGI("shadows: the sun casts them again (sm_enable 1)");
    }

    // MW2_DOF=0: no depth of field (the title's r_dof_enable 0), which
    // takes its blur passes out of the frame; unset and 1 leave it the
    // title's. Said like the shadows: once the title presents, and again
    // when the app's menu gives the switch another value
    // (live::SetDepthOfField).
    // Measured in Black Ops on a Retroid Pocket Flip 2 (docs/BO1-BRINGUP.md):
    // 1.5 ms of the chip's 23.6 a frame in the menu room, nothing that can
    // be told from the noise in Operation 40's street, where nothing is
    // blurred.
    std::atomic<int> g_dofAsked{ kUnread };

    void DepthOfField()
    {
#if !defined(BO3_TITLE)   // its console is not reached (WhyNoShadows)
        static std::atomic<bool> told{ true };   // the title starts with it
        int asked = g_dofAsked.load(std::memory_order_relaxed);
        if (asked == kUnread)
        {
            const int given = env::Text("MW2_DOF") && !env::Flag("MW2_DOF") ? 0 : 1;
            // A value set while this read the switch is the newer of the two.
            if (g_dofAsked.compare_exchange_strong(asked, given, std::memory_order_relaxed)) asked = given;
        }
        const bool on = asked != 0;
        if (told.exchange(on, std::memory_order_relaxed) == on) return;
        console::RunNow(on ? "r_dof_enable 1" : "r_dof_enable 0");
        if (on) LOGI("depth of field: the title's again (r_dof_enable 1)");
        else LOGI("depth of field: none (r_dof_enable 0): MW2_DOF=0");
#endif
    }
}

void live::SetSunShadows(int asked)
{
    g_shadowsAsked.store(asked < 0 ? kUnset : asked ? 1 : 0, std::memory_order_relaxed);
    adaptive::PlayerSetShadows(asked < 0);
}

void live::SetDepthOfField(bool on)
{
    g_dofAsked.store(on ? 1 : 0, std::memory_order_relaxed);
}

// D3D9's present. Its frame is retired the way the console retires it: the
// command stream has the command processor raise an interrupt whose handler
// runs D3D's own flip handler, which counts the frame done.
GUEST_HOOK(T_D3D_Present)
{
    pacing::Note(pacing::kPresent);
    if (pacing::On()) pacing::Note(pacing::kThreadTime, pacing::ThreadMicroseconds());
    Pace(ctx.r3.u32);
    Shadows();
    live::DetailAtPresent();
    DepthOfField();
    weapon_timing::Frame();
    GUEST_ORIG(T_D3D_Present)(ctx, base);
    HoldToLimit();
    pacing::Note(pacing::kPresentEnd);
    if (pacing::On()) pacing::Note(pacing::kThreadTime, pacing::ThreadMicroseconds());
    gpu::Presented();
    stutters::TitlePresented();
}

namespace
{
    std::atomic<bool>     g_arenaWaitActive{ false };
    std::atomic<uint32_t> g_arenaWaitNeededPos{ 0 };
    std::atomic<uint32_t> g_arenaWaitNeededSeq{ 0 };
    std::atomic<uint64_t> g_arenaWaitStartTimeUs{ 0 };
}

bool gpu::CheckArenaWaitDeadlock(uint64_t maxWaitUs, uint32_t& outSeq, uint32_t& outPos)
{
    if (!g_arenaWaitActive.load(std::memory_order_acquire)) return false;
    const uint64_t start = g_arenaWaitStartTimeUs.load(std::memory_order_relaxed);
    const uint64_t now = pacing::Microseconds();
    if (now - start >= maxWaitUs)
    {
        outSeq = g_arenaWaitNeededSeq.load(std::memory_order_relaxed);
        outPos = g_arenaWaitNeededPos.load(std::memory_order_relaxed);
        return true;
    }
    return false;
}

// D3D9's wait for arena space, which is where the block the command processor
// reports its progress through is learnt (arena.cpp): the device holds a
// pointer to it, and it holds a sequence counter at +0 and a position at +4.
// The device's other fields are in docs/d3d9-seam.md. The wait itself is
// made asleep first (gpu::AwaitArenaProgress); the title's, which spins, then
// finds it over.
GUEST_HOOK(T_D3D_ArenaWait)
{
    constexpr uint32_t kProgressBlock = T_DEV_ProgressBlock;   // in D3D9's device structure
    const uint32_t block = *GuestPtr<be32>(ctx.r3.u32 + kProgressBlock);
    if (block) gpu::SetArenaProgressBlock(block);

    g_arenaWaitNeededPos.store(ctx.r4.u32, std::memory_order_relaxed);
    g_arenaWaitNeededSeq.store(ctx.r5.u32, std::memory_order_relaxed);
    g_arenaWaitStartTimeUs.store(pacing::Microseconds(), std::memory_order_relaxed);
    g_arenaWaitActive.store(true, std::memory_order_release);

    if (block) gpu::AwaitArenaProgress(block, ctx.r4.u32, ctx.r5.u32);
    GUEST_ORIG(T_D3D_ArenaWait)(ctx, base);

    g_arenaWaitActive.store(false, std::memory_order_release);
}

#ifdef T_D3D_QueryWait
// The title's wait for an occlusion query's count, made in the middle of a
// frame with nothing more written to the ring: the count's draws would go
// out with the frame's submission, which then never comes. The consumer is
// told, and submits them when the ring runs dry (gpu::AwaitOcclusionQuery).
GUEST_HOOK(T_D3D_QueryWait)
{
    gpu::AwaitOcclusionQuery(true);
    GUEST_ORIG(T_D3D_QueryWait)(ctx, base);
    gpu::AwaitOcclusionQuery(false);
}
#endif

#if MW2_DIAGNOSTICS && defined(T_D3D_ReplayRecording)
namespace
{
    std::atomic<uint64_t> g_endless{ 0 };
}

// A renderer pass' recording is replayed by T_D3D_ReplayRecording, which walks
// the chunk list at [object+116] -- next at +0, an entry count at +4, entries
// from +8 -- and copies each chunk into the command-buffer arena. The inner
// loop counts up to [chunk+4] with a do-while, so a chunk holding no entries is
// 2^32 of them and one whose count is not a count is as good as forever. The
// thread does not come back to be diagnosed, so the list is checked on the way in.
GUEST_HOOK(T_D3D_ReplayRecording)
{
    const uint32_t object = ctx.r4.u32;
    const uint32_t head = object ? uint32_t(*GuestPtr<be32>(object + 116)) : 0;
    uint32_t nodes = 0, entries = 0;
    bool endless = false;
    // Tortoise and hare: a cycle is as endless as a bad count.
    for (uint32_t slow = head, fast = head; fast && !endless; nodes++)
    {
        const uint32_t count = *GuestPtr<be32>(slow + 4);
        if (!count || count > (1u << 20)) { endless = true; break; }
        entries += count;
        fast = *GuestPtr<be32>(fast);
        if (fast) fast = *GuestPtr<be32>(fast);
        slow = *GuestPtr<be32>(slow);
        if (!slow) break;
        if (slow == fast || nodes > 4096) endless = true;
    }
    if (endless && g_endless++ < 8)
        LOGW("d3d9: a recorded command buffer D3D9 cannot walk to the end of"
             " (object %08X, head %08X, %u chunks, %u entries)", object, head, nodes, entries);
    GUEST_ORIG(T_D3D_ReplayRecording)(ctx, base);
}

void gpu::detail::ReportD3DHooks()
{
    if (uint64_t n = g_endless.load())
        LOGI("d3d9: %llu recordings with no end", (unsigned long long)n);
}
#else
void gpu::detail::ReportD3DHooks() {}
#endif
