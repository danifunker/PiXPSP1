;++
;
; Module Name:
;
;    halasm.asm
;
; Abstract:
;
;    The assembly of the ARM64 HAL: the interrupt mask, the wait for an
;    interrupt, the caches, and the call of the firmware's power interface.
;
;--

#include "kxarm64.h"

        TEXTAREA

;++
;
; ULONG64
; HalpDisableInterrupts (
;    VOID
;    )
;
; VOID
; HalpRestoreInterrupts (
;    IN ULONG64 Psr
;    )
;
; Routine Description:
;
;    The first disables interrupts and returns the interrupt masks as they
;    were; the second enables interrupts if they were enabled in the masks
;    it is given.
;
;--

        LEAF_ENTRY HalpDisableInterrupts
        mrs     x0, DAIF
        msr     DAIFSet, #2
        ret
        LEAF_END HalpDisableInterrupts

        LEAF_ENTRY HalpRestoreInterrupts
        tbnz    x0, #7, %F10
        msr     DAIFClr, #2
10      ret
        LEAF_END HalpRestoreInterrupts

;++
;
; VOID
; HalpWaitForInterrupt (
;    VOID
;    )
;
; Routine Description:
;
;    Waits for an interrupt with interrupts disabled (the processor wakes
;    for a pending interrupt whatever its mask), then enables them, so that
;    the interrupt is taken.
;
;--

        LEAF_ENTRY HalpWaitForInterrupt
        wfi
        msr     DAIFClr, #2
        ret
        LEAF_END HalpWaitForInterrupt

;++
;
; VOID
; HalSweepDcache (
;    VOID
;    )
;
; Routine Description:
;
;    Cleans and invalidates the data caches of the current processor, every
;    level, by set and way.
;
;--

        LEAF_ENTRY HalSweepDcache

        dmb     sy
        mrs     x0, CLIDR_EL1
        ubfx    x3, x0, #24, #3                 ; level of coherence
        cbz     x3, %F50
        mov     x10, #0                         ; the level, shifted left once
10      add     x2, x10, x10, lsr #1
        lsr     x1, x0, x2
        and     x1, x1, #7                      ; the cache type of the level
        cmp     x1, #2
        blo     %F40                            ; no data cache at this level
        msr     CSSELR_EL1, x10
        isb
        mrs     x1, CCSIDR_EL1
        and     x2, x1, #7
        add     x2, x2, #4                      ; log2 of the line size
        ubfx    x4, x1, #3, #10                 ; ways - 1
        clz     w5, w4                          ; the shift of the way
        ubfx    x7, x1, #13, #15                ; sets - 1
20      mov     x9, x7                          ; set
30      lsl     x6, x4, x5
        orr     x11, x10, x6
        lsl     x6, x9, x2
        orr     x11, x11, x6
        dc      cisw, x11
        subs    x9, x9, #1
        bge     %B30
        subs    x4, x4, #1
        bge     %B20
40      add     x10, x10, #2
        cmp     x10, x3, lsl #1
        blo     %B10
50      mov     x10, #0
        msr     CSSELR_EL1, x10
        dsb     sy
        isb
        ret

        LEAF_END HalSweepDcache

;++
;
; VOID
; HalSweepIcache (
;    VOID
;    )
;
; Routine Description:
;
;    Invalidates the instruction caches of all processors.
;
;--

        LEAF_ENTRY HalSweepIcache
        ic      ialluis
        dsb     ish
        isb
        ret
        LEAF_END HalSweepIcache

;++
;
; VOID
; HalSweepIcacheRange (
;    IN PVOID BaseAddress,
;    IN ULONG Length
;    )
;
; Routine Description:
;
;    Makes instructions that were written to a range of memory the ones the
;    processors fetch: cleans the data cache over the range and invalidates
;    the instruction cache over it, on all processors.
;
;--

        LEAF_ENTRY HalSweepIcacheRange

        mov     w1, w1
        cbz     x1, %F40
        add     x1, x0, x1                      ; end
        mrs     x2, CTR_EL0
        mov     x4, #4
        ubfx    x3, x2, #16, #4                 ; log2 of the words of a data cache line
        lsl     x3, x4, x3
        and     x5, x2, #0xf                    ; of an instruction cache line
        lsl     x5, x4, x5
        sub     x6, x3, #1
        bic     x7, x0, x6
10      dc      cvau, x7
        add     x7, x7, x3
        cmp     x7, x1
        blo     %B10
        dsb     ish
        sub     x6, x5, #1
        bic     x7, x0, x6
30      ic      ivau, x7
        add     x7, x7, x5
        cmp     x7, x1
        blo     %B30
        dsb     ish
        isb
40      ret

        LEAF_END HalSweepIcacheRange

;++
;
; ULONG64
; HalpPsciCall (
;    IN ULONG64 Function,
;    IN ULONG64 Argument1,
;    IN ULONG64 Argument2,
;    IN BOOLEAN UseHvc
;    )
;
; Routine Description:
;
;    Calls the firmware's power state coordination interface (PSCI): by a
;    hypervisor call or by a secure monitor call, as the ACPI tables say.
;
;--

        LEAF_ENTRY HalpPsciCall
        cbz     w3, %F10
        hvc     #0
        ret
10      smc     #0
        ret
        LEAF_END HalpPsciCall

        END
