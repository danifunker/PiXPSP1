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
ULONG FwPi5Frame;
ULONG64 FwArcBlock = 0x1000;
// The first 512 KiB belong to trusted firmware on BCM2712.
static DECLSPEC_ALIGN(4096) UCHAR FwPi5SystemPage[4096];

static
VOID
FwLightFlash (
    IN ULONG Count,
    IN ULONG Milliseconds
    );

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
        FwLightFlash(1, 60);
    }
}

//
// The status light (the green light of a Raspberry Pi 4, GPIO 42), for a board
// that shows nothing: the firmware has no other way to say where it is before
// its display works, and none at all without a serial cable.
//
//   on, and stays on       the firmware runs and stopped before its translation
//                          tables were in use (start.asm turns the light on)
//   two short flashes      the translation is on and the processors released:
//                          the display is initialized next
//   five long flashes      the display was not initialized (the firmware goes on,
//                          on the serial port)
//   off                    the display works: what follows is on the screen
//   flickers fast          an exception (FwExceptionReport)
//

#if !defined(ARM64_CNTFRQ_EL0)
#define ARM64_CNTFRQ_EL0 ARM64_SYSREG(3, 3, 14, 0, 0)
#endif

#if !defined(ARM64_CNTVCT_EL0)
#define ARM64_CNTVCT_EL0 ARM64_SYSREG(3, 3, 14, 0, 2)
#endif

#define FW_LIGHT_SET    (*(volatile ULONG *)(ULONG_PTR)0xFE200020)
#define FW_LIGHT_CLEAR  (*(volatile ULONG *)(ULONG_PTR)0xFE20002C)
#define FW_LIGHT_BIT    (1 << (42 - 32))

static
VOID
FwLight (
    IN BOOLEAN On
    )
{
    if (FwBcm2711) {
        if (On) {
            FW_LIGHT_SET = FW_LIGHT_BIT;
        } else {
            FW_LIGHT_CLEAR = FW_LIGHT_BIT;
        }
    }
}

static
VOID
FwLightDelay (
    IN ULONG Milliseconds
    )

/*++

Routine Description:

    Waits by the counter of the processor, which needs nothing of the
    firmware (the exception report uses it).

--*/

{
    ULONG64 Frequency = _ReadStatusReg(ARM64_CNTFRQ_EL0);
    ULONG64 Start = _ReadStatusReg(ARM64_CNTVCT_EL0);

    if (Frequency == 0) {
        Frequency = 54000000;
    }

    while ((_ReadStatusReg(ARM64_CNTVCT_EL0) - Start) < (Frequency / 1000) * Milliseconds) {
    }
}

static
VOID
FwLightFlash (
    IN ULONG Count,
    IN ULONG Milliseconds
    )
{
    if (!FwBcm2711) {
        return;
    }

    while (Count != 0) {
        FwLight(TRUE);
        FwLightDelay(Milliseconds);
        FwLight(FALSE);
        FwLightDelay(Milliseconds);
        Count -= 1;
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
    if (FwBcm2712) {
        FwArcBlock = (ULONG_PTR)FwPi5SystemPage;
    }
    FwSystemBlockInitialize();
    if (!FwBcm2712) {
        // Pi 5 secondary CPUs stay off until the HAL calls PSCI CPU_ON.
        FwStartProcessors();
        FwLight(FALSE);
        FwLightDelay(300);
        FwLightFlash(2, 120);
    }
    SerialBootSetup(SERIAL_PORT0_BASE);
    SerialOutput = TRUE;
    if (FwBcm2712) {
        FwPrint("Pi 5: MMU on, UART10 IBRD=%lu FBRD=%lu, reading display settings from SD\r\n",
                *(volatile ULONG *)(FW_PI5_UART10 + 0x24),
                *(volatile ULONG *)(FW_PI5_UART10 + 0x28));
    } else {
        DisplayOutput = DisplayBootInitialize() == ESUCCESS;
        if (!DisplayOutput) {
            FwLightFlash(5, 600);
        }
    }
    FwPrint("\r\n%s\r\n", FW_TITLE_MSG);
    if (FwBcm2712) {
        FwPrint("Pi 5: BCM2712 MIDR %08lx board %08lx firmware %08lx\r\n",
                FwReadMidr(), MailboxGetBoardRevision(), MailboxGetFirmwareRevision());
    }
    FwEnableAsynchronousAborts();
    FwBootSystem();
}
