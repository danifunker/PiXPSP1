/*
 * Text to numbers of 64 bits (strtoll and its kin), and the absolute value and division of them:
 * msvcrt.dll of the system has _atoi64 alone.
 */
#include "xpcrt.h"

#define STRTO64(name, CH, SIGNED) \
static unsigned __int64 name(const CH *text, CH **end, int base, int *negative, int *overflow) \
{ \
    const CH *p = text, *digits; \
    unsigned __int64 value = 0, limit; \
    unsigned digit; \
    *negative = 0; *overflow = 0; \
    while (*p == ' ' || (*p >= 9 && *p <= 13)) p++; \
    if (*p == '-') { *negative = 1; p++; } else if (*p == '+') p++; \
    if ((base == 0 || base == 16) && p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) { p += 2; base = 16; } \
    else if (base == 0) base = p[0] == '0' ? 8 : 10; \
    limit = 0xffffffffffffffffui64 / (unsigned)base; \
    for (digits = p; ; p++) { \
        if (*p >= '0' && *p <= '9') digit = *p - '0'; \
        else if (*p >= 'a' && *p <= 'z') digit = *p - 'a' + 10; \
        else if (*p >= 'A' && *p <= 'Z') digit = *p - 'A' + 10; \
        else break; \
        if (digit >= (unsigned)base) break; \
        if (value > limit || value * (unsigned)base > 0xffffffffffffffffui64 - digit) *overflow = 1; \
        value = value * (unsigned)base + digit; \
    } \
    if (end != NULL) *end = (CH *)(p == digits ? text : p); \
    return value; \
}

STRTO64(xp_strto64_a, char, 0)
STRTO64(xp_strto64_w, xwchar, 0)

#define SIGNED64(name, CH, parse) \
__int64 __cdecl name(const CH *text, CH **end, int base) \
{ \
    int negative, overflow; \
    unsigned __int64 value; \
    if (text == NULL || (base != 0 && (base < 2 || base > 36))) { *_errno() = XP_EINVAL; if (end != NULL) *end = (CH *)text; return 0; } \
    value = parse(text, end, base, &negative, &overflow); \
    if (overflow || value > (negative ? 0x8000000000000000ui64 : 0x7fffffffffffffffui64)) { \
        *_errno() = XP_ERANGE; \
        return negative ? (__int64)0x8000000000000000ui64 : 0x7fffffffffffffffi64; \
    } \
    return negative ? -(__int64)value : (__int64)value; \
}

#define UNSIGNED64(name, CH, parse) \
unsigned __int64 __cdecl name(const CH *text, CH **end, int base) \
{ \
    int negative, overflow; \
    unsigned __int64 value; \
    if (text == NULL || (base != 0 && (base < 2 || base > 36))) { *_errno() = XP_EINVAL; if (end != NULL) *end = (CH *)text; return 0; } \
    value = parse(text, end, base, &negative, &overflow); \
    if (overflow) { *_errno() = XP_ERANGE; return 0xffffffffffffffffui64; } \
    return negative ? (unsigned __int64)(-(__int64)value) : value; \
}

SIGNED64(_strtoi64, char, xp_strto64_a)
SIGNED64(strtoll, char, xp_strto64_a)
SIGNED64(_wcstoi64, xwchar, xp_strto64_w)
SIGNED64(wcstoll, xwchar, xp_strto64_w)
UNSIGNED64(_strtoui64, char, xp_strto64_a)
UNSIGNED64(strtoull, char, xp_strto64_a)
UNSIGNED64(_wcstoui64, xwchar, xp_strto64_w)
UNSIGNED64(wcstoull, xwchar, xp_strto64_w)

__int64 __cdecl atoll(const char *text)
{
    int negative, overflow;
    unsigned __int64 value = xp_strto64_a(text, NULL, 10, &negative, &overflow);

    return negative ? -(__int64)value : (__int64)value;
}

__int64 __cdecl llabs(__int64 value)
{
    return value < 0 ? -value : value;
}

__int64 __cdecl _abs64(__int64 value)
{
    return value < 0 ? -value : value;
}

struct xp_lldiv { __int64 quot, rem; };

struct xp_lldiv __cdecl lldiv(__int64 a, __int64 b)
{
    struct xp_lldiv r;

    r.quot = a / b;
    r.rem = a % b;
    return r;
}
