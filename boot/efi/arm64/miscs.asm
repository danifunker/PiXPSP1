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
;      - the memory management unit and the caches on as the firmware had
;        them (SCTLR_EL1 is not changed), the vector base still the
;        firmware's and no longer mapped: the kernel sets its own first;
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
