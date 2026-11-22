//
// svcmem.cpp: the allocation of COM+ (inc\svcmem.h of the COM+ tree, which no tree has, and the
// csecutil/tslist objects of the published util.lib that carry its functions). Written after the
// x86 XP SP1 binaries. new and delete are the COM task allocator; the safe allocation fails fast.
//

#include <windows.h>
#include <objbase.h>
#include "svcerr.h"
#include "svcmem.h"

void * __stdcall UnsafeMalloc(size_t ulcBytes)
{
    return CoTaskMemAlloc(ulcBytes);
}

void * __stdcall SafeMalloc(size_t cb)
{
    void *pv = CoTaskMemAlloc(cb);
    if (pv == NULL) {
        FAILFAST_LASTERROR(L"Out of memory");
    }

    return pv;
}

void __stdcall SafeFree(void *pv)
{
    CoTaskMemFree(pv);
}

void __stdcall UnsafeFree(void *pv)
{
    CoTaskMemFree(pv);
}

//
// (operator new and delete are in each DLL, svcnew.cpp: the CRT of the link would otherwise
// provide its own before this library is searched.)
//
