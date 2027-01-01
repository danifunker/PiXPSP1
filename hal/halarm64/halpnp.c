/*++

Module Name:

    halpnp.c

Abstract:

    The ARM64 HAL as a Plug and Play driver, as the HAL of x86 is one
    (halx86\i386\ixpnpdrv.c) and the 32-bit port's (hals\halarm\armpnp.c,
    which this file was): the kernel calls HalInitPnpDriver from
    IoInitSystem, the HAL makes itself a driver (IoCreateDriver), reports a
    device of its own (IoReportDetectedDevice) and enumerates under it what
    Plug and Play cannot find by itself.

    That is the PCI root bus, as on a PC without ACPI: a device with the
    identifier the PCI driver is installed for (PNP0A03), whose resources
    are the bus numbers and the I/O and memory windows of the bus
    (halpci.c), and which gives the PCI driver the reading and writing of
    configuration space (the PCI bus interface) and the translation of bus
    addresses and DMA (the bus interface).

    The HAL's device translates the interrupts of its children, and the HAL
    gives the PCI driver the same translator for the devices of the bus
    (HalGetInterruptTranslator): the interrupt line of a PCI function is
    the interrupt ID of the GIC (halpci.c writes it), and translates to the
    system vector and IRQL as HalGetInterruptVector has them. Memory needs
    no translation.

Environment:


    Kernel mode only.

--*/

#include "halp.h"
#include "pci.h"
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
    BOOLEAN PciRoot;                        // the PCI root bus
    PCWSTR Text;                            // what it is, until an INF names it
    WCHAR Identifier[32];                   // the component's identifier
    ULONG Count;                            // the resources: memory and interrupts
    CM_PARTIAL_RESOURCE_DESCRIPTOR Resources[12];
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
        //
        // (raspi_arm64_mp on a Raspberry Pi, arm64_uefi_mp on a machine with
        // UEFI: the two computers of a64hal.inf. Up to card15 the one name
        // arm64_acpi_up, which no INF had: an unknown device in the Device
        // Manager.)
        //

        static WCHAR RaspiHardwareId[] = L"raspi_arm64_mp\0";
#if defined(_RISCV64_)
        static WCHAR UefiHardwareId[] = L"riscv64_uefi_mp\0";
#else
        static WCHAR UefiHardwareId[] = L"arm64_uefi_mp\0";
#endif
        PWCHAR HardwareId = HalpRaspberryPi ? RaspiHardwareId : UefiHardwareId;
        ULONG HardwareIdSize = HalpRaspberryPi ? sizeof(RaspiHardwareId) : sizeof(UefiHardwareId);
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
            ZwSetValueKey(Key, &ValueName, 0, REG_MULTI_SZ, HardwareId, HardwareIdSize);
            ZwClose(Key);
        }
    }

    return HalpAddDevice(DriverObject, DetectedDevice);
}

//
// Set while HalpAddChild makes a device the firmware's configuration tree has
// no component for (the keyboard and the pointer of a machine with ACPI
// tables).
//

static BOOLEAN HalpChildWithoutComponent;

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
    if (((Component == NULL) && (Resources || (HalpChildWithoutComponent == FALSE))) ||
        ((Component != NULL) && Resources && (Component->ConfigurationData == NULL))) {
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

    Identifier = (Component != NULL) ? Component->ComponentEntry.Identifier : NULL;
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

    List = (Component != NULL) ? (PCM_PARTIAL_RESOURCE_LIST)Component->ConfigurationData : NULL;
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


static
VOID
HalpAddPciRoot (
    IN PHALP_FDO_EXTENSION FdoExtension
    )

/*++

Routine Description:

    This function enumerates the PCI root bus as a device of the HAL's: a
    PDO whose resources are the bus numbers and the windows of the bus.

--*/

{

    PHALP_PDO_EXTENSION Extension;
    PCM_PARTIAL_RESOURCE_DESCRIPTOR Resource;
    PDEVICE_OBJECT Pdo;
    ULONG IoLength;
    ULONG MemoryBase;
    ULONG MemoryLength;
    ULONG64 HighBase;
    ULONG64 HighLength;

    if (HalpPciRootResources(&IoLength, &MemoryBase, &MemoryLength) == FALSE) {
        return;
    }

    if (!NT_SUCCESS(IoCreateDevice(HalpDriverObject,
                                   sizeof(HALP_PDO_EXTENSION),
                                   NULL,
                                   FILE_DEVICE_BUS_EXTENDER,
                                   FILE_AUTOGENERATED_DEVICE_NAME,
                                   FALSE,
                                   &Pdo))) {
        return;
    }

    Extension = (PHALP_PDO_EXTENSION)Pdo->DeviceExtension;
    RtlZeroMemory(Extension, sizeof(HALP_PDO_EXTENSION));
    Extension->Type = HalpPdoExtension;
    Extension->Self = Pdo;
    Extension->Name = L"PNP0A03";
    Extension->Text = L"PCI bus";
    Extension->PciRoot = TRUE;
    Extension->Unique = TRUE;

    Resource = &Extension->Resources[0];
    Resource->Type = CmResourceTypeBusNumber;
    Resource->ShareDisposition = CmResourceShareShared;
    Resource->u.BusNumber.Start = HalpPciFirstBus;
    Resource->u.BusNumber.Length = HalpPciLastBus - HalpPciFirstBus + 1;

    //
    // (No I/O range on a machine without I/O space: the functions' I/O is
    // hidden from the PCI driver there, HalpPciHideIo.)
    //

    Extension->Count = 1;
    if (IoLength != 0) {
        Resource += 1;
        Resource->Type = CmResourceTypePort;
        Resource->ShareDisposition = CmResourceShareShared;
        Resource->Flags = CM_RESOURCE_PORT_IO;
        Resource->u.Port.Start.QuadPart = 0;
        Resource->u.Port.Length = IoLength;
        Extension->Count = 2;
    }

    Resource += 1;
    Resource->Type = CmResourceTypeMemory;
    Resource->ShareDisposition = CmResourceShareShared;
    Resource->Flags = CM_RESOURCE_MEMORY_READ_WRITE;
    Resource->u.Memory.Start.QuadPart = MemoryBase;
    Resource->u.Memory.Length = MemoryLength;
    Extension->Count += 1;

    //
    // (A machine the HAL has no table entry for: the windows made of what
    // its firmware set up, HalpPciMakeWindows, in place of the one range.)
    //

    {
        ULONG Window;
        ULONG WindowBase;
        ULONG WindowLength;

        for (Window = 0; HalpPciLowWindow(Window, &WindowBase, &WindowLength); Window += 1) {
            if (Window != 0) {
                Resource += 1;
                Resource->Type = CmResourceTypeMemory;
                Resource->ShareDisposition = CmResourceShareShared;
                Resource->Flags = CM_RESOURCE_MEMORY_READ_WRITE;
                Extension->Count += 1;
            }

            Resource->u.Memory.Start.QuadPart = WindowBase;
            Resource->u.Memory.Length = WindowLength;
        }
    }

    //
    // The memory of the bus above 4 GB, where the firmware put devices
    // there (a machine the HAL has no table entry for).
    //

    HalpPciHighWindow(&HighBase, &HighLength);
    if (HighLength != 0) {
        Resource += 1;
        Resource->Type = CmResourceTypeMemory;
        Resource->ShareDisposition = CmResourceShareShared;
        Resource->Flags = CM_RESOURCE_MEMORY_READ_WRITE;
        Resource->u.Memory.Start.QuadPart = HighBase;
        Resource->u.Memory.Length = (ULONG)HighLength;
        Extension->Count += 1;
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
    // The PCI root bus, if there is one.
    //

    HalpAddPciRoot(Extension);

    //
    // A machine with a USB 3 host controller on its PCI bus and no USB
    // driver of XP's for one (a virtual machine: QEMU's qemu-xhci, VMware
    // Fusion): the keyboard and the pointer behind it are the devices of
    // the port's keyboard port driver (bcmusb), which finds the controller
    // by the bus data, as on a Raspberry Pi 4. In an installed system that
    // driver starts by itself; text setup starts a keyboard driver for a
    // device alone, and had no keyboard on such a machine (2026-12-22).
    //

    if ((HalpRaspberryPi == FALSE) && HalpPciHasXhci()) {
        HalpChildWithoutComponent = TRUE;
        HalpAddChild(Extension, ControllerClass, KeyboardController, L"KeyboardController", NULL,
                     L"USB keyboard", FALSE, FALSE);

        HalpAddChild(Extension, ControllerClass, PointerController, L"PointerController", NULL,
                     L"USB mouse", FALSE, FALSE);

        HalpChildWithoutComponent = FALSE;
        HalpSerialOutput("HAL: an xHCI on the PCI bus: keyboard and pointer devices offered\n");
    }

    //
    // The Raspberry Pi: the devices of the board, which its firmware
    // describes in the configuration tree, as on the 32-bit port.
    //

    if (HalpRaspberryPi) {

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

    Target->u.Interrupt.Vector = HalpGicId(Source->u.Interrupt.Vector - DEVICE_VECTORS);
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

static NTSTATUS
HalpTranslatePciRequirements (
    IN PVOID Context,
    IN PIO_RESOURCE_DESCRIPTOR Source,
    IN PDEVICE_OBJECT PhysicalDeviceObject,
    OUT PULONG TargetCount,
    OUT PIO_RESOURCE_DESCRIPTOR *Target
    )

/*++

Routine Description:

    This function translates an interrupt requirement of a PCI device to the
    processor's. The PCI driver asks for any interrupt line at all (0 to
    0xFF) and leaves the choice to the arbiter; the pin of a PCI function is
    wired to one interrupt of the controller and cannot be routed elsewhere,
    so the requirement becomes the one system vector of the line the HAL
    wrote to the function's configuration space when it routed the bus
    (HalpPciRouteBus). A function with no routed line keeps its range, as
    system vectors.

--*/

{
    ULONG BusNumber;
    ULONG Address;
    ULONG Length;
    UCHAR Line;
    UCHAR Pin;
    ULONG Minimum;
    ULONG Maximum;
    NTSTATUS Status;

    UNREFERENCED_PARAMETER(Context);

    *Target = ExAllocatePoolWithTag(PagedPool, sizeof(IO_RESOURCE_DESCRIPTOR), 'PlaH');
    if (*Target == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }
    **Target = *Source;
    *TargetCount = 1;
    if (Source->Type != CmResourceTypeInterrupt) {
        return STATUS_SUCCESS;
    }

    Minimum = Source->u.Interrupt.MinimumVector;
    Maximum = Source->u.Interrupt.MaximumVector;
    if (HalpBcm2712 && Minimum == HAL_PI5_SD_ID && Maximum == Minimum) {
        (*Target)->u.Interrupt.MinimumVector = DEVICE_VECTORS + HAL_PI5_SD_SLOT;
        (*Target)->u.Interrupt.MaximumVector = DEVICE_VECTORS + HAL_PI5_SD_SLOT;
        return STATUS_TRANSLATION_COMPLETE;
    }
    if (HalpBcm2712 && Maximum >= HAL_PI5_SD_SLOT) {
        Maximum = HAL_PI5_SD_SLOT - 1;
    }
    if (Maximum > HAL_MAXIMUM_GIC_VECTOR) {
        Maximum = HAL_MAXIMUM_GIC_VECTOR;
    }

    //
    // A requirement of "any interrupt" (a pin the bus has no route for) is
    // not one of the interrupts of the processors themselves, 0 to 31: the
    // timer's or another processor's signal would have been handed to a
    // device.
    //

    if ((Minimum < 32) && (Maximum >= 32)) {
        Minimum = 32;
    }

    if (PhysicalDeviceObject != NULL) {
        Status = IoGetDeviceProperty(PhysicalDeviceObject,
                                     DevicePropertyBusNumber,
                                     sizeof(ULONG),
                                     &BusNumber,
                                     &Length);
        if (NT_SUCCESS(Status)) {
            Status = IoGetDeviceProperty(PhysicalDeviceObject,
                                         DevicePropertyAddress,
                                         sizeof(ULONG),
                                         &Address,
                                         &Length);
        }
        if (NT_SUCCESS(Status)) {

            //
            // (the address of a PCI device is its device number in the high
            // word and its function number in the low)
            //

            Pin = 0;
            Line = 0xFF;
            HalpPciReadConfig(BusNumber,
                              (Address >> 16) & 0x1F,
                              Address & 0x7,
                              &Line,
                              FIELD_OFFSET(PCI_COMMON_CONFIG, u.type0.InterruptLine),
                              sizeof(UCHAR));
            HalpPciReadConfig(BusNumber,
                              (Address >> 16) & 0x1F,
                              Address & 0x7,
                              &Pin,
                              FIELD_OFFSET(PCI_COMMON_CONFIG, u.type0.InterruptPin),
                              sizeof(UCHAR));
            if ((Pin != 0) && (Line != 0) && (Line != 0xFF) &&
                (Line >= Minimum) && (Line <= Maximum)) {
                Minimum = Line;
                Maximum = Line;
            }
        }
    }

    if (Minimum > Maximum) {
        ExFreePool(*Target);
        *Target = NULL;
        *TargetCount = 0;
        return STATUS_UNSUCCESSFUL;
    }

    (*Target)->u.Interrupt.MinimumVector = DEVICE_VECTORS + Minimum;
    (*Target)->u.Interrupt.MaximumVector = DEVICE_VECTORS + Maximum;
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

    if (Extension->PciRoot != FALSE) {

        //
        // The identifiers of the PCI root bus of a HAL (halx86's).
        //

        switch (IdType) {
        case BusQueryDeviceID:
            wcscpy(Buffer, L"PCI_HAL\\PNP0A03");
            Length = wcslen(Buffer) + 1;
            break;

        case BusQueryHardwareIDs:
            wcscpy(Buffer, L"PCI_HAL\\PNP0A03");
            Length = wcslen(Buffer) + 1;
            wcscpy(Buffer + Length, L"*PNP0A03");
            Length += wcslen(Buffer + Length) + 1;
            Length += 1;
            break;

        case BusQueryCompatibleIDs:
            wcscpy(Buffer, L"*PNP0A03");
            Length = wcslen(Buffer) + 2;
            break;

        case BusQueryInstanceID:
            Buffer[0] = L'0';
            Length = 2;
            break;

        default:
            return STATUS_NOT_SUPPORTED;
        }

        IdType = (BUS_QUERY_ID_TYPE)-1;
    }

    switch (IdType) {
    case (BUS_QUERY_ID_TYPE)-1:
        break;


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
    (*List)->List[0].InterfaceType = (Extension->PciRoot != FALSE) ? PNPBus : Internal;
    (*List)->List[0].BusNumber = (Extension->PciRoot != FALSE) ? (ULONG)-1 : 0;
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
    (*List)->InterfaceType = (Extension->PciRoot != FALSE) ? PNPBus : Internal;
    (*List)->BusNumber = (Extension->PciRoot != FALSE) ? (ULONG)-1 : 0;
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
        if (Resource->Type == CmResourceTypeBusNumber) {
            Descriptor->u.BusNumber.Length = Resource->u.BusNumber.Length;
            Descriptor->u.BusNumber.MinBusNumber = Resource->u.BusNumber.Start;
            Descriptor->u.BusNumber.MaxBusNumber =
                Resource->u.BusNumber.Start + Resource->u.BusNumber.Length - 1;

        } else if (Resource->Type == CmResourceTypePort) {
            Descriptor->u.Port.Length = Resource->u.Port.Length;
            Descriptor->u.Port.Alignment = 1;
            Descriptor->u.Port.MinimumAddress = Resource->u.Port.Start;
            Descriptor->u.Port.MaximumAddress.QuadPart =
                Resource->u.Port.Start.QuadPart + Resource->u.Port.Length - 1;

        } else if (Resource->Type == CmResourceTypeMemory) {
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

//
// The interfaces of the PCI root bus's device.
//

static ULONG
HalpPciInterfaceReadConfig (
    IN PVOID Context,
    IN UCHAR BusOffset,
    IN ULONG Slot,
    IN PVOID Buffer,
    IN ULONG Offset,
    IN ULONG Length
    )
{
    PCI_SLOT_NUMBER SlotNumber;

    UNREFERENCED_PARAMETER(Context);

    SlotNumber.u.AsULONG = Slot;
    //
    // (Through the routine the other callers read by: on a machine without
    // I/O space it hides the I/O of bridges and functions, and this is the
    // way the PCI driver reads. Until 2026-12-23 it read the space as it
    // is, and the hiding never reached it.)
    //

    UNREFERENCED_PARAMETER(SlotNumber);
    return HalGetBusDataByOffset(PCIConfiguration, HalpPciFirstBus + BusOffset, Slot, Buffer, Offset, Length);
}

static ULONG
HalpPciInterfaceWriteConfig (
    IN PVOID Context,
    IN UCHAR BusOffset,
    IN ULONG Slot,
    IN PVOID Buffer,
    IN ULONG Offset,
    IN ULONG Length
    )
{
    PCI_SLOT_NUMBER SlotNumber;

    UNREFERENCED_PARAMETER(Context);

    SlotNumber.u.AsULONG = Slot;
    UNREFERENCED_PARAMETER(SlotNumber);
    return HalSetBusDataByOffset(PCIConfiguration, HalpPciFirstBus + BusOffset, Slot, Buffer, Offset, Length);
}

static BOOLEAN
HalpPciInterfaceTranslateBusAddress (
    IN PVOID Context,
    IN PHYSICAL_ADDRESS BusAddress,
    IN ULONG Length,
    IN OUT PULONG AddressSpace,
    OUT PPHYSICAL_ADDRESS TranslatedAddress
    )
{
    UNREFERENCED_PARAMETER(Context);
    UNREFERENCED_PARAMETER(Length);

    return HalTranslateBusAddress(PCIBus, HalpPciFirstBus, BusAddress, AddressSpace, TranslatedAddress);
}

static PDMA_ADAPTER
HalpPciInterfaceGetDmaAdapter (
    IN PVOID Context,
    IN PDEVICE_DESCRIPTION DeviceDescriptor,
    OUT PULONG NumberOfMapRegisters
    )
{
    return HaliGetDmaAdapter(Context, DeviceDescriptor, NumberOfMapRegisters);
}

static NTSTATUS
HalpPciRootInterface (
    IN PHALP_PDO_EXTENSION Extension,
    IN CONST GUID *InterfaceType,
    IN USHORT Size,
    OUT PINTERFACE Interface,
    IN NTSTATUS Status
    )
{
    PBUS_INTERFACE_STANDARD Standard;
    PPCI_BUS_INTERFACE_STANDARD PciStandard;

    if (IsEqualGUID(InterfaceType, &GUID_BUS_INTERFACE_STANDARD)) {
        if (Size < sizeof(BUS_INTERFACE_STANDARD)) {
            return STATUS_BUFFER_TOO_SMALL;
        }

        Standard = (PBUS_INTERFACE_STANDARD)Interface;
        Standard->Size = sizeof(BUS_INTERFACE_STANDARD);
        Standard->Version = 1;
        Standard->Context = Extension->Self;
        Standard->InterfaceReference = HalpTranslatorReference;
        Standard->InterfaceDereference = HalpTranslatorDereference;
        Standard->TranslateBusAddress = HalpPciInterfaceTranslateBusAddress;
        Standard->GetDmaAdapter = HalpPciInterfaceGetDmaAdapter;
        Standard->SetBusData = NULL;
        Standard->GetBusData = NULL;
        return STATUS_SUCCESS;
    }

    if (IsEqualGUID(InterfaceType, &GUID_PCI_BUS_INTERFACE_STANDARD)) {
        if (Size < sizeof(PCI_BUS_INTERFACE_STANDARD)) {
            return STATUS_BUFFER_TOO_SMALL;
        }

        PciStandard = (PPCI_BUS_INTERFACE_STANDARD)Interface;
        PciStandard->Size = sizeof(PCI_BUS_INTERFACE_STANDARD);
        PciStandard->Version = PCI_BUS_INTERFACE_STANDARD_VERSION;
        PciStandard->Context = Extension->Self;
        PciStandard->InterfaceReference = HalpTranslatorReference;
        PciStandard->InterfaceDereference = HalpTranslatorDereference;
        PciStandard->ReadConfig = HalpPciInterfaceReadConfig;
        PciStandard->WriteConfig = HalpPciInterfaceWriteConfig;
        PciStandard->PinToLine = NULL;
        PciStandard->LineToPin = NULL;
        return STATUS_SUCCESS;
    }

    return Status;
}

NTSTATUS
HaliGetInterruptTranslator (
    IN INTERFACE_TYPE ParentInterfaceType,
    IN ULONG ParentBusNumber,
    IN INTERFACE_TYPE BridgeInterfaceType,
    IN USHORT Size,
    IN USHORT Version,
    OUT PTRANSLATOR_INTERFACE Translator,
    OUT PULONG BridgeBusNumber
    )

/*++

Routine Description:

    This function gives a bus driver the translator of the interrupts of
    its bus (the PCI driver asks for the one of the PCI bus): the HAL's
    own, which every interrupt of this machine translates by.

--*/

{
    UNREFERENCED_PARAMETER(ParentInterfaceType);
    UNREFERENCED_PARAMETER(ParentBusNumber);
        UNREFERENCED_PARAMETER(Version);

    if (Size < sizeof(TRANSLATOR_INTERFACE)) {
        return STATUS_BUFFER_TOO_SMALL;
    }

    Translator->Size = sizeof(TRANSLATOR_INTERFACE);
    Translator->Version = 0;
    Translator->Context = NULL;
    Translator->InterfaceReference = HalpTranslatorReference;
    Translator->InterfaceDereference = HalpTranslatorDereference;
    Translator->TranslateResources = HalpTranslateResources;
    Translator->TranslateResourceRequirements = HalpTranslateResourceRequirements;

    //
    // (the interrupts of the devices of a PCI bus: their lines are fixed)
    //

    if (BridgeInterfaceType == PCIBus) {
        Translator->TranslateResourceRequirements = HalpTranslatePciRequirements;
    }
    *BridgeBusNumber = HalpPciFirstBus;
    return STATUS_SUCCESS;
}

static NTSTATUS
HalpTranslatePortResources (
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

    This function translates a range of I/O ports of a device of the PCI
    bus to what the processor reaches it by: memory, in the window the
    bus's I/O space has there (HalTranslateBusAddress), and back. A driver
    that asks for its ports the Plug and Play way sees the translated
    resource and maps it (NdisMRegisterIoPortRange maps a port that
    translated to memory and takes any other for a port the processor
    has, which this one has none of: the first driver with ports, e100bex,
    read its EEPROM at the port number).

--*/

{

    PHYSICAL_ADDRESS Translated;
    ULONG AddressSpace;
    ULONG IoLength;
    ULONG MemoryBase;
    ULONG MemoryLength;

    UNREFERENCED_PARAMETER(Context);
    UNREFERENCED_PARAMETER(AlternativesCount);
    UNREFERENCED_PARAMETER(Alternatives);
    UNREFERENCED_PARAMETER(PhysicalDeviceObject);

    *Target = *Source;
    if (Direction == TranslateChildToParent) {
        if (Source->Type != CmResourceTypePort) {
            return STATUS_SUCCESS;
        }

        AddressSpace = 1;
        if (HalTranslateBusAddress(PCIBus,
                                   0,
                                   Source->u.Port.Start,
                                   &AddressSpace,
                                   &Translated) == FALSE) {
            return STATUS_INVALID_PARAMETER;
        }

        Target->Type = CmResourceTypeMemory;
        Target->Flags = CM_RESOURCE_MEMORY_READ_WRITE;
        Target->u.Memory.Start = Translated;
        Target->u.Memory.Length = Source->u.Port.Length;
        return STATUS_TRANSLATION_COMPLETE;
    }

    //
    // Back to the bus: memory inside the window is the port it stands for.
    //

    if (Source->Type != CmResourceTypeMemory ||
        HalpPciRootResources(&IoLength, &MemoryBase, &MemoryLength) == FALSE) {
        return STATUS_SUCCESS;
    }

    AddressSpace = 1;
    Translated.QuadPart = 0;
    if (HalTranslateBusAddress(PCIBus, 0, Translated, &AddressSpace, &Translated) == FALSE ||
        Source->u.Memory.Start.QuadPart < Translated.QuadPart ||
        Source->u.Memory.Start.QuadPart >= Translated.QuadPart + IoLength) {
        return STATUS_SUCCESS;
    }

    Target->Type = CmResourceTypePort;
    Target->Flags = CM_RESOURCE_PORT_IO;
    Target->u.Port.Start.QuadPart = Source->u.Memory.Start.QuadPart - Translated.QuadPart;
    Target->u.Port.Length = Source->u.Memory.Length;
    return STATUS_SUCCESS;
}

static NTSTATUS
HalpTranslatePortRequirements (
    IN PVOID Context,
    IN PIO_RESOURCE_DESCRIPTOR Source,
    IN PDEVICE_OBJECT PhysicalDeviceObject,
    OUT PULONG TargetCount,
    OUT PIO_RESOURCE_DESCRIPTOR *Target
    )

/*++

Routine Description:

    This function translates a requirement of I/O ports of a device of the
    PCI bus to the memory the ports are at, as HalpTranslatePortResources
    does a resource.

--*/

{

    PHYSICAL_ADDRESS Base;
    ULONG AddressSpace;

    UNREFERENCED_PARAMETER(Context);
    UNREFERENCED_PARAMETER(PhysicalDeviceObject);

    *Target = ExAllocatePoolWithTag(PagedPool, sizeof(IO_RESOURCE_DESCRIPTOR), 'PlaH');
    if (*Target == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    **Target = *Source;
    *TargetCount = 1;
    if (Source->Type != CmResourceTypePort) {
        return STATUS_SUCCESS;
    }

    AddressSpace = 1;
    Base.QuadPart = 0;
    if (HalTranslateBusAddress(PCIBus, 0, Base, &AddressSpace, &Base) == FALSE) {
        return STATUS_SUCCESS;
    }

    (*Target)->Type = CmResourceTypeMemory;
    (*Target)->Flags = CM_RESOURCE_MEMORY_READ_WRITE;
    (*Target)->u.Memory.Length = Source->u.Port.Length;
    (*Target)->u.Memory.Alignment = Source->u.Port.Alignment;
    (*Target)->u.Memory.MinimumAddress.QuadPart = Source->u.Port.MinimumAddress.QuadPart + Base.QuadPart;
    (*Target)->u.Memory.MaximumAddress.QuadPart = Source->u.Port.MaximumAddress.QuadPart + Base.QuadPart;
    return STATUS_TRANSLATION_COMPLETE;
}

//
// The memory of the devices of a PCI bus whose window is not at the same
// addresses on the bus and in the processor's address space (the PCI
// Express connector of a Raspberry Pi 5): a driver that takes its registers
// from the translated resources of its start request, as the SCSI port does
// for a miniport, maps what this translator gives. Without it the NVMe
// miniport read memory at the bus address, zeroes, and its controller never
// became ready (2026-12-24).
//

static NTSTATUS
HalpTranslateMemoryResources (
    IN PVOID Context,
    IN PCM_PARTIAL_RESOURCE_DESCRIPTOR Source,
    IN RESOURCE_TRANSLATION_DIRECTION Direction,
    IN ULONG AlternativesCount OPTIONAL,
    IN IO_RESOURCE_DESCRIPTOR Alternatives[] OPTIONAL,
    IN PDEVICE_OBJECT PhysicalDeviceObject,
    OUT PCM_PARTIAL_RESOURCE_DESCRIPTOR Target
    )
{

    UNREFERENCED_PARAMETER(Context);
    UNREFERENCED_PARAMETER(AlternativesCount);
    UNREFERENCED_PARAMETER(Alternatives);
    UNREFERENCED_PARAMETER(PhysicalDeviceObject);

    *Target = *Source;
    if (Source->Type != CmResourceTypeMemory) {
        return STATUS_SUCCESS;
    }

    if (Direction == TranslateChildToParent) {
        Target->u.Memory.Start.QuadPart = Source->u.Memory.Start.QuadPart + HalpPciMemoryOffset();
        return STATUS_TRANSLATION_COMPLETE;
    }

    Target->u.Memory.Start.QuadPart = Source->u.Memory.Start.QuadPart - HalpPciMemoryOffset();
    return STATUS_SUCCESS;
}

static NTSTATUS
HalpTranslateMemoryRequirements (
    IN PVOID Context,
    IN PIO_RESOURCE_DESCRIPTOR Source,
    IN PDEVICE_OBJECT PhysicalDeviceObject,
    OUT PULONG TargetCount,
    OUT PIO_RESOURCE_DESCRIPTOR *Target
    )
{

    UNREFERENCED_PARAMETER(Context);
    UNREFERENCED_PARAMETER(PhysicalDeviceObject);

    *Target = ExAllocatePoolWithTag(PagedPool, sizeof(IO_RESOURCE_DESCRIPTOR), 'PlaH');
    if (*Target == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    **Target = *Source;
    *TargetCount = 1;
    if (Source->Type != CmResourceTypeMemory) {
        return STATUS_SUCCESS;
    }

    (*Target)->u.Memory.MinimumAddress.QuadPart = Source->u.Memory.MinimumAddress.QuadPart + HalpPciMemoryOffset();
    (*Target)->u.Memory.MaximumAddress.QuadPart = Source->u.Memory.MaximumAddress.QuadPart + HalpPciMemoryOffset();
    return STATUS_TRANSLATION_COMPLETE;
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

    case IRP_MN_QUERY_INTERFACE:

        //
        // (the ports of the devices of the PCI bus are in memory: their
        // translator, which the I/O manager asks the bus for)
        //

        if (Extension->PciRoot != FALSE &&
            IsEqualGUID(IrpSp->Parameters.QueryInterface.InterfaceType, &GUID_TRANSLATOR_INTERFACE_STANDARD) &&
            (CM_RESOURCE_TYPE)(ULONG_PTR)IrpSp->Parameters.QueryInterface.InterfaceSpecificData == CmResourceTypePort &&
            IrpSp->Parameters.QueryInterface.Size >= sizeof(TRANSLATOR_INTERFACE)) {

            PTRANSLATOR_INTERFACE PortTranslator = (PTRANSLATOR_INTERFACE)IrpSp->Parameters.QueryInterface.Interface;

            PortTranslator->Size = sizeof(TRANSLATOR_INTERFACE);
            PortTranslator->Version = 0;
            PortTranslator->Context = Extension;
            PortTranslator->InterfaceReference = HalpTranslatorReference;
            PortTranslator->InterfaceDereference = HalpTranslatorDereference;
            PortTranslator->TranslateResources = HalpTranslatePortResources;
            PortTranslator->TranslateResourceRequirements = HalpTranslatePortRequirements;
            Status = STATUS_SUCCESS;
            break;
        }

        if (Extension->PciRoot != FALSE && HalpPciMemoryOffset() != 0 &&
            IsEqualGUID(IrpSp->Parameters.QueryInterface.InterfaceType, &GUID_TRANSLATOR_INTERFACE_STANDARD) &&
            (CM_RESOURCE_TYPE)(ULONG_PTR)IrpSp->Parameters.QueryInterface.InterfaceSpecificData == CmResourceTypeMemory &&
            IrpSp->Parameters.QueryInterface.Size >= sizeof(TRANSLATOR_INTERFACE)) {

            PTRANSLATOR_INTERFACE MemoryTranslator = (PTRANSLATOR_INTERFACE)IrpSp->Parameters.QueryInterface.Interface;

            MemoryTranslator->Size = sizeof(TRANSLATOR_INTERFACE);
            MemoryTranslator->Version = 0;
            MemoryTranslator->Context = Extension;
            MemoryTranslator->InterfaceReference = HalpTranslatorReference;
            MemoryTranslator->InterfaceDereference = HalpTranslatorDereference;
            MemoryTranslator->TranslateResources = HalpTranslateMemoryResources;
            MemoryTranslator->TranslateResourceRequirements = HalpTranslateMemoryRequirements;
            Status = STATUS_SUCCESS;
            break;
        }

        if (Extension->PciRoot != FALSE) {
            Status = HalpPciRootInterface(Extension,
                                          IrpSp->Parameters.QueryInterface.InterfaceType,
                                          IrpSp->Parameters.QueryInterface.Size,
                                          IrpSp->Parameters.QueryInterface.Interface,
                                          Status);
        }

        //
        // (a device of the board's own: the bus interface, by which the
        // I/O manager asks for the device's DMA adapter. The 64-bit kernel
        // asks nowhere else, IoGetDmaAdapter: it has no legacy drivers.)
        //

        if (Extension->PciRoot == FALSE &&
            IsEqualGUID(IrpSp->Parameters.QueryInterface.InterfaceType, &GUID_BUS_INTERFACE_STANDARD) &&
            IrpSp->Parameters.QueryInterface.Size >= sizeof(BUS_INTERFACE_STANDARD)) {

            PBUS_INTERFACE_STANDARD Standard = (PBUS_INTERFACE_STANDARD)IrpSp->Parameters.QueryInterface.Interface;

            Standard->Size = sizeof(BUS_INTERFACE_STANDARD);
            Standard->Version = 1;
            Standard->Context = Extension->Self;
            Standard->InterfaceReference = HalpTranslatorReference;
            Standard->InterfaceDereference = HalpTranslatorDereference;
            Standard->TranslateBusAddress = HalpPciInterfaceTranslateBusAddress;
            Standard->GetDmaAdapter = HalpPciInterfaceGetDmaAdapter;
            Standard->SetBusData = NULL;
            Standard->GetBusData = NULL;
            Status = STATUS_SUCCESS;
        }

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
