/* _fseeki64 of the C run-time of Visual C++ 2005 and later: msvcrt.dll of XP has only fseek of a long and fsetpos,
   whose fpos_t is a 64-bit offset there. Declared in a64c99.h. */
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <errno.h>
#include <wchar.h>
int __cdecl _fseeki64(FILE *f, __int64 off, int origin)
{
    fpos_t p;
    if (origin == SEEK_CUR) {
        if (fgetpos(f, &p)) return -1;
        p += off;
    } else if (origin == SEEK_END) {
        if (fseek(f, 0, SEEK_END) || fgetpos(f, &p)) return -1;
        p += off;
    } else {
        p = off;
    }
    return fsetpos(f, &p) ? -1 : 0;
}
