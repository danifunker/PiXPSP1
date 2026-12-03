/*
 * arm!32: the mathematics Box86's x87 and SSE need beyond what ntdll.dll exports (sin, cos, tan, atan,
 * log, pow, sqrt, floor, ceil, fabs). The rounding functions work on the bits; the transcendental ones
 * are built from ntdll's, to the accuracy of a double (the x87 of this processor computes in doubles).
 */
#include "pixp_libc.h"

typedef union { double d; unsigned long long u; } dbits;
typedef union { float f; unsigned u; } fbits;

static unsigned fpscr_get(void) { unsigned v; __asm__ volatile("vmrs %0, fpscr" : "=r"(v)); return v; }
static void fpscr_set(unsigned v) { __asm__ volatile("vmsr fpscr, %0" : : "r"(v)); }

int fegetround(void) { return (int)(fpscr_get() & 0xc00000); }
int fesetround(int r) { fpscr_set((fpscr_get() & ~0xc00000u) | ((unsigned)r & 0xc00000)); return 0; }
int feclearexcept(int e) { fpscr_set(fpscr_get() & ~((unsigned)e & 0x9f)); return 0; }
int fetestexcept(int e) { return (int)(fpscr_get() & (unsigned)e & 0x9f); }

double trunc(double x)
{
    dbits b; int e;
    b.d = x;
    e = (int)((b.u >> 52) & 0x7ff) - 1023;
    if(e >= 52) return x;
    if(e < 0) { b.u &= 0x8000000000000000ull; return b.d; }
    b.u &= ~(0xfffffffffffffull >> e);
    return b.d;
}
/* to an integer in the rounding mode of the moment: adding 2^52 leaves no fraction bits */
double nearbyint(double x)
{
    static const double big = 4503599627370496.0;
    dbits b; volatile double t;
    b.d = x;
    if(((b.u >> 52) & 0x7ff) >= 1023 + 52) return x;
    if(b.u >> 63) { t = x - big; t = t + big; if(t == 0.0) return -0.0; return t; }
    t = x + big; t = t - big;
    return t;
}
double rint(double x) { return nearbyint(x); }
double round(double x)
{
    double t = trunc(x);
    double f = x - t;
    if(f >= 0.5) return t + 1.0;
    if(f <= -0.5) return t - 1.0;
    return t;
}
float truncf(float x) { return (float)trunc((double)x); }
float floorf(float x) { return (float)floor((double)x); }
float ceilf(float x) { return (float)ceil((double)x); }
float roundf(float x) { return (float)round((double)x); }
float nearbyintf(float x)
{
    static const float big = 8388608.0f;
    fbits b; volatile float t;
    b.f = x;
    if(((b.u >> 23) & 0xff) >= 127 + 23) return x;
    if(b.u >> 31) { t = x - big; t = t + big; if(t == 0.0f) return -0.0f; return t; }
    t = x + big; t = t - big;
    return t;
}
float rintf(float x) { return nearbyintf(x); }
float sqrtf(float x) { return __builtin_sqrtf(x); }
float fabsf(float x) { return __builtin_fabsf(x); }
long lrint(double x) { return (long)nearbyint(x); }
long lrintf(float x) { return (long)nearbyintf(x); }
long long llrint(double x) { return (long long)nearbyint(x); }
long long llrintf(float x) { return (long long)nearbyintf(x); }
double copysign(double x, double y)
{
    dbits a, b;
    a.d = x; b.d = y;
    a.u = (a.u & 0x7fffffffffffffffull) | (b.u & 0x8000000000000000ull);
    return a.d;
}

double frexp(double x, int *e)
{
    dbits b; int ex;
    b.d = x;
    ex = (int)((b.u >> 52) & 0x7ff);
    if(ex == 0x7ff || x == 0.0) { *e = 0; return x; }
    if(!ex) { b.d = x * 18014398509481984.0; ex = (int)((b.u >> 52) & 0x7ff) - 54; }
    *e = ex - 1022;
    b.u = (b.u & 0x800fffffffffffffull) | (1022ull << 52);
    return b.d;
}
double scalbn(double x, int n)
{
    dbits b;
    if(n > 1023) { x *= 8.98846567431158e307; n -= 1023; if(n > 1023) { x *= 8.98846567431158e307; n -= 1023; if(n > 1023) n = 1023; } }
    else if(n < -1022) { x *= 2.2250738585072014e-308 * 9007199254740992.0; n += 1022 - 53;
                         if(n < -1022) { x *= 2.2250738585072014e-308 * 9007199254740992.0; n += 1022 - 53; if(n < -1022) n = -1022; } }
    b.u = (unsigned long long)(0x3ff + n) << 52;
    return x * b.d;
}
double ldexp(double x, int n) { return scalbn(x, n); }
double fmod(double x, double y)
{
    double q;
    if(y == 0.0 || isnan(x) || isnan(y) || isinf(x)) return NAN;
    if(isinf(y)) return x;
    /* by repeated reduction, exact while the quotient fits a double's integer range */
    y = fabs(y);
    if(fabs(x) < y) return x;
    {
        double r = fabs(x);
        int ex, ey;
        frexp(r, &ex); frexp(y, &ey);
        while(ex >= ey) {
            double t = scalbn(y, ex - ey);
            if(r >= t) r -= t;
            ex--;
        }
        q = r;
    }
    return x < 0 ? -q : q;
}
float fmodf(float x, float y) { return (float)fmod((double)x, (double)y); }
double remainder(double x, double y)
{
    double n;
    if(y == 0.0 || isnan(x) || isnan(y) || isinf(x)) return NAN;
    n = nearbyint(x / y);
    return x - n * y;
}
double modf(double x, double *i) { *i = trunc(x); return isinf(x) ? copysign(0.0, x) : x - *i; }

double exp(double x) { return pow(2.718281828459045235360287, x); }
double exp2(double x) { return pow(2.0, x); }
double expm1(double x)
{
    if(fabs(x) < 1e-5) return x + x * x * 0.5 + x * x * x / 6.0;
    return exp(x) - 1.0;
}
double log2(double x) { return log(x) * 1.44269504088896340736; }
double log10(double x) { return log(x) * 0.43429448190325182765; }
double log1p(double x)
{
    volatile double u = 1.0 + x;
    if(u == 1.0) return x;
    return log(u) * x / (u - 1.0);
}
double atan2(double y, double x)
{
    if(isnan(x) || isnan(y)) return NAN;
    if(x == 0.0) {
        if(y == 0.0) return signbit(x) ? copysign(M_PI, y) : y;
        return copysign(M_PI / 2, y);
    }
    if(isinf(x)) {
        if(isinf(y)) return copysign(x > 0 ? M_PI / 4 : 3 * M_PI / 4, y);
        return copysign(x > 0 ? 0.0 : M_PI, y);
    }
    if(isinf(y)) return copysign(M_PI / 2, y);
    if(x > 0) return atan(y / x);
    return atan(y / x) + (y >= 0 || !signbit(y) ? M_PI : -M_PI);
}
void sincos(double x, double *s, double *c) { *s = sin(x); *c = cos(x); }
