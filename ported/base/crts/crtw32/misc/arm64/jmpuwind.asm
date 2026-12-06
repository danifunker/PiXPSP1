;++
;
; Module Name:
;
;    jmpuwind.asm
;
; Abstract:
;
;    The ARM64 routines of the C run-time for structured exception handling
;    and nonlocal gotos, as arm\jmpuwind.asm: the call of an exception filter
;    or a termination handler with the registers of its function, the unwind
;    of a jump out of a try block, and the notification of the debugger.
;
;--

#include "ksarm64.h"
#include "kxarm64.h"

        IMPORT  RtlUnwind

        AREA    |.data|, DATA, READWRITE, ALIGN=3

        EXPORT  _NLG_Destination
_NLG_Destination
        DCQ     0x19930520                      ; signature
        DCQ     0                               ; handler address
        DCQ     0                               ; code
        DCQ     0                               ; frame pointer

        TEXTAREA

;
; A filter or termination handler of the compiler takes its own argument in
; x0 and the frame pointer of its function in x1, and runs with the function's
; x19 - x28: both are in the nonvolatile register record of the dispatcher
; context (x19 - x28, then the frame pointer), which is the fourth argument.
;
;    LONG __C_ExecuteExceptionFilter(ExceptionPointers, EstablisherFrame, ExceptionFilter, NonVolatileRegisters)
;    VOID __C_ExecuteTerminationHandler(AbnormalTermination, EstablisherFrame, TerminationHandler, NonVolatileRegisters)
;    VOID _NLG_ExecuteTerminationHandler(the same)
;

        MACRO
        EXECUTE_FUNCLET $Name, $Return
        NESTED_ENTRY $Name
        PROLOG_SAVE_REG_PAIR fp, lr, #-96!
        PROLOG_SAVE_REG_PAIR x19, x20, #16
        PROLOG_SAVE_REG_PAIR x21, x22, #32
        PROLOG_SAVE_REG_PAIR x23, x24, #48
        PROLOG_SAVE_REG_PAIR x25, x26, #64
        PROLOG_SAVE_REG_PAIR x27, x28, #80
        ldp     x19, x20, [x3]                  ; the registers of the function
        ldp     x21, x22, [x3, #16]
        ldp     x23, x24, [x3, #32]
        ldp     x25, x26, [x3, #48]
        ldp     x27, x28, [x3, #64]
        ldr     x1, [x3, #80]                   ; its frame pointer
        blr     x2                              ; call the routine
        IF "$Return" != ""
        EXPORT  $Return
$Return
        ENDIF
        nop
        EPILOG_RESTORE_REG_PAIR x27, x28, #80
        EPILOG_RESTORE_REG_PAIR x25, x26, #64
        EPILOG_RESTORE_REG_PAIR x23, x24, #48
        EPILOG_RESTORE_REG_PAIR x21, x22, #32
        EPILOG_RESTORE_REG_PAIR x19, x20, #16
        EPILOG_RESTORE_REG_PAIR fp, lr, #96!
        EPILOG_RETURN
        NESTED_END $Name
        MEND

        EXECUTE_FUNCLET __C_ExecuteExceptionFilter
        EXECUTE_FUNCLET __C_ExecuteTerminationHandler
        EXECUTE_FUNCLET _NLG_ExecuteTerminationHandler, _NLG_Return2

;
; VOID __jump_unwind(EstablisherFrame, TargetPc): the unwind of a jump out of
; the body of a try block.
;

        LEAF_ENTRY __jump_unwind
        mov     x2, #0                          ; no exception record
        mov     x3, #0                          ; no return value
        b       RtlUnwind                       ; unwind to the target
        LEAF_END __jump_unwind

;
; VOID _NLG_Notify(TargetAddress, Frame, Code): the address, frame and code of
; a nonlocal goto, where a debugger looks for them. All registers are kept.
;

        LEAF_ENTRY _NLG_Notify
        adrp    x16, _NLG_Destination
        add     x16, x16, _NLG_Destination
        str     x0, [x16, #8]                   ; target address
        str     x2, [x16, #16]                  ; code
        str     x1, [x16, #24]                  ; frame
        EXPORT  _NLG_Dispatch
_NLG_Dispatch
        ret
        LEAF_END _NLG_Notify

        END
