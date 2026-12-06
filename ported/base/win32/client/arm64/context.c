/*++

Module Name:

    context.c

Abstract:

    This module contains the context management routines for
    Win32 on ARM64: the 32-bit port's (base\win32\client\arm\context.c,
    Alpha's).

--*/

#include "basedll.h"

VOID
BaseInitializeContext (
    OUT PCONTEXT Context,
    IN PVOID Parameter OPTIONAL,
    IN PVOID InitialPc OPTIONAL,
    IN PVOID InitialSp OPTIONAL,
    IN BASE_CONTEXT_TYPE ContextType
    )

/*++

Routine Description:

    This function initializes a context structure so that it can
    be used in a subsequent call to NtCreateThread.

Arguments:

    Context - Supplies a context buffer to be initialized by this routine.

    Parameter - Supplies the thread's parameter.

    InitialPc - Supplies an initial program counter value.

    InitialSp - Supplies an initial stack pointer value.

    NewThread - Supplies a flag that specifies that this is a new
        thread, or a new process.

Return Value:

    None.

--*/

{

    //
    // Initialize the control registers, so that the thread begins at
    // BaseThreadStart (a process at BaseProcessStart, a fiber at
    // BaseFiberStart) with the start address and the parameter as its
    // arguments: user mode at exception level 0, no return address.
    //

    RtlZeroMemory((PVOID)Context, sizeof(CONTEXT));
    Context->Sp = (ULONG64)InitialSp & ~(ULONG64)15;
    Context->Lr = 0;
    Context->Cpsr = 0;
    Context->ContextFlags = CONTEXT_FULL;
    if ( ContextType != BaseContextTypeProcess ) {
        if ( ContextType == BaseContextTypeThread ) {
            Context->Pc = (ULONG64)BaseThreadStart;
        } else {
            Context->Pc = (ULONG64)BaseFiberStart;
        }

        Context->X0 = (ULONG64)InitialPc;
        Context->X1 = (ULONG64)Parameter;
        }
    else {
        Context->Pc = (ULONG64)BaseProcessStart;
        Context->X0 = (ULONG64)InitialPc;
        }
}

VOID
BaseFiberStart(
    VOID
    )

/*++

Routine Description:

    This function is called to start a Win32 fiber. Its purpose
    is to call BaseThreadStart, getting the necessary arguments
    from the fiber context record.

Arguments:

    None.

Return Value:

    None.

--*/

{
    PFIBER Fiber;

    Fiber = GetCurrentFiber();
    BaseThreadStart( (LPTHREAD_START_ROUTINE)Fiber->FiberContext.X0,
                     (LPVOID)Fiber->FiberContext.X1 );
}
