// The lists of known_pipelines.h, a title each: what tools/known_pipelines.py
// wrote from the logs of runs of the title on the devices named in the list.
// Each line of a list is two program names (hashes of microcode) and six
// numbers of state, and a seventh where the runs drew it only with the sun's
// shadows on (kShadowsOnly); a list's heading says which runs it is of.
//
// Which title's list a build carries is its executable's, as CMakeLists.txt
// defines it: every title but Modern Warfare 2 is built with MW3_TITLE, and
// Ghosts with AW_TITLE as well, so a title's own name is asked first.
#include "known_pipelines.h"

#include <iterator>

namespace
{
    constexpr vk::known::Pipeline kList[] = {
#if defined(BO1_TITLE) && defined(BO1_TITLE_MP)
#include "known_bo1mp.inc"
#elif defined(BO1_TITLE)
#include "known_bo1.inc"
#elif defined(COD4_TITLE) && defined(COD4_TITLE_MP)
#include "known_cod4mp.inc"
#elif defined(COD4_TITLE)
#include "known_cod4.inc"
#elif defined(BO3_TITLE) && defined(BO3_TITLE_ZM)
#include "known_bo3zm.inc"
#elif defined(AW_TITLE) && !defined(AW_TITLE_MP) && !defined(GHOSTS_TITLE)
#include "known_aw.inc"
#elif defined(MW3_TITLE) && defined(MW3_TITLE_MP) && !defined(AW_TITLE) && !defined(BO3_TITLE) && \
    !defined(GHOSTS_TITLE) && !defined(WAW_TITLE)
#include "known_mw3mp.inc"
#elif defined(MW3_TITLE) && !defined(AW_TITLE) && !defined(BO3_TITLE) && !defined(GHOSTS_TITLE) && !defined(WAW_TITLE)
#include "known_mw3.inc"
#endif
        // The array's end, not a pipeline: a title without a list has it alone.
        {},
    };
}

std::span<const vk::known::Pipeline> vk::known::List() { return { kList, std::size(kList) - 1 }; }

vk::known::Title vk::known::ThisTitle()
{
#if defined(BO1_TITLE) && defined(BO1_TITLE_MP)
    return Title::BlackOpsMultiplayer;
#elif defined(BO1_TITLE)
    return Title::BlackOps;
#elif defined(COD4_TITLE) && defined(COD4_TITLE_MP)
    return Title::CallOfDuty4Multiplayer;
#elif defined(COD4_TITLE)
    return Title::CallOfDuty4;
#elif defined(BO3_TITLE) && defined(BO3_TITLE_ZM)
    return Title::BlackOps3Zombies;
#elif defined(AW_TITLE) && !defined(AW_TITLE_MP) && !defined(GHOSTS_TITLE)
    return Title::AdvancedWarfare;
#elif defined(MW3_TITLE) && defined(MW3_TITLE_MP) && !defined(AW_TITLE) && !defined(BO3_TITLE) && \
    !defined(GHOSTS_TITLE) && !defined(WAW_TITLE)
    return Title::ModernWarfare3Multiplayer;
#elif defined(MW3_TITLE) && !defined(AW_TITLE) && !defined(BO3_TITLE) && !defined(GHOSTS_TITLE) && !defined(WAW_TITLE)
    return Title::ModernWarfare3;
#else
    return Title::None;
#endif
}
