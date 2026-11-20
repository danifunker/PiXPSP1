/*
 * The bounds-checked functions of the headers of today (strcpy_s and its kin), which msvcrt.dll of
 * the system does not have. A buffer too small gives ERANGE and an empty string, as there; the
 * invalid parameter handler of the newer run-time is not called (there is none).
 */
#include "xpcrt.h"

#define COPY_S(name, CH) \
int __cdecl name(CH *dest, size_t size, const CH *src) \
{ \
    size_t i; \
    if (dest == NULL || size == 0) return XP_EINVAL; \
    if (src == NULL) { dest[0] = 0; return XP_EINVAL; } \
    for (i = 0; i < size; i++) { if ((dest[i] = src[i]) == 0) return 0; } \
    dest[0] = 0; \
    return XP_ERANGE; \
}

#define CAT_S(name, CH) \
int __cdecl name(CH *dest, size_t size, const CH *src) \
{ \
    size_t i, at; \
    if (dest == NULL || size == 0) return XP_EINVAL; \
    if (src == NULL) { dest[0] = 0; return XP_EINVAL; } \
    for (at = 0; at < size && dest[at]; at++) ; \
    if (at == size) { dest[0] = 0; return XP_EINVAL; } \
    for (i = 0; at + i < size; i++) { if ((dest[at + i] = src[i]) == 0) return 0; } \
    dest[0] = 0; \
    return XP_ERANGE; \
}

/* (count characters at most; _TRUNCATE, (size_t)-1: as many as fit, 80 (STRUNCATE) when cut) */
#define NCOPY_S(name, CH) \
int __cdecl name(CH *dest, size_t size, const CH *src, size_t count) \
{ \
    size_t i; \
    if (dest == NULL || size == 0) return XP_EINVAL; \
    if (src == NULL) { dest[0] = 0; return XP_EINVAL; } \
    for (i = 0; i < size; i++) { \
        if (i == count) { dest[i] = 0; return 0; } \
        if ((dest[i] = src[i]) == 0) return 0; \
    } \
    if (count == (size_t)-1) { dest[size - 1] = 0; return 80; } \
    dest[0] = 0; \
    return XP_ERANGE; \
}

#define NCAT_S(name, CH) \
int __cdecl name(CH *dest, size_t size, const CH *src, size_t count) \
{ \
    size_t i, at; \
    if (dest == NULL || size == 0) return XP_EINVAL; \
    if (src == NULL) { dest[0] = 0; return XP_EINVAL; } \
    for (at = 0; at < size && dest[at]; at++) ; \
    if (at == size) { dest[0] = 0; return XP_EINVAL; } \
    for (i = 0; at + i < size; i++) { \
        if (i == count) { dest[at + i] = 0; return 0; } \
        if ((dest[at + i] = src[i]) == 0) return 0; \
    } \
    if (count == (size_t)-1) { dest[size - 1] = 0; return 80; } \
    dest[0] = 0; \
    return XP_ERANGE; \
}

#define TOK_S(name, CH) \
CH * __cdecl name(CH *string, const CH *delimiters, CH **context) \
{ \
    CH *start; \
    const CH *d; \
    if (delimiters == NULL || context == NULL || (string == NULL && *context == NULL)) return NULL; \
    if (string == NULL) string = *context; \
    for (; *string; string++) { for (d = delimiters; *d && *d != *string; d++) ; if (*d == 0) break; } \
    if (*string == 0) { *context = string; return NULL; } \
    start = string; \
    for (; *string; string++) { \
        for (d = delimiters; *d && *d != *string; d++) ; \
        if (*d) { *string++ = 0; break; } \
    } \
    *context = string; \
    return start; \
}

#define LEN_S(name, CH) \
size_t __cdecl name(const CH *string, size_t max) \
{ \
    size_t n; \
    if (string == NULL) return 0; \
    for (n = 0; n < max && string[n]; n++) ; \
    return n; \
}

COPY_S(strcpy_s, char)
COPY_S(wcscpy_s, xwchar)
CAT_S(strcat_s, char)
CAT_S(wcscat_s, xwchar)
NCOPY_S(strncpy_s, char)
NCOPY_S(wcsncpy_s, xwchar)
NCAT_S(strncat_s, char)
NCAT_S(wcsncat_s, xwchar)
TOK_S(strtok_s, char)
TOK_S(wcstok_s, xwchar)
LEN_S(strnlen, char)
LEN_S(wcsnlen, xwchar)

int __cdecl memcpy_s(void *dest, size_t size, const void *src, size_t count)
{
    size_t i;

    if (count == 0) return 0;
    if (dest == NULL) return XP_EINVAL;
    if (src == NULL || size < count) {
        for (i = 0; i < size; i++) ((char *)dest)[i] = 0;
        return src == NULL ? XP_EINVAL : XP_ERANGE;
    }

    for (i = 0; i < count; i++) ((char *)dest)[i] = ((const char *)src)[i];
    return 0;
}

int __cdecl memmove_s(void *dest, size_t size, const void *src, size_t count)
{
    size_t i;
    char *d = (char *)dest;
    const char *s = (const char *)src;

    if (count == 0) return 0;
    if (dest == NULL || src == NULL) return XP_EINVAL;
    if (size < count) return XP_ERANGE;
    if (d < s) { for (i = 0; i < count; i++) d[i] = s[i]; }
    else { for (i = count; i > 0; i--) d[i - 1] = s[i - 1]; }
    return 0;
}

/* numbers to text: the longest is 64 binary digits, a sign and the terminator */
static int xp_number_out(char *buffer, size_t size, const char *text)
{
    size_t i;

    if (buffer == NULL || size == 0) return XP_EINVAL;
    for (i = 0; i < size; i++) { if ((buffer[i] = text[i]) == 0) return 0; }
    buffer[0] = 0;
    return XP_ERANGE;
}

int __cdecl _itoa_s(int value, char *buffer, size_t size, int radix)
{
    char text[66];

    if (radix < 2 || radix > 36) { if (buffer != NULL && size != 0) buffer[0] = 0; return XP_EINVAL; }
    return xp_number_out(buffer, size, _itoa(value, text, radix));
}

int __cdecl _ltoa_s(long value, char *buffer, size_t size, int radix)
{
    char text[66];

    if (radix < 2 || radix > 36) { if (buffer != NULL && size != 0) buffer[0] = 0; return XP_EINVAL; }
    return xp_number_out(buffer, size, _ltoa(value, text, radix));
}

int __cdecl _ultoa_s(unsigned long value, char *buffer, size_t size, int radix)
{
    char text[66];

    if (radix < 2 || radix > 36) { if (buffer != NULL && size != 0) buffer[0] = 0; return XP_EINVAL; }
    return xp_number_out(buffer, size, _ultoa(value, text, radix));
}

int __cdecl _i64toa_s(__int64 value, char *buffer, size_t size, int radix)
{
    char text[66];

    if (radix < 2 || radix > 36) { if (buffer != NULL && size != 0) buffer[0] = 0; return XP_EINVAL; }
    return xp_number_out(buffer, size, _i64toa(value, text, radix));
}

int __cdecl _ui64toa_s(unsigned __int64 value, char *buffer, size_t size, int radix)
{
    char text[66];

    if (radix < 2 || radix > 36) { if (buffer != NULL && size != 0) buffer[0] = 0; return XP_EINVAL; }
    return xp_number_out(buffer, size, _ui64toa(value, text, radix));
}

int __cdecl strerror_s(char *buffer, size_t size, int error)
{
    return xp_number_out(buffer, size, strerror(error));
}

int __cdecl getenv_s(size_t *needed, char *buffer, size_t size, const char *name)
{
    const char *value;
    size_t n;

    if (needed == NULL || name == NULL || (buffer == NULL && size != 0)) return XP_EINVAL;
    value = getenv(name);
    if (value == NULL) { *needed = 0; if (size != 0) buffer[0] = 0; return 0; }
    for (n = 0; value[n]; n++) ;
    *needed = n + 1;
    if (n + 1 > size) return XP_ERANGE;
    for (n = 0; (buffer[n] = value[n]) != 0; n++) ;
    return 0;
}

int __cdecl _dupenv_s(char **buffer, size_t *count, const char *name)
{
    const char *value;
    size_t n;

    if (buffer == NULL || name == NULL) return XP_EINVAL;
    *buffer = NULL;
    if (count != NULL) *count = 0;
    value = getenv(name);
    if (value == NULL) return 0;
    for (n = 0; value[n]; n++) ;
    *buffer = (char *)malloc(n + 1);
    if (*buffer == NULL) return 12;                 /* ENOMEM */
    for (n = 0; ((*buffer)[n] = value[n]) != 0; n++) ;
    if (count != NULL) *count = n + 1;
    return 0;
}

/* the parts of a path, each into a buffer with its size (_MAX_PATH long at most in between) */
int __cdecl _splitpath_s(const char *path, char *drive, size_t drive_size, char *dir, size_t dir_size,
                         char *name, size_t name_size, char *ext, size_t ext_size)
{
    char d[4], r[256], n[256], e[256];
    int error = 0, one;

    if (path == NULL) return XP_EINVAL;
    _splitpath(path, d, r, n, e);
    if (drive != NULL && (one = xp_number_out(drive, drive_size, d)) != 0) error = one;
    if (dir != NULL && (one = xp_number_out(dir, dir_size, r)) != 0) error = one;
    if (name != NULL && (one = xp_number_out(name, name_size, n)) != 0) error = one;
    if (ext != NULL && (one = xp_number_out(ext, ext_size, e)) != 0) error = one;
    return error;
}

int __cdecl _makepath_s(char *path, size_t size, const char *drive, const char *dir, const char *name, const char *ext)
{
    char whole[4 + 256 + 256 + 256 + 4];
    size_t total = 0, n;
    const char *part[4];
    int i;

    /* (the lengths first: _makepath has no bound) */
    part[0] = drive; part[1] = dir; part[2] = name; part[3] = ext;
    for (i = 0; i < 4; i++) { if (part[i] != NULL) { for (n = 0; part[i][n]; n++) ; total += n; } }
    if (path == NULL || size == 0) return XP_EINVAL;
    if (total + 4 > sizeof(whole)) { path[0] = 0; return XP_ERANGE; }
    _makepath(whole, drive, dir, name, ext);
    return xp_number_out(path, size, whole);
}
