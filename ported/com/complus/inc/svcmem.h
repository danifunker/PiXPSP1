//
// svcmem.h: the memory allocation of COM+ (com1x\src\inc\svcmem.h of the COM+ tree, which no tree
// has; written after the x86 XP SP1 binaries and the symbols of the published util.lib,
// public\internal\com\lib\i386). Everything comes from the COM task allocator; the "safe"
// allocation fails fast (logs and ends the process) when there is no memory.
//

#ifndef _SVCMEM_H_
#define _SVCMEM_H_

#include <objbase.h>

enum ESafeness { Safe, Unsafe };

void * __stdcall UnsafeMalloc(size_t ulcBytes);
void * __stdcall SafeMalloc(size_t cb);
void __stdcall SafeFree(void *pv);
void __stdcall UnsafeFree(void *pv);

void * __stdcall operator new(size_t cb, enum ESafeness safeness);
void * __cdecl operator new(size_t cb);
void __cdecl operator delete(void *pv);

#endif
