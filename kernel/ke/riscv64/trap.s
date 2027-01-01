//++
//
// Module Name:
//
//    trap.s
//
// Abstract:
//
//    The trap entry of the RISC-V 64 kernel and the dispatch of exceptions,
//    system services and interrupts. The structure is that of ke\arm64\trap.asm.
//
//    The processor has one entry for everything, KiTrapEntry, and changes no
//    register but pc and those of supervisor mode. tp is the PCR in kernel
//    mode and the TEB in user mode, and sscratch tells the two apart: it holds
//    the PCR while user mode runs and zero while the kernel does. What user
//    mode had in tp is never used by the kernel.
//
//    From user mode the trap frame is built at the initial stack of the
//    thread, from kernel mode below the interrupted stack pointer, if that is
//    above the limit of the stack; otherwise the system stops on the panic
//    stack. The frame holds the volatile registers, and the exception frame
//    below it the others. The entry of a system service saves no floating
//    registers: the calling standard keeps only fs0 - fs11 over a call. Such
//    a frame is told from the others by its cause (KI_SERVICE_FRAME).
//
//    A thread may go on on another processor than the one it was trapped on,
//    so tp is never taken from a frame: the exit puts the right one there.
//
//    A system service has its number in t0. User mode enters by ecall, and
//    the stub of a kernel mode service branches to KiServiceInternal. (An
//    ecall in kernel mode is a call of the firmware and does not come here.)
//
//--

#include "ksriscv64.h"
#include "kxriscv64.h"

#define SR_SIE 0x2
#define SR_SPIE 0x20
#define SR_SPP 0x100

//
// The arguments of a service that are passed in memory: sixteen, beside the
// eight in registers.
//

#define ServiceArguments 128

//
// The trap frame from the stack pointer in the bodies below.
//

#define TdTrapFrame (ExceptionRecordLength + ExceptionFrameLength)
#define SsTrapFrame (ServiceArguments + ExceptionFrameLength)
#define TxExceptionFrame 16
#define TxTrapFrame (16 + ExceptionFrameLength)

//
// The address of a field that may be out of the reach of a load. The two
// registers are not the same one: the first has the offset before the base is
// added.
//

        .macro  FIELD_ADDRESS Register, Base, Offset
        .ifc    \Register,\Base
        .error  "FIELD_ADDRESS: the base is overwritten"
        .endif
        li      \Register, \Offset
        add     \Register, \Register, \Base
        .endm

//
// Save the volatile registers but sp and tp in the trap frame at sp.
//

        .macro  SAVE_VOLATILE_STATE
        sd      ra, TrRa(sp)
        sd      gp, TrGp(sp)
        sd      t0, TrT0(sp)
        sd      t1, TrT0+8(sp)
        sd      t2, TrT0+16(sp)
        sd      fp, TrFp(sp)
        .irp    n, 0, 1, 2, 3, 4, 5, 6, 7
        sd      a\n, TrA0+8*\n(sp)
        .endr
        .irp    n, 3, 4, 5, 6
        sd      t\n, TrT3+8*(\n-3)(sp)
        .endr
        .endm

//
// Save the state of supervisor mode; leaves the cause in t2. t0 is scratch,
// t1 the previous mode.
//

        .macro  SAVE_TRAP_STATE
        csrr    t0, sepc
        sd      t0, TrPc(sp)
        csrr    t0, sstatus
        sd      t0, TrSstatus(sp)
        csrr    t0, stval
        sd      t0, TrFaultAddress(sp)
        csrr    t2, scause
        sd      t2, TrCause(sp)
        frcsr   t0
        sw      t0, TrFcsr(sp)
        sb      t1, TrPreviousMode(sp)
        sb      zero, TrExceptionActive(sp)
        sb      zero, TrOldIrql(sp)
        sd      zero, TrOnInterruptStack(sp)
        .endm

        .macro  SAVE_FLOATING_STATE
        .irp    n, 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
        fsd     f\n, TrF+8*\n(sp)
        .endr
        .endm

        .macro  RESTORE_FLOATING_STATE
        .irp    n, 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
        fld     f\n, TrF+8*\n(sp)
        .endr
        .endm

//
// The prologue that builds an exception frame below a trap frame, and the
// instructions that load the registers back from one at an offset.
//

        .macro  PROLOG_EXCEPTION_FRAME
        .seh_trap_frame
        PROLOG_STACK_ALLOC ExceptionFrameLength
        .irp    n, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11
        PROLOG_SAVE_REG s\n, ExS1+8*(\n-1)
        .endr
        .irp    n, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11
        PROLOG_SAVE_FREG fs\n, ExFs+8*\n
        .endr
        .endm

        .macro  RESTORE_EXCEPTION_FRAME Offset
        .irp    n, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11
        fld     fs\n, \Offset+ExFs+8*\n(sp)
        .endr
        .irp    n, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11
        ld      s\n, \Offset+ExS1+8*(\n-1)(sp)
        .endr
        .endm

//++
//
// KiTrapEntry
//
// Routine Description:
//
//    The address in stvec. Entered with interrupts disabled and every
//    register but the stack pointer and tp as the trapped code left it.
//
//--

        LEAF_ENTRY KiTrapEntry

        csrrw   tp, sscratch, tp
        beqz    tp, 10f

//
// From user mode: tp is the PCR, and sscratch what user mode had in tp.
//

        sd      sp, PcTrapScratch(tp)
        ld      sp, PcInitialStack(tp)
        addi    sp, sp, -TrapFrameLength
        SAVE_VOLATILE_STATE
        ld      t0, PcTrapScratch(tp)
        sd      t0, TrSp(sp)
        csrrw   t0, sscratch, zero              // the kernel runs now
        sd      t0, TrTp(sp)
        li      t1, UserMode
        SAVE_TRAP_STATE
        bltz    t2, 20f
        li      t0, KI_SERVICE_FRAME_CAUSE
        bne     t2, t0, 30f

//
// A system service returns after the ecall, which sepc is the address of.
//

        ld      t0, TrPc(sp)
        addi    t0, t0, 4
        sd      t0, TrPc(sp)
        j       KiSystemService

//
// From kernel mode: sscratch was zero and is what tp was, the PCR.
//

10:     csrrw   tp, sscratch, tp
        sd      t0, PcTrapScratch(tp)
        ld      t0, PcStackLimit(tp)
        addi    sp, sp, -TrapFrameLength
        bltu    sp, t0, 40f
        ld      t0, PcTrapScratch(tp)
        SAVE_VOLATILE_STATE
        addi    t0, sp, TrapFrameLength
        sd      t0, TrSp(sp)
        sd      tp, TrTp(sp)
        li      t1, KernelMode
        SAVE_TRAP_STATE
        bgez    t2, 30f

20:     SAVE_FLOATING_STATE
        j       KiInterruptException

30:     SAVE_FLOATING_STATE
        j       KiTrapDispatch

//
// The kernel stack is used up, or the stack pointer is none: the frame is
// built on the panic stack, which becomes the stack of the processor, and
// the system stops.
//

40:     addi    sp, sp, TrapFrameLength
        sd      sp, PcTrapScratch+8(tp)
        FIELD_ADDRESS t0, tp, PcPanicStack
        ld      sp, 0(t0)
        sd      sp, PcInitialStack(tp)
        li      t0, -KERNEL_STACK_SIZE
        add     t0, t0, sp
        sd      t0, PcStackLimit(tp)
        ld      t0, PcTrapScratch(tp)
        addi    sp, sp, -TrapFrameLength
        SAVE_VOLATILE_STATE
        ld      t0, PcTrapScratch+8(tp)
        sd      t0, TrSp(sp)
        sd      tp, TrTp(sp)
        li      t1, KernelMode
        SAVE_TRAP_STATE
        SAVE_FLOATING_STATE
        mv      a0, sp
        call    KiKernelStackOverflow
        ebreak

        LEAF_END KiTrapEntry

//++
//
// KiTrapDispatch
//
// Routine Description:
//
//    Entered with sp = the trap frame of an exception that is not a system
//    service. KiSynchronousException is called with interrupts as they were
//    at the trap, and either resolves it or describes an exception for
//    KiDispatchException. Both ways go on through KiExceptionExit.
//
//--

        NESTED_ENTRY KiTrapDispatch

        PROLOG_EXCEPTION_FRAME
        PROLOG_STACK_ALLOC ExceptionRecordLength
        END_PROLOG

        ld      t0, TdTrapFrame+TrSstatus(sp)
        andi    t0, t0, SR_SPIE
        beqz    t0, 10f
        csrsi   sstatus, SR_SIE                 // interrupts as at the trap
10:     addi    a0, sp, TdTrapFrame
        mv      a1, sp                          // exception record
        call    KiSynchronousException
        andi    a0, a0, 0xff
        beqz    a0, 20f

        ALTERNATE_ENTRY KiExceptionDispatch

        mv      a0, sp                          // exception record
        addi    a1, sp, ExceptionRecordLength   // exception frame
        addi    a2, sp, TdTrapFrame
        lbu     a3, TrPreviousMode(a2)
        li      a4, 1                           // first chance
        call    KiDispatchException
20:     csrci   sstatus, SR_SIE                 // (the unwind data ends to be true here)
        addi    sp, sp, ExceptionRecordLength
        j       KiExceptionExit

        NESTED_END KiTrapDispatch

//++
//
// KiExceptionExit
//
// Routine Description:
//
//    Entered with sp = an exception frame and the trap frame above it: loads
//    the nonvolatile registers from the one and exits through the other.
//    Also the exit of a user thread's startup and of the continue and raise
//    exception services. Interrupts are disabled first: one taken once the
//    exception frame is released would build its frames over it.
//
//--

        LEAF_ENTRY KiExceptionExit

        csrci   sstatus, SR_SIE
        RESTORE_EXCEPTION_FRAME 0
        addi    sp, sp, ExceptionFrameLength
        j       KiTrapExit

        LEAF_END KiExceptionExit

//++
//
// KiTrapExit
//
// Routine Description:
//
//    Returns from the trap frame at sp, with the nonvolatile registers of the
//    trapped code loaded or, for user mode, in the exception frame below.
//
//    If the trapped code goes on with interrupts enabled, the interrupt
//    requests above the current IRQL are dispatched first. Before a return to
//    user mode, kernel mode alerted is cleared and a pending user mode APC
//    delivered.
//
//--

        NESTED_ENTRY KiTrapExit

        .seh_trap_frame
        PROLOG_STACK_ALLOC (ExceptionFrameLength+16)
        END_PROLOG

10:     csrci   sstatus, SR_SIE
        ld      a1, TxTrapFrame+TrSstatus(sp)
        andi    t0, a1, SR_SPIE
        beqz    t0, 20f                         // goes on with interrupts disabled
        FIELD_ADDRESS t0, tp, PcInterruptRequest
        lw      t0, 0(t0)
        lbu     a0, PcCurrentIrql(tp)
        srlw    t0, t0, a0
        srliw   t0, t0, 1
        beqz    t0, 20f                         // no request above the current IRQL
        call    KiDispatchInterruptRequest      // (the current IRQL, sstatus of the trap)
        j       10b

20:     andi    t0, a1, SR_SPP
        bnez    t0, 40f                         // kernel mode

        ld      t0, PcCurrentThread(tp)
        sb      zero, ThAlerted(t0)             // clear kernel mode alerted
        lbu     t1, ThApcState+AsUserApcPending(t0)
        beqz    t1, 30f

        li      t0, APC_LEVEL                   // deliver the user mode APC
        sb      t0, PcCurrentIrql(tp)
        csrsi   sstatus, SR_SIE
        li      a0, UserMode
        addi    a1, sp, TxExceptionFrame
        addi    a2, sp, TxTrapFrame
        call    KiDeliverApc
        li      a0, 0                           // user mode is at PASSIVE_LEVEL
        call    KeLowerIrql
        j       10b

//
// To user mode: its tp is the TEB, whatever the context that goes on says (a
// new thread's says zero), and the next trap finds the PCR in sscratch.
//

30:     RESTORE_EXCEPTION_FRAME TxExceptionFrame
        addi    sp, sp, TxTrapFrame
        ld      t0, PcTeb(tp)
        sd      t0, TrTp(sp)
        csrw    sscratch, tp
        j       50f

//
// To kernel mode: tp is the PCR of the processor this is, not of the one the
// trap was on.
//

40:     addi    sp, sp, TxTrapFrame
        sd      tp, TrTp(sp)

50:     ld      t0, TrCause(sp)
        li      t1, KI_SERVICE_FRAME_CAUSE
        beq     t0, t1, 55f
        RESTORE_FLOATING_STATE
        j       60f

//
// A system service does not hand the program what the kernel left in the
// volatile floating registers: they are cleared.
//

55:     .irp    n, 0,1,2,3,4,5,6,7,8,9,10,11
        fmv.d.x ft\n, zero
        .endr
        .irp    n, 0,1,2,3,4,5,6,7
        fmv.d.x fa\n, zero
        .endr

//
// The store conditional ends a reservation that the code trapped or the
// kernel left: one of another thread must not make its next one succeed. It
// writes what is there already.
//

60:     lw      t0, TrFcsr(sp)
        fscsr   t0
        ld      t0, TrSstatus(sp)
        csrw    sstatus, t0
        ld      t0, TrPc(sp)
        addi    t1, sp, TrPc
        sc.d    zero, t0, (t1)
        csrw    sepc, t0
        ld      ra, TrRa(sp)
        ld      gp, TrGp(sp)
        ld      tp, TrTp(sp)
        ld      t0, TrT0(sp)
        ld      t1, TrT0+8(sp)
        ld      t2, TrT0+16(sp)
        ld      fp, TrFp(sp)
        .irp    n, 0, 1, 2, 3, 4, 5, 6, 7
        ld      a\n, TrA0+8*\n(sp)
        .endr
        .irp    n, 3, 4, 5, 6
        ld      t\n, TrT3+8*(\n-3)(sp)
        .endr
        ld      sp, TrSp(sp)
        sret

        NESTED_END KiTrapExit

//++
//
// KiServiceInternal
//
// Routine Description:
//
//    A system service called in kernel mode, by the branch of a stub with the
//    service number in t0 and the return address in ra. A trap frame is built
//    below the stack pointer, as if the call had been a trap; the service
//    returns to ra.
//
//--

        LEAF_ENTRY KiServiceInternal

        addi    sp, sp, -TrapFrameLength
        sd      ra, TrRa(sp)
        sd      ra, TrPc(sp)
        sd      gp, TrGp(sp)
        sd      t0, TrT0(sp)
        sd      fp, TrFp(sp)
        .irp    n, 0, 1, 2, 3, 4, 5, 6, 7
        sd      a\n, TrA0+8*\n(sp)
        .endr
        addi    t1, sp, TrapFrameLength
        sd      t1, TrSp(sp)
        csrrci  t1, sstatus, SR_SIE
        andi    t2, t1, SR_SIE
        slli    t2, t2, 4                       // enabled after the return, as now
        andi    t1, t1, ~(SR_SIE | SR_SPIE)
        or      t1, t1, t2
        ori     t1, t1, SR_SPP
        sd      t1, TrSstatus(sp)
        li      t1, KI_SERVICE_FRAME_CAUSE
        sd      t1, TrCause(sp)
        sd      zero, TrFaultAddress(sp)
        frcsr   t1
        sw      t1, TrFcsr(sp)
        sb      zero, TrExceptionActive(sp)
        sb      zero, TrOldIrql(sp)
        sd      zero, TrOnInterruptStack(sp)
        li      t1, KernelMode
        j       KiSystemService

        LEAF_END KiServiceInternal

//++
//
// KiSystemService
//
// Routine Description:
//
//    The system service dispatcher, entered with interrupts disabled, sp =
//    the trap frame, t1 = the new previous mode and the service number in the
//    frame. What it does, and its tables, are those of ke\arm64\trap.asm.
//
//      s1 - trap frame
//      s2 - service descriptor
//      s3 - current thread
//      s4 - previous mode
//      s5 - service routine
//      s6 - bytes of arguments in memory
//      s7 - offset of the descriptor in the table
//      s8 - service number
//
//    KiSystemServiceHandler (trapc.c) completes the service with the status of
//    an exception that the capture of the arguments raises.
//
//--

        NESTED_ENTRY KiSystemService, KiSystemServiceHandler

        PROLOG_EXCEPTION_FRAME
        PROLOG_STACK_ALLOC ServiceArguments
        END_PROLOG

        addi    s1, sp, SsTrapFrame
        ld      s3, PcCurrentThread(tp)
        lbu     t0, ThPreviousMode(s3)
        sb      t0, TrPreviousMode(s1)          // save the old previous mode
        sb      t1, ThPreviousMode(s3)          // set the new previous mode
        mv      s4, t1
        ld      t0, ThTrapFrame(s3)
        sd      t0, TrTrapFrame(s1)             // save the old trap frame address
        ld      s8, TrT0(s1)
        ld      t0, TrSstatus(s1)
        andi    t0, t0, SR_SPIE
        beqz    t0, KiSystemServiceRepeat
        csrsi   sstatus, SR_SIE                 // interrupts as at the call

        ALTERNATE_ENTRY KiSystemServiceRepeat

        sd      s1, ThTrapFrame(s3)             // set the trap frame address
        ld      s2, ThServiceTable(s3)
        srliw   s7, s8, SERVICE_TABLE_SHIFT
        andi    s7, s7, SERVICE_TABLE_MASK      // offset of the descriptor
        add     s2, s2, s7
        li      t0, SERVICE_NUMBER_MASK
        and     t0, t0, s8                      // number in the table
        lwu     t1, SdLimit(s2)
        bgeu    t0, t1, 50f                     // invalid service number
        ld      t1, SdBase(s2)
        slli    t2, t0, 3
        add     t1, t1, t2
        ld      s5, 0(t1)                       // service routine
        ld      t1, SdNumber(s2)
        add     t1, t1, t0
        lbu     s6, 0(t1)                       // bytes of arguments in memory
        li      t0, SERVICE_TABLE_TEST
        bne     s7, t0, 10f                     // not a Win32k service
        ld      t1, ThTeb(s3)
        FIELD_ADDRESS t0, t1, TeGdiBatchCount

//
// (The TEB is the program's memory: a read of it that cannot be satisfied
// completes the service with the status, as one of the copy below does.)
//

        ALTERNATE_ENTRY KiSystemServiceGdiTebAccess

        lw      t0, 0(t0)
        beqz    t0, 10f                         // no GDI calls batched
        lla     t0, KeGdiFlushUserBatch
        ld      t0, 0(t0)
        jalr    t0                              // flush the GDI user batch

10:     beqz    s6, 40f

//
// Capture the arguments in memory on the caller's stack, so that the caller
// cannot change them after they are probed. A user stack outside the user
// region is replaced by the probe address, which faults.
//

        ld      t0, TrSp(s1)
        beqz    s4, 15f
        lla     t1, MmUserProbeAddress
        ld      t1, 0(t1)
        bltu    t0, t1, 15f
        mv      t0, t1
15:     mv      t1, sp

        ALTERNATE_ENTRY KiSystemServiceStartAddress

20:     ld      t2, 0(t0)
        sd      t2, 0(t1)
        addi    t0, t0, 8
        addi    t1, t1, 8
        addi    s6, s6, -8
        bgtz    s6, 20b

        ALTERNATE_ENTRY KiSystemServiceEndAddress

40:     .irp    n, 0, 1, 2, 3, 4, 5, 6, 7
        ld      a\n, TrA0+8*\n(s1)
        .endr
        jalr    s5                              // call the system service

//
// Store the completion status, count the call, restore the previous mode and
// the trap frame address of the thread, and return through the trap frame.
//

        ALTERNATE_ENTRY KiSystemServiceExit

        sd      a0, TrA0(s1)
        csrci   sstatus, SR_SIE
        ld      t1, PcPrcb(tp)                  // of the processor run on now
        FIELD_ADDRESS t0, t1, PbKeSystemCalls
        lw      t1, 0(t0)
        addiw   t1, t1, 1
        sw      t1, 0(t0)
        lbu     t0, TrPreviousMode(s1)
        sb      t0, ThPreviousMode(s3)          // restore the old previous mode
        ld      t0, TrTrapFrame(s1)
        sd      t0, ThTrapFrame(s3)             // restore the old trap frame address
        addi    sp, sp, ServiceArguments
        RESTORE_EXCEPTION_FRAME 0
        addi    sp, sp, ExceptionFrameLength
        j       KiTrapExit

//
// The service number is beyond the limit of its table. A Win32k service
// makes the thread a GUI thread, which moves it with its frames to a large
// stack, and is dispatched again.
//

50:     li      t0, SERVICE_TABLE_TEST
        bne     s7, t0, 55f                     // not a Win32k service
        call    PsConvertToGuiThread
        addi    s1, sp, SsTrapFrame             // the trap frame, on the new stack
        sext.w  a0, a0
        beqz    a0, KiSystemServiceRepeat       // converted: dispatch the service

55:     li      a0, STATUS_INVALID_SYSTEM_SERVICE
        j       KiSystemServiceExit

        NESTED_END KiSystemService

//++
//
// NTSTATUS
// NtContinue (
//    IN PCONTEXT ContextRecord,
//    IN BOOLEAN TestAlert
//    )
//
// Routine Description:
//
//    Goes on with a context: it is put in the trap frame of the thread, which
//    is that of this service, and the exception frame below it, and the
//    system is left as after an exception.
//
// Return Value:
//
//    Only if the context record is misaligned or not accessible: the status.
//
//--

        NESTED_ENTRY NtContinue

        PROLOG_STACK_ALLOC 32
        PROLOG_SAVE_REG ra, 24
        PROLOG_SAVE_REG s1, 16
        PROLOG_SAVE_REG s2, 8
        END_PROLOG

        andi    s2, a1, 0xff                    // test alert
        ld      t0, PcCurrentThread(tp)
        ld      s1, ThTrapFrame(t0)             // trap frame
        addi    a1, s1, -ExceptionFrameLength   // exception frame
        mv      a2, s1
        call    KiContinue
        sext.w  a0, a0
        bnez    a0, 20f

        ld      t0, PcCurrentThread(tp)
        lbu     t1, TrPreviousMode(s1)
        lbu     a0, ThPreviousMode(t0)          // previous mode
        sb      t1, ThPreviousMode(t0)          // restore that of the thread
        ld      t1, TrTrapFrame(s1)
        sd      t1, ThTrapFrame(t0)             // and its trap frame address
        beqz    s2, 10f
        call    KeTestAlertThread               // test alert for the previous mode
10:     addi    sp, s1, -ExceptionFrameLength
        j       KiExceptionExit

20:     START_EPILOG
        EPILOG_RESTORE_REG s2, 8
        EPILOG_RESTORE_REG s1, 16
        EPILOG_RESTORE_REG ra, 24
        EPILOG_STACK_FREE 32
        EPILOG_RETURN

        NESTED_END NtContinue

//++
//
// NTSTATUS
// NtRaiseException (
//    IN PEXCEPTION_RECORD ExceptionRecord,
//    IN PCONTEXT ContextRecord,
//    IN BOOLEAN FirstChance
//    )
//
// Routine Description:
//
//    Raises an exception, as a first or second chance one.
//
// Return Value:
//
//    Only if a record is misaligned or not accessible: the status.
//
//--

        NESTED_ENTRY NtRaiseException

        PROLOG_STACK_ALLOC 16
        PROLOG_SAVE_REG ra, 8
        PROLOG_SAVE_REG s1, 0
        END_PROLOG

        ld      t0, PcCurrentThread(tp)
        ld      s1, ThTrapFrame(t0)             // trap frame
        mv      a4, a2                          // first chance
        addi    a2, s1, -ExceptionFrameLength   // exception frame
        mv      a3, s1
        call    KiRaiseException                // marshall the arguments and dispatch
        sext.w  a0, a0
        bnez    a0, 10f
        addi    sp, s1, -ExceptionFrameLength
        j       KiExceptionExit

10:     START_EPILOG
        EPILOG_RESTORE_REG s1, 0
        EPILOG_RESTORE_REG ra, 8
        EPILOG_STACK_FREE 16
        EPILOG_RETURN

        NESTED_END NtRaiseException

//++
//
// KiInterruptException
//
// Routine Description:
//
//    Entered with interrupts disabled and sp = the trap frame of an
//    interrupt. The HAL's interrupt dispatcher is called on the interrupt
//    stack through PCR->InterruptRoutine[IRQ_VECTOR], with a0 = its address
//    and a1 = the trap frame (whose cause says which interrupt it is). It
//    raises IRQL to the level of the interrupt and returns with interrupts
//    disabled. The exit through KiTrapExit dispatches the requests it made,
//    so this may end in a context switch.
//
//      s1 - fields of the PCR out of the reach of a load
//      fp - trap frame, by which the stack of the frames is found again and
//           the stack walked from the interrupt stack
//
//--

        NESTED_ENTRY KiInterruptException

        PROLOG_EXCEPTION_FRAME
        WIDE    addi fp, sp, ExceptionFrameLength
        .seh_add_fp ExceptionFrameLength
        END_PROLOG

        FIELD_ADDRESS s1, tp, PcOnInterruptStack
        lbu     t0, PcCurrentIrql(tp)
        sb      t0, TrOldIrql(fp)
        lwu     t0, 0(s1)
        sd      t0, TrOnInterruptStack(fp)
        li      t1, 1
        sw      t1, 0(s1)                       // set the stack indicator
        bnez    t0, 10f                         // already on the interrupt stack
        ld      t0, PcInitialStack(tp)
        ld      t1, PcStackLimit(tp)
        sd      t0, PcSavedInitialStack-PcOnInterruptStack(s1)
        sd      t1, PcSavedStackLimit-PcOnInterruptStack(s1)
        ld      t0, PcInterruptStack-PcOnInterruptStack(s1)
        li      t1, -KERNEL_STACK_SIZE
        add     t1, t1, t0
        sd      t0, PcInitialStack(tp)
        sd      t1, PcStackLimit(tp)
        mv      sp, t0

10:     FIELD_ADDRESS a0, tp, (PcInterruptRoutine + IRQ_VECTOR * 8)
        ld      a0, 0(a0)
        mv      a1, fp
        jalr    a0                              // the HAL's interrupt dispatcher
        csrci   sstatus, SR_SIE
        ld      t0, TrOnInterruptStack(fp)
        sw      t0, 0(s1)                       // restore the stack indicator
        bnez    t0, 20f
        ld      t0, PcSavedInitialStack-PcOnInterruptStack(s1)
        ld      t1, PcSavedStackLimit-PcOnInterruptStack(s1)
        sd      t0, PcInitialStack(tp)          // back on the thread stack
        sd      t1, PcStackLimit(tp)
20:     addi    sp, fp, -ExceptionFrameLength   // back on the stack of the frames

        ld      t1, PcPrcb(tp)
        FIELD_ADDRESS t0, t1, PbInterruptCount
        lw      t1, 0(t0)
        addiw   t1, t1, 1
        sw      t1, 0(t0)
        lbu     t0, TrOldIrql(fp)
        sb      t0, PcCurrentIrql(tp)           // the IRQL of the interrupted code

        RESTORE_EXCEPTION_FRAME 0
        addi    sp, sp, ExceptionFrameLength
        j       KiTrapExit

        NESTED_END KiInterruptException
