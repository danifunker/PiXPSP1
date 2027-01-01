/*++

Module Name:

    restore.c

Abstract:

    RtlRestoreContext of RISC-V 64: the end of an unwind, which continues
    execution at the target with the context the unwind arrived at (the
    part of rtl\amd64\capture.asm that is not the loading of registers,
    which capture.s does here).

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
    ULONG64 Ra;
    ULONG64 Sp;
    ULONG64 Fp;
    ULONG64 S1;
    ULONG64 S2[10];
    ULONG64 Fs0[2];
    ULONG64 Fs2[10];
    ULONG64 Fcsr;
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
    CONTEXT LocalContext;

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
        ContextRecord->Ra = JumpBuffer->Ra;
        ContextRecord->Sp = JumpBuffer->Sp;
        ContextRecord->Pc = JumpBuffer->Ra;
        ContextRecord->Fp = JumpBuffer->Fp;
        ContextRecord->S1 = JumpBuffer->S1;
        RtlCopyMemory(&ContextRecord->S2, &JumpBuffer->S2[0], sizeof(JumpBuffer->S2));
        RtlCopyMemory(&ContextRecord->F[8], &JumpBuffer->Fs0[0], sizeof(JumpBuffer->Fs0));
        RtlCopyMemory(&ContextRecord->F[18], &JumpBuffer->Fs2[0], sizeof(JumpBuffer->Fs2));
        ContextRecord->Fcsr = (ULONG)JumpBuffer->Fcsr;
    }

    if (ARGUMENT_PRESENT(ExceptionRecord) &&
        (ExceptionRecord->ExceptionCode == STATUS_UNWIND_CONSOLIDATE) &&
        (ExceptionRecord->NumberParameters >= 1)) {

        Consolidate =
            (PFRAME_CONSOLIDATION_ROUTINE)ExceptionRecord->ExceptionInformation[0];

        ContextRecord->Pc = (Consolidate)(ExceptionRecord);
    }

    //
    // The registers are loaded from a record on this stack (capture.s).
    //

    RtlCopyMemory(&LocalContext, ContextRecord, sizeof(CONTEXT));
    RtlpRestoreContext(&LocalContext);
}
