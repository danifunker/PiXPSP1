;++
;
; Module Name:
;
;    start.asm
;
; Abstract:
;
;    The reset entry of the ARC firmware for ARM64 (arm\start.asm for the
;    Raspberry Pi 4 in its 64-bit state): the first bytes of the image, which
;    the Pi's GPU firmware loads at 0x80000 (config.txt: arm_64bit=1) and
;    enters at exception level 2 with the address of the device tree in x0, as
;    QEMU's raspi4b does with a -kernel that is not an ELF file. The word at
;    offset 8 is the size of the image, which the build writes (pe2img).
;
;    The boot processor enters here; the other three wait in the stub of the
;    GPU firmware (QEMU's the same) for an address in the doublewords at 0xD8,
;    0xE0, 0xE8 and 0xF0, and enter here as well when the firmware writes this
;    one there (FwStartProcessors). Each processor leaves level 2 for level 1
;    for good: level 2 is set to trap nothing, to translate nothing a second
;    time and to give level 1 the timers and the processor's identification
;    (as the EFI loader's BlArm64LeaveLevel2 leaves it); then it allows the
;    floating point registers. The first one sets up its stack and calls the
;    firmware with the device tree; another takes its own stack and waits in
;    the firmware for its restart block (FwSecondaryStartup).
;
;    Nothing here may need a base relocation or a literal: the image runs where
;    the build relocated it to, and the addresses are formed from the program
;    counter.
;
;--

#include "ksarm64.h"

        EXPORT  FwStart
        EXPORT  FwPi5Reset
        EXPORT  FwInitialStackTop
        IMPORT  cmain
        IMPORT  FwSecondaryStartup

;
; The stack of each secondary processor.
;

#define FW_PROCESSOR_STACK 0x2000
#define FW_SECONDARY_PROCESSORS 3

        AREA    |.text|, CODE, READONLY, ALIGN=6

FwStart
        b       FwStart1
        nop
        DCD     0                               ; the size of the image
        DCD     0

FwStart1
        mov     x20, x0                         ; the device tree
;
; The status light of the board on (the green one of a Raspberry Pi 4, GPIO
; 42, an output set high): the first sign that the firmware runs, before
; anything can fail. cmain turns it off when the translation is on (main.c
; has what the light says after that).
;
        mrs     x1, MIDR_EL1
        ubfx    x1, x1, #4, #12
        movz    x2, #0xD08
        cmp     x1, x2
        bne     FwStart0
        movz    x2, #0x0010
        movk    x2, #0xFE20, lsl #16            ; GPFSEL4
        ldr     w3, [x2]
        bic     w3, w3, #0x1c0
        orr     w3, w3, #0x40
        str     w3, [x2]
        mov     w3, #0x400
        str     w3, [x2, #0x10]                 ; GPSET1
FwStart0
        mrs     x1, CurrentEL
        ubfx    x1, x1, #2, #2
        cmp     x1, #2
        bne     FwStart2

        mov     x1, #0x80000000                 ; HCR_EL2: level 1 is AArch64, nothing trapped
        msr     HCR_EL2, x1
        mov     x1, #3                          ; the counters and timers belong to level 1
        msr     CNTHCTL_EL2, x1
        msr     CNTVOFF_EL2, xzr
        mov     x1, #0x33ff                     ; no trap of the floating point registers
        msr     CPTR_EL2, x1
        msr     HSTR_EL2, xzr
        mrs     x1, MIDR_EL1                    ; the identification level 1 reads
        msr     VPIDR_EL2, x1
        mrs     x1, MPIDR_EL1
        msr     VMPIDR_EL2, x1
        movz    x1, #0x0800                     ; SCTLR_EL1: its bits that read as one,
        movk    x1, #0x30d0, lsl #16            ; the MMU and the caches off
        msr     SCTLR_EL1, x1
        mov     x1, #0x3c5                      ; level 1 on its own stack pointer, all masked
        msr     SPSR_EL2, x1
        adr     x1, FwStart2
        msr     ELR_EL2, x1
        eret

FwStart2
        msr     DAIFSet, #0xf
        mov     x1, #0x300000                   ; CPACR_EL1: the floating point registers
        msr     CPACR_EL1, x1
        isb

        mrs     x1, MPIDR_EL1
        ands    x1, x1, #3
        bne     FwStart4

        adrp    x2, FwInitialStackTop
        add     x2, x2, FwInitialStackTop
        mov     sp, x2
        mov     x29, #0
        mov     x0, x20
        bl      cmain
FwStart3
        wfi
        b       FwStart3

FwStart4
        adrp    x2, FwProcessorStacks           ; processor n: the top of stack n
        add     x2, x2, FwProcessorStacks
        add     x2, x2, x1, lsl #13
        mov     sp, x2
        mov     x29, #0
        mov     x0, x1
        bl      FwSecondaryStartup              ; x0 = processor number
        b       FwStart3

FwPi5Reset
        movz    x0, #0x8400, lsl #16
        add     x0, x0, #9                      ; PSCI SYSTEM_RESET
        smc     #0
        ret

; The stack of the firmware and those of the secondary processors.
        AREA    |.bss|, NOINIT, READWRITE, ALIGN=4
FwInitialStack
        SPACE   0x10000
FwInitialStackTop
FwProcessorStacks
        SPACE   FW_PROCESSOR_STACK * FW_SECONDARY_PROCESSORS

        END
