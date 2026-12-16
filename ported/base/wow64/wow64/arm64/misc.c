/*++

Module Name:

    misc.c

Abstract:

    The machine dependent functions of wow64.dll for ARM64 (PiXPSP1), as
    ia64\misc.c has them for the Itanium. The x86 processor is a program
    here (wow64cpu.dll), so a 32-bit thread has no machine state of its own:
    its 64-bit context is the one BaseInitializeContext of the ARM64
    kernel32 makes for a native thread, with the 32-bit values in the
    registers that ThunkStartupContext64TO32 (init.c) reads them from.

--*/

#define _WOW64DLLAPI_
#include <nt.h>
#include <ntrtl.h>
#include <nturtl.h>
#include <minmax.h>
#include "nt32.h"
#include "wow64p.h"
#include "wow64cpu.h"

ASSERTNAME;

VOID
Wow64NotifyDebuggerHelper(
    IN PEXCEPTION_RECORD ExceptionRecord,
    IN BOOLEAN FirstChance
    )

/*++

Routine Description:

    This is RtlRaiseException with the FirstChance parameter of the raise
    exception service given by the caller: the context raised is that of
    the caller of this function.

Arguments:

    ExceptionRecord - Supplies the 64-bit exception record to be raised.

    FirstChance - Supplies TRUE for a first chance exception.

Return Value:

    None - does not return through the normal path.

--*/

{
    CONTEXT ContextRecord;
    ULONG64 ControlPc;
    ULONG64 EstablisherFrame;
    PRUNTIME_FUNCTION FunctionEntry;
    PVOID HandlerData;
    ULONG64 ImageBase;

    RtlCaptureContext(&ContextRecord);
    ControlPc = ContextRecord.Pc;
    FunctionEntry = RtlLookupFunctionEntry(ControlPc, &ImageBase, NULL);
    if (FunctionEntry != NULL) {
        RtlVirtualUnwind(UNW_FLAG_NHANDLER,
                         ImageBase,
                         ControlPc,
                         FunctionEntry,
                         &ContextRecord,
                         &HandlerData,
                         &EstablisherFrame,
                         NULL);
    }

    if (ExceptionRecord->ExceptionAddress == NULL) {
        ExceptionRecord->ExceptionAddress = (PVOID)ContextRecord.Pc;
    }

    NtRaiseException(ExceptionRecord, &ContextRecord, FirstChance);
    WOWASSERT(FALSE);
}

VOID
ThunkContext32TO64(
    IN PCONTEXT32 Context32,
    OUT PCONTEXT Context64,
    IN ULONGLONG StackBase
    )

/*++

Routine Description:

    This function makes the 64-bit context of a thread 32-bit code creates
    (NtCreateThread): no more than the new thread's start in wow64.dll
    needs. The thread never runs this context: the loader hands it to
    Wow64LdrpInitialize, which makes the 32-bit context of it again
    (ThunkStartupContext64TO32) and starts the simulation.

Arguments:

    Context32 - Supplies the 32-bit context.

    Context64 - Receives the 64-bit context.

    StackBase - Supplies the base of the new thread's 64-bit stack.

Return Value:

    None.

--*/

{
    RtlZeroMemory((PVOID)Context64, sizeof(CONTEXT));
    Context64->ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
    Context64->Sp = StackBase & ~(ULONG64)15;
    Context64->Pc = (ULONG64)Context32->Eip;        // the 32-bit start routine
    Context64->X0 = (ULONG64)Context32->Eax;        // InitialPc
    Context64->X1 = (ULONG64)Context32->Ebx;        // Parameter
}

NTSTATUS
Wow64pSkipContextBreakPoint(
    IN PEXCEPTION_RECORD ExceptionRecord,
    IN OUT PCONTEXT Context
    )

/*++

Routine Description:

    This function moves the context past a hard coded breakpoint: one
    instruction of four bytes.

Arguments:

    ExceptionRecord - Supplies the exception record of the breakpoint.

    Context - Supplies the context to change.

Return Value:

    STATUS_SUCCESS.

--*/

{
    UNREFERENCED_PARAMETER(ExceptionRecord);

    Context->Pc += 4;
    return STATUS_SUCCESS;
}
