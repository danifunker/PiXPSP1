//++
//
// Module Name:
//
//    callout.s
//
// Abstract:
//
//    The call out from kernel mode to user mode, its return, and the switch to
//    a large kernel stack (ke\arm64\callout.asm).
//
//    A call out runs a user mode function on the thread's kernel stack below
//    the callout frame. That frame is the thread's initial stack while the
//    callback runs, so that its services and traps build their frames below
//    it, and its callback stack, where NtCallbackReturn finds the state to
//    return with. The exit to user mode is that of a system service, from a
//    copy of the trap frame of the current one.
//
//--

#include "ksriscv64.h"
#include "kxriscv64.h"

#define SR_SIE 0x2

//++
//
// NTSTATUS
// KiCallUserMode (
//    IN PVOID *OutputBuffer,
//    IN PULONG OutputLength
//    )
//
// Routine Description:
//
//    Calls a user mode function. KeUserModeCallback has put the user callout
//    frame on the user stack, its address the user stack pointer of the trap
//    frame of the current system service.
//
//    N.B. NtCallbackReturn returns to the caller. This function does so itself
//         only if the kernel stack must be grown and cannot be.
//
// Arguments:
//
//    OutputBuffer (a0) - the variable that receives the address of the output
//        buffer.
//
//    OutputLength (a1) - the variable that receives its length.
//
// Return Value:
//
//    The status of the callback, or that of the failed growth of the stack.
//
//      s1 - current thread
//      s2 - trap frame of the service
//      s3 - trap frame of the exit
//
//--

        NESTED_ENTRY KiCallUserMode

        PROLOG_STACK_ALLOC CuFrameLength
        PROLOG_SAVE_REG ra, CuRa
        PROLOG_SAVE_REG fp, CuFp
        .irp    n, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11
        PROLOG_SAVE_REG s\n, CuS1+8*(\n-1)
        .endr
        .irp    n, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11
        PROLOG_SAVE_FREG fs\n, CuFs+8*\n
        .endr
        END_PROLOG

        sd      a0, CuA0(sp)                    // output buffer address
        sd      a1, CuA1(sp)                    // output length address

//
// Grow the kernel stack if less than KERNEL_LARGE_STACK_COMMIT of it is left
// below the callout frame.
//

        ld      s1, PcCurrentThread(tp)
        ld      t0, ThStackLimit(s1)
        li      t1, KERNEL_LARGE_STACK_COMMIT
        sub     t1, sp, t1
        bgeu    t1, t0, 10f                     // the stack is large enough
        mv      a0, sp
        call    MmGrowKernelStack
        sext.w  a0, a0
        bnez    a0, 40f                         // the stack cannot be grown

//
// With interrupts disabled from here, so that the thread stays on this
// processor: it may still remember that the new part of the stack was not
// mapped, and a trap could not build its frame there.
//

10:     csrci   sstatus, SR_SIE
        sfence.vma
        ld      t0, ThStackLimit(s1)
        sd      t0, PcStackLimit(tp)            // the stack limit, grown or not
        ld      s2, ThTrapFrame(s1)
        ld      t0, ThCallbackStack(s1)
        sd      t0, CuCbStk(sp)                 // save the callback stack address
        sd      s2, CuTrFr(sp)                  // save the trap frame address
        frcsr   t0
        sd      t0, CuFcsr(sp)
        ld      t0, PcInitialStack(tp)
        sd      t0, CuInStk(sp)                 // save the initial stack

//
// The trap frame of the service, but its floating registers.
//

        addi    s3, sp, -TrapFrameLength
        mv      t0, s2
        mv      t1, s3
        addi    t2, s2, TrF
20:     ld      t3, 0(t0)
        sd      t3, 0(t1)
        addi    t0, t0, 8
        addi    t1, t1, 8
        bltu    t0, t2, 20b
        lla     t0, KeUserCallbackDispatcher
        ld      t0, 0(t0)
        sd      t0, TrPc(s3)                    // continue at the user callback dispatcher

//
// The new frame is one of a system service, whatever the one copied was (a
// set context can have made it a full frame): its floating registers were not
// copied, and the exit must not load them.
//

        li      t0, KI_SERVICE_FRAME_CAUSE
        sd      t0, TrCause(s3)
        sb      zero, TrExceptionActive(s3)
        sb      zero, TrOldIrql(s3)
        sd      zero, TrFaultAddress(s3)
        sd      zero, TrTrapFrame(s3)
        li      t0, UserMode
        sb      t0, TrPreviousMode(s3)

//
// The user's nonvolatile registers, from where KiTrapExit loads them.
//

        addi    t0, s2, -ExceptionFrameLength
        addi    t1, s3, -ExceptionFrameLength
30:     ld      t3, 0(t0)
        sd      t3, 0(t1)
        addi    t0, t0, 8
        addi    t1, t1, 8
        bltu    t0, s2, 30b

        sd      sp, ThCallbackStack(s1)         // the callout frame is the callback stack
        sd      sp, ThInitialStack(s1)          // and the initial stack
        sd      sp, PcInitialStack(tp)
        mv      sp, s3
        j       KiTrapExit                      // exit to user mode

//
// The kernel stack cannot be grown.
//

40:     START_EPILOG
        .irp    n, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0
        EPILOG_RESTORE_FREG fs\n, CuFs+8*\n
        .endr
        .irp    n, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1
        EPILOG_RESTORE_REG s\n, CuS1+8*(\n-1)
        .endr
        EPILOG_RESTORE_REG fp, CuFp
        EPILOG_RESTORE_REG ra, CuRa
        EPILOG_STACK_FREE CuFrameLength
        EPILOG_RETURN

        NESTED_END KiCallUserMode

//++
//
// NTSTATUS
// NtCallbackReturn (
//    IN PVOID OutputBuffer OPTIONAL,
//    IN ULONG OutputLength,
//    IN NTSTATUS Status
//    )
//
// Routine Description:
//
//    Returns from a user mode callback to the caller of KiCallUserMode: the
//    output buffer address and length are stored for it, the state of the
//    thread is restored from the callout frame, and the stack is trimmed to
//    that frame. The frames of this service are left behind.
//
// Return Value:
//
//    STATUS_NO_CALLBACK_ACTIVE if no callback is active; otherwise there is no
//    return, and Status is returned to the caller of the callback.
//
//--

        LEAF_ENTRY NtCallbackReturn
        ld      t0, PcCurrentThread(tp)
        ld      t1, ThCallbackStack(t0)
        beqz    t1, 10f                         // no callback is active
        ld      t2, CuA0(t1)
        sd      a0, 0(t2)                       // store the output buffer address
        ld      t2, CuA1(t1)
        sw      a1, 0(t2)                       // store the output buffer length
        sext.w  a0, a2                          // the status of the callback
        ld      t2, CuTrFr(t1)
        sd      t2, ThTrapFrame(t0)             // restore the trap frame address
        ld      t2, CuCbStk(t1)
        sd      t2, ThCallbackStack(t0)         // restore the callback stack address
        ld      t2, CuFcsr(t1)
        fscsr   t2
        ld      t2, CuInStk(t1)
        csrrci  t3, sstatus, SR_SIE
        sd      t2, ThInitialStack(t0)          // restore the initial stack
        sd      t2, PcInitialStack(tp)
        mv      sp, t1                          // trim the stack to the callout frame
        andi    t3, t3, SR_SIE
        csrs    sstatus, t3
        .irp    n, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11
        fld     fs\n, CuFs+8*\n(sp)
        .endr
        .irp    n, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11
        ld      s\n, CuS1+8*(\n-1)(sp)
        .endr
        ld      fp, CuFp(sp)
        ld      ra, CuRa(sp)
        addi    sp, sp, CuFrameLength           // return as KiCallUserMode
        ret
10:     li      a0, STATUS_NO_CALLBACK_ACTIVE
        ret
        LEAF_END NtCallbackReturn

//++
//
// PVOID
// KeSwitchKernelStack (
//    IN PVOID StackBase,
//    IN PVOID StackLimit
//    )
//
// Routine Description:
//
//    Switches the current thread to another (large) kernel stack: the old
//    stack, from the stack pointer to its base, is copied to the top of the
//    new one, and the trap frame address of the thread and the stack pointer
//    are moved with it.
//
//    Compiled code keeps a chain of frame records on the stack, each with the
//    frame pointer of the caller, and finds its frame by it: the chain is
//    moved too, from the one saved here up to the trap frame. (It is followed
//    only upwards and only below the trap frame: what fp was at the entry of
//    the kernel is the user's.)
//
//    N.B. Nothing else on the stack may hold the address of something on the
//         stack.
//
// Arguments:
//
//    StackBase (a0) - the base of the new kernel stack.
//
//    StackLimit (a1) - the limit of the new kernel stack.
//
// Return Value:
//
//    The base of the old kernel stack.
//
//      s1 - new stack base
//      s2 - new stack limit
//      s3 - current thread
//      s4 - old stack base
//      s5 - the displacement of the stack
//      s6 - old trap frame address
//
//--

        NESTED_ENTRY KeSwitchKernelStack

        PROLOG_STACK_ALLOC 64
        PROLOG_SAVE_REG ra, 56
        PROLOG_SAVE_REG fp, 48
        PROLOG_SAVE_REG s1, 40
        PROLOG_SAVE_REG s2, 32
        PROLOG_SAVE_REG s3, 24
        PROLOG_SAVE_REG s4, 16
        PROLOG_SAVE_REG s5, 8
        PROLOG_SAVE_REG s6, 0
        END_PROLOG

        mv      s1, a0
        mv      s2, a1
        ld      s3, PcCurrentThread(tp)
        ld      s4, ThStackBase(s3)
        sub     s5, s1, s4
        ld      s6, ThTrapFrame(s3)
        add     t0, s6, s5
        sd      t0, ThTrapFrame(s3)             // move the trap frame address
        mv      a1, sp                          // copy the stack to the new one
        add     a0, a1, s5
        sub     a2, s4, a1
        call    RtlMoveMemory

        addi    t0, sp, 48
        add     t0, t0, s5                      // where fp is saved, on the new stack
        mv      t1, sp
10:     ld      t2, 0(t0)
        bleu    t2, t1, 20f                     // not above the frame before
        bgeu    t2, s6, 20f                     // not below the trap frame
        mv      t1, t2
        add     t2, t2, s5
        sd      t2, 0(t0)                       // move it
        mv      t0, t2                          // the record it points at
        j       10b

//
// (The fence: as in KiCallUserMode.)
//

20:     csrrci  t0, sstatus, SR_SIE
        sfence.vma
        sd      s1, ThInitialStack(s3)
        sd      s1, ThStackBase(s3)
        sd      s2, ThStackLimit(s3)
        li      t1, 1
        sb      t1, ThLargeStack(s3)
        sd      s1, PcInitialStack(tp)
        sd      s2, PcStackLimit(tp)
        add     sp, sp, s5                      // switch to the new stack
        andi    t0, t0, SR_SIE
        csrs    sstatus, t0
        mv      a0, s4

        START_EPILOG
        EPILOG_RESTORE_REG s6, 0
        EPILOG_RESTORE_REG s5, 8
        EPILOG_RESTORE_REG s4, 16
        EPILOG_RESTORE_REG s3, 24
        EPILOG_RESTORE_REG s2, 32
        EPILOG_RESTORE_REG s1, 40
        EPILOG_RESTORE_REG fp, 48
        EPILOG_RESTORE_REG ra, 56
        EPILOG_STACK_FREE 64
        EPILOG_RETURN

        NESTED_END KeSwitchKernelStack
