/*++

Module Name:

    trapc.c

Abstract:

    The C handlers of the ARM64 trap entry (ke\arm64\trap.asm,
    KiTrapDispatch): every synchronous exception but a system service comes
    to KiSynchronousException with the exception syndrome (ESR_EL1) in the
    fault status of the trap frame and the fault address (FAR_EL1) beside
    it. A fault of memory management is offered to memory management; every
    other exception, and a fault memory management cannot resolve, is
    described in an exception record for KiExceptionDispatch. Also the
    exception handler of the system service dispatcher.

    The processor walks the page tables of memory management itself, so
    there is no translation buffer miss to serve here (the 32-bit port's
    KiFillTb): what faults is an entry that is not valid, a write to a page
    that is not dirty yet, a reference to a page whose access flag was
    cleared, or a real violation, and MmAccessFault tells them apart.

Environment:

    Kernel mode only.

--*/

#include "ki.h"
#include <stdio.h>

BOOLEAN KiTraceBootAbort;

//
// The exception syndrome: the class of the exception, and for an abort the
// fault status code, the write bit and the cache maintenance bit.
//

#define ESR_CLASS(Esr)                  (((Esr) >> 26) & 0x3f)
#define ESR_BRK_COMMENT(Esr)            ((Esr) & 0xffff)

#define EC_UNKNOWN                      0x00
#define EC_SIMD_ACCESS                  0x07
#define EC_ILLEGAL_STATE                0x0e
#define EC_SYSTEM_REGISTER              0x18
#define EC_INSTRUCTION_ABORT_LOWER      0x20
#define EC_INSTRUCTION_ABORT            0x21
#define EC_PC_ALIGNMENT                 0x22
#define EC_DATA_ABORT_LOWER             0x24
#define EC_DATA_ABORT                   0x25
#define EC_SP_ALIGNMENT                 0x26
#define EC_FLOATING_POINT               0x2c
#define EC_BREAKPOINT_LOWER             0x30
#define EC_BREAKPOINT                   0x31
#define EC_STEP_LOWER                   0x32
#define EC_STEP                         0x33
#define EC_WATCHPOINT_LOWER             0x34
#define EC_WATCHPOINT                   0x35
#define EC_BRK                          0x3c

#define ESR_ABORT_WRITE                 (1 << 6)
#define ESR_ABORT_CACHE_MAINTENANCE     (1 << 8)
#define ESR_ABORT_STATUS(Esr)           ((Esr) & 0x3f)

#define FSC_TRANSLATION_FIRST           0x04
#define FSC_PERMISSION_LAST             0x0f
#define FSC_EXTERNAL_ABORT              0x10
#define FSC_ALIGNMENT                   0x21

//
// The floating point exception syndrome: the valid bit and the trapped
// exceptions.
//

#define ESR_FP_VALID                    (1 << 23)
#define ESR_FP_INVALID                  (1 << 0)
#define ESR_FP_DIVIDE_BY_ZERO           (1 << 1)
#define ESR_FP_OVERFLOW                 (1 << 2)
#define ESR_FP_UNDERFLOW                (1 << 3)
#define ESR_FP_INEXACT                  (1 << 4)

//
// The fault status memory management is given (miarm64.h,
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
// (rtl\arm64\slist.asm).
//

VOID ExpInterlockedPopEntrySListFault (VOID);
VOID ExpInterlockedPopEntrySListResume (VOID);

//
// The bounds of the argument capture of the system service dispatcher, and
// its exit (ke\arm64\trap.asm).
//

VOID KiSystemServiceStartAddress (VOID);
VOID KiSystemServiceEndAddress (VOID);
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

    This function calls memory management to resolve a translation, access
    flag or permission fault. If memory management cannot resolve it, the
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
    // (rtl\arm64\slist.asm).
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
KiAbortException (
    IN PKTRAP_FRAME TrapFrame,
    IN PEXCEPTION_RECORD ExceptionRecord,
    IN BOOLEAN Instruction
    )

/*++

Routine Description:

    This function handles an abort: a fault of memory management, a
    misaligned reference, or an external abort (a bus error).

Arguments:

    TrapFrame - Supplies a pointer to the trap frame.

    ExceptionRecord - Supplies a pointer to the exception record to fill.

    Instruction - Supplies whether the abort is of the fetch of an
        instruction.

Return Value:

    FALSE if the abort was resolved, TRUE if the exception is to be
    dispatched.

--*/

{

    ULONG Esr = TrapFrame->FaultStatus;
    ULONG Fsc = ESR_ABORT_STATUS(Esr);
    ULONG_PTR FaultStatus;

    // Capture the first abort during Pi 5 phase zero before the fault
    // handler needs the very memory manager being initialized.
    if (KiTraceBootAbort) {
        CHAR Text[128];

        KiTraceBootAbort = FALSE;
        sprintf(Text, "Pi 5 MM: abort ESR=%08lx PC=%p FAR=%p KiAbort=%p\n",
                Esr, (PVOID)TrapFrame->Pc, (PVOID)TrapFrame->FaultAddress,
                (PVOID)KiAbortException);
        HalDisplayString((PUCHAR)Text);
    }

    //
    // A cache maintenance operation faults as a write, but it reads: memory
    // management resolves its fault as a read.
    //

    if (Instruction != FALSE) {
        FaultStatus = KI_FAULT_EXECUTE;

    } else if ((Esr & (ESR_ABORT_WRITE | ESR_ABORT_CACHE_MAINTENANCE)) == ESR_ABORT_WRITE) {
        FaultStatus = KI_FAULT_WRITE;

    } else {
        FaultStatus = KI_FAULT_READ;
    }

    if ((Fsc >= FSC_TRANSLATION_FIRST) && (Fsc <= FSC_PERMISSION_LAST)) {
        return KiMemoryManagementFault(TrapFrame, ExceptionRecord, FaultStatus);
    }

    if (Fsc == FSC_ALIGNMENT) {
        ExceptionRecord->ExceptionCode = STATUS_DATATYPE_MISALIGNMENT;

    } else if (Fsc == FSC_EXTERNAL_ABORT) {
        ExceptionRecord->ExceptionCode =
            ((Instruction != FALSE) ? INSTRUCTION_BUS_ERROR : DATA_BUS_ERROR) | 0xdfff0000;

    } else {
        ExceptionRecord->ExceptionCode = STATUS_ACCESS_VIOLATION;
    }

    ExceptionRecord->NumberParameters = 2;
    ExceptionRecord->ExceptionInformation[0] = FaultStatus & KI_FAULT_WRITE;
    ExceptionRecord->ExceptionInformation[1] = TrapFrame->FaultAddress;
    return TRUE;
}


BOOLEAN
KiSynchronousException (
    IN PKTRAP_FRAME TrapFrame,
    OUT PEXCEPTION_RECORD ExceptionRecord
    )

/*++

Routine Description:

    This function handles a synchronous exception that is not a system
    service, by its class.

    The break instruction carries the reason in its immediate: a
    breakpoint, a debug service with its code in x16, an assertion, a fast
    fail, an integer divide by zero (the instructions Microsoft C for ARM64
    and the debug service stubs use). The code of a breakpoint is in the
    first parameter of its exception, as the MIPS break code is.

Arguments:

    TrapFrame - Supplies a pointer to the trap frame.

    ExceptionRecord - Supplies a pointer to the exception record to fill.

Return Value:

    FALSE if the exception was resolved and the trapped code resumes, TRUE
    if the exception described in the record is to be dispatched.

--*/

{

    ULONG Esr = TrapFrame->FaultStatus;

    ExceptionRecord->ExceptionFlags = 0;
    ExceptionRecord->ExceptionRecord = NULL;
    ExceptionRecord->ExceptionAddress = (PVOID)TrapFrame->Pc;
    ExceptionRecord->NumberParameters = 0;

    switch (ESR_CLASS(Esr)) {
    case EC_DATA_ABORT_LOWER:
    case EC_DATA_ABORT:
        return KiAbortException(TrapFrame, ExceptionRecord, FALSE);

    case EC_INSTRUCTION_ABORT_LOWER:
    case EC_INSTRUCTION_ABORT:
        return KiAbortException(TrapFrame, ExceptionRecord, TRUE);

    case EC_BRK:
        switch (ESR_BRK_COMMENT(Esr)) {
        case ARM64_BREAKPOINT:
            ExceptionRecord->ExceptionCode = STATUS_BREAKPOINT;
            ExceptionRecord->NumberParameters = 1;
            ExceptionRecord->ExceptionInformation[0] = KERNEL_BREAKPOINT;
            break;

        case ARM64_DEBUG_SERVICE:

            //
            // The service in x16, and the return address of its caller: a
            // stop for a breakpoint no debugger takes then names who called.
            //

            ExceptionRecord->ExceptionCode = STATUS_BREAKPOINT;
            ExceptionRecord->NumberParameters = 2;
            ExceptionRecord->ExceptionInformation[0] = TrapFrame->X16;
            ExceptionRecord->ExceptionInformation[1] = TrapFrame->Lr;
            break;

        case ARM64_ASSERT:
            ExceptionRecord->ExceptionCode = STATUS_ASSERTION_FAILURE;
            break;

        case ARM64_DIVIDE_BY_0:
            ExceptionRecord->ExceptionCode = STATUS_INTEGER_DIVIDE_BY_ZERO;
            break;

        case ARM64_FASTFAIL:
            if (TrapFrame->PreviousMode == KernelMode) {
                KeBugCheckEx(KERNEL_SECURITY_CHECK_FAILURE,
                             TrapFrame->X0,
                             (ULONG_PTR)TrapFrame,
                             TrapFrame->Pc,
                             0);
            }

            ExceptionRecord->ExceptionCode = STATUS_STACK_BUFFER_OVERRUN;
            ExceptionRecord->ExceptionFlags = EXCEPTION_NONCONTINUABLE;
            ExceptionRecord->NumberParameters = 1;
            ExceptionRecord->ExceptionInformation[0] = TrapFrame->X0;
            break;

        default:
            ExceptionRecord->ExceptionCode = STATUS_ILLEGAL_INSTRUCTION;
            break;
        }

        return TRUE;

    case EC_PC_ALIGNMENT:
    case EC_SP_ALIGNMENT:
        ExceptionRecord->ExceptionCode = STATUS_DATATYPE_MISALIGNMENT;
        return TRUE;

    case EC_FLOATING_POINT:
        if ((Esr & ESR_FP_VALID) == 0) {
            ExceptionRecord->ExceptionCode = STATUS_FLOAT_INVALID_OPERATION;

        } else if ((Esr & ESR_FP_INVALID) != 0) {
            ExceptionRecord->ExceptionCode = STATUS_FLOAT_INVALID_OPERATION;

        } else if ((Esr & ESR_FP_DIVIDE_BY_ZERO) != 0) {
            ExceptionRecord->ExceptionCode = STATUS_FLOAT_DIVIDE_BY_ZERO;

        } else if ((Esr & ESR_FP_OVERFLOW) != 0) {
            ExceptionRecord->ExceptionCode = STATUS_FLOAT_OVERFLOW;

        } else if ((Esr & ESR_FP_UNDERFLOW) != 0) {
            ExceptionRecord->ExceptionCode = STATUS_FLOAT_UNDERFLOW;

        } else if ((Esr & ESR_FP_INEXACT) != 0) {
            ExceptionRecord->ExceptionCode = STATUS_FLOAT_INEXACT_RESULT;

        } else {
            ExceptionRecord->ExceptionCode = STATUS_FLOAT_INVALID_OPERATION;
        }

        return TRUE;

    case EC_BREAKPOINT_LOWER:
    case EC_BREAKPOINT:
    case EC_STEP_LOWER:
    case EC_STEP:
    case EC_WATCHPOINT_LOWER:
    case EC_WATCHPOINT:

        //
        // A hardware breakpoint, a single step or a watchpoint: the single
        // step exception of the other ports. The step bit of the saved
        // status is cleared so that the step is taken once.
        //

        TrapFrame->Cpsr &= ~PSR_SS_BIT;
        ExceptionRecord->ExceptionCode = STATUS_SINGLE_STEP;
        return TRUE;

    case EC_SYSTEM_REGISTER:
        ExceptionRecord->ExceptionCode = STATUS_PRIVILEGED_INSTRUCTION;
        return TRUE;

    case EC_UNKNOWN:
    case EC_SIMD_ACCESS:
    case EC_ILLEGAL_STATE:
    default:
        ExceptionRecord->ExceptionCode = STATUS_ILLEGAL_INSTRUCTION;
        return TRUE;
    }
}


VOID
KiUnexpectedException (
    IN PKTRAP_FRAME TrapFrame,
    IN ULONG Vector
    )

/*++

Routine Description:

    This function is called for an exception the kernel does not take: one
    from a vector that is not used (an exception at level 1 on the stack
    pointer of level 0, a fast interrupt, a system error, an exception of a
    32-bit state the kernel did not start), or a system service instruction
    in kernel mode. It stops the system.

Arguments:

    TrapFrame - Supplies a pointer to the trap frame.

    Vector - Supplies the number of the vector, 0 to 15, or 16 for a system
        service instruction in kernel mode.

Return Value:

    None: it does not return.

--*/

{

    KeBugCheckEx(TRAP_CAUSE_UNKNOWN,
                 Vector,
                 TrapFrame->FaultStatus,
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
    (ke\arm64\trap.asm, KiSystemService).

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
        if (((ULONG_PTR)ExceptionRecord->ExceptionAddress >= (ULONG_PTR)KiSystemServiceStartAddress) &&
            ((ULONG_PTR)ExceptionRecord->ExceptionAddress < (ULONG_PTR)KiSystemServiceEndAddress)) {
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
    another processor popped and freed meanwhile (rtl\arm64\slist.asm): memory
    management then fails the access, and the abort handler resumes the pop.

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
