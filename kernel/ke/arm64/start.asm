;++
;
; Module Name:
;
;    start.asm
;
; Abstract:
;
;    The entry of the ARM64 kernel.
;
;    The loader transfers control to KiSystemStartup with x0 = the loader
;    parameter block, at exception level 1 on the kernel stack of the loader
;    block, interrupts masked, both halves of the address space translated
;    by the top level page table the loader built (ARM64.md, "The loader and
;    what it hands the kernel"). The exception vectors are still the
;    firmware's and no longer mapped: KiArm64Initialize (kearm64.c) sets the
;    kernel's before anything else, initializes the processor and the
;    kernel, and returns as the idle thread, which goes on in the idle loop
;    (ctxswc.c).
;
;--

#include "ksarm64.h"
#include "kxarm64.h"

        IMPORT  KiArm64Initialize
        IMPORT  KiIdleLoop

        TEXTAREA

        LEAF_ENTRY KiSystemStartup

        msr     DAIFSet, #0xf
        msr     SPSel, #1
        ldr     x9, [x0, #LpbKernelStack]       ; idle thread stack
        mov     sp, x9
        mov     x29, #0
        mov     x30, #0
        bl      KiArm64Initialize               ; initialize the processor and the kernel
        b       KiIdleLoop                      ; the idle thread, at HIGH_LEVEL

        LEAF_END KiSystemStartup

        END
