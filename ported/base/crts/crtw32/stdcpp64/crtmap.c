/*++

Module Name:

    crtmap.c

Abstract:

    __crtLCMapStringA and __crtLCMapStringW of XP's C run-time
    (base\crts\crtw32\misc: a_map.c, w_map.c), compiled as they are, as for one thread
    (crtstr.c).

--*/

#undef _MT

#include "..\misc\a_map.c"
#undef USE_W
#undef USE_A
#undef NOT_YET_TESTED
#include "..\misc\w_map.c"

//
// __ansicp and __convertcp, which they call (misc\convrtcp.c).
//

#include "..\misc\convrtcp.c"
