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

    if (ARGUMENT_PRESENT(ExceptionRecord) &&
        (ExceptionRecord->ExceptionCode == STATUS_UNWIND_CONSOLIDATE) &&
        (ExceptionRecord->NumberParameters >= 1)) {

        Consolidate =
            (PFRAME_CONSOLIDATION_ROUTINE)ExceptionRecord->ExceptionInformation[0];

        ContextRecord->Pc = (Consolidate)(ExceptionRecord);
    }

    RtlpRestoreContext(ContextRecord);
}
