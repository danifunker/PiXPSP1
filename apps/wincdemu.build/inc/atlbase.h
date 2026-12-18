/* atlbase.h: XP's own ATL 3.0 (the kit's atl30), and for a COM server of WinCDEmu, which is written for the
   module classes of ATL 7 on, those classes on ATL 3.0 (a64atl7.h): build-app.sh defines A64_ATL7_DLL or
   A64_ATL7_EXE for its two servers. */
#pragma once
/* (Winsock 2 before it: ATL 3.0 brings in windows.h whole, and with it Winsock 1, which BazisLib, including
   winsock2.h after, then collides with) */
#include <winsock2.h>
#include <atl30/atlbase.h>
#if defined(A64_ATL7_DLL) || defined(A64_ATL7_EXE)
#include "a64atl7.h"
#endif
#ifdef A64_ATL7_DLL
/* (the Explorer extension: IContextMenu and IShellExtInit, which the SDK of Vista on declares in shobjidl.h, which
   its MIDL header brings in; XP in shlobj.h. And the names of the item ID lists of that SDK) */
#include <shlobj.h>
/* (__uuidof of them, which ATL's COM map asks for: XP's shlobj.h gives them no uuid; IID_IContextMenu,
   IID_IShellExtInit) */
struct __declspec(uuid("000214e4-0000-0000-c000-000000000046")) IContextMenu;
struct __declspec(uuid("000214e8-0000-0000-c000-000000000046")) IShellExtInit;
#ifndef PCIDLIST_ABSOLUTE
#define PCIDLIST_ABSOLUTE LPCITEMIDLIST
#endif
#ifndef __out_awcount
#define __out_awcount(expr, size)
#endif
#endif
