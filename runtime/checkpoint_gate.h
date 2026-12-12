// When a committed checkpoint may be written to the save device
// (checkpoint_save.cpp), apart from the guest so that a test can walk through
// the rule.
//
// The file holds a save whole or it is not one the title can read back. A
// title that makes a save in two halves (World at War's: the server's, which a
// request puts in the save, and the client's, which its own frame adds a frame
// or more later) can commit it between the two: a script's SaveGame does. The
// commit is the moment the runtime writes the file, and a file written then
// lacks the client's half. So a commit whose save is not whole yet only
// leaves its file waiting, and the file is written when the client's half is
// made. A newer commit takes the place of the one waiting: the file written
// is the newest save's, and the older one's is not wanted any more.
#pragma once
#include <atomic>
#include <cstdint>

namespace checkpoint
{
    class Gate
    {
    public:
        // A save was committed; `whole` says whether everything its file holds
        // is in it. True: write it now. False: its file waits for Made.
        bool Commit(uint32_t save, bool whole)
        {
            waiting_.store(whole ? 0u : save);
            return whole;
        }

        // A save was committed that the runtime does not write (the title
        // writes it itself, or it stays in memory): no file waits any more,
        // the newer commit is the one that counts.
        void Clear() { waiting_.store(0u); }

        // The save whose file is waiting, 0 when none is.
        uint32_t Waiting() const { return waiting_.load(); }

        // The client has made its half of the newest save. `whole` says
        // whether the save waiting is whole now. True once for each file that
        // waited, when it can be written.
        bool Made(bool whole)
        {
            uint32_t save = waiting_.load();
            return whole && save && waiting_.compare_exchange_strong(save, 0u);
        }

    private:
        std::atomic<uint32_t> waiting_{ 0 };
    };
}
