/* a64c99.h of the ARM64 kit (tools/apps64): the C99 functions (and fopen_s, _wfopen_s, _fseeki64, _ftelli64) that msvcrt.dll of XP has not, which the
   kit's a64rt.lib defines (rt/, a function to a file). For a program that wants their declarations: -FIa64c99.h. */
#ifndef _A64C99_H
#define _A64C99_H
#include <stdio.h>
#include <stdarg.h>
#ifdef __cplusplus
extern "C" {
#endif
int __cdecl vsnprintf(char *, size_t, const char *, va_list);
int __cdecl snprintf(char *, size_t, const char *, ...);
long long __cdecl strtoll(const char *, char **, int);
unsigned long long __cdecl strtoull(const char *, char **, int);
long long __cdecl atoll(const char *);
int __cdecl fopen_s(FILE **, const char *, const char *);
int __cdecl _wfopen_s(FILE **, const wchar_t *, const wchar_t *);
int __cdecl _fseeki64(FILE *, __int64, int);
__int64 __cdecl _ftelli64(FILE *);
#ifdef __cplusplus
}
#endif
#endif
