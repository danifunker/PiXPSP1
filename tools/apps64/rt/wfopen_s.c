/* _wfopen_s of the C run-time of Visual C++ 2005 and later, on _wfopen. Declared in a64c99.h. */
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <errno.h>
#include <wchar.h>
int __cdecl _wfopen_s(FILE **f, const wchar_t *name, const wchar_t *mode)
{
    if (!f || !name || !mode) return EINVAL;
    *f = _wfopen(name, mode);
    return *f ? 0 : (errno ? errno : ENOENT);
}
