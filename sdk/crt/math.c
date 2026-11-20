/*
 * The classification of floating point values the macros of math.h of today expand to (isnan,
 * isinf, signbit, fpclassify), and the rounding functions of C99, which msvcrt.dll of the system
 * does not have.
 */
#include "xpcrt.h"



/* the values _dclass and _dtest return: FP_INFINITE, FP_NAN, FP_NORMAL, FP_SUBNORMAL, FP_ZERO */
#define XP_INF 1
#define XP_NAN 2
#define XP_NORMAL (-1)
#define XP_SUBNORMAL (-2)
#define XP_ZERO 0

typedef union { double d; unsigned __int64 u; } xp_bits64;
typedef union { float f; unsigned u; } xp_bits32;

short __cdecl _dclass(double x)
{
    xp_bits64 b;
    unsigned exponent;
    unsigned __int64 fraction;

    b.d = x;
    exponent = (unsigned)(b.u >> 52) & 0x7ff;
    fraction = b.u & 0xfffffffffffffui64;
    if (exponent == 0x7ff) return fraction ? XP_NAN : XP_INF;
    if (exponent == 0) return fraction ? XP_SUBNORMAL : XP_ZERO;
    return XP_NORMAL;
}

short __cdecl _fdclass(float x)
{
    xp_bits32 b;
    unsigned exponent, fraction;

    b.f = x;
    exponent = (b.u >> 23) & 0xff;
    fraction = b.u & 0x7fffff;
    if (exponent == 0xff) return fraction ? XP_NAN : XP_INF;
    if (exponent == 0) return fraction ? XP_SUBNORMAL : XP_ZERO;
    return XP_NORMAL;
}

/* (long double is double) */
short __cdecl _ldclass(long double x) { return _dclass((double)x); }
short __cdecl _dtest(double *x) { return _dclass(*x); }
short __cdecl _fdtest(float *x) { return _fdclass(*x); }
short __cdecl _ldtest(long double *x) { return _dclass((double)*x); }

int __cdecl _dsign(double x)
{
    xp_bits64 b;

    b.d = x;
    return (int)(b.u >> 63) ? 0x8000 : 0;
}

int __cdecl _fdsign(float x)
{
    xp_bits32 b;

    b.f = x;
    return (b.u >> 31) ? 0x8000 : 0;
}

int __cdecl _ldsign(long double x) { return _dsign((double)x); }

double __cdecl trunc(double x)
{
    return x < 0 ? ceil(x) : floor(x);
}

float __cdecl truncf(float x)
{
    return (float)trunc(x);
}

/* (halves away from zero) */
double __cdecl round(double x)
{
    double t;

    if (_dclass(x) > 0) return x;                   /* infinite or not a number */
    if (x < 0) { t = ceil(x); return t - x >= 0.5 ? t - 1.0 : t; }
    t = floor(x);
    return x - t >= 0.5 ? t + 1.0 : t;
}

float __cdecl roundf(float x) { return (float)round(x); }
long __cdecl lround(double x) { return (long)round(x); }
long __cdecl lroundf(float x) { return (long)round(x); }
__int64 __cdecl llround(double x) { return (__int64)round(x); }
__int64 __cdecl llroundf(float x) { return (__int64)round(x); }

double __cdecl fmin(double a, double b)
{
    if (_dclass(a) == XP_NAN) return b;
    if (_dclass(b) == XP_NAN) return a;
    return a < b ? a : b;
}

double __cdecl fmax(double a, double b)
{
    if (_dclass(a) == XP_NAN) return b;
    if (_dclass(b) == XP_NAN) return a;
    return a > b ? a : b;
}

double __cdecl copysign(double value, double sign)
{
    return _copysign(value, sign);
}

double __cdecl log2(double x)
{
    return log(x) / 0.69314718055994530942;
}

double __cdecl cbrt(double x)
{
    if (x == 0 || _dclass(x) > 0) return x;
    return x < 0 ? -pow(-x, 1.0 / 3.0) : pow(x, 1.0 / 3.0);
}
