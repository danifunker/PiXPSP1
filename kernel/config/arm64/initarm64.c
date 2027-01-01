/*++

Module Name:

    initarm.c

Abstract:

    This module builds the ARM specific entries of the hardware tree of the
    registry. The ARC firmware keeps the dates and version strings of the
    system and video firmware in the configuration data of the system
    component (ARM_SYSTEM_FIRMWARE_DATA); they go into the system key under the
    names a PC's BIOS strings have (CONFIG\I386\INIT386.C).

Environment:

    Kernel mode.

--*/

#include "cmp.h"

#define TITLE_INDEX_VALUE 0

//
// Enter a date (REG_SZ) or version strings (REG_MULTI_SZ, Strings holding zero
// terminated strings, the last followed by an empty one) of the firmware.
//

VOID
CmpSetFirmwareValue (
    IN HANDLE KeyHandle,
    IN PWSTR Name,
    IN ULONG Type,
    IN PCHAR Strings,
    IN ULONG Size
    )
{
    UNICODE_STRING ValueName;
    UNICODE_STRING ValueData;
    ANSI_STRING AnsiString;
    PWCHAR Buffer;
    ULONG Length = 0;
    PCHAR String = Strings;

    if (Strings[0] == '\0') {
        return;
    }

    Buffer = ExAllocatePool(PagedPool, (Size + 1) * sizeof(WCHAR));
    if (Buffer == NULL) {
        return;
    }

    while (String < Strings + Size && *String != '\0') {
        RtlInitAnsiString(&AnsiString, String);
        if (!NT_SUCCESS(RtlAnsiStringToUnicodeString(&ValueData, &AnsiString, TRUE))) {
            break;
        }
        RtlMoveMemory((PCHAR)Buffer + Length, ValueData.Buffer, ValueData.Length);
        Length += ValueData.Length + sizeof(UNICODE_NULL);
        *(PWCHAR)((PCHAR)Buffer + Length - sizeof(UNICODE_NULL)) = UNICODE_NULL;
        RtlFreeUnicodeString(&ValueData);
        String += AnsiString.Length + 1;
        if (Type == REG_SZ) {
            break;
        }
    }

    if (Type == REG_MULTI_SZ) {
        *(PWCHAR)((PCHAR)Buffer + Length) = UNICODE_NULL;
        Length += sizeof(UNICODE_NULL);
    }

    RtlInitUnicodeString(&ValueName, Name);
    NtSetValueKey(KeyHandle, &ValueName, TITLE_INDEX_VALUE, Type, Buffer, Length);
    ExFreePool(Buffer);
}

#if defined(_RISCV64_)

//
// The identification of a processor of RISC-V is in registers of machine mode, which
// the firmware reads for the kernel (SBI, the base extension): the vendor by its
// number with JEDEC, and numbers of the vendor's own for the core and its version.
//

#define SBI_GET_MVENDORID 4
#define SBI_GET_MARCHID 5
#define SBI_GET_MIMPID 6

static
ULONG64
CmpSbiBase (
    IN ULONG64 Function
    )
{
    register ULONG64 Error __asm__ ("a0") = 0;
    register ULONG64 Value __asm__ ("a1") = 0;
    register ULONG64 Number __asm__ ("a6") = Function;
    register ULONG64 Extension __asm__ ("a7") = 0x10;

    __asm__ volatile ("ecall" : "+r" (Error), "+r" (Value) : "r" (Number), "r" (Extension) : "memory");
    return (Error == 0) ? Value : 0;
}

#endif

//
// Enter the processors in the hardware description: the key
// CentralProcessor\<number> of each with its identifier and its vendor's, as
// the x86 and IA64 kernels make them from what the processor says of itself.
// (A system loaded from ARC firmware has them from the firmware's
// configuration tree; the EFI loader's tree has no processors.) The session
// manager makes PROCESSOR_IDENTIFIER of them and does not start without.
//

VOID
CmpDescribeProcessors (
    VOID
    )
{
    OBJECT_ATTRIBUTES ObjectAttributes;
    UNICODE_STRING Name;
    HANDLE SystemHandle;
    HANDLE ParentHandle;
    HANDLE KeyHandle;
    WCHAR Buffer[80];
    PWSTR Vendor;
    ULONG Disposition;
    ULONG Number;
    ULONG Id;
    NTSTATUS Status;

    InitializeObjectAttributes(&ObjectAttributes,
                               &CmRegistryMachineHardwareDescriptionSystemName,
                               OBJ_CASE_INSENSITIVE,
                               NULL,
                               NULL);
    Status = NtOpenKey(&SystemHandle, KEY_READ | KEY_WRITE, &ObjectAttributes);
    if (!NT_SUCCESS(Status)) {
        return;
    }

    RtlInitUnicodeString(&Name, L"CentralProcessor");
    InitializeObjectAttributes(&ObjectAttributes, &Name, OBJ_CASE_INSENSITIVE, SystemHandle, NULL);
    Status = NtCreateKey(&ParentHandle,
                         KEY_READ | KEY_WRITE,
                         &ObjectAttributes,
                         TITLE_INDEX_VALUE,
                         NULL,
                         REG_OPTION_VOLATILE,
                         &Disposition);
    NtClose(SystemHandle);
    if (!NT_SUCCESS(Status)) {
        return;
    }

    for (Number = 0; Number < (ULONG)KeNumberProcessors; Number += 1) {
        swprintf(Buffer, L"%u", Number);
        RtlInitUnicodeString(&Name, Buffer);
        InitializeObjectAttributes(&ObjectAttributes, &Name, OBJ_CASE_INSENSITIVE, ParentHandle, NULL);
        Status = NtCreateKey(&KeyHandle,
                             KEY_READ | KEY_WRITE,
                             &ObjectAttributes,
                             TITLE_INDEX_VALUE,
                             NULL,
                             REG_OPTION_VOLATILE,
                             &Disposition);
        if (!NT_SUCCESS(Status)) {
            break;
        }

#if defined(_RISCV64_)

        if (Disposition == REG_CREATED_NEW_KEY) {
            swprintf(Buffer,
                     L"RISC-V (64-bit) Family 1 Model %I64X Revision %I64X",
                     CmpSbiBase(SBI_GET_MARCHID),
                     CmpSbiBase(SBI_GET_MIMPID));

#else

        //
        // The main identification register: the implementer in its top
        // byte, the part number, the variant and the revision (the level and
        // the revision of the system, ke\arm64\initkr.c). The processors of
        // a system are taken to be alike.
        //

        Id = PCR->ProcessorId;
        if (Disposition == REG_CREATED_NEW_KEY) {
            swprintf(Buffer,
                     L"ARMv8 (64-bit) Family 8 Model %X Revision %X",
                     (Id >> 4) & 0xfff,
                     ((Id >> 12) & 0xf00) | (Id & 0xf));

#endif

            RtlInitUnicodeString(&Name, L"Identifier");
            NtSetValueKey(KeyHandle,
                          &Name,
                          TITLE_INDEX_VALUE,
                          REG_SZ,
                          Buffer,
                          (ULONG)((wcslen(Buffer) + 1) * sizeof(WCHAR)));

#if defined(_RISCV64_)

            Id = (ULONG)CmpSbiBase(SBI_GET_MVENDORID);
            switch (Id) {
            case 0x31e: Vendor = L"Andes Technology"; break;
            case 0x489: Vendor = L"SiFive, Inc."; break;
            case 0x5b7: Vendor = L"T-Head Semiconductor"; break;
            case 0x710: Vendor = L"SpacemiT"; break;
            default: Vendor = L"Unknown"; break;
            }

#else

            switch (Id >> 24) {
            case 0x41: Vendor = L"ARM Limited"; break;
            case 0x42: Vendor = L"Broadcom Corporation"; break;
            case 0x43: Vendor = L"Cavium Inc."; break;
            case 0x4e: Vendor = L"NVIDIA Corporation"; break;
            case 0x51: Vendor = L"Qualcomm Technologies Inc"; break;
            case 0x53: Vendor = L"Samsung Electronics Co., Ltd."; break;
            case 0x61: Vendor = L"Apple Inc."; break;
            case 0xc0: Vendor = L"Ampere Computing"; break;
            default: Vendor = L"Unknown"; break;
            }

#endif

            RtlInitUnicodeString(&Name, L"VendorIdentifier");
            NtSetValueKey(KeyHandle,
                          &Name,
                          TITLE_INDEX_VALUE,
                          REG_SZ,
                          Vendor,
                          (ULONG)((wcslen(Vendor) + 1) * sizeof(WCHAR)));
        }
        NtClose(KeyHandle);
    }
    NtClose(ParentHandle);
}

//
// The display controller of a machine with UEFI firmware: the frame buffer
// the firmware's graphics output protocol left, which the loader hands over
// in the loader block. It is entered in the hardware description as the
// firmware of a RISC machine describes its display controller, under a bus
// of its own, for the video miniport driver that takes it there (efifb,
// whose efivdeo.h has this structure: the two are kept alike by hand).
//

#define EFI_VIDEO_IDENTIFIER L"UEFI Frame Buffer"
#define EFI_VIDEO_BUS_IDENTIFIER L"UEFI-Internal Bus"

typedef struct _EFI_VIDEO_CONFIGURATION_DATA {
    USHORT Version;
    USHORT Revision;
    ULONG Width;
    ULONG Height;
    ULONG PixelsPerScanLine;
    ULONG RedMask;
    ULONG GreenMask;
    ULONG BlueMask;
    ULONG Reserved;
    ULONGLONG FrameBase;
    ULONGLONG FrameSize;
} EFI_VIDEO_CONFIGURATION_DATA, *PEFI_VIDEO_CONFIGURATION_DATA;

static
NTSTATUS
CmpCreateComponentKey (
    IN HANDLE ParentHandle,
    IN PWSTR Name,
    IN PWSTR Identifier,
    IN PVOID ConfigurationData,
    IN ULONG ConfigurationDataLength,
    OUT PHANDLE KeyHandle
    )

/*++

Routine Description:

    Makes the key of a component of the hardware description with the three
    values a component has: its information, its identifier and its
    configuration data (which begins with the interface type and the number
    of the bus, as that of a component the firmware describes).

--*/

{
    OBJECT_ATTRIBUTES ObjectAttributes;
    UNICODE_STRING String;
    CONFIGURATION_COMPONENT Component;
    ULONG Disposition;
    NTSTATUS Status;

    RtlInitUnicodeString(&String, Name);
    InitializeObjectAttributes(&ObjectAttributes, &String, OBJ_CASE_INSENSITIVE, ParentHandle, NULL);
    Status = NtCreateKey(KeyHandle,
                         KEY_READ | KEY_WRITE,
                         &ObjectAttributes,
                         TITLE_INDEX_VALUE,
                         NULL,
                         REG_OPTION_VOLATILE,
                         &Disposition);

    if (!NT_SUCCESS(Status)) {
        return Status;
    }

    RtlZeroMemory(&Component, sizeof(Component));
    Component.AffinityMask = 0xffffffff;
    RtlInitUnicodeString(&String, L"Component Information");
    NtSetValueKey(*KeyHandle,
                  &String,
                  TITLE_INDEX_VALUE,
                  REG_BINARY,
                  &Component.Flags,
                  FIELD_OFFSET(CONFIGURATION_COMPONENT, ConfigurationDataLength) -
                      FIELD_OFFSET(CONFIGURATION_COMPONENT, Flags));

    RtlInitUnicodeString(&String, L"Identifier");
    NtSetValueKey(*KeyHandle,
                  &String,
                  TITLE_INDEX_VALUE,
                  REG_SZ,
                  Identifier,
                  (ULONG)(wcslen(Identifier) + 1) * sizeof(WCHAR));

    RtlInitUnicodeString(&String, L"Configuration Data");
    NtSetValueKey(*KeyHandle,
                  &String,
                  TITLE_INDEX_VALUE,
                  REG_FULL_RESOURCE_DESCRIPTOR,
                  ConfigurationData,
                  ConfigurationDataLength);

    return STATUS_SUCCESS;
}

VOID
CmpDescribeDisplay (
    IN PLOADER_PARAMETER_BLOCK LoaderBlock
    )

/*++

Routine Description:

    Enters the firmware's frame buffer in the hardware description, if the
    loader found one: a multifunction adapter (an internal bus) and the
    display controller on it.

--*/

{
#if defined(_RISCV64_)
    PRISCV64_LOADER_BLOCK Block = &LoaderBlock->u.RiscV64;
#else
    PARM64_LOADER_BLOCK Block = &LoaderBlock->u.Arm64;
#endif
    OBJECT_ATTRIBUTES ObjectAttributes;
    UNICODE_STRING Name;
    HANDLE SystemHandle;
    HANDLE ParentHandle;
    HANDLE BusHandle;
    HANDLE ControllerHandle;
    HANDLE KeyHandle;
    WCHAR Buffer[16];
    ULONG Disposition;
    ULONG Number;
    ULONG ResultLength;
    struct {
        KEY_VALUE_PARTIAL_INFORMATION Information;
        UCHAR Data[32];
    } ValueBuffer;
    NTSTATUS Status;
    struct {
        ULONG InterfaceType;
        ULONG BusNumber;
        CM_PARTIAL_RESOURCE_LIST List;
    } BusData;
    struct {
        ULONG InterfaceType;
        ULONG BusNumber;
        EFI_VIDEO_CONFIGURATION_DATA Video;
    } VideoData;

    if (Block->FrameBufferBase == 0) {
        return;
    }

    InitializeObjectAttributes(&ObjectAttributes,
                               &CmRegistryMachineHardwareDescriptionSystemName,
                               OBJ_CASE_INSENSITIVE,
                               NULL,
                               NULL);

    Status = NtOpenKey(&SystemHandle, KEY_READ | KEY_WRITE, &ObjectAttributes);
    if (!NT_SUCCESS(Status)) {
        return;
    }

    RtlInitUnicodeString(&Name, L"MultifunctionAdapter");
    InitializeObjectAttributes(&ObjectAttributes, &Name, OBJ_CASE_INSENSITIVE, SystemHandle, NULL);
    Status = NtCreateKey(&ParentHandle,
                         KEY_READ | KEY_WRITE,
                         &ObjectAttributes,
                         TITLE_INDEX_VALUE,
                         NULL,
                         REG_OPTION_VOLATILE,
                         &Disposition);

    NtClose(SystemHandle);
    if (!NT_SUCCESS(Status)) {
        return;
    }

    //
    // The first number no adapter has yet.
    //

    //
    // The controller goes on the first internal bus the description has: the
    // video port driver numbers the display controllers it asks for across the
    // buses of one type, so the first controller has to be on the first bus
    // (the loader describes one, the ACPI BIOS). A bus of its own is made
    // where there is none.
    //

    BusHandle = NULL;
    for (Number = 0; Number < 32; Number += 1) {
        swprintf(Buffer, L"%u", Number);
        RtlInitUnicodeString(&Name, Buffer);
        InitializeObjectAttributes(&ObjectAttributes, &Name, OBJ_CASE_INSENSITIVE, ParentHandle, NULL);
        Status = NtOpenKey(&KeyHandle, KEY_READ | KEY_WRITE, &ObjectAttributes);
        if (!NT_SUCCESS(Status)) {
            break;
        }

        RtlInitUnicodeString(&Name, L"Configuration Data");
        Status = NtQueryValueKey(KeyHandle,
                                 &Name,
                                 KeyValuePartialInformation,
                                 &ValueBuffer,
                                 sizeof(ValueBuffer),
                                 &ResultLength);

        if ((NT_SUCCESS(Status) || (Status == STATUS_BUFFER_OVERFLOW)) &&
            (ValueBuffer.Information.DataLength >= 2 * sizeof(ULONG)) &&
            (*(PULONG)ValueBuffer.Information.Data == (ULONG)Internal)) {
            BusHandle = KeyHandle;
            break;
        }

        NtClose(KeyHandle);
    }

    if (BusHandle == NULL) {
        RtlZeroMemory(&BusData, sizeof(BusData));
        BusData.InterfaceType = Internal;
        BusData.BusNumber = 0;
        Status = CmpCreateComponentKey(ParentHandle,
                                       Buffer,
                                       EFI_VIDEO_BUS_IDENTIFIER,
                                       &BusData,
                                       FIELD_OFFSET(CM_FULL_RESOURCE_DESCRIPTOR, PartialResourceList.PartialDescriptors),
                                       &BusHandle);

        if (!NT_SUCCESS(Status)) {
            NtClose(ParentHandle);
            return;
        }
    }

    NtClose(ParentHandle);

    RtlInitUnicodeString(&Name, L"DisplayController");
    InitializeObjectAttributes(&ObjectAttributes, &Name, OBJ_CASE_INSENSITIVE, BusHandle, NULL);
    Status = NtCreateKey(&ControllerHandle,
                         KEY_READ | KEY_WRITE,
                         &ObjectAttributes,
                         TITLE_INDEX_VALUE,
                         NULL,
                         REG_OPTION_VOLATILE,
                         &Disposition);

    NtClose(BusHandle);
    if (!NT_SUCCESS(Status)) {
        return;
    }

    //
    // A display controller the firmware's configuration tree describes
    // (the Raspberry Pi's VideoCore, which has a driver of its own) stays
    // the display controller: the frame buffer is its, and is not described
    // a second time under the same name.
    //

    RtlInitUnicodeString(&Name, L"0");
    InitializeObjectAttributes(&ObjectAttributes, &Name, OBJ_CASE_INSENSITIVE, ControllerHandle, NULL);
    Status = NtOpenKey(&KeyHandle, KEY_READ, &ObjectAttributes);
    if (NT_SUCCESS(Status)) {
        NtClose(KeyHandle);
        NtClose(ControllerHandle);
        return;
    }

    RtlZeroMemory(&VideoData, sizeof(VideoData));
    VideoData.InterfaceType = Internal;
    VideoData.BusNumber = 0;
    VideoData.Video.Version = 1;
    VideoData.Video.Revision = 0;
    VideoData.Video.Width = Block->FrameBufferWidth;
    VideoData.Video.Height = Block->FrameBufferHeight;
    VideoData.Video.PixelsPerScanLine = Block->FrameBufferPixelsPerScanLine;
    VideoData.Video.RedMask = Block->FrameBufferRedMask;
    VideoData.Video.GreenMask = Block->FrameBufferGreenMask;
    VideoData.Video.BlueMask = Block->FrameBufferBlueMask;
    VideoData.Video.FrameBase = Block->FrameBufferBase;
    VideoData.Video.FrameSize = Block->FrameBufferSize;
    Status = CmpCreateComponentKey(ControllerHandle,
                                   L"0",
                                   EFI_VIDEO_IDENTIFIER,
                                   &VideoData,
                                   sizeof(VideoData),
                                   &KeyHandle);

    NtClose(ControllerHandle);
    if (NT_SUCCESS(Status)) {
        NtClose(KeyHandle);
    }
}

NTSTATUS
CmpInitializeMachineDependentConfiguration (
    IN PLOADER_PARAMETER_BLOCK LoaderBlock
    )

/*++

Routine Description:

    This routine creates the ARM specific entries in the registry: the system
    and video firmware dates and versions of the system component.

Arguments:

    LoaderBlock - supplies a pointer to the LoaderBlock passed in from the
                  OS Loader.

Returns:

    NTSTATUS code for sucess or reason of failure.

--*/

{
    PCONFIGURATION_COMPONENT_DATA SystemEntry = LoaderBlock->ConfigurationRoot;
    PCM_PARTIAL_RESOURCE_LIST List;
    PARM_SYSTEM_FIRMWARE_DATA Firmware;
    OBJECT_ATTRIBUTES ObjectAttributes;
    HANDLE KeyHandle;
    NTSTATUS Status;

    CmpDescribeProcessors();
    CmpDescribeDisplay(LoaderBlock);

    if (SystemEntry == NULL || SystemEntry->ConfigurationData == NULL ||
        SystemEntry->ComponentEntry.ConfigurationDataLength <
            sizeof(CM_PARTIAL_RESOURCE_LIST) + sizeof(ARM_SYSTEM_FIRMWARE_DATA)) {
        return STATUS_SUCCESS;
    }

    List = (PCM_PARTIAL_RESOURCE_LIST)SystemEntry->ConfigurationData;
    if (List->Count != 1 ||
        List->PartialDescriptors[0].Type != CmResourceTypeDeviceSpecific ||
        List->PartialDescriptors[0].u.DeviceSpecificData.DataSize < sizeof(ARM_SYSTEM_FIRMWARE_DATA)) {
        return STATUS_SUCCESS;
    }
    Firmware = (PARM_SYSTEM_FIRMWARE_DATA)(List + 1);

    InitializeObjectAttributes(&ObjectAttributes,
                               &CmRegistryMachineHardwareDescriptionSystemName,
                               OBJ_CASE_INSENSITIVE,
                               NULL,
                               NULL);

    Status = NtOpenKey(&KeyHandle, KEY_READ | KEY_WRITE, &ObjectAttributes);
    if (!NT_SUCCESS(Status)) {
        return Status;
    }

    CmpSetFirmwareValue(KeyHandle, L"SystemBiosDate", REG_SZ,
                        Firmware->SystemFirmwareDate, sizeof(Firmware->SystemFirmwareDate));
    CmpSetFirmwareValue(KeyHandle, L"SystemBiosVersion", REG_MULTI_SZ,
                        Firmware->SystemFirmwareVersion, sizeof(Firmware->SystemFirmwareVersion));
    CmpSetFirmwareValue(KeyHandle, L"VideoBiosDate", REG_SZ,
                        Firmware->VideoFirmwareDate, sizeof(Firmware->VideoFirmwareDate));
    CmpSetFirmwareValue(KeyHandle, L"VideoBiosVersion", REG_MULTI_SZ,
                        Firmware->VideoFirmwareVersion, sizeof(Firmware->VideoFirmwareVersion));

    NtClose(KeyHandle);
    return STATUS_SUCCESS;
}
