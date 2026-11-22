//
// es.h: the common header of es.dll, COM+ Events of Windows XP SP1 (the EventSystem service and its
// in-process objects), reconstructed from the x86 es.dll of the SP1 CD (no tree has its source,
// d:\nt\com\com1x\src\events). Every source of the DLL includes it first (the precompiled header).
//

#ifndef _ES_H_
#define _ES_H_

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include <windows.h>
#include <ole2.h>
#include <oleauto.h>
#include <olectl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <malloc.h>
#include <limits.h>

#include <eventsys.h>           // the public interfaces (public\sdk\inc)
#include "eventsys2.h"          // their COM+ 1.5 additions (eventsys2.idl, made here)
#include "estier2.h"            // the interfaces between the tiers (estier2.idl, made here)

#include "esdebug.h"            // failures, assertions, exceptions, event log
#include "mfscstring.h"         // CString
#include "mfstempl.h"           // CArray, CList, CMap, CPlex
#include "utsem.h"              // CSemExclusive, CLock, UTSemReadWrite
#include "esshared.h"           // the helpers shared by the tiers

// es.dll allocates its objects on the COM task allocator (operator new and delete, 76b7cf80 and
// 76b7cf8b, are CoTaskMemAlloc and CoTaskMemFree): esmem.cpp.

#endif // _ES_H_
