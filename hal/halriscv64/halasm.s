//++
//
// Module Name:
//
//    halasm.s
//
// Abstract:
//
//    The assembly of the RISC-V HAL: the interrupt enable, the wait for an
//    interrupt, and the entry of a processor that is started.
//
//--

#include "kxriscv64.h"

#define SR_SIE 0x2

//++
//
// ULONG64
// HalpDisableInterrupts (
//    VOID
//    )
//
// VOID
// HalpRestoreInterrupts (
//    IN ULONG64 Enable
//    )
//
// Routine Description:
//
//    The first disables interrupts and returns the interrupt enable as it
//    was; the second enables interrupts if they were enabled then.
//
//--

        LEAF_ENTRY HalpDisableInterrupts
        csrrci  a0, sstatus, SR_SIE
        andi    a0, a0, SR_SIE
        ret
        LEAF_END HalpDisableInterrupts

        LEAF_ENTRY HalpRestoreInterrupts
        andi    a0, a0, SR_SIE
        csrs    sstatus, a0
        ret
        LEAF_END HalpRestoreInterrupts

//++
//
// VOID
// HalpWaitForInterrupt (
//    VOID
//    )
//
// Routine Description:
//
//    Waits for an interrupt with interrupts disabled (the processor wakes for
//    a pending interrupt that is enabled in sie, whatever sstatus says), then
//    enables them, so that the interrupt is taken.
//
//--

        LEAF_ENTRY HalpWaitForInterrupt
        fence   rw, rw
        wfi
        csrsi   sstatus, SR_SIE
        ret
        LEAF_END HalpWaitForInterrupt

//++
//
// HalpProcessorStart
//
// Routine Description:
//
//    Where the firmware enters a processor that is started (halmp.c): at the
//    physical address of this routine, in supervisor mode, without address
//    translation and with interrupts disabled, a0 the number the firmware has
//    for the processor and a1 the physical address of the start block. The
//    code is position independent and reads nothing but the block.
//
//    The system has no mapping of this code at its physical address, and
//    needs none: the fetch of the instruction after the one that turns the
//    translation on is a page fault, which goes to the address in stvec, and
//    that is the routine's continuation at its address in the system.
//
//    The offsets are those of HALP_PROCESSOR_START (halp.h).
//
//--

#define PsSatp 0
#define PsContinue 8
#define PsLoaderBlock 16
#define PsEntry 24

        LEAF_ENTRY HalpProcessorStart
        csrci   sstatus, SR_SIE
        csrw    sie, zero
        csrw    sscratch, zero
        ld      t0, PsContinue(a1)
        csrw    stvec, t0
        ld      a0, PsLoaderBlock(a1)
        ld      t1, PsEntry(a1)
        ld      t2, PsSatp(a1)
        sfence.vma
        csrw    satp, t2
        jr      t0                              // (where the address is mapped all the same)
        LEAF_END HalpProcessorStart

        LEAF_ENTRY HalpProcessorStartMapped
        sfence.vma
        fence.i
        jr      t1                              // the entry of the kernel, a0 the loader block
        LEAF_END HalpProcessorStartMapped
