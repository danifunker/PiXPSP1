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
