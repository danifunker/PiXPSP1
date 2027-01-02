;++
;
; Module Name:
;
;    capture.asm
;
; Abstract:
;
;    This module implements the capture of the context of the caller and
;    the restore of a context (the ARM64 analog of rtl\amd64\capture.asm).
;
;--

#include "ksarm64.h"
#include "kxarm64.h"

        TEXTAREA

;++
;
; VOID
; RtlCaptureContext (
;    OUT PCONTEXT ContextRecord
;    )
;
; Routine Description:
;
;    This function captures the context of the caller in the specified
;    context record: the integer, control and floating state. The program
;    counter is the return address of the call, and the context is marked
;    as unwound to a call.
;
; Arguments:
;
;    ContextRecord (x0) - Supplies the address of a context record.
;
; Return Value:
;
;    None.
;
;--

        LEAF_ENTRY RtlCaptureContext
        stp     x0, x1, [x0, #CxX0]             ; save integer registers x0 - x28
        stp     x2, x3, [x0, #CxX0 + 0x10]
        stp     x4, x5, [x0, #CxX0 + 0x20]
        stp     x6, x7, [x0, #CxX0 + 0x30]
        stp     x8, x9, [x0, #CxX0 + 0x40]
        stp     x10, x11, [x0, #CxX0 + 0x50]
        stp     x12, x13, [x0, #CxX0 + 0x60]
        stp     x14, x15, [x0, #CxX0 + 0x70]
        stp     x16, x17, [x0, #CxX0 + 0x80]
        stp     x18, x19, [x0, #CxX0 + 0x90]
        stp     x20, x21, [x0, #CxX0 + 0xa0]
        stp     x22, x23, [x0, #CxX0 + 0xb0]
        stp     x24, x25, [x0, #CxX0 + 0xc0]
        stp     x26, x27, [x0, #CxX0 + 0xd0]
        stp     x28, fp, [x0, #CxX0 + 0xe0]     ; and the frame pointer
        str     lr, [x0, #CxLr]                 ; link register
        mov     x1, sp
        str     x1, [x0, #CxSp]                 ; stack pointer
        str     lr, [x0, #CxPc]                 ; the continuation is the return address
        mrs     x1, nzcv                        ; condition flags

#if defined(NTOS_KERNEL_RUNTIME)

        mrs     x2, daif                        ; interrupt masks
        orr     x1, x1, x2
        mov     x2, #PSR_MODE_EL1h              ; kernel mode
        orr     x1, x1, x2

#endif

        str     w1, [x0, #CxCpsr]
        add     x1, x0, #CxV                    ; save floating registers v0 - v31
        stp     q0, q1, [x1, #0x000]
        stp     q2, q3, [x1, #0x020]
        stp     q4, q5, [x1, #0x040]
        stp     q6, q7, [x1, #0x060]
        stp     q8, q9, [x1, #0x080]
        stp     q10, q11, [x1, #0x0a0]
        stp     q12, q13, [x1, #0x0c0]
        stp     q14, q15, [x1, #0x0e0]
        stp     q16, q17, [x1, #0x100]
        stp     q18, q19, [x1, #0x120]
        stp     q20, q21, [x1, #0x140]
        stp     q22, q23, [x1, #0x160]
        stp     q24, q25, [x1, #0x180]
        stp     q26, q27, [x1, #0x1a0]
        stp     q28, q29, [x1, #0x1c0]
        stp     q30, q31, [x1, #0x1e0]
        mrs     x1, fpcr                        ; floating control and status
        str     w1, [x0, #CxFpcr]
        mrs     x1, fpsr
        str     w1, [x0, #CxFpsr]
        ldr     w1, =(CONTEXT_FULL :OR: CONTEXT_UNWOUND_TO_CALL)
        str     w1, [x0, #CxContextFlags]
        ldp     x1, x2, [x0, #CxX1]             ; restore x1 and x2
        ret
        LEAF_END RtlCaptureContext

;++
;
; VOID
; RtlpRestoreContext (
;    IN PCONTEXT ContextRecord
;    )
;
; Routine Description:
;
;    This function continues execution with the specified context in the
;    current mode: the floating state, the integer registers, the stack
;    pointer and the condition flags are loaded from the context record, and
;    control goes to its program counter. RtlRestoreContext (restore.c) ends
;    in it.
;
;    N.B. The address of the continuation is held in x17, which is not
;         restored: the calling standard gives it to the code between a
;         call and its target. The interrupt masks are not changed.
;
;    N.B. There is no return from this routine.
;
; Arguments:
;
;    ContextRecord (x0) - Supplies the address of a context record.
;
;--

        LEAF_ENTRY RtlpRestoreContext
        ldr     w1, [x0, #CxFpcr]               ; floating control and status
        msr     fpcr, x1
        ldr     w1, [x0, #CxFpsr]
        msr     fpsr, x1
        add     x1, x0, #CxV                    ; restore floating registers v0 - v31
        ldp     q0, q1, [x1, #0x000]
        ldp     q2, q3, [x1, #0x020]
        ldp     q4, q5, [x1, #0x040]
        ldp     q6, q7, [x1, #0x060]
        ldp     q8, q9, [x1, #0x080]
        ldp     q10, q11, [x1, #0x0a0]
        ldp     q12, q13, [x1, #0x0c0]
        ldp     q14, q15, [x1, #0x0e0]
        ldp     q16, q17, [x1, #0x100]
        ldp     q18, q19, [x1, #0x120]
        ldp     q20, q21, [x1, #0x140]
        ldp     q22, q23, [x1, #0x160]
        ldp     q24, q25, [x1, #0x180]
        ldp     q26, q27, [x1, #0x1a0]
        ldp     q28, q29, [x1, #0x1c0]
        ldp     q30, q31, [x1, #0x1e0]
        ldr     w1, [x0, #CxCpsr]               ; condition flags
        and     x1, x1, #0xf0000000
        msr     nzcv, x1

;
; The stack pointer is set last. The record is in the frames that are left
; (an unwind restores from the dispatcher's own), which is below the stack
; pointer of the context: with that in force an interrupt builds its frame
; over the record, and the registers not loaded yet come out of it. In the
; kernel x16 carries the stack pointer, as x17 the continuation: no code keeps
; a value in them across a call. (In user mode nothing is put on the stack
; of a running thread, and x16 is restored as before.)
;

        ldr     x17, [x0, #CxPc]                ; continuation address

#if !defined(NTOS_KERNEL_RUNTIME)

        ldr     x1, [x0, #CxSp]                 ; stack pointer
        mov     sp, x1

#endif

        ldp     x2, x3, [x0, #CxX0 + 0x10]      ; restore integer registers x2 - x28
        ldp     x4, x5, [x0, #CxX0 + 0x20]
        ldp     x6, x7, [x0, #CxX0 + 0x30]
        ldp     x8, x9, [x0, #CxX0 + 0x40]
        ldp     x10, x11, [x0, #CxX0 + 0x50]
        ldp     x12, x13, [x0, #CxX0 + 0x60]
        ldp     x14, x15, [x0, #CxX0 + 0x70]
        ldr     x16, [x0, #CxX0 + 0x80]

;
; x18 stays as it is. It is the TEB of the thread, in kernel mode as in user mode, and a
; context is restored in the thread it is of. The record may have another value there:
; RtlUnwindEx goes up the frames in two records in turn, and the second had the x18 of the
; stack it lies on, so that a program went on without its TEB after every second exception
; or long jump (csrss ended that way, in the thread that tells the windows of a new drive:
; a subst stopped the machine, 2027-01-01).
;

        ldr     x19, [x0, #CxX0 + 0x98]

        ldp     x20, x21, [x0, #CxX0 + 0xa0]
        ldp     x22, x23, [x0, #CxX0 + 0xb0]
        ldp     x24, x25, [x0, #CxX0 + 0xc0]
        ldp     x26, x27, [x0, #CxX0 + 0xd0]
        ldp     x28, fp, [x0, #CxX0 + 0xe0]     ; and the frame pointer
        ldr     lr, [x0, #CxLr]                 ; link register

#if defined(NTOS_KERNEL_RUNTIME)

        ldr     x16, [x0, #CxSp]                ; the stack pointer, set last
        ldp     x0, x1, [x0, #CxX0]             ; x0 and x1
        mov     sp, x16

#else

        ldp     x0, x1, [x0, #CxX0]             ; x0 and x1

#endif

        br      x17                             ; continue
        LEAF_END RtlpRestoreContext

        END
