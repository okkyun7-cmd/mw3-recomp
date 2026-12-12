// Asset-free test of the kernel's dispatcher objects: events, semaphores,
// mutants, timers, the waits on them, the handle table and the guest-memory
// dispatcher headers. It compiles runtime/kernel/objects.cpp unchanged and runs
// it against a small fake guest memory, so it needs no game files and no
// recompiled code.
#include "tests/fake_guest.h"
#include "tests/fake_crash.h"
#include "runtime/kernel/objects.h"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <thread>
#include <vector>

using namespace kernel;
using Clock = std::chrono::steady_clock;

namespace
{
    // NT timeouts: negative is relative, in 100 ns units.
    int64_t Ms(int64_t ms) { return -ms * 10'000; }
    constexpr int64_t kPoll = 0;   // already due: a test of the state, not a wait

    uint32_t WaitOne(Dispatcher& d, int64_t timeout)
    {
        Dispatcher* list[] = { &d };
        return Wait(list, 1, false, &timeout);
    }

    void Header(uint32_t address, uint8_t type, uint32_t state, uint32_t limit = 0)
    {
        uint8_t* p = guest::Base() + address;
        for (int i = 0; i < 32; i++) p[i] = 0;
        p[0] = type;
        *GuestPtr<be32>(address + 4) = state;
        *GuestPtr<be32>(address + 16) = limit;
    }

    void Events()
    {
        auto manual = std::make_shared<Event>();
        manual->manualReset = true;
        assert(WaitOne(*manual, kPoll) == X_STATUS_TIMEOUT);
        assert(!manual->Set());
        assert(manual->Set());                       // returns the previous state
        assert(WaitOne(*manual, kPoll) == 0);        // a notification event stays set
        assert(WaitOne(*manual, kPoll) == 0);
        assert(manual->Reset());
        assert(!manual->Reset());
        assert(WaitOne(*manual, kPoll) == X_STATUS_TIMEOUT);

        auto autoEvent = std::make_shared<Event>();
        autoEvent->manualReset = false;
        autoEvent->Set();
        assert(WaitOne(*autoEvent, kPoll) == 0);                 // consumed by the wait
        assert(WaitOne(*autoEvent, kPoll) == X_STATUS_TIMEOUT);

        const auto start = Clock::now();
        assert(WaitOne(*manual, Ms(60)) == X_STATUS_TIMEOUT);
        assert(Clock::now() - start >= std::chrono::milliseconds(45));
    }

    void Semaphores()
    {
        auto s = std::make_shared<Semaphore>();
        s->count = 2;
        s->limit = 3;
        assert(WaitOne(*s, kPoll) == 0);
        assert(WaitOne(*s, kPoll) == 0);
        assert(WaitOne(*s, kPoll) == X_STATUS_TIMEOUT);
        assert(s->count == 0);
        assert(s->Release(2) == 0);
        assert(s->count == 2);

        bool exceeded = false;
        assert(s->Release(5, &exceeded) == 2);       // fails atomically with a status
        assert(exceeded && s->count == 2);
        assert(s->Release(5) == 2);                  // the older path saturates
        assert(s->count == 3);
    }

    void Mutants()
    {
        auto m = std::make_shared<Mutant>();
        assert(WaitOne(*m, kPoll) == 0);
        assert(WaitOne(*m, kPoll) == 0);             // recursive
        assert(m->depth == 2);

        std::atomic<uint32_t> other{ 99 };
        std::thread([&] { other = WaitOne(*m, kPoll); }).join();
        assert(other == X_STATUS_TIMEOUT);           // owned by this thread

        assert(m->Release() == 2);
        assert(m->Release() == 1);
        assert(m->depth == 0 && m->owner == 0);
        std::thread([&] { other = WaitOne(*m, kPoll); }).join();
        assert(other == 0);                          // now free to take
    }

    void WaitAnyAndAll()
    {
        auto a = std::make_shared<Event>();
        auto b = std::make_shared<Event>();
        a->manualReset = b->manualReset = false;
        Dispatcher* both[] = { a.get(), b.get() };

        int64_t poll = kPoll;
        assert(Wait(both, 2, false, &poll) == X_STATUS_TIMEOUT);
        b->Set();
        assert(Wait(both, 2, false, &poll) == 1);    // STATUS_WAIT_0 + index
        assert(!b->signalled);

        // A wait for all is atomic: with one missing, nothing is consumed.
        a->Set();
        assert(Wait(both, 2, true, &poll) == X_STATUS_TIMEOUT);
        assert(a->signalled);
        b->Set();
        assert(Wait(both, 2, true, &poll) == X_STATUS_SUCCESS);
        assert(!a->signalled && !b->signalled);
    }

    void BlockedWaitIsWoken()
    {
        auto e = std::make_shared<Event>();
        std::atomic<bool> started{ false };
        std::atomic<uint32_t> result{ 99 };
        std::thread waiter([&] {
            started = true;
            Dispatcher* list[] = { e.get() };
            result = Wait(list, 1, false, nullptr);   // for ever
        });
        while (!started) std::this_thread::yield();
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        assert(result == 99);                         // still asleep, not polling to a result
        e->Set();
        waiter.join();
        assert(result == 0);

        // An absolute timeout (positive) falls due at that system time.
        auto never = std::make_shared<Event>();
        int64_t absolute = int64_t(SystemTime100ns()) + 40 * 10'000;
        Dispatcher* list[] = { never.get() };
        const auto start = Clock::now();
        assert(Wait(list, 1, false, &absolute) == X_STATUS_TIMEOUT);
        assert(Clock::now() - start >= std::chrono::milliseconds(30));
    }

    // A pulse lets go whoever waits at that moment and leaves the event not
    // set: every waiter of a notification event, one of a synchronization
    // event's, and nobody who comes later.
    void Pulses()
    {
        auto idle = std::make_shared<Event>();
        assert(!idle->Pulse());
        assert(WaitOne(*idle, kPoll) == X_STATUS_TIMEOUT);          // nobody waited: nothing is kept
        idle->Set();
        assert(idle->Pulse());                                      // it was set, and is not any more
        assert(WaitOne(*idle, kPoll) == X_STATUS_TIMEOUT);

        for (const bool manual : { true, false })
        {
            auto e = std::make_shared<Event>();
            e->manualReset = manual;
            auto other = std::make_shared<Event>();
            std::atomic<int> waiting{ 0 }, released{ 0 };
            std::atomic<uint32_t> index{ 99 };
            std::vector<std::thread> waiters;
            for (int i = 0; i < 3; i++)
                waiters.emplace_back([&] {
                    // The pulsed event is the second of two: the answer names it.
                    Dispatcher* list[] = { other.get(), e.get() };
                    waiting++;
                    const int64_t timeout = Ms(400);
                    const uint32_t result = Wait(list, 2, false, &timeout);
                    if (result != X_STATUS_TIMEOUT) { index = result; released++; }
                });
            while (waiting < 3) std::this_thread::yield();
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            assert(released == 0);
            e->Pulse();
            for (auto& t : waiters) t.join();
            assert(released == (manual ? 3 : 1));
            assert(index == 1);
            assert(WaitOne(*e, kPoll) == X_STATUS_TIMEOUT);
        }
    }

    // Until `count` threads wait on the object.
    void UntilWaiting(Dispatcher& d, size_t count)
    {
        for (;;)
        {
            {
                std::lock_guard held(DispatcherLock());
                if (d.waiters.size() >= count) return;
            }
            std::this_thread::yield();
        }
    }

    bool IsSet(Event& e)
    {
        std::lock_guard held(DispatcherLock());
        return e.signalled;
    }

    // Where a set lets go (T_SET_LETS_GO, MW2_SET_LETS_GO=1): the threads
    // that wait at that moment are let go at the set itself, as the
    // console's kernel does, and a reset that follows before they have run
    // takes nothing back. (A title hands its graphics device from the main
    // thread to the render thread with a set, and takes it back with a
    // reset and a wait for the render thread's answer: where the reset came
    // first the render thread slept on, and the main thread waited for
    // ever.) Looking at the event when the thread next runs loses the set
    // nearly every time here: the reset is the very next thing the setting
    // thread does.
    void SetsLetGo()
    {
        const uint32_t keptBefore = WakesKept();
        for (int round = 0; round < 200; round++)
        {
            auto e = std::make_shared<Event>();              // a notification event
            std::atomic<uint32_t> result{ 99 };
            std::thread waiter([&] { result = WaitOne(*e, Ms(5000)); });
            UntilWaiting(*e, 1);
            assert(!e->Set());
            assert(e->Reset());                              // it was left set, for whoever comes
            waiter.join();
            assert(result == 0);
            assert(WaitOne(*e, kPoll) == X_STATUS_TIMEOUT);  // and the reset holds
        }
        assert(WakesKept() > keptBefore);                    // counted: the reset outran the thread

        // An event that resets itself is the first waiting thread's at the
        // set: it is never left set, so a thread that polls it a moment
        // later does not take it from the one that waited, and a reset has
        // nothing to take back.
        for (int round = 0; round < 200; round++)
        {
            auto e = std::make_shared<Event>();
            e->manualReset = false;
            std::atomic<uint32_t> result{ 99 };
            std::thread waiter([&] { result = WaitOne(*e, Ms(5000)); });
            UntilWaiting(*e, 1);
            assert(!e->Set());
            assert(!IsSet(*e));
            assert(WaitOne(*e, kPoll) == X_STATUS_TIMEOUT);
            assert(!e->Reset());
            waiter.join();
            assert(result == 0);
        }

        // One set of it lets one thread go, the one that has waited longest;
        // with nobody waiting it stays set for whoever comes.
        {
            auto e = std::make_shared<Event>();
            e->manualReset = false;
            std::atomic<uint32_t> first{ 99 }, second{ 99 };
            std::thread a([&] { first = WaitOne(*e, Ms(300)); });
            UntilWaiting(*e, 1);
            std::thread b([&] { second = WaitOne(*e, Ms(300)); });
            UntilWaiting(*e, 2);
            e->Set();
            a.join();
            b.join();
            assert(first == 0 && second == X_STATUS_TIMEOUT);
            assert(!IsSet(*e));
            e->Set();
            assert(IsSet(*e));
            assert(WaitOne(*e, kPoll) == 0);
            assert(WaitOne(*e, kPoll) == X_STATUS_TIMEOUT);
        }

        // The event that let the thread go is the wait's answer: the second
        // of its two, though the first is set before the thread has run.
        for (int round = 0; round < 200; round++)
        {
            auto first = std::make_shared<Event>();
            auto second = std::make_shared<Event>();
            std::atomic<uint32_t> result{ 99 };
            std::thread waiter([&] {
                Dispatcher* list[] = { first.get(), second.get() };
                const int64_t timeout = Ms(5000);
                result = Wait(list, 2, false, &timeout);
            });
            UntilWaiting(*second, 1);
            second->Set();
            first->Set();
            waiter.join();
            assert(result == 1);
        }

        // A thread waiting for all of two events is let go by neither alone:
        // the first one's set is left for it to find, and it takes both when
        // the second is set.
        {
            auto a = std::make_shared<Event>();
            auto b = std::make_shared<Event>();
            a->manualReset = b->manualReset = false;
            std::atomic<uint32_t> result{ 99 };
            std::thread waiter([&] {
                Dispatcher* list[] = { a.get(), b.get() };
                const int64_t timeout = Ms(5000);
                result = Wait(list, 2, true, &timeout);
            });
            UntilWaiting(*b, 1);
            a->Set();
            assert(IsSet(*a));
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
            assert(result == 99 && IsSet(*a));
            b->Set();
            waiter.join();
            assert(result == X_STATUS_SUCCESS);
            assert(!IsSet(*a) && !IsSet(*b));
        }
    }

    void Handles()
    {
        auto e = std::make_shared<Event>();
        const uint32_t h1 = InsertHandle(e);
        const uint32_t h2 = InsertHandle(std::make_shared<Semaphore>());
        assert(h1 && h2 && h1 != h2);
        assert(e->handle == h1);
        assert(LookupHandle(h1) == e);
        assert(LookupHandleAs<Event>(h1) == e);
        assert(!LookupHandleAs<Event>(h2));           // right handle, wrong type
        assert(!LookupHandle(0xDEADBEEF));
        assert(CloseHandle(h1));
        assert(!CloseHandle(h1));
        assert(!LookupHandle(h1));
    }

    void GuestHeaders()
    {
        assert(!ObjectAt(0));

        // A header the title initialised itself is taken up with its state.
        Header(0x2000, 1, 1);                         // a synchronization event, signalled
        auto event = ObjectAtAs<Event>(0x2000);
        assert(event && !event->manualReset && event->signalled);
        assert(ObjectAt(0x2000) == event);            // the same object the second time

        Header(0x2100, 5, 2, 4);                      // a semaphore, count 2, limit 4
        auto sem = ObjectAtAs<Semaphore>(0x2100);
        assert(sem && sem->count == 2 && sem->limit == 4);

        Header(0x2200, 2, 1);
        assert(ObjectAtAs<Mutant>(0x2200));
        Header(0x2300, 8, 0);
        auto timer = ObjectAtAs<Timer>(0x2300);
        assert(timer && timer->manualReset && !timer->signalled);
        Header(0x2400, 99, 0);
        assert(!ObjectAt(0x2400));                    // not a dispatcher type we know

        // An object made here gets a header on demand, of the right type.
        auto manual = std::make_shared<Event>();
        auto autoEvent = std::make_shared<Event>();
        autoEvent->manualReset = false;
        auto sem2 = std::make_shared<Semaphore>();
        auto mutant = std::make_shared<Mutant>();
        auto sync = std::make_shared<Timer>();
        sync->manualReset = false;
        const uint32_t hm = HeaderOf(manual), ha = HeaderOf(autoEvent), hs = HeaderOf(sem2),
                       hu = HeaderOf(mutant), ht = HeaderOf(sync);
        assert(*GuestPtr<uint8_t>(hm) == 0 && *GuestPtr<uint8_t>(ha) == 1);
        assert(*GuestPtr<uint8_t>(hs) == 5 && *GuestPtr<uint8_t>(hu) == 2);
        assert(*GuestPtr<uint8_t>(ht) == 9);
        assert(HeaderOf(manual) == hm);               // stable
        assert(ObjectAt(hm) == manual && ObjectAt(hs) == sem2);
        assert(!HeaderOf(nullptr));
    }

    void Timers()
    {
        auto oneShot = std::make_shared<Timer>();     // notification timer
        assert(!SetTimer(oneShot, Ms(20), 0));
        assert(WaitOne(*oneShot, Ms(2000)) == 0);
        assert(!oneShot->running);

        auto periodic = std::make_shared<Timer>();
        periodic->manualReset = false;
        SetTimer(periodic, Ms(10), 10);
        for (int i = 0; i < 4; i++) assert(WaitOne(*periodic, Ms(2000)) == 0);
        assert(CancelTimer(periodic));
        assert(!CancelTimer(periodic));

        auto cancelled = std::make_shared<Timer>();
        SetTimer(cancelled, Ms(100), 0);
        assert(CancelTimer(cancelled));
        assert(WaitOne(*cancelled, Ms(250)) == X_STATUS_TIMEOUT);

        // Setting a running timer again replaces it and reports it was running.
        auto again = std::make_shared<Timer>();
        SetTimer(again, Ms(5000), 0);
        assert(SetTimer(again, Ms(20), 0));
        assert(WaitOne(*again, Ms(2000)) == 0);
    }
}

int main()
{
    Events();
    Semaphores();
    Mutants();
    WaitAnyAndAll();
    BlockedWaitIsWoken();
    Pulses();
    // With the dispatcher as the run has it: this test is run both ways
    // (CMakeLists.txt). The rest holds either way.
    if (SetLetsGo()) SetsLetGo();
    Handles();
    GuestHeaders();
    Timers();
    std::printf("kernel-objects-test ok (a set %s)\n",
                SetLetsGo() ? "lets the waiting threads go" : "is looked for by the waiting threads");
    std::fflush(stdout);
    return 0;
}
