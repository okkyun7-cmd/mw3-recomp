#include "objects.h"
#include "kernel.h"
#include "../guest.h"
#include "../log.h"
#include "../crash.h"
#include "../env.h"
#include "../title.h"
#include "../away.h"
#include "../busy_waits.h"
#include "../spin_counts.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <climits>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <thread>
#include <unordered_map>

namespace kernel
{
    // One per waiting thread, registered with every object it waits on.
    struct WaitBlock
    {
        std::condition_variable wake;
        // The event that was pulsed while this thread waited on it: the wait
        // is over though the event is not left set (Event::Pulse).
        const Dispatcher* pulsed = nullptr;
        // The event whose set let this thread go while it waited on it,
        // where a set does (Event::Set): the wait is over as that event's,
        // whatever has become of the event by the time the thread runs.
        // With it the event's count of resets at that moment.
        Event* letGoBy = nullptr;
        uint32_t resetsThen = 0;
        // The thread waits for all of its objects at once: no one set lets
        // it go, it looks again when an object changes.
        bool all = false;
    };
}

using namespace kernel;

namespace
{
    using Clock = std::chrono::steady_clock;

    std::mutex g_dispatcher;

    // Waits an event's set ended though the event was reset before the
    // waiting thread had run (Event::Set, Wait).
    std::atomic<uint32_t> g_wakesKept{ 0 };

    std::mutex g_handleLock;
    std::unordered_map<uint32_t, std::shared_ptr<Object>> g_handles;
    uint32_t g_nextHandle = 0x00010004;

    // X_DISPATCHER_HEADER: the type byte at +0, the signal state at +4 and the
    // wait list at +8 (flink) and +12 (blink); a semaphore's limit follows at
    // +16. A header naming one of the objects below holds its id in the flink
    // and this in the blink -- which the title's own initialisation, pointing
    // the list at itself, overwrites.
    constexpr uint32_t kSignature = 0x4D573200;   // 'MW2\0'
    enum : uint8_t
    {
        kNotificationEvent = 0, kSynchronizationEvent = 1, kMutantType = 2,
        kSemaphoreType = 5, kThreadType = 6, kNotificationTimer = 8, kSynchronizationTimer = 9,
    };

    std::mutex g_headerLock;
    std::unordered_map<uint32_t, std::shared_ptr<Object>> g_byHeader;   // by id
    uint32_t g_nextId = 1;

    // NT's timeout as a host deadline: negative is relative, positive an
    // absolute system time. False when it never falls due.
    bool DeadlineFor(const int64_t* timeout100ns, Clock::time_point& deadline)
    {
        if (!timeout100ns || *timeout100ns == INT64_MIN) return false;
        const int64_t value = *timeout100ns;
        int64_t relative = value < 0 ? -value
                                     : value - int64_t(SystemTime100ns());
        // A year is as good as for ever, and keeps the arithmetic in range.
        constexpr int64_t kYear = 365LL * 24 * 3600 * 10'000'000;
        relative = std::clamp<int64_t>(relative, 0, kYear);
        deadline = Clock::now() + std::chrono::nanoseconds(relative * 100);
        return true;
    }

    std::shared_ptr<Object> TakeUp(uint32_t address)
    {
        const uint8_t type = *GuestPtr<uint8_t>(address);
        const int32_t state = int32_t(uint32_t(*GuestPtr<be32>(address + 4)));
        switch (type)
        {
        case kNotificationEvent:
        case kSynchronizationEvent:
        {
            auto event = std::make_shared<Event>();
            event->manualReset = type == kNotificationEvent;
            event->signalled = state != 0;
            return event;
        }
        case kSemaphoreType:
        {
            auto semaphore = std::make_shared<Semaphore>();
            semaphore->count = state;
            semaphore->limit = int32_t(uint32_t(*GuestPtr<be32>(address + 16)));
            return semaphore;
        }
        // Signal state 1 is free; a mutant initialised owned is not taken up
        // here, since the header does not say by which of our threads.
        case kMutantType:
            return std::make_shared<Mutant>();
        case kNotificationTimer:
        case kSynchronizationTimer:
        {
            auto timer = std::make_shared<Timer>();
            timer->manualReset = type == kNotificationTimer;
            timer->signalled = state != 0;
            return timer;
        }
        default:
            return nullptr;
        }
    }

    void AttachLocked(const std::shared_ptr<Object>& object, uint32_t address)
    {
        const uint32_t id = g_nextId++;
        *GuestPtr<be32>(address + 8) = id;
        *GuestPtr<be32>(address + 12) = kSignature;
        object->guestHeader = address;
        g_byHeader[id] = object;
    }

    uint8_t TypeOf(const Object& object)
    {
        if (auto* timer = dynamic_cast<const Timer*>(&object))
            return timer->manualReset ? kNotificationTimer : kSynchronizationTimer;
        if (auto* event = dynamic_cast<const Event*>(&object))
            return event->manualReset ? kNotificationEvent : kSynchronizationEvent;
        if (dynamic_cast<const Semaphore*>(&object)) return kSemaphoreType;
        if (dynamic_cast<const Mutant*>(&object)) return kMutantType;
        return kThreadType;   // threads, and anything else a handle names
    }

    // Timers fall due on a thread of their own.
    struct TimerQueue
    {
        std::mutex lock;
        std::condition_variable wake;
        struct Entry { std::weak_ptr<Timer> timer; uint64_t generation; uint32_t periodMs; };
        std::multimap<Clock::time_point, Entry> due;
        bool started = false;

        void Run()
        {
            std::unique_lock held(lock);
            for (;;)
            {
                if (due.empty()) { wake.wait(held); continue; }
                const auto first = due.begin();
                if (Clock::now() < first->first) { wake.wait_until(held, first->first); continue; }
                const Clock::time_point when = first->first;
                const Entry entry = first->second;
                due.erase(first);
                held.unlock();
                bool again = false;
                if (auto timer = entry.timer.lock())
                {
                    std::lock_guard dispatch(g_dispatcher);
                    if (timer->generation == entry.generation)
                    {
                        timer->signalled = true;
                        timer->Wake();
                        again = entry.periodMs != 0;
                        timer->running = again;
                    }
                }
                held.lock();
                if (again)
                    due.emplace(when + std::chrono::milliseconds(entry.periodMs), entry);
            }
        }

        void Add(const std::shared_ptr<Timer>& timer, Clock::time_point when,
                 uint64_t generation, uint32_t periodMs)
        {
            std::lock_guard held(lock);
            if (!started)
            {
                started = true;
                std::thread([this] { Run(); }).detach();
            }
            due.emplace(when, Entry{ timer, generation, periodMs });
            wake.notify_one();
        }
    };
    // Leaked on purpose: the timer thread is detached and still reads the queue
    // while static destructors run at exit.
    TimerQueue& g_timers = *new TimerQueue;
}

uintptr_t kernel::CurrentThread()
{
    static thread_local char token;
    return uintptr_t(&token);
}

std::mutex& kernel::DispatcherLock() { return g_dispatcher; }

void kernel::Dispatcher::Wake()
{
    for (WaitBlock* waiter : waiters) waiter->wake.notify_one();
}

void kernel::Event::Satisfy(uintptr_t)
{
    if (!manualReset)
    {
        signalled = false;
        if (guestHeader) *GuestPtr<be32>(guestHeader + 4) = 0;
    }
}

// Whether a set lets the waiting threads go itself (below): the title's
// (T_SET_LETS_GO), or what MW2_SET_LETS_GO says.
bool kernel::SetLetsGo()
{
    static const bool on = env::Number("MW2_SET_LETS_GO", T_SET_LETS_GO) != 0;
    return on;
}

// The console's kernel lets the threads that wait for an event go at the set
// itself (KeSetEvent), not when they next look at the event: a notification
// event lets go every thread that waits for any one of its objects and stays
// set; an event that resets itself goes to the first of them and is never
// left set, so a thread that polls it a moment later finds nothing, and with
// nobody waiting it is set for whoever comes. A reset that follows before
// those threads have run takes nothing back.
//
// Without that (T_SET_LETS_GO 0, as every title before December 2026 runs)
// the set is the event's state and a wake-up, and a thread sees it only if
// it runs before the state changes again. A title whose main thread hands
// something to another thread with a set and takes it back with a reset and
// a wait for that thread's answer then stops for good where the reset comes
// first: the other thread sleeps on, and the main thread waits for an answer
// nobody gives (tests/kernel_objects_test.cpp).
bool kernel::Event::Set(const char* thread, uint32_t lr)
{
    std::lock_guard held(g_dispatcher);
    const bool was = signalled;
    setCounter++;
    lastSignalerThread = thread ? thread : crash::CurrentThreadName();
    lastSignalerLr = lr;
    if (SetLetsGo())
    {
        bool taken = false;
        for (WaitBlock* waiter : waiters)
        {
            if (waiter->all || waiter->letGoBy || waiter->pulsed) continue;
            waiter->letGoBy = this;
            waiter->resetsThen = resetCounter;
            waiter->wake.notify_one();
            if (!manualReset) { taken = true; break; }
        }
        if (taken) return was;
    }
    signalled = true;
    if (guestHeader) *GuestPtr<be32>(guestHeader + 4) = 1;
    Wake();
    return was;
}

bool kernel::Event::Pulse(const char* thread, uint32_t lr)
{
    std::lock_guard held(g_dispatcher);
    const bool was = signalled;
    signalled = false;
    setCounter++;
    resetCounter++;
    lastSignalerThread = thread ? thread : crash::CurrentThreadName();
    lastSignalerLr = lr;
    if (guestHeader) *GuestPtr<be32>(guestHeader + 4) = 0;
    // Every thread waiting now is let go, or the first of them for an event
    // that resets itself; one that waits later finds the event not set.
    for (WaitBlock* waiter : waiters)
    {
        if (waiter->pulsed || waiter->letGoBy) continue;
        waiter->pulsed = this;
        waiter->wake.notify_one();
        if (!manualReset) break;
    }
    return was;
}

bool kernel::Event::Reset(const char* thread, uint32_t lr)
{
    std::lock_guard held(g_dispatcher);
    const bool was = signalled;
    signalled = false;
    resetCounter++;
    lastSignalerThread = thread ? thread : crash::CurrentThreadName();
    lastSignalerLr = lr;
    if (guestHeader) *GuestPtr<be32>(guestHeader + 4) = 0;
    return was;
}

int32_t kernel::Semaphore::Release(int32_t delta, bool* limitExceeded)
{
    std::lock_guard held(g_dispatcher);
    const int32_t previous = count;
    const int64_t next = int64_t(count) + delta;
    const bool exceeded = next > limit;
    if (limitExceeded) *limitExceeded = exceeded;
    if (exceeded)
    {
        // NT's NtReleaseSemaphore fails atomically when the limit would be
        // exceeded. The older KeReleaseSemaphore path retains its historical
        // saturating behavior when it does not request the status.
        if (limitExceeded) return previous;
        count = limit;
    }
    else
    {
        count = int32_t(next);
    }
    Wake();
    return previous;
}

int32_t kernel::Mutant::Release()
{
    std::lock_guard held(g_dispatcher);
    const int32_t previous = int32_t(depth);
    if (owner == CurrentThread() && depth && --depth == 0)
    {
        owner = 0;
        Wake();
    }
    return previous;
}

uint32_t kernel::Wait(Dispatcher* const* objects, uint32_t count, bool all,
                      const int64_t* timeout100ns)
{
    Clock::time_point deadline;
    const bool timed = DeadlineFor(timeout100ns, deadline);
    const bool poll = timeout100ns && *timeout100ns == 0;
    if (poll) spins::Note(spins::kPoll);
    const uintptr_t me = CurrentThread();
    WaitBlock block;
    block.all = all;
    bool registered = false;
    uint32_t result = X_STATUS_TIMEOUT;
    bool kept = false;
    uint32_t keptOf = 0;

    std::unique_lock held(g_dispatcher);
    for (;;)
    {
        if (all)
        {
            bool ready = true;
            for (uint32_t i = 0; i < count && ready; i++) ready = objects[i]->Signalled(me);
            if (ready)
            {
                for (uint32_t i = 0; i < count; i++) objects[i]->Satisfy(me);
                result = X_STATUS_SUCCESS;
                break;
            }
        }
        else
        {
            // An event whose set let this thread go while it waited ends the
            // wait as its own, with nothing left to take: the event may have
            // been reset since, or went to this thread and was never left
            // set (Event::Set).
            if (Event* event = block.letGoBy)
            {
                result = 0;
                while (result + 1 < count && objects[result] != event) result++;
                // Counted where a look at its objects now would have left
                // the thread asleep: the event was reset before the thread
                // ran and, a notification event, nothing it waits for is
                // set.
                bool lost = event->resetCounter != block.resetsThen;
                if (event->manualReset)
                    for (uint32_t i = 0; lost && i < count; i++) lost = !objects[i]->Signalled(me);
                if (lost)
                {
                    g_wakesKept++;
                    // Said the first time for each event; the end of the
                    // run has the counts.
                    if (event->keptCounter++ == 0)
                    {
                        kept = true;
                        keptOf = event->handle ? event->handle : event->guestHeader;
                    }
                }
                break;
            }
            uint32_t i = 0;
            while (i < count && !objects[i]->Signalled(me)) i++;
            if (i < count)
            {
                objects[i]->Satisfy(me);
                result = i;   // STATUS_WAIT_0 + i
                break;
            }
            // A pulse ends the wait for one of several objects as a set
            // would, and leaves nothing to take.
            if (block.pulsed)
            {
                i = 0;
                while (i < count && objects[i] != block.pulsed) i++;
                if (i < count) { result = i; break; }
            }
        }
        if (timed && Clock::now() >= deadline) break;
        if (!registered)
        {
            for (uint32_t i = 0; i < count; i++) objects[i]->waiters.push_back(&block);
            registered = true;
        }
        if (timed) block.wake.wait_until(held, deadline);
        else block.wake.wait(held);
    }
    if (registered)
        for (uint32_t i = 0; i < count; i++)
        {
            auto& list = objects[i]->waiters;
            list.erase(std::find(list.begin(), list.end(), &block));
        }
    held.unlock();
    // A wake-up that looking at the event's state would have lost
    // (Event::Set): the event's first is said as it happens.
    if (kept)
    {
        const char* name = crash::CurrentThreadName();
        LOGK("sync: the set of event %08X ended the wait of '%s' though the event was reset before the thread had"
             " run, for the first time (T_SET_LETS_GO)", keptOf, name ? name : "a thread");
    }
    // A poll -- no time to wait -- that finds nothing gives the processor to
    // a thread ready for it (T_POLL_YIELD, or T_SMALL_POLL_YIELD on the class
    // of device a title's polls were measured on and on every device while
    // the game is away, busy_waits.h; MW2_POLL_YIELD=0 or 1 says otherwise, 2
    // sleeps as a spinning yield does): the host's own wait returns at once
    // where the console's took a system call, and a title that polls in a
    // loop holds a core. Asked at each miss: what it is depends on whether
    // the game is away now.
    if (result == X_STATUS_TIMEOUT && poll)
    {
        spins::Note(spins::kPollMiss);
        if (const uint32_t pollYield = waits::PollYield())
        {
            if (pollYield == 2) Yield();
            else std::this_thread::yield();
        }
    }
    return result;
}

void kernel::HoldWhileAway() { away::WaitWhilePaused(); }

uint32_t kernel::WakesKept() { return g_wakesKept.load(std::memory_order_relaxed); }

// How many, and the events it was most often: which, how each was made and
// what of its sets that was. One line, since the log counts lines that
// differ in their numbers alone as one line repeated. An event with a
// handle only; the counts are read without the dispatcher lock if a
// stopped thread holds it.
void kernel::ReportWakesKept()
{
    const uint32_t kept = WakesKept();
    if (!kept) return;
    std::vector<std::shared_ptr<Object>> objects;
    {
        std::lock_guard held(g_handleLock);
        for (const auto& entry : g_handles) objects.push_back(entry.second);
    }
    std::vector<const Event*> events;
    std::unique_lock held(g_dispatcher, std::try_to_lock);
    for (const auto& object : objects)
        if (const auto* event = dynamic_cast<const Event*>(object.get()); event && event->keptCounter)
            events.push_back(event);
    std::sort(events.begin(), events.end(),
              [](const Event* a, const Event* b) { return a->keptCounter > b->keptCounter; });
    std::string which;
    for (size_t i = 0; i < events.size() && i < 6; i++)
    {
        const Event& e = *events[i];
        char text[160];
        std::snprintf(text, sizeof text, "%s event %08X (%s, made at %08X) %u of its %u sets", i ? ";" : ":",
                      e.handle, e.manualReset ? "a notification event" : "one that resets itself",
                      e.creatorLr, e.keptCounter, e.setCounter);
        which += text;
    }
    LOGI("sync: %u waits were ended by an event's set though the event was reset before the waiting thread"
         " had run; the console's kernel lets the thread go at the set, and so does this (T_SET_LETS_GO)%s",
         kept, which.c_str());
}

// The processor to whoever is ready for it. A thread that yields again
// within 50 microseconds of its last yield is spinning, and sleeps instead
// (T_YIELD_SLEEP_US, or T_SMALL_YIELD_SLEEP_US on the class of device a
// title's yields were measured on and on every device while the game is away, busy_waits.h; MW2_YIELD_SLEEP_US says
// otherwise, 0 never): the host's sched_yield returns at once where no
// other thread waits on that core, so a spin holds the core the console's
// hardware thread would have shared. Black Ops III's job workers spin so
// while jobs are queued that only other workers may take (sub_82146A48,
// round sub_82146978 and SwitchToThread): one of them spent 40% of a core
// in sched_yield in Shadows of Evil on an AYN Thor, on the cluster where
// the threads with work waited a fifth to a third of the time for a core.
// What the thread waits for is then seen up to the sleep's length, and
// what the system adds to it, later than a spin sees it: the report says
// how long the sleeps were by the clock, thread by thread (spin_counts.h).
void kernel::Yield()
{
    const uint32_t sleepUs = waits::YieldSleepUs();
    if (!sleepUs) { std::this_thread::yield(); return; }
    thread_local Clock::time_point last{};
    const Clock::time_point asked = Clock::now();
    if (asked - last < std::chrono::microseconds(50))
    {
        spins::Note(spins::kSlept);
        std::this_thread::sleep_for(std::chrono::microseconds(sleepUs));
        last = Clock::now();
        spins::NoteSleep(uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(last - asked).count()),
                         [] { return std::string(crash::CurrentThreadName()); });
        return;
    }
    std::this_thread::yield();
    last = Clock::now();
}

uint32_t kernel::InsertHandle(std::shared_ptr<Object> object, const char* creatorThread, uint32_t creatorLr)
{
    std::lock_guard held(g_handleLock);
    const uint32_t handle = g_nextHandle;
    g_nextHandle += 4;
    if (!object->handle) object->handle = handle;
    if (!object->creatorThread)
        object->creatorThread = creatorThread ? creatorThread : crash::CurrentThreadName();
    if (!object->creatorLr)
        object->creatorLr = creatorLr;
    g_handles.emplace(handle, std::move(object));
    return handle;
}

std::shared_ptr<Object> kernel::LookupHandle(uint32_t handle)
{
    std::lock_guard held(g_handleLock);
    auto it = g_handles.find(handle);
    return it == g_handles.end() ? nullptr : it->second;
}

bool kernel::CloseHandle(uint32_t handle)
{
    std::lock_guard held(g_handleLock);
    return g_handles.erase(handle) != 0;
}

std::shared_ptr<Dispatcher> kernel::ObjectAt(uint32_t guestAddress)
{
    if (!guestAddress) return nullptr;
    std::lock_guard held(g_headerLock);
    if (uint32_t(*GuestPtr<be32>(guestAddress + 12)) == kSignature)
    {
        auto it = g_byHeader.find(*GuestPtr<be32>(guestAddress + 8));
        if (it != g_byHeader.end()) return std::dynamic_pointer_cast<Dispatcher>(it->second);
    }
    auto object = TakeUp(guestAddress);
    if (!object) return nullptr;
    AttachLocked(object, guestAddress);
    return std::dynamic_pointer_cast<Dispatcher>(object);
}

void kernel::AttachHeader(const std::shared_ptr<Object>& object, uint32_t guestAddress,
                          uint8_t type)
{
    std::lock_guard held(g_headerLock);
    *GuestPtr<uint8_t>(guestAddress) = type;
    AttachLocked(object, guestAddress);
}

uint32_t kernel::HeaderOf(const std::shared_ptr<Object>& object)
{
    if (!object) return 0;
    {
        std::lock_guard held(g_headerLock);
        if (object->guestHeader) return object->guestHeader;
    }
    constexpr uint32_t kHeaderBytes = 32;
    const uint32_t address = AllocateGuest(kHeaderBytes);
    if (!address) return 0;
    std::memset(guest::Base() + address, 0, kHeaderBytes);
    AttachHeader(object, address, TypeOf(*object));
    return address;
}

bool kernel::SetTimer(const std::shared_ptr<Timer>& timer, int64_t due100ns, uint32_t periodMs)
{
    Clock::time_point when;
    const int64_t due = due100ns;
    if (!DeadlineFor(&due, when)) when = Clock::now();
    uint64_t generation;
    bool was;
    {
        std::lock_guard held(g_dispatcher);
        was = timer->running;
        timer->running = true;
        timer->signalled = false;
        generation = ++timer->generation;
    }
    g_timers.Add(timer, when, generation, periodMs);
    return was;
}

bool kernel::CancelTimer(const std::shared_ptr<Timer>& timer)
{
    std::lock_guard held(g_dispatcher);
    const bool was = timer->running;
    timer->running = false;
    timer->generation++;
    return was;
}
