;++
;
; Module Name:
;
;    miscs.asm
;
; Abstract:
;
;    What the ARM64 loader does to the processor (in place of ia64\miscs.s):
;    the system half of the address space, the caches after an image is
;    loaded, and the transfer to the kernel.
;
;--

#include "ksarm64.h"
#include "kxarm64.h"

        TEXTAREA

;++
;
; ULONG
; BlArm64CurrentLevel (
;    VOID
;    )
;
; Routine Description:
;
;    Returns the exception level the loader runs at (1 or 2).
;
;--

        LEAF_ENTRY BlArm64CurrentLevel
        mrs     x0, CurrentEL
        ubfx    x0, x0, #2, #2
        ret
        LEAF_END BlArm64CurrentLevel

;++
;
; ULONGLONG
; BlArm64Level2Table (
;    VOID
;    )
;
; ULONGLONG
; BlArm64Level2Control (
;    VOID
;    )
;
; Routine Description:
;
;    Return the translation table base and the translation control of
;    exception level 2 (TTBR0_EL2, TCR_EL2). Only for a loader that runs
;    there.
;
;--

        LEAF_ENTRY BlArm64Level2Table
        mrs     x0, TTBR0_EL2
        ret
        LEAF_END BlArm64Level2Table

        LEAF_ENTRY BlArm64Level2Control
        mrs     x0, TCR_EL2
        ret
        LEAF_END BlArm64Level2Control

;++
;
; VOID
; BlArm64LeaveLevel2 (
;    VOID
;    )
;
; Routine Description:
;
;    Takes the loader, and the firmware with it, from exception level 2 to
;    level 1. Firmware that was started at level 2 (a Raspberry Pi's, or
;    QEMU's with virtualization) runs there with the one translation that
;    level has; the kernel runs at level 1 and its half of the address space
;    exists only there. So the state the firmware runs in is copied to the
;    registers of level 1 - its translation of the first half, the memory
;    attributes, the vector base, the system control - level 2 is set to
;    trap nothing and to keep no translation of its own between, and the
;    routine returns to its caller at level 1 on the same stack, with
;    interrupts as they were. The firmware's code tells the level it runs at
;    wherever the registers differ, and goes on at level 1.
;
;    The page table entries of the two levels differ in two bits, which
;    BlArm64Level1Tables (memory.c) sets right before this is called.
;
;    Level 2 is left as it is otherwise: its vector base stays the
;    firmware's, and nothing returns there.
;
;--

        LEAF_ENTRY BlArm64LeaveLevel2

        mrs     x0, TTBR0_EL2
        msr     TTBR0_EL1, x0
        mrs     x0, MAIR_EL2
        msr     MAIR_EL1, x0

        mrs     x0, TCR_EL2
        and     x1, x0, #0xffff                 ; T0SZ, IRGN0, ORGN0, SH0, TG0: the same bits
        ubfx    x2, x0, #16, #3                 ; PS: the physical address size
        orr     x1, x1, x2, lsl #32             ; (IPS)
        ubfx    x2, x0, #20, #1                 ; TBI
        orr     x1, x1, x2, lsl #37             ; (TBI0)
        orr     x1, x1, #0x800000               ; EPD1: no second half yet
        msr     TCR_EL1, x1

        mrs     x0, VBAR_EL2
        msr     VBAR_EL1, x0
        mrs     x0, TPIDR_EL2
        msr     TPIDR_EL1, x0
        mov     x0, #0x300000                   ; FPEN: floating point not trapped
        msr     CPACR_EL1, x0
        mrs     x0, SCTLR_EL2
        msr     SCTLR_EL1, x0

        ;
        ; Level 2: level 1 is AArch64 and nothing of it is trapped or
        ; translated a second time; it reads the processor's own
        ; identification, and has the timers.
        ;

        mov     x0, #0x80000000                 ; HCR_EL2.RW
        msr     HCR_EL2, x0
        mov     x0, #0x33ff
        msr     CPTR_EL2, x0
        mov     x0, #0
        msr     HSTR_EL2, x0
        mrs     x0, MIDR_EL1
        msr     VPIDR_EL2, x0
        mrs     x0, MPIDR_EL1
        msr     VMPIDR_EL2, x0
        mrs     x0, CNTHCTL_EL2
        orr     x0, x0, #3                      ; EL1PCTEN, EL1PCEN
        msr     CNTHCTL_EL2, x0
        mov     x0, #0
        msr     CNTVOFF_EL2, x0

        ;
        ; An interrupt controller with a system register interface (GICv3):
        ; level 1 uses the interface, and there is no virtual one.
        ;

        mrs     x0, ID_AA64PFR0_EL1
        ubfx    x0, x0, #24, #4
        cbz     x0, %F10
        dcd     0xd53cc9a0                      ; mrs x0, ICC_SRE_EL2 (the assembler has no names for these)
        orr     x0, x0, #0xf                    ; Enable, DIB, DFB, SRE
        dcd     0xd51cc9a0                      ; msr ICC_SRE_EL2, x0
        isb
        mov     x0, #7
        dcd     0xd518cca0                      ; msr ICC_SRE_EL1, x0
        dcd     0xd51ccb1f                      ; msr ICH_HCR_EL2, xzr
10
        isb
        tlbi    alle1
        dsb     nsh
        isb

        mov     x0, sp
        msr     SP_EL1, x0
        msr     ELR_EL2, x30
        mrs     x0, DAIF
        mov     x1, #5                          ; level 1, on its own stack pointer
        orr     x0, x0, x1
        dcd     0xd51c4000                      ; msr SPSR_EL2, x0
        eret

        LEAF_END BlArm64LeaveLevel2

;++
;
; VOID
; BlArm64EnableSystemHalf (
;    IN ULONGLONG RootTable
;    )
;
; Routine Description:
;
;    Has the processor translate the second half of the address space by
;    the second half of the kernel's top level page table, beside the
;    firmware's translation of the first half, which stays as it is.
;
;    The memory attributes of the kernel's pages are the upper four of
;    MAIR_EL1 (ARM64_MAIR_VALUE, ntos\inc\arm64.h); the lower four stay the
;    firmware's. Of the translation control register only the fields of the
;    second half change: 47 bits of address (T1SZ 17), pages of 4 KB, table
;    walks in cached, inner shareable memory.
;
; Arguments:
;
;    RootTable (x0) - the physical address of the top level page table.
;
;--

        LEAF_ENTRY BlArm64EnableSystemHalf

        mrs     x1, MAIR_EL1
        and     x1, x1, #0xffffffff
        movz    x2, #0x00ff, lsl #32            ; (ARM64_MAIR_VALUE)
        movk    x2, #0x0044, lsl #48
        orr     x1, x1, x2
        msr     MAIR_EL1, x1

        add     x0, x0, #0x800                  ; the second half of the table
        msr     TTBR1_EL1, x0

        mrs     x1, TCR_EL1
        and     x1, x1, #0xffffffff0000ffff     ; T1SZ, A1, EPD1, IRGN1, ORGN1, SH1, TG1
        movz    x2, #0xb511, lsl #16            ; TG1 4 KB, SH1 inner, ORGN1 and IRGN1 write-back, T1SZ 17
        orr     x1, x1, x2
        msr     TCR_EL1, x1
        isb

        tlbi    vmalle1
        dsb     nsh
        isb
        ret

        LEAF_END BlArm64EnableSystemHalf

;++
;
; VOID
; FlipToPhysical (
;    VOID
;    )
;
; VOID
; FlipToVirtual (
;    VOID
;    )
;
; Routine Description:
;
;    The shared sources of the EFI loader call these around every call of
;    the firmware: IA64 changes its addressing mode in them. Here the
;    firmware's translation and the kernel's are in force together, so there
;    is nothing to change.
;
;--

        LEAF_ENTRY FlipToPhysical
        ret
        LEAF_END FlipToPhysical

        LEAF_ENTRY FlipToVirtual
        ret
        LEAF_END FlipToVirtual

;++
;
; VOID
; BlArm64EnableCaches (
;    VOID
;    )
;
; Routine Description:
;
;    Turns the data and instruction caches on if the firmware runs without
;    them, as the Raspberry Pi's does (the port's own ARC firmware, whose
;    devices share memory with the board's graphics processor). The kernel
;    expects them on and never turns them on itself. Called when the
;    firmware's boot services have ended.
;
;    What the caches hold from before is dropped first: the data caches by
;    set and way at each level (nothing in them is newer than memory, since
;    they were off), then the instruction cache.
;
;--

        LEAF_ENTRY BlArm64EnableCaches

        mrs     x0, SCTLR_EL1
        tbnz    x0, #2, %F60                    ; the data cache is on

        mrs     x0, CLIDR_EL1
        mov     x10, #0                         ; the level, times two
10      add     x2, x10, x10, lsr #1            ; three bits a level
        lsr     x1, x0, x2
        and     x1, x1, #7
        cmp     x1, #2                          ; a data or unified cache at this level
        blt     %F40
        msr     CSSELR_EL1, x10
        isb
        mrs     x1, CCSIDR_EL1
        and     x2, x1, #7
        add     x2, x2, #4                      ; the shift of a set
        ubfx    x4, x1, #3, #10                 ; ways - 1
        clz     w5, w4                          ; the shift of a way
        ubfx    x7, x1, #13, #15                ; sets - 1
20      mov     x9, x4
30      lsl     x6, x9, x5
        orr     x11, x10, x6
        lsl     x6, x7, x2
        orr     x11, x11, x6
        dc      isw, x11
        subs    x9, x9, #1
        bge     %B30
        subs    x7, x7, #1
        bge     %B20
40      add     x10, x10, #2
        cmp     x10, #14
        blt     %B10
        msr     CSSELR_EL1, xzr
        dsb     sy
        ic      iallu
        dsb     sy
        isb

        mrs     x0, SCTLR_EL1
        orr     x0, x0, #0x4                    ; C
        orr     x0, x0, #0x1000                 ; I
        msr     SCTLR_EL1, x0
        isb
60      ret

        LEAF_END BlArm64EnableCaches

;++
;
; VOID
; BlArm64FlushCode (
;    IN PVOID Base,
;    IN SIZE_T Length
;    )
;
; Routine Description:
;
;    Makes instructions that were written to memory as data the ones the
;    processor fetches: cleans the data cache and invalidates the instruction
;    cache over the range.
;
; Arguments:
;
;    Base (x0) - the address of the range.
;
;    Length (x1) - its length in bytes.
;
;--

        LEAF_ENTRY BlArm64FlushCode

        cbz     x1, %F30
        add     x1, x0, x1                      ; end
        mrs     x2, CTR_EL0
        mov     x4, #4
        ubfx    x3, x2, #16, #4                 ; DminLine: log2 of the words of a line
        lsl     x3, x4, x3
        and     x5, x2, #0xf                    ; IminLine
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
20      ic      ivau, x7
        add     x7, x7, x5
        cmp     x7, x1
        blo     %B20
        dsb     ish
        isb
30      ret

        LEAF_END BlArm64FlushCode

;++
;
; VOID
; BlArm64TransferToKernel (
;    IN PVOID Entry,
;    IN PLOADER_PARAMETER_BLOCK LoaderBlock,
;    IN ULONGLONG RootTable,
;    IN ULONG_PTR Stack
;    )
;
; Routine Description:
;
;    Leaves the loader for the kernel. The firmware's boot services have
;    ended; the loader runs in KSEG0. What the kernel finds:
;
;      - exception level 1 on its own stack pointer (SP_EL1), the kernel
;        stack of the loader block; interrupts, aborts and debug exceptions
;        masked; x29 and x30 zero;
;
;      - the memory management unit on as the firmware had it and the caches
;        on (BlArm64EnableCaches, if the firmware ran without them), the
;        vector base still the firmware's and no longer mapped: the kernel
;        sets its own first;
;
;      - both halves of the address space translated by the top level page
;        table: TTBR0_EL1 the table, TTBR1_EL1 its second half, each 47 bits
;        of address with pages of 4 KB; nothing is mapped in the first half;
;
;      - MAIR_EL1 holding ARM64_MAIR_VALUE alone;
;
;      - x0 the loader block.
;
; Arguments:
;
;    Entry (x0) - the kernel's entry point.
;
;    LoaderBlock (x1) - the loader parameter block.
;
;    RootTable (x2) - the physical address of the top level page table.
;
;    Stack (x3) - the initial kernel stack (its highest address).
;
; Return Value:
;
;    None: the kernel does not return.
;
;--

        LEAF_ENTRY BlArm64TransferToKernel

        msr     DAIFSet, #0xf
        msr     SPSel, #1
        mov     sp, x3

        msr     TTBR0_EL1, x2
        mrs     x4, TCR_EL1
        and     x4, x4, #0xffffffffffff0000     ; T0SZ, EPD0, IRGN0, ORGN0, SH0, TG0
        movz    x5, #0x3511                     ; TG0 4 KB, SH0 inner, ORGN0 and IRGN0 write-back, T0SZ 17
        orr     x4, x4, x5
        msr     TCR_EL1, x4
        movz    x5, #0x00ff, lsl #32            ; (ARM64_MAIR_VALUE)
        movk    x5, #0x0044, lsl #48
        msr     MAIR_EL1, x5

;
; What the firmware may have set and the kernel does not reckon with: in
; the system control register "write implies execute never" (WXN, bit 19:
; the kernel has pages that are written and run, and with it a thread that
; started in one faulted without end: VMware Fusion, 2026-12-23); in the
; translation control register the hardware's own keeping of the accessed
; and dirty bits (HA and HD, bits 39 and 40: the memory manager keeps them).
; (TCR_EL1 was written above; it is read again here.)
;

        mrs     x4, SCTLR_EL1
        bic     x4, x4, #0x80000
        orr     x4, x4, #0x800000               ; SPAN: exceptions leave PAN alone (kernel\ke\arm64\kearm64.c)
        msr     SCTLR_EL1, x4
        mrs     x4, TCR_EL1
        bic     x4, x4, #0x18000000000
        msr     TCR_EL1, x4
        isb

        tlbi    vmalle1
        dsb     nsh
        isb

        mov     x9, x0
        mov     x0, x1
        mov     x18, #0
        mov     x29, #0
        mov     x30, #0
        br      x9

        LEAF_END BlArm64TransferToKernel

        END
