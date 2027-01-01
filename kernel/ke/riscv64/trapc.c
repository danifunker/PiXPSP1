/*++

Module Name:

    trapc.c

Abstract:

    The C handlers of the trap entry (trap.s, KiTrapDispatch): every exception
    but a system service comes to KiSynchronousException with its cause
    (scause) and the value that goes with it (stval), the fault address of an
    access, in the trap frame. A page fault is offered to memory management;
    every other exception, and a fault memory management cannot resolve, is
    described in an exception record for KiDispatchException. Also the
    exception handler of the system service dispatcher.

    What faults is an entry that is not valid, a write to a page that is not
    dirty yet, a reference to a page whose accessed bit was cleared, an address
    this processor remembers as not valid from before it was mapped, or a real
    violation: MmAccessFault tells them apart.

Environment:

    Kernel mode only.

--*/

#include "ki.h"

//
// The causes of an exception (scause).
//

#define CAUSE_FETCH_MISALIGNED          0
#define CAUSE_FETCH_ACCESS              1
#define CAUSE_ILLEGAL_INSTRUCTION       2
#define CAUSE_BREAKPOINT                3
#define CAUSE_LOAD_MISALIGNED           4
#define CAUSE_LOAD_ACCESS               5
#define CAUSE_STORE_MISALIGNED          6
#define CAUSE_STORE_ACCESS              7
#define CAUSE_FETCH_PAGE_FAULT          12
#define CAUSE_LOAD_PAGE_FAULT           13
#define CAUSE_STORE_PAGE_FAULT          15

//
// The opcode of the instructions that read and write the control and status
// registers and of the privileged ones.
//

#define OPCODE_MASK                     0x7f
#define OPCODE_SYSTEM                   0x73

//
// The fault status memory management is given (miriscv64.h,
// MI_FAULT_STATUS_INDICATES_WRITE and _EXECUTION).
//

#define KI_FAULT_READ                   0x0
#define KI_FAULT_WRITE                  0x1
#define KI_FAULT_EXECUTE                0x10

//
// The status of a failed assertion (a break instruction of the compiler's
// __assert), which the status codes of this system do not have yet.
//

#if !defined(STATUS_ASSERTION_FAILURE)
#define STATUS_ASSERTION_FAILURE ((NTSTATUS)0xC0000420L)
#endif

//
// The stop of a fast fail in kernel mode (the compiler's check of a stack
// buffer, the __fastfail intrinsic), which the bug codes of this system do
// not have yet either.
//

#if !defined(KERNEL_SECURITY_CHECK_FAILURE)
#define KERNEL_SECURITY_CHECK_FAILURE 0x139
#endif

#if !defined(STATUS_STACK_BUFFER_OVERRUN)
#define STATUS_STACK_BUFFER_OVERRUN ((NTSTATUS)0xC0000409L)
#endif

extern BOOLEAN PsWatchEnabled;

//
// The fault and resume labels of the pop of a sequenced singly linked list
// (rtl\riscv64\slist.s).
//

VOID ExpInterlockedPopEntrySListFault (VOID);
VOID ExpInterlockedPopEntrySListResume (VOID);

//
// The bounds of the argument capture of the system service dispatcher, and
// its exit (ke\riscv64\trap.s).
//

VOID KiSystemServiceStartAddress (VOID);
VOID KiSystemServiceEndAddress (VOID);
VOID KiSystemServiceGdiTebAccess (VOID);
VOID KiSystemServiceExit (VOID);


static
BOOLEAN
KiMemoryManagementFault (
    IN PKTRAP_FRAME TrapFrame,
    IN PEXCEPTION_RECORD ExceptionRecord,
    IN ULONG_PTR FaultStatus
    )

/*++

Routine Description:

    This function calls memory management to resolve a page fault. If memory management cannot resolve it, the
    exception is described as the other ports describe an access violation.

Arguments:

    TrapFrame - Supplies a pointer to the trap frame.

    ExceptionRecord - Supplies a pointer to the exception record to fill.

    FaultStatus - Supplies whether the reference was a read, a write or the
        fetch of an instruction.

Return Value:

    FALSE if the fault was resolved, TRUE if the exception is to be
    dispatched.

--*/

{

    NTSTATUS Status;

    Status = MmAccessFault(FaultStatus,
                           (PVOID)TrapFrame->FaultAddress,
                           (KPROCESSOR_MODE)TrapFrame->PreviousMode,
                           TrapFrame);

    if (NT_SUCCESS(Status)) {

        //
        // The processor may remember the entry as it was: not valid, not
        // accessed or not dirty. The fault may also have been for nothing
        // but that, an entry another processor made valid meanwhile, which
        // no one flushes for. It may be that of a directory, and a flush of
        // one address is not for those: everything is flushed.
        //

        KeFlushCurrentTb();
        if (PsWatchEnabled && (TrapFrame->PreviousMode == UserMode)) {
            PsWatchWorkingSet(Status,
                              (PVOID)TrapFrame->Pc,
                              (PVOID)TrapFrame->FaultAddress);
        }

        return FALSE;
    }

    //
    // A fault of the pop of a sequenced singly linked list on an entry popped
    // and freed meanwhile: the pop resumes, the head having changed
    // (rtl\riscv64\slist.s).
    //

    if (KeInvalidAccessAllowed(TrapFrame) != FALSE) {
        TrapFrame->Pc = (ULONG64)ExpInterlockedPopEntrySListResume;
        return FALSE;
    }

    //
    // A page fault at an IRQL greater than APC_LEVEL.
    //

    if (Status == (STATUS_IN_PAGE_ERROR | 0x10000000)) {
        KeBugCheckEx(IRQL_NOT_LESS_OR_EQUAL,
                     TrapFrame->FaultAddress,
                     KeGetCurrentIrql(),
                     FaultStatus & KI_FAULT_WRITE,
                     TrapFrame->Pc);
    }

    ExceptionRecord->NumberParameters = 2;
    ExceptionRecord->ExceptionInformation[0] = FaultStatus & KI_FAULT_WRITE;
    ExceptionRecord->ExceptionInformation[1] = TrapFrame->FaultAddress;
    if ((Status != STATUS_ACCESS_VIOLATION) &&
        (Status != STATUS_GUARD_PAGE_VIOLATION) &&
        (Status != STATUS_STACK_OVERFLOW)) {
        ExceptionRecord->NumberParameters = 3;
        ExceptionRecord->ExceptionInformation[2] = (ULONG_PTR)(LONG_PTR)Status;
        Status = STATUS_IN_PAGE_ERROR;
    }

    ExceptionRecord->ExceptionCode = Status;
    return TRUE;
}


static
BOOLEAN
KiReadInstruction (
    IN PKTRAP_FRAME TrapFrame,
    IN ULONG_PTR Address,
    OUT PULONG Instruction
    )

/*++

Routine Description:

    This function reads the instruction at an address of the trapped code. An
    instruction of two bytes may be the last of its page, so the second half
    of one is read only if the first says that it has one.

    The address is one the processor has just fetched from, or the one after
    it. Nothing is read above APC_LEVEL from user mode, whose pages may be gone
    again; the code of the kernel that breaks is not paged out.

Arguments:

    TrapFrame - Supplies a pointer to the trap frame.

    Address - Supplies the address.

    Instruction - Receives the instruction, zero extended if it has two bytes.

Return Value:

    FALSE if it cannot be read.

--*/

{
    ULONG Value;

    *Instruction = 0;
    try {
        if (TrapFrame->PreviousMode != KernelMode) {
            ProbeForRead((PVOID)Address, sizeof(ULONG), sizeof(USHORT));
        }

        Value = *(volatile USHORT *)Address;
        if ((Value & 3) == 3) {
            Value |= (ULONG)*(volatile USHORT *)(Address + 2) << 16;
        }

    } except (EXCEPTION_EXECUTE_HANDLER) {
        return FALSE;
    }

    *Instruction = Value;
    return TRUE;
}


static
VOID
KiBreakpointException (
    IN PKTRAP_FRAME TrapFrame,
    IN PEXCEPTION_RECORD ExceptionRecord
    )

/*++

Routine Description:

    This function describes the exception of a break instruction.

    ebreak carries no code. One of four bytes that is followed by lui zero has
    the reason in that (ntriscv64.w): a debug service with its code in t0, an
    assertion, or a fast fail with its code in a0. Any other is a breakpoint.
    The code of a breakpoint is in the first parameter of its exception, as the
    MIPS break code is.

Arguments:

    TrapFrame - Supplies a pointer to the trap frame.

    ExceptionRecord - Supplies a pointer to the exception record to fill.

--*/

{
    ULONG Hint;
    ULONG Instruction;

    Hint = 0;
    if ((KiReadInstruction(TrapFrame, TrapFrame->Pc, &Instruction) != FALSE) &&
        (Instruction == RISCV64_EBREAK)) {
        KiReadInstruction(TrapFrame, TrapFrame->Pc + 4, &Hint);
    }

    switch (Hint) {
    case (ULONG)RISCV64_TRAP_HINT(RISCV64_DEBUG_SERVICE):

        //
        // The service, and the return address of its caller: a stop for a
        // breakpoint no debugger takes then names who called.
        //

        ExceptionRecord->ExceptionCode = STATUS_BREAKPOINT;
        ExceptionRecord->NumberParameters = 2;
        ExceptionRecord->ExceptionInformation[0] = TrapFrame->T0;
        ExceptionRecord->ExceptionInformation[1] = TrapFrame->Ra;
        break;

    case (ULONG)RISCV64_TRAP_HINT(RISCV64_ASSERT):
        ExceptionRecord->ExceptionCode = STATUS_ASSERTION_FAILURE;
        break;

    case (ULONG)RISCV64_TRAP_HINT(RISCV64_FASTFAIL):
        if (TrapFrame->PreviousMode == KernelMode) {
            KeBugCheckEx(KERNEL_SECURITY_CHECK_FAILURE,
                         TrapFrame->A0,
                         (ULONG_PTR)TrapFrame,
                         TrapFrame->Pc,
                         0);
        }

        ExceptionRecord->ExceptionCode = STATUS_STACK_BUFFER_OVERRUN;
        ExceptionRecord->ExceptionFlags = EXCEPTION_NONCONTINUABLE;
        ExceptionRecord->NumberParameters = 1;
        ExceptionRecord->ExceptionInformation[0] = TrapFrame->A0;
        break;

    default:
        ExceptionRecord->ExceptionCode = STATUS_BREAKPOINT;
        ExceptionRecord->NumberParameters = 1;
        ExceptionRecord->ExceptionInformation[0] = KERNEL_BREAKPOINT;
        break;
    }
}


BOOLEAN
KiSynchronousException (
    IN PKTRAP_FRAME TrapFrame,
    OUT PEXCEPTION_RECORD ExceptionRecord
    )

/*++

Routine Description:

    This function handles an exception that is not a system service, by its
    cause.

    (A division by zero and a floating point operation raise no exception on
    RISC-V. A misaligned reference the processor does not do itself is done by
    the firmware; one that comes here is of an instruction that has to be
    aligned, a load reserved, a store conditional or an atomic operation.)

Arguments:

    TrapFrame - Supplies a pointer to the trap frame.

    ExceptionRecord - Supplies a pointer to the exception record to fill.

Return Value:

    FALSE if the exception was resolved and the trapped code resumes, TRUE if
    the exception described in the record is to be dispatched.

--*/

{
    ULONG Instruction;

    ExceptionRecord->ExceptionFlags = 0;
    ExceptionRecord->ExceptionRecord = NULL;
    ExceptionRecord->ExceptionAddress = (PVOID)TrapFrame->Pc;
    ExceptionRecord->NumberParameters = 0;

    switch (TrapFrame->Cause) {
    case CAUSE_LOAD_PAGE_FAULT:
        return KiMemoryManagementFault(TrapFrame, ExceptionRecord, KI_FAULT_READ);

    case CAUSE_STORE_PAGE_FAULT:
        return KiMemoryManagementFault(TrapFrame, ExceptionRecord, KI_FAULT_WRITE);

    case CAUSE_FETCH_PAGE_FAULT:
        return KiMemoryManagementFault(TrapFrame, ExceptionRecord, KI_FAULT_EXECUTE);

    case CAUSE_BREAKPOINT:
        KiBreakpointException(TrapFrame, ExceptionRecord);
        return TRUE;

    case CAUSE_FETCH_MISALIGNED:
    case CAUSE_LOAD_MISALIGNED:
    case CAUSE_STORE_MISALIGNED:
        ExceptionRecord->ExceptionCode = STATUS_DATATYPE_MISALIGNMENT;
        break;

    case CAUSE_FETCH_ACCESS:
        ExceptionRecord->ExceptionCode = INSTRUCTION_BUS_ERROR | 0xdfff0000;
        break;

    case CAUSE_LOAD_ACCESS:
    case CAUSE_STORE_ACCESS:
        ExceptionRecord->ExceptionCode = DATA_BUS_ERROR | 0xdfff0000;
        break;

    case CAUSE_ILLEGAL_INSTRUCTION:
    default:
        ExceptionRecord->ExceptionCode = STATUS_ILLEGAL_INSTRUCTION;
        if ((TrapFrame->Cause == CAUSE_ILLEGAL_INSTRUCTION) &&
            (TrapFrame->PreviousMode != KernelMode) &&
            (KiReadInstruction(TrapFrame, TrapFrame->Pc, &Instruction) != FALSE) &&
            ((Instruction & OPCODE_MASK) == OPCODE_SYSTEM)) {
            ExceptionRecord->ExceptionCode = STATUS_PRIVILEGED_INSTRUCTION;
        }

        return TRUE;
    }

    ExceptionRecord->NumberParameters = 2;
    ExceptionRecord->ExceptionInformation[0] =
        ((TrapFrame->Cause == CAUSE_STORE_MISALIGNED) ||
         (TrapFrame->Cause == CAUSE_STORE_ACCESS)) ? KI_FAULT_WRITE : KI_FAULT_READ;

    ExceptionRecord->ExceptionInformation[1] = TrapFrame->FaultAddress;
    return TRUE;
}


VOID
KiKernelStackOverflow (
    IN PKTRAP_FRAME TrapFrame
    )

/*++

Routine Description:

    This function is called on the panic stack for a trap in kernel mode whose
    frame does not fit on the kernel stack: the stack is used up, or the stack
    pointer is not one. It stops the system.

Arguments:

    TrapFrame - Supplies a pointer to the trap frame.

Return Value:

    None: it does not return.

--*/

{
    KeBugCheckEx(PANIC_STACK_SWITCH,
                 (ULONG_PTR)TrapFrame,
                 TrapFrame->Sp,
                 TrapFrame->Pc,
                 TrapFrame->FaultAddress);
}


EXCEPTION_DISPOSITION
KiSystemServiceHandler (
    IN PEXCEPTION_RECORD ExceptionRecord,
    IN PVOID EstablisherFrame,
    IN OUT PCONTEXT ContextRecord,
    IN OUT PDISPATCHER_CONTEXT DispatcherContext
    )

/*++

Routine Description:

    This function is the exception handler of the system service dispatcher
    (ke\riscv64\trap.s, KiSystemService).

    If an exception occurs while the dispatcher captures the arguments passed
    in memory, the service completes with the status of the exception: an
    unwind is made to KiSystemServiceExit. An exception that a service raised
    and did not handle crashes the system if the service was called from
    user mode; from kernel mode the search continues.

    During an unwind through the dispatcher, the previous mode and the trap
    frame address of the thread are restored from the trap frame of the
    service, which is the trap frame of the thread, if the previous mode was
    kernel mode. An unwind into user mode crashes the system.

Arguments:

    ExceptionRecord - Supplies a pointer to an exception record.

    EstablisherFrame - Supplies the frame pointer of the dispatcher.

    ContextRecord - Supplies a pointer to a context record.

    DispatcherContext - Supplies a pointer to the dispatcher context record.

Return Value:

    ExceptionContinueSearch, if the system is not crashed and no unwind is
    made.

--*/

{

    PKTHREAD Thread;
    PKTRAP_FRAME TrapFrame;

    UNREFERENCED_PARAMETER(ContextRecord);
    UNREFERENCED_PARAMETER(DispatcherContext);

    Thread = KeGetCurrentThread();
    if (IS_DISPATCHING(ExceptionRecord->ExceptionFlags)) {
        if ((((ULONG_PTR)ExceptionRecord->ExceptionAddress >= (ULONG_PTR)KiSystemServiceStartAddress) &&
             ((ULONG_PTR)ExceptionRecord->ExceptionAddress < (ULONG_PTR)KiSystemServiceEndAddress)) ||
            ((ULONG_PTR)ExceptionRecord->ExceptionAddress == (ULONG_PTR)KiSystemServiceGdiTebAccess)) {
            RtlUnwind(EstablisherFrame,
                      (PVOID)(ULONG_PTR)KiSystemServiceExit,
                      NULL,
                      (PVOID)(LONG_PTR)ExceptionRecord->ExceptionCode);
        }

        if (Thread->PreviousMode != KernelMode) {
            KeBugCheck(SYSTEM_SERVICE_EXCEPTION);
        }

        return ExceptionContinueSearch;
    }

    if (IS_TARGET_UNWIND(ExceptionRecord->ExceptionFlags)) {
        return ExceptionContinueSearch;
    }

    if (Thread->PreviousMode != KernelMode) {
        KeBugCheck(SYSTEM_UNWIND_PREVIOUS_USER);
    }

    TrapFrame = Thread->TrapFrame;
    Thread->PreviousMode = (KPROCESSOR_MODE)TrapFrame->PreviousMode;
    Thread->TrapFrame = (PKTRAP_FRAME)TrapFrame->u.TrapFrame;
    return ExceptionContinueSearch;
}


BOOLEAN
KeInvalidAccessAllowed (
    IN PVOID TrapInformation OPTIONAL
    )

/*++

Routine Description:

    This function determines whether an access fault is the one the pop of a
    sequenced singly linked list may take, reading the successor of an entry
    another processor popped and freed meanwhile (rtl\riscv64\slist.s): memory
    management then fails the access, and the fault handler resumes the pop.

Arguments:

    TrapInformation - Supplies the trap frame of the fault, if any.

Return Value:

    TRUE if the fault is that one.

--*/

{

    PKTRAP_FRAME TrapFrame = (PKTRAP_FRAME)TrapInformation;

    if ((TrapFrame == NULL) || (TrapFrame->PreviousMode != KernelMode)) {
        return FALSE;
    }

    return (BOOLEAN)(TrapFrame->Pc == (ULONG64)ExpInterlockedPopEntrySListFault);
}
