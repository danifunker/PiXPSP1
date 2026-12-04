/*++

Module Name:

    psctxarm64.c

Abstract:

    This module implements function to get and set the context of a thread
    (the ARM64 analog of the 32-bit port's ps\arm\psctxarm.c,
    PS\MIPS\PSCTXMIP.C).

    On every entry to the kernel from user mode the volatile user state is
    saved in the trap frame at the base of the kernel stack and the
    nonvolatile state in the exception frame immediately below it
    (ke\arm64\trap.asm), so the user mode context of the current thread is
    located from its initial stack rather than by virtually unwinding to the
    system entry, and it is read and set by the routines that move a context
    between those two frames and a context record (ke\arm64\exceptn.c),
    which know what the trap frame of a system service holds and what it
    does not.

--*/

#include "psp.h"


VOID
PspGetContext (
    IN PKTRAP_FRAME TrapFrame,
    IN PKNONVOLATILE_CONTEXT_POINTERS ContextPointers,
    IN OUT PCONTEXT ContextRecord
    )

/*++

Routine Description:

    This function selectively moves the contents of the specified trap frame
    and the exception frame below it to the specified context record.

Arguments:

    TrapFrame - Supplies a pointer to the trap frame at the base of the
        kernel stack.

    ContextPointers - Not used.

    ContextRecord - Supplies the address of a context record.

Return Value:

    None.

--*/

{

    UNREFERENCED_PARAMETER(ContextPointers);

    KeContextFromKframes(TrapFrame,
                         (PKEXCEPTION_FRAME)TrapFrame - 1,
                         ContextRecord);
}


VOID
PspSetContext (
    IN OUT PKTRAP_FRAME TrapFrame,
    IN PKNONVOLATILE_CONTEXT_POINTERS ContextPointers,
    IN PCONTEXT ContextRecord,
    IN KPROCESSOR_MODE ProcessorMode
    )

/*++

Routine Description:

    This function selectively moves the contents of the specified context
    record to the specified trap frame and the exception frame below it.

Arguments:

    TrapFrame - Supplies a pointer to the trap frame at the base of the
        kernel stack.

    ContextPointers - Not used.

    ContextRecord - Supplies the address of a context record.

    ProcessorMode - Supplies the processor mode to use when sanitizing
        the PSR and FPCR.

Return Value:

    None.

--*/

{

    UNREFERENCED_PARAMETER(ContextPointers);

    KeContextToKframes(TrapFrame,
                       (PKEXCEPTION_FRAME)TrapFrame - 1,
                       ContextRecord,
                       ContextRecord->ContextFlags,
                       ProcessorMode);
}


VOID
PspGetSetContextSpecialApc (
    IN PKAPC Apc,
    IN PKNORMAL_ROUTINE *NormalRoutine,
    IN PVOID *NormalContext,
    IN PVOID *SystemArgument1,
    IN PVOID *SystemArgument2
    )

/*++

Routine Description:

    This function either captures the user mode state of the current thread,
    or sets the user mode state of the current thread. The operation type is
    determined by the value of SystemArgument1. A zero value is used for get
    context, and a nonzero value is used for set context.

Arguments:

    Apc - Supplies a pointer to the APC control object that caused entry
          into this routine.

    NormalRoutine - Supplies a pointer to the normal routine function that
        was specified when the APC was initialized. This parameter is not
        used.

    NormalContext - Supplies a pointer to an arbitrary data structure that
        was specified when the APC was initialized. This parameter is not
        used.

    SystemArgument1, SystemArgument2 - Supplies a set of two pointers to two
        arguments that contain untyped data. These parameters are not used.

Return Value:

    None.

--*/

{

    PGETSETCONTEXT ContextBlock;
    PETHREAD Thread;
    PKTRAP_FRAME TrapFrame;

    UNREFERENCED_PARAMETER(NormalRoutine);
    UNREFERENCED_PARAMETER(NormalContext);
    UNREFERENCED_PARAMETER(SystemArgument1);
    UNREFERENCED_PARAMETER(SystemArgument2);

    //
    // Get the address of the context block and compute the address of the
    // system entry trap frame.
    //

    ContextBlock = CONTAINING_RECORD(Apc, GETSETCONTEXT, Apc);
    Thread = PsGetCurrentThread();
    TrapFrame = (PKTRAP_FRAME)((ULONG_PTR)Thread->Tcb.InitialStack - KTRAP_FRAME_LENGTH);

    //
    // If system argument one is nonzero, then set the context of the current
    // thread. Otherwise, get the context of the current thread.
    //

    if (Apc->SystemArgument1 != 0) {
        PspSetContext(TrapFrame,
                      NULL,
                      &ContextBlock->Context,
                      ContextBlock->Mode);

    } else {
        PspGetContext(TrapFrame,
                      NULL,
                      &ContextBlock->Context);
    }

    KeSetEvent(&ContextBlock->OperationComplete, 0, FALSE);
    return;
}
