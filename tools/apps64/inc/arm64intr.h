/* arm64intr.h of the ARM64 kit (tools/apps64): the compiler's own (env.sh links it as a64_msvc_arm64intr.h),
   with the barrier macros of XP's winnt.h (ported: _ARM64_BARRIER_SY 0xf, _ARM64_BARRIER_ISH 0xb) put aside
   around it: the compiler's header names the same values as enum constants, and with the macros there it does
   not compile (C2059). After it the macros are back, the same values. APPS64.md, "Gaps of the port". */
#pragma push_macro("_ARM64_BARRIER_SY")
#pragma push_macro("_ARM64_BARRIER_ISH")
#undef _ARM64_BARRIER_SY
#undef _ARM64_BARRIER_ISH
#include <a64_msvc_arm64intr.h>
#pragma pop_macro("_ARM64_BARRIER_ISH")
#pragma pop_macro("_ARM64_BARRIER_SY")
