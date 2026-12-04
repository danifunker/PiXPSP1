/*++

Module Name:

    stubs.c

Abstract:

    The routines of the kernel that code of the loader calls and the loader
    has its own small version of (as ia64\stubs.c).

--*/

#include "bootarm64.h"
#include "stdio.h"
#include "stdarg.h"

VOID
KeBugCheck (
    IN ULONG BugCheckCode
    )

/*++

Routine Description:

    Reports a fatal error of code shared with the kernel and stops.

--*/

{
    BlPrint(TEXT("\n*** BugCheck (%lx) ***\n\n"), BugCheckCode);
    while (TRUE) {
    }
}

VOID
RtlAssert (
    IN PVOID FailedAssertion,
    IN PVOID FileName,
    IN ULONG LineNumber,
    IN PCHAR Message OPTIONAL
    )

/*++

Routine Description:

    Reports a failed assertion and stops.

--*/

{
    UNREFERENCED_PARAMETER(Message);

    BlPrint(TEXT("\n*** Assertion failed %S in %S line %d\n"),
            FailedAssertion,
            FileName,
            LineNumber);
    while (TRUE) {
    }
}

VOID
KeFlushWriteBuffer (
    VOID
    )

/*++

Routine Description:

    Completes the writes the processor still holds (the loader's display
    code calls it after writing to the registers of a display adapter).

--*/

{
    MemoryBarrier();
}

//
// There is no boot debugger on ARM64 yet (base\boot\bd: GAPS.md). The EFI
// library asks whether one is running before it touches the serial port.
//

LOGICAL BdDebuggerEnabled = FALSE;
