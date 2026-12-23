/*++

Module Name:

    halmisc.c

Abstract:

    The initialization of the ARM64 HAL and the rest of what the kernel
    asks of it in this first cut: the idle processor, the return to the
    firmware, and the routines whose real bodies are still to come and say
    so (the real time clock, the firmware's environment variables, bus
    data, DMA).

Environment:

    Kernel mode.

--*/

#include "halp.h"
#include <stdio.h>
#include "arccodes.h"

//
// The functions of the firmware's power state coordination interface.
//

#define PSCI_SYSTEM_OFF     0x84000008
#define PSCI_SYSTEM_RESET   0x84000009

static BOOLEAN HalpTablesRead;


VOID
HalInitializeProcessor (
    IN ULONG Number,
    IN PLOADER_PARAMETER_BLOCK LoaderBlock
    )

/*++

Routine Description:

    This function is called early in the initialization of the kernel to
    perform platform dependent initialization for each processor before the
    HAL is fully functional: the firmware's tables are read and the serial
    port mapped, so that there is somewhere to say what goes wrong.

Arguments:

    Number - Supplies the number of the processor to initialize.

    LoaderBlock - Supplies a pointer to the loader parameter block.

--*/

{

    if (Number == 0) {
        HalpTablesRead = HalpReadFirmwareTables(LoaderBlock);
        if (HAL_TRACE) {
            HalpSerialOutput("HAL: boot CPU, UART10 mapped\n");
        }

        //
        // What the kernel debugger's port driver asks the HAL, before the
        // HAL is initialized.
        //

        KdGetAcpiTablePhase0 = HalpKdGetAcpiTablePhase0;
        KdMapPhysicalMemory64 = HalpKdMapPhysicalMemory64;
    }
}


__declspec(dllimport) ULONG_PTR KiBugCheckData[5];

static KBUGCHECK_CALLBACK_RECORD HalpBugCheckRecord;

static
VOID
HalpBugCheckCallback (
    IN PVOID Buffer,
    IN ULONG Length
    )
{
    CHAR Text[200];

    UNREFERENCED_PARAMETER(Buffer);
    UNREFERENCED_PARAMETER(Length);

    sprintf(Text, "HAL: *** STOP: 0x%08lX (0x%I64X, 0x%I64X, 0x%I64X, 0x%I64X) on processor %lu\n",
            (ULONG)KiBugCheckData[0], (ULONG64)KiBugCheckData[1], (ULONG64)KiBugCheckData[2],
            (ULONG64)KiBugCheckData[3], (ULONG64)KiBugCheckData[4], (ULONG)PCR->Number);
    HalpSerialOutput(Text);

    //
    // (The boot device that was not found, for 0x7B: its name.)
    //

    if (((ULONG)KiBugCheckData[0] == 0x7B) && (KiBugCheckData[1] != 0)) {
        PUNICODE_STRING Name = (PUNICODE_STRING)KiBugCheckData[1];

        if (MmIsAddressValid(Name) && (Name->Buffer != NULL) && MmIsAddressValid(Name->Buffer) &&
            (Name->Length < 300)) {

            sprintf(Text, "HAL: the boot device not found: %.*S\n", (int)(Name->Length / sizeof(WCHAR)), Name->Buffer);
            HalpSerialOutput(Text);
        }
    }
}


BOOLEAN
HalInitSystem (
    IN ULONG Phase,
    IN PLOADER_PARAMETER_BLOCK LoaderBlock
    )

/*++

Routine Description:

    This function initializes the Hardware Architecture Layer (HAL).

Arguments:

    Phase - Supplies the initialization phase (zero or one).

    LoaderBlock - Supplies a pointer to a loader parameter block.

Return Value:

    A value of TRUE is returned if the initialization was successfully
    completed. Otherwise a value of FALSE is returned.

--*/

{


#if !defined(NT_UP)

    //
    // A processor other than the first: its interrupts and its clock. (The
    // phase is the one the system is in when the processor is started.)
    //

    if (PCR->Number != 0) {
        HalpInitializeProcessorInterrupts();
        if (HAL_TRACE) {
            HalpSerialOutput("HAL: secondary interrupts initialized\n");
        }
        return TRUE;
    }

#endif

    if (Phase == 0) {

        //
        // The display first, for what is said from here on to be seen.
        //

        if (HAL_TRACE) {
            HalpSerialOutput("HAL: phase 0, display\n");
        }
        HalpInitializeDisplay0(LoaderBlock);
        if (HalpTablesRead == FALSE) {
            HalpSerialOutput("HAL: the firmware's tables name no interrupt controller or timer this HAL knows\n");
            return FALSE;
        }

        //
        // The time a clock tick adds, then the interrupt controller and
        // the clock.
        //

        KeSetTimeIncrement(100000, 100000);
        HalInitPnpDriver = HaliInitPnpDriver;
        HalGetDmaAdapter = HaliGetDmaAdapter;
        HalGetInterruptTranslator = HaliGetInterruptTranslator;
        HalpLoaderBlock = LoaderBlock;
        if (HAL_TRACE) {
            HalpSerialOutput("HAL: initializing GICv2\n");
        }
        if (HalpInitializeInterrupts() == FALSE) {
            if (HAL_TRACE) {
                HalpSerialOutput("HAL: GIC initialization failed\n");
            }
            return FALSE;
        }
        if (HAL_TRACE) {
            HalpSerialOutput("HAL: virtual timer armed\n");
        }

    } else {

        //
        // Phase 1: memory management is up, the PCI bus can be mapped.
        //

        if (HAL_TRACE) {
            HalpSerialOutput("HAL: phase 1\n");
        }
        HalpInitializePci();
        HalpInitializeDisplay1(LoaderBlock);
        HalpInitializeFirmwareCalls(LoaderBlock);

        //
        // (A bug check says its numbers where the HAL writes, the serial
        // port or the log of a VMware machine: text setup and the boot
        // screen show a bug check on the display alone, and a machine
        // whose display shows nothing left no trace of one.)
        //

        KeInitializeCallbackRecord(&HalpBugCheckRecord);
        KeRegisterBugCheckCallback(&HalpBugCheckRecord, HalpBugCheckCallback, NULL, 0, (PUCHAR)"HAL");
        if (HAL_TRACE) {
            HalpSerialOutput("HAL: phase 1 complete\n");
        }
    }

    return TRUE;
}




VOID
HalProcessorIdle (
    VOID
    )

/*++

Routine Description:

    This function is called when the current processor is idle, with
    interrupts disabled: it waits for an interrupt and returns with
    interrupts enabled.

--*/

{
    HalpWaitForInterrupt();
}


VOID
HalReturnToFirmware (
    IN FIRMWARE_REENTRY Routine
    )

/*++

Routine Description:

    This function returns control to the firmware: the system is powered
    off or reset through the firmware's power interface.

Arguments:

    Routine - Supplies a value indicating which firmware routine to invoke.

--*/

{

    HalpDisableInterrupts();
    if (HalpRaspberryPi && !HalpBcm2712) {
        HalpRaspberryPiReset((BOOLEAN)((Routine != HalRestartRoutine) && (Routine != HalRebootRoutine)));
        for (;;) {
        }
    }

    if (Routine == HalPowerDownRoutine) {
        HalpPsciCall(PSCI_SYSTEM_OFF, 0, 0, 0, HalpPsciUseHvc);
    }

    HalpPsciCall(PSCI_SYSTEM_RESET, 0, 0, 0, HalpPsciUseHvc);
    for (;;) {
    }
}




ARC_STATUS
HalGetEnvironmentVariable (
    IN PCHAR Variable,
    IN USHORT Length,
    OUT PCHAR Buffer
    )

/*++

Routine Description:

    This function locates an environment variable of the firmware and
    returns its value. Not done (GAPS.md): no variable is found.

--*/

{
    UNREFERENCED_PARAMETER(Variable);
    UNREFERENCED_PARAMETER(Length);
    UNREFERENCED_PARAMETER(Buffer);

    return ENOENT;
}


ARC_STATUS
HalSetEnvironmentVariable (
    IN PCHAR Variable,
    IN PCHAR Value
    )

{
    UNREFERENCED_PARAMETER(Variable);
    UNREFERENCED_PARAMETER(Value);

    return ENOMEM;
}


ULONG
HalGetDmaAlignmentRequirement (
    VOID
    )

{
    return PCR->DcacheFillSize;
}


NTKERNELAPI
struct _EPROCESS *
IoGetCurrentProcess (
    VOID
    );

VOID
HalFlushIoBuffers (
    IN PMDL Mdl,
    IN BOOLEAN ReadOperation,
    IN BOOLEAN DmaOperation
    )

/*++

Routine Description:

    This function flushes the I/O buffer specified by the memory descriptor
    list from the data caches, for a device that transfers by itself (DMA)
    and for a page read, whose code must not be found stale: by the address
    the buffer is mapped at, in system space or in the current process;
    a buffer with neither is swept out with the whole cache. A virtual
    machine's devices see what the processor sees and need none of it; a
    board's do (written 2026-12-11, not run on a board yet).

--*/

{

    BOOLEAN PageRead = (BOOLEAN)((ReadOperation != FALSE) &&
                                 ((Mdl->MdlFlags & MDL_IO_PAGE_READ) != 0));
    PUCHAR Start;
    PUCHAR End;
    PUCHAR Next;
    BOOLEAN Sweep;

    if ((DmaOperation == FALSE) && (PageRead == FALSE)) {
        return;
    }

    if ((Mdl->MdlFlags & (MDL_MAPPED_TO_SYSTEM_VA | MDL_SOURCE_IS_NONPAGED_POOL)) != 0) {
        HalFlushDcacheRange(Mdl->MappedSystemVa, Mdl->ByteCount);

    } else if ((Mdl->Process != NULL) && (Mdl->Process == IoGetCurrentProcess())) {

        //
        // By the buffer's addresses in the current process, a page at a
        // time and only where the page is there: the buffer of a page read
        // is the page being brought in, which the process does not have
        // yet, and a cache operation on an address without a translation
        // faults, at whatever IRQL this is (STOP 0xA in HalFlushDcacheRange
        // on 0x180033000, a page of a DLL, GUI setup on the user's Pi 4,
        // 2026-12-14; an emulator ignores the operation). What cannot be
        // reached by an address is swept out with the whole cache.
        //

        Start = (PUCHAR)Mdl->StartVa + Mdl->ByteOffset;
        End = Start + Mdl->ByteCount;
        Sweep = FALSE;
        while (Start < End) {
            Next = (PUCHAR)(((ULONG_PTR)Start + PAGE_SIZE) & ~(ULONG_PTR)(PAGE_SIZE - 1));
            if (Next > End) {
                Next = End;
            }

            if (MmIsAddressValid(Start)) {
                HalFlushDcacheRange(Start, (ULONG)(Next - Start));

            } else {
                Sweep = TRUE;
            }

            Start = Next;
        }

        if (Sweep) {
            HalSweepDcache();
        }

    } else {
        HalSweepDcache();
    }

    if (PageRead != FALSE) {
        HalSweepIcache();
    }
}



VOID
HalChangeColorPage (
    IN PVOID NewColor,
    IN PVOID OldColor,
    IN ULONG PageFrame
    )

{
    UNREFERENCED_PARAMETER(NewColor);
    UNREFERENCED_PARAMETER(OldColor);
    UNREFERENCED_PARAMETER(PageFrame);
}


VOID
KeFlushWriteBuffer (
    VOID
    )

{
    __dsb(_ARM64_BARRIER_SY);
}


NTSTATUS
HalpShutdownOffHandler (
    IN PVOID Context,
    IN PENTER_STATE_SYSTEM_HANDLER SystemHandler OPTIONAL,
    IN PVOID SystemContext,
    IN LONG NumberProcessors,
    IN volatile PLONG Number
    )

/*++

Routine Description:

    The handler of the power state "shutdown, off", which the power manager
    calls on every processor at the end of a shutdown that is not a restart
    (the 32-bit HAL's, jxreturn.c). The kernel's own handler is for a machine
    that cannot turn itself off: it shows "It is now safe to turn off your
    computer" and lets every processor spin. A machine with the firmware's
    power interface (PSCI: a virtual machine) can: processor 0 turns it off
    (HalReturnToFirmware), the others wait for that with their interrupts
    off.

Return Value:

    Does not return.

--*/

{

    UNREFERENCED_PARAMETER(Context);
    UNREFERENCED_PARAMETER(SystemHandler);
    UNREFERENCED_PARAMETER(SystemContext);
    UNREFERENCED_PARAMETER(NumberProcessors);
    UNREFERENCED_PARAMETER(Number);

    HalpDisableInterrupts();
    if (KeGetCurrentPrcb()->Number != 0) {
        for (;;) {
            __wfi();
        }
    }

    HalReturnToFirmware(HalPowerDownRoutine);
    return STATUS_SUCCESS;
}


static
BOOLEAN
FASTCALL
HalpIdleHandler (
    IN OUT PPROCESSOR_IDLE_TIMES IdleTimes
    )

/*++

Routine Description:

    The idle handler of the processors, the one state they have: the
    processor halts until an interrupt. Called by the power manager
    (PopProcessorIdle) with interrupts disabled, for a processor in
    PoSleepingSummary; returns with interrupts enabled.

Return Value:

    FALSE: no demotion asked for.

--*/

{
    IdleTimes->StartTime = (ULONGLONG)KeQueryPerformanceCounter(NULL).QuadPart;
    __dsb(_ARM64_BARRIER_SY);
    __wfi();
    _enable();
    IdleTimes->EndTime = (ULONGLONG)KeQueryPerformanceCounter(NULL).QuadPart;
    return FALSE;
}


VOID
HalReportResourceUsage (
    VOID
    )

/*++

Routine Description:

    Reports the resources the HAL uses to the system. Not done (GAPS.md).

    Called once the executive is up, it is where the HAL gives the power
    manager its handler of "shutdown, off" in place of the kernel's
    (NtPowerInformation, SystemPowerStateHandler), on a machine that can be
    turned off: one with PSCI. The Raspberry Pi keeps the kernel's handler
    and its "It is now safe to turn off your computer": the board cannot cut
    its power, and the user, asked on 2026-12-14, liked the screen (the
    32-bit HAL halts the board there instead, the screen gone dark). The Pi 5
    as well (the user, 2026-12-22): its firmware can turn the board off, and
    did, leaving a black screen; it shows the screen as the other boards do.

--*/

{

    POWER_STATE_HANDLER Handler;
    PROCESSOR_STATE_HANDLER2 Idle;

    //
    // The idle handler of the processors, on every machine (the 32-bit
    // HAL's HalpRegisterIdleHandler, there since 2026-11-29 and not brought
    // here until 2026-12-15). Without one the power manager never takes a
    // processor of a multiprocessor out of its polling idle function
    // (po\pidle.c, PopIdle0): every idle processor ran its idle loop at
    // full speed. Task Manager shows such a system idle; the boards ran hot
    // doing nothing, more so since the firmware asks for the highest clock
    // rate (the user's Pi 3B and Pi 4, 2026-12-15).
    //

    RtlZeroMemory(&Idle, sizeof(Idle));
    Idle.NumIdleHandlers = 1;
    Idle.IdleHandler[0].HardwareLatency = 0;
    Idle.IdleHandler[0].Handler = HalpIdleHandler;
    ZwPowerInformation(ProcessorStateHandler2, &Idle, sizeof(Idle), NULL, 0);

    if (HalpBcm2712) {
        HalpFanInitialize();
    }

    if (HalpRaspberryPi) {
        return;
    }

    RtlZeroMemory(&Handler, sizeof(Handler));
    Handler.Type = PowerStateShutdownOff;
    Handler.RtcWake = FALSE;
    Handler.Handler = HalpShutdownOffHandler;
    Handler.Context = NULL;
    ZwPowerInformation(SystemPowerStateHandler, &Handler, sizeof(Handler), NULL, 0);
}


NTSTATUS
HalAdjustResourceList (
    IN OUT PIO_RESOURCE_REQUIREMENTS_LIST *pResourceList
    )

/*++

Routine Description:

    Takes the pResourceList and limits any requested resource to its
    corresponding bus requirements: the buses of this machine put no limit
    of their own on a request.

--*/

{
    UNREFERENCED_PARAMETER(pResourceList);

    return STATUS_SUCCESS;
}


NTSTATUS
HalAssignSlotResources (
    IN PUNICODE_STRING RegistryPath,
    IN PUNICODE_STRING DriverClassName OPTIONAL,
    IN PDRIVER_OBJECT DriverObject,
    IN PDEVICE_OBJECT DeviceObject,
    IN INTERFACE_TYPE BusType,
    IN ULONG BusNumber,
    IN ULONG SlotNumber,
    IN OUT PCM_RESOURCE_LIST *AllocatedResources
    )

/*++

Routine Description:

    Reads the targeted device to determine its required resources and
    assigns them: the PCI driver does this for the devices of the PCI bus
    (it takes the entry of the HAL's dispatch table for it); the HAL itself
    has no slot to assign resources to, but for the PCI bus of a Raspberry
    Pi 4 (HalpPciAssignSlotResources).

--*/

{
    UNREFERENCED_PARAMETER(RegistryPath);
    UNREFERENCED_PARAMETER(DriverClassName);
    UNREFERENCED_PARAMETER(DriverObject);
    UNREFERENCED_PARAMETER(DeviceObject);

    //
    // (The port driver of the USB host asks here for what the firmware gave
    // its controller: on a Raspberry Pi 4, whose PCI bus is not the PCI
    // driver's, and for the xHCI of a virtual machine.)
    //

    if (BusType == PCIBus) {
        return HalpPciAssignSlotResources(BusNumber, SlotNumber, AllocatedResources);
    }

    return STATUS_NOT_SUPPORTED;
}
