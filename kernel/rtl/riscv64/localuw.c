/*++

Module Name:

    localuw.c

Abstract:

    The local unwind of the C compiler for RISC-V 64 (the C run-time's
    misc\amd64\jmpuwind.asm, in C): the code the compiler generates for a
    jump out of a try block with a termination handler calls it.

--*/

#include "ntrtlp.h"

VOID
_local_unwind (
    IN PVOID TargetFrame,
    IN PVOID TargetIp
    )

/*++

Routine Description:

    This function performs a transfer of control to unwind for local unwinds.

Arguments:

    TargetFrame - Supplies the establisher frame pointer of the target of
        the unwind.

    TargetIp - Supplies the target instruction address where control is to
        be transferred to after the unwind operation is complete.

Return Value:

    None.

--*/

{

    CONTEXT ContextRecord;

    RtlUnwindEx(TargetFrame, TargetIp, NULL, 0, &ContextRecord, NULL);
}
