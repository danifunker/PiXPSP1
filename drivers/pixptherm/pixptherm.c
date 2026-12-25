/*++

Module Name:

    pixptherm.c

Abstract:

    The sensor driver of the port: the temperatures a Raspberry Pi can read
    of itself and, on a Raspberry Pi 5, the speed of its fan.

    What each board has:

        BCM2836, BCM2837 (Pi 2, 3, Zero 2 W): the temperature sensor of the
        chip, a register of its peripherals (TSENS, at 0x212000: the status
        word has ten bits of data and a valid bit).

        BCM2711 (Pi 4, 400, CM4): the AVS monitor of the chip, at 0xFD5D2000
        (the status word at 0x200: ten bits of data, valid bits 10 and 16).

        BCM2712 (Pi 5): the AVS monitor at 0x10_7D542000, as the HAL reads it
        to run the fan (hal\halarm64\halfan.c); the temperature sensor of
        the RP1, channel 4 of its converter; and the speed of the fan, which
        the second PWM block of the RP1 counts itself and gives as
        revolutions a minute in the word at 0x3C.

    The registers and the arithmetic are those the drivers of Linux use
    (bcm2835_thermal, bcm2711_thermal, rp1-adc, pwm-fan with rpm-regmap);
    the code is the port's own. The temperature of the power chip of a Pi 4
    and Pi 5 is known to the firmware of the VideoCore alone and is not read
    here: three drivers of the port talk to that firmware already, each by
    itself (GAPS.md).

    Three ways to the readings:

        a device control of \Device\PixpTherm (pixptherm.h), which the
        monitor program and the performance DLL use;

        WMI: one instance of MSAcpi_ThermalZoneTemperature for each
        temperature, the class of root\wmi a machine with ACPI thermal zones
        has (the temperature in tenths of a kelvin), so that what asks WMI
        for the temperature of a PC is answered here too;

        Performance Monitor, through pixpperf.dll.

    A machine that is no Raspberry Pi (a virtual machine) has no sensor: the
    driver loads and reports none. The value "Simulate" of its Parameters
    key, when 1, makes it report a made-up temperature and fan speed that
    move, to try the programs on such a machine; it is never set by setup.

    None of the reads has run on a board yet (2026-12-24).

--*/

#include <ntddk.h>
#include <wmilib.h>
#include <wmistr.h>
#include <bcmsoundhw.h>
#include "pixptherm.h"

//
// The registers.
//

#define TSENS_OFFSET            0x212000
#define TSENS_STATUS            0x04
#define TSENS_DATA_MASK         0x3FF
#define TSENS_VALID             0x400

#define BCM2711_AVS_PHYSICAL    0xFD5D2000
#define AVS_TEMP_STATUS         0x200
#define AVS_DATA_MASK           0x3FF
#define AVS_VALID_MASK          0x10400

#if defined(_WIN64)
#define BCM2712_AVS_PHYSICAL    0x107D542000UI64
#define RP1_PHYSICAL            0x1F00000000UI64
#define RP1_PWM1                0x09C000
#define RP1_PWM1_FAN_SPEED      0x3C
#define RP1_ADC                 0x0C8000
#define RP1_ADC_CS              0x00
#define RP1_ADC_RESULT          0x04
#define RP1_SET_ALIAS           0x2000
#define RP1_CLEAR_ALIAS         0x3000
#define RP1_ADC_CS_EN           0x001
#define RP1_ADC_CS_TS_EN        0x002
#define RP1_ADC_CS_START_ONCE   0x004
#define RP1_ADC_CS_READY        0x100
#define RP1_ADC_CS_ERR          0x200
#define RP1_ADC_CS_AINSEL_MASK  0x7000
#define RP1_ADC_CS_AINSEL_SHIFT 12
#define RP1_ADC_TEMPERATURE     4
#define RP1_ADC_VREF_MILLIVOLTS 3300
#endif

#define MAP_LENGTH              0x4000

//
// The revision code of a board (the new style: bit 23 set) names its
// processor in bits 12 to 15.
//

#define BOARD_PROCESSOR(Revision)   (((Revision) >> 12) & 0xF)
#define BOARD_BCM2836               1
#define BOARD_BCM2837               2

typedef enum _SENSOR_SOURCE {
    SourceTsens,
    SourceAvs2711,
    SourceAvs2712,
    SourceRp1Adc,
    SourceRp1Fan,
    SourceSimulatedTemperature,
    SourceSimulatedFan
} SENSOR_SOURCE;

typedef struct _SENSOR {
    SENSOR_SOURCE Source;
    ULONG Kind;
    PWSTR Name;
    PUCHAR Registers;
    LONG Offset;                    // thousandths of a degree at a reading of 0
    LONG Slope;                     // thousandths of a degree for each count
} SENSOR, *PSENSOR;

typedef struct _DEVICE_EXTENSION {
    WMILIB_CONTEXT WmiLib;
    CM_BCMSOUND_DEVICE_DATA Board;
    BOOLEAN BoardFound;
    ULONG Count;
    ULONG TemperatureCount;
    SENSOR Sensor[PIXPTHERM_MAXIMUM_SENSORS];
    KSPIN_LOCK AdcLock;
    LARGE_INTEGER Start;
} DEVICE_EXTENSION, *PDEVICE_EXTENSION;

//
// MSAcpi_ThermalZoneTemperature of root\wmi, as wmicore.mof declares it: the
// temperatures in tenths of a kelvin.
//

static GUID ThermalZoneGuid =
    { 0xA1BC18C0, 0xA7C8, 0x11D1, { 0xBF, 0x3C, 0x00, 0xA0, 0xC9, 0x06, 0x29, 0x10 } };

typedef struct _THERMAL_ZONE_DATA {
    ULONG ThermalStamp;
    ULONG ThermalConstant1;
    ULONG ThermalConstant2;
    ULONG Reserved;
    ULONG SamplingPeriod;
    ULONG CurrentTemperature;
    ULONG PassiveTripPoint;
    ULONG CriticalTripPoint;
    ULONG ActiveTripPointCount;
    ULONG ActiveTripPoint[10];
} THERMAL_ZONE_DATA, *PTHERMAL_ZONE_DATA;

static WMIGUIDREGINFO ThermGuidList[] = {
    { &ThermalZoneGuid, 1, 0 }
};

static UNICODE_STRING ThermRegistryPath;

NTSTATUS
DriverEntry (
    IN PDRIVER_OBJECT DriverObject,
    IN PUNICODE_STRING RegistryPath
    );

//
// The board, from the audio node of the configuration tree (the firmware
// writes the revision code, the address of the peripherals and the kind of
// chip there: bcmsoundhw.h).
//

static NTSTATUS
ThermSaveBoard (
    IN PWSTR ValueName,
    IN ULONG ValueType,
    IN PVOID ValueData,
    IN ULONG ValueLength,
    IN PVOID Context,
    IN PVOID EntryContext
    )
{
    PDEVICE_EXTENSION Extension = Context;
    PCM_PARTIAL_RESOURCE_LIST List;
    PCM_PARTIAL_RESOURCE_DESCRIPTOR Partial;

    UNREFERENCED_PARAMETER(ValueName);
    UNREFERENCED_PARAMETER(EntryContext);

    if ((ValueType != REG_BINARY && ValueType != REG_FULL_RESOURCE_DESCRIPTOR) ||
        ValueLength < sizeof(CM_FULL_RESOURCE_DESCRIPTOR)) {
        return STATUS_SUCCESS;
    }

    List = &((PCM_FULL_RESOURCE_DESCRIPTOR)ValueData)->PartialResourceList;
    if (List->Count == 0) {
        return STATUS_SUCCESS;
    }

    Partial = &List->PartialDescriptors[List->Count - 1];
    if (Partial->Type == CmResourceTypeDeviceSpecific &&
        Partial->u.DeviceSpecificData.DataSize >= sizeof(CM_BCMSOUND_DEVICE_DATA) &&
        (PUCHAR)(Partial + 1) + sizeof(CM_BCMSOUND_DEVICE_DATA) <= (PUCHAR)ValueData + ValueLength) {
        RtlCopyMemory(&Extension->Board, Partial + 1, sizeof(CM_BCMSOUND_DEVICE_DATA));
        Extension->BoardFound = TRUE;
    }

    return STATUS_SUCCESS;
}

static VOID
ThermFindBoard (
    IN PDEVICE_EXTENSION Extension
    )
{
    WCHAR Path[] = L"\\Registry\\Machine\\Hardware\\Description\\System\\MultifunctionAdapter\\0\\AudioController\\#";
    RTL_QUERY_REGISTRY_TABLE QueryTable[2];
    PWCHAR Mark = wcschr(Path, L'#');
    ULONG Controller;

    for (Controller = 0; Controller < 4 && !Extension->BoardFound; Controller += 1) {
        *Mark = (WCHAR)(L'0' + Controller);
        RtlZeroMemory(QueryTable, sizeof(QueryTable));
        QueryTable[0].QueryRoutine = ThermSaveBoard;
        QueryTable[0].Name = L"Configuration Data";
        QueryTable[0].DefaultType = REG_NONE;
        if (!NT_SUCCESS(RtlQueryRegistryValues(RTL_REGISTRY_ABSOLUTE, Path, QueryTable, Extension, NULL))) {
            break;
        }
    }
}

static PUCHAR
ThermMap (
    IN ULONGLONG Physical
    )
{
    PHYSICAL_ADDRESS Address;

    Address.QuadPart = (LONGLONG)Physical;
    return MmMapIoSpace(Address, MAP_LENGTH, MmNonCached);
}

static VOID
ThermAdd (
    IN PDEVICE_EXTENSION Extension,
    IN SENSOR_SOURCE Source,
    IN ULONG Kind,
    IN PWSTR Name,
    IN PUCHAR Registers,
    IN LONG Offset,
    IN LONG Slope
    )
{
    PSENSOR Sensor;

    if (Extension->Count >= PIXPTHERM_MAXIMUM_SENSORS ||
        (Registers == NULL && Source != SourceSimulatedTemperature && Source != SourceSimulatedFan)) {
        return;
    }

    Sensor = &Extension->Sensor[Extension->Count];
    Sensor->Source = Source;
    Sensor->Kind = Kind;
    Sensor->Name = Name;
    Sensor->Registers = Registers;
    Sensor->Offset = Offset;
    Sensor->Slope = Slope;
    Extension->Count += 1;
}

static VOID
ThermFindSensors (
    IN PDEVICE_EXTENSION Extension,
    IN BOOLEAN Simulate
    )

/*++

Routine Description:

    The sensors of this board, temperatures first (the instances of the WMI
    class are the temperatures, in this order).

--*/

{
    ULONG Flags = Extension->Board.Flags;
    ULONG Index;

    if (Extension->BoardFound && (Flags & BCMSOUND_EMULATED) == 0) {
        if ((Flags & BCMSOUND_BCM2712) != 0) {
#if defined(_WIN64)
            PUCHAR Rp1Adc = ThermMap(RP1_PHYSICAL + RP1_ADC);
            PUCHAR Rp1Pwm = ThermMap(RP1_PHYSICAL + RP1_PWM1);

            ThermAdd(Extension, SourceAvs2712, PIXPTHERM_TEMPERATURE, L"Processor (BCM2712)",
                     ThermMap(BCM2712_AVS_PHYSICAL), 450000, -550);
            ThermAdd(Extension, SourceRp1Adc, PIXPTHERM_TEMPERATURE, L"I/O controller (RP1)", Rp1Adc, 0, 0);
            ThermAdd(Extension, SourceRp1Fan, PIXPTHERM_FAN_SPEED, L"Fan", Rp1Pwm, 0, 0);
#endif
        } else if ((Flags & BCMSOUND_BCM2711) != 0) {
            ThermAdd(Extension, SourceAvs2711, PIXPTHERM_TEMPERATURE, L"Processor (BCM2711)",
                     ThermMap(BCM2711_AVS_PHYSICAL), 410040, -487);
        } else if (Extension->Board.PeripheralBase != 0) {

            //
            // The sensor of the BCM283x: the same slope for all, an offset by
            // the chip (the values of the thermal zones of their device trees).
            //

            LONG Offset = BOARD_PROCESSOR(Extension->Board.BoardRevision) == BOARD_BCM2836 ? 407000 : 412000;
            PWSTR Name = BOARD_PROCESSOR(Extension->Board.BoardRevision) == BOARD_BCM2836 ?
                         L"Processor (BCM2836)" : L"Processor (BCM2837)";

            ThermAdd(Extension, SourceTsens, PIXPTHERM_TEMPERATURE, Name,
                     ThermMap((ULONGLONG)Extension->Board.PeripheralBase + TSENS_OFFSET), Offset, -538);
        }
    }

    if (Simulate && Extension->Count == 0) {
        ThermAdd(Extension, SourceSimulatedTemperature, PIXPTHERM_TEMPERATURE, L"Processor (simulated)", NULL, 0, 0);
        ThermAdd(Extension, SourceSimulatedTemperature, PIXPTHERM_TEMPERATURE, L"I/O controller (simulated)", NULL, 0, 0);
        ThermAdd(Extension, SourceSimulatedFan, PIXPTHERM_FAN_SPEED, L"Fan (simulated)", NULL, 0, 0);
    }

    Extension->TemperatureCount = 0;
    for (Index = 0; Index < Extension->Count; Index += 1) {
        if (Extension->Sensor[Index].Kind == PIXPTHERM_TEMPERATURE) {
            Extension->TemperatureCount += 1;
        }
    }
}

static BOOLEAN
ThermRead (
    IN PDEVICE_EXTENSION Extension,
    IN ULONG Index,
    OUT PLONG Value
    )

/*++

Routine Description:

    One sensor read now. FALSE when it gave no valid reading.

--*/

{
    PSENSOR Sensor = &Extension->Sensor[Index];
    ULONG Raw;

    switch (Sensor->Source) {
    case SourceTsens:
        Raw = READ_REGISTER_ULONG((PULONG)(Sensor->Registers + TSENS_STATUS));
        if ((Raw & TSENS_VALID) == 0) {
            return FALSE;
        }

        *Value = Sensor->Offset + Sensor->Slope * (LONG)(Raw & TSENS_DATA_MASK);
        return TRUE;

    case SourceAvs2711:
    case SourceAvs2712:
        Raw = READ_REGISTER_ULONG((PULONG)(Sensor->Registers + AVS_TEMP_STATUS));
        if ((Raw & AVS_VALID_MASK) == 0) {
            return FALSE;
        }

        *Value = Sensor->Offset + Sensor->Slope * (LONG)(Raw & AVS_DATA_MASK);
        return TRUE;

#if defined(_WIN64)
    case SourceRp1Adc: {

        //
        // One conversion of the temperature channel: the sensor on, the
        // channel chosen, a single start, the result when the converter is
        // ready. T = 27 - (V - 0.706) / 0.001721.
        //

        PUCHAR Adc = Sensor->Registers;
        KIRQL OldIrql;
        ULONG Tries;
        LONG Millivolts;
        BOOLEAN Ok = FALSE;

        KeAcquireSpinLock(&Extension->AdcLock, &OldIrql);
        WRITE_REGISTER_ULONG((PULONG)(Adc + RP1_SET_ALIAS + RP1_ADC_CS), RP1_ADC_CS_EN | RP1_ADC_CS_TS_EN);
        WRITE_REGISTER_ULONG((PULONG)(Adc + RP1_CLEAR_ALIAS + RP1_ADC_CS), RP1_ADC_CS_AINSEL_MASK);
        WRITE_REGISTER_ULONG((PULONG)(Adc + RP1_SET_ALIAS + RP1_ADC_CS),
                             RP1_ADC_TEMPERATURE << RP1_ADC_CS_AINSEL_SHIFT);
        WRITE_REGISTER_ULONG((PULONG)(Adc + RP1_SET_ALIAS + RP1_ADC_CS), RP1_ADC_CS_START_ONCE);
        for (Tries = 0; Tries < 100; Tries += 1) {
            Raw = READ_REGISTER_ULONG((PULONG)(Adc + RP1_ADC_CS));
            if ((Raw & RP1_ADC_CS_READY) != 0) {
                Ok = (BOOLEAN)((Raw & RP1_ADC_CS_ERR) == 0);
                break;
            }

            KeStallExecutionProcessor(5);
        }

        Raw = READ_REGISTER_ULONG((PULONG)(Adc + RP1_ADC_RESULT)) & 0xFFF;
        KeReleaseSpinLock(&Extension->AdcLock, OldIrql);
        if (!Ok) {
            return FALSE;
        }

        Millivolts = (LONG)((RP1_ADC_VREF_MILLIVOLTS * Raw) / 0xFFF);
        *Value = 27000 - ((Millivolts - 706) * 1000000) / 1721;
        return TRUE;
    }

    case SourceRp1Fan:

        //
        // The block counts the pulses of the fan itself: the word is the
        // speed. A stopped fan, or a board without one, reads 0.
        //

        *Value = (LONG)READ_REGISTER_ULONG((PULONG)(Sensor->Registers + RP1_PWM1_FAN_SPEED));
        return TRUE;
#endif

    case SourceSimulatedTemperature:
    case SourceSimulatedFan: {

        //
        // A slow sawtooth, each sensor out of step with the others.
        //

        LARGE_INTEGER Now;
        LONG Seconds;
        LONG Phase;

        KeQuerySystemTime(&Now);
        Seconds = (LONG)((Now.QuadPart - Extension->Start.QuadPart) / 10000000);
        Phase = (Seconds + (LONG)Index * 37) % 240;
        if (Phase > 120) {
            Phase = 240 - Phase;
        }

        if (Sensor->Source == SourceSimulatedFan) {
            *Value = Phase < 30 ? 0 : 1800 + Phase * 25;
        } else {
            *Value = 38000 + (LONG)Index * 4000 + Phase * 250;
        }

        return TRUE;
    }

    default:
        return FALSE;
    }
}

static VOID
ThermReadAll (
    IN PDEVICE_EXTENSION Extension,
    OUT PPIXPTHERM_READING Reading
    )
{
    ULONG Index;

    RtlZeroMemory(Reading, sizeof(PIXPTHERM_READING));
    Reading->Version = PIXPTHERM_VERSION;
    Reading->Count = Extension->Count;
    for (Index = 0; Index < Extension->Count; Index += 1) {
        PPIXPTHERM_SENSOR Out = &Reading->Sensor[Index];
        LONG Value = 0;

        Out->Kind = Extension->Sensor[Index].Kind;
        Out->Valid = ThermRead(Extension, Index, &Value);
        Out->Value = Value;
        wcsncpy(Out->Name, Extension->Sensor[Index].Name, PIXPTHERM_NAME_LENGTH - 1);
    }
}

//
// WMI.
//

static NTSTATUS
ThermQueryWmiRegInfo (
    IN PDEVICE_OBJECT DeviceObject,
    OUT PULONG RegFlags,
    OUT PUNICODE_STRING InstanceName,
    OUT PUNICODE_STRING *RegistryPath,
    OUT PUNICODE_STRING MofResourceName,
    OUT PDEVICE_OBJECT *Pdo
    )
{
    static const WCHAR BaseName[] = L"PixpThermalZone";

    UNREFERENCED_PARAMETER(DeviceObject);
    UNREFERENCED_PARAMETER(MofResourceName);
    UNREFERENCED_PARAMETER(Pdo);

    //
    // The instances are named PixpThermalZone_0 and on; the class is one of
    // wmicore.mof, so the driver brings no description of its own.
    //

    *RegFlags = WMIREG_FLAG_INSTANCE_BASENAME;
    *RegistryPath = &ThermRegistryPath;

    //
    // (WMI frees the name: of the pool)
    //

    InstanceName->Buffer = ExAllocatePoolWithTag(PagedPool, sizeof(BaseName), 'rhTP');
    if (InstanceName->Buffer == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    RtlCopyMemory(InstanceName->Buffer, BaseName, sizeof(BaseName));
    InstanceName->Length = sizeof(BaseName) - sizeof(WCHAR);
    InstanceName->MaximumLength = sizeof(BaseName);
    return STATUS_SUCCESS;
}

static NTSTATUS
ThermQueryWmiDataBlock (
    IN PDEVICE_OBJECT DeviceObject,
    IN PIRP Irp,
    IN ULONG GuidIndex,
    IN ULONG InstanceIndex,
    IN ULONG InstanceCount,
    IN OUT PULONG InstanceLengthArray,
    IN ULONG BufferAvail,
    OUT PUCHAR Buffer
    )
{
    PDEVICE_EXTENSION Extension = DeviceObject->DeviceExtension;
    ULONG Needed = 0;
    NTSTATUS Status = STATUS_WMI_GUID_NOT_FOUND;
    ULONG Instance;

    if (GuidIndex == 0) {
        if (InstanceIndex + InstanceCount > Extension->TemperatureCount) {
            Status = STATUS_WMI_INSTANCE_NOT_FOUND;
        } else {
            Needed = InstanceCount * ((sizeof(THERMAL_ZONE_DATA) + 7) & ~7);
            if (BufferAvail < Needed) {
                Status = STATUS_BUFFER_TOO_SMALL;
            } else {
                for (Instance = 0; Instance < InstanceCount; Instance += 1) {
                    PTHERMAL_ZONE_DATA Zone = (PTHERMAL_ZONE_DATA)(Buffer + Instance * ((sizeof(THERMAL_ZONE_DATA) + 7) & ~7));
                    ULONG Wanted = InstanceIndex + Instance;
                    ULONG Index;
                    ULONG Seen = 0;
                    LONG Value = 0;

                    RtlZeroMemory(Zone, sizeof(THERMAL_ZONE_DATA));
                    for (Index = 0; Index < Extension->Count; Index += 1) {
                        if (Extension->Sensor[Index].Kind != PIXPTHERM_TEMPERATURE) {
                            continue;
                        }

                        if (Seen == Wanted) {
                            if (ThermRead(Extension, Index, &Value)) {

                                //
                                // Tenths of a kelvin: 0 degrees are 2731.5.
                                //

                                Zone->CurrentTemperature = (ULONG)((Value + 273150 + 50) / 100);
                            }

                            break;
                        }

                        Seen += 1;
                    }

                    Zone->SamplingPeriod = 20;                  // tenths of a second
                    Zone->CriticalTripPoint = (85000 + 273150) / 100;
                    InstanceLengthArray[Instance] = sizeof(THERMAL_ZONE_DATA);
                }

                Status = STATUS_SUCCESS;
            }
        }
    }

    return WmiCompleteRequest(DeviceObject, Irp, Status, Needed, IO_NO_INCREMENT);
}

static NTSTATUS
ThermSystemControl (
    IN PDEVICE_OBJECT DeviceObject,
    IN PIRP Irp
    )
{
    PDEVICE_EXTENSION Extension = DeviceObject->DeviceExtension;
    SYSCTL_IRP_DISPOSITION Disposition;
    NTSTATUS Status;

    Status = WmiSystemControl(&Extension->WmiLib, DeviceObject, Irp, &Disposition);
    switch (Disposition) {
    case IrpProcessed:
        break;

    case IrpNotCompleted:
        IoCompleteRequest(Irp, IO_NO_INCREMENT);
        break;

    default:
        Status = Irp->IoStatus.Status;
        IoCompleteRequest(Irp, IO_NO_INCREMENT);
        break;
    }

    return Status;
}

//
// The device.
//

static NTSTATUS
ThermCreateClose (
    IN PDEVICE_OBJECT DeviceObject,
    IN PIRP Irp
    )
{
    UNREFERENCED_PARAMETER(DeviceObject);

    Irp->IoStatus.Status = STATUS_SUCCESS;
    Irp->IoStatus.Information = 0;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return STATUS_SUCCESS;
}

static NTSTATUS
ThermDeviceControl (
    IN PDEVICE_OBJECT DeviceObject,
    IN PIRP Irp
    )
{
    PIO_STACK_LOCATION Stack = IoGetCurrentIrpStackLocation(Irp);
    NTSTATUS Status = STATUS_INVALID_DEVICE_REQUEST;
    ULONG Information = 0;

    if (Stack->Parameters.DeviceIoControl.IoControlCode == IOCTL_PIXPTHERM_READ) {
        if (Stack->Parameters.DeviceIoControl.OutputBufferLength < sizeof(PIXPTHERM_READING)) {
            Status = STATUS_BUFFER_TOO_SMALL;
        } else {
            ThermReadAll(DeviceObject->DeviceExtension, Irp->AssociatedIrp.SystemBuffer);
            Information = sizeof(PIXPTHERM_READING);
            Status = STATUS_SUCCESS;
        }
    }

    Irp->IoStatus.Status = Status;
    Irp->IoStatus.Information = Information;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return Status;
}

NTSTATUS
DriverEntry (
    IN PDRIVER_OBJECT DriverObject,
    IN PUNICODE_STRING RegistryPath
    )
{
    UNICODE_STRING DeviceName;
    UNICODE_STRING LinkName;
    PDEVICE_OBJECT DeviceObject;
    PDEVICE_EXTENSION Extension;
    RTL_QUERY_REGISTRY_TABLE QueryTable[2];
    ULONG Simulate = 0;
    ULONG Zero = 0;
    NTSTATUS Status;

    ThermRegistryPath.MaximumLength = RegistryPath->Length + sizeof(WCHAR);
    ThermRegistryPath.Buffer = ExAllocatePoolWithTag(PagedPool, ThermRegistryPath.MaximumLength, 'rhTP');
    if (ThermRegistryPath.Buffer == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    RtlCopyUnicodeString(&ThermRegistryPath, RegistryPath);
    ThermRegistryPath.Buffer[ThermRegistryPath.Length / sizeof(WCHAR)] = 0;

    RtlInitUnicodeString(&DeviceName, PIXPTHERM_DEVICE_NAME);
    Status = IoCreateDevice(DriverObject, sizeof(DEVICE_EXTENSION), &DeviceName, FILE_DEVICE_UNKNOWN, 0, FALSE,
                            &DeviceObject);
    if (!NT_SUCCESS(Status)) {
        return Status;
    }

    Extension = DeviceObject->DeviceExtension;
    RtlZeroMemory(Extension, sizeof(DEVICE_EXTENSION));
    KeInitializeSpinLock(&Extension->AdcLock);
    KeQuerySystemTime(&Extension->Start);

    RtlZeroMemory(QueryTable, sizeof(QueryTable));
    QueryTable[0].Flags = RTL_QUERY_REGISTRY_DIRECT | RTL_QUERY_REGISTRY_SUBKEY;
    QueryTable[0].Name = L"Parameters";
    RtlQueryRegistryValues(RTL_REGISTRY_ABSOLUTE, ThermRegistryPath.Buffer, QueryTable, NULL, NULL);
    RtlZeroMemory(QueryTable, sizeof(QueryTable));
    QueryTable[0].Flags = RTL_QUERY_REGISTRY_DIRECT;
    QueryTable[0].Name = L"Simulate";
    QueryTable[0].EntryContext = &Simulate;
    QueryTable[0].DefaultType = REG_DWORD;
    QueryTable[0].DefaultData = &Zero;
    QueryTable[0].DefaultLength = sizeof(ULONG);
    {
        WCHAR Path[260];

        if (ThermRegistryPath.Length + sizeof(L"\\Parameters") <= sizeof(Path)) {
            wcscpy(Path, ThermRegistryPath.Buffer);
            wcscat(Path, L"\\Parameters");
            RtlQueryRegistryValues(RTL_REGISTRY_ABSOLUTE, Path, QueryTable, NULL, NULL);
        }
    }

    ThermFindBoard(Extension);
    ThermFindSensors(Extension, (BOOLEAN)(Simulate == 1));

    RtlInitUnicodeString(&LinkName, PIXPTHERM_LINK_NAME);
    Status = IoCreateSymbolicLink(&LinkName, &DeviceName);
    if (!NT_SUCCESS(Status)) {
        IoDeleteDevice(DeviceObject);
        return Status;
    }

    DriverObject->MajorFunction[IRP_MJ_CREATE] = ThermCreateClose;
    DriverObject->MajorFunction[IRP_MJ_CLOSE] = ThermCreateClose;
    DriverObject->MajorFunction[IRP_MJ_DEVICE_CONTROL] = ThermDeviceControl;
    DriverObject->MajorFunction[IRP_MJ_SYSTEM_CONTROL] = ThermSystemControl;

    //
    // WMI: the thermal zone class with as many instances as temperatures.
    // With none the class is not registered at all.
    //

    if (Extension->TemperatureCount != 0) {
        ThermGuidList[0].InstanceCount = Extension->TemperatureCount;
        Extension->WmiLib.GuidCount = 1;
        Extension->WmiLib.GuidList = ThermGuidList;
        Extension->WmiLib.QueryWmiRegInfo = ThermQueryWmiRegInfo;
        Extension->WmiLib.QueryWmiDataBlock = ThermQueryWmiDataBlock;
        IoWMIRegistrationControl(DeviceObject, WMIREG_ACTION_REGISTER);
    }

    DeviceObject->Flags &= ~DO_DEVICE_INITIALIZING;
    return STATUS_SUCCESS;
}
