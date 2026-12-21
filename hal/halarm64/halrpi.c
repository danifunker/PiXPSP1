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
        the watchdog of the power manager (0xFE100000);

      - the other processors wait in the firmware, each for the start bit
        of its restart block (the ARC system parameter block is at 0x1000
        and names the blocks): the HAL writes where the processor is to go
        on into the block's restart state, sets the bit and wakes the
        processor (HalpRaspberryPiStartProcessor);

      - no clock that keeps the time: the real time clock is a clock in
        memory, as the 32-bit HAL has when the board has no clock chip
        (halarm\jxtime.c). It starts at the time the firmware told the
        loader (the loader block's FirmwareTime: the date the firmware was
        built and the time since power on), runs with the processor's
        counter, and is set like a clock. It is lost with the power: the
        time the system set is not kept anywhere yet (GAPS.md).

Environment:

    Kernel mode.

--*/

#include "halp.h"

#define HAL_SYSREG_MIDR_EL1     ARM64_SYSREG(3, 0, 0, 0, 0)
#define HAL_PART_CORTEX_A76     0xD0B
#define HAL_PART_CORTEX_A72     0xD08
#define HAL_PART_CORTEX_A53     0xD03

//
// The BCM2837 of the Raspberry Pi 3A+, 3B, 3B+ and Zero 2 W (Cortex-A53):
// the peripherals at 0x3F000000, no GIC (halbcm.c), the virtual timer of
// each core through the core's block.
//

#define BCM2837_UART0           0x3F201000UI64
#define BCM2837_PM              0x3F100000UI64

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

#define HAL_SYSREG_CNTFRQ_EL0    ARM64_SYSREG(3, 3, 14, 0, 0)
#define HAL_SYSREG_CNTVCT_EL0    ARM64_SYSREG(3, 3, 14, 0, 2)

BOOLEAN HalpRaspberryPi;
BOOLEAN HalpBcmInterrupts;
BOOLEAN HalpBcm2711;
BOOLEAN HalpBcm2712;
static PUCHAR HalpPowerManager;

//
// The clock in memory: the time, in units of 100 ns since 1601, at which
// the processor's counter was zero. Zero until a time is known.
//

static LONGLONG HalpClockBase;
static KSPIN_LOCK HalpClockLock;


BOOLEAN
HalpReadBoard (
    VOID
    )

/*++

Routine Description:

    Called when the firmware has no ACPI tables: tells what the tables
    would, if the machine is one this HAL knows without them.

Return Value:

    TRUE if the machine is a Raspberry Pi 4, or one with a BCM2837.

--*/

{
    PHYSICAL_ADDRESS Physical;
    ULONG Index;

    ULONG Part = (ULONG)((_ReadStatusReg(HAL_SYSREG_MIDR_EL1) >> 4) & 0xFFF);

    if (Part == HAL_PART_CORTEX_A76) {
        RtlCopyMemory(HalpOemId, "RPI5  ", sizeof(HalpOemId));
        HalpBcm2712 = TRUE;
        HalpGicDistributorPhysical.QuadPart = 0x107FFF9000UI64;
        HalpGicInterfacePhysical.QuadPart = 0x107FFFA000UI64;
        HalpGicVersion = 2;
        HalpTimerVector = 27;
        HalpUartPhysical.QuadPart = 0x107D001000UI64;
        HalpPsciUseHvc = FALSE;
        Physical.QuadPart = 0;
    } else if (Part == HAL_PART_CORTEX_A72) {
        RtlCopyMemory(HalpOemId, "RPI4  ", sizeof(HalpOemId));
        HalpBcm2711 = TRUE;
        HalpGicDistributorPhysical.QuadPart = BCM2711_GIC_DISTRIBUTOR;
        HalpGicInterfacePhysical.QuadPart = BCM2711_GIC_INTERFACE;
        HalpGicVersion = 2;
        HalpTimerVector = 27;
        HalpUartPhysical.QuadPart = BCM2711_UART0;
        Physical.QuadPart = BCM2711_PM;

    } else if (Part == HAL_PART_CORTEX_A53) {
        RtlCopyMemory(HalpOemId, "RPI3  ", sizeof(HalpOemId));
        HalpBcmInterrupts = TRUE;
        HalpTimerVector = HAL_BCM_CLOCK_VECTOR;
        HalpUartPhysical.QuadPart = BCM2837_UART0;
        Physical.QuadPart = BCM2837_PM;

    } else {
        return FALSE;
    }

    HalpRaspberryPi = TRUE;
    HalpTimerLatched = FALSE;

    HalpProcessorCount = BCM2711_PROCESSORS;
    for (Index = 0; Index < BCM2711_PROCESSORS; Index += 1) {
        HalpProcessorMpidr[Index] = HalpBcm2712 ? Index << 8 : Index;
    }

    if (!HalpBcm2712) {
        HalpPowerManager = HalpMapEarly(Physical, PAGE_SIZE, TRUE);
    }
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


static
LONGLONG
HalpCounterTime (
    VOID
    )

/*++

Routine Description:

    Returns the time since the processor's counter was zero, in units of
    100 ns.

--*/

{
    ULONG64 Frequency = _ReadStatusReg(HAL_SYSREG_CNTFRQ_EL0);
    ULONG64 Counter = _ReadStatusReg(HAL_SYSREG_CNTVCT_EL0);

    if (Frequency == 0) {
        return 0;
    }

    //
    // (whole seconds and the rest apart: the product of the counter and
    // ten million does not fit 64 bits for long)
    //

    return (LONGLONG)((Counter / Frequency) * 10000000 +
                      ((Counter % Frequency) * 10000000) / Frequency);
}


VOID
HalpRaspberryPiClockStart (
    IN PLOADER_PARAMETER_BLOCK LoaderBlock
    )

/*++

Routine Description:

    Starts the clock in memory at the time the firmware told the loader.

--*/

{
    ULONGLONG Packed = LoaderBlock->u.Arm64.FirmwareTime;
    TIME_FIELDS Fields;
    LARGE_INTEGER Time;

    KeInitializeSpinLock(&HalpClockLock);
    if (Packed == 0) {
        return;
    }

    Fields.Year = (CSHORT)(Packed >> 48);
    Fields.Month = (CSHORT)((Packed >> 40) & 0xFF);
    Fields.Day = (CSHORT)((Packed >> 32) & 0xFF);
    Fields.Hour = (CSHORT)((Packed >> 16) & 0xFF);
    Fields.Minute = (CSHORT)((Packed >> 8) & 0xFF);
    Fields.Second = (CSHORT)(Packed & 0xFF);
    Fields.Milliseconds = 0;
    Fields.Weekday = 0;
    if (RtlTimeFieldsToTime(&Fields, &Time)) {
        HalpClockBase = Time.QuadPart - HalpCounterTime();
    }
}


BOOLEAN
HalpRaspberryPiQueryClock (
    OUT PTIME_FIELDS TimeFields
    )

/*++

Routine Description:

    Reads the clock in memory.

Return Value:

    FALSE if no time is known.

--*/

{
    LARGE_INTEGER Time;
    ULONG64 Psr;

    Psr = HalpDisableInterrupts();
    KiAcquireSpinLock(&HalpClockLock);
    Time.QuadPart = HalpClockBase;
    if (Time.QuadPart != 0) {
        Time.QuadPart += HalpCounterTime();
    }
    KiReleaseSpinLock(&HalpClockLock);
    HalpRestoreInterrupts(Psr);

    if (Time.QuadPart == 0) {
        return FALSE;
    }

    RtlTimeToTimeFields(&Time, TimeFields);
    return TRUE;
}


BOOLEAN
HalpRaspberryPiSetClock (
    IN PTIME_FIELDS TimeFields
    )

/*++

Routine Description:

    Sets the clock in memory.

--*/

{
    LARGE_INTEGER Time;
    ULONG64 Psr;

    if (!RtlTimeFieldsToTime(TimeFields, &Time)) {
        return FALSE;
    }

    Psr = HalpDisableInterrupts();
    KiAcquireSpinLock(&HalpClockLock);
    HalpClockBase = Time.QuadPart - HalpCounterTime();
    KiReleaseSpinLock(&HalpClockLock);
    HalpRestoreInterrupts(Psr);
    return TRUE;
}


#if !defined(NT_UP)

//
// The ARC system parameter block of the firmware, and how long a processor
// is given to leave the firmware, in microseconds.
//

#define ARC_SYSTEM_BLOCK_PHYSICAL   0x1000
#define PROCESSOR_START_WAIT        1000000


BOOLEAN
HalpRaspberryPiStartProcessor (
    IN ULONG Number,
    IN ULONG64 Entry,
    IN ULONG64 Argument
    )

/*++

Routine Description:

    Starts a processor that waits in the firmware (arcfw, FwProcessorSystemBoot):
    its restart block gets a restart state that enters the processor at an
    address with an argument in x0, interrupts masked, and the start bit;
    an event wakes the processor, which then says in the block that it
    runs.

    The system block and the restart blocks are in the page at 0x1000,
    which the firmware keeps; their pointers are physical addresses of 32
    bits. The page is mapped uncached: the processor reads it with its
    caches off.

Arguments:

    Number - Supplies the number of the processor (its affinity).

    Entry - Supplies the physical address it is to go on at.

    Argument - Supplies what it finds in x0 there.

Return Value:

    TRUE if the processor left the firmware.

--*/

{
    static PUCHAR Page;
    PHYSICAL_ADDRESS Physical;
    PSYSTEM_PARAMETER_BLOCK SystemBlock;
    PRESTART_BLOCK RestartBlock;
    BOOT_STATUS BootStatus;
    ULONG Address;
    ULONG Wait;

    if (Page == NULL) {
        Physical.QuadPart = ARC_SYSTEM_BLOCK_PHYSICAL;
        Page = MmMapIoSpace(Physical, PAGE_SIZE, MmNonCached);
        if (Page == NULL) {
            return FALSE;
        }
    }

    SystemBlock = (PSYSTEM_PARAMETER_BLOCK)Page;
    if (SystemBlock->Signature != 0x53435241) {         // "ARCS"
        return FALSE;
    }

    for (Address = (ULONG)(ULONG_PTR)SystemBlock->RestartBlock; ; Address = (ULONG)(ULONG_PTR)RestartBlock->NextRestartBlock) {

        //
        // (a block that is not all in the page is none of this firmware's)
        //

        if ((Address < ARC_SYSTEM_BLOCK_PHYSICAL) ||
            (Address + sizeof(RESTART_BLOCK) > ARC_SYSTEM_BLOCK_PHYSICAL + PAGE_SIZE)) {
            return FALSE;
        }

        RestartBlock = (PRESTART_BLOCK)(Page + (Address - ARC_SYSTEM_BLOCK_PHYSICAL));
        if (RestartBlock->Signature != ARC_RESTART_BLOCK_SIGNATURE) {
            return FALSE;
        }
        if (RestartBlock->ProcessorId == Number) {
            break;
        }
    }

    BootStatus = RestartBlock->BootStatus;
    if ((BootStatus.ProcessorReady == 0) || (BootStatus.ProcessorStart != 0)) {
        return FALSE;
    }

    RtlZeroMemory(&RestartBlock->u.Arm64, sizeof(ARM64_RESTART_STATE));
    RestartBlock->u.Arm64.X[0] = Argument;
    RestartBlock->u.Arm64.Pc = Entry;
    RestartBlock->u.Arm64.Pstate = 0x3c5;               // level 1 on its own stack, all masked

    BootStatus.ProcessorStart = 1;
    RestartBlock->BootStatus = BootStatus;
    __dsb(_ARM64_BARRIER_SY);
    __sev();

    for (Wait = 0; Wait < PROCESSOR_START_WAIT; Wait += 100) {
        BootStatus = RestartBlock->BootStatus;
        if (BootStatus.ProcessorRunning != 0) {
            return TRUE;
        }
        KeStallExecutionProcessor(100);
    }

    return FALSE;
}

#endif
