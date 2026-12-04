/*++

Module Name:

    raisests.c

Abstract:

    This module implements routines to raise a general exception and to
    raise an exception with a specified status value, for the ARM64 kernel.

    The other RISC ports (ex\alpha\raisests.c, the 32-bit port's
    ex\arm\raisests.c) unwind out of the caller and dispatch the exception
    themselves here. The run-time library of ARM64 has the same in
    RtlRaiseException and RtlRaiseStatus (rtl\arm64\raise.c, after AMD64's),
    and these are calls of them, as on AMD64.

Environment:

    Kernel mode only.

--*/

#include "exp.h"

#if defined(ALLOC_PRAGMA)
#pragma alloc_text(PAGE, ExRaiseException)
#pragma alloc_text(PAGE, ExRaiseStatus)
#endif


VOID
ExRaiseException (
    IN PEXCEPTION_RECORD ExceptionRecord
    )

/*++

Routine Description:

    This function raises a software exception by building a context record
    and calling the exception dispatcher directly.

Arguments:

    ExceptionRecord - Supplies a pointer to an exception record.

Return Value:

    None.

--*/

{

    PAGED_CODE();

    RtlRaiseException(ExceptionRecord);
}


VOID
ExRaiseStatus (
    IN NTSTATUS ExceptionCode
    )

/*++

Routine Description:

    This function raises an exception with the specified status value. The
    exception is marked as noncontinuable with no parameters. There is no
    return from this function.

Arguments:

    ExceptionCode - Supplies the status value to be used as the exception
        code for the exception that is to be raised.

Return Value:

    None.

--*/

{

    PAGED_CODE();

    RtlRaiseStatus(ExceptionCode);
}
