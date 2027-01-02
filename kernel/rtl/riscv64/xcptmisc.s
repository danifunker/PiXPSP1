//
// Module Name:
//
//    xcptmisc.s
//
// Abstract:
//
//    The calls of the language handlers of a frame, each on a frame whose
//    own handler takes care of an exception or an unwind that arises in the
//    language handler (AMD64's xcptmisc.asm).
//

#include "ksriscv64.h"
#include "kxriscv64.h"

//
// Define the place of the dispatcher context address in the frames below,
// from the establisher frame, which is the stack pointer of the caller.
//

#define EhFrameLength 32
#define EhContext (-16)

//
// EXCEPTION_DISPOSITION
// RtlpExceptionHandler (
//    IN PEXCEPTION_RECORD ExceptionRecord,
//    IN ULONG_PTR EstablisherFrame,
//    IN OUT PCONTEXT ContextRecord,
//    IN OUT PDISPATCHER_CONTEXT DispatcherContext
//    )
//
// The handler of the frame of RtlpExecuteHandlerForException. When an unwind
// is in progress it continues the search. Otherwise the exception arose in
// a handler: the establisher frame of the handler goes to the current
// dispatcher context, and the disposition is that of a nested exception.
//

        LEAF_ENTRY RtlpExceptionHandler
        lw      t0, ErExceptionFlags(a0)        // exception flags
        andi    t0, t0, EXCEPTION_UNWIND
        li      a0, ExceptionContinueSearch     // assume unwind in progress
        bnez    t0, 10f
        ld      t0, EhContext(a1)               // establisher's dispatcher context
        ld      t0, DcEstablisherFrame(t0)      // copy the establisher frame
        sd      t0, DcEstablisherFrame(a3)      // to the current dispatcher context
        li      a0, ExceptionNestedException    // nested exception disposition
10:     ret
        LEAF_END RtlpExceptionHandler

//
// EXCEPTION_DISPOSITION
// RtlpExecuteHandlerForException (
//    IN PEXCEPTION_RECORD ExceptionRecord,
//    IN ULONG_PTR EstablisherFrame,
//    IN OUT PCONTEXT ContextRecord,
//    IN OUT PDISPATCHER_CONTEXT DispatcherContext
//    )
//
// N.B. The instruction after the call is not one of the epilogue: a handler
//      is looked for only when control left the body.
//

        NESTED_ENTRY RtlpExecuteHandlerForException, RtlpExceptionHandler
        PROLOG_STACK_ALLOC EhFrameLength
        PROLOG_SAVE_REG ra, 8
        END_PROLOG
        sd      a3, EhFrameLength+EhContext(sp) // save dispatcher context address
        ld      t0, DcLanguageHandler(a3)
        jalr    t0                              // call language handler
        nop
        START_EPILOG
        EPILOG_RESTORE_REG ra, 8
        EPILOG_STACK_FREE EhFrameLength
        EPILOG_RETURN
        NESTED_END RtlpExecuteHandlerForException

//
// EXCEPTION_DISPOSITION
// RtlpUnwindHandler (
//    IN PEXCEPTION_RECORD ExceptionRecord,
//    IN PVOID EstablisherFrame,
//    IN OUT PCONTEXT ContextRecord,
//    IN OUT PDISPATCHER_CONTEXT DispatcherContext
//    )
//
// The handler of the frame of RtlpExecuteHandlerForUnwind: an unwind ran
// into the frame of another that was under way. The dispatcher context of
// that one is copied to the current one.
//

        LEAF_ENTRY RtlpUnwindHandler
        ld      t0, EhContext(a1)               // establisher's dispatcher context
        .irp    Field,DcControlPc,DcImageBase,DcFunctionEntry,DcEstablisherFrame,DcContextRecord,DcLanguageHandler,DcHandlerData,DcHistoryTable
        ld      t1, \Field(t0)
        sd      t1, \Field(a3)
        .endr
        lw      t1, DcScopeIndex(t0)            // the scopes that are done
        sw      t1, DcScopeIndex(a3)
        li      a0, ExceptionCollidedUnwind     // collided unwind disposition
        ret
        LEAF_END RtlpUnwindHandler

//
// EXCEPTION_DISPOSITION
// RtlpExecuteHandlerForUnwind (
//    IN PEXCEPTION_RECORD ExceptionRecord,
//    IN PVOID EstablisherFrame,
//    IN OUT PCONTEXT ContextRecord,
//    IN OUT PDISPATCHER_CONTEXT DispatcherContext
//    )
//

        NESTED_ENTRY RtlpExecuteHandlerForUnwind, RtlpUnwindHandler
        PROLOG_STACK_ALLOC EhFrameLength
        PROLOG_SAVE_REG ra, 8
        END_PROLOG
        sd      a3, EhFrameLength+EhContext(sp) // save dispatcher context address
        ld      t0, DcLanguageHandler(a3)
        jalr    t0                              // call unwind handler
        nop
        START_EPILOG
        EPILOG_RESTORE_REG ra, 8
        EPILOG_STACK_FREE EhFrameLength
        EPILOG_RETURN
        NESTED_END RtlpExecuteHandlerForUnwind
