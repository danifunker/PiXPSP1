/* vsnprintf as C99 has it, on msvcrt.dll's _vsnprintf (which does not end a string that fills the buffer and
   returns -1 when it does not fit): the length the whole would have, the buffer always ended. One function to a
   file, so that a program with its own takes nothing else of a64rt.lib with it. Declared in a64c99.h. */
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <errno.h>
#include <wchar.h>
int __cdecl vsnprintf(char *buf, size_t n, const char *fmt, va_list ap)
{
    int r;
    if (n > 0) {
        r = _vsnprintf(buf, n, fmt, ap);
        if (r >= 0 && (size_t)r < n)
            return r;
        buf[n - 1] = 0;
    }
    return _vscprintf(fmt, ap);
}
