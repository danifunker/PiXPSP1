/*++

    This program is free software; you can redistribute it and/or modify it under the terms of
    the GNU General Public License version 2 as published by the Free Software Foundation.
    It is written from the v3d driver of the Linux kernel (drivers/gpu/drm/v3d: Copyright (C)
    2014-2018 Broadcom, Copyright (C) 2019 Raspberry Pi), whose register definitions and
    procedures it follows.

Module Name:

    bcmv3d.c

Abstract:

    The driver of the 3D core of the Raspberry Pi 4 (BCM2711: VideoCore VI, V3D 4.2): the
    kernel half of hardware OpenGL on the port, under Mesa's v3d driver (MESA-PORT.md).

    This is its first step: the driver loads, and when a program asks (IOCTL_BCMV3D_GET_INFO)
    it gives the core power and its clock through the VideoCore's mailbox, maps the registers
    and reads the identification of the hub and of core 0. Nothing is done to the core when the
    driver loads, so a board on which the registers cannot be read is not held up by it. To
    come: buffer objects and the core's MMU, the interrupt, the queue of jobs (the requests
    Mesa makes: MESA-PORT.md).

    The board is found by the audio node of the firmware's configuration tree, which carries
    the base of the peripherals and whether the processor is a BCM2711 (bcmsoundhw.h).

--*/

#include <ntddk.h>
#include "bcmsoundhw.h"
#include "bcmv3d.h"

PVOID BcmMailboxOpen(IN ULONG RegistersBase, IN ULONG RegistersLength);
BOOLEAN BcmMailboxProperty(IN PVOID Context, IN OUT PULONG Message, IN ULONG Words);

//
// The mailbox: its registers in the peripherals; the property tags of the power domains and
// the clocks (RPI_FIRMWARE_* of Linux), the domain and the clock of the core.
//

#define MAILBOX_OFFSET              0xB880
#define MAILBOX_LENGTH              0x40
#define TAG_GET_MAX_CLOCK_RATE      0x00030004
#define TAG_GET_DOMAIN_STATE        0x00030030
#define TAG_SET_CLOCK_RATE          0x00038002
#define TAG_SET_DOMAIN_STATE        0x00038030
#define POWER_DOMAIN_V3D            10
#define CLOCK_V3D                   5

//
// The registers (v3d_regs.h of Linux): the hub at 0xC00000 into the peripherals, core 0
// 0x4000 after it.
//

#define V3D_HUB_OFFSET              0xC00000
#define V3D_HUB_LENGTH              0x4000
#define V3D_CORE0_OFFSET            0xC04000
#define V3D_CORE_LENGTH             0x4000
#define V3D_HUB_IDENT0              0x0008
#define V3D_HUB_IDENT1              0x000C
#define V3D_HUB_IDENT2              0x0010
#define V3D_HUB_IDENT3              0x0014
#define V3D_HUB_IDENT1_TVER(x)      ((x) & 0xF)
#define V3D_HUB_IDENT1_REV(x)       (((x) >> 4) & 0xF)
#define V3D_CTL_IDENT0              0x0000
#define V3D_CTL_IDENT1              0x0004
#define V3D_CTL_IDENT2              0x0008

typedef struct _V3D_DEVICE {
    FAST_MUTEX Lock;
    BOOLEAN Probed;
    PVOID Mailbox;
    PUCHAR Hub;
    PUCHAR Core;
    CM_BCMSOUND_DEVICE_DATA Board;
    BOOLEAN BoardFound;
    BCMV3D_INFO Info;
} V3D_DEVICE, *PV3D_DEVICE;

#define V3D_READ(Base, Offset)  READ_REGISTER_ULONG((PULONG)((Base) + (Offset)))

NTSTATUS
DriverEntry (
    IN PDRIVER_OBJECT DriverObject,
    IN PUNICODE_STRING RegistryPath
    );

//
// The board, from the audio node of the configuration tree.
//

static NTSTATUS
V3dSaveBoard (
    IN PWSTR ValueName,
    IN ULONG ValueType,
    IN PVOID ValueData,
    IN ULONG ValueLength,
    IN PVOID Context,
    IN PVOID EntryContext
    )
{
    PV3D_DEVICE Device = Context;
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
        RtlCopyMemory(&Device->Board, Partial + 1, sizeof(CM_BCMSOUND_DEVICE_DATA));
        Device->BoardFound = (BOOLEAN)(Device->Board.PeripheralBase != 0);
    }

    return STATUS_SUCCESS;
}

static VOID
V3dFindBoard (
    IN PV3D_DEVICE Device
    )
{
    WCHAR Path[] = L"\\Registry\\Machine\\Hardware\\Description\\System\\MultifunctionAdapter\\0\\AudioController\\#";
    RTL_QUERY_REGISTRY_TABLE QueryTable[2];
    PWCHAR Mark = wcschr(Path, L'#');
    ULONG Controller;

    for (Controller = 0; Controller < 4 && !Device->BoardFound; Controller += 1) {
        *Mark = (WCHAR)(L'0' + Controller);
        RtlZeroMemory(QueryTable, sizeof(QueryTable));
        QueryTable[0].QueryRoutine = V3dSaveBoard;
        QueryTable[0].Name = L"Configuration Data";
        QueryTable[0].DefaultType = REG_NONE;
        if (!NT_SUCCESS(RtlQueryRegistryValues(RTL_REGISTRY_ABSOLUTE, Path, QueryTable, Device, NULL))) {
            break;
        }
    }
}

static BOOLEAN
V3dMailboxTag (
    IN PV3D_DEVICE Device,
    IN ULONG Tag,
    IN ULONG Words,
    IN OUT PULONG Values
    )

/*++

Routine Description:

    One property tag with up to three value words sent to the VideoCore; the
    answer replaces the values.

--*/

{
    ULONG Message[9];
    ULONG Index;

    Message[0] = (5 + Words + 1) * sizeof(ULONG);
    Message[1] = 0;
    Message[2] = Tag;
    Message[3] = Words * sizeof(ULONG);
    Message[4] = Words * sizeof(ULONG);
    for (Index = 0; Index < Words; Index += 1) {
        Message[5 + Index] = Values[Index];
    }

    Message[5 + Words] = 0;
    if (!BcmMailboxProperty(Device->Mailbox, Message, 5 + Words + 1)) {
        return FALSE;
    }

    for (Index = 0; Index < Words; Index += 1) {
        Values[Index] = Message[5 + Index];
    }

    return TRUE;
}

static VOID
V3dProbe (
    IN PV3D_DEVICE Device
    )

/*++

Routine Description:

    The core given power and its clock, its registers mapped and its
    identification read: v3d_platform_drm_probe of Linux as far as that, with
    the power domain and the clock asked of the VideoCore's firmware. Called
    once, with the lock of the device held, at PASSIVE_LEVEL.

--*/

{
    PBCMV3D_INFO Info = &Device->Info;
    PHYSICAL_ADDRESS Address;
    ULONG Values[3];

    Info->BoardRevision = Device->Board.BoardRevision;
    Info->PeripheralBase = Device->Board.PeripheralBase;
    if (!Device->BoardFound) {
        Info->Status = BCMV3D_NO_BOARD;
        return;
    }

    if ((Device->Board.Flags & BCMSOUND_BCM2711) == 0) {
        Info->Status = BCMV3D_NOT_BCM2711;
        return;
    }

    Device->Mailbox = BcmMailboxOpen(Device->Board.PeripheralBase + MAILBOX_OFFSET, MAILBOX_LENGTH);
    if (Device->Mailbox == NULL) {
        Info->Status = BCMV3D_NO_MAILBOX;
        return;
    }

    Values[0] = POWER_DOMAIN_V3D;
    Values[1] = 1;
    if (!V3dMailboxTag(Device, TAG_SET_DOMAIN_STATE, 2, Values)) {
        Info->Status = BCMV3D_POWER_REFUSED;
        return;
    }

    Values[0] = POWER_DOMAIN_V3D;
    Values[1] = 0;
    if (!V3dMailboxTag(Device, TAG_GET_DOMAIN_STATE, 2, Values)) {
        Info->Status = BCMV3D_POWER_REFUSED;
        return;
    }

    if ((Values[1] & 1) == 0) {
        Info->Status = BCMV3D_POWER_OFF;
        return;
    }

    Values[0] = CLOCK_V3D;
    Values[1] = 0;
    if (!V3dMailboxTag(Device, TAG_GET_MAX_CLOCK_RATE, 2, Values) || Values[1] == 0) {
        Info->Status = BCMV3D_CLOCK_REFUSED;
        return;
    }

    Info->ClockRate = Values[1];
    Values[0] = CLOCK_V3D;
    Values[1] = Info->ClockRate;
    Values[2] = 0;
    if (!V3dMailboxTag(Device, TAG_SET_CLOCK_RATE, 3, Values)) {
        Info->Status = BCMV3D_CLOCK_REFUSED;
        return;
    }

    Address.QuadPart = Device->Board.PeripheralBase + V3D_HUB_OFFSET;
    Device->Hub = MmMapIoSpace(Address, V3D_HUB_LENGTH, MmNonCached);
    Address.QuadPart = Device->Board.PeripheralBase + V3D_CORE0_OFFSET;
    Device->Core = MmMapIoSpace(Address, V3D_CORE_LENGTH, MmNonCached);
    if (Device->Hub == NULL || Device->Core == NULL) {
        Info->Status = BCMV3D_NO_MAPPING;
        return;
    }

    Info->HubIdent[0] = V3D_READ(Device->Hub, V3D_HUB_IDENT0);
    Info->HubIdent[1] = V3D_READ(Device->Hub, V3D_HUB_IDENT1);
    Info->HubIdent[2] = V3D_READ(Device->Hub, V3D_HUB_IDENT2);
    Info->HubIdent[3] = V3D_READ(Device->Hub, V3D_HUB_IDENT3);
    Info->CoreIdent[0] = V3D_READ(Device->Core, V3D_CTL_IDENT0);
    Info->CoreIdent[1] = V3D_READ(Device->Core, V3D_CTL_IDENT1);
    Info->CoreIdent[2] = V3D_READ(Device->Core, V3D_CTL_IDENT2);
    Info->Version = V3D_HUB_IDENT1_TVER(Info->HubIdent[1]) * 10 + V3D_HUB_IDENT1_REV(Info->HubIdent[1]);
    Info->Status = BCMV3D_READY;
}

static NTSTATUS
V3dCreateClose (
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
V3dDeviceControl (
    IN PDEVICE_OBJECT DeviceObject,
    IN PIRP Irp
    )
{
    PV3D_DEVICE Device = DeviceObject->DeviceExtension;
    PIO_STACK_LOCATION Stack = IoGetCurrentIrpStackLocation(Irp);
    NTSTATUS Status = STATUS_INVALID_DEVICE_REQUEST;
    ULONG Information = 0;

    switch (Stack->Parameters.DeviceIoControl.IoControlCode) {
    case IOCTL_BCMV3D_GET_INFO:
        if (Stack->Parameters.DeviceIoControl.OutputBufferLength < sizeof(BCMV3D_INFO)) {
            Status = STATUS_BUFFER_TOO_SMALL;
            break;
        }

        ExAcquireFastMutex(&Device->Lock);
        if (!Device->Probed) {
            V3dProbe(Device);
            Device->Probed = TRUE;
        }

        RtlCopyMemory(Irp->AssociatedIrp.SystemBuffer, &Device->Info, sizeof(BCMV3D_INFO));
        ExReleaseFastMutex(&Device->Lock);
        Information = sizeof(BCMV3D_INFO);
        Status = STATUS_SUCCESS;
        break;

    default:
        break;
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
    UNICODE_STRING DosName;
    PDEVICE_OBJECT DeviceObject;
    PV3D_DEVICE Device;
    NTSTATUS Status;

    UNREFERENCED_PARAMETER(RegistryPath);

    RtlInitUnicodeString(&DeviceName, BCMV3D_DEVICE_NAME);
    Status = IoCreateDevice(DriverObject, sizeof(V3D_DEVICE), &DeviceName, FILE_DEVICE_UNKNOWN, 0, FALSE,
                            &DeviceObject);
    if (!NT_SUCCESS(Status)) {
        return Status;
    }

    Device = DeviceObject->DeviceExtension;
    RtlZeroMemory(Device, sizeof(V3D_DEVICE));
    ExInitializeFastMutex(&Device->Lock);
    V3dFindBoard(Device);

    RtlInitUnicodeString(&DosName, BCMV3D_DOS_NAME);
    Status = IoCreateSymbolicLink(&DosName, &DeviceName);
    if (!NT_SUCCESS(Status)) {
        IoDeleteDevice(DeviceObject);
        return Status;
    }

    DriverObject->MajorFunction[IRP_MJ_CREATE] = V3dCreateClose;
    DriverObject->MajorFunction[IRP_MJ_CLOSE] = V3dCreateClose;
    DriverObject->MajorFunction[IRP_MJ_DEVICE_CONTROL] = V3dDeviceControl;
    return STATUS_SUCCESS;
}
