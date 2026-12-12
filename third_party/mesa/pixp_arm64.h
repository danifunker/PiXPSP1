/* pixp_arm64.h: included ahead of every source of Mesa after pixp_mesa.h when the ICD is built for ARM64
   (build/make-mesalib.sh). PiXP.

   _rotl64 and the interlocked operations named below are instructions of the compiler only where a source
   says so; Mesa's u_atomic.h and xxhash.h call them without (the 32-bit ARM compiler needs no word), and
   the link then asks for functions no library has. Four it expands nowhere (_InterlockedAdd,
   _InterlockedCompareExchange8, _InterlockedExchangeAdd8 and 16): those are functions of
   ported/multimedia/opengl/mesa/compat/xpsync.c. */
#ifndef PIXP_ARM64_H
#define PIXP_ARM64_H
#include <intrin.h>
#include <stdlib.h>
#pragma intrinsic(_InterlockedAdd64, _InterlockedCompareExchange16, _InterlockedExchange8, _InterlockedExchange16)
#pragma intrinsic(_rotl64, _rotr64)
#endif
