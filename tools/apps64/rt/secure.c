/* secure.c: the few "secure" functions of the C run-time of Visual C++ 2005 and later that programs written for
   it call and msvcrt.dll of XP has not: each on the function XP has, with the error the later one returns. */
#include <stdio.h>
#include <errno.h>
#include <wchar.h>

int __cdecl fopen_s(FILE **f, const char *name, const char *mode)
{
    if (!f || !name || !mode) return EINVAL;
    *f = fopen(name, mode);
    return *f ? 0 : (errno ? errno : ENOENT);
}

int __cdecl _wfopen_s(FILE **f, const wchar_t *name, const wchar_t *mode)
{
    if (!f || !name || !mode) return EINVAL;
    *f = _wfopen(name, mode);
    return *f ? 0 : (errno ? errno : ENOENT);
}
