#pragma once
// MW2_TRACE_PACING=<file>: a timeline of what paces a frame -- the ring
// consumer's batches and swaps, the title's threads waiting and presenting --
// written to <file> at exit, one "microseconds event value thread" a line.
// Off, a Note is a call and a load of a flag; without diagnostics, nothing.
#include <cstdint>
#include <ctime>
#include "diagnostics.h"

namespace pacing
{
    enum Event : char
    {
        kBatchBegin = 'B',   // the consumer found `value` dwords to read
        kBatchEnd = 'E',
        kSwap = 'S',         // the consumer parsed a frame's swap
        kWaitBegin = 'W',    // a thread began waiting on predicate `value`
        kWaitEnd = 'R',
        kThreadTime = 'C',   // the thread's CPU time, in microseconds
        kKernelWait = 'K',   // a thread waits on kernel objects, called from `value`
        kSleep = 'D',        // a thread sleeps, called from `value`
        kKernelWaitEnd = 'k',
        kCaller = 'X',       // a return address further up the guest stack
        kPresent = 'P',      // the title's D3D present, in
        kFrame = 'F',        // the renderer finished a frame; `value` 1 when it drew the world
        kPresentEnd = 'p',
        kStage = 'T',        // the window thread began stage `value` (Hash of the text of presenter.cpp's Stage)
        kTakenBegin = 'U',   // the consumer waits for the window to take frame `value` (vk::WaitUntilTaken)
        kTakenEnd = 'u',
        kBlankBegin = 'V',   // the blank thread is about to raise the blank's interrupt
        kBlankLocked = 'G',  // ... holds the lock the interrupts are raised under
        kBlankEnd = 'v',     // ... and the title's handler has returned
        kCpIrqBegin = 'I',   // the consumer is about to raise a command-processor interrupt
        kCpIrqEnd = 'i',
    };
    // FNV-1a of a text: what a kStage's `value` is, so that the trace names its stages with no table of ids.
    inline uint32_t Hash(const char* text)
    {
        uint32_t hash = 2166136261u;
        for (; *text; text++) hash = (hash ^ uint8_t(*text)) * 16777619u;
        return hash;
    }
    // The calling thread's processor time in microseconds (low 32 bits): kThreadTime notes before and after a stretch
    // say whether the thread ran through it or was waiting, or runnable and not given a processor.
    inline uint32_t ThreadMicroseconds()
    {
#ifdef _WIN32
        return 0;
#else
        timespec cpu{};
        clock_gettime(CLOCK_THREAD_CPUTIME_ID, &cpu);
        return uint32_t(uint64_t(cpu.tv_sec) * 1000000 + cpu.tv_nsec / 1000);
#endif
    }
    // Microseconds since the start, on the clock the trace is written in.
    int64_t Microseconds();
#if MW2_DIAGNOSTICS
    bool On();
    void Note(Event event, uint32_t value = 0);
    // kCaller notes for the guest frames above the one with stack pointer
    // `r1`: whoever called the wrapper that waited.
    void NoteCallers(uint32_t r1);
    void Write();
#else
    inline bool On() { return false; }
    inline void Note(Event, uint32_t = 0) {}
    inline void NoteCallers(uint32_t) {}
    inline void Write() {}
#endif
}
