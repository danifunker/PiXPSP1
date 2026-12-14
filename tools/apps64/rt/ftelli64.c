/* _ftelli64 of the C run-time of Visual C++ 2005 and later, on fgetpos (fseeki64.c). Declared in a64c99.h. */
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <errno.h>
#include <wchar.h>
__int64 __cdecl _ftelli64(FILE *f)
{
    fpos_t p;
    return fgetpos(f, &p) ? -1 : (__int64)p;
}
