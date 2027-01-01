//++
//
// Module Name:
//
//    miscs.s
//
// Abstract:
//
//    The transfer from the RISC-V loader to the kernel (as the end of
//    arm64\miscs.asm).
//
//--

#include "ksriscv64.h"
#include "kxriscv64.h"

//++
//
// VOID
// BlArm64TransferToKernel (
//    IN PVOID Entry,
//    IN PLOADER_PARAMETER_BLOCK LoaderBlock,
//    IN ULONGLONG RootTable,
//    IN ULONG_PTR Stack
//    )
//
// Routine Description:
//
//    Leaves the loader for the kernel. The firmware's boot services have
//    ended; the loader runs in KSEG0, where both translations have it. What
//    the kernel finds:
//
//      - supervisor mode, interrupts disabled and none enabled, the kernel
//        stack of the loader block;
//
//      - translation with three levels by the table of RootTable, nothing in
//        the half of user mode;
//
//      - the trap entry still the firmware's, and no longer mapped: the
//        kernel sets its own first;
//
//      - a0 the loader block.
//
//    The other half is cleared through the direct map, once the table is the
//    one in use: if the firmware had no translation it is where this table
//    had all of memory at its own address (tables.c).
//
// Arguments:
//
//    Entry (a0), LoaderBlock (a1), RootTable (a2), Stack (a3).
//
//--

        LEAF_ENTRY BlArm64TransferToKernel

        csrci   sstatus, 2
        csrw    sie, zero
        csrw    sscratch, zero
        mv      sp, a3

        srli    t0, a2, 12
        li      t1, 8
        slli    t1, t1, 60                      // three levels
        or      t0, t0, t1
        sfence.vma
        csrw    satp, t0
        sfence.vma

        li      t1, 0xFFFFFFE000000000          // MM_DIRECT_MAP_BASE
        add     t1, t1, a2
        addi    t2, t1, 2047
        addi    t2, t2, 1
10:     sd      zero, 0(t1)
        addi    t1, t1, 8
        bltu    t1, t2, 10b
        sfence.vma
        fence.i

        mv      t0, a0
        mv      a0, a1
        li      ra, 0
        li      fp, 0
        li      gp, 0
        li      tp, 0
        jr      t0

        LEAF_END BlArm64TransferToKernel
