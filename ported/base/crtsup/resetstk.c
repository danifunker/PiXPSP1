/*++

Module Name:

    resetstk.c

Abstract:

    _resetstkoflw of XP's C run-time (base\crts\crtw32\heap\resetstk.c), compiled as it is. The
    public malloc.h of XP still declares it as returning nothing, as the run-time before it did,
    where the source (and the run-time's own header) return whether the guard page was restored:
    the public declaration is read under another name so that the source's definition stands.

--*/

#define _resetstkoflw _resetstkoflw_public
#include <malloc.h>
#undef _resetstkoflw

#include "..\crts\crtw32\heap\resetstk.c"

//
// And the pointer through which an image compiled for the run-time DLL (_DLL: malloc.h declares it
// dllimport) calls it, __imp__resetstkoflw, the import msvcrt.dll of XP gives it and that of NT 4.0
// cannot: mscandui.dll of windows\advcore\ctf, after a stack overflow in its candidate list.
//

int (__cdecl *__imp__resetstkoflw)(void) = _resetstkoflw;
