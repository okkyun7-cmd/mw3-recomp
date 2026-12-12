// When a checkpoint's file is written (runtime/checkpoint_gate.h).
//
// World at War's saves are made in two halves, the client's a frame or more
// after the server's, and a script's SaveGame commits between them. The file
// the runtime writes at a commit then lacks the second half and the title
// cannot read it back (Resume Game: "Unable to read from memory device",
// C0262). The gate holds such a commit's file until the client's half is made.
// Nothing here needs the guest: the gate is told what the guest says.
#include "runtime/checkpoint_gate.h"

#include <cstdio>

namespace
{
    int g_failures = 0;
    int g_checks = 0;

    void Check(bool ok, const char* what)
    {
        g_checks++;
        if (ok) return;
        g_failures++;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }

    constexpr uint32_t kSaveA = 0x87200000u, kSaveB = 0x87310500u;
}

int main()
{
    using checkpoint::Gate;

    // SaveGameNoCommit, the client's half, then CommitSave: whole at the
    // commit, written at once, and the client's later turns write nothing.
    {
        Gate gate;
        Check(gate.Commit(kSaveA, true), "a save whole at its commit is written at once");
        Check(gate.Waiting() == 0, "nothing waits for a save that was whole");
        Check(!gate.Made(true), "the client's next turn writes nothing for it");
    }

    // SaveGame: committed in the call that finishes the request, the client's
    // half a frame or more after. The file waits, and is written once, when
    // the client has made its half.
    {
        Gate gate;
        Check(!gate.Commit(kSaveA, false), "a save without the client's half is not written at its commit");
        Check(gate.Waiting() == kSaveA, "its file waits");
        Check(!gate.Made(false), "a turn of the client that has not made the half writes nothing");
        Check(gate.Waiting() == kSaveA, "and the file still waits");
        Check(gate.Made(true), "the client's half is made: the file is written");
        Check(gate.Waiting() == 0, "nothing waits any more");
        Check(!gate.Made(true), "the file is written once");
    }

    // A second checkpoint before the first one's half was made: the newest
    // save is the one that gets the half, and the only file written.
    {
        Gate gate;
        Check(!gate.Commit(kSaveA, false), "the first waits");
        Check(!gate.Commit(kSaveB, false), "the second waits");
        Check(gate.Waiting() == kSaveB, "the file that waits is the newest save's");
        Check(gate.Made(true), "the client's half is made");
        Check(!gate.Made(true), "and only one file was written");
    }

    // A checkpoint that was whole when the next one is committed before the
    // first one's file waited: the newest is written at once, and the older
    // one's turn writes nothing.
    {
        Gate gate;
        Check(!gate.Commit(kSaveA, false), "the first waits");
        Check(gate.Commit(kSaveB, true), "the second was whole: written at once");
        Check(gate.Waiting() == 0, "the older file does not wait any more");
        Check(!gate.Made(true), "the client's turn does not write the older one");
    }

    // A commit the runtime does not write (the title writes a level's start
    // itself; a Nazi Zombies match stays in memory) leaves no older file
    // waiting: this is the newest save.
    {
        Gate gate;
        Check(!gate.Commit(kSaveA, false), "a checkpoint waits");
        gate.Clear();
        Check(gate.Waiting() == 0, "a save the title writes itself ends the wait");
        Check(!gate.Made(true), "and the client's turn writes nothing");
    }

    // The client's turns with nothing waiting write nothing, whatever they say.
    {
        Gate gate;
        Check(!gate.Made(true), "no file waits: nothing to write");
        Check(!gate.Made(false), "no file waits, the half not made: nothing to write");
    }

    if (g_failures)
    {
        std::fprintf(stderr, "%d of %d checks failed\n", g_failures, g_checks);
        return 1;
    }
    std::printf("checkpoint gate: %d checks passed\n", g_checks);
    return 0;
}
