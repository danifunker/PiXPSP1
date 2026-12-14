/* strtoll of C99, on msvcrt.dll's _strtoi64. Declared in a64c99.h. */
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <errno.h>
#include <wchar.h>
long long __cdecl strtoll(const char *s, char **end, int base) { return _strtoi64(s, end, base); }
