/*++

Module Name:

    fltmath.c

Abstract:

    The float versions of the math functions for ARM. XP's run-time defines
    them inline in math.h for x86 (each calls the double version) and has them
    as functions in the run-time DLL of the RISC machines; the compiler of
    today has them built in for ARM and calls them by name. The run-time DLL
    of the port (NT 4.0's) does not export them: they are here, as math.h
    defines them, in the library that goes beside its import library.

--*/

#include <math.h>

#pragma function(acosf, asinf, atanf, atan2f, ceilf, cosf, coshf, expf, fabsf, floorf, fmodf, logf, log10f, powf, sinf, sinhf, sqrtf, tanf, tanhf)

float __cdecl acosf(float x) { return (float)acos((double)x); }
float __cdecl asinf(float x) { return (float)asin((double)x); }
float __cdecl atanf(float x) { return (float)atan((double)x); }
float __cdecl atan2f(float x, float y) { return (float)atan2((double)x, (double)y); }
float __cdecl ceilf(float x) { return (float)ceil((double)x); }
float __cdecl cosf(float x) { return (float)cos((double)x); }
float __cdecl coshf(float x) { return (float)cosh((double)x); }
float __cdecl expf(float x) { return (float)exp((double)x); }
float __cdecl fabsf(float x) { return (float)fabs((double)x); }
float __cdecl floorf(float x) { return (float)floor((double)x); }
float __cdecl fmodf(float x, float y) { return (float)fmod((double)x, (double)y); }
float __cdecl logf(float x) { return (float)log((double)x); }
float __cdecl log10f(float x) { return (float)log10((double)x); }
float __cdecl powf(float x, float y) { return (float)pow((double)x, (double)y); }
float __cdecl sinf(float x) { return (float)sin((double)x); }
float __cdecl sinhf(float x) { return (float)sinh((double)x); }
float __cdecl sqrtf(float x) { return (float)sqrt((double)x); }
float __cdecl tanf(float x) { return (float)tan((double)x); }
float __cdecl tanhf(float x) { return (float)tanh((double)x); }
