;++
;
; Module Name:
;
;    irql.asm
;
; Abstract:
;
;    IRQL management: the ARM64 port of the 32-bit port's ke\arm\irql.asm
;    (KE\MIPS\XXIRQL.S).
;
;    The interrupt input of the processor is masked by the I bit of the
;    processor state, which serves as the MIPS PSR interrupt enable: changing
;    IRQL never changes it. IRQL is held in the PCR and the HAL enforces it
;    as it dispatches interrupts (the lazy IRQL of the i386 HAL): a source
;    that interrupts at or below the current IRQL is masked and requested at
;    its level.
;
;    PCR->InterruptRequest holds the requested levels, bit n for IRQL n, and
;    a request is dispatched when IRQL drops below it. A request at APC_LEVEL
;    or DISPATCH_LEVEL is a software interrupt, delivered at its level through
;    PCR->InterruptRoutine[level] (KiApcInterrupt, KiDispatchInterrupt) when
;    interrupts are enabled. One above is a hardware interrupt the HAL masked;
;    PCR->InterruptRoutine[level] unmasks its sources so they interrupt again.
;
;    The PCR is the one of the processor whose TPIDR_EL1 holds its address. A
;    thread below DISPATCH_LEVEL with interrupts enabled may be switched to
;    another processor between reading that register and using the PCR, so
;    these routines read and change the PCR with interrupts disabled, and
;    read the register again after any call that may switch.
;
;--

#include "ksarm64.h"
#include "kxarm64.h"

        TEXTAREA

;++
;
; KIRQL
; KeGetCurrentIrql (
;    VOID
;    )
;
; Routine Description:
;
;    This function returns the current IRQL of the processor it runs on.
;
;--

        LEAF_ENTRY KeGetCurrentIrql

        mrs     x9, DAIF
        msr     DAIFSet, #2
        mrs     x10, TPIDR_EL1                  ; PCR
        ldrb    w0, [x10, #PcCurrentIrql]
        msr     DAIF, x9
        ret

        LEAF_END KeGetCurrentIrql

;++
;
; VOID
; KeLowerIrql (
;    IN KIRQL NewIrql
;    )
;
; Routine Description:
;
;    This function lowers IRQL to the specified value and dispatches the
;    requests above it.
;
;--

        LEAF_ENTRY KeLowerIrql

        and     w0, w0, #0xff
        mrs     x9, DAIF
        msr     DAIFSet, #2
        mrs     x10, TPIDR_EL1                  ; PCR
        strb    w0, [x10, #PcCurrentIrql]
        ldr     w1, [x10, #PcInterruptRequest]
        msr     DAIF, x9
        lsr     w1, w1, w0
        lsr     w1, w1, #1
        cbnz    w1, %F10
        ret                                     ; no request above the new IRQL

10      mov     x1, x9
        b       KiDispatchInterruptRequest

        LEAF_END KeLowerIrql

;++
;
; VOID
; KeRaiseIrql (
;    IN KIRQL NewIrql,
;    OUT PKIRQL OldIrql
;    )
;
; Routine Description:
;
;    This function raises IRQL to the specified value and returns the
;    previous IRQL.
;
;--

        LEAF_ENTRY KeRaiseIrql

        mrs     x9, DAIF
        msr     DAIFSet, #2
        mrs     x10, TPIDR_EL1                  ; PCR
        ldrb    w2, [x10, #PcCurrentIrql]
        strb    w0, [x10, #PcCurrentIrql]
        msr     DAIF, x9
        strb    w2, [x1]
        ret

        LEAF_END KeRaiseIrql

;++
;
; KIRQL
; KfRaiseIrql (
;    IN KIRQL NewIrql
;    )
;
; Routine Description:
;
;    This function raises IRQL to the specified value and returns the
;    previous IRQL (the KeRaiseIrql of NT 5).
;
;--

        LEAF_ENTRY KfRaiseIrql

        mrs     x9, DAIF
        msr     DAIFSet, #2
        mrs     x10, TPIDR_EL1                  ; PCR
        ldrb    w1, [x10, #PcCurrentIrql]
        strb    w0, [x10, #PcCurrentIrql]
        msr     DAIF, x9
        mov     w0, w1
        ret

        LEAF_END KfRaiseIrql

;++
;
; KIRQL
; KeRaiseIrqlToDpcLevel (
;    VOID
;    )
;
; KIRQL
; KeRaiseIrqlToSynchLevel (
;    VOID
;    )
;
; Routine Description:
;
;    These functions raise IRQL to DISPATCH_LEVEL, or to SYNCH_LEVEL, and
;    return the previous IRQL.
;
;--

        LEAF_ENTRY KeRaiseIrqlToDpcLevel

        mov     w1, #DISPATCH_LEVEL
        mrs     x9, DAIF
        msr     DAIFSet, #2
        mrs     x10, TPIDR_EL1                  ; PCR
        ldrb    w0, [x10, #PcCurrentIrql]
        strb    w1, [x10, #PcCurrentIrql]
        msr     DAIF, x9
        ret

        LEAF_END KeRaiseIrqlToDpcLevel

        LEAF_ENTRY KeRaiseIrqlToSynchLevel

        mov     w1, #SYNCH_LEVEL
        mrs     x9, DAIF
        msr     DAIFSet, #2
        mrs     x10, TPIDR_EL1                  ; PCR
        ldrb    w0, [x10, #PcCurrentIrql]
        strb    w1, [x10, #PcCurrentIrql]
        msr     DAIF, x9
        ret

        LEAF_END KeRaiseIrqlToSynchLevel

;++
;
; VOID
; KiRequestSoftwareInterrupt (
;    IN KIRQL RequestIrql
;    )
;
; Routine Description:
;
;    This function requests a software interrupt. One above the current IRQL
;    is dispatched at once if interrupts are enabled; otherwise when IRQL
;    drops below it.
;
;--

        LEAF_ENTRY KiRequestSoftwareInterrupt

        and     w0, w0, #0xff
        mrs     x9, DAIF
        msr     DAIFSet, #2
        mrs     x10, TPIDR_EL1                  ; PCR
        mov     w1, #1
        lsl     w1, w1, w0
        ldr     w2, [x10, #PcInterruptRequest]
        orr     w2, w2, w1
        str     w2, [x10, #PcInterruptRequest]
        ldrb    w1, [x10, #PcCurrentIrql]
        msr     DAIF, x9
        cmp     w0, w1
        bls     %F10                            ; at or below the current IRQL
        tbnz    x9, #7, %F10                    ; interrupts disabled
        mov     w0, w1
        mov     x1, x9
        b       KiDispatchInterruptRequest

10      ret

        LEAF_END KiRequestSoftwareInterrupt

;++
;
; VOID
; KiDispatchInterruptRequest (
;    IN KIRQL Irql,
;    IN ULONG64 Psr
;    )
;
; Routine Description:
;
;    This function dispatches the requests above Irql, highest level first. A
;    hardware request is cleared and PCR->InterruptRoutine[level] called with
;    interrupts disabled. A software request is dispatched only if interrupts
;    are enabled in Psr: it is cleared, IRQL raised to its level, then
;    interrupts are enabled and PCR->InterruptRoutine[level] called, which may
;    switch context, here or on return on another processor. Interrupts stay
;    disabled until IRQL is raised, so an interrupt taken during the dispatch
;    nests above the level of the request. Returns at Irql with interrupts as
;    at the call.
;
; Arguments:
;
;    Irql (w0) - the IRQL to dispatch the requests above, and to return at.
;
;    Psr (x1) - the processor state whose interrupt mask says whether
;        software interrupts may be dispatched.
;
;--

        NESTED_ENTRY KiDispatchInterruptRequest

        PROLOG_SAVE_REG_PAIR fp, lr, #-48!
        PROLOG_SAVE_REG_PAIR x19, x20, #16
        PROLOG_SAVE_REG_PAIR x21, x22, #32

        mrs     x22, DAIF
        msr     DAIFSet, #2
        and     w19, w0, #0xff                  ; Irql
        mov     w21, #2
        lsl     w21, w21, w19
        sub     w21, w21, #1                    ; the levels at or below Irql
        tbz     x1, #7, %F10
        orr     w21, w21, #(1 << APC_LEVEL) | (1 << DISPATCH_LEVEL) ; disabled: no software interrupts

10      msr     DAIFSet, #2
        mrs     x20, TPIDR_EL1                  ; PCR of the processor run on now
        ldr     w1, [x20, #PcInterruptRequest]
        bics    w2, w1, w21
        beq     %F30
        clz     w2, w2
        mov     w3, #31
        sub     w2, w3, w2                      ; highest requested level
        mov     w3, #1
        lsl     w3, w3, w2
        bic     w1, w1, w3
        str     w1, [x20, #PcInterruptRequest]
        add     x0, x20, #PcInterruptRoutine
        ldr     x0, [x0, x2, lsl #3]
        mov     x1, #0
        cmp     w2, #DISPATCH_LEVEL
        bhi     %F20
        strb    w2, [x20, #PcCurrentIrql]
        msr     DAIFClr, #2
        blr     x0                              ; software interrupt
        msr     DAIFSet, #2
        mrs     x20, TPIDR_EL1                  ; PCR of the processor run on now
        strb    w19, [x20, #PcCurrentIrql]
        b       %B10

20      blr     x0                              ; unmask the hardware interrupt
        b       %B10

30      msr     DAIF, x22

        EPILOG_RESTORE_REG_PAIR x21, x22, #32
        EPILOG_RESTORE_REG_PAIR x19, x20, #16
        EPILOG_RESTORE_REG_PAIR fp, lr, #48!
        EPILOG_RETURN

        NESTED_END KiDispatchInterruptRequest

;++
;
; BOOLEAN
; KiDisableInterrupts (
;    VOID
;    )
;
; Routine Description:
;
;    This function disables interrupts and returns TRUE if they were enabled.
;
;--

        LEAF_ENTRY KiDisableInterrupts

        mrs     x9, DAIF
        msr     DAIFSet, #2
        ubfx    x0, x9, #7, #1
        eor     w0, w0, #1
        ret

        LEAF_END KiDisableInterrupts

;++
;
; VOID
; KiRestoreInterrupts (
;    IN BOOLEAN Enable
;    )
;
; Routine Description:
;
;    This function enables interrupts if Enable is TRUE.
;
;--

        LEAF_ENTRY KiRestoreInterrupts

        tst     w0, #0xff
        beq     %F10
        msr     DAIFClr, #2
10      ret

        LEAF_END KiRestoreInterrupts

        END
