//++
//
// Module Name:
//
//    start.s
//
// Abstract:
//
//    The entry of the RISC-V 64 kernel.
//
//    The loader, or the HAL for a processor the kernel starts, comes here in
//    supervisor mode with a0 = the loader parameter block, interrupts
//    disabled, and the kernel's addresses translated by the tables the loader
//    built. The trap entry is still theirs: KiRiscv64Initialize
//    (keriscv64.c) sets the kernel's before anything else. It initializes the
//    processor and the kernel and returns as the idle thread.
//
//    tp holds nothing of use until KiRiscv64Initialize has put the PCR there.
//
//--

#include "ksriscv64.h"
#include "kxriscv64.h"

        LEAF_ENTRY KiSystemStartup
        csrci   sstatus, 2
        csrw    sscratch, zero                  // the kernel runs (trap.s)
        ld      sp, LpbKernelStack(a0)          // idle thread stack
        li      gp, 0
        li      fp, 0
        li      ra, 0
        call    KiRiscv64Initialize
        j       KiIdleLoop                      // the idle thread, at HIGH_LEVEL
        LEAF_END KiSystemStartup
