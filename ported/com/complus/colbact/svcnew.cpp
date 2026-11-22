//
// svcnew.cpp: new and delete of COM+ (inc\svcmem.h of the COM+ tree): the COM task allocator, as
// every COM+ DLL of XP SP1 has them. In the DLL itself, so that the CRT's do not take their place.
//

#include <windows.h>
#include <objbase.h>
#include "svcmem.h"

void * __stdcall operator new(size_t cb, enum ESafeness safeness)
{
    return safeness == Safe ? SafeMalloc(cb) : UnsafeMalloc(cb);
}

void * __cdecl operator new(size_t cb)
{
    return UnsafeMalloc(cb);
}

void __cdecl operator delete(void *pv)
{
    CoTaskMemFree(pv);
}
