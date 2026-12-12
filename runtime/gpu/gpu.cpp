// The GPU as the title sees it: the thread that consumes the ring buffer, the
// vertical blank, and the interrupts both raise into the title's handler.
#include <ppc_recomp_shared.h>
#include "title.h"
#include "../pacing_trace.h"
#include "../stutters.h"
#include "../report.h"
#include "memory_watch.h"
#include "internal.h"
#include "gpu.h"
#include "blank_hold.h"
#include "stream.h"
#include "texture_replace.h"
#include "../crash.h"
#include "../diagnostics.h"
#include "../guest.h"
#include "../image_move.h"
#include "../log.h"
#include "../platform.h"
#include "../away.h"
#ifdef MW2_ANDROID
#include "../android/android.h"
#endif
#include "../kernel/kernel.h"
#include "vulkan/pipeline.h"
#include "vulkan/presenter.h"
#include "vulkan/renderer.h"
#include "vulkan/texture_cache.h"
#ifdef MW2_ANDROID
#include "../android/android.h"
#endif

#include <atomic>
#include <cstdio>
#include <chrono>
#include <mutex>
#include <thread>

namespace
{
    using namespace gpu::detail;

    // D3D9's interrupt handler only retires queued flips -- and with them the
    // frame counter its render thread waits on -- when bit 0 is set.
    constexpr uint32_t kDisplayStatus       = kRegisterAperture + 0x6544u;
    constexpr uint32_t kDisplayStatusVBlank = 0x1;

    // The interrupt sources the title's handler tells apart.
    constexpr uint32_t kVBlankSource           = 0;
    constexpr uint32_t kCommandProcessorSource = 1;

    // The guest PCR the current host thread raises interrupts with: the ring
    // consumer and the vblank each have one, because a KPCR is per hardware
    // thread on the console too.
    thread_local uint32_t t_guestPcr = 0;

    struct Ring
    {
        uint32_t base = 0;        // guest VA of dword 0
        uint32_t dwords = 0;      // power of two
        uint32_t mask = 0;
        uint32_t readIndex = 0;
    };

    struct State
    {
        Ring     ring;
        uint32_t rptrWriteBack = 0;      // guest VA, or 0
        uint32_t interruptCallback = 0;
        uint32_t interruptContext = 0;
        uint32_t gpuPcr = 0, vblankPcr = 0;

        // The console delivers a graphics interrupt on one hardware thread, so
        // the two threads that can raise one here take turns.
        std::mutex guestCall;

        std::thread worker, vblank, watch;
        std::atomic<bool> running{ false };
        std::atomic<uint64_t> frames{ 0 };       // VdSwap calls
        diag::Stat vblanks;
        // The consumer's time in the batches it executed; the rest of its life
        // it had nothing to read, which is the title not keeping it fed.
        std::atomic<uint64_t> consumerBusyNanoseconds{ 0 };
        std::chrono::steady_clock::time_point consumerStarted, consumerStopped;
        std::chrono::steady_clock::time_point start;
    };
    State g;

    void RaiseInterrupt(uint32_t source)
    {
        static bool reported = false;
        PPCFunc* fn = g.interruptCallback ? kernel::GuestFunction(g.interruptCallback) : nullptr;
        if (!fn || !t_guestPcr)
        {
            if (!reported)
            {
                reported = true;
                LOGW("gpu: no graphics interrupt callback to call yet (%08X)", g.interruptCallback);
            }
            return;
        }
        thread_local uint32_t stack = kernel::AllocateGuest(64 * 1024, 0x1000);
        if (!stack) return;
        PPCContext ctx{};
        ctx.r1.u32  = (stack + 64 * 1024 - 0x100) & ~0xFu;
        ctx.r13.u32 = t_guestPcr;
        ctx.r3.u32  = source;
        ctx.r4.u32  = g.interruptContext;
        ctx.fpscr.loadFromHost();
        fn(ctx, guest::Base());
    }

    std::atomic<bool> g_inBatch{ false };
    std::atomic<uint32_t> g_batchAvailable{ 0 };
    std::atomic<uint32_t> g_batchReadIndex{ 0 };
    std::atomic<uint32_t> g_batchWptr{ 0 };
    std::atomic<int64_t> g_batchStartTimeNs{ 0 };
    // What the consumer had stood still for pipelines when the batch began
    // (vk::renderer::StoodForPipelines): the batch's own share is what it has
    // since, which the hang monitor takes off the batch's time.
    std::atomic<uint64_t> g_batchStoodMicroseconds{ 0 }, g_batchStoodTimes{ 0 };
    // The title is in its own wait for an occlusion query's count (gpu::AwaitOcclusionQuery).
    std::atomic<bool> g_queryAwaited{ false };

    // The ring consumer.
    void Worker()
    {
        crash::RegisterThread("gpu ring consumer");
        // Every draw of a frame is parsed here, one after another, and the
        // title's render thread waits when this falls behind. Sharing the
        // fastest core with the title's main thread, which started it, it
        // got two thirds of it (AYN Thor, 120 Hz): the title's threads are
        // kept off that core, and this one may run there or on theirs.
        platform::SetThreadAffinity(platform::ThreadAffinityRole::PrimeCore);
        t_guestPcr = g.gpuPcr;
        LOGI("gpu: ring consumer started");
        g.consumerStarted = std::chrono::steady_clock::now();
        if (gpu::stream::ReplayFile())
        {
            // A recorded stream in place of the ring, and the run ends with it.
            gpu::stream::Replay();
            g.consumerStopped = std::chrono::steady_clock::now();
            LOGI("gpu: ring consumer stopped");
            crash::RequestExit("the recorded command stream has been played");
            return;
        }
        // Laps in a row with nothing to read. The title hands the ring over
        // in small pieces, so the consumer runs dry hundreds of times a frame;
        // only a lull of a millisecond or so is worth waking the recorder for.
        uint32_t idleLaps = 0;

        while (g.running.load(std::memory_order_relaxed))
        {
            DeliverOcclusionQueries();
            if (!g.ring.dwords)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                continue;
            }

            const uint32_t wptr = *GuestPtr<be32>(kCpRbWptr) & g.ring.mask;
            if (wptr != g.ring.readIndex)
            {
                const uint32_t available = (wptr - g.ring.readIndex) & g.ring.mask;
                std::chrono::steady_clock::time_point began;
                if constexpr (diag::kOn) began = std::chrono::steady_clock::now();
                pacing::Note(pacing::kBatchBegin, available);
                if (pacing::On()) pacing::Note(pacing::kThreadTime, pacing::ThreadMicroseconds());
                g_batchAvailable.store(available, std::memory_order_relaxed);
                g_batchReadIndex.store(g.ring.readIndex, std::memory_order_relaxed);
                g_batchWptr.store(wptr, std::memory_order_relaxed);
                const auto beganTime = std::chrono::steady_clock::now();
                g_batchStartTimeNs.store(std::chrono::duration_cast<std::chrono::nanoseconds>(
                    beganTime.time_since_epoch()).count(), std::memory_order_relaxed);
                {
                    uint64_t stood = 0, times = 0;
                    vk::renderer::StoodForPipelines(stood, times);
                    g_batchStoodMicroseconds.store(stood, std::memory_order_relaxed);
                    g_batchStoodTimes.store(times, std::memory_order_relaxed);
                }
                gpu::stream::BeforeBatch(g.ring.base, g.ring.readIndex, g.ring.mask, available, idleLaps >= 10);
                g_inBatch.store(true, std::memory_order_release);
                {
                    stutters::Timed timed(stutters::kRingBatches);
                    report::Timed spent(report::kExecuting);
                    ExecuteRing(g.ring.base, g.ring.readIndex, g.ring.mask, available);
                }
                g_inBatch.store(false, std::memory_order_release);
                gpu::stream::AfterBatch();
                pacing::Note(pacing::kBatchEnd);
                if (pacing::On()) pacing::Note(pacing::kThreadTime, pacing::ThreadMicroseconds());
                if constexpr (diag::kOn)
                {
                    // A batch slow enough to notice is the consumer wedged, not busy.
                    const auto took = std::chrono::steady_clock::now() - began;
                    g.consumerBusyNanoseconds.fetch_add(
                        uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(took).count()),
                        std::memory_order_relaxed);
                    if (took > std::chrono::milliseconds(200))
                    {
                        static uint32_t shown = 0;
                        if (shown++ < 8)
                            LOGW("gpu: a ring batch of %u dwords took %lld ms", available,
                                 (long long)std::chrono::duration_cast<std::chrono::milliseconds>(took).count());
                    }
                }
                g.ring.readIndex = wptr;
                if (g.rptrWriteBack) *GuestPtr<be32>(g.rptrWriteBack) = g.ring.readIndex;
                idleLaps = 0;
                continue;
            }
            // A title that waits for a count before it writes anything more
            // would wait for good: the count's draws go out with the frame.
            if (g_queryAwaited.load(std::memory_order_relaxed)) vk::renderer::SubmitAwaitedQueries();
            if (++idleLaps == 10) vk::renderer::Idle();
            // The game is away and the ring is read to its end: no lap until
            // it is back, rather than ten thousand a second of nothing
            // (away::WaitWhilePaused). One that is kept for the others is not
            // held, and its frames come ten a second: a lap every 2 ms is
            // all it needs.
            if (idleLaps > 10 && away::WaitWhilePaused()) idleLaps = 0;
            std::this_thread::sleep_for(away::Dark() ? std::chrono::microseconds(2000) : std::chrono::microseconds(100));
        }
        g.consumerStopped = std::chrono::steady_clock::now();
        LOGI("gpu: ring consumer stopped");
    }

    // The display's vertical blank is a property of the display. Raising it from
    // the ring consumer tied it to how long a frame took to draw -- and since
    // D3D9's swap bookkeeping and the title's own clock hang off it, the whole
    // simulation slowed with the frame rate.
    void VBlankWorker()
    {
        crash::RegisterThread("gpu vblank");
        t_guestPcr = g.vblankPcr;
        // 60 Hz, or the display's own blank when the window can follow it
        // (vk::GuestBlankPeriod): on the console the title's blank is the
        // display's, and a timer beside the display drifts from it.
        constexpr auto kPeriod = std::chrono::nanoseconds(16'666'667);
        const auto period = [&] {
            const uint64_t display = vk::GuestBlankPeriod();
            return display ? std::chrono::nanoseconds(display) : kPeriod;
        };
        auto next = std::chrono::steady_clock::now() + kPeriod;
        BlankHold hold;
        while (g.running.load(std::memory_order_relaxed))
        {
            // No blank while the game is away, once every swap the title made
            // has had the blanks that flip it (blank_hold.h: a render thread
            // waiting for its flip spins in guest code): the title's handler
            // is guest code, and the threads it wakes would wake for nothing.
            // Back, the blanks go on from then (away::WaitWhilePaused).
            if (hold.Flipped(g.frames.load(std::memory_order_relaxed)) && away::WaitWhilePaused())
                next = std::chrono::steady_clock::now() + period();
            // The console's clock interrupt moves the time stamp bundle on every
            // millisecond (Xenia's timer does the same), and the title's
            // millisecond clock is its tick count. Moved on only at a blank,
            // that clock went in 16.7 ms steps, and every wait the title times
            // with it -- Com_Frame's limiter, its pacing after a swap -- ended
            // at the next blank rather than when it was due. The frame rate
            // did not change with it: the main thread waits for the swap anyway.
            kernel::UpdateTimeStampBundle();
            const auto now = std::chrono::steady_clock::now();
            if (now < next)
            {
                std::this_thread::sleep_for(std::min(next - now, std::chrono::steady_clock::duration(
                                                                    std::chrono::milliseconds(1))));
                continue;
            }
            // After a stall, resume from now rather than firing once for every
            // blank that went by: the title reads a heartbeat, not a tick count.
            const auto blank = period();
            next = (now - next > blank * 4) ? now + blank : next + blank;

            g.vblanks++;
            // What this blank can flip: the swaps made before it, with their
            // packets executed (the consumer out of its batch, and nothing
            // written to the ring since it began it).
            const uint64_t swaps = g.frames.load(std::memory_order_relaxed);
            const bool ringRead = !g_inBatch.load(std::memory_order_acquire) &&
                                  (*GuestPtr<be32>(kCpRbWptr) & g.ring.mask) ==
                                      g_batchWptr.load(std::memory_order_relaxed);
            *GuestPtr<be32>(kDisplayStatus) = kDisplayStatusVBlank;
            pacing::Note(pacing::kBlankBegin);
            std::lock_guard<std::mutex> turn(g.guestCall);
            pacing::Note(pacing::kBlankLocked);
            RaiseInterrupt(kVBlankSource);
            pacing::Note(pacing::kBlankEnd);
            hold.Raised(swaps, ringRead);
        }
    }

    // A window with no new frame for ten seconds -- the first not come yet, or
    // the frames stopped -- is said in the log with where each stage of a
    // frame is: the title's swaps, the ring consumer, the pipelines the draws
    // wait for, the frames the renderer finished and the window thread. Then
    // again at twice the wait (20, 40, 80 s...) for as long as it lasts. The
    // overlay's frame counter only says that no frame came; this line, in the
    // log a player shares, says which stage held it.
    void WatchFrames()
    {
        using Clock = std::chrono::steady_clock;
        uint64_t lastShown = vk::PresentedFrames();
        uint64_t swapsThen = g.frames.load(std::memory_order_relaxed);
        Clock::time_point since = Clock::now();
        double next = 10;
        while (g.running.load(std::memory_order_relaxed))
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            const Clock::time_point now = Clock::now();
            const uint64_t shown = vk::PresentedFrames();
            bool watching = vk::Running();
            // Out of sight nothing is presented, and that is no stall.
            watching = watching && !away::Paused();
            if (!watching || shown != lastShown)
            {
                lastShown = shown;
                swapsThen = g.frames.load(std::memory_order_relaxed);
                since = now;
                next = 10;
                continue;
            }
            const double quiet = std::chrono::duration<double>(now - since).count();
            if (quiet < next) continue;
            next *= 2;

            const uint64_t swaps = g.frames.load(std::memory_order_relaxed);
            uint32_t read = 0, written = 0, writeBack = 0;
            RingPosition(read, written, writeBack);
            const BatchStatus batch = CurrentBatchStatus();
            const char* stage = CurrentDrawStage();
            char consumer[160];
            if (batch.inBatch)
                std::snprintf(consumer, sizeof consumer, "has been in one batch of %u dwords for %llu ms (draw stage %s)",
                              batch.available, (unsigned long long)batch.elapsedMs, stage ? stage : "none");
            else if (read == written)
                std::snprintf(consumer, sizeof consumer, "has read all the title gave it (ring at %u)", read);
            else
                std::snprintf(consumer, sizeof consumer, "is %u dwords behind", (written - read) & g.ring.mask);
            uint32_t asked = 0, built = 0;
            uint64_t buildingMs = 0;
            vk::renderer::PipelineWork(asked, built, buildingMs);
            char building[64] = "";
            if (buildingMs)
                std::snprintf(building, sizeof building, ", one under way for %llu ms", (unsigned long long)buildingMs);
            uint64_t presenterMs = 0, newest = 0;
            const char* presenter = vk::PresenterStage(presenterMs, newest);
            LOGW("stall: no frame has reached the window for %.0f s (%llu so far, %.0f s into the run): the title"
                 " swapped %llu frames in that time (%llu in all); the ring consumer %s; the pipelines the draws"
                 " wait for: %u asked for, %u built%s; the newest frame the renderer finished is #%llu; the window"
                 " thread is %s (for %llu ms)",
                 quiet, (unsigned long long)shown, Seconds(), (unsigned long long)(swaps - swapsThen),
                 (unsigned long long)swaps, consumer, asked, built, building, (unsigned long long)newest,
                 presenter, (unsigned long long)presenterMs);
        }
    }
}

bool gpu::detail::Running() { return g.running.load(std::memory_order_relaxed); }

// { cpu mask }: a command-processor interrupt, once per processor in the mask,
// as Xenia raises it. The title's handler clears that processor's pending bit
// and reads which processor it is on from the KPCR, so the PCR the call runs on
// reports each one in turn.
void gpu::detail::RaiseCommandProcessorInterrupt(uint32_t cpuMask)
{
    pacing::Note(pacing::kCpIrqBegin);
    std::lock_guard<std::mutex> turn(g.guestCall);
    constexpr uint32_t kProcessorOffset = 268;   // KPCR.CurrentProcessorNumber
    uint8_t* processor = GuestPtr<uint8_t>(t_guestPcr + kProcessorOffset);
    const uint8_t saved = *processor;
    for (uint32_t n = 0; n < 6; n++)
        if (cpuMask & (1u << n))
        {
            *processor = uint8_t(n);
            RaiseInterrupt(kCommandProcessorSource);
        }
    *processor = saved;
    pacing::Note(pacing::kCpIrqEnd);
}

double gpu::detail::Seconds()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - g.start).count();
}

void gpu::detail::RingPosition(uint32_t& read, uint32_t& written, uint32_t& writeBack)
{
    read = g.ring.readIndex;
    written = g.ring.mask ? uint32_t(*GuestPtr<be32>(kCpRbWptr)) & g.ring.mask : 0;
    writeBack = g.rptrWriteBack ? uint32_t(*GuestPtr<be32>(g.rptrWriteBack)) : 0;
}

gpu::detail::BatchStatus gpu::detail::CurrentBatchStatus()
{
    BatchStatus status{};
    status.inBatch = g_inBatch.load(std::memory_order_acquire);
    if (status.inBatch)
    {
        status.available = g_batchAvailable.load(std::memory_order_relaxed);
        status.readIndex = g_batchReadIndex.load(std::memory_order_relaxed);
        status.wptr = g_batchWptr.load(std::memory_order_relaxed);
        const int64_t startNs = g_batchStartTimeNs.load(std::memory_order_relaxed);
        const int64_t nowNs = std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
        status.elapsedMs = (nowNs > startNs) ? uint64_t((nowNs - startNs) / 1000000) : 0;
        uint64_t stood = 0, times = 0;
        vk::renderer::StoodForPipelines(stood, times);
        const uint64_t stoodThen = g_batchStoodMicroseconds.load(std::memory_order_relaxed);
        const uint64_t timesThen = g_batchStoodTimes.load(std::memory_order_relaxed);
        // No more than the batch has taken: the two are not read at one moment.
        status.pipelineMs = stood > stoodThen ? std::min((stood - stoodThen) / 1000, status.elapsedMs) : 0;
        status.pipelines = times > timesThen ? times - timesThen : 0;
    }
    return status;
}

void gpu::Initialise()
{
    if (g.running.exchange(true)) return;
    g.start = std::chrono::steady_clock::now();
    vk::Start();
    g.watch = std::thread(WatchFrames);
    // Eagerly, not on the first draw: a renderer that comes up on the first
    // bind reports the whole opening burst as failures.
    if (Rendering() && !vk::renderer::Initialise())
    {
        LOGW("gpu: no device came up to render on");
#ifdef MW2_ANDROID
        // The window is there and nothing will be drawn into it. Said once:
        // where the window did not come up either, it has said why.
        android::RendererFailed("The game's renderer could not start on this graphics driver"
                                " (the log's last \"renderer:\" and \"vulkan:\" lines say at what).");
#endif
    }
    g.gpuPcr = kernel::CreateThreadBlock(0xF000);
    g.vblankPcr = kernel::CreateThreadBlock(0xF001);
    g.worker = std::thread(Worker);
    // No blank for a recorded stream: there is no title to take it.
    if (!gpu::stream::ReplayFile()) g.vblank = std::thread(VBlankWorker);
}

void gpu::Shutdown()
{
    if (!g.running.exchange(false)) return;
    if (g.vblank.joinable()) g.vblank.join();
    if (g.watch.joinable()) g.watch.join();
    if (g.worker.joinable()) g.worker.join();
    // The window thread first, because it shows an image the renderer owns.
    vk::StopPresenting();
    vk::renderer::Shutdown();
    vk::textures::Shutdown();
    vk::pipeline::Shutdown();
    vk::Stop();
}

bool gpu::Consuming() { return g.running.load(std::memory_order_relaxed) && g.ring.mask; }

void gpu::AwaitOcclusionQuery(bool waiting) { g_queryAwaited.store(waiting, std::memory_order_relaxed); }

void gpu::SetRingBuffer(uint32_t basePhysical, uint32_t sizeLog2)
{
    // The title passes log2(size in bytes) - 3.
    const uint32_t sizeBytes = 8u << sizeLog2;
    const uint32_t va = kernel::FromPhysical(basePhysical);
    g.ring.base = va;
    g.ring.dwords = sizeBytes / 4;
    g.ring.mask = g.ring.dwords - 1;
    g.ring.readIndex = 0;
    LOGI("gpu: ring buffer at %08X (physical %08X), %u KB, %u dwords",
         va, basePhysical, sizeBytes / 1024, g.ring.dwords);
}

void gpu::SetReadPointerWriteBack(uint32_t addressPhysical, uint32_t blockSizeLog2)
{
    g.rptrWriteBack = kernel::FromPhysical(addressPhysical);
    LOGI("gpu: read pointer write-back at %08X (physical %08X, block 2^%u)",
         g.rptrWriteBack, addressPhysical, blockSizeLog2);
}

void gpu::SetInterruptCallback(uint32_t callback, uint32_t context)
{
    g.interruptCallback = callback;
    g.interruptContext = context;
    LOGI("gpu: graphics interrupt callback %08X (context %08X)", callback, context);
}

void gpu::Presented() { CensusPresent(); }

void gpu::Swap() { g.frames++; }

uint64_t gpu::FrameCount() { return g.frames.load(std::memory_order_relaxed); }

void gpu::Report()
{
    // A player's own, so in every build.
    gpu::replace::Report();
    if constexpr (!diag::kOn) return;
    imagepool::Report();
    if (vk::Running())
        LOGI("gpu: %llu frames reached the window", (unsigned long long)vk::PresentedFrames());
    ReportCensus();
    vk::renderer::Report();
    vk::textures::Report();
    gpu::watch::Report();
    ReportD3DHooks();
    uint32_t read = 0, written = 0, writeBack = 0;
    RingPosition(read, written, writeBack);
    LOGI("gpu: ring write %u, read %u (%u dwords outstanding)", written, read,
         (written - read) & g.ring.mask);
    LOGI("gpu: %llu frames, %llu vblanks",
         (unsigned long long)g.frames.load(), (unsigned long long)g.vblanks.load());
    if (g.consumerStopped > g.consumerStarted)
    {
        const double life = std::chrono::duration<double, std::milli>(
                                g.consumerStopped - g.consumerStarted).count();
        const double busy = double(g.consumerBusyNanoseconds.load()) / 1e6;
        LOGI("gpu: the ring consumer ran %.0f ms: %.0f ms executing the ring (%.0f%%),"
             " %.0f ms with nothing to read", life, busy, 100.0 * busy / life, life - busy);
    }
    ReportCommandProcessor();
}
