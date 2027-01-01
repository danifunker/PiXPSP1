//
// Module Name:
//
//    trampoln.s
//
// Abstract:
//
//    The places where the kernel enters user mode for an APC, a callback and
//    an exception (rtl\arm64\trampoln.asm, rtl\amd64\trampoln.asm). The
//    kernel enters each with the stack and the registers that
//    ke\riscv64\apcuser.c, callback.c and exceptn.c set up.
//
//    User mode only: tp is the TEB.
//

#include "ksriscv64.h"
#include "kxriscv64.h"

//
// EXCEPTION_DISPOSITION
// KiUserApcHandler (
//    IN PEXCEPTION_RECORD ExceptionRecord,
//    IN PVOID EstablisherFrame,
//    IN OUT PCONTEXT ContextRecord,
//    IN OUT PDISPATCHER_CONTEXT DispatcherContext
//    )
//
// The exception handler of the user APC dispatcher: when an unwind passes
// through an APC, another pending APC is given its turn (the test alert the
// dispatcher's own continue would have made).
//

        NESTED_ENTRY KiUserApcHandler
        PROLOG_STACK_ALLOC 16
        PROLOG_SAVE_REG ra, 8
        END_PROLOG
        lw      t0, ErExceptionFlags(a0)
        andi    t0, t0, EXCEPTION_UNWIND
        beqz    t0, 10f                         // no unwind in progress
        call    ZwTestAlert
10:     li      a0, ExceptionContinueSearch
        START_EPILOG
        EPILOG_RESTORE_REG ra, 8
        EPILOG_STACK_FREE 16
        EPILOG_RETURN
        NESTED_END KiUserApcHandler

//
// VOID
// KiUserApcDispatcher (
//    IN PVOID NormalContext,
//    IN PVOID SystemArgument1,
//    IN PVOID SystemArgument2,
//    IN PKNORMAL_ROUTINE NormalRoutine
//    )
//
// Entered on return from kernel mode to deliver an APC in user mode. The
// context frame of the interrupted code is at the stack pointer
// (KiInitializeUserApc). The APC routine is called with it there, as the
// loader's initialization thunk expects, and the frame is continued
// afterwards.
//

        NESTED_ENTRY KiUserApcDispatcher, KiUserApcHandler
        PROLOG_CONTEXT
        END_PROLOG
        jalr    a3                              // call the APC routine
        mv      a0, sp                          // context frame
        li      a1, 1                           // test alert
        call    ZwContinue
        mv      s1, a0                          // no return but with an error
10:     mv      a0, s1
        call    RtlRaiseStatus
        j       10b
        NESTED_END KiUserApcDispatcher

//
// VOID
// KiUserCallbackDispatcher (
//    VOID
//    )
//
// Entered on a callout from kernel mode to execute a user mode callback
// function. The callout frame is at the stack pointer (KeUserModeCallback):
// the input buffer and its length, the number of the function in the table
// of the PEB, and the stack pointer and return address of the system service
// the thread is in. To the unwinder the frame is that of a function which
// has allocated it and saved ra in it. The instructions of that prologue are
// never executed: the kernel enters behind them.
//

        NESTED_ENTRY KiUserCallbackDispatch
        PROLOG_STACK_ALLOC CkFrameLength
        PROLOG_SAVE_REG ra, CkRa
        END_PROLOG

        ALTERNATE_ENTRY KiUserCallbackDispatcher

        ld      a0, CkBuffer(sp)                // input buffer
        lwu     a1, CkLength(sp)                // input length
        lwu     t0, CkApiNumber(sp)
        ld      t1, TePeb(tp)
        ld      t1, PeKernelCallbackTable(t1)
        slli    t0, t0, 3
        add     t1, t1, t0
        ld      t1, 0(t1)                       // the callback function
        jalr    t1
        mv      a2, a0                          // status
        li      a0, 0                           // output buffer
        li      a1, 0                           // output length
        call    ZwCallbackReturn
        mv      s1, a0                          // no return but with an error
10:     mv      a0, s1
        call    RtlRaiseStatus
        j       10b
        NESTED_END KiUserCallbackDispatch

//
// VOID
// KiUserExceptionDispatcher (
//    VOID
//    )
//
// Entered on return from kernel mode to dispatch a user mode exception. If a
// frame based handler handles the exception, execution is continued.
// Otherwise last chance processing is performed.
//
//    s1 - the exception record.
//
//    s2 - the context record, which is at the stack pointer, the exception
//         record above it (KiDispatchException).
//

        NESTED_ENTRY KiUserExceptionDispatcher
        PROLOG_CONTEXT
        END_PROLOG

//
// In a WOW64 process wow64.dll sees the exception first: a fault in code its
// CPU translated has no unwind data, and is turned into a state the
// dispatcher can unwind from.
//

        lla     t0, Wow64PrepareForException
        ld      t0, 0(t0)
        beqz    t0, 5f
        mv      a0, s1                          // exception record
        mv      a1, s2                          // context record
        jalr    t0

5:      mv      a0, s1                          // exception record
        mv      a1, s2                          // context record
        call    RtlDispatchException
        andi    a0, a0, 255
        beqz    a0, 10f
        mv      a0, s2                          // handled: continue
        li      a1, 0
        call    ZwContinue
        j       20f

10:     mv      a0, s1                          // not handled: last chance
        mv      a1, s2
        li      a2, 0                           // not first chance
        call    ZwRaiseException

//
// Neither service returns but with an error: raise it, not continuable, the
// exception that was being dispatched behind it.
//

20:     mv      s3, a0                          // status
        addi    sp, sp, -ExceptionRecordLength
30:     mv      a0, sp
        sw      s3, ErExceptionCode(a0)
        li      t0, EXCEPTION_NONCONTINUABLE
        sw      t0, ErExceptionFlags(a0)
        sd      s1, ErExceptionRecord(a0)
        sw      zero, ErNumberParameters(a0)
        call    RtlRaiseException
        j       30b
        NESTED_END KiUserExceptionDispatcher

//
// NTSTATUS
// KiRaiseUserExceptionDispatcher (
//    VOID
//    )
//
// Entered on return from a system service, in place of the service's caller,
// to raise an exception in user mode (KeRaiseUserException: an invalid handle
// closed under a debugger). The status of the service, which is the
// exception's code, is in a0 and is returned to the caller should the
// exception be continued.
//

#define RaiseFrameLength (ExceptionRecordLength + 16)

        NESTED_ENTRY KiRaiseUserExceptionDispatcher
        PROLOG_STACK_ALLOC RaiseFrameLength
        PROLOG_SAVE_REG ra, (ExceptionRecordLength + 8)
        PROLOG_SAVE_REG s1, ExceptionRecordLength
        END_PROLOG
        mv      s1, a0                          // status
        sw      a0, ErExceptionCode(sp)
        sw      zero, ErExceptionFlags(sp)
        sd      zero, ErExceptionRecord(sp)
        sw      zero, ErNumberParameters(sp)
        sd      ra, ErExceptionAddress(sp)      // the return address of the service call
        mv      a0, sp
        call    RtlRaiseException
        mv      a0, s1                          // status
        START_EPILOG
        EPILOG_RESTORE_REG s1, ExceptionRecordLength
        EPILOG_RESTORE_REG ra, (ExceptionRecordLength + 8)
        EPILOG_STACK_FREE RaiseFrameLength
        EPILOG_RETURN
        NESTED_END KiRaiseUserExceptionDispatcher
