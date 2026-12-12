/*++

Module Name:

    main.c

Abstract:

    The entry of the ARC firmware in C for ARM64 (arm\main.c): the exception
    report, the release of the secondary processors and cmain.

--*/

#include "fwp.h"
#include "fwstring.h"

VOID
FwSystemBlockInitialize (
    VOID
    );

VOID
FwEnableAsynchronousAborts (
    VOID
    );

//
// The device tree the GPU firmware passed (physical), for what the firmware
// may read from it; zero if there was none.
//

ULONG_PTR FwDeviceTree;

VOID
FwExceptionReport (
    IN ULONG Vector,
    IN ULONG64 ReturnAddress,
    IN ULONG64 Psr,
    IN ULONG64 Syndrome,
    IN ULONG64 FaultAddress
    )

/*++

Routine Description:

    This routine displays an exception the firmware does not handle, taken
    through its vectors (FwExceptionVectors), and stops the processor.

Arguments:

    Vector - The number of the vector (0 to 15, as the vector table has them).

    ReturnAddress - The exception link register.

    Psr - The program status of the code that took it.

    Syndrome - The exception syndrome register.

    FaultAddress - The fault address register.

--*/

{
    static PCHAR Names[] = {"synchronous", "interrupt", "fast interrupt", "SError"};
    static BOOLEAN Reported;

    if (!Reported) {
        Reported = TRUE;
        FwPrint("\r\nFirmware exception: %s (vector %ld), elr %08lx%08lx, spsr %08lx, esr %08lx, far %08lx%08lx\r\n",
                Names[Vector & 3], Vector,
                (ULONG)(ReturnAddress >> 32), (ULONG)ReturnAddress, (ULONG)Psr, (ULONG)Syndrome,
                (ULONG)(FaultAddress >> 32), (ULONG)FaultAddress);
    }

    for (;;) {
        __wfi();
    }
}

volatile ULONG FwProcessorsReleased;

VOID
FwStartProcessors (
    VOID
    )

/*++

Routine Description:

    This routine releases the secondary processors into the firmware, once the
    translation tables and the restart blocks are built: each waits in the
    stub of the GPU firmware (QEMU's the same) for an address in its
    doubleword of the spin table, and enters the firmware's reset entry.

--*/

{
    ULONG Number;

    FwProcessorsReleased = TRUE;
    __dsb(_ARM64_BARRIER_SY);
    for (Number = 1; Number < ARC_PROCESSORS; Number += 1) {
        FW_SPIN_TABLE(Number) = (ULONG64)(ULONG_PTR)FwStart;
    }

    __dsb(_ARM64_BARRIER_SY);
    __sev();
}

VOID
FwSecondaryStartup (
    IN ULONG Number
    )

/*++

Routine Description:

    This routine is entered from the reset stub on a secondary processor, on
    its own stack with the MMU off: it takes the firmware's vectors, turns on
    the MMU and waits for its start in the firmware (FwProcessorSystemBoot).

Arguments:

    Number - Supplies the number of the processor.

--*/

{
    _WriteStatusReg(ARM64_VBAR_EL1, (ULONG64)(ULONG_PTR)FwExceptionVectors);
    __isb(_ARM64_BARRIER_SY);
    while (FwProcessorsReleased == FALSE) {
        __wfe();
    }

    FwMmuInitializeProcessor();
    FwProcessorSystemBoot(Number);
}

VOID
cmain (
    IN ULONG_PTR DeviceTree
    )
{
    FwDeviceTree = DeviceTree;
    _WriteStatusReg(ARM64_VBAR_EL1, (ULONG64)(ULONG_PTR)FwExceptionVectors);
    __isb(_ARM64_BARRIER_SY);
    FwSocInitialize();
    FwMmuInitialize();
    FwSystemBlockInitialize();
    FwStartProcessors();
    SerialBootSetup(SERIAL_PORT0_BASE);
    SerialOutput = TRUE;
    DisplayOutput = DisplayBootInitialize() == ESUCCESS;
    FwPrint("\r\n%s\r\n", FW_TITLE_MSG);
    FwEnableAsynchronousAborts();
    FwBootSystem();
}
