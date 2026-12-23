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
; HalpVmwareCall (
;    IN OUT PULONG64 Registers
;    )
;
; Routine Description:
;
;    The guest call of a VMware hypervisor (halvmw.c): six registers in,
;    the same six out. x7 says what port instruction of an x86 machine
;    this stands for (a 32-bit read with the port in x3), with 0x86 in
;    its upper half; the read of MDCCSR_EL0 (written out, since it reads
;    into the zero register) is what the hypervisor intercepts. On a
;    machine without that hypervisor the read does nothing.
;
;--

        LEAF_ENTRY HalpVmwareCall
        mov     x8, x0
        ldp     x0, x1, [x8]
        ldp     x2, x3, [x8, #16]
        ldp     x4, x5, [x8, #32]
        mov     x7, #0xE
        movk    x7, #0x86, lsl #32
        DCD     0xD533011F
        stp     x0, x1, [x8]
        stp     x2, x3, [x8, #16]
        stp     x4, x5, [x8, #32]
        ret
        LEAF_END HalpVmwareCall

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
;    IN ULONG64 Argument3,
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

        cbz     w4, %F10
        hvc     #0
        ret
10      smc     #0
        ret

        LEAF_END HalpPsciCall

;++
;
; VOID
; HalpCleanDcacheRange (
;    IN PVOID BaseAddress,
;    IN ULONG Length
;    )
;
; Routine Description:
;
;    Writes a range of memory back from the data cache: what a processor
;    reads before its caches are on.
;
;--

        LEAF_ENTRY HalpCleanDcacheRange

        mov     w1, w1
        cbz     x1, %F20
        add     x1, x0, x1                      ; end
        mrs     x2, CTR_EL0
        mov     x4, #4
        ubfx    x3, x2, #16, #4                 ; log2 of the words of a data cache line
        lsl     x3, x4, x3
        sub     x6, x3, #1
        bic     x7, x0, x6
10      dc      cvac, x7
        add     x7, x7, x3
        cmp     x7, x1
        blo     %B10
        dsb     sy
20      ret

        LEAF_END HalpCleanDcacheRange

;++
;
; VOID
; HalFlushDcacheRange (
;    IN PVOID BaseAddress,
;    IN ULONG Length
;    )
;
; Routine Description:
;
;    Writes a range of memory back from the data caches and takes it out of
;    them (DC CIVAC, which reaches every processor of the inner shareable
;    domain): what a device that reads or writes memory itself, without the
;    processor's caches, needs before and after. The range is mapped in the
;    current address space. Exported: the V3D driver flushes the buffers a
;    process has mapped.
;
;--

        LEAF_ENTRY HalFlushDcacheRange

        mov     w1, w1
        cbz     x1, %F20
        add     x1, x0, x1                      ; end
        mrs     x2, CTR_EL0
        mov     x4, #4
        ubfx    x3, x2, #16, #4                 ; log2 of the words of a data cache line
        lsl     x3, x4, x3
        sub     x6, x3, #1
        bic     x7, x0, x6
10      dc      civac, x7
        add     x7, x7, x3
        cmp     x7, x1
        blo     %B10
        dsb     sy
20      ret

        LEAF_END HalFlushDcacheRange

;++
;
; ULONG64
; HalpSwitchUserTable (
;    IN ULONG64 Table
;    )
;
; Routine Description:
;
;    Makes a translation table the one of the user half of the address space
;    on this processor and returns the one that was (halfw.c). Called with
;    interrupts disabled.
;
;--

        LEAF_ENTRY HalpSwitchUserTable

        mrs     x1, TTBR0_EL1
        msr     TTBR0_EL1, x0
        isb
        tlbi    vmalle1
        dsb     nsh
        isb
        mov     x0, x1
        ret

        LEAF_END HalpSwitchUserTable

;++
;
; ULONG64
; HalpCallFirmware (
;    IN ULONG64 Function,
;    IN ULONG64 Argument1,
;    IN ULONG64 Argument2
;    )
;
; Routine Description:
;
;    Calls a function of the firmware with two arguments. The firmware
;    follows the procedure call standard but may use the platform register,
;    which is the kernel's: it is kept.
;
;--

        NESTED_ENTRY HalpCallFirmware

        PROLOG_SAVE_REG_PAIR fp, lr, #-32!
        str     x18, [sp, #16]
        mov     x9, x0
        mov     x0, x1
        mov     x1, x2
        blr     x9
        ldr     x18, [sp, #16]
        EPILOG_RESTORE_REG_PAIR fp, lr, #32!
        EPILOG_RETURN

        NESTED_END HalpCallFirmware

#if !defined(NT_UP)

;++
;
; HalpProcessorStart
;
; Routine Description:
;
;    Where the firmware enters a processor that is started (halmp.c): at
;    this routine's physical address, with the translation off, at exception
;    level 1 or 2, x0 the physical address of the start block. The code is
;    position independent and reads nothing but the block.
;
;    From level 2 the processor goes to level 1 as the loader takes the
;    first processor there: level 1 is 64-bit, its timers and its floating
;    point are not trapped. Then the translation of the first processor is
;    set, with the table that maps this code at its physical address for the
;    user half, and the routine goes on at its mapped continuation.
;
;    The offsets of the start block (HALP_PROCESSOR_START):
;
;--

#define PsIdentityTable 0
#define PsSystemTable 8
#define PsTranslationControl 16
#define PsMemoryAttributes 24
#define PsSystemControl 32
#define PsContinue 40
#define PsKernelTable 48
#define PsLoaderBlock 56
#define PsEntry 64

        LEAF_ENTRY HalpProcessorStart

        msr     DAIFSet, #0xf
        mrs     x9, CurrentEL
        cmp     x9, #8
        bne     %F10

;
; Exception level 2: leave it for level 1.
;

        mov     x9, #0x80000000                 ; HCR_EL2.RW: level 1 is 64-bit
        msr     HCR_EL2, x9
        mrs     x9, CNTHCTL_EL2
        orr     x9, x9, #3                      ; the counter and the timers of level 1
        msr     CNTHCTL_EL2, x9
        msr     CNTVOFF_EL2, xzr
        mov     x9, #0x33ff                     ; CPTR_EL2: nothing trapped
        msr     CPTR_EL2, x9
        mrs     x9, MIDR_EL1
        msr     VPIDR_EL2, x9
        mrs     x9, MPIDR_EL1
        msr     VMPIDR_EL2, x9
        mov     x9, #0x0800                     ; SCTLR_EL1: its reset value, translation off
        movk    x9, #0x30d0, lsl #16
        msr     SCTLR_EL1, x9
        mov     x9, #0x3c5                      ; level 1 on its own stack, interrupts masked
        msr     SPSR_EL2, x9
        adr     x9, %F10
        msr     ELR_EL2, x9
        eret

;
; A processor that waited in firmware which translates (the Raspberry Pi's,
; at the same addresses as memory's) comes here with that translation on and
; the caches off: the translation is turned off, as the rest expects it. A
; processor whose data cache is off has it emptied before it is turned on:
; what it holds is from before the processor's reset, or nothing.
;

10      mrs     x9, SCTLR_EL1
        tbnz    x9, #2, %F60                    ; the data cache is on
        bic     x9, x9, #1                      ; M
        msr     SCTLR_EL1, x9
        isb

        mrs     x14, CLIDR_EL1
        mov     x15, #0                         ; the level, times two
20      add     x16, x15, x15, lsr #1           ; three bits a level
        lsr     x17, x14, x16
        and     x17, x17, #7
        cmp     x17, #2                         ; a data or unified cache at this level
        blt     %F50
        msr     CSSELR_EL1, x15
        isb
        mrs     x17, CCSIDR_EL1
        and     x16, x17, #7
        add     x16, x16, #4                    ; the shift of a set
        ubfx    x1, x17, #3, #10                ; ways - 1
        clz     w2, w1                          ; the shift of a way
        ubfx    x3, x17, #13, #15               ; sets - 1
30      mov     x4, x1
40      lsl     x5, x4, x2
        orr     x6, x15, x5
        lsl     x5, x3, x16
        orr     x6, x6, x5
        dc      isw, x6
        subs    x4, x4, #1
        bge     %B40
        subs    x3, x3, #1
        bge     %B30
50      add     x15, x15, #2
        cmp     x15, #14
        blt     %B20
        msr     CSSELR_EL1, xzr
        dsb     sy
        isb

60      ldr     x9, [x0, #PsMemoryAttributes]
        msr     MAIR_EL1, x9
        ldr     x9, [x0, #PsTranslationControl]
        msr     TCR_EL1, x9
        ldr     x9, [x0, #PsIdentityTable]
        msr     TTBR0_EL1, x9
        ldr     x9, [x0, #PsSystemTable]
        msr     TTBR1_EL1, x9
        isb
        tlbi    vmalle1
        ic      iallu
        dsb     nsh
        isb
        ldr     x10, [x0, #PsContinue]
        ldr     x11, [x0, #PsKernelTable]
        ldr     x12, [x0, #PsLoaderBlock]
        ldr     x13, [x0, #PsEntry]
        ldr     x9, [x0, #PsSystemControl]
        msr     SCTLR_EL1, x9                   ; translation and caches on
        isb
        br      x10

        LEAF_END HalpProcessorStart

        LEAF_ENTRY HalpProcessorStartEnd
        ret
        LEAF_END HalpProcessorStartEnd

;++
;
; HalpProcessorStartMapped
;
; Routine Description:
;
;    The continuation of HalpProcessorStart at its address in the system:
;    the kernel's table takes the place of the temporary one, and the
;    processor enters the kernel.
;
;       x11 - the kernel's translation table
;       x12 - the loader block
;       x13 - the entry of the kernel
;
;--

        LEAF_ENTRY HalpProcessorStartMapped

        msr     TTBR0_EL1, x11
        isb
        tlbi    vmalle1
        dsb     nsh
        isb
        mov     x0, x12
        mov     x29, #0
        mov     x30, #0
        br      x13

        LEAF_END HalpProcessorStartMapped

#endif

        END
