/*++

Module Name:

    crttime.c

Abstract:

    _Strftime, _Getdays, _Getmonths and _Gettnames of XP's C run-time
    (base\crts\crtw32\time\strftime.c), compiled as it is, with the time data
    of the "C" locale it defines: exports of XP's msvcrt.dll that msvcp60.dll
    calls and the run-time DLL of the port lacks (crtstate.cpp).

--*/

//
// (as for one thread: crtstr.c. __tzset is in crtstate.cpp; __ascii_stricmp is of string\stricmp.c, whose _stricmp is left to the DLL)
//

#undef _MT

#include "..\time\strftime.c"

#define _stricmp _stricmp_unused
#include "..\string\stricmp.c"
