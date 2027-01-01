//++
//
// Module Name:
//
//    irql.s
//
// Abstract:
//
//    IRQL management, as ke\arm64\irql.asm has it.
//
//    IRQL is a byte of the PCR, which the HAL enforces as it dispatches
//    interrupts: a source that interrupts at or below the current IRQL is
//    masked and requested at its level. Changing IRQL never changes the
//    interrupt enable of the processor (sstatus.SIE).
//
//    PCR->InterruptRequest holds the requested levels, bit n for IRQL n, and a
//    request is dispatched when IRQL drops below it. One at APC_LEVEL or
//    DISPATCH_LEVEL is a software interrupt; one above is a hardware interrupt
//    the HAL masked, whose routine lets its sources interrupt again.
//
//    tp is the PCR of the processor the thread is on at each instruction, so
//    one load or store through it is always right. Two that belong together,
//    or an address made from tp, need interrupts disabled: below
//    DISPATCH_LEVEL the thread could be moved between them.
//
//--

#include "ksriscv64.h"
#include "kxriscv64.h"

#define SR_SIE 0x2
#define SR_SPIE 0x20

//
// Set IRQL and return the previous one, in the register given.
//

        .macro  SWAP_IRQL New, Old
        csrrci  t0, sstatus, SR_SIE
        lbu     \Old, PcCurrentIrql(tp)
        sb      \New, PcCurrentIrql(tp)
        andi    t0, t0, SR_SIE
        csrs    sstatus, t0
        .endm

//++
//
// KIRQL
// KeGetCurrentIrql (
//    VOID
//    )
//
//    The function the kernel exports; its own code has it inline.
//
//--

        LEAF_ENTRY KeGetCurrentIrql
        lbu     a0, PcCurrentIrql(tp)
        ret
        LEAF_END KeGetCurrentIrql

//++
//
// VOID
// KeLowerIrql (
//    IN KIRQL NewIrql
//    )
//
//    Lowers IRQL and dispatches the requests above it.
//
//--

        LEAF_ENTRY KeLowerIrql
        andi    a0, a0, 0xff
        csrrci  t0, sstatus, SR_SIE
        sb      a0, PcCurrentIrql(tp)
        li      t1, PcInterruptRequest
        add     t1, t1, tp
        lw      t1, 0(t1)
        andi    t0, t0, SR_SIE
        csrs    sstatus, t0
        srlw    t1, t1, a0
        srliw   t1, t1, 1
        bnez    t1, 10f
        ret                                     // no request above the new IRQL
10:     slli    a1, t0, 4                       // the enable, where a trap has it
        j       KiDispatchInterruptRequest
        LEAF_END KeLowerIrql

//++
//
// VOID
// KeRaiseIrql (
//    IN KIRQL NewIrql,
//    OUT PKIRQL OldIrql
//    )
//
// KIRQL
// KfRaiseIrql (
//    IN KIRQL NewIrql
//    )
//
// KIRQL
// KeRaiseIrqlToDpcLevel (
//    VOID
//    )
//
// KIRQL
// KeRaiseIrqlToSynchLevel (
//    VOID
//    )
//
//    Raise IRQL and return the previous one.
//
//--

        LEAF_ENTRY KeRaiseIrql
        SWAP_IRQL a0, t1
        sb      t1, 0(a1)
        ret
        LEAF_END KeRaiseIrql

        LEAF_ENTRY KfRaiseIrql
        mv      t1, a0
        SWAP_IRQL t1, a0
        ret
        LEAF_END KfRaiseIrql

        LEAF_ENTRY KeRaiseIrqlToDpcLevel
        li      t1, DISPATCH_LEVEL
        SWAP_IRQL t1, a0
        ret
        LEAF_END KeRaiseIrqlToDpcLevel

        LEAF_ENTRY KeRaiseIrqlToSynchLevel
        li      t1, SYNCH_LEVEL
        SWAP_IRQL t1, a0
        ret
        LEAF_END KeRaiseIrqlToSynchLevel

//++
//
// VOID
// KiRequestSoftwareInterrupt (
//    IN KIRQL RequestIrql
//    )
//
//    Requests a software interrupt. One above the current IRQL is dispatched
//    at once if interrupts are enabled, otherwise when IRQL drops below it.
//
//--

        LEAF_ENTRY KiRequestSoftwareInterrupt
        andi    a0, a0, 0xff
        csrrci  t0, sstatus, SR_SIE
        li      t1, PcInterruptRequest
        add     t1, t1, tp
        lw      t2, 0(t1)
        li      a1, 1
        sllw    a1, a1, a0
        or      t2, t2, a1
        sw      t2, 0(t1)
        lbu     t1, PcCurrentIrql(tp)
        andi    t0, t0, SR_SIE
        csrs    sstatus, t0
        bleu    a0, t1, 10f                     // at or below the current IRQL
        beqz    t0, 10f                         // interrupts disabled
        mv      a0, t1
        slli    a1, t0, 4
        j       KiDispatchInterruptRequest
10:     ret
        LEAF_END KiRequestSoftwareInterrupt

//++
//
// VOID
// KiDispatchInterruptRequest (
//    IN KIRQL Irql,
//    IN ULONG64 Sstatus
//    )
//
// Routine Description:
//
//    Dispatches the requests above Irql, highest level first. A hardware
//    request is cleared and its PCR->InterruptRoutine called with interrupts
//    disabled. A software request is dispatched only if Sstatus says that
//    interrupts are enabled: it is cleared, IRQL raised to its level, and then
//    interrupts are enabled and the routine called. That may switch context,
//    and return on another processor. Interrupts stay disabled until IRQL is
//    raised, so one taken during the dispatch nests above the level of the
//    request. Returns at Irql with interrupts as at the call.
//
// Arguments:
//
//    Irql (a0) - the IRQL to dispatch the requests above, and to return at.
//
//    Sstatus (a1) - the status as a trap saves it: the enable is in SPIE.
//
//      s1 - Irql
//      s2 - the levels that are not dispatched
//      s3 - the interrupt enable at the call
//
//--

        NESTED_ENTRY KiDispatchInterruptRequest

        PROLOG_STACK_ALLOC 32
        PROLOG_SAVE_REG ra, 24
        PROLOG_SAVE_REG s1, 16
        PROLOG_SAVE_REG s2, 8
        PROLOG_SAVE_REG s3, 0
        END_PROLOG

        csrrci  s3, sstatus, SR_SIE
        andi    s3, s3, SR_SIE
        andi    s1, a0, 0xff
        li      t0, 2
        sllw    s2, t0, s1
        addiw   s2, s2, -1                      // the levels at or below Irql
        andi    t0, a1, SR_SPIE
        bnez    t0, 10f
        ori     s2, s2, (1 << APC_LEVEL) | (1 << DISPATCH_LEVEL)

10:     li      t1, PcInterruptRequest
        add     t1, t1, tp                      // of the processor run on now
        lw      t0, 0(t1)
        not     t2, s2
        and     t2, t2, t0
        sext.w  t2, t2
        beqz    t2, 40f                         // no more requests

        li      a2, -1                          // the highest level requested
20:     addi    a2, a2, 1
        srliw   t2, t2, 1
        bnez    t2, 20b

        li      t2, 1
        sllw    t2, t2, a2
        not     t2, t2
        and     t0, t0, t2
        sw      t0, 0(t1)
        slli    t0, a2, 3
        li      t1, PcInterruptRoutine
        add     t0, t0, t1
        add     t0, t0, tp
        ld      a0, 0(t0)                       // the routine, which finds itself by it
        li      a1, 0                           // no trap frame
        li      t0, DISPATCH_LEVEL
        bgtu    a2, t0, 30f

        sb      a2, PcCurrentIrql(tp)
        csrsi   sstatus, SR_SIE
        jalr    a0                              // software interrupt
        csrci   sstatus, SR_SIE
        sb      s1, PcCurrentIrql(tp)
        j       10b

30:     jalr    a0                              // unmask the hardware interrupt
        j       10b

40:     csrs    sstatus, s3
        START_EPILOG
        EPILOG_RESTORE_REG s3, 0
        EPILOG_RESTORE_REG s2, 8
        EPILOG_RESTORE_REG s1, 16
        EPILOG_RESTORE_REG ra, 24
        EPILOG_STACK_FREE 32
        EPILOG_RETURN

        NESTED_END KiDispatchInterruptRequest

//++
//
// BOOLEAN
// KiDisableInterrupts (
//    VOID
//    )
//
// VOID
// KiRestoreInterrupts (
//    IN BOOLEAN Enable
//    )
//
//    Disable interrupts and return whether they were enabled; enable them if
//    they were.
//
//--

        LEAF_ENTRY KiDisableInterrupts
        csrrci  a0, sstatus, SR_SIE
        srli    a0, a0, 1
        andi    a0, a0, 1
        ret
        LEAF_END KiDisableInterrupts

        LEAF_ENTRY KiRestoreInterrupts
        andi    a0, a0, 0xff
        snez    a0, a0
        slli    a0, a0, 1
        csrs    sstatus, a0
        ret
        LEAF_END KiRestoreInterrupts
