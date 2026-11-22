/*++

Module Name:

    armpnp.c

Abstract:

    The HAL as a Plug and Play driver, as the HAL of x86 is one
    (halx86\i386\ixpnpdrv.c): the kernel calls HalInitPnpDriver from
    IoInitSystem, the HAL makes itself a driver (IoCreateDriver), reports a
    device of its own (IoReportDetectedDevice) and enumerates under it the
    devices of the Pi's internal bus that NT 5 starts through Plug and Play.
    The x86 HAL enumerates the PCI root there; the Pi has no enumerable bus
    for its own devices, which the ARC firmware describes in the
    configuration tree instead, as on Jazz.

    The device enumerated is the SD card's controller: the ScsiAdapter of
    the configuration tree, whose configuration data is the resource list of
    the controller (its interrupt, its registers and the VideoCore mailbox).
    NT 5's scsiport takes an adapter of the Internal bus only from Plug and
    Play (it does no detection on that bus), so the card's miniport
    (bcmemmc) is handed its resources through this device: they are its
    boot configuration and its requirements, fixed, on the Internal bus.
    Its hardware identifiers are ARC\<the controller's identifier> and
    ARC\ScsiAdapter, which the CriticalDeviceDatabase binds to the miniport.

    The HAL's device translates the interrupts of its children as
    HalGetInterruptVector does for the Internal bus (the translator
    interface of Plug and Play): the interrupt controller's number at the
    bus's level, as a system vector and IRQL. Memory needs no translation:
    the Internal bus addresses are physical addresses.

Environment:

    Kernel mode only.

--*/

#include "halp.h"
#include <stdio.h>
#include <initguid.h>
#include <wdmguid.h>

#ifndef IO_NO_INCREMENT
#define IO_NO_INCREMENT 0                   // (ntddk.h's, which nthal.h lacks)
#endif

//
// The extensions of the HAL's device (the FDO, on the device it reports)
// and of the devices it enumerates (the PDOs).
//

typedef enum _HALP_EXTENSION_TYPE {
    HalpFdoExtension = 0x48464430,
    HalpPdoExtension = 0x48504430
} HALP_EXTENSION_TYPE;

typedef struct _HALP_PDO_EXTENSION {
    HALP_EXTENSION_TYPE Type;
    PDEVICE_OBJECT Self;
    struct _HALP_PDO_EXTENSION *Next;
    PCWSTR Name;                            // the ARC type: ScsiAdapter
    ULONG Key;                              // the key of the component among those of its type
    BOOLEAN Unique;                         // its instance is its key, the same at every start
    BOOLEAN Raw;                            // it needs no driver: started as it is
    PCWSTR Text;                            // what it is, until an INF names it
    WCHAR Identifier[32];                   // the component's identifier
    ULONG Count;                            // the resources: memory and interrupts
    CM_PARTIAL_RESOURCE_DESCRIPTOR Resources[4];
} HALP_PDO_EXTENSION, *PHALP_PDO_EXTENSION;

typedef struct _HALP_FDO_EXTENSION {
    HALP_EXTENSION_TYPE Type;
    PDEVICE_OBJECT Self;
    PDEVICE_OBJECT AttachedDevice;
    PHALP_PDO_EXTENSION Children;
} HALP_FDO_EXTENSION, *PHALP_FDO_EXTENSION;

#define ARC_HAL_DRIVER_NAME L"\\Driver\\ARC_HAL"

NTSTATUS
HaliInitPnpDriver (
    VOID
    );

NTSTATUS
HalpDriverEntry (
    IN PDRIVER_OBJECT DriverObject,
    IN PUNICODE_STRING RegistryPath
    );

NTSTATUS
HalpAddDevice (
    IN PDRIVER_OBJECT DriverObject,
    IN PDEVICE_OBJECT PhysicalDeviceObject
    );

NTSTATUS
HalpDispatchPnp (
    IN PDEVICE_OBJECT DeviceObject,
    IN PIRP Irp
    );

NTSTATUS
HalpDispatchPower (
    IN PDEVICE_OBJECT DeviceObject,
    IN PIRP Irp
    );

NTSTATUS
HalpDispatchSystemControl (
    IN PDEVICE_OBJECT DeviceObject,
    IN PIRP Irp
    );

#ifdef ALLOC_PRAGMA
#pragma alloc_text(PAGE, HaliInitPnpDriver)
#pragma alloc_text(PAGE, HalpDriverEntry)
#pragma alloc_text(PAGE, HalpAddDevice)
#pragma alloc_text(PAGE, HalpDispatchPnp)
#pragma alloc_text(PAGE, HalpDispatchSystemControl)
#endif

PDRIVER_OBJECT HalpDriverObject;
PLOADER_PARAMETER_BLOCK HalpLoaderBlock;

NTSTATUS
HaliInitPnpDriver (
    VOID
    )

/*++

Routine Description:

    This routine makes the HAL a Plug and Play driver, which enumerates the
    devices of the internal bus that NT 5 starts through Plug and Play.

--*/

{
    UNICODE_STRING DriverName;

    PAGED_CODE();

    RtlInitUnicodeString(&DriverName, ARC_HAL_DRIVER_NAME);
    return IoCreateDriver(&DriverName, HalpDriverEntry);
}

NTSTATUS
HalpDriverEntry (
    IN PDRIVER_OBJECT DriverObject,
    IN PUNICODE_STRING RegistryPath
    )

/*++

Routine Description:

    This is the entry of the HAL's driver (IoCreateDriver): its dispatch
    routines, and its device, which it reports and adds itself.

--*/

{
    PDEVICE_OBJECT DetectedDevice = NULL;
    NTSTATUS Status;

    UNREFERENCED_PARAMETER(RegistryPath);
    PAGED_CODE();

    HalpDriverObject = DriverObject;
    DriverObject->DriverExtension->AddDevice = HalpAddDevice;
    DriverObject->MajorFunction[IRP_MJ_PNP] = HalpDispatchPnp;
    DriverObject->MajorFunction[IRP_MJ_POWER] = HalpDispatchPower;
    DriverObject->MajorFunction[IRP_MJ_SYSTEM_CONTROL] = HalpDispatchSystemControl;

    Status = IoReportDetectedDevice(DriverObject,
                                    InterfaceTypeUndefined,
                                    (ULONG)-1,
                                    (ULONG)-1,
                                    NULL,
                                    NULL,
                                    FALSE,
                                    &DetectedDevice);

    if (!NT_SUCCESS(Status)) {
        return Status;
    }

    //
    // The identifier of the computer, which the INF of the HAL names
    // (the class Computer: the HAL of a PC is told its own by setup).
    //

    {
        static WCHAR HardwareId[] = L"raspi_mp\0";
        UNICODE_STRING KeyName;
        UNICODE_STRING ValueName;
        OBJECT_ATTRIBUTES Attributes;
        HANDLE Key;

        //
        // (the key of the instance, where the identifiers of a device of the
        // root are kept: the first, and only, device the HAL reports)
        //

        RtlInitUnicodeString(&KeyName,
                             L"\\Registry\\Machine\\System\\CurrentControlSet\\Enum\\Root\\ARC_HAL\\0000");

        InitializeObjectAttributes(&Attributes, &KeyName, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
        if (NT_SUCCESS(ZwOpenKey(&Key, KEY_SET_VALUE, &Attributes))) {
            RtlInitUnicodeString(&ValueName, L"HardwareID");
            ZwSetValueKey(Key, &ValueName, 0, REG_MULTI_SZ, HardwareId, sizeof(HardwareId));
            ZwClose(Key);
        }
    }

    return HalpAddDevice(DriverObject, DetectedDevice);
}

static VOID
HalpAddChild (
    IN PHALP_FDO_EXTENSION FdoExtension,
    IN CONFIGURATION_CLASS Class,
    IN CONFIGURATION_TYPE Type,
    IN PCWSTR Name,
    IN PULONG Key OPTIONAL,
    IN PCWSTR Text,
    IN BOOLEAN Resources,
    IN BOOLEAN Raw
    )

/*++

Routine Description:

    This function enumerates a component of the configuration tree as a
    device of the HAL's: a PDO with the component's identifier and the
    memory and interrupt resources of its configuration data. With a key it
    is the component of that key, and its instance is the key (a network
    controller: the Ethernet controller is 0 and the wireless one is 1, by
    the firmware), so that what is installed for it finds it again.

    Without resources the device has none of its own (a processor; the
    keyboard and the pointer, whose controller is the USB host that the
    port driver finds and maps itself, and which the network controller
    behind it names too: two devices with the same registers would be in
    conflict). A raw device is started with no driver (a processor, the
    display and the sound, whose drivers are not Plug and Play drivers and
    find them in the hardware description).

--*/

{
    PCONFIGURATION_COMPONENT_DATA Component;
    PCM_PARTIAL_RESOURCE_LIST List;
    PHALP_PDO_EXTENSION Extension;
    PDEVICE_OBJECT Pdo;
    ULONG Index;
    PCHAR Identifier;

    if ((HalpLoaderBlock == NULL) || (HalpLoaderBlock->ConfigurationRoot == NULL)) {
        return;
    }

    Component = KeFindConfigurationEntry(HalpLoaderBlock->ConfigurationRoot, Class, Type, Key);
    if ((Component == NULL) || (Resources && (Component->ConfigurationData == NULL))) {
        return;
    }

    if (!NT_SUCCESS(IoCreateDevice(HalpDriverObject,
                                   sizeof(HALP_PDO_EXTENSION),
                                   NULL,
                                   FILE_DEVICE_CONTROLLER,
                                   FILE_AUTOGENERATED_DEVICE_NAME,
                                   FALSE,
                                   &Pdo))) {
        return;
    }

    Extension = (PHALP_PDO_EXTENSION)Pdo->DeviceExtension;
    RtlZeroMemory(Extension, sizeof(HALP_PDO_EXTENSION));
    Extension->Type = HalpPdoExtension;
    Extension->Self = Pdo;
    Extension->Name = Name;
    Extension->Text = Text;
    Extension->Raw = Raw;
    if (Key != NULL) {
        Extension->Key = *Key;
        Extension->Unique = TRUE;
    }

    Identifier = Component->ComponentEntry.Identifier;
    for (Index = 0;
         (Identifier != NULL) && (Identifier[Index] != 0) &&
         (Index < sizeof(Extension->Identifier) / sizeof(WCHAR) - 1);
         Index += 1) {
        //
        // (no space or comma in an identifier of Plug and Play)
        //

        Extension->Identifier[Index] =
            ((Identifier[Index] <= ' ') || (Identifier[Index] == ',')) ? L'_' : (WCHAR)Identifier[Index];
    }

    List = (PCM_PARTIAL_RESOURCE_LIST)Component->ConfigurationData;
    for (Index = 0; Resources && (Index < List->Count); Index += 1) {
        if (((List->PartialDescriptors[Index].Type == CmResourceTypeMemory) ||
             (List->PartialDescriptors[Index].Type == CmResourceTypeInterrupt)) &&
            (Extension->Count < sizeof(Extension->Resources) / sizeof(Extension->Resources[0]))) {
            Extension->Resources[Extension->Count] = List->PartialDescriptors[Index];
            //
            // (exclusive to the device, but an interrupt the firmware calls shared:
            // the line of the EMMC and the EMMC2 of a BCM2711, which the SD card's
            // adapter and the wireless controller both have)
            //

            if ((List->PartialDescriptors[Index].Type != CmResourceTypeInterrupt) ||
                (List->PartialDescriptors[Index].ShareDisposition != CmResourceShareShared)) {
                Extension->Resources[Extension->Count].ShareDisposition = CmResourceShareDeviceExclusive;
            }

            Extension->Count += 1;
        }
    }

    Pdo->Flags &= ~DO_DEVICE_INITIALIZING;
    Extension->Next = FdoExtension->Children;
    FdoExtension->Children = Extension;
}

NTSTATUS
HalpAddDevice (
    IN PDRIVER_OBJECT DriverObject,
    IN PDEVICE_OBJECT PhysicalDeviceObject
    )

/*++

Routine Description:

    This routine makes the HAL's device (its FDO) on the device it reported,
    and the devices it enumerates.

--*/

{
    PHALP_FDO_EXTENSION Extension;
    PDEVICE_OBJECT Fdo;
    NTSTATUS Status;
    ULONG Key;

    PAGED_CODE();

    Status = IoCreateDevice(DriverObject,
                            sizeof(HALP_FDO_EXTENSION),
                            NULL,
                            FILE_DEVICE_BUS_EXTENDER,
                            0,
                            FALSE,
                            &Fdo);

    if (!NT_SUCCESS(Status)) {
        return Status;
    }

    Extension = (PHALP_FDO_EXTENSION)Fdo->DeviceExtension;
    RtlZeroMemory(Extension, sizeof(HALP_FDO_EXTENSION));
    Extension->Type = HalpFdoExtension;
    Extension->Self = Fdo;
    Extension->AttachedDevice = IoAttachDeviceToDeviceStack(Fdo, PhysicalDeviceObject);
    if (Extension->AttachedDevice == NULL) {
        IoDeleteDevice(Fdo);
        return STATUS_NO_SUCH_DEVICE;
    }

    Fdo->Flags &= ~DO_DEVICE_INITIALIZING;

    //
    // The devices of the configuration tree started through Plug and Play.
    //

    HalpAddChild(Extension, AdapterClass, ScsiAdapter, L"ScsiAdapter", NULL, L"SD host controller", TRUE, FALSE);

    //
    // The network controllers: NDIS starts a miniport on a device of Plug
    // and Play alone, and takes its interrupt and its registers from the
    // resources of that device.
    //

    for (Key = 0; Key < 2; Key += 1) {
        HalpAddChild(Extension, ControllerClass, NetworkController, L"NetworkController", &Key,
                     Key == 0 ? L"Raspberry Pi Ethernet" : L"Raspberry Pi Wireless LAN", TRUE, FALSE);
    }

    //
    // The keyboard and the pointer: the devices the port driver of the USB
    // host (bcmusb) is the function driver of, under the keyboard and the
    // mouse class drivers. The sound and the processors: devices of their
    // classes with no driver of Plug and Play. (Not the display: the miniport
    // is not one of Plug and Play yet; GAPS.md.)
    //

    HalpAddChild(Extension, ControllerClass, KeyboardController, L"KeyboardController", NULL,
                 L"USB keyboard", FALSE, FALSE);

    HalpAddChild(Extension, ControllerClass, PointerController, L"PointerController", NULL,
                 L"USB mouse", FALSE, FALSE);

    HalpAddChild(Extension, ControllerClass, AudioController, L"AudioController", NULL,
                 L"Sound", FALSE, TRUE);

    for (Key = 0; (HalpLoaderBlock != NULL) && (Key < 32); Key += 1) {
        if (KeFindConfigurationEntry(HalpLoaderBlock->ConfigurationRoot, ProcessorClass, CentralProcessor, &Key) == NULL) {
            break;
        }

        HalpAddChild(Extension, ProcessorClass, CentralProcessor, L"CentralProcessor", &Key,
                     L"Processor", FALSE, TRUE);
    }

    return STATUS_SUCCESS;
}

//
// The translator of the interrupts of the HAL's devices.
//

static VOID
HalpTranslatorReference (
    IN PVOID Context
    )
{
    UNREFERENCED_PARAMETER(Context);
}

static VOID
HalpTranslatorDereference (
    IN PVOID Context
    )
{
    UNREFERENCED_PARAMETER(Context);
}

static ULONG
HalpFirmwareInterruptLevel (
    IN PDEVICE_OBJECT PhysicalDeviceObject,
    IN ULONG Vector,
    IN ULONG Default
    )

/*++

Routine Description:

    This function returns the level the firmware gives an interrupt of one
    of the HAL's devices (Default for another's).

--*/

{
    PHALP_PDO_EXTENSION Extension;
    ULONG Index;

    if ((PhysicalDeviceObject == NULL) ||
        (PhysicalDeviceObject->DriverObject != HalpDriverObject) ||
        (*(HALP_EXTENSION_TYPE *)PhysicalDeviceObject->DeviceExtension != HalpPdoExtension)) {
        return Default;
    }

    Extension = (PHALP_PDO_EXTENSION)PhysicalDeviceObject->DeviceExtension;
    for (Index = 0; Index < Extension->Count; Index += 1) {
        if ((Extension->Resources[Index].Type == CmResourceTypeInterrupt) &&
            (Extension->Resources[Index].u.Interrupt.Vector == Vector)) {
            return Extension->Resources[Index].u.Interrupt.Level;
        }
    }

    return Default;
}

static NTSTATUS
HalpTranslateResources (
    IN PVOID Context,
    IN PCM_PARTIAL_RESOURCE_DESCRIPTOR Source,
    IN RESOURCE_TRANSLATION_DIRECTION Direction,
    IN ULONG AlternativesCount OPTIONAL,
    IN IO_RESOURCE_DESCRIPTOR Alternatives[] OPTIONAL,
    IN PDEVICE_OBJECT PhysicalDeviceObject,
    OUT PCM_PARTIAL_RESOURCE_DESCRIPTOR Target
    )

/*++

Routine Description:

    This function translates an interrupt of the Internal bus to the
    processor's (a system vector, at its IRQL), as HalGetInterruptVector
    does, or back; a resource of another type is the same on both sides.

--*/

{
    KAFFINITY Affinity;
    KIRQL Irql;

    UNREFERENCED_PARAMETER(Context);
    UNREFERENCED_PARAMETER(AlternativesCount);
    UNREFERENCED_PARAMETER(Alternatives);
    UNREFERENCED_PARAMETER(PhysicalDeviceObject);

    *Target = *Source;
    if (Source->Type != CmResourceTypeInterrupt) {
        return STATUS_SUCCESS;
    }

    if (Direction == TranslateChildToParent) {
        Target->u.Interrupt.Vector = HalGetInterruptVector(Internal,
                                                           0,
                                                           Source->u.Interrupt.Level,
                                                           Source->u.Interrupt.Vector,
                                                           &Irql,
                                                           &Affinity);
        Target->u.Interrupt.Level = Irql;
        Target->u.Interrupt.Affinity = Affinity;
        return STATUS_TRANSLATION_COMPLETE;
    }

    //
    // Back to the bus: the controller's number, at the level the firmware
    // gives the device's interrupt (the bus level is the IRQL on the Internal
    // bus, which an arbiter's assignment, a vector alone, does not carry).
    //

    Target->u.Interrupt.Vector = Source->u.Interrupt.Vector - DEVICE_VECTORS;
    Target->u.Interrupt.Level = HalpFirmwareInterruptLevel(PhysicalDeviceObject,
                                                           Target->u.Interrupt.Vector,
                                                           Source->u.Interrupt.Level);
    return STATUS_SUCCESS;
}

static NTSTATUS
HalpTranslateResourceRequirements (
    IN PVOID Context,
    IN PIO_RESOURCE_DESCRIPTOR Source,
    IN PDEVICE_OBJECT PhysicalDeviceObject,
    OUT PULONG TargetCount,
    OUT PIO_RESOURCE_DESCRIPTOR *Target
    )

/*++

Routine Description:

    This function translates a requirement of the Internal bus to the
    processor's: an interrupt's range of vectors, as its system vectors.

--*/

{
    KAFFINITY Affinity;
    KIRQL Irql;

    UNREFERENCED_PARAMETER(Context);
    UNREFERENCED_PARAMETER(PhysicalDeviceObject);

    *Target = ExAllocatePoolWithTag(PagedPool, sizeof(IO_RESOURCE_DESCRIPTOR), 'PlaH');
    if (*Target == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    **Target = *Source;
    *TargetCount = 1;
    if (Source->Type != CmResourceTypeInterrupt) {
        return STATUS_SUCCESS;
    }

    (*Target)->u.Interrupt.MinimumVector = HalGetInterruptVector(Internal,
                                                                 0,
                                                                 Source->u.Interrupt.MinimumVector,
                                                                 Source->u.Interrupt.MinimumVector,
                                                                 &Irql,
                                                                 &Affinity);

    (*Target)->u.Interrupt.MaximumVector = HalGetInterruptVector(Internal,
                                                                 0,
                                                                 Source->u.Interrupt.MaximumVector,
                                                                 Source->u.Interrupt.MaximumVector,
                                                                 &Irql,
                                                                 &Affinity);

    return STATUS_TRANSLATION_COMPLETE;
}

//
// The Plug and Play requests of the devices.
//

static NTSTATUS
HalpQueryId (
    IN PHALP_PDO_EXTENSION Extension,
    IN BUS_QUERY_ID_TYPE IdType,
    OUT PWCHAR *Id
    )

/*++

Routine Description:

    This function returns an identifier of an enumerated device: its device
    identifier ARC\<type>, its hardware identifiers ARC\<identifier> and
    ARC\<type>, its instance (0, the one of its type).

--*/

{
    WCHAR Buffer[96];
    ULONG Length = 0;
    ULONG Size;

    RtlZeroMemory(Buffer, sizeof(Buffer));
    switch (IdType) {
    case BusQueryDeviceID:
        swprintf(Buffer, L"ARC\\%s", Extension->Name);
        Length = wcslen(Buffer) + 1;
        break;

    case BusQueryHardwareIDs:
        swprintf(Buffer, L"ARC\\%s", Extension->Identifier);
        Length = wcslen(Buffer) + 1;
        swprintf(Buffer + Length, L"ARC\\%s", Extension->Name);
        Length += wcslen(Buffer + Length) + 1;
        Length += 1;
        break;

    case BusQueryInstanceID:
        Buffer[0] = (WCHAR)(L'0' + (Extension->Unique ? Extension->Key : 0));
        Length = 2;
        break;

    default:
        return STATUS_NOT_SUPPORTED;
    }

    Size = Length * sizeof(WCHAR);
    *Id = ExAllocatePoolWithTag(PagedPool, Size, 'PlaH');
    if (*Id == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    RtlCopyMemory(*Id, Buffer, Size);
    return STATUS_SUCCESS;
}

static NTSTATUS
HalpQueryResources (
    IN PHALP_PDO_EXTENSION Extension,
    OUT PCM_RESOURCE_LIST *List
    )

/*++

Routine Description:

    This function returns the boot configuration of an enumerated device:
    its resources on the Internal bus.

--*/

{
    ULONG Size;

    if (Extension->Count == 0) {
        *List = NULL;
        return STATUS_SUCCESS;
    }

    Size = sizeof(CM_RESOURCE_LIST) + (Extension->Count - 1) * sizeof(CM_PARTIAL_RESOURCE_DESCRIPTOR);
    *List = ExAllocatePoolWithTag(PagedPool, Size, 'PlaH');
    if (*List == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    RtlZeroMemory(*List, Size);
    (*List)->Count = 1;
    (*List)->List[0].InterfaceType = Internal;
    (*List)->List[0].BusNumber = 0;
    (*List)->List[0].PartialResourceList.Version = 1;
    (*List)->List[0].PartialResourceList.Revision = 1;
    (*List)->List[0].PartialResourceList.Count = Extension->Count;
    RtlCopyMemory((*List)->List[0].PartialResourceList.PartialDescriptors,
                  Extension->Resources,
                  Extension->Count * sizeof(CM_PARTIAL_RESOURCE_DESCRIPTOR));

    return STATUS_SUCCESS;
}

static NTSTATUS
HalpQueryResourceRequirements (
    IN PHALP_PDO_EXTENSION Extension,
    OUT PIO_RESOURCE_REQUIREMENTS_LIST *List
    )

/*++

Routine Description:

    This function returns the requirements of an enumerated device: its
    resources, fixed where the firmware put them.

--*/

{
    PCM_PARTIAL_RESOURCE_DESCRIPTOR Resource;
    PIO_RESOURCE_DESCRIPTOR Descriptor;
    ULONG Index;
    ULONG Size;

    if (Extension->Count == 0) {
        *List = NULL;
        return STATUS_SUCCESS;
    }

    Size = sizeof(IO_RESOURCE_REQUIREMENTS_LIST) + (Extension->Count - 1) * sizeof(IO_RESOURCE_DESCRIPTOR);
    *List = ExAllocatePoolWithTag(PagedPool, Size, 'PlaH');
    if (*List == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    RtlZeroMemory(*List, Size);
    (*List)->ListSize = Size;
    (*List)->InterfaceType = Internal;
    (*List)->BusNumber = 0;
    (*List)->AlternativeLists = 1;
    (*List)->List[0].Version = 1;
    (*List)->List[0].Revision = 1;
    (*List)->List[0].Count = Extension->Count;
    for (Index = 0; Index < Extension->Count; Index += 1) {
        Resource = &Extension->Resources[Index];
        Descriptor = &(*List)->List[0].Descriptors[Index];
        Descriptor->Type = Resource->Type;
        Descriptor->ShareDisposition = Resource->ShareDisposition;
        Descriptor->Flags = Resource->Flags;
        if (Resource->Type == CmResourceTypeMemory) {
            Descriptor->u.Memory.Length = Resource->u.Memory.Length;
            Descriptor->u.Memory.Alignment = 1;
            Descriptor->u.Memory.MinimumAddress = Resource->u.Memory.Start;
            Descriptor->u.Memory.MaximumAddress.QuadPart =
                Resource->u.Memory.Start.QuadPart + Resource->u.Memory.Length - 1;
        } else {
            Descriptor->u.Interrupt.MinimumVector = Resource->u.Interrupt.Vector;
            Descriptor->u.Interrupt.MaximumVector = Resource->u.Interrupt.Vector;
        }
    }

    return STATUS_SUCCESS;
}

static NTSTATUS
HalpDispatchPnpPdo (
    IN PHALP_PDO_EXTENSION Extension,
    IN PIRP Irp
    )

/*++

Routine Description:

    This function answers the Plug and Play requests of an enumerated
    device, as its bus driver.

--*/

{
    PIO_STACK_LOCATION IrpSp = IoGetCurrentIrpStackLocation(Irp);
    PDEVICE_RELATIONS Relations;
    PPNP_BUS_INFORMATION BusInformation;
    NTSTATUS Status = Irp->IoStatus.Status;
    PVOID Information = (PVOID)Irp->IoStatus.Information;

    switch (IrpSp->MinorFunction) {
    case IRP_MN_START_DEVICE:
    case IRP_MN_QUERY_STOP_DEVICE:
    case IRP_MN_CANCEL_STOP_DEVICE:
    case IRP_MN_STOP_DEVICE:
    case IRP_MN_QUERY_REMOVE_DEVICE:
    case IRP_MN_CANCEL_REMOVE_DEVICE:
    case IRP_MN_SURPRISE_REMOVAL:
    case IRP_MN_REMOVE_DEVICE:
    case IRP_MN_DEVICE_USAGE_NOTIFICATION:
        Status = STATUS_SUCCESS;
        break;

    case IRP_MN_QUERY_ID:
        Status = HalpQueryId(Extension, IrpSp->Parameters.QueryId.IdType, (PWCHAR *)&Information);
        break;

    case IRP_MN_QUERY_DEVICE_TEXT:
        if ((IrpSp->Parameters.QueryDeviceText.DeviceTextType == DeviceTextDescription) &&
            (Extension->Text != NULL)) {

            ULONG Size = (wcslen(Extension->Text) + 1) * sizeof(WCHAR);
            PWCHAR Text = ExAllocatePoolWithTag(PagedPool, Size, 'PlaH');

            if (Text == NULL) {
                Status = STATUS_INSUFFICIENT_RESOURCES;
                break;
            }

            RtlCopyMemory(Text, Extension->Text, Size);
            Information = Text;
            Status = STATUS_SUCCESS;
        }
        break;

    case IRP_MN_QUERY_RESOURCES:
        Status = HalpQueryResources(Extension, (PCM_RESOURCE_LIST *)&Information);
        break;

    case IRP_MN_QUERY_RESOURCE_REQUIREMENTS:
        Status = HalpQueryResourceRequirements(Extension, (PIO_RESOURCE_REQUIREMENTS_LIST *)&Information);
        break;

    case IRP_MN_QUERY_CAPABILITIES:
        {
            PDEVICE_CAPABILITIES Capabilities = IrpSp->Parameters.DeviceCapabilities.Capabilities;
            ULONG Index;

            Capabilities->Size = sizeof(DEVICE_CAPABILITIES);
            Capabilities->Version = 1;
            Capabilities->UniqueID = Extension->Unique;
            Capabilities->SilentInstall = TRUE;
            Capabilities->RawDeviceOK = Extension->Raw;
            Capabilities->Address = (ULONG)-1;
            Capabilities->UINumber = (ULONG)-1;
            Capabilities->DeviceState[PowerSystemWorking] = PowerDeviceD0;
            for (Index = PowerSystemSleeping1; Index < PowerSystemMaximum; Index += 1) {
                Capabilities->DeviceState[Index] = PowerDeviceD3;
            }

            Status = STATUS_SUCCESS;
        }
        break;

    case IRP_MN_QUERY_DEVICE_RELATIONS:
        if (IrpSp->Parameters.QueryDeviceRelations.Type == TargetDeviceRelation) {
            Relations = ExAllocatePoolWithTag(PagedPool, sizeof(DEVICE_RELATIONS), 'PlaH');
            if (Relations == NULL) {
                Status = STATUS_INSUFFICIENT_RESOURCES;
                break;
            }

            Relations->Count = 1;
            Relations->Objects[0] = Extension->Self;
            ObReferenceObject(Extension->Self);
            Information = Relations;
            Status = STATUS_SUCCESS;
        }
        break;

    case IRP_MN_QUERY_BUS_INFORMATION:
        BusInformation = ExAllocatePoolWithTag(PagedPool, sizeof(PNP_BUS_INFORMATION), 'PlaH');
        if (BusInformation == NULL) {
            Status = STATUS_INSUFFICIENT_RESOURCES;
            break;
        }

        BusInformation->BusTypeGuid = GUID_BUS_TYPE_INTERNAL;
        BusInformation->LegacyBusType = Internal;
        BusInformation->BusNumber = 0;
        Information = BusInformation;
        Status = STATUS_SUCCESS;
        break;

    default:
        break;
    }

    Irp->IoStatus.Status = Status;
    Irp->IoStatus.Information = (ULONG_PTR)Information;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return Status;
}

static NTSTATUS
HalpDispatchPnpFdo (
    IN PHALP_FDO_EXTENSION Extension,
    IN PIRP Irp
    )

/*++

Routine Description:

    This function answers the Plug and Play requests of the HAL's device:
    its children (the bus relations) and the translator of their
    interrupts; the rest goes to the device it reported.

--*/

{
    PIO_STACK_LOCATION IrpSp = IoGetCurrentIrpStackLocation(Irp);
    PHALP_PDO_EXTENSION Child;
    PDEVICE_RELATIONS Relations;
    PTRANSLATOR_INTERFACE Translator;
    ULONG Count;

    switch (IrpSp->MinorFunction) {
    case IRP_MN_START_DEVICE:
    case IRP_MN_QUERY_STOP_DEVICE:
    case IRP_MN_CANCEL_STOP_DEVICE:
    case IRP_MN_QUERY_REMOVE_DEVICE:
    case IRP_MN_CANCEL_REMOVE_DEVICE:
        Irp->IoStatus.Status = STATUS_SUCCESS;
        break;

    case IRP_MN_QUERY_DEVICE_RELATIONS:
        if (IrpSp->Parameters.QueryDeviceRelations.Type != BusRelations) {
            break;
        }

        Count = 0;
        for (Child = Extension->Children; Child != NULL; Child = Child->Next) {
            Count += 1;
        }

        Relations = ExAllocatePoolWithTag(PagedPool,
                                          sizeof(DEVICE_RELATIONS) + Count * sizeof(PDEVICE_OBJECT),
                                          'PlaH');

        if (Relations == NULL) {
            Irp->IoStatus.Status = STATUS_INSUFFICIENT_RESOURCES;
            IoCompleteRequest(Irp, IO_NO_INCREMENT);
            return STATUS_INSUFFICIENT_RESOURCES;
        }

        Relations->Count = Count;
        Count = 0;
        for (Child = Extension->Children; Child != NULL; Child = Child->Next) {
            Relations->Objects[Count] = Child->Self;
            ObReferenceObject(Child->Self);
            Count += 1;
        }

        Irp->IoStatus.Information = (ULONG_PTR)Relations;
        Irp->IoStatus.Status = STATUS_SUCCESS;
        break;

    case IRP_MN_QUERY_INTERFACE:
        if (!IsEqualGUID(IrpSp->Parameters.QueryInterface.InterfaceType, &GUID_TRANSLATOR_INTERFACE_STANDARD) ||
            ((CM_RESOURCE_TYPE)(ULONG_PTR)IrpSp->Parameters.QueryInterface.InterfaceSpecificData !=
             CmResourceTypeInterrupt)) {
            break;
        }

        Translator = (PTRANSLATOR_INTERFACE)IrpSp->Parameters.QueryInterface.Interface;
        Translator->Size = sizeof(TRANSLATOR_INTERFACE);
        Translator->Version = 0;
        Translator->Context = Extension;
        Translator->InterfaceReference = HalpTranslatorReference;
        Translator->InterfaceDereference = HalpTranslatorDereference;
        Translator->TranslateResources = HalpTranslateResources;
        Translator->TranslateResourceRequirements = HalpTranslateResourceRequirements;
        Irp->IoStatus.Status = STATUS_SUCCESS;
        break;

    default:
        break;
    }

    IoSkipCurrentIrpStackLocation(Irp);
    return IoCallDriver(Extension->AttachedDevice, Irp);
}

NTSTATUS
HalpDispatchPnp (
    IN PDEVICE_OBJECT DeviceObject,
    IN PIRP Irp
    )
{
    PAGED_CODE();

    if (*(HALP_EXTENSION_TYPE *)DeviceObject->DeviceExtension == HalpFdoExtension) {
        return HalpDispatchPnpFdo((PHALP_FDO_EXTENSION)DeviceObject->DeviceExtension, Irp);
    }

    return HalpDispatchPnpPdo((PHALP_PDO_EXTENSION)DeviceObject->DeviceExtension, Irp);
}

NTSTATUS
HalpDispatchPower (
    IN PDEVICE_OBJECT DeviceObject,
    IN PIRP Irp
    )

/*++

Routine Description:

    This function answers the power requests: the HAL's device passes them
    on, an enumerated device takes them (its power is the machine's).

--*/

{
    PHALP_FDO_EXTENSION Extension = (PHALP_FDO_EXTENSION)DeviceObject->DeviceExtension;
    NTSTATUS Status;

    PoStartNextPowerIrp(Irp);
    if (Extension->Type == HalpFdoExtension) {
        IoSkipCurrentIrpStackLocation(Irp);
        return PoCallDriver(Extension->AttachedDevice, Irp);
    }

    switch (IoGetCurrentIrpStackLocation(Irp)->MinorFunction) {
    case IRP_MN_SET_POWER:
    case IRP_MN_QUERY_POWER:
        Irp->IoStatus.Status = STATUS_SUCCESS;
        break;
    }

    Status = Irp->IoStatus.Status;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return Status;
}

NTSTATUS
HalpDispatchSystemControl (
    IN PDEVICE_OBJECT DeviceObject,
    IN PIRP Irp
    )
{
    PHALP_FDO_EXTENSION Extension = (PHALP_FDO_EXTENSION)DeviceObject->DeviceExtension;
    NTSTATUS Status;

    PAGED_CODE();

    if (Extension->Type == HalpFdoExtension) {
        IoSkipCurrentIrpStackLocation(Irp);
        return IoCallDriver(Extension->AttachedDevice, Irp);
    }

    Status = Irp->IoStatus.Status;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return Status;
}
