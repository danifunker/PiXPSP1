/*
 * PiXP: the private exports of usp10.dll that XP's language pack, lpk.dll, imports (usp10p.h of the XP
 * tree): its memory for the font caches and for the length of a call, and the notice that the language
 * pack is there. Wine has LpkPresent in gdi32 (a no-op) and leaves the others as stubs: Wine has no
 * lpk.dll. Not from Wine: written for this port (the functions are what their names and usp10p.h say).
 *
 * This file is in the public domain as far as the port is concerned; it is compiled into the usp10.dll
 * built of Wine's Uniscribe (GNU LGPL 2.1 or later).
 */

#include <stdarg.h>
#include "windef.h"
#include "winbase.h"
#include "winerror.h"

/* Used by LPK to disable cleanup at PROCESS_DETACH time: this Uniscribe frees nothing of a client's then. */
void WINAPI LpkPresent(void)
{
}

/* Long term memory, for caching font tables. */
HRESULT WINAPI UspAllocCache(int size, void **ppv)
{
    if (!ppv) return E_INVALIDARG;
    *ppv = HeapAlloc(GetProcessHeap(), 0, size > 0 ? size : 1);
    return *ppv ? S_OK : E_OUTOFMEMORY;
}

/* Short term memory, with a lifetime of no more than an API call. */
HRESULT WINAPI UspAllocTemp(int size, void **ppv)
{
    return UspAllocCache(size, ppv);
}

HRESULT WINAPI UspFreeMem(void *pv)
{
    if (pv) HeapFree(GetProcessHeap(), 0, pv);
    return S_OK;
}
