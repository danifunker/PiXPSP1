/*++

Module Name:

    crtstr.c

Abstract:

    __crtCompareStringA/W and __crtLCMapStringA/W of XP's C run-time
    (base\crts\crtw32\misc: a_cmp.c, w_cmp.c, a_map.c, w_map.c), compiled as
    they are: exports of XP's msvcrt.dll that msvcp60.dll calls and the
    run-time DLL of the port lacks (crtstate.cpp).

--*/

//
// (as for one thread: with threads these sources read the locale of the thread out of the
// thread data of XP's run-time DLL, which the DLL of the port does not have; the locale here
// is the one of crtstate.cpp for all)
//

#undef _MT

#include "..\misc\a_cmp.c"
#undef USE_W
#undef USE_A
#undef NOT_YET_TESTED
#include "..\misc\w_cmp.c"
