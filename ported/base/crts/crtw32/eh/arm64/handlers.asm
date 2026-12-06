;++
;
; Module Name:
;
;    handlers.asm
;
; Abstract:
;
;    This module implements the ARM64 specific routines of the C++ exception
;    handling, as arm\handlers.asm: the call of a funclet (a catch block or an
;    unwind action), the unwind of the frames below the frame of a catch and
;    the jump to the continuation of a catch.
;
;    A funclet of the ARM64 compiler runs with the frame pointer (x29) and the
;    other nonvolatile registers of its function, which it finds in them: it
;    is not handed its frame as an argument, as a filter or a termination
;    handler of C is.
;
;--

#include "ksarm64.h"
#include "kxarm64.h"

        IMPORT  _NLG_Notify
        IMPORT  _SaveUnwindContext
        IMPORT  RtlCaptureContext
        IMPORT  RtlUnwind
        IMPORT  memcpy

        TEXTAREA

;++
;
; PVOID
; _CallSettingFrame (
;    IN PVOID pFunclet,
;    IN PVOID pFrame,
;    IN PNONVOLATILE_REGISTERS NonVolatileRegisters,
;    IN ULONG NLGCode
;    )
;
; Routine Description:
;
;    This function calls a funclet with the nonvolatile registers of its
;    function: x19 - x28 and the frame pointer, from the record of the
;    dispatcher context. The frame is left at the stack pointer the funclet
;    starts with, its establisher frame: for a catch block its frame info,
;    which the frame handler of the funclet reads there (the displacement of
;    the frame in a handler of the compiler's tables is zero). The debugger is
;    told of the call and of the end of a catch block (_NLG_Notify).
;
;       sp + 0    the frame (the frame info of a catch)
;       sp + 8    the code of the nonlocal goto
;       sp + 16   the frame pointer and the return address
;       sp + 32   x19 - x28
;
; Return Value:
;
;    The value returned by the funclet: the continuation address of a catch
;    block.
;
;--

        NESTED_ENTRY _CallSettingFrame
        PROLOG_SAVE_REG_PAIR_NO_FP fp, lr, #-96!     ; (no frame pointer of its own: x29 is that of the funclet below)
        PROLOG_SAVE_REG_PAIR x19, x20, #16
        PROLOG_SAVE_REG_PAIR x21, x22, #32
        PROLOG_SAVE_REG_PAIR x23, x24, #48
        PROLOG_SAVE_REG_PAIR x25, x26, #64
        PROLOG_SAVE_REG_PAIR x27, x28, #80
        PROLOG_STACK_ALLOC 16
        str     x1, [sp]                        ; frame, at the establisher frame of the funclet
        str     x3, [sp, #8]                    ; code of the nonlocal goto
        mov     x19, x2                         ; nonvolatile registers
        mov     x2, x3
        bl      _NLG_Notify                     ; tell the debugger (changes x16 only)
        mov     x9, x19
        ldp     x19, x20, [x9]                  ; nonvolatile registers of the function
        ldp     x21, x22, [x9, #16]
        ldp     x23, x24, [x9, #32]
        ldp     x25, x26, [x9, #48]
        ldp     x27, x28, [x9, #64]
        ldr     fp, [x9, #80]                   ; its frame pointer
        blr     x0                              ; call the funclet
        EXPORT  _NLG_Return
_NLG_Return
        ldr     x2, [sp, #8]                    ; code of the nonlocal goto
        cmp     x2, #0x100                      ; a catch block entered?
        bne     %F10                            ; if ne, no
        mov     x2, #2                          ; a catch block left
        ldr     x1, [sp]                        ; frame
        bl      _NLG_Notify                     ; tell the debugger (x0 continuation)
10
        EPILOG_STACK_FREE 16
        EPILOG_RESTORE_REG_PAIR x27, x28, #80
        EPILOG_RESTORE_REG_PAIR x25, x26, #64
        EPILOG_RESTORE_REG_PAIR x23, x24, #48
        EPILOG_RESTORE_REG_PAIR x21, x22, #32
        EPILOG_RESTORE_REG_PAIR x19, x20, #16
        EPILOG_RESTORE_REG_PAIR fp, lr, #96!
        EPILOG_RETURN
        NESTED_END _CallSettingFrame

;++
;
; VOID
; _UnwindNestedFrames (
;    IN EHRegistrationNode *pFrame,
;    IN EHExceptionRecord *pExcept,
;    IN PCONTEXT pContext
;    )
;
; Routine Description:
;
;    This function unwinds the frames below the target frame (calls their
;    handlers to unwind them) and returns: the frame handler of the target
;    frame keeps the context of the target frame for the jump to the
;    continuation of the catch and gives the unwind the context this function
;    captured, with its return point, to continue at. The context of the
;    exception is kept, and the exception is no longer unwinding, in case it
;    is rethrown.
;
;--

UnOriginalContext EQU 0
UnLocalContext EQU ContextFrameLength
UnPrevious EQU 2 * ContextFrameLength
UnFrameLength EQU 2 * ContextFrameLength + 16

        NESTED_ENTRY _UnwindNestedFrames
        PROLOG_SAVE_REG_PAIR fp, lr, #-48!
        PROLOG_SAVE_REG_PAIR x19, x20, #16
        PROLOG_SAVE_REG_PAIR x21, x22, #32
        PROLOG_STACK_ALLOC UnFrameLength
        mov     x19, x0                         ; target frame
        mov     x20, x1                         ; exception record
        mov     x21, x2                         ; context of the exception
        adr     x22, %F10                       ; return point
        add     x0, sp, #UnOriginalContext
        mov     x1, x21
        mov     x2, #ContextFrameLength
        bl      memcpy                          ; keep the context of the exception
        add     x0, sp, #UnLocalContext
        bl      RtlCaptureContext               ; the context to return with
        add     x0, sp, #UnLocalContext
        str     x22, [x0, #CxPc]
        bl      _SaveUnwindContext              ; for the frame handler of the target frame
        add     x9, sp, #UnPrevious
        str     x0, [x9]                        ; the unwind context it replaces
        mov     x0, x19                         ; target frame
        mov     x1, x22                         ; target address
        mov     x2, x20                         ; exception record
        mov     x3, #0                          ; return value
        bl      RtlUnwind                       ; unwind to the target frame

;
; The unwind continues here, in the context captured above.
;

10      add     x9, sp, #UnPrevious
        ldr     x0, [x9]
        bl      _SaveUnwindContext              ; that of an enclosing unwind again
        mov     x0, x21                         ; context of the exception
        add     x1, sp, #UnOriginalContext
        mov     x2, #ContextFrameLength
        bl      memcpy                          ; restore it
        ldr     w0, [x20, #ErExceptionFlags]
        bic     w0, w0, #2                      ; clear EXCEPTION_UNWINDING
        str     w0, [x20, #ErExceptionFlags]
        EPILOG_STACK_FREE UnFrameLength
        EPILOG_RESTORE_REG_PAIR x21, x22, #32
        EPILOG_RESTORE_REG_PAIR x19, x20, #16
        EPILOG_RESTORE_REG_PAIR fp, lr, #48!
        EPILOG_RETURN
        NESTED_END _UnwindNestedFrames

;++
;
; VOID
; _JumpToContinuation (
;    IN ULONG64 TargetAddress,
;    IN PCONTEXT ContextRecord
;    )
;
; Routine Description:
;
;    This function continues at the continuation address of a catch with the
;    nonvolatile registers and the stack pointer of the frame of the catch,
;    from the specified context.
;
;    N.B. There is no return from this routine.
;
;--

        LEAF_ENTRY _JumpToContinuation
        add     x9, x1, #CxV + 8 * 16
        ldr     d8, [x9]
        ldr     d9, [x9, #16]
        ldr     d10, [x9, #32]
        ldr     d11, [x9, #48]
        ldr     d12, [x9, #64]
        ldr     d13, [x9, #80]
        ldr     d14, [x9, #96]
        ldr     d15, [x9, #112]
        ldr     w9, [x1, #CxFpcr]
        msr     fpcr, x9
        add     x9, x1, #CxX19
        ldp     x19, x20, [x9]                  ; x19 - x28 and the frame pointer
        ldp     x21, x22, [x9, #16]
        ldp     x23, x24, [x9, #32]
        ldp     x25, x26, [x9, #48]
        ldp     x27, x28, [x9, #64]
        ldr     fp, [x9, #80]
        ldr     x9, [x1, #CxSp]
        mov     sp, x9
        br      x0                              ; continue
        LEAF_END _JumpToContinuation

        END
