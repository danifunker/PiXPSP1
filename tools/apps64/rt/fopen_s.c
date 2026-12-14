/* fopen_s of the C run-time of Visual C++ 2005 and later, on fopen. Declared in a64c99.h. */
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <errno.h>
#include <wchar.h>
int __cdecl fopen_s(FILE **f, const char *name, const char *mode)
{
    if (!f || !name || !mode) return EINVAL;
    *f = fopen(name, mode);
    return *f ? 0 : (errno ? errno : ENOENT);
}
