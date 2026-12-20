;++
;
; Module Name:
;
;    trampoln.asm
;
; Abstract:
;
;    This module implements the trampoline code necessary to dispatch user
;    mode APCs, exceptions and callbacks (the ARM64 analog of
;    rtl\amd64\trampoln.asm). The kernel enters each with the stack and the
;    registers that ke\arm64\apcuser.c, exceptn.c and callback.c set up.
;
; Environment:
;
;    User mode only.
;
;--

#include "ksarm64.h"
#include "kxarm64.h"

        IMPORT  ZwCallbackReturn
        IMPORT  ZwContinue
        IMPORT  ZwRaiseException
        IMPORT  ZwTestAlert
        IMPORT  RtlDispatchException
        IMPORT  RtlRaiseException
        IMPORT  RtlRaiseStatus
        IMPORT  Wow64PrepareForException        ; ldrinit.c: set in a WOW64 process

        TEXTAREA

;++
;
; EXCEPTION_DISPOSITION
; KiUserApcHandler (
;    IN PEXCEPTION_RECORD ExceptionRecord,
;    IN PVOID EstablisherFrame,
;    IN OUT PCONTEXT ContextRecord,
;    IN OUT PDISPATCHER_CONTEXT DispatcherContext
;    )
;
; Routine Description:
;
;    The exception handler of the user APC dispatcher: when an unwind passes
;    through an APC, another pending APC is given its turn (the test alert the
;    dispatcher's own continue would have made).
;
;--

        NESTED_ENTRY KiUserApcHandler
        PROLOG_SAVE_REG_PAIR fp, lr, #-16!

        ldr     w0, [x0, #ErExceptionFlags]
        mov     w1, #EXCEPTION_UNWIND
        tst     w0, w1
        beq     %F10                            ; no unwind in progress
        bl      ZwTestAlert
10      mov     w0, #ExceptionContinueSearch

        EPILOG_RESTORE_REG_PAIR fp, lr, #16!
        EPILOG_RETURN
        NESTED_END KiUserApcHandler

;++
;
; VOID
; KiUserApcDispatcher (
;    IN PVOID NormalContext,
;    IN PVOID SystemArgument1,
;    IN PVOID SystemArgument2,
;    IN PKNORMAL_ROUTINE NormalRoutine
;    )
;
; Routine Description:
;
;    This routine is entered on return from kernel mode to deliver an APC in
;    user mode. The context frame of the interrupted code is at the stack
;    pointer (KiInitializeUserApc); the APC routine is called with it there,
;    as the loader's initialization thunk expects, and the frame is continued
;    afterwards.
;
; Arguments:
;
;    x0, x1, x2 - the APC routine's arguments.
;
;    x3 - the APC routine.
;
;    sp - the context frame.
;
;--

        NESTED_ENTRY KiUserApcDispatcher,, KiUserApcHandler
        PROLOG_PUSH_CONTEXT

        blr     x3                              ; call the APC routine

        mov     x0, sp                          ; context frame
        mov     w1, #1                          ; test alert
        bl      ZwContinue

        mov     w19, w0                         ; no return but with an error
10      mov     w0, w19
        bl      RtlRaiseStatus
        b       %B10

        NESTED_END KiUserApcDispatcher

;++
;
; VOID
; KiUserCallbackDispatcher (
;    VOID
;    )
;
; Routine Description:
;
;    This routine is entered on a callout from kernel mode to execute a user
;    mode callback function. The callout frame is at the stack pointer
;    (KeUserModeCallback): the input buffer and its length, the number of the
;    function in the table of the PEB, and the stack pointer and return
;    address of the system service the thread is in, for the unwinder.
;
;    N.B. The two prologue lines describe the callout frame to the unwinder and
;         are never executed: the stack allocation is an instruction on ARM64,
;         and the kernel enters at KiUserCallbackDispatcher, after it. (Entered
;         at the first of them the routine read its frame sixteen bytes low and
;         called a function of the table by a number that was not one.)
;
;--

        NESTED_ENTRY KiUserCallbackDispatch
        PROLOG_PUSH_MACHINE_FRAME
        PROLOG_STACK_ALLOC CkSp

        ALTERNATE_ENTRY KiUserCallbackDispatcher

        ldr     x0, [sp, #CkBuffer]             ; input buffer
        ldr     w1, [sp, #CkLength]             ; input length
        ldr     w2, [sp, #CkApiNumber]
        ldr     x9, [x18, #TePeb]               ; TEB (x18), PEB
        ldr     x9, [x9, #PeKernelCallbackTable]
        ldr     x9, [x9, x2, lsl #3]            ; the callback function
        blr     x9

        mov     w2, w0                          ; status
        mov     x0, #0                          ; output buffer
        mov     w1, #0                          ; output length
        bl      ZwCallbackReturn

        mov     w19, w0                         ; no return but with an error
10      mov     w0, w19
        bl      RtlRaiseStatus
        b       %B10

        NESTED_END KiUserCallbackDispatch

;++
;
; VOID
; KiUserExceptionDispatcher (
;    VOID
;    )
;
; Routine Description:
;
;    This routine is entered on return from kernel mode to dispatch a user
;    mode exception. If a frame based handler handles the exception, then the
;    execution is continued. Otherwise last chance processing is performed.
;
; Arguments:
;
;    x19 - the exception record.
;
;    x20 - the context record, which is at the stack pointer, the exception
;          record above it (KiDispatchException).
;
;--

        NESTED_ENTRY KiUserExceptionDispatcher
        PROLOG_PUSH_CONTEXT

;
; In a WOW64 process, wow64.dll sees the exception first (as on AMD64): a
; fault in code its CPU translated has no unwind data, and is turned into a
; state the dispatcher can unwind from.
;

        adrp    x9, Wow64PrepareForException
        add     x9, x9, Wow64PrepareForException
        ldr     x9, [x9]
        cbz     x9, %F5
        mov     x0, x19                         ; exception record
        mov     x1, x20                         ; context record
        blr     x9

5       mov     x0, x19                         ; exception record
        mov     x1, x20                         ; context record
        bl      RtlDispatchException
        cbz     w0, %F10

        mov     x0, x20                         ; handled: continue
        mov     w1, #0
        bl      ZwContinue
        b       %F20

10      mov     x0, x19                         ; not handled: last chance
        mov     x1, x20
        mov     w2, #0                          ; not first chance
        bl      ZwRaiseException

;
; Neither service returns but with an error: raise it, not continuable, the
; exception that was being dispatched behind it.
;

20      mov     w21, w0                         ; status
        sub     sp, sp, #ExceptionRecordLength
30      mov     x0, sp
        str     w21, [x0, #ErExceptionCode]
        mov     w1, #EXCEPTION_NONCONTINUABLE
        str     w1, [x0, #ErExceptionFlags]
        str     x19, [x0, #ErExceptionRecord]
        str     wzr, [x0, #ErNumberParameters]
        bl      RtlRaiseException
        b       %B30

        NESTED_END KiUserExceptionDispatcher

;++
;
; NTSTATUS
; KiRaiseUserExceptionDispatcher (
;    VOID
;    )
;
; Routine Description:
;
;    This routine is entered on return from a system service, in place of the
;    service's caller, to raise an exception in user mode (KeRaiseUserException:
;    an invalid handle closed under a debugger). The status of the service,
;    which is the exception's code, is in x0 and is returned to the caller
;    should the exception be continued.
;
;--

        NESTED_ENTRY KiRaiseUserExceptionDispatcher
        PROLOG_SAVE_REG_PAIR fp, lr, #-32!
        PROLOG_SAVE_REG x19, #16
        PROLOG_STACK_ALLOC ExceptionRecordLength

        mov     w19, w0                         ; status
        str     w0, [sp, #ErExceptionCode]
        str     wzr, [sp, #ErExceptionFlags]
        str     xzr, [sp, #ErExceptionRecord]
        str     wzr, [sp, #ErNumberParameters]
        str     lr, [sp, #ErExceptionAddress]   ; the return address of the service call
        mov     x0, sp
        bl      RtlRaiseException
        mov     w0, w19                         ; status

        EPILOG_STACK_FREE ExceptionRecordLength
        EPILOG_RESTORE_REG x19, #16
        EPILOG_RESTORE_REG_PAIR fp, lr, #32!
        EPILOG_RETURN
        NESTED_END KiRaiseUserExceptionDispatcher

        END
