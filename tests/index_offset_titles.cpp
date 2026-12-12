// Which titles have a draw's vertex index offset added to its vertices
// (T_INDEX_OFFSET, runtime/title.h): compiled once as each title and with
// what that title is to have (tests/CMakeLists.txt), so a title that gains or
// loses the offset by an edit to the table does not build. The titles that
// shipped before the offset was read keep the published build's draw path;
// a title brought up with it draws by it. Run, the file answers by its exit
// code, so that ctest lists each title.
//
// The definitions are a title's own as the top CMakeLists.txt gives them,
// made here: built from the top, this file comes with those of the title
// being built.
#undef MW3_TITLE
#undef COD4_TITLE
#undef AW_TITLE
#undef BO3_TITLE
#if defined(INDEX_AS_MW3) || defined(INDEX_AS_COD4) || defined(INDEX_AS_AW) || defined(INDEX_AS_BO3)
#define MW3_TITLE 1
#endif
#ifdef INDEX_AS_COD4
#define COD4_TITLE 1
#endif
#ifdef INDEX_AS_AW
#define AW_TITLE 1
#endif
#ifdef INDEX_AS_BO3
#define BO3_TITLE 1
#endif
#include "title.h"

#ifndef INDEX_EXPECT_OFFSET
#error "INDEX_EXPECT_OFFSET is the value this title's T_INDEX_OFFSET is to have"
#endif
static_assert(T_INDEX_OFFSET == INDEX_EXPECT_OFFSET,
              "this title's T_INDEX_OFFSET is not what tests/CMakeLists.txt says it is to be");

#include <cstdio>

int main()
{
    std::printf("T_INDEX_OFFSET is %d (expected %d)\n", T_INDEX_OFFSET, INDEX_EXPECT_OFFSET);
    return T_INDEX_OFFSET == INDEX_EXPECT_OFFSET ? 0 : 1;
}
