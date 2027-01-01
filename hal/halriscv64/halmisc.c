/*++

Module Name:

    halmisc.c

Abstract:

    The initialization of the RISC-V HAL and the rest of what the kernel asks
    of it: the idle processor, the return to the firmware, the caches, and
    the routines that have no body here (the firmware's environment
    variables).

Environment:

    Kernel mode.

--*/

#include "halp.h"
#include <stdio.h>
#include "arccodes.h"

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

    ULONG Index;

    if (Number == 0) {
        HalpTablesRead = HalpReadFirmwareTables(LoaderBlock);

        //
        // Which of the firmware's processors this is.
        //

        for (Index = 0; Index < HalpProcessorCount; Index += 1) {
            if (HalpHarts[Index].HartId == LoaderBlock->u.RiscV64.HartId) {
                break;
            }
        }

        if (Index == HalpProcessorCount) {
            HalpSerialOutput("HAL: the firmware's tables do not name the processor that runs\n");
            HalpTablesRead = FALSE;

        } else {
            HalpProcessorHart[0] = (UCHAR)Index;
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

/*++

Routine Description:

    Says the numbers of a bug check on the serial port: text setup and the
    boot screen show them on the display alone.

--*/

{
    CHAR Text[200];

    UNREFERENCED_PARAMETER(Buffer);
    UNREFERENCED_PARAMETER(Length);

    sprintf(Text, "HAL: *** STOP: 0x%08lX (0x%I64X, 0x%I64X, 0x%I64X, 0x%I64X) on processor %lu\n",
            (ULONG)KiBugCheckData[0], (ULONG64)KiBugCheckData[1], (ULONG64)KiBugCheckData[2],
            (ULONG64)KiBugCheckData[3], (ULONG64)KiBugCheckData[4], (ULONG)PCR->Number);
    HalpSerialOutput(Text);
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

    //
    // A processor other than the first: its interrupts and its clock. (The
    // phase is the one the system is in when the processor is started.)
    //

    if (PCR->Number != 0) {
        HalpInitializeProcessorInterrupts();
        return TRUE;
    }

    if (Phase == 0) {

        //
        // The display first, for what is said from here on to be seen.
        //

        HalpInitializeDisplay0(LoaderBlock);
        if (HalpTablesRead == FALSE) {
            HalDisplayString((PUCHAR)"HAL: the firmware's tables describe no machine this HAL knows\n");
            return FALSE;
        }

        //
        // The time a clock tick adds (ten milliseconds, down to one:
        // halclock.c), then the interrupt controller and the clock.
        //

        KeSetTimeIncrement(100000, 10000);
        HalInitPnpDriver = HaliInitPnpDriver;
        HalGetDmaAdapter = HaliGetDmaAdapter;
        HalGetInterruptTranslator = HaliGetInterruptTranslator;
        HalpLoaderBlock = LoaderBlock;
        if (HalpInitializeInterrupts() == FALSE) {
            HalDisplayString((PUCHAR)"HAL: the interrupt controller could not be initialized\n");
            return FALSE;
        }

    } else {

        //
        // Phase 1: memory management is up, the PCI bus can be mapped.
        //

        HalpInitializePci();
        HalpInitializeDisplay1(LoaderBlock);
        HalpInitializeFirmwareCalls(LoaderBlock);
        KeInitializeCallbackRecord(&HalpBugCheckRecord);
        KeRegisterBugCheckCallback(&HalpBugCheckRecord, HalpBugCheckCallback, NULL, 0, (PUCHAR)"HAL");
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

    This function returns control to the firmware: the system is powered off
    or reset by it. A halt leaves the machine as it is, with its last
    message.

Arguments:

    Routine - Supplies a value indicating which firmware routine to invoke.

--*/

{
    HalpDisableInterrupts();
    if (Routine != HalHaltRoutine) {
        HalpSbiCall(SBI_SRST,
                    SBI_SRST_RESET,
                    (Routine == HalPowerDownRoutine) ? SBI_SRST_SHUTDOWN : SBI_SRST_COLD_REBOOT,
                    0,
                    0);
    }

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
    returns its value. Not done, as on ARM64 (GAPS.md): no variable is found.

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


VOID
HalFlushDcacheRange (
    IN PVOID BaseAddress,
    IN ULONG Length
    )

/*++

Routine Description:

    Writes a range of memory back from the data caches and takes it out of
    them: what a device needs before and after that reads or writes memory
    itself, without the processors' caches. The range is mapped. It is the
    caller who knows whether his device is such a one.

--*/

{

    ULONG_PTR Address;
    ULONG_PTR End = (ULONG_PTR)BaseAddress + Length;

    if ((HalpCacheBlock != 0) && (Length != 0)) {
        for (Address = (ULONG_PTR)BaseAddress & ~(ULONG_PTR)(HalpCacheBlock - 1);
             Address < End;
             Address += HalpCacheBlock) {

            __asm__ __volatile__ (".option push\n\t"
                                  ".option arch, +zicbom\n\t"
                                  "cbo.flush (%0)\n\t"
                                  ".option pop"
                                  : : "r" (Address) : "memory");
        }
    }

    __asm__ __volatile__ ("fence iorw, iorw" : : : "memory");
}


VOID
HalSweepDcache (
    VOID
    )

/*++

Routine Description:

    Makes what the processor wrote visible to the others. There is no
    operation on a whole cache in supervisor mode, and what this is called
    for (new instructions) needs none: the caches are coherent for memory.
    What a device needs is done by address (HalFlushIoBuffers).

--*/

{
    KeMemoryBarrier();
}


VOID
HalSweepIcache (
    VOID
    )

/*++

Routine Description:

    Invalidates the instruction cache of the current processor.

    N.B. Of this one only: the kernel asks the other processors for theirs
         (KeSweepIcache).

--*/

{
    __asm__ __volatile__ ("fence.i" : : : "memory");
}


static
VOID
HalpSweepAllIcaches (
    VOID
    )

/*++

Routine Description:

    Invalidates the instruction caches of all processors, by the firmware:
    for callers at an IRQL at which the kernel's packets cannot be sent.

--*/

{

    ULONG Number;

    HalSweepIcache();
    if (KeNumberProcessors > 1) {
        for (Number = 0; Number < (ULONG)KeNumberProcessors; Number += 1) {
            if (Number != PCR->Number) {
                HalpSbiCall(SBI_RFENCE,
                            SBI_RFENCE_FENCE_I,
                            1,
                            HalpHarts[HalpProcessorHart[Number]].HartId,
                            0);
            }
        }
    }
}


VOID
HalSweepIcacheRange (
    IN PVOID BaseAddress,
    IN SIZE_T Length
    )

/*++

Routine Description:

    Makes instructions that were written to a range of memory the ones the
    processors fetch.

--*/

{
    UNREFERENCED_PARAMETER(BaseAddress);

    if (Length != 0) {
        KeMemoryBarrier();
        HalpSweepAllIcaches();
    }
}


VOID
HalFlushIoBuffers (
    IN PMDL Mdl,
    IN BOOLEAN ReadOperation,
    IN BOOLEAN DmaOperation
    )

/*++

Routine Description:

    This function flushes the I/O buffer specified by the memory descriptor
    list from the data caches, for a device that transfers by itself and is
    not coherent, and makes the code of a page that was read the one the
    processors fetch. The pages are reached through the map of all memory,
    so that it does not matter where, or whether, the buffer is mapped.

--*/

{

    PPFN_NUMBER Page = (PPFN_NUMBER)(Mdl + 1);
    ULONG Offset = Mdl->ByteOffset;
    ULONG Length = Mdl->ByteCount;
    ULONG Part;

    if ((DmaOperation != FALSE) && (HalpDmaCoherent == FALSE)) {
        while (Length != 0) {
            Part = PAGE_SIZE - Offset;
            if (Part > Length) {
                Part = Length;
            }

            HalFlushDcacheRange(HAL_MEMORY((ULONG64)*Page << PAGE_SHIFT) + Offset, Part);
            Page += 1;
            Length -= Part;
            Offset = 0;
        }
    }

    if ((ReadOperation != FALSE) && ((Mdl->MdlFlags & MDL_IO_PAGE_READ) != 0)) {
        KeMemoryBarrier();
        HalpSweepAllIcaches();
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
    __asm__ __volatile__ ("fence iorw, iorw" : : : "memory");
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
    calls on every processor at the end of a shutdown that is not a restart.
    Processor 0 turns the machine off, the others wait for that with their
    interrupts off.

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
    processor halts until an interrupt. Called by the power manager with
    interrupts disabled; returns with interrupts enabled.

Return Value:

    FALSE: no demotion asked for.

--*/

{
    IdleTimes->StartTime = (ULONGLONG)KeQueryPerformanceCounter(NULL).QuadPart;
    HalpWaitForInterrupt();
    IdleTimes->EndTime = (ULONGLONG)KeQueryPerformanceCounter(NULL).QuadPart;
    return FALSE;
}


VOID
HalReportResourceUsage (
    VOID
    )

/*++

Routine Description:

    Called once the executive is up: gives the power manager the idle handler
    of the processors, without which each idle one polls at full speed, and
    the handler that turns the machine off. (The resources the HAL uses are
    not reported, as on ARM64; GAPS.md.)

--*/

{

    POWER_STATE_HANDLER Handler;
    PROCESSOR_STATE_HANDLER2 Idle;

    RtlZeroMemory(&Idle, sizeof(Idle));
    Idle.NumIdleHandlers = 1;
    Idle.IdleHandler[0].HardwareLatency = 0;
    Idle.IdleHandler[0].Handler = HalpIdleHandler;
    ZwPowerInformation(ProcessorStateHandler2, &Idle, sizeof(Idle), NULL, 0);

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
    assigns them: the PCI driver does this for the devices of the PCI bus;
    the HAL for a driver that finds its controller by the bus data (the port
    driver of the USB host).

--*/

{
    UNREFERENCED_PARAMETER(RegistryPath);
    UNREFERENCED_PARAMETER(DriverClassName);
    UNREFERENCED_PARAMETER(DriverObject);
    UNREFERENCED_PARAMETER(DeviceObject);

    if (BusType == PCIBus) {
        return HalpPciAssignSlotResources(BusNumber, SlotNumber, AllocatedResources);
    }

    return STATUS_NOT_SUPPORTED;
}
