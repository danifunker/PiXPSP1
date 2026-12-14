/* c99io.c: the C99 functions of formatted output that msvcrt.dll of XP has only by its own names (_vsnprintf,
   which does not end a string that fills the buffer and returns -1 when it does not fit): vsnprintf and snprintf
   as C99 has them, the length the whole would have, the buffer always ended. Declared in a64c99.h. */
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>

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

int __cdecl snprintf(char *buf, size_t n, const char *fmt, ...)
{
    va_list ap;
    int r;
    va_start(ap, fmt);
    r = vsnprintf(buf, n, fmt, ap);
    va_end(ap);
    return r;
}

long long __cdecl strtoll(const char *s, char **end, int base) { return _strtoi64(s, end, base); }
unsigned long long __cdecl strtoull(const char *s, char **end, int base) { return _strtoui64(s, end, base); }
long long __cdecl atoll(const char *s) { return _atoi64(s); }
