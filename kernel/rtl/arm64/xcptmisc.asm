;++
;
; Module Name:
;
;    xcptmisc.asm
;
; Abstract:
;
;    This module implements the linkage routines that call a language
;    specific handler during the dispatch of an exception and during an
;    unwind, with the handlers of their own frames, which detect a nested
;    exception and a collided unwind (the ARM64 analog of
;    rtl\amd64\xcptmisc.asm).
;
;    The establisher frame of a linkage routine is its stack pointer at its
;    entry. It keeps the address of its dispatcher context 16 bytes below.
;
;--

#include "ksarm64.h"
#include "kxarm64.h"

#define EhContext (-16)

        TEXTAREA

;++
;
; EXCEPTION_DISPOSITION
; RtlpExceptionHandler (
;    IN PEXCEPTION_RECORD ExceptionRecord,
;    IN PVOID EstablisherFrame,
;    IN OUT PCONTEXT ContextRecord,
;    IN OUT PDISPATCHER_CONTEXT DispatcherContext
;    )
;
; Routine Description:
;
;    This function is called when a nested exception occurs. Its function
;    is to retrieve the establisher frame pointer from its establisher's
;    call frame, store this information in the dispatcher context record,
;    and return a disposition value of nested exception.
;
; Arguments:
;
;    ExceptionRecord (x0) - Supplies a pointer to an exception record.
;
;    EstablisherFrame (x1) - Supplies the frame pointer of the establisher
;       of this exception handler.
;
;    ContextRecord (x2) - Supplies a pointer to a context record.
;
;    DispatcherContext (x3) - Supplies a pointer to the dispatcher context
;       record.
;
; Return Value:
;
;    A disposition value of nested exception is returned if an unwind is
;    not in progress. Otherwise a value of continue search is returned.
;
;--

        LEAF_ENTRY RtlpExceptionHandler
        ldr     w8, [x0, #ErExceptionFlags]     ; exception flags
        mov     w9, #EXCEPTION_UNWIND
        mov     w0, #ExceptionContinueSearch    ; assume unwind in progress
        tst     w8, w9
        bne     RtlpExceptionHandlerExit        ; unwind in progress
        ldr     x8, [x1, #EhContext]            ; establisher's dispatcher context
        ldr     x8, [x8, #DcEstablisherFrame]   ; copy the establisher frame
        str     x8, [x3, #DcEstablisherFrame]   ; to the current dispatcher context
        mov     w0, #ExceptionNestedException   ; nested exception disposition
RtlpExceptionHandlerExit
        ret
        LEAF_END RtlpExceptionHandler

;++
;
; EXCEPTION_DISPOSITION
; RtlpExecuteHandlerForException (
;    IN PEXCEPTION_RECORD ExceptionRecord,
;    IN PVOID EstablisherFrame,
;    IN OUT PCONTEXT ContextRecord,
;    IN OUT PDISPATCHER_CONTEXT DispatcherContext
;    )
;
; Routine Description:
;
;    This function allocates a call frame, saves the dispatcher context
;    address, establishes an exception handler, and then calls the specified
;    language specific handler routine. If a nested exception occurs, then
;    the exception handler of this function is called and the dispatcher
;    context address is returned to the exception dispatcher via the
;    dispatcher context parameter.
;
; Arguments:
;
;    ExceptionRecord (x0) - Supplies a pointer to an exception record.
;
;    EstablisherFrame (x1) - Supplies the frame pointer of the establisher
;       of the exception handler that is to be called.
;
;    ContextRecord (x2) - Supplies a pointer to a context record.
;
;    DispatcherContext (x3) - Supplies a pointer to the dispatcher context
;       record.
;
; Return Value:
;
;    The disposition value returned by the specified exception handler is
;    returned as the function value.
;
;--

        NESTED_ENTRY RtlpExecuteHandlerForException,, RtlpExceptionHandler
        PROLOG_SAVE_REG_PAIR fp, lr, #-32!
        str     x3, [sp, #16]                   ; save dispatcher context address
        ldr     x8, [x3, #DcLanguageHandler]
        blr     x8                              ; call language handler
        nop
        EPILOG_RESTORE_REG_PAIR fp, lr, #32!
        EPILOG_RETURN
        NESTED_END RtlpExecuteHandlerForException

;++
;
; EXCEPTION_DISPOSITION
; RtlpUnwindHandler (
;    IN PEXCEPTION_RECORD ExceptionRecord,
;    IN PVOID EstablisherFrame,
;    IN OUT PCONTEXT ContextRecord,
;    IN OUT PDISPATCHER_CONTEXT DispatcherContext
;    )
;
; Routine Description:
;
;    This function is called when a collided unwind occurs. Its function
;    is to retrieve the establisher dispatcher context, copy it to the
;    current dispatcher context, and return a disposition value of collided
;    unwind.
;
; Arguments:
;
;    As RtlpExceptionHandler.
;
; Return Value:
;
;    A disposition value of collided unwind is returned.
;
;--

        LEAF_ENTRY RtlpUnwindHandler
        ldr     x8, [x1, #EhContext]            ; establisher's dispatcher context
        ldr     x9, [x8, #DcControlPc]          ; copy control PC
        str     x9, [x3, #DcControlPc]
        ldr     x9, [x8, #DcImageBase]          ; copy image base
        str     x9, [x3, #DcImageBase]
        ldr     x9, [x8, #DcFunctionEntry]      ; copy function entry
        str     x9, [x3, #DcFunctionEntry]
        ldr     x9, [x8, #DcEstablisherFrame]   ; copy establisher frame
        str     x9, [x3, #DcEstablisherFrame]
        ldr     x9, [x8, #DcContextRecord]      ; copy context record address
        str     x9, [x3, #DcContextRecord]
        ldr     x9, [x8, #DcLanguageHandler]    ; copy language handler address
        str     x9, [x3, #DcLanguageHandler]
        ldr     x9, [x8, #DcHandlerData]        ; copy handler data address
        str     x9, [x3, #DcHandlerData]
        ldr     x9, [x8, #DcHistoryTable]       ; copy history table address
        str     x9, [x3, #DcHistoryTable]
        mov     w0, #ExceptionCollidedUnwind    ; collided unwind disposition
        ret
        LEAF_END RtlpUnwindHandler

;++
;
; EXCEPTION_DISPOSITION
; RtlpExecuteHandlerForUnwind (
;    IN PEXCEPTION_RECORD ExceptionRecord,
;    IN PVOID EstablisherFrame,
;    IN OUT PCONTEXT ContextRecord,
;    IN OUT PDISPATCHER_CONTEXT DispatcherContext
;    )
;
; Routine Description:
;
;    This function allocates a call frame, saves the dispatcher context
;    address, establishes an exception handler, and then calls the specified
;    unwind handler. If a collided unwind occurs, then the exception handler
;    of this function is called and the dispatcher context address is
;    returned to the unwind dispatcher via the dispatcher context parameter.
;
; Arguments:
;
;    As RtlpExecuteHandlerForException.
;
; Return Value:
;
;    The disposition value returned by the specified unwind handler is
;    returned as the function value.
;
;--

        NESTED_ENTRY RtlpExecuteHandlerForUnwind,, RtlpUnwindHandler
        PROLOG_SAVE_REG_PAIR fp, lr, #-32!
        str     x3, [sp, #16]                   ; save dispatcher context address
        ldr     x8, [x3, #DcLanguageHandler]
        blr     x8                              ; call unwind handler
        nop
        EPILOG_RESTORE_REG_PAIR fp, lr, #32!
        EPILOG_RETURN
        NESTED_END RtlpExecuteHandlerForUnwind

        END
