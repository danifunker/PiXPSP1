/*++

Module Name:

    vecnew.cpp

Abstract:

    operator new[] and operator delete[], which the C run-time DLL of XP exports
    and that of NT 4.0 lacks (msvcirt.dll, the old iostream library, calls them):
    XP's heap\new2.cpp and heap\delete2.cpp, the array forms through the scalar
    ones. The callbacks of the run-time checks those sources make (RTCCALLBACK)
    are empty in a free build and are left out.

--*/

#include <stdlib.h>
#include <new.h>

void * __cdecl operator new[] (size_t cb)
{
    return operator new(cb);
}

void __cdecl operator delete[] (void *p)
{
    operator delete(p);
}
