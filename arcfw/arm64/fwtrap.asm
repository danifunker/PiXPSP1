;++
;
; Module Name:
;
;    fwtrap.asm
;
; Abstract:
;
;    The ARC firmware's program transfers and its exception vectors for ARM64
;    (arm\fwtrap.asm; the ARM64 part of FW\MIPS\FWTRAP.S). The firmware keeps
;    no unwind data: nothing unwinds through it.
;
;--

#include "ksarm64.h"

        IMPORT  FwPrivateExecute
        IMPORT  FwTemporaryStack
        IMPORT  FwBootSystem
        IMPORT  FwInitialStackTop
        IMPORT  FwExceptionReport

        AREA    |.text|, CODE, READONLY, ALIGN=6

;
; VOID FwpTransfer(ULONG ExecAddr, ULONG StackAddr, ULONG Argc, PCHAR Argv[],
;                  PCHAR Envp[])
;
; Call a loaded program at ExecAddr on the stack StackAddr with its arguments,
; and return on the firmware's stack when it returns. The addresses are 32 bits
; wide, as the ARC interface has them: the upper halves of their registers hold
; nothing.
;

        EXPORT  FwpTransfer
FwpTransfer
        stp     x29, x30, [sp, #-32]!
        stp     x19, x20, [sp, #16]
        mov     x29, sp
        mov     x19, sp
        mov     w9, w0
        and     w1, w1, #0xfffffff0
        mov     sp, x1
        mov     w0, w2
        mov     x1, x3
        mov     x2, x4
        blr     x9
        mov     sp, x19
        ldp     x19, x20, [sp, #16]
        ldp     x29, x30, [sp], #32
        ret

;
; ARC_STATUS FwExecute(PCHAR Path, ULONG Argc, PCHAR Argv[], PCHAR Envp[])
;
; Load and invoke a program from the firmware's temporary stack, as the running
; program and its stack may be overwritten by the one loaded (FwPrivateExecute),
; and return to the caller's stack when it returns.
;

        EXPORT  FwExecute
FwExecute
        stp     x29, x30, [sp, #-32]!
        stp     x19, x20, [sp, #16]
        mov     x29, sp
        mov     x19, sp
        adrp    x9, FwTemporaryStack
        add     x9, x9, FwTemporaryStack
        ldr     w9, [x9]                        ; (a ULONG)
        and     w9, w9, #0xfffffff0
        mov     sp, x9
        bl      FwPrivateExecute
        mov     sp, x19
        ldp     x19, x20, [sp, #16]
        ldp     x29, x30, [sp], #32
        ret

;
; VOID FwpEnterInteractiveMode(VOID)
;
; Return to the boot manager on the firmware's initial stack, abandoning the
; program that called.
;

        EXPORT  FwpEnterInteractiveMode
FwpEnterInteractiveMode
        adrp    x9, FwInitialStackTop
        add     x9, x9, FwInitialStackTop
        mov     sp, x9
        mov     x29, #0
        b       FwBootSystem

;
; VOID FwEnableAsynchronousAborts(VOID)
;
; Take the external aborts the core reports after the access (SError), as those
; of writes, through the vectors, from when the firmware can display them.
;

        EXPORT  FwEnableAsynchronousAborts
FwEnableAsynchronousAborts
        msr     DAIFClr, #4
        isb
        ret

;
; VOID FwLoadRestartState(PARM64_RESTART_STATE State)
;
; Load the restart state of a processor (the ARM64_RESTART_STATE of its restart
; block): x0 to x30, the stack pointer, then the program counter and status by
; a return from exception. X17 is scratch.
;

        EXPORT  FwLoadRestartState
FwLoadRestartState
        mov     x17, x0
        ldr     x1, [x17, #248]                 ; Sp
        mov     sp, x1
        ldr     x1, [x17, #256]                 ; Pc
        msr     ELR_EL1, x1
        ldr     x1, [x17, #264]                 ; Pstate
        msr     SPSR_EL1, x1
        ldp     x0, x1, [x17, #0]
        ldp     x2, x3, [x17, #16]
        ldp     x4, x5, [x17, #32]
        ldp     x6, x7, [x17, #48]
        ldp     x8, x9, [x17, #64]
        ldp     x10, x11, [x17, #80]
        ldp     x12, x13, [x17, #96]
        ldp     x14, x15, [x17, #112]
        ldr     x16, [x17, #128]
        ldp     x18, x19, [x17, #144]
        ldp     x20, x21, [x17, #160]
        ldp     x22, x23, [x17, #176]
        ldp     x24, x25, [x17, #192]
        ldp     x26, x27, [x17, #208]
        ldp     x28, x29, [x17, #224]
        ldr     x30, [x17, #240]
        eret

;
; VOID FwFlushTranslations(VOID)
;
; Forget every translation of level 1 the processor holds.
;

        EXPORT  FwFlushTranslations
FwFlushTranslations
        dsb     sy
        tlbi    vmalle1
        dsb     sy
        isb
        ret

;
; VOID FwFlushCaches(VOID)
;
; Clean and invalidate the data caches to the point of coherency, by set and
; way at each level, and invalidate the instruction cache (HalSweepDcache and
; HalSweepIcache of the firmware: arm\jxsysid.c has the same for AArch32).
;

        EXPORT  FwFlushCaches
FwFlushCaches
        mrs     x0, CLIDR_EL1
        mov     x10, #0                         ; the level, times two
FwFlushCaches1
        add     x2, x10, x10, lsr #1            ; three bits a level
        lsr     x1, x0, x2
        and     x1, x1, #7
        cmp     x1, #2                          ; a data or unified cache at this level
        blt     FwFlushCaches4
        msr     CSSELR_EL1, x10
        isb
        mrs     x1, CCSIDR_EL1
        and     x2, x1, #7
        add     x2, x2, #4                      ; the shift of a set
        ubfx    x4, x1, #3, #10                 ; ways - 1
        clz     w5, w4                          ; the shift of a way
        ubfx    x7, x1, #13, #15                ; sets - 1
FwFlushCaches2
        mov     x9, x4
FwFlushCaches3
        lsl     x6, x9, x5
        orr     x11, x10, x6
        lsl     x6, x7, x2
        orr     x11, x11, x6
        dc      cisw, x11
        subs    x9, x9, #1
        bge     FwFlushCaches3
        subs    x7, x7, #1
        bge     FwFlushCaches2
FwFlushCaches4
        add     x10, x10, #2
        cmp     x10, #14
        blt     FwFlushCaches1
        msr     CSSELR_EL1, xzr
        dsb     sy
        ic      iallu
        dsb     sy
        isb
        ret

;
; BOOLEAN FwProbeRead(ULONG Address, PULONG Value)
;
; Read a word of a device that may not be there: an abort of the read, also
; one the core reports after it, returns FALSE (the vectors resume at
; FwProbeFail). An abort of an earlier access is taken before.
;

        EXPORT  FwProbeRead
FwProbeRead
        stp     x29, x30, [sp, #-16]!
        dsb     sy
        isb
        adrp    x10, FwProbeResume
        add     x10, x10, FwProbeResume
        adr     x9, FwProbeFail
        str     x9, [x10]
        mov     w0, w0
        ldr     w3, [x0]
        dsb     sy
        isb
        str     w3, [x1]
        str     xzr, [x10]
        mov     x0, #1
        ldp     x29, x30, [sp], #16
        ret
FwProbeFail
        adrp    x10, FwProbeResume
        add     x10, x10, FwProbeResume
        str     xzr, [x10]
        mov     x0, #0
        ldp     x29, x30, [sp], #16
        ret

;
; The common part of the vectors: x0 is the number of the vector. An abort
; (synchronous or SError) during FwProbeRead resumes at its failure exit, at
; the level and on the stack it ran on; anything else displays its state on
; its own stack and stops the processor (FwExceptionReport).
;

FwAbort
        adrp    x9, FwProbeResume
        add     x9, x9, FwProbeResume
        ldr     x10, [x9]
        cbz     x10, FwException
        msr     ELR_EL1, x10
        eret

FwException
        mrs     x1, ELR_EL1
        mrs     x2, SPSR_EL1
        mrs     x3, ESR_EL1
        mrs     x4, FAR_EL1
        adrp    x9, FwExceptionStackTop
        add     x9, x9, FwExceptionStackTop
        mov     sp, x9
        mov     x29, #0
        bl      FwExceptionReport
FwStop
        wfi
        b       FwStop

;
; The exception vectors of the firmware (VBAR_EL1): sixteen entries of 128
; bytes. The firmware runs at level 1 on SP_EL1, so only the second group is
; ever taken; its interrupts stay masked.
;

        MACRO
        FW_VECTOR $Number, $Target
        ALIGN   128
        mov     x0, #$Number
        b       $Target
        MEND

        AREA    |.text$vectors|, CODE, READONLY, ALIGN=11

        EXPORT  FwExceptionVectors
FwExceptionVectors
        FW_VECTOR 0, FwException                ; level 1 on SP_EL0: synchronous
        FW_VECTOR 1, FwException                ;   interrupt
        FW_VECTOR 2, FwException                ;   fast interrupt
        FW_VECTOR 3, FwException                ;   SError
        FW_VECTOR 4, FwAbort                    ; level 1 on SP_EL1: synchronous
        FW_VECTOR 5, FwException                ;   interrupt
        FW_VECTOR 6, FwException                ;   fast interrupt
        FW_VECTOR 7, FwAbort                    ;   SError
        FW_VECTOR 8, FwException                ; a lower level, AArch64
        FW_VECTOR 9, FwException
        FW_VECTOR 10, FwException
        FW_VECTOR 11, FwException
        FW_VECTOR 12, FwException               ; a lower level, AArch32
        FW_VECTOR 13, FwException
        FW_VECTOR 14, FwException
        FW_VECTOR 15, FwException
        ALIGN   128

        AREA    |.data|, DATA, ALIGN=3

FwProbeResume
        DCQ     0

        AREA    |.bss|, NOINIT, READWRITE, ALIGN=4
FwExceptionStack
        SPACE   0x2000
FwExceptionStackTop

        END
