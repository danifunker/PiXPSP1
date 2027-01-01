//++
//
// Module Name:
//
//    miscs.s
//
// Abstract:
//
//    The small pieces of the kernel that have to be assembly, as
//    ke\arm64\miscs.asm: the swap of kernel stacks at the heart of a context
//    switch (ctxswc.c), the start of a new thread, a call on another stack and
//    the dispatch code of an interrupt object.
//
//--

#include "ksriscv64.h"
#include "kxriscv64.h"

//
// Build an exception frame with everything a function keeps, and its reverse.
//

        .macro  PROLOG_SWITCH_FRAME
        PROLOG_STACK_ALLOC ExceptionFrameLength
        PROLOG_SAVE_REG ra, ExRa
        PROLOG_SAVE_REG fp, ExFp
        .irp    n, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11
        PROLOG_SAVE_REG s\n, ExS1+8*(\n-1)
        .endr
        .irp    n, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11
        PROLOG_SAVE_FREG fs\n, ExFs+8*\n
        .endr
        END_PROLOG
        .endm

        .macro  EPILOG_SWITCH_FRAME
        START_EPILOG
        .irp    n, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0
        EPILOG_RESTORE_FREG fs\n, ExFs+8*\n
        .endr
        .irp    n, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1
        EPILOG_RESTORE_REG s\n, ExS1+8*(\n-1)
        .endr
        EPILOG_RESTORE_REG fp, ExFp
        EPILOG_RESTORE_REG ra, ExRa
        EPILOG_STACK_FREE ExceptionFrameLength
        EPILOG_RETURN
        .endm

//++
//
// PKTHREAD
// KiSwapStacks (
//    IN PKTHREAD OldThread,
//    IN PKTHREAD NewThread
//    )
//
// Routine Description:
//
//    Leaves the kernel stack of one thread for that of another. What the
//    calling standard keeps is saved in an exception frame on the stack of
//    the caller, at which its KernelStack points from then on; the state of
//    the new thread is loaded from the frame its KernelStack points at, and
//    the routine returns there: for a thread that was switched from, to its
//    own call of this routine; for a new one, to KiThreadStartup.
//
//    Called with interrupts disabled. tp stays: it is the processor's.
//
// Return Value:
//
//    The thread whose stack was left to come here (a0 is not touched): for
//    the caller, when its thread runs again, the thread that the processor it
//    now runs on ran before.
//
//--

        NESTED_ENTRY KiSwapStacks

        PROLOG_SWITCH_FRAME

        frcsr   t0
        sd      t0, ExFcsr(sp)
        sd      sp, ThKernelStack(a0)           // save old kernel stack pointer
        ld      sp, ThKernelStack(a1)           // get new kernel stack pointer
        ld      t0, ExFcsr(sp)
        fscsr   t0

        EPILOG_SWITCH_FRAME

        NESTED_END KiSwapStacks

#if !defined(NT_UP)

//++
//
// VOID
// KeIpiInterrupt (
//    IN PKTRAP_FRAME TrapFrame
//    )
//
//    The interprocessor interrupt, called by the HAL at IPI_LEVEL. If a freeze
//    is requested the processor is frozen with its state in the trap frame and
//    in an exception frame, which is built here, and put back from it.
//
//--

        NESTED_ENTRY KeIpiInterrupt

        PROLOG_SWITCH_FRAME

        mv      a1, sp                          // exception frame
        call    KiIpiServiceRoutine

        EPILOG_SWITCH_FRAME

        NESTED_END KeIpiInterrupt

#endif

//++
//
// KiThreadStartup
//
// Routine Description:
//
//    The first switch to a new thread returns here from KiSwapStacks, with the
//    frame KiInitializeContextThread built gone from the stack, interrupts
//    disabled, IRQL at SYNCH_LEVEL and
//
//      a0 - the thread the processor ran before
//      s1 - the user mode context record, or NULL for a system thread
//      s2 - start context
//      s3 - start routine
//      s4 - system routine
//
//    For a user thread sp is at the exception frame below its trap frame, and
//    the system routine returns to exit to user mode through them. A system
//    thread whose system routine returns is a bug check.
//
//--

        LEAF_ENTRY KiThreadStartup
        call    KiSwapContextComplete           // end the context switch
        csrsi   sstatus, 2
        li      a0, APC_LEVEL
        call    KeLowerIrql
        mv      a0, s3                          // start routine
        mv      a1, s2                          // start context
        jalr    s4                              // call the system routine
        beqz    s1, 10f
        j       KiExceptionExit                 // exit to user mode
10:     li      a0, NO_USER_MODE_CONTEXT
        call    KeBugCheck
        ebreak
        LEAF_END KiThreadStartup

//++
//
// VOID
// KiCallOnStack (
//    IN PVOID Routine,
//    IN ULONG_PTR Argument,
//    IN PVOID Stack
//    )
//
//    Calls a routine with one argument on another stack, given by its highest
//    address, and returns on the caller's.
//
//--

        NESTED_ENTRY KiCallOnStack

        PROLOG_STACK_ALLOC 16
        PROLOG_SAVE_REG ra, 8
        PROLOG_SAVE_REG fp, 0
        WIDE    addi fp, sp, 16
        .seh_add_fp 16
        END_PROLOG

        mv      t0, a0
        mv      a0, a1
        mv      sp, a2
        jalr    t0
        addi    sp, fp, -16

        START_EPILOG
        EPILOG_RESTORE_REG fp, 0
        EPILOG_RESTORE_REG ra, 8
        EPILOG_STACK_FREE 16
        EPILOG_RETURN

        NESTED_END KiCallOnStack

//++
//
// KiInterruptTemplate
//
//    The dispatch code of an interrupt object, of which every object has a
//    copy (KeInitializeInterrupt). It is called through PCR->InterruptRoutine[]
//    with a1 = the trap frame, finds the object by its own address, and goes on
//    in the object's dispatcher with a0 = the object.
//
//    It must be DISPATCH_LENGTH instructions of four bytes.
//
//--

        LEAF_ENTRY KiInterruptTemplate
        WIDE    auipc a0, 0                     // this dispatch code
        WIDE    addi a0, a0, -InDispatchCode    // the object
        WIDE    ld t0, InDispatchAddress(a0)
        WIDE    jalr zero, 0(t0)
        LEAF_END KiInterruptTemplate

//++
//
// KiChainedDispatch
// KiFloatingDispatch
// KiInterruptDispatchRaise
// KiInterruptDispatchSame
//
//    The dispatchers of an interrupt object, with a0 = the object and a1 = the
//    trap frame. They are C (intsupc.c); the kernel declares these names
//    without arguments. A trap has saved all floating registers, so the
//    floating dispatch is the plain one.
//
//--

        LEAF_ENTRY KiChainedDispatch
        j       KiRiscv64ChainedDispatch
        LEAF_END KiChainedDispatch

        LEAF_ENTRY KiFloatingDispatch
        j       KiRiscv64InterruptDispatchRaise
        LEAF_END KiFloatingDispatch

        LEAF_ENTRY KiInterruptDispatchRaise
        j       KiRiscv64InterruptDispatchRaise
        LEAF_END KiInterruptDispatchRaise

        LEAF_ENTRY KiInterruptDispatchSame
        j       KiRiscv64InterruptDispatchSame
        LEAF_END KiInterruptDispatchSame

//
// An interrupt on a vector without an interrupt object, and one that was
// passively released, are dismissed.
//

        LEAF_ENTRY KiUnexpectedInterrupt
        ret
        LEAF_END KiUnexpectedInterrupt

        LEAF_ENTRY KiPassiveRelease
        ret
        LEAF_END KiPassiveRelease
