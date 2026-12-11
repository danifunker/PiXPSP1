/*++

Module Name:

    fltmath.c

Abstract:

    The float versions of the math functions swmidi calls (maketab.cpp, loadicol.cpp, voice.cpp), for
    32-bit ARM. XP's math.h defines them inline for x86, each calling the double version; the compiler
    of today has them built in for ARM and calls them by name, and the C run-time of the port's
    kernel (libcntpr.lib, NT 4.0's) has the double ones only. As base\crts\fpw32\tran\arm\fltmath.c
    does for the run-time DLL. The port's own.

--*/

#include <math.h>

#pragma function(log10f, powf, sinf)

float __cdecl log10f(float x) { return (float)log10((double)x); }
float __cdecl powf(float x, float y) { return (float)pow((double)x, (double)y); }
float __cdecl sinf(float x) { return (float)sin((double)x); }
