/* atoll of C99, on msvcrt.dll's _atoi64. Declared in a64c99.h. */
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <errno.h>
#include <wchar.h>
long long __cdecl atoll(const char *s) { return _atoi64(s); }
