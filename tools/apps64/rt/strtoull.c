/* strtoull of C99, on msvcrt.dll's _strtoui64. Declared in a64c99.h. */
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <errno.h>
#include <wchar.h>
unsigned long long __cdecl strtoull(const char *s, char **end, int base) { return _strtoui64(s, end, base); }
