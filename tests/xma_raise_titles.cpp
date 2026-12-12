// Which titles give a thread that kicks the XMA decoder Android's audio
// priority (T_XMA_KICK_RAISES, runtime/title.h): compiled once as each title
// and with what that title is to have (tests/CMakeLists.txt), so a title that
// gains or loses the raise by an edit to the table does not build. The raise
// is for XAudio2's own threads, which do little but feed the mixer; a title
// that kicks the decoder from the threads that make its frame is left at the
// game thread's priority, or its frame threads run ahead of the ring
// consumer and the recorder they wait for. Run, the file answers by its exit
// code, so that ctest lists each title.
//
// The definitions are a title's own as the top CMakeLists.txt gives them,
// made here: built from the top, this file comes with those of the title
// being built.
#undef MW3_TITLE
#undef COD4_TITLE
#undef AW_TITLE
#undef BO3_TITLE
#if defined(XMA_AS_MW3) || defined(XMA_AS_COD4) || defined(XMA_AS_AW) || defined(XMA_AS_BO3)
#define MW3_TITLE 1
#endif
#ifdef XMA_AS_COD4
#define COD4_TITLE 1
#endif
#ifdef XMA_AS_AW
#define AW_TITLE 1
#endif
#ifdef XMA_AS_BO3
#define BO3_TITLE 1
#endif
#include "title.h"

#ifndef XMA_EXPECT_RAISES
#error "XMA_EXPECT_RAISES is the value this title's T_XMA_KICK_RAISES is to have"
#endif
static_assert(T_XMA_KICK_RAISES == XMA_EXPECT_RAISES,
              "this title's T_XMA_KICK_RAISES is not what tests/CMakeLists.txt says it is to be");

#include <cstdio>

int main()
{
    std::printf("T_XMA_KICK_RAISES is %d (expected %d)\n", T_XMA_KICK_RAISES, XMA_EXPECT_RAISES);
    return T_XMA_KICK_RAISES == XMA_EXPECT_RAISES ? 0 : 1;
}
