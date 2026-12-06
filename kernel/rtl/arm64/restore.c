/*++

Module Name:

    restore.c

Abstract:

    RtlRestoreContext of ARM64: the end of an unwind, which continues
    execution at the target with the context the unwind arrived at (the
    part of rtl\amd64\capture.asm that is not the loading of registers,
    which capture.asm does here).

--*/

#include "ntrtlp.h"

VOID
RtlpRestoreContext (
    IN PCONTEXT ContextRecord
    );

//
// Define the routine an unwind with the status of a frame consolidation
// names as its first parameter: it is called with the exception record and
// returns the address at which execution continues.
//

//
// Define the jump buffer of the C run-time (_JUMP_BUFFER of its setjmp.h):
// the frame of the set jump, the registers a function preserves, the floating
// point control.
//

typedef struct _RTL_JUMP_BUFFER {
    ULONG64 Frame;
    ULONG64 Reserved;
    ULONG64 X19;
    ULONG64 X20;
    ULONG64 X21;
    ULONG64 X22;
    ULONG64 X23;
    ULONG64 X24;
    ULONG64 X25;
    ULONG64 X26;
    ULONG64 X27;
    ULONG64 X28;
    ULONG64 Fp;
    ULONG64 Lr;
    ULONG64 Sp;
    ULONG Fpcr;
    ULONG Fpsr;
    double D[8];
} RTL_JUMP_BUFFER, *PRTL_JUMP_BUFFER;

typedef
ULONG64
(*PFRAME_CONSOLIDATION_ROUTINE) (
    IN PEXCEPTION_RECORD ExceptionRecord
    );

VOID
RtlRestoreContext (
    IN PCONTEXT ContextRecord,
    IN PEXCEPTION_RECORD ExceptionRecord OPTIONAL
    )

/*++

Routine Description:

    This function restores the context of the caller to the specified
    context.

    If an exception record is specified and the exception status is
    STATUS_UNWIND_CONSOLIDATE, then the frame consolidation routine that the
    exception record names is called, and execution continues where it
    returns.

    N.B. There is no return from this routine.

Arguments:

    ContextRecord - Supplies the address of a context record.

    ExceptionRecord - Supplies an optional pointer to an exception record.

Return Value:

    None.

--*/

{

    PFRAME_CONSOLIDATION_ROUTINE Consolidate;
    PRTL_JUMP_BUFFER JumpBuffer;
    ULONG Index;

    //
    // A long jump (longjmp of the C run-time, which unwinds to the frame of
    // its set jump with this status): the registers a function preserves, the
    // stack pointer and the address to continue at are those of the jump
    // buffer. The return value is in the context already (RtlUnwindEx).
    //

    if (ARGUMENT_PRESENT(ExceptionRecord) &&
        (ExceptionRecord->ExceptionCode == STATUS_LONGJUMP) &&
        (ExceptionRecord->NumberParameters == 1)) {

        JumpBuffer = (PRTL_JUMP_BUFFER)ExceptionRecord->ExceptionInformation[0];
        RtlCopyMemory(&ContextRecord->X19, &JumpBuffer->X19, 10 * sizeof(ULONG64));
        ContextRecord->Fp = JumpBuffer->Fp;
        ContextRecord->Lr = JumpBuffer->Lr;
        ContextRecord->Sp = JumpBuffer->Sp;
        ContextRecord->Pc = JumpBuffer->Lr;
        ContextRecord->Fpcr = JumpBuffer->Fpcr;
        for (Index = 0; Index < 8; Index += 1) {
            ContextRecord->V[8 + Index].D[0] = JumpBuffer->D[Index];
        }
    }


    if (ARGUMENT_PRESENT(ExceptionRecord) &&
        (ExceptionRecord->ExceptionCode == STATUS_UNWIND_CONSOLIDATE) &&
        (ExceptionRecord->NumberParameters >= 1)) {

        Consolidate =
            (PFRAME_CONSOLIDATION_ROUTINE)ExceptionRecord->ExceptionInformation[0];

        ContextRecord->Pc = (Consolidate)(ExceptionRecord);
    }

    RtlpRestoreContext(ContextRecord);
}
