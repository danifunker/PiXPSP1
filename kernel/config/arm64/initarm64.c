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
            RtlInitUnicodeString(&Name, L"Identifier");
            NtSetValueKey(KeyHandle,
                          &Name,
                          TITLE_INDEX_VALUE,
                          REG_SZ,
                          Buffer,
                          (ULONG)((wcslen(Buffer) + 1) * sizeof(WCHAR)));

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
