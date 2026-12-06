;++
;
; Module Name:
;
;    longjmp.asm
;
; Abstract:
;
;    void longjmp(jmp_buf, int): returns to a set jump
;    (misc\amd64\longjmp.asm for ARM64). A buffer with no frame is returned to
;    directly; one with a frame by an unwind to it with the status of a long
;    jump, at the end of which RtlRestoreContext takes the registers from the
;    buffer.
;
;--

#include "kxarm64.h"
#include "jmpbuf.h"

        IMPORT  RtlUnwindEx

;
; The frame of the unwind: the frame pointer and return address, an exception
; record and a context record (ExceptionRecordLength and ContextFrameLength of
; ksarm64.h, and the fields of the exception record).
;

#define LjExceptionRecord 16
#define LjContext (16 + 0xa0)
#define LjFrameLength (16 + 0xa0 + 0x390)

#define ErExceptionCode 0
#define ErExceptionFlags 4
#define ErExceptionRecord 8
#define ErExceptionAddress 16
#define ErNumberParameters 24
#define ErExceptionInformation 32

        TEXTAREA

        NESTED_ENTRY longjmp
        PROLOG_SAVE_REG_PAIR fp, lr, #-16!
        PROLOG_STACK_ALLOC LjFrameLength - 16

        cmp     w1, #0                          ; a return value of zero is one
        cinc    w1, w1, eq
        ldr     x9, [x0, #JbFrame]
        cbnz    x9, %F10

;
; Unsafe: the registers of the buffer, and back to the set jump.
;

        ldp     x19, x20, [x0, #JbX19]
        ldp     x21, x22, [x0, #JbX19 + 16]
        ldp     x23, x24, [x0, #JbX19 + 32]
        ldp     x25, x26, [x0, #JbX19 + 48]
        ldp     x27, x28, [x0, #JbX19 + 64]
        ldp     fp, lr, [x0, #JbFp]
        ldr     w9, [x0, #JbFpcr]
        msr     FPCR, x9
        ldp     d8, d9, [x0, #JbD]
        ldp     d10, d11, [x0, #JbD + 16]
        ldp     d12, d13, [x0, #JbD + 32]
        ldp     d14, d15, [x0, #JbD + 48]
        ldr     x9, [x0, #JbSp]
        mov     sp, x9
        mov     w0, w1
        ret

;
; Safe: RtlUnwindEx(frame, the set jump's return address, the exception
; record, the return value, the context record, no history table).
;

10      mov     w10, #0x0026                    ; STATUS_LONGJUMP
        movk    w10, #0x8000, lsl #16
        str     w10, [sp, #LjExceptionRecord + ErExceptionCode]
        str     wzr, [sp, #LjExceptionRecord + ErExceptionFlags]
        str     xzr, [sp, #LjExceptionRecord + ErExceptionRecord]
        str     xzr, [sp, #LjExceptionRecord + ErExceptionAddress]
        mov     w10, #1
        str     w10, [sp, #LjExceptionRecord + ErNumberParameters]
        str     x0, [sp, #LjExceptionRecord + ErExceptionInformation]
        mov     w3, w1                          ; return value
        ldr     x1, [x0, #JbLr]                 ; target address
        mov     x0, x9                          ; target frame
        add     x2, sp, #LjExceptionRecord
        add     x4, sp, #LjContext
        mov     x5, #0
        bl      RtlUnwindEx

20      brk     #0xf000                         ; the unwind does not return
        b       %B20

        NESTED_END longjmp

        END
