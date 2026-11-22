//
// esmem.cpp: the allocation of es.dll's objects: operator new and delete on the COM task allocator,
// as es.dll has them (76b7cf80 / 76b7cf8b: CoTaskMemAlloc, CoTaskMemFree; new returns NULL when out
// of memory, and its callers check).
//

#include "es.h"

void* __cdecl operator new(size_t cb)
{
    return CoTaskMemAlloc(cb);
}

void __cdecl operator delete(void* pv)
{
    CoTaskMemFree(pv);
}

void* __cdecl operator new[](size_t cb)
{
    return CoTaskMemAlloc(cb);
}

void __cdecl operator delete[](void* pv)
{
    CoTaskMemFree(pv);
}
