/*++

Module Name:

    halrpi.c

Abstract:

    The Raspberry Pi 4 in the ARM64 HAL.

    The Pi runs the port's own firmware (arcfw\arm64), which has no ACPI
    tables: the loader block then has no ACPI root, and the HAL knows the
    machine by its kind. The system on a chip of the Pi 4, the BCM2711, is
    known by its cores (Cortex-A72); what the tables of another machine tell
    is fixed there:

      - the interrupt controller, a GIC-400 (version 2): the distributor at
        0xFF841000, the processor interface at 0xFF842000;

      - the clock, the virtual timer of the cores: interrupt 27, a level;

      - the serial port, the PL011 at 0xFE201000;

      - four processors, with the affinities 0 to 3;

      - no PCI configuration space the HAL reads, no power interface of the
        firmware (PSCI) and no run-time services: the system is reset by
        the watchdog of the power manager (0xFE100000), and the board has
        no clock that keeps the time.

Environment:

    Kernel mode.

--*/

#include "halp.h"

#define HAL_SYSREG_MIDR_EL1     ARM64_SYSREG(3, 0, 0, 0, 0)
#define HAL_PART_CORTEX_A72     0xD08

#define BCM2711_GIC_DISTRIBUTOR 0xFF841000UI64
#define BCM2711_GIC_INTERFACE   0xFF842000UI64
#define BCM2711_UART0           0xFE201000UI64
#define BCM2711_PM              0xFE100000UI64
#define BCM2711_PROCESSORS      4

//
// The power manager: the reset control and status registers and the
// watchdog. A write needs the password. The status register tells the
// board's firmware which partition to start from; 63 (the bits below)
// means none: the board halts.
//

#define PM_RSTC                 0x1C
#define PM_RSTS                 0x20
#define PM_WDOG                 0x24
#define PM_PASSWORD             0x5A000000
#define PM_RSTC_FULL_RESET      0x00000020
#define PM_RSTS_PARTITION       0x00000555

BOOLEAN HalpRaspberryPi;
static PUCHAR HalpPowerManager;


BOOLEAN
HalpReadBoard (
    VOID
    )

/*++

Routine Description:

    Called when the firmware has no ACPI tables: tells what the tables
    would, if the machine is one this HAL knows without them.

Return Value:

    TRUE if the machine is a Raspberry Pi 4.

--*/

{
    PHYSICAL_ADDRESS Physical;
    ULONG Index;

    if (((_ReadStatusReg(HAL_SYSREG_MIDR_EL1) >> 4) & 0xFFF) != HAL_PART_CORTEX_A72) {
        return FALSE;
    }

    HalpRaspberryPi = TRUE;
    RtlCopyMemory(HalpOemId, "RPI4  ", sizeof(HalpOemId));

    HalpGicDistributorPhysical.QuadPart = BCM2711_GIC_DISTRIBUTOR;
    HalpGicInterfacePhysical.QuadPart = BCM2711_GIC_INTERFACE;
    HalpGicVersion = 2;
    HalpTimerVector = 27;
    HalpTimerLatched = FALSE;
    HalpUartPhysical.QuadPart = BCM2711_UART0;

    HalpProcessorCount = BCM2711_PROCESSORS;
    for (Index = 0; Index < BCM2711_PROCESSORS; Index += 1) {
        HalpProcessorMpidr[Index] = Index;
    }

    Physical.QuadPart = BCM2711_PM;
    HalpPowerManager = HalpMapEarly(Physical, PAGE_SIZE, TRUE);
    return TRUE;
}


VOID
HalpRaspberryPiReset (
    IN BOOLEAN Halt
    )

/*++

Routine Description:

    Resets the board through the watchdog, as the 32-bit HAL does
    (halarm\jxreturn.c).

Arguments:

    Halt - TRUE if the board is to halt instead of starting again.

--*/

{
    ULONG Status;

    if (HalpPowerManager == NULL) {
        return;
    }

    Status = READ_REGISTER_ULONG((PULONG)(HalpPowerManager + PM_RSTS)) & ~PM_RSTS_PARTITION;
    if (Halt) {
        Status |= PM_RSTS_PARTITION;
    }

    WRITE_REGISTER_ULONG((PULONG)(HalpPowerManager + PM_RSTS), PM_PASSWORD | Status);
    WRITE_REGISTER_ULONG((PULONG)(HalpPowerManager + PM_WDOG), PM_PASSWORD | 10);
    WRITE_REGISTER_ULONG((PULONG)(HalpPowerManager + PM_RSTC), PM_PASSWORD | PM_RSTC_FULL_RESET);
}
