/* a64wcdu.h: put before every source of the user-mode build (build-app.sh, -FI): the secure forms of the C
   run-time WinCDEmu and BazisLib call, in the forms they call them (the template forms for an array among
   them), on what XP's msvcrt.dll has; the C run-time of Visual C++ 2005 on has them, XP's has not. And the
   ATL they build with is XP's ATL 3.0, which has no secure forms of its own: _SECURE_ATL 0. */
#pragma once
#define _SECURE_ATL 0
/* (the strings of the RPC run-time, as the SDK of Vista on names them) */
typedef unsigned short *RPC_WSTR;
typedef unsigned char *RPC_CSTR;
/* (the annotations of rpcsal.h, of the SDK of Vista on; vmnt's own declaration of the taskbar interface of
   Windows 7 has them) */
#ifndef __RPC__in
#define __RPC__in
#define __RPC__in_opt
#define __RPC__in_opt_string
#define __RPC__in_ecount_full(size)
#endif
#ifndef SE_PRIVILEGE_REMOVED
#define SE_PRIVILEGE_REMOVED 0x00000004L
#endif
/* (sal.h: the annotations of the SDK of Vista on, __in_opt and the rest, that WinCDEmu's headers use) */
#include <sal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#ifndef _countof
#define _countof(a) (sizeof(a) / sizeof((a)[0]))
#endif
#ifndef _TRUNCATE
#define _TRUNCATE ((size_t)-1)
#endif
#ifdef __cplusplus
/* (count is how many characters at most, _TRUNCATE as many as fit; the result always ends in a nul) */
inline int a64_vsnwprintf_s(wchar_t *b, size_t size, size_t count, const wchar_t *f, va_list a)
{
    if (!b || !size)
        return -1;
    size_t n = count == _TRUNCATE || count >= size ? size - 1 : count;
    int r = _vsnwprintf(b, n, f, a);
    if (r < 0 || (size_t)r >= n) {
        b[n] = 0;
        return r < 0 || count == _TRUNCATE ? -1 : r;
    }
    return r;
}
inline int a64_vsnprintf_s(char *b, size_t size, size_t count, const char *f, va_list a)
{
    if (!b || !size)
        return -1;
    size_t n = count == _TRUNCATE || count >= size ? size - 1 : count;
    int r = _vsnprintf(b, n, f, a);
    if (r < 0 || (size_t)r >= n) {
        b[n] = 0;
        return r < 0 || count == _TRUNCATE ? -1 : r;
    }
    return r;
}
inline int _snwprintf_s(wchar_t *b, size_t size, size_t count, const wchar_t *f, ...)
{ va_list a; va_start(a, f); int r = a64_vsnwprintf_s(b, size, count, f, a); va_end(a); return r; }
template <size_t N> inline int _snwprintf_s(wchar_t (&b)[N], size_t count, const wchar_t *f, ...)
{ va_list a; va_start(a, f); int r = a64_vsnwprintf_s(b, N, count, f, a); va_end(a); return r; }
inline int _snprintf_s(char *b, size_t size, size_t count, const char *f, ...)
{ va_list a; va_start(a, f); int r = a64_vsnprintf_s(b, size, count, f, a); va_end(a); return r; }
template <size_t N> inline int _snprintf_s(char (&b)[N], size_t count, const char *f, ...)
{ va_list a; va_start(a, f); int r = a64_vsnprintf_s(b, N, count, f, a); va_end(a); return r; }
inline int wcsncat_s(wchar_t *d, size_t size, const wchar_t *s, size_t count)
{
    size_t l = wcslen(d), m = wcslen(s);
    if (count != _TRUNCATE && count < m)
        m = count;
    if (l + m >= size)
        return 34;
    wcsncat(d, s, m);
    return 0;
}
template <size_t N> inline int wcsncat_s(wchar_t (&d)[N], const wchar_t *s, size_t count) { return wcsncat_s(d, N, s, count); }
inline int wcscat_s(wchar_t *d, size_t size, const wchar_t *s) { return wcsncat_s(d, size, s, _TRUNCATE); }
template <size_t N> inline int wcscat_s(wchar_t (&d)[N], const wchar_t *s) { return wcsncat_s(d, N, s, _TRUNCATE); }
inline int _itoa_s(int v, char *b, size_t size, int radix)
{
    char t[34];
    _itoa(v, t, radix);
    if (!b || strlen(t) >= size)
        return 34;
    strcpy(b, t);
    return 0;
}
/* (std::move of C++11, which the C++ library of XP (of Visual C++ 7) has not: the compiler has the rvalue
   references, and std::remove_reference comes with the kit's initializer_list) */
#include <initializer_list>
namespace std {
template <class T> inline typename remove_reference<T>::type &&move(T &&t) { return static_cast<typename remove_reference<T>::type &&>(t); }
}
#ifdef _UNICODE
#define _sntprintf_s _snwprintf_s
#define _tcsncat_s   wcsncat_s
#define _tcscat_s    wcscat_s
/* (no %s nor %c among the formats it is called with: nothing for the sizes the secure form takes after them) */
#define _stscanf_s   swscanf
#endif
#endif
