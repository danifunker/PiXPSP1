/* a64c99.h of the ARM64 kit (tools/apps64): the C99 functions XP's msvcrt.dll has not under these names, which the
   kit's a64rt.lib defines (rt/c99io.c). For a program that wants their declarations: -FIa64c99.h. */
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
#ifdef __cplusplus
}
#endif
#endif
