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

    UNREFERENCED_PARAMETER(LoaderBlock);

    if (Phase == 0) {
        if (HalpTablesRead == FALSE) {
            HalpSerialOutput("HAL: the firmware's tables name no interrupt controller or timer this HAL knows\n");
            return FALSE;
        }

        //
        // The time a clock tick adds, then the interrupt controller and
        // the clock.
        //

        KeSetTimeIncrement(100000, 100000);
        if (HalpInitializeInterrupts() == FALSE) {
            return FALSE;
        }
    }

    return TRUE;
}


BOOLEAN
HalAllProcessorsStarted (
    VOID
    )

{
    return TRUE;
}


BOOLEAN
HalStartNextProcessor (
    IN PLOADER_PARAMETER_BLOCK LoaderBlock,
    IN PKPROCESSOR_STATE ProcessorState
    )

/*++

Routine Description:

    This function is called to start the next processor: none is started
    yet (GAPS.md).

Return Value:

    FALSE: there is no other processor to start.

--*/

{
    UNREFERENCED_PARAMETER(LoaderBlock);
    UNREFERENCED_PARAMETER(ProcessorState);

    return FALSE;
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
    if (Routine == HalPowerDownRoutine) {
        HalpPsciCall(PSCI_SYSTEM_OFF, 0, 0, HalpPsciUseHvc);
    }

    HalpPsciCall(PSCI_SYSTEM_RESET, 0, 0, HalpPsciUseHvc);
    for (;;) {
    }
}


VOID
HalDisplayString (
    IN PUCHAR String
    )

/*++

Routine Description:

    This routine displays a character string: on the serial port, there
    being no display of the HAL's own yet.

--*/

{
    HalpSerialOutput((PCHAR)String);
}


BOOLEAN
HalQueryRealTimeClock (
    OUT PTIME_FIELDS TimeFields
    )

/*++

Routine Description:

    This routine queries the realtime clock. Not done (GAPS.md): the time of
    day is the firmware's to tell, through its run-time services.

Return Value:

    FALSE: the time is not known.

--*/

{
    UNREFERENCED_PARAMETER(TimeFields);

    return FALSE;
}


BOOLEAN
HalSetRealTimeClock (
    IN PTIME_FIELDS TimeFields
    )

{
    UNREFERENCED_PARAMETER(TimeFields);

    return FALSE;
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
HalGetBusDataByOffset (
    IN BUS_DATA_TYPE BusDataType,
    IN ULONG BusNumber,
    IN ULONG SlotNumber,
    IN PVOID Buffer,
    IN ULONG Offset,
    IN ULONG Length
    )

/*++

Routine Description:

    This function returns the bus data for a slot or address. Not done
    (GAPS.md): there is no bus with configuration data yet.

Return Value:

    Zero: no data.

--*/

{
    UNREFERENCED_PARAMETER(BusDataType);
    UNREFERENCED_PARAMETER(BusNumber);
    UNREFERENCED_PARAMETER(SlotNumber);
    UNREFERENCED_PARAMETER(Buffer);
    UNREFERENCED_PARAMETER(Offset);
    UNREFERENCED_PARAMETER(Length);

    return 0;
}


ULONG
HalSetBusDataByOffset (
    IN BUS_DATA_TYPE BusDataType,
    IN ULONG BusNumber,
    IN ULONG SlotNumber,
    IN PVOID Buffer,
    IN ULONG Offset,
    IN ULONG Length
    )

{
    UNREFERENCED_PARAMETER(BusDataType);
    UNREFERENCED_PARAMETER(BusNumber);
    UNREFERENCED_PARAMETER(SlotNumber);
    UNREFERENCED_PARAMETER(Buffer);
    UNREFERENCED_PARAMETER(Offset);
    UNREFERENCED_PARAMETER(Length);

    return 0;
}


BOOLEAN
HalTranslateBusAddress (
    IN INTERFACE_TYPE InterfaceType,
    IN ULONG BusNumber,
    IN PHYSICAL_ADDRESS BusAddress,
    IN OUT PULONG AddressSpace,
    OUT PPHYSICAL_ADDRESS TranslatedAddress
    )

/*++

Routine Description:

    This function translates a bus-relative address into a system physical
    address. Every device of this machine is in memory, at the address its
    bus names.

Return Value:

    TRUE.

--*/

{
    UNREFERENCED_PARAMETER(InterfaceType);
    UNREFERENCED_PARAMETER(BusNumber);

    *TranslatedAddress = BusAddress;
    *AddressSpace = 0;
    return TRUE;
}


ULONG
HalGetDmaAlignmentRequirement (
    VOID
    )

{
    return PCR->DcacheFillSize;
}


PVOID
HalAllocateCrashDumpRegisters (
    IN PADAPTER_OBJECT AdapterObject,
    IN PULONG NumberOfMapRegisters
    )

{
    UNREFERENCED_PARAMETER(AdapterObject);
    UNREFERENCED_PARAMETER(NumberOfMapRegisters);

    return NULL;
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
    list from the data cache. Not done (GAPS.md): the devices of the virtual
    machine see what the processor sees.

--*/

{
    UNREFERENCED_PARAMETER(Mdl);
    UNREFERENCED_PARAMETER(ReadOperation);
    UNREFERENCED_PARAMETER(DmaOperation);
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


VOID
HalReportResourceUsage (
    VOID
    )

/*++

Routine Description:

    Reports the resources the HAL uses to the system. Not done (GAPS.md).

--*/

{
    return;
}
