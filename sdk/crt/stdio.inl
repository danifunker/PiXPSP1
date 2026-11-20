/*
 * The formatted output and input of the Universal CRT (__stdio_common_v*), once for char and once
 * for wide characters (stdio.c): CH the character type, N(name) the name of a helper for it, P_* the
 * names of the functions made,
 * and the functions of msvcrt.dll underneath: VFPRINTF, VSNPRINTF, FSCANF, SSCANF.
 */

/*
 * A format of today as msvcrt.dll reads it: "ll" and "j" are "I64" there; "z", "t" and "I" (a size,
 * 32 bits here) and "I32" are nothing; "hh" is "h" (the argument is an int either way; what is
 * printed is that of a short); "F" is "f". Returns the format itself when it has none of these,
 * else one from malloc (*made set), or NULL without memory.
 */
static const CH *N(xp_format)(const CH *format, int *made)
{
    const CH *p;
    CH *out, *o;
    size_t len = 0;
    int need = 0;

    *made = 0;
    for (p = format; *p; p++, len++) {
        if (*p == '%') {
            if (p[1] == '%') { p++; len++; continue; }
            need = 1;
        }
    }

    if (!need) {
        return format;
    }

    out = (CH *)malloc((len * 2 + 1) * sizeof(CH));
    if (out == NULL) {
        return NULL;
    }

    o = out;
    p = format;
    while (*p) {
        if (*p != '%') { *o++ = *p++; continue; }
        *o++ = *p++;
        if (*p == '%') { *o++ = *p++; continue; }

        /* flags, width, precision */
        while (*p == '-' || *p == '+' || *p == ' ' || *p == '#' || *p == '0' || *p == '*' ||
               *p == '.' || (*p >= '1' && *p <= '9')) {
            *o++ = *p++;
        }

        /* the size */
        if (p[0] == 'l' && p[1] == 'l') { *o++ = 'I'; *o++ = '6'; *o++ = '4'; p += 2; }
        else if (p[0] == 'j') { *o++ = 'I'; *o++ = '6'; *o++ = '4'; p += 1; }
        else if (p[0] == 'h' && p[1] == 'h') { *o++ = 'h'; p += 2; }
        else if (p[0] == 'z' || p[0] == 't') { p += 1; }
        else if (p[0] == 'I' && p[1] == '6' && p[2] == '4') { *o++ = *p++; *o++ = *p++; *o++ = *p++; }
        else if (p[0] == 'I' && p[1] == '3' && p[2] == '2') { p += 3; }
        else if (p[0] == 'I') { p += 1; }
        else if (p[0] == 'h' || p[0] == 'l' || p[0] == 'L' || p[0] == 'w') { *o++ = *p++; }

        /* the conversion */
        if (*p == 'F') { *o++ = 'f'; p++; }
        else if (*p) { *o++ = *p++; }
    }

    *o = 0;
    *made = 1;
    return out;
}

/* the number of arguments a scanf format stores through, at most max */
static int N(xp_scan_count)(const CH *format, int max)
{
    int n = 0;
    const CH *p = format;

    while (*p) {
        if (*p++ != '%') continue;
        if (*p == '%') { p++; continue; }
        if (*p == '*') { p++; continue; }
        if (*p == 0) break;
        n++;
        /* (a set: its closing bracket may be its first character, and a % in it is no conversion) */
        while (*p && *p != '[' && !((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z'))) p++;
        while (*p == 'h' || *p == 'l' || *p == 'L' || *p == 'I' || *p == 'j' || *p == 'z' || *p == 't' || *p == 'w' ||
               (*p >= '0' && *p <= '9')) p++;
        if (*p == '[') {
            p++;
            if (*p == '^') p++;
            if (*p == ']') p++;
            while (*p && *p != ']') p++;
        }
        if (*p) p++;
    }

    return n > max ? max : n;
}

int __cdecl P_VFPRINTF(unsigned __int64 options, void *stream, const CH *format, void *locale, va_list args)
{
    int made, result;
    const CH *f = N(xp_format)(format, &made);

    if (f == NULL) {
        return -1;
    }

    result = VFPRINTF(stream, f, args);
    if (made) free((void *)f);
    return result;
}

int __cdecl P_VFPRINTF_S(unsigned __int64 options, void *stream, const CH *format, void *locale, va_list args)
{
    return P_VFPRINTF(options, stream, format, locale, args);
}

int __cdecl P_VFPRINTF_P(unsigned __int64 options, void *stream, const CH *format, void *locale, va_list args)
{
    return P_VFPRINTF(options, stream, format, locale, args);
}

/*
 * The whole output of a format in a buffer from malloc, its length in characters returned (the
 * terminator not counted); -1 without memory or where the format fails. msvcrt.dll has no
 * function that tells the length alone.
 */
static int N(xp_format_all)(const CH *f, va_list args, CH **text)
{
    size_t size = 256;
    CH *buffer = NULL, *bigger;
    int n;
    va_list copy;

    for (;;) {
        bigger = (CH *)realloc(buffer, size * sizeof(CH));
        if (bigger == NULL) { free(buffer); return -1; }
        buffer = bigger;
        va_copy(copy, args);
        n = VSNPRINTF(buffer, size - 1, f, copy);
        va_end(copy);
        if (n >= 0 && (size_t)n <= size - 1) {
            buffer[n] = 0;
            *text = buffer;
            return n;
        }

        if (size > 0x1000000) { free(buffer); return -1; }
        size *= 2;
    }
}

#define XP_LEGACY_TERMINATION 1     /* _vsnprintf: no terminator when the output fills the buffer */
#define XP_STANDARD_SNPRINTF 2      /* snprintf: always terminated, the full length returned */

int __cdecl P_VSPRINTF(unsigned __int64 options, CH *buffer, size_t count, const CH *format, void *locale, va_list args)
{
    int made, n;
    size_t i, copy;
    CH *text;
    const CH *f = N(xp_format)(format, &made);

    if (f == NULL) {
        return -1;
    }

    n = N(xp_format_all)(f, args, &text);
    if (made) free((void *)f);
    if (n < 0) {
        if (buffer != NULL && count != 0) buffer[0] = 0;
        return -1;
    }

    if (buffer == NULL || count == 0) {
        free(text);
        return (options & XP_STANDARD_SNPRINTF) || buffer == NULL ? n : -1;
    }

    if ((size_t)n < count) {
        for (i = 0; i <= (size_t)n; i++) buffer[i] = text[i];
        free(text);
        return n;
    }

    /* (it does not fit with its terminator) */
    if (options & XP_LEGACY_TERMINATION) {
        for (i = 0; i < count; i++) buffer[i] = text[i];
        free(text);
        return (size_t)n == count ? n : -1;
    }

    copy = count - 1;
    for (i = 0; i < copy; i++) buffer[i] = text[i];
    buffer[copy] = 0;
    free(text);
    return (options & XP_STANDARD_SNPRINTF) ? n : -1;
}

int __cdecl P_VSPRINTF_S(unsigned __int64 options, CH *buffer, size_t count, const CH *format, void *locale, va_list args)
{
    int n;

    if (buffer == NULL || count == 0 || format == NULL) {
        *_errno() = XP_EINVAL;
        return -1;
    }

    n = P_VSPRINTF(XP_STANDARD_SNPRINTF, buffer, count, format, locale, args);
    if (n < 0 || (size_t)n >= count) {
        buffer[0] = 0;
        *_errno() = XP_ERANGE;
        return -1;
    }

    return n;
}

int __cdecl P_VSNPRINTF_S(unsigned __int64 options, CH *buffer, size_t count, size_t max, const CH *format, void *locale, va_list args)
{
    int n;
    size_t room;

    if (buffer == NULL || count == 0 || format == NULL) {
        *_errno() = XP_EINVAL;
        return -1;
    }

    /* (max characters at most, or as many as fit when it is _TRUNCATE) */
    room = (max == (size_t)-1 || max >= count) ? count : max + 1;
    n = P_VSPRINTF(XP_STANDARD_SNPRINTF, buffer, room, format, locale, args);
    if (n < 0) {
        buffer[0] = 0;
        return -1;
    }

    if ((size_t)n >= room) {
        if (max == (size_t)-1 || room == max + 1) {
            return -1;                      /* truncated, as asked */
        }

        buffer[0] = 0;
        *_errno() = XP_ERANGE;
        return -1;
    }

    return n;
}

int __cdecl P_VSPRINTF_P(unsigned __int64 options, CH *buffer, size_t count, const CH *format, void *locale, va_list args)
{
    return P_VSPRINTF(options, buffer, count, format, locale, args);
}

#define XP_SCAN_MAX 32
#define XP_SCAN_ARGS a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9], a[10], a[11], a[12], a[13], a[14], a[15], \
    a[16], a[17], a[18], a[19], a[20], a[21], a[22], a[23], a[24], a[25], a[26], a[27], a[28], a[29], a[30], a[31]

/*
 * Input: msvcrt.dll has no scanf that takes a va_list. Every argument is a pointer, so those the
 * format stores through (32 at most) are taken from the list and handed on.
 */
int __cdecl P_VFSCANF(unsigned __int64 options, void *stream, const CH *format, void *locale, va_list args)
{
    void *a[XP_SCAN_MAX] = { 0 };
    int i, made, result, n = N(xp_scan_count)(format, XP_SCAN_MAX);
    const CH *f = N(xp_format)(format, &made);

    if (f == NULL) {
        return -1;
    }

    for (i = 0; i < n; i++) a[i] = va_arg(args, void *);
    result = FSCANF(stream, f, XP_SCAN_ARGS);
    if (made) free((void *)f);
    return result;
}

int __cdecl P_VSSCANF(unsigned __int64 options, const CH *buffer, size_t count, const CH *format, void *locale, va_list args)
{
    void *a[XP_SCAN_MAX] = { 0 };
    int i, made, result, n = N(xp_scan_count)(format, XP_SCAN_MAX);
    const CH *f;
    CH *text = NULL;
    size_t len;

    /* (a buffer with a length: a terminated copy of it) */
    if (count != (size_t)-1) {
        for (len = 0; len < count && buffer[len]; len++) ;
        if (len == count) {
            text = (CH *)malloc((count + 1) * sizeof(CH));
            if (text == NULL) return -1;
            for (len = 0; len < count; len++) text[len] = buffer[len];
            text[count] = 0;
            buffer = text;
        }
    }

    f = N(xp_format)(format, &made);
    if (f == NULL) {
        free(text);
        return -1;
    }

    for (i = 0; i < n; i++) a[i] = va_arg(args, void *);
    result = SSCANF(buffer, f, XP_SCAN_ARGS);
    if (made) free((void *)f);
    free(text);
    return result;
}

#undef XP_SCAN_MAX
#undef XP_SCAN_ARGS
#undef XP_LEGACY_TERMINATION
#undef XP_STANDARD_SNPRINTF
