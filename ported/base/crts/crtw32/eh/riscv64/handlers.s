//++
//
// Module Name:
//
//    handlers.s
//
// Abstract:
//
//    This module implements the RISC-V 64 specific routines of the C++
//    exception handling, as arm64\handlers.asm: the call of a funclet (a catch
//    block or an unwind action), the unwind of the frames below the frame of a
//    catch and the jump to the continuation of a catch.
//
//    A funclet runs with the frame pointer (s0) of its function, which it finds
//    in the register. When the function aligns its stack, the funclet computes
//    the base of the locals (s1) from the frame of the function, in a1. It
//    counts on no other register of the function.
//
//--

#include "ksriscv64.h"
#include "kxriscv64.h"

//++
//
// PVOID
// _CallSettingFrame (
//    IN PVOID pFunclet,
//    IN PVOID pFrame,
//    IN PCONTEXT pContext,
//    IN ULONG NLGCode,
//    IN PVOID pEstablisher
//    )
//
// Routine Description:
//
//    This function calls a funclet with the frame pointer of its function, from
//    the context of the function (ARM64 has a record of the nonvolatile
//    registers there), and the frame of the function in a1. The frame pFrame is
//    left at the stack pointer the funclet starts with, its establisher frame:
//    for a catch block its frame info, which the frame handler of the funclet
//    reads there. The debugger is told of the call and of the end of a catch
//    block (_NLG_Notify).
//
//       sp + 0    the frame (the frame info of a catch)
//       sp + 8    the code of the nonlocal goto
//       sp + 16   s0, s1 and the return address
//
// Return Value:
//
//    The value returned by the funclet: the continuation address of a catch
//    block.
//
//--

        NESTED_ENTRY _CallSettingFrame
        PROLOG_STACK_ALLOC 48
        PROLOG_SAVE_REG s0, 16
        PROLOG_SAVE_REG s1, 24
        PROLOG_SAVE_REG ra, 32
        END_PROLOG
        sd      a1, 0(sp)                       // frame, at the establisher frame of the funclet
        sd      a3, 8(sp)                       // code of the nonlocal goto
        mv      s1, a2                          // context of the function
        mv      a2, a3
        call    _NLG_Notify                     // tell the debugger (changes t0 only)
        mv      t1, a0
        mv      a1, a4                          // frame of the function
        ld      s0, CxFp(s1)                    // its frame pointer
        ld      s1, CxS1(s1)
        jalr    t1                              // call the funclet
        ALTERNATE_ENTRY _NLG_Return
        ld      t1, 8(sp)                       // code of the nonlocal goto
        li      t2, 0x100                       // a catch block entered?
        bne     t1, t2, 10f                     // if ne, no
        li      a2, 2                           // a catch block left
        ld      a1, 0(sp)                       // frame
        call    _NLG_Notify                     // tell the debugger (a0 continuation)
10:
        START_EPILOG
        EPILOG_RESTORE_REG ra, 32
        EPILOG_RESTORE_REG s1, 24
        EPILOG_RESTORE_REG s0, 16
        EPILOG_STACK_FREE 48
        EPILOG_RETURN
        NESTED_END _CallSettingFrame

//++
//
// PVOID
// _CallOnContext (
//    IN PVOID (*Routine)(PVOID),
//    IN PVOID Argument,
//    IN PCONTEXT ContextRecord
//    )
//
// Routine Description:
//
//    This function calls a routine in a frame that is a context record: a walk
//    of the stack from the routine (a search for a handler, an unwind) comes
//    from this frame to the specified context, and to none of the frames that
//    lie between the two on the stack (see arm64\handlers.asm).
//
//    N.B. The part that makes the frame is a leaf function, and the frame
//         begins with its routine: unwind codes cannot say that a context
//         record is at the stack pointer only after it was copied. The
//         instructions after the call are not described either; nothing raises
//         an exception in them.
//
// Return Value:
//
//    The value returned by the routine.
//
//--

        LEAF_ENTRY _CallOnContext
        addi    sp, sp, -(ContextFrameLength + 16)
        sd      ra, ContextFrameLength(sp)      // return address, above the context record
        mv      t0, sp
        addi    t1, sp, ContextFrameLength
10:     ld      t2, 0(a2)                       // copy the context record
        ld      t3, 8(a2)
        sd      t2, 0(t0)
        sd      t3, 8(t0)
        addi    a2, a2, 16
        addi    t0, t0, 16
        bltu    t0, t1, 10b
        mv      t1, a0                          // routine
        mv      a0, a1                          // its argument
        j       _CallOnContextFrame
        LEAF_END _CallOnContext

        NESTED_ENTRY _CallOnContextFrame
        PROLOG_CONTEXT
        END_PROLOG
        jalr    t1                              // call the routine
        ld      ra, ContextFrameLength(sp)
        addi    sp, sp, ContextFrameLength + 16
        ret
        NESTED_END _CallOnContextFrame

//++
//
// VOID
// _UnwindNestedFrames (
//    IN EHRegistrationNode *pFrame,
//    IN EHExceptionRecord *pExcept,
//    IN PCONTEXT pContext
//    )
//
// Routine Description:
//
//    This function unwinds the frames below the target frame (calls their
//    handlers to unwind them) and returns: the frame handler of the target
//    frame keeps the context of the target frame for the jump to the
//    continuation of the catch and gives the unwind the context this function
//    captured, with its return point, to continue at. The context of the
//    exception is kept, and the exception is no longer unwinding, in case it
//    is rethrown.
//
//--

#define UnOriginalContext 0
#define UnLocalContext ContextFrameLength
#define UnPrevious (2 * ContextFrameLength)
#define UnRegisters (2 * ContextFrameLength + 8)
#define UnFrameLength (2 * ContextFrameLength + 48)

        NESTED_ENTRY _UnwindNestedFrames
        PROLOG_STACK_ALLOC UnFrameLength
        PROLOG_SAVE_REG s1, UnRegisters
        PROLOG_SAVE_REG s2, UnRegisters+8
        PROLOG_SAVE_REG s3, UnRegisters+16
        PROLOG_SAVE_REG s4, UnRegisters+24
        PROLOG_SAVE_REG ra, UnRegisters+32
        END_PROLOG
        mv      s1, a0                          // target frame
        mv      s2, a1                          // exception record
        mv      s3, a2                          // context of the exception
        lla     s4, 10f                         // return point
        addi    a0, sp, UnOriginalContext
        mv      a1, s3
        li      a2, ContextFrameLength
        call    memcpy                          // keep the context of the exception
        addi    a0, sp, UnLocalContext
        call    RtlCaptureContext               // the context to return with
        addi    a0, sp, UnLocalContext
        sd      s4, CxPc(a0)
        call    _SaveUnwindContext              // for the frame handler of the target frame
        sd      a0, UnPrevious(sp)              // the unwind context it replaces
        mv      a0, s1                          // target frame
        mv      a1, s4                          // target address
        mv      a2, s2                          // exception record
        li      a3, 0                           // return value
        call    RtlUnwind                       // unwind to the target frame

//
// The unwind continues here, in the context captured above.
//

10:     ld      a0, UnPrevious(sp)
        call    _SaveUnwindContext              // that of an enclosing unwind again
        mv      a0, s3                          // context of the exception
        addi    a1, sp, UnOriginalContext
        li      a2, ContextFrameLength
        call    memcpy                          // restore it
        lw      t0, ErExceptionFlags(s2)
        andi    t0, t0, ~2                      // clear EXCEPTION_UNWINDING
        sw      t0, ErExceptionFlags(s2)
        START_EPILOG
        EPILOG_RESTORE_REG ra, UnRegisters+32
        EPILOG_RESTORE_REG s4, UnRegisters+24
        EPILOG_RESTORE_REG s3, UnRegisters+16
        EPILOG_RESTORE_REG s2, UnRegisters+8
        EPILOG_RESTORE_REG s1, UnRegisters
        EPILOG_STACK_FREE UnFrameLength
        EPILOG_RETURN
        NESTED_END _UnwindNestedFrames

//++
//
// VOID
// _JumpToContinuation (
//    IN ULONG64 TargetAddress,
//    IN PCONTEXT ContextRecord
//    )
//
// Routine Description:
//
//    This function continues at the continuation address of a catch with the
//    nonvolatile registers and the stack pointer of the frame of the catch,
//    from the specified context.
//
//    N.B. There is no return from this routine.
//
//--

        LEAF_ENTRY _JumpToContinuation
        lw      t0, CxFcsr(a1)
        fscsr   t0
        .irp    n, 8, 9, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27
        fld     f\n, CxF+8*\n(a1)
        .endr
        ld      s0, CxFp(a1)
        ld      s1, CxS1(a1)
        .irp    n, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11
        ld      s\n, CxS2+8*(\n-2)(a1)
        .endr
        ld      sp, CxSp(a1)
        jr      a0                              // continue
        LEAF_END _JumpToContinuation
