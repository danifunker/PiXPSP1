// SPDX-License-Identifier: MIT
#include <windows.h>

#include "my_cpuid.h"
#include "debug.h"
#include "build_info.h"

/* PiXP: NtGetTickCount is a macro of the tree on a 64-bit machine (the count of the shared page). */
#ifndef NtGetTickCount
NTSYSAPI ULONG WINAPI NtGetTickCount(VOID);
#endif
/* (PiXP: RtlRandom is declared by ntrtl.h of the tree.) */

uint32_t get_random32(void)
{
    ULONG seed = NtGetTickCount();
    return RtlRandom(&seed);
}

uint64_t get_random64(void)
{
    ULONG seed = NtGetTickCount();
    uint64_t tmp = RtlRandom(&seed);
    return RtlRandom(&seed) | (tmp << 32);
}
