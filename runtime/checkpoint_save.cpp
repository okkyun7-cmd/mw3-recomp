// A checkpoint reaches the save file when the title commits it.
//
// Advanced Warfare's campaign keeps a checkpoint in memory. Its scripts ask
// for one with SaveGameNoCommit and then CommitSave (sub_8239FA28), which ends
// in T_SaveMemory_Commit: the pending save becomes the committed one and
// "Checkpoint Reached" is printed. Nothing more happens there. The write to
// the device is the console command `savegame_lastcommit` (sub_825232C8: the
// committed save, sub_823C1F50, the package and the file), and the only thing
// that gives it is the menus' WriteSave (sub_821AA230 sets a byte that the
// client's frame, sub_8246BD30, turns into the command), which one menu
// calls: `save_game_info_hud`, opened by the pause menu's Save and Quit. A
// level's start is the one other write (flag 4 of the request, "Start Level
// Save"). So on the console a checkpoint is on the disc only once the player
// has chosen Save and Quit, and the title's own warning says as much.
//
// A phone's player does not leave that way: the app is put away and the
// system takes the process when it wants the memory, with no notice
// (docs/saves.md, "Surviving an interrupted write"). Resume Game then started
// the level again. So the title's own command is queued as soon as a commit
// succeeds; it runs from the command buffer between frames, where Save and
// Quit's runs, and writes the same file the same way.
//
// World at War's campaign is the same and has the same command
// (sub_822472B0): its level writes "Start Level Save" to the device and
// commits AUTOSAVE_LEVELSTART and every autosave after it in memory only
// (title.h has the functions). Resume Game after the app was closed took
// the level back to its opening scene.
//
// Its save has two halves, though, and the second is made after the commit
// that a script's SaveGame makes in the call that finishes its request: the
// client's frame adds the effects' and the HUD's state a frame or more later
// (T_CL_SaveClientPart). The command writes the committed save as it finds it,
// so a checkpoint written at its commit was a file with a second buffer of
// nothing, which the title cannot read back (Resume Game: "Unable to read
// from memory device", GAME_SAVE_UNABLE_TO_READ_FROM_DEVICE, on every phone
// that had reached such a checkpoint and had not reached a later one, which
// scripts commit after the client's half: SaveGameNoCommit, then
// CommitSave). A commit whose save lacks the client's half now leaves its
// file waiting, and the client's half writes it (checkpoint_gate.h).
#include <ppc_recomp_shared.h>
#include "title.h"
#include "guest.h"
#include "console.h"
#include "env.h"
#include "log.h"
#include "checkpoint_gate.h"
#include <cstring>

#if defined(T_SaveMemory_Commit) && defined(T_G_FinishSaveRequest)

namespace
{
    // Set while a save request that writes the file itself is being finished:
    // a level's start is committed and written in one call, and a second
    // write of the megabyte behind it would be for nothing. Requests are
    // finished on the server's thread only.
    bool g_requestWrites = false;
#ifdef T_SAVE_NAME_KEPT_IN_MEMORY
    // Set by the last request finished when its save's name begins so: such
    // a save is not a level of the campaign, and the one file on the device
    // is the campaign's (title.h).
    bool g_keptInMemory = false;
#endif
    // The save whose file waits for the client's half (checkpoint_gate.h).
    checkpoint::Gate g_gate;

    // Whether the save at `save` holds everything its file does. A title
    // whose saves are made in one piece has them whole as they are committed.
    bool Whole([[maybe_unused]] uint32_t save)
    {
#ifdef T_SAVE_CLIENT_PART_DONE
        const uint8_t* made = save ? GuestPtr<uint8_t>(save + T_SAVE_CLIENT_PART_DONE) : nullptr;
        return made && *made;
#else
        return true;
#endif
    }
}

GUEST_HOOK(T_G_FinishSaveRequest)
{
    const be32* flags = GuestPtr<be32>(ctx.r3.u32 + T_SAVE_REQUEST_FLAGS);
    g_requestWrites = flags && (uint32_t(*flags) & T_SAVE_REQUEST_WRITE);
#ifdef T_SAVE_NAME_KEPT_IN_MEMORY
    const char* name = GuestPtr<char>(ctx.r3.u32);   // the request begins with the save's name
    g_keptInMemory = name && !std::strncmp(name, T_SAVE_NAME_KEPT_IN_MEMORY, sizeof(T_SAVE_NAME_KEPT_IN_MEMORY) - 1);
#endif
    GUEST_ORIG(T_G_FinishSaveRequest)(ctx, base);
    g_requestWrites = false;
}

GUEST_HOOK(T_SaveMemory_Commit)
{
    const uint32_t save = ctx.r3.u32;
    GUEST_ORIG(T_SaveMemory_Commit)(ctx, base);
    // 1 is a save committed; 0 is a handle that was not waiting for it.
    if (ctx.r3.u32 != 1) return;
    // Not a save this runtime writes (the title writes it itself, or it
    // stays in memory): the file of an earlier commit that is still waiting
    // is not wanted either, this is the newest save.
    bool mine = !g_requestWrites;
#ifdef T_SAVE_NAME_KEPT_IN_MEMORY
    if (g_keptInMemory) mine = false;
#endif
    static const bool leaveToTitle = env::Flag("MW2_NO_CHECKPOINT_WRITE");
    if (leaveToTitle) mine = false;
    if (!mine)
    {
        g_gate.Clear();
        return;
    }
    if (!g_gate.Commit(save, Whole(save)))
    {
        LOGK("content: a checkpoint was committed before the client's half of the save was made; its file waits for it");
        return;
    }
    LOGK("content: a checkpoint was committed; writing it to the save device");
    console::RunNow("savegame_lastcommit");
}

#ifdef T_CL_SaveClientPart
// The client's frame has made its half of the newest save: the file of a
// checkpoint that waited for it is whole now.
GUEST_HOOK(T_CL_SaveClientPart)
{
    GUEST_ORIG(T_CL_SaveClientPart)(ctx, base);
    const uint32_t waiting = g_gate.Waiting();
    if (!waiting || !g_gate.Made(Whole(waiting))) return;
    LOGK("content: the client's half of the checkpoint is made; writing it to the save device");
    console::RunNow("savegame_lastcommit");
}
#endif

#endif
