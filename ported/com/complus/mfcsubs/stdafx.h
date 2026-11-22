//
// stdafx.h: what the MFC 4.2 sources MfcSubs.dll is built from (strcore.cpp, strex.cpp,
// array_s.cpp, map_sp.cpp, plex.cpp: the edits of VC98\MFC\SRC in this directory) take of MFC's
// headers, in place of MFC's own stdafx.h: the classes of mfcsubs.h, exported, and the macros
// of a release build of MFC (afx.h, afxver_.h), which MfcSubs.dll is: no assertions, no tracing.
//

#ifndef _MFCSUBS_STDAFX_H_
#define _MFCSUBS_STDAFX_H_

#define _MFCSUBS_IMPL
#include "mfcsubs.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

// (afx.h of a release build)
#define ASSERT(f)               ((void)0)
#define VERIFY(f)               ((void)(f))
#define ASSERT_VALID(pOb)       ((void)0)
#define ASSERT_KINDOF(c, p)     ((void)0)
#define TRACE0(sz)
#define TRACE1(sz, p1)
#define DEBUG_NEW               new
#ifndef PASCAL
#define PASCAL                  __stdcall
#endif
#ifndef FASTCALL
#define FASTCALL                __fastcall
#endif

// (afxver_.h)
#define AFX_STATIC              static
#define AFX_STATIC_DATA         static
#define AFX_DATADEF
#define AFX_COMDAT              __declspec(selectany)

#ifndef min
#define min(a,b)    (((a) < (b)) ? (a) : (b))
#endif
#ifndef max
#define max(a,b)    (((a) > (b)) ? (a) : (b))
#endif

// The conversion helpers of strcore.cpp (afx.h declares them)
int AFX_CDECL _wcstombsz(char* mbstr, const wchar_t* wcstr, size_t count);
int AFX_CDECL _mbstowcsz(wchar_t* wcstr, const char* mbstr, size_t count);

// afxChNil (strcore.cpp; MfcSubs does not export it)
extern TCHAR afxChNil;

#endif // _MFCSUBS_STDAFX_H_
