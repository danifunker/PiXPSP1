// SPDX-License-Identifier: MIT
/*
 * PiXP: the pieces of a C run-time that the code of Box64, as clang compiles it, calls and ntdll.dll of the
 * port has not: the division of 128-bit integers (the compiler's own library has them; the build has no
 * such library for Windows on ARM64), and two functions of math.h.
 */
#include <math.h>

typedef unsigned __int128 tu_int;
typedef __int128 ti_int;

/* the quotient of two unsigned 128-bit integers, bit by bit */
tu_int __udivmodti4(tu_int a, tu_int b, tu_int* rem)
{
    tu_int q = 0, r = 0;
    int i;

    if (b == 0) {
        if (rem) *rem = 0;
        return 0;
    }
    if ((a >> 64) == 0 && (b >> 64) == 0) {
        unsigned long long x = (unsigned long long)a, y = (unsigned long long)b;
        if (rem) *rem = x % y;
        return x / y;
    }
    for (i = 127; i >= 0; i--) {
        r = (r << 1) | ((a >> i) & 1);
        if (r >= b) {
            r -= b;
            q |= (tu_int)1 << i;
        }
    }
    if (rem) *rem = r;
    return q;
}

tu_int __udivti3(tu_int a, tu_int b)
{
    return __udivmodti4(a, b, 0);
}

tu_int __umodti3(tu_int a, tu_int b)
{
    tu_int r;
    __udivmodti4(a, b, &r);
    return r;
}

ti_int __divti3(ti_int a, ti_int b)
{
    int neg = (a < 0) != (b < 0);
    tu_int ua = a < 0 ? -(tu_int)a : (tu_int)a;
    tu_int ub = b < 0 ? -(tu_int)b : (tu_int)b;
    tu_int q = __udivmodti4(ua, ub, 0);
    return neg ? -(ti_int)q : (ti_int)q;
}

ti_int __modti3(ti_int a, ti_int b)
{
    tu_int ua = a < 0 ? -(tu_int)a : (tu_int)a;
    tu_int ub = b < 0 ? -(tu_int)b : (tu_int)b;
    tu_int r;
    __udivmodti4(ua, ub, &r);
    return a < 0 ? -(ti_int)r : (ti_int)r;
}

/* atan2 by atan, which ntdll.dll has: the quadrant by the signs */
double atan2(double y, double x)
{
    static const double pi = 3.14159265358979323846;

    if (x != x || y != y)
        return x + y;
    if (x > 0)
        return atan(y / x);
    if (x < 0)
        return y >= 0 && !__builtin_signbit(y) ? atan(y / x) + pi : atan(y / x) - pi;
    if (y > 0)
        return pi / 2;
    if (y < 0)
        return -pi / 2;
    /* both zero: by the signs of the zeros */
    if (__builtin_signbit(x))
        return __builtin_signbit(y) ? -pi : pi;
    return y;
}
