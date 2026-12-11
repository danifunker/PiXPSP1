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
#include "piarm64.h"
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

//
// The power management block and the bridge of the core (bcm2835-power.c of Linux). On the
// BCM2711 the power switches of the block are not run; the reset of the core is released in
// PM_GRAFX and the two sides of its asynchronous bridge are opened, in the bridge block that
// Linux calls rpivid_asb.
//

#define PM_OFFSET                   0x100000
#define PM_LENGTH                   0x114
#define PM_GRAFX                    0x10C
#define PM_V3DRSTN                  0x00000040
#define PM_PASSWORD                 0x5A000000
#define ASB_OFFSET                  0xC11000
#define ASB_LENGTH                  0x24
#define ASB_V3D_S_CTRL              0x08
#define ASB_V3D_M_CTRL              0x0C
#define ASB_AXI_BRDG_ID             0x20
#define ASB_REQ_STOP                0x00000001
#define ASB_ACK                     0x00000002
#define ASB_BRDG_ID                 0x62726467      // "BRDG"
#define V3D_NO_ANSWER               0xDEADBEEF      // what the bus gives for a block that is held

typedef struct _V3D_DEVICE {
    FAST_MUTEX Lock;
    BOOLEAN Probed;
    PVOID Mailbox;
    PUCHAR Hub;
    PUCHAR Core;
    PUCHAR Pm;
    PUCHAR Asb;
    PULONG PageTable;
    ULONG PageTablePhysical;
    PVOID Scratch;
    ULONG ScratchPhysical;
    BOOLEAN Started;
    PKINTERRUPT Interrupt;
    KDPC Dpc;
    KEVENT JobDone;
    ULONG InterruptStatus;
    ULONG CoreStatus;
    LIST_ENTRY BoList;
    ULONG NextHandle;
    BCMV3D_STATS Stats;
    CM_BCMSOUND_DEVICE_DATA Board;
    BOOLEAN BoardFound;
    BCMV3D_INFO Info;
} V3D_DEVICE, *PV3D_DEVICE;

#define V3D_READ(Base, Offset)  READ_REGISTER_ULONG((PULONG)((Base) + (Offset)))
#define V3D_WRITE(Base, Offset, Value)  WRITE_REGISTER_ULONG((PULONG)((Base) + (Offset)), (Value))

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

static BOOLEAN
V3dOpenBridge (
    IN PV3D_DEVICE Device,
    IN ULONG Register
    )

/*++

Routine Description:

    One side of the bridge of the core opened: bcm2835_asb_control of Linux,
    enabling. The stop request is taken away and the acknowledge waited to
    fall.

--*/

{
    ULONG Tries;

    V3D_WRITE(Device->Asb, Register, PM_PASSWORD | (V3D_READ(Device->Asb, Register) & ~ASB_REQ_STOP));
    for (Tries = 0; Tries < 1000; Tries += 1) {
        if ((V3D_READ(Device->Asb, Register) & ASB_ACK) == 0) {
            return TRUE;
        }

        KeStallExecutionProcessor(1);
    }

    return FALSE;
}

static PUCHAR
V3dMap (
    IN PV3D_DEVICE Device,
    IN PUCHAR Mapped,
    IN ULONG Offset,
    IN ULONG Length
    )
{
    PHYSICAL_ADDRESS Address;

    if (Mapped != NULL) {
        return Mapped;
    }

    Address.QuadPart = Device->Board.PeripheralBase + Offset;
    return MmMapIoSpace(Address, Length, MmNonCached);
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

    if (Device->Mailbox == NULL) {
        Device->Mailbox = BcmMailboxOpen(Device->Board.PeripheralBase + MAILBOX_OFFSET, MAILBOX_LENGTH);
    }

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

    Device->Hub = V3dMap(Device, Device->Hub, V3D_HUB_OFFSET, V3D_HUB_LENGTH);
    Device->Core = V3dMap(Device, Device->Core, V3D_CORE0_OFFSET, V3D_CORE_LENGTH);
    Device->Pm = V3dMap(Device, Device->Pm, PM_OFFSET, PM_LENGTH);
    Device->Asb = V3dMap(Device, Device->Asb, ASB_OFFSET, ASB_LENGTH);
    if (Device->Hub == NULL || Device->Core == NULL || Device->Pm == NULL || Device->Asb == NULL) {
        Info->Status = BCMV3D_NO_MAPPING;
        return;
    }

    //
    // What the firmware left: the reset and the bridge as found, and whether the hub answers
    // already.
    //

    Info->PmGrafx[0] = V3D_READ(Device->Pm, PM_GRAFX);
    Info->AsbId = V3D_READ(Device->Asb, ASB_AXI_BRDG_ID);
    Info->AsbMaster[0] = V3D_READ(Device->Asb, ASB_V3D_M_CTRL);
    Info->AsbSlave[0] = V3D_READ(Device->Asb, ASB_V3D_S_CTRL);
    Info->HubBefore = V3D_READ(Device->Hub, V3D_HUB_IDENT1);
    Info->BridgeOpened = 0;
    if (Info->AsbId != ASB_BRDG_ID) {
        Info->Status = BCMV3D_NO_BRIDGE;
        return;
    }

    //
    // bcm2835_asb_power_on of Linux: the reset of the core released, then the master and the
    // slave side of its bridge opened. The clock runs already.
    //

    KeStallExecutionProcessor(10);
    V3D_WRITE(Device->Pm, PM_GRAFX, PM_PASSWORD | (V3D_READ(Device->Pm, PM_GRAFX) & 0x00FFFFFF) | PM_V3DRSTN);
    KeStallExecutionProcessor(10);
    if (V3dOpenBridge(Device, ASB_V3D_M_CTRL)) {
        Info->BridgeOpened |= 1;
    }

    if (V3dOpenBridge(Device, ASB_V3D_S_CTRL)) {
        Info->BridgeOpened |= 2;
    }

    Info->PmGrafx[1] = V3D_READ(Device->Pm, PM_GRAFX);
    Info->AsbMaster[1] = V3D_READ(Device->Asb, ASB_V3D_M_CTRL);
    Info->AsbSlave[1] = V3D_READ(Device->Asb, ASB_V3D_S_CTRL);
    if (Info->BridgeOpened != 3) {
        Info->Status = BCMV3D_BRIDGE_SHUT;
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
    Info->Status = Info->HubIdent[1] == V3D_NO_ANSWER ? BCMV3D_NO_ANSWER : BCMV3D_READY;
}

//
// The memory management unit of the core and the texture formatting unit (v3d_mmu.c,
// v3d_sched.c and v3d_regs.h of Linux). All in the hub.
//

#define V3D_HUB_INT_STS             0x0050
#define V3D_HUB_INT_CLR             0x0058
#define V3D_HUB_INT_MSK_SET         0x0060
#define V3D_HUB_INT_TFUC            0x00000002
#define V3D_HUB_INT_ALL             0x0000003F
#define V3D_TFU_CS                  0x0400
#define V3D_TFU_CS_BUSY             0x00000001
#define V3D_TFU_ICFG                0x0408
#define V3D_TFU_ICFG_IOC            0x00000001
#define V3D_TFU_IIA                 0x040C
#define V3D_TFU_ICA                 0x0410
#define V3D_TFU_IIS                 0x0414
#define V3D_TFU_IUA                 0x0418
#define V3D_TFU_IOA                 0x041C
#define V3D_TFU_IOS                 0x0420
#define V3D_TFU_COEF0               0x0424
#define V3D_MMUC_CONTROL            0x1000
#define V3D_MMUC_CONTROL_FLUSHING   0x00000004
#define V3D_MMUC_CONTROL_FLUSH      0x00000002
#define V3D_MMUC_CONTROL_ENABLE     0x00000001
#define V3D_MMU_CTL                 0x1200
#define V3D_MMU_CTL_SETUP           0x060D0C01  // enable; invalid entry, write violation and cap: abort and interrupt
#define V3D_MMU_CTL_PT_INVALID_EN   0x00010000
#define V3D_MMU_CTL_TLB_CLEARING    0x00000080
#define V3D_MMU_CTL_TLB_CLEAR       0x00000004
#define V3D_MMU_PT_PA_BASE          0x1204
#define V3D_MMU_ILLEGAL_ADDR        0x1230
#define V3D_MMU_ILLEGAL_ADDR_ENABLE 0x80000000
#define V3D_MMU_VIO_ADDR            0x1234
#define V3D_MMU_PAGE_SHIFT          12
#define V3D_PT_LENGTH               (4096 * 1024)   // an entry for each 4 KB page of the 4 GB of the core
#define V3D_PTE_WRITEABLE           0x20000000
#define V3D_PTE_VALID               0x10000000
#define V3D_CTL_L2TFLSTA            0x0034
#define V3D_CTL_L2TFLEND            0x0038

//
// The test job: a 16 by 4 picture of RGBA8 in raster order made a texture in linear tile
// order (the micro tiles of 4 by 4 pixels one after another), which is the same bytes moved.
// One micro tile high: linear tile order is only for pictures one micro tile wide or high
// (v3d_get_lt_pixel_offset of Mesa). The first test, 16 by 16, was not such a picture: on the
// Pi 4 the job ran, every pixel was written and half were elsewhere than the test looked.
//

#define TEST_WIDTH                  16
#define TEST_HEIGHT                 4
#define TEST_SOURCE_PAGE            1
#define TEST_TARGET_PAGE            2
#define TFU_ICFG_RASTER_RGBA8       (4 << 9)        // format raster (0 << 18), texture type RGBA8
#define TFU_IOA_LINEARTILE          (3 << 3)

static BOOLEAN
V3dWaitClear (
    IN PV3D_DEVICE Device,
    IN ULONG Register,
    IN ULONG Bits
    )
{
    ULONG Tries;

    for (Tries = 0; Tries < 100000; Tries += 1) {
        if ((V3D_READ(Device->Hub, Register) & Bits) == 0) {
            return TRUE;
        }

        KeStallExecutionProcessor(1);
    }

    return FALSE;
}

static BOOLEAN
V3dMmuFlush (
    IN PV3D_DEVICE Device
    )
{
    V3D_WRITE(Device->Hub, V3D_MMUC_CONTROL, V3D_MMUC_CONTROL_FLUSH | V3D_MMUC_CONTROL_ENABLE);
    if (!V3dWaitClear(Device, V3D_MMUC_CONTROL, V3D_MMUC_CONTROL_FLUSHING)) {
        return FALSE;
    }

    V3D_WRITE(Device->Hub, V3D_MMU_CTL, V3D_READ(Device->Hub, V3D_MMU_CTL) | V3D_MMU_CTL_TLB_CLEAR);
    return V3dWaitClear(Device, V3D_MMU_CTL, V3D_MMU_CTL_TLB_CLEARING);
}

static PVOID
V3dAllocate (
    IN ULONG Length,
    OUT PULONG Physical
    )

/*++

Routine Description:

    Memory for the core: contiguous, in the first gigabyte (the addresses of
    the bus of the core are the physical ones, bcm2711-rpi-ds.dtsi), not
    cached, so that what the core writes is what is read.

--*/

{
    PHYSICAL_ADDRESS Lowest;
    PHYSICAL_ADDRESS Highest;
    PHYSICAL_ADDRESS Boundary;
    PVOID Memory;

    Lowest.QuadPart = 0;
    Highest.QuadPart = 0x3AFFFFFF;
    Boundary.QuadPart = 0;
    Memory = MmAllocateContiguousMemorySpecifyCache(Length, Lowest, Highest, Boundary, MmNonCached);
    if (Memory != NULL) {
        RtlZeroMemory(Memory, Length);
        *Physical = MmGetPhysicalAddress(Memory).LowPart;
    }

    return Memory;
}

static VOID
V3dSelfTest (
    IN PV3D_DEVICE Device,
    OUT PBCMV3D_TEST Test
    )

/*++

Routine Description:

    The first work asked of the core: its memory management unit given a page
    table (v3d_mmu_set_page_table of Linux), two pages entered in it, and the
    texture formatting unit told to make a texture in the second of the
    picture in the first (v3d_tfu_job_run). The interrupts of the hub stay
    masked: the end of the job is polled.

--*/

{
    PUCHAR Source;
    PUCHAR Target;
    ULONG SourcePhysical;
    ULONG TargetPhysical;
    ULONG Tries;
    ULONG X;
    ULONG Y;

    RtlZeroMemory(Test, sizeof(BCMV3D_TEST));
    if (Device->Info.Status != BCMV3D_READY) {
        Test->Status = BCMV3D_TEST_NO_CORE;
        return;
    }

    if (Device->PageTable == NULL) {
        Device->PageTable = V3dAllocate(V3D_PT_LENGTH, &Device->PageTablePhysical);
        Device->Scratch = V3dAllocate(PAGE_SIZE, &Device->ScratchPhysical);
    }

    Source = V3dAllocate(PAGE_SIZE, &SourcePhysical);
    Target = V3dAllocate(PAGE_SIZE, &TargetPhysical);
    if (Device->PageTable == NULL || Device->Scratch == NULL || Source == NULL || Target == NULL) {
        Test->Status = BCMV3D_TEST_NO_MEMORY;
        goto Done;
    }

    Test->PageTablePhysical = Device->PageTablePhysical;

    //
    // v3d_init_core, v3d_irq_reset with nothing let through, v3d_mmu_set_page_table.
    //

    V3D_WRITE(Device->Core, V3D_CTL_L2TFLSTA, 0);
    V3D_WRITE(Device->Core, V3D_CTL_L2TFLEND, 0xFFFFFFFF);
    V3D_WRITE(Device->Hub, V3D_HUB_INT_MSK_SET, 0xFFFFFFFF);
    V3D_WRITE(Device->Hub, V3D_HUB_INT_CLR, V3D_HUB_INT_ALL);

    Device->PageTable[TEST_SOURCE_PAGE] = V3D_PTE_VALID | V3D_PTE_WRITEABLE | (SourcePhysical >> V3D_MMU_PAGE_SHIFT);
    Device->PageTable[TEST_TARGET_PAGE] = V3D_PTE_VALID | V3D_PTE_WRITEABLE | (TargetPhysical >> V3D_MMU_PAGE_SHIFT);
    V3D_WRITE(Device->Hub, V3D_MMU_PT_PA_BASE, Device->PageTablePhysical >> V3D_MMU_PAGE_SHIFT);
    V3D_WRITE(Device->Hub, V3D_MMU_CTL, V3D_MMU_CTL_SETUP | V3D_MMU_CTL_PT_INVALID_EN);
    V3D_WRITE(Device->Hub, V3D_MMU_ILLEGAL_ADDR,
              (Device->ScratchPhysical >> V3D_MMU_PAGE_SHIFT) | V3D_MMU_ILLEGAL_ADDR_ENABLE);
    V3D_WRITE(Device->Hub, V3D_MMUC_CONTROL, V3D_MMUC_CONTROL_ENABLE);
    if (!V3dMmuFlush(Device)) {
        Test->MmuCtl = V3D_READ(Device->Hub, V3D_MMU_CTL);
        Test->Status = BCMV3D_TEST_MMU_STUCK;
        goto Unmap;
    }

    for (Y = 0; Y < TEST_HEIGHT; Y += 1) {
        for (X = 0; X < TEST_WIDTH; X += 1) {
            ((PULONG)Source)[Y * TEST_WIDTH + X] = 0xA5000000 | (Y << 16) | (X << 8) | (X ^ Y);
        }
    }

    RtlFillMemory(Target, TEST_WIDTH * TEST_HEIGHT * sizeof(ULONG), 0xEE);
    Test->TfuCs[0] = V3D_READ(Device->Hub, V3D_TFU_CS);

    V3D_WRITE(Device->Hub, V3D_TFU_IIA, TEST_SOURCE_PAGE << V3D_MMU_PAGE_SHIFT);
    V3D_WRITE(Device->Hub, V3D_TFU_IIS, TEST_WIDTH);
    V3D_WRITE(Device->Hub, V3D_TFU_ICA, 0);
    V3D_WRITE(Device->Hub, V3D_TFU_IUA, 0);
    V3D_WRITE(Device->Hub, V3D_TFU_IOA, (TEST_TARGET_PAGE << V3D_MMU_PAGE_SHIFT) | TFU_IOA_LINEARTILE);
    V3D_WRITE(Device->Hub, V3D_TFU_IOS, (TEST_HEIGHT << 16) | TEST_WIDTH);
    V3D_WRITE(Device->Hub, V3D_TFU_COEF0, 0);
    V3D_WRITE(Device->Hub, V3D_TFU_ICFG, TFU_ICFG_RASTER_RGBA8 | V3D_TFU_ICFG_IOC);

    for (Tries = 0; Tries < 200000; Tries += 1) {
        Test->IntSts = V3D_READ(Device->Hub, V3D_HUB_INT_STS);
        if ((Test->IntSts & V3D_HUB_INT_TFUC) != 0) {
            break;
        }

        KeStallExecutionProcessor(1);
    }

    Test->Microseconds = Tries;
    Test->TfuCs[1] = V3D_READ(Device->Hub, V3D_TFU_CS);
    Test->MmuCtl = V3D_READ(Device->Hub, V3D_MMU_CTL);
    Test->MmuVioAddr = V3D_READ(Device->Hub, V3D_MMU_VIO_ADDR);
    V3D_WRITE(Device->Hub, V3D_HUB_INT_CLR, V3D_HUB_INT_ALL);

    //
    // The texture against the picture: the pixel (X, Y) is in micro tile X/4, at
    // (Y%4) * 4 + X%4 in it.
    //

    for (Y = 0; Y < TEST_HEIGHT; Y += 1) {
        for (X = 0; X < TEST_WIDTH; X += 1) {
            ULONG Tile = X / 4;
            ULONG Written = ((PULONG)Target)[Tile * 16 + (Y % 4) * 4 + X % 4];

            if (Written != ((PULONG)Source)[Y * TEST_WIDTH + X]) {
                Test->Mismatches += 1;
            }

            if (Written != 0xEEEEEEEE) {
                Test->Changed += 1;
            }
        }
    }

    Test->Target[0] = ((PULONG)Target)[0];
    Test->Target[1] = ((PULONG)Target)[1];
    Test->Target[2] = ((PULONG)Target)[16];
    Test->Target[3] = ((PULONG)Target)[63];
    Test->Source[0] = ((PULONG)Source)[0];
    Test->Source[1] = ((PULONG)Source)[1];
    Test->Source[2] = ((PULONG)Source)[4];
    Test->Source[3] = ((PULONG)Source)[63];
    if ((Test->IntSts & V3D_HUB_INT_TFUC) == 0) {
        Test->Status = BCMV3D_TEST_NO_END;
    } else if (Test->Mismatches != 0) {
        Test->Status = BCMV3D_TEST_WRONG;
    } else {
        Test->Status = BCMV3D_TEST_PASSED;
    }

Unmap:

    //
    // The two pages out of the table again before they are freed.
    //

    Device->PageTable[TEST_SOURCE_PAGE] = 0;
    Device->PageTable[TEST_TARGET_PAGE] = 0;
    V3dMmuFlush(Device);

Done:
    if (Source != NULL) {
        MmFreeContiguousMemorySpecifyCache(Source, PAGE_SIZE, MmNonCached);
    }

    if (Target != NULL) {
        MmFreeContiguousMemorySpecifyCache(Target, PAGE_SIZE, MmNonCached);
    }
}

//
// Buffer objects (v3d_bo.c of Linux): memory of the system that the core sees through its
// page table, each at an address of the core's own, and that a program sees through a
// mapping of its own. A buffer belongs to the handle of the device it was made on and goes
// with it. The requests are those of Mesa's v3d driver, their structures as they are
// (include/drm-uapi/v3d_drm.h).
//

#define V3D_HUB_INT_MSK_CLR         0x0064
#define V3D_HUB_INT_MMU             0x00000038      // write violation, invalid entry, cap exceeded
#define V3D_CTL_INT_STS             0x0050
#define V3D_CTL_INT_CLR             0x0058
#define V3D_CTL_INT_MSK_SET         0x0060
#define V3D_HUB_UIFCFG              0x0004
#define V3D_INTERRUPT_LEVEL         3
#define V3D_INTERRUPT_VECTOR        106             // interrupt 74 of the GIC's shared ones
#define V3D_FIRST_PAGE              32              // the pages below are the self-test's
#define V3D_LAST_PAGE               0x000FFFFF
#define V3D_PAGE_ALIGN              32              // 128 KB, the granularity of the core's memory protection
#define V3D_BO_MAXIMUM              (256 * 1024 * 1024)

typedef struct _V3D_BO {
    LIST_ENTRY Links;                               // in the order of StartPage
    ULONG Handle;
    PFILE_OBJECT Owner;
    ULONG Pages;
    ULONG StartPage;
    PMDL Mdl;
    PVOID UserAddress;
    PEPROCESS UserProcess;
} V3D_BO, *PV3D_BO;

static BOOLEAN
V3dInterrupt (
    IN PKINTERRUPT Interrupt,
    IN PVOID Context
    )

/*++

Routine Description:

    The interrupt of the core (v3d_hub_irq and v3d_irq of Linux, as far as the
    driver goes): what the hub reports is taken and cleared, the end of a job
    of the texture formatting unit is passed to the DPC, and so is what core 0
    reports of its control lists (the end of binning, the end of rendering,
    the binner out of memory).

--*/

{
    PV3D_DEVICE Device = Context;
    ULONG Hub;
    ULONG Core;

    UNREFERENCED_PARAMETER(Interrupt);

    if (Device->Hub == NULL || Device->Core == NULL) {
        return FALSE;
    }

    Hub = V3D_READ(Device->Hub, V3D_HUB_INT_STS);
    Core = V3D_READ(Device->Core, V3D_CTL_INT_STS);
    if (Hub == 0 && Core == 0) {
        return FALSE;
    }

    if (Core != 0) {
        V3D_WRITE(Device->Core, V3D_CTL_INT_CLR, Core);
        Device->CoreStatus |= Core;
        Device->Stats.CoreInterrupts += 1;
    }

    if (Hub != 0) {
        V3D_WRITE(Device->Hub, V3D_HUB_INT_CLR, Hub);
        Device->InterruptStatus |= Hub;
        Device->Stats.Interrupts += 1;
    }

    KeInsertQueueDpc(&Device->Dpc, NULL, NULL);

    return TRUE;
}

static VOID
V3dDpc (
    IN PKDPC Dpc,
    IN PVOID Context,
    IN PVOID Argument1,
    IN PVOID Argument2
    )
{
    PV3D_DEVICE Device = Context;

    UNREFERENCED_PARAMETER(Dpc);
    UNREFERENCED_PARAMETER(Argument1);
    UNREFERENCED_PARAMETER(Argument2);

    KeSetEvent(&Device->JobDone, IO_NO_INCREMENT, FALSE);
}

static BOOLEAN
V3dStart (
    IN PV3D_DEVICE Device
    )

/*++

Routine Description:

    The core made ready for work, once: the page table and the memory
    management unit (v3d_mmu_set_page_table), the invariant state of core 0
    (v3d_init_core), the interrupt connected. Called with the lock of the
    device held, the core answering.

--*/

{
    KAFFINITY Affinity;
    KIRQL Irql;
    ULONG Vector;

    if (Device->Started) {
        return TRUE;
    }

    if (Device->Info.Status != BCMV3D_READY) {
        return FALSE;
    }

    if (Device->PageTable == NULL) {
        Device->PageTable = V3dAllocate(V3D_PT_LENGTH, &Device->PageTablePhysical);
        Device->Scratch = V3dAllocate(PAGE_SIZE, &Device->ScratchPhysical);
    }

    if (Device->PageTable == NULL || Device->Scratch == NULL) {
        return FALSE;
    }

    V3D_WRITE(Device->Core, V3D_CTL_L2TFLSTA, 0);
    V3D_WRITE(Device->Core, V3D_CTL_L2TFLEND, 0xFFFFFFFF);
    V3D_WRITE(Device->Core, V3D_CTL_INT_MSK_SET, 0xFFFFFFFF);
    V3D_WRITE(Device->Core, V3D_CTL_INT_CLR, 0xFFFFFFFF);
    V3D_WRITE(Device->Hub, V3D_HUB_INT_MSK_SET, 0xFFFFFFFF);
    V3D_WRITE(Device->Hub, V3D_HUB_INT_CLR, V3D_HUB_INT_ALL);
    V3D_WRITE(Device->Hub, V3D_MMU_PT_PA_BASE, Device->PageTablePhysical >> V3D_MMU_PAGE_SHIFT);
    V3D_WRITE(Device->Hub, V3D_MMU_CTL, V3D_MMU_CTL_SETUP);
    V3D_WRITE(Device->Hub, V3D_MMU_ILLEGAL_ADDR,
              (Device->ScratchPhysical >> V3D_MMU_PAGE_SHIFT) | V3D_MMU_ILLEGAL_ADDR_ENABLE);
    V3D_WRITE(Device->Hub, V3D_MMUC_CONTROL, V3D_MMUC_CONTROL_ENABLE);
    if (!V3dMmuFlush(Device)) {
        return FALSE;
    }

    if (Device->Interrupt == NULL) {
        Vector = HalGetInterruptVector(Internal, 0, V3D_INTERRUPT_LEVEL, V3D_INTERRUPT_VECTOR, &Irql, &Affinity);
        if (!NT_SUCCESS(IoConnectInterrupt(&Device->Interrupt, V3dInterrupt, Device, NULL, Vector, Irql, Irql,
                                           LevelSensitive, FALSE, Affinity, FALSE))) {
            Device->Interrupt = NULL;
        }
    }

    Device->Stats.InterruptConnected = (ULONG)(Device->Interrupt != NULL);
    Device->Started = TRUE;
    return TRUE;
}

static PV3D_BO
V3dFindBo (
    IN PV3D_DEVICE Device,
    IN PFILE_OBJECT Owner,
    IN ULONG Handle
    )
{
    PLIST_ENTRY Entry;
    PV3D_BO Bo;

    for (Entry = Device->BoList.Flink; Entry != &Device->BoList; Entry = Entry->Flink) {
        Bo = CONTAINING_RECORD(Entry, V3D_BO, Links);
        if (Bo->Handle == Handle && Bo->Owner == Owner) {
            return Bo;
        }
    }

    return NULL;
}

static VOID
V3dFreeBo (
    IN PV3D_DEVICE Device,
    IN PV3D_BO Bo
    )

/*++

Routine Description:

    A buffer taken away: out of the program's address space if this is the
    process it is mapped in, out of the page table of the core
    (v3d_mmu_remove_ptes), its pages freed.

--*/

{
    ULONG Page;

    if (Bo->UserAddress != NULL && Bo->UserProcess == PsGetCurrentProcess()) {
        MmUnmapLockedPages(Bo->UserAddress, Bo->Mdl);
    }

    for (Page = 0; Page < Bo->Pages; Page += 1) {
        Device->PageTable[Bo->StartPage + Page] = 0;
    }

    V3dMmuFlush(Device);
    RemoveEntryList(&Bo->Links);
    MmFreePagesFromMdl(Bo->Mdl);
    ExFreePool(Bo->Mdl);
    ExFreePool(Bo);
    Device->Stats.Buffers -= 1;
}

static NTSTATUS
V3dCreateBo (
    IN PV3D_DEVICE Device,
    IN PFILE_OBJECT Owner,
    IN ULONG Size,
    OUT PULONG Handle,
    OUT PULONG Offset
    )

/*++

Routine Description:

    A buffer made (v3d_create_bo_ioctl): pages of the system, a run of the
    core's addresses for them (the first gap that takes them, on the
    granularity of the core's memory protection), the entries of the page
    table (v3d_mmu_insert_ptes).

--*/

{
    PHYSICAL_ADDRESS Lowest;
    PHYSICAL_ADDRESS Highest;
    PHYSICAL_ADDRESS Skip;
    PLIST_ENTRY Entry;
    PPFN_NUMBER Frames;
    PV3D_BO Bo;
    PV3D_BO Other;
    ULONG Pages;
    ULONG Start;
    ULONG Page;

    if (Size == 0 || Size > V3D_BO_MAXIMUM) {
        return STATUS_INVALID_PARAMETER;
    }

    Pages = (Size + PAGE_SIZE - 1) >> PAGE_SHIFT;
    Bo = ExAllocatePoolWithTag(NonPagedPool, sizeof(V3D_BO), 'oB3V');
    if (Bo == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    RtlZeroMemory(Bo, sizeof(V3D_BO));
    Lowest.QuadPart = 0;
    Highest.QuadPart = 0xFFFFFFFF;
    Skip.QuadPart = 0;
    Bo->Mdl = MmAllocatePagesForMdl(Lowest, Highest, Skip, Pages << PAGE_SHIFT);
    if (Bo->Mdl == NULL || MmGetMdlByteCount(Bo->Mdl) != (Pages << PAGE_SHIFT)) {
        if (Bo->Mdl != NULL) {
            MmFreePagesFromMdl(Bo->Mdl);
            ExFreePool(Bo->Mdl);
        }

        ExFreePool(Bo);
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    Start = V3D_FIRST_PAGE;
    for (Entry = Device->BoList.Flink; Entry != &Device->BoList; Entry = Entry->Flink) {
        Other = CONTAINING_RECORD(Entry, V3D_BO, Links);
        if (Other->StartPage >= Start + Pages) {
            break;
        }

        Start = (Other->StartPage + Other->Pages + V3D_PAGE_ALIGN - 1) & ~(V3D_PAGE_ALIGN - 1);
    }

    if (Start + Pages > V3D_LAST_PAGE) {
        MmFreePagesFromMdl(Bo->Mdl);
        ExFreePool(Bo->Mdl);
        ExFreePool(Bo);
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    Bo->Owner = Owner;
    Bo->Pages = Pages;
    Bo->StartPage = Start;
    Device->NextHandle += 1;
    Bo->Handle = Device->NextHandle;
    InsertTailList(Entry, &Bo->Links);
    Frames = MmGetMdlPfnArray(Bo->Mdl);
    for (Page = 0; Page < Pages; Page += 1) {
        Device->PageTable[Start + Page] = V3D_PTE_VALID | V3D_PTE_WRITEABLE | (ULONG)Frames[Page];
    }

    V3dMmuFlush(Device);
    Device->Stats.Buffers += 1;
    Device->Stats.BuffersMade += 1;
    *Handle = Bo->Handle;
    *Offset = Start << V3D_MMU_PAGE_SHIFT;
    return STATUS_SUCCESS;
}

static NTSTATUS
V3dMapBo (
    IN PV3D_BO Bo,
    OUT PVOID *Address
    )

/*++

Routine Description:

    A buffer in the address space of the program that asks (what mmap of the
    offset v3d_mmap_bo_ioctl gives is on Linux), cached (V3dSyncBo), since the core
    reads and writes the pages beside the processor's caches. Once for a
    buffer; the address again to the same process.

--*/

{
    if (Bo->UserAddress != NULL) {
        if (Bo->UserProcess != PsGetCurrentProcess()) {
            return STATUS_ACCESS_DENIED;
        }

        *Address = Bo->UserAddress;
        return STATUS_SUCCESS;
    }

    try {
        Bo->UserAddress = MmMapLockedPagesSpecifyCache(Bo->Mdl, UserMode, MmCached, NULL, FALSE, NormalPagePriority);
    } except (EXCEPTION_EXECUTE_HANDLER) {
        Bo->UserAddress = NULL;
    }

    if (Bo->UserAddress == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    Bo->UserProcess = PsGetCurrentProcess();
    *Address = Bo->UserAddress;
    return STATUS_SUCCESS;
}

//
// The buffers are mapped into their program through the data cache (reading one that is mapped
// around it took 20 ms for a 332 by 246 picture on a Pi 4: every frame shown is read back). The core
// reads and writes memory, not the cache, so around each job the lines of the job's buffers are
// written back and dropped: before it, for what the program wrote; after it, for what the core
// wrote. By address, which reaches every processor (DCCIMVAC), not by set and way.
//

#if defined(_ARM64_)

//
// (ARM64: the HAL has the loop, DC CIVAC over the range and a barrier; the compiler gives a
// driver no way to write the instruction.)
//

NTHALAPI
VOID
HalFlushDcacheRange (
    IN PVOID BaseAddress,
    IN ULONG Length
    );

#else

void _MoveToCoprocessor (unsigned int Value, unsigned int Coprocessor, unsigned int Opcode1, unsigned int Crn, unsigned int Crm, unsigned int Opcode2);
unsigned int _MoveFromCoprocessor (unsigned int Coprocessor, unsigned int Opcode1, unsigned int Crn, unsigned int Crm, unsigned int Opcode2);
#pragma intrinsic(_MoveToCoprocessor)
#pragma intrinsic(_MoveFromCoprocessor)

#endif

static VOID
V3dSyncBo (
    IN PV3D_DEVICE Device,
    IN PV3D_BO Bo
    )

/*++

Routine Description:

    The lines of a buffer out of the data caches, written back first if they
    were changed. Only a buffer the calling process has mapped has any. Called
    in that process, with the lock of the device held.

--*/

{
    ULONG_PTR Address;
    ULONG_PTR End;
    ULONG Line;

    if (Bo->UserAddress == NULL || Bo->UserProcess != PsGetCurrentProcess()) {
        return;
    }

#if defined(_ARM64_)

    UNREFERENCED_PARAMETER(Address);
    UNREFERENCED_PARAMETER(End);
    UNREFERENCED_PARAMETER(Line);
    HalFlushDcacheRange(Bo->UserAddress, (ULONG)(Bo->Pages * PAGE_SIZE));

#else

    Line = 4 << ((_MoveFromCoprocessor(15, 0, 0, 0, 1) >> 16) & 0xF);       // CTR: the smallest line of a data cache
    Address = (ULONG_PTR)Bo->UserAddress & ~(ULONG_PTR)(Line - 1);
    End = (ULONG_PTR)Bo->UserAddress + Bo->Pages * PAGE_SIZE;
    for ( ; Address < End; Address += Line) {
        _MoveToCoprocessor((unsigned int)Address, 15, 0, 7, 14, 1);         // DCCIMVAC
    }

    _MoveToCoprocessor(0, 15, 0, 7, 10, 4);                                 // a data synchronisation barrier

#endif

    Device->Stats.SyncedPages += Bo->Pages;
}

static VOID
V3dSyncHandles (
    IN PV3D_DEVICE Device,
    IN PFILE_OBJECT Owner,
    IN PULONG Handles,
    IN ULONG Count
    )

/*++

Routine Description:

    V3dSyncBo for each buffer of a list of handles, which may lie in the
    memory of the caller.

--*/

{
    ULONG Index;
    PV3D_BO Bo;

    try {
        for (Index = 0; Index < Count; Index += 1) {
            Bo = Handles[Index] != 0 ? V3dFindBo(Device, Owner, Handles[Index]) : NULL;
            if (Bo != NULL) {
                V3dSyncBo(Device, Bo);
            }
        }

    } except (EXCEPTION_EXECUTE_HANDLER) {
        NOTHING;
    }
}

static NTSTATUS
V3dSubmitTfu (
    IN PV3D_DEVICE Device,
    IN PFILE_OBJECT Owner,
    IN PBCMV3D_SUBMIT_TFU Job
    )

/*++

Routine Description:

    A job of the texture formatting unit (v3d_submit_tfu_ioctl and
    v3d_tfu_job_run): its buffers must be the caller's, the registers are
    written and the end waited for, by the interrupt and, should that not
    come, by a look at the unit. One job at a time: the lock of the device is
    held.

--*/

{
    LARGE_INTEGER Timeout;
    ULONG Index;
    ULONG Tries;

    for (Index = 0; Index < 4; Index += 1) {
        if (Job->bo_handles[Index] != 0 && V3dFindBo(Device, Owner, Job->bo_handles[Index]) == NULL) {
            return STATUS_INVALID_HANDLE;
        }
    }

    if (Job->bo_handles[0] == 0) {
        return STATUS_INVALID_PARAMETER;
    }

    KeClearEvent(&Device->JobDone);
    Device->InterruptStatus = 0;
    V3D_WRITE(Device->Hub, V3D_HUB_INT_CLR, V3D_HUB_INT_ALL);
    if (Device->Interrupt != NULL) {
        V3D_WRITE(Device->Hub, V3D_HUB_INT_MSK_CLR, V3D_HUB_INT_TFUC | V3D_HUB_INT_MMU);
    }

    V3D_WRITE(Device->Hub, V3D_TFU_IIA, Job->iia);
    V3D_WRITE(Device->Hub, V3D_TFU_IIS, Job->iis);
    V3D_WRITE(Device->Hub, V3D_TFU_ICA, Job->ica);
    V3D_WRITE(Device->Hub, V3D_TFU_IUA, Job->iua);
    V3D_WRITE(Device->Hub, V3D_TFU_IOA, Job->ioa);
    V3D_WRITE(Device->Hub, V3D_TFU_IOS, Job->ios);
    V3D_WRITE(Device->Hub, V3D_TFU_COEF0, Job->coef[0]);
    if ((Job->coef[0] & 0x80000000) != 0) {
        V3D_WRITE(Device->Hub, V3D_TFU_COEF0 + 4, Job->coef[1]);
        V3D_WRITE(Device->Hub, V3D_TFU_COEF0 + 8, Job->coef[2]);
        V3D_WRITE(Device->Hub, V3D_TFU_COEF0 + 12, Job->coef[3]);
    }

    V3D_WRITE(Device->Hub, V3D_TFU_ICFG, Job->icfg | V3D_TFU_ICFG_IOC);
    Device->Stats.TfuJobs += 1;

    if (Device->Interrupt != NULL) {
        Timeout.QuadPart = -10 * 1000 * 500;
        if (KeWaitForSingleObject(&Device->JobDone, Executive, KernelMode, FALSE, &Timeout) == STATUS_SUCCESS) {
            Device->Stats.TfuByInterrupt += 1;
            Device->Stats.LastStatus = Device->InterruptStatus;
            return (Device->InterruptStatus & V3D_HUB_INT_MMU) != 0 ? STATUS_ACCESS_VIOLATION : STATUS_SUCCESS;
        }
    }

    //
    // No interrupt: mask it and look.
    //

    V3D_WRITE(Device->Hub, V3D_HUB_INT_MSK_SET, 0xFFFFFFFF);
    for (Tries = 0; Tries < 200000; Tries += 1) {
        Device->Stats.LastStatus = V3D_READ(Device->Hub, V3D_HUB_INT_STS) | Device->InterruptStatus;
        if ((Device->Stats.LastStatus & (V3D_HUB_INT_TFUC | V3D_HUB_INT_MMU)) != 0) {
            V3D_WRITE(Device->Hub, V3D_HUB_INT_CLR, V3D_HUB_INT_ALL);
            Device->Stats.TfuByPolling += 1;
            return (Device->Stats.LastStatus & V3D_HUB_INT_MMU) != 0 ? STATUS_ACCESS_VIOLATION : STATUS_SUCCESS;
        }

        KeStallExecutionProcessor(1);
    }

    return STATUS_IO_TIMEOUT;
}

//
// The control lists of core 0: thread 0 is the binner, thread 1 the renderer.
//

#define V3D_CTL_SLCACTL             0x0024
#define V3D_SLCACTL_ALL             0x0F0F0F0F      // the vertex, the texture data, the uniform and the instruction caches
#define V3D_CTL_L2TCACTL            0x0030
#define V3D_L2TCACTL_L2TFLS         0x00000001      // flush, mode 0: all of it
#define V3D_CTL_INT_MSK_CLR         0x0064
#define V3D_INT_FRDONE              0x00000001
#define V3D_INT_FLDONE              0x00000002
#define V3D_INT_OUTOMEM             0x00000004
#define V3D_INT_GMPV                0x00000020
#define V3D_CORE_INTERRUPTS         (V3D_INT_FRDONE | V3D_INT_FLDONE | V3D_INT_OUTOMEM | V3D_INT_GMPV)
#define V3D_CLE_CT0CS               0x0100
#define V3D_CLE_CT0CA               0x0110
#define V3D_CLE_CT0RA               0x0118
#define V3D_CLE_CT0QTS              0x015C
#define V3D_CLE_CT0QTS_ENABLE       0x00000002
#define V3D_CLE_CT0QBA              0x0160
#define V3D_CLE_CT0QEA              0x0168
#define V3D_CLE_CT0QMA              0x0170
#define V3D_CLE_CT0QMS              0x0174
#define V3D_PTB_BPOA                0x0308
#define V3D_PTB_BPOS                0x030C
#define V3D_ERR_STAT                0x0F20
#define V3D_MMU_CTL_ERRORS          0x08101000      // cap exceeded, invalid entry, write violation
#define V3D_OVERFLOW_LENGTH         (256 * 1024)    // what Linux gives the binner each time it runs out
#define V3D_OVERFLOW_MAXIMUM        256
#define V3D_HANDLES_MAXIMUM         4096
#define V3D_SLICE_MILLISECONDS      20
#define V3D_HANG_SLICES             25              // 500 ms without a step of the list: v3d_cl_job_timedout
#define V3D_JOB_SLICES              1500            // and no job longer than 30 s, stepping or not

static BOOLEAN
V3dTakeStatus (
    IN PVOID Context
    )

/*++

Routine Description:

    What the interrupt gathered, taken and cleared; what stands in the status
    registers is taken with it, so that a job ends without the interrupt too.
    Called by KeSynchronizeExecution, or as it is when no interrupt is
    connected. The context: the device, then the core's bits, then the hub's.

--*/

{
    PULONG_PTR Take = Context;
    PV3D_DEVICE Device = (PV3D_DEVICE)Take[0];
    ULONG Core;
    ULONG Hub;

    Core = V3D_READ(Device->Core, V3D_CTL_INT_STS);
    if (Core != 0) {
        V3D_WRITE(Device->Core, V3D_CTL_INT_CLR, Core);
    }

    Hub = V3D_READ(Device->Hub, V3D_HUB_INT_STS) & V3D_HUB_INT_MMU;
    if (Hub != 0) {
        V3D_WRITE(Device->Hub, V3D_HUB_INT_CLR, Hub);
    }

    Take[1] = Core | Device->CoreStatus;
    Take[2] = Hub | (Device->InterruptStatus & V3D_HUB_INT_MMU);
    Device->CoreStatus = 0;
    Device->InterruptStatus &= ~V3D_HUB_INT_MMU;
    return TRUE;
}

static BOOLEAN
V3dCloseBridge (
    IN PV3D_DEVICE Device,
    IN ULONG Register
    )
{
    ULONG Tries;

    V3D_WRITE(Device->Asb, Register, PM_PASSWORD | V3D_READ(Device->Asb, Register) | ASB_REQ_STOP);
    for (Tries = 0; Tries < 1000; Tries += 1) {
        if ((V3D_READ(Device->Asb, Register) & ASB_ACK) != 0) {
            return TRUE;
        }

        KeStallExecutionProcessor(1);
    }

    return FALSE;
}

static BOOLEAN V3dStart (IN PV3D_DEVICE Device);

static VOID
V3dReset (
    IN PV3D_DEVICE Device
    )

/*++

Routine Description:

    The core put through its reset after a job that hung (v3d_gpu_reset, and
    under it bcm2835_reset_reset: the power domain off and on): the bridge
    shut, the reset taken and released, the bridge opened, then the memory
    management unit and the rest set up again. The page table is kept, so the
    buffers stay where they are.

--*/

{
    V3D_WRITE(Device->Core, V3D_CTL_INT_MSK_SET, 0xFFFFFFFF);
    V3D_WRITE(Device->Hub, V3D_HUB_INT_MSK_SET, 0xFFFFFFFF);
    V3dCloseBridge(Device, ASB_V3D_S_CTRL);
    V3dCloseBridge(Device, ASB_V3D_M_CTRL);
    V3D_WRITE(Device->Pm, PM_GRAFX, PM_PASSWORD | (V3D_READ(Device->Pm, PM_GRAFX) & 0x00FFFFFF & ~PM_V3DRSTN));
    KeStallExecutionProcessor(100);
    V3D_WRITE(Device->Pm, PM_GRAFX, PM_PASSWORD | (V3D_READ(Device->Pm, PM_GRAFX) & 0x00FFFFFF) | PM_V3DRSTN);
    V3dOpenBridge(Device, ASB_V3D_M_CTRL);
    V3dOpenBridge(Device, ASB_V3D_S_CTRL);
    Device->Stats.Resets += 1;
    Device->Started = FALSE;
    V3dStart(Device);
}

static ULONG
V3dWaitList (
    IN PV3D_DEVICE Device,
    IN PFILE_OBJECT Owner,
    IN ULONG Thread,
    IN ULONG Wanted,
    IN OUT PULONG Overflow,
    IN OUT PULONG OverflowCount
    )

/*++

Routine Description:

    The end of a control list waited for. The interrupt wakes the wait; every
    20 ms the status registers are looked at as well. A binner out of memory
    is given another 256 KB (v3d_overflow_mem_work), which stay the job's
    until its rendering is over. An error of the memory management unit is
    noted and cleared, as v3d_hub_irq does. A list that has not moved for
    half a second is given up.

Return Value:

    The bits of V3D_CTL_INT_STS seen, the wanted one among them; 0 for a list
    that hung.

--*/

{
    LARGE_INTEGER Timeout;
    ULONG_PTR Take[3];
    ULONG Address;
    ULONG Current;
    ULONG Handle;
    ULONG Offset;
    ULONG Return;
    ULONG Seen = 0;
    ULONG Slices = 0;
    ULONG Still = 0;

    Current = V3D_READ(Device->Core, V3D_CLE_CT0CA + 4 * Thread);
    Return = V3D_READ(Device->Core, V3D_CLE_CT0RA + 4 * Thread);
    for (;;) {
        KeClearEvent(&Device->JobDone);
        Take[0] = (ULONG_PTR)Device;
        if (Device->Interrupt != NULL) {
            KeSynchronizeExecution(Device->Interrupt, V3dTakeStatus, Take);

        } else {
            V3dTakeStatus(Take);
        }

        Seen |= (ULONG)Take[1];
        if (Take[2] != 0) {
            Device->Stats.MmuErrors += 1;
            Device->Stats.MmuStatus = V3D_READ(Device->Hub, V3D_MMU_CTL);
            Device->Stats.MmuVioAddr = V3D_READ(Device->Hub, V3D_MMU_VIO_ADDR);
            V3D_WRITE(Device->Hub, V3D_MMU_CTL, Device->Stats.MmuStatus);
        }

        if ((Take[1] & V3D_INT_OUTOMEM) != 0 && Thread == 0 && (Seen & Wanted) == 0) {
            if (*OverflowCount < V3D_OVERFLOW_MAXIMUM &&
                NT_SUCCESS(V3dCreateBo(Device, Owner, V3D_OVERFLOW_LENGTH, &Handle, &Offset))) {

                Overflow[*OverflowCount] = Handle;
                *OverflowCount += 1;
                Device->Stats.Overflows += 1;
                V3D_WRITE(Device->Core, V3D_PTB_BPOA, Offset);
                V3D_WRITE(Device->Core, V3D_PTB_BPOS, V3D_OVERFLOW_LENGTH);
            }
        }

        if ((Seen & Wanted) != 0) {
            return Seen;
        }

        Timeout.QuadPart = -10 * 1000 * V3D_SLICE_MILLISECONDS;
        if (KeWaitForSingleObject(&Device->JobDone, Executive, KernelMode, FALSE, &Timeout) == STATUS_SUCCESS) {
            continue;
        }

        Slices += 1;
        Still += 1;
        if (Still >= V3D_HANG_SLICES) {
            Address = V3D_READ(Device->Core, V3D_CLE_CT0CA + 4 * Thread);
            Offset = V3D_READ(Device->Core, V3D_CLE_CT0RA + 4 * Thread);
            if ((Address == Current && Offset == Return) || Slices >= V3D_JOB_SLICES) {
                return 0;
            }

            Current = Address;
            Return = Offset;
            Still = 0;
        }
    }
}

static NTSTATUS
V3dSubmitCl (
    IN PV3D_DEVICE Device,
    IN PFILE_OBJECT Owner,
    IN PBCMV3D_SUBMIT_CL Job
    )

/*++

Routine Description:

    A frame (v3d_submit_cl_ioctl, v3d_bin_job_run, v3d_render_job_run): the
    binning list, if there is one, then the rendering list, each started by
    the write of its end address and waited for. The buffers named must be
    the caller's. The job is over when the request returns, so there is
    nothing to wait for afterwards, and one job runs at a time: the lock of
    the device is held. The synchronisation objects named in the request are
    not the driver's business for the same reason.

--*/

{
    NTSTATUS Status = STATUS_SUCCESS;
    PULONG Handles = (PULONG)(ULONG_PTR)Job->bo_handles;
    PULONG Overflow;
    ULONG OverflowCount = 0;
    ULONG Handle;
    ULONG Index;
    ULONG Seen;
    PV3D_BO Bo;

    if (Job->bo_handle_count > V3D_HANDLES_MAXIMUM || Job->rcl_start == Job->rcl_end) {
        return STATUS_INVALID_PARAMETER;
    }

    try {
        if (Job->bo_handle_count != 0) {
            ProbeForRead(Handles, Job->bo_handle_count * sizeof(ULONG), sizeof(ULONG));
        }

        for (Index = 0; Index < Job->bo_handle_count; Index += 1) {
            Handle = Handles[Index];
            if (V3dFindBo(Device, Owner, Handle) == NULL) {
                Status = STATUS_INVALID_HANDLE;
                break;
            }
        }

    } except (EXCEPTION_EXECUTE_HANDLER) {
        Status = GetExceptionCode();
    }

    if (!NT_SUCCESS(Status)) {
        return Status;
    }

    Overflow = ExAllocatePoolWithTag(PagedPool, V3D_OVERFLOW_MAXIMUM * sizeof(ULONG), 'd3vB');
    if (Overflow == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    V3dSyncHandles(Device, Owner, Handles, Job->bo_handle_count);
    Device->Stats.ClJobs += 1;
    Device->Stats.LastStage = 0;
    Device->Stats.LastCoreStatus = 0;
    Device->CoreStatus = 0;
    V3D_WRITE(Device->Core, V3D_CTL_INT_CLR, V3D_CORE_INTERRUPTS);
    V3D_WRITE(Device->Hub, V3D_HUB_INT_CLR, V3D_HUB_INT_MMU);
    if (Device->Interrupt != NULL) {
        V3D_WRITE(Device->Core, V3D_CTL_INT_MSK_CLR, V3D_CORE_INTERRUPTS);
        V3D_WRITE(Device->Hub, V3D_HUB_INT_MSK_CLR, V3D_HUB_INT_MMU);
    }

    if (Job->bcl_start != Job->bcl_end) {

        //
        // No overflow memory of an earlier job, nothing in the caches, then the binner.
        //

        V3D_WRITE(Device->Core, V3D_PTB_BPOS, 0);
        V3D_WRITE(Device->Core, V3D_CTL_L2TCACTL, V3D_L2TCACTL_L2TFLS);
        V3D_WRITE(Device->Core, V3D_CTL_SLCACTL, V3D_SLCACTL_ALL);
        if (Job->qma != 0) {
            V3D_WRITE(Device->Core, V3D_CLE_CT0QMA, Job->qma);
            V3D_WRITE(Device->Core, V3D_CLE_CT0QMS, Job->qms);
        }

        if (Job->qts != 0) {
            V3D_WRITE(Device->Core, V3D_CLE_CT0QTS, V3D_CLE_CT0QTS_ENABLE | Job->qts);
        }

        Device->Stats.BinJobs += 1;
        V3D_WRITE(Device->Core, V3D_CLE_CT0QBA, Job->bcl_start);
        V3D_WRITE(Device->Core, V3D_CLE_CT0QEA, Job->bcl_end);
        Seen = V3dWaitList(Device, Owner, 0, V3D_INT_FLDONE, Overflow, &OverflowCount);
        Device->Stats.LastCoreStatus = Seen;
        if (Seen == 0) {
            Device->Stats.LastStage = 1;
            Status = STATUS_IO_TIMEOUT;
        }
    }

    if (NT_SUCCESS(Status)) {
        V3D_WRITE(Device->Core, V3D_CTL_L2TCACTL, V3D_L2TCACTL_L2TFLS);
        V3D_WRITE(Device->Core, V3D_CTL_SLCACTL, V3D_SLCACTL_ALL);
        Device->Stats.RenderJobs += 1;
        V3D_WRITE(Device->Core, V3D_CLE_CT0QBA + 4, Job->rcl_start);
        V3D_WRITE(Device->Core, V3D_CLE_CT0QEA + 4, Job->rcl_end);
        Seen = V3dWaitList(Device, Owner, 1, V3D_INT_FRDONE, Overflow, &OverflowCount);
        Device->Stats.LastCoreStatus |= Seen << 16;
        if (Seen == 0) {
            Device->Stats.LastStage = 2;
            Status = STATUS_IO_TIMEOUT;
        }
    }

    if (!NT_SUCCESS(Status)) {

        //
        // Where the lists stood, for whoever asks, then the core is taken back.
        //

        Device->Stats.HungCs[0] = V3D_READ(Device->Core, V3D_CLE_CT0CS);
        Device->Stats.HungCs[1] = V3D_READ(Device->Core, V3D_CLE_CT0CS + 4);
        Device->Stats.HungCa[0] = V3D_READ(Device->Core, V3D_CLE_CT0CA);
        Device->Stats.HungCa[1] = V3D_READ(Device->Core, V3D_CLE_CT0CA + 4);
        Device->Stats.HungErrStat = V3D_READ(Device->Core, V3D_ERR_STAT);
        V3dReset(Device);

    } else {
        V3D_WRITE(Device->Core, V3D_CTL_INT_MSK_SET, 0xFFFFFFFF);
    }

    for (Index = 0; Index < OverflowCount; Index += 1) {
        Bo = V3dFindBo(Device, Owner, Overflow[Index]);
        if (Bo != NULL) {
            V3dFreeBo(Device, Bo);
        }
    }

    ExFreePool(Overflow);
    V3dSyncHandles(Device, Owner, Handles, Job->bo_handle_count);
    return Status;
}

static NTSTATUS
V3dRequest (
    IN PV3D_DEVICE Device,
    IN PFILE_OBJECT Owner,
    IN ULONG Code,
    IN OUT PVOID Buffer,
    IN ULONG InputLength,
    IN ULONG OutputLength,
    OUT PULONG Information
    )

/*++

Routine Description:

    A request of Mesa's driver. The buffer holds its structure, which goes
    back changed. Called with the lock of the device held.

--*/

{
    PBCMV3D_CREATE_BO Create = Buffer;
    PBCMV3D_MMAP_BO Map = Buffer;
    PBCMV3D_GET_PARAM Param = Buffer;
    PBCMV3D_GET_BO_OFFSET Offset = Buffer;
    PBCMV3D_GEM_CLOSE Close = Buffer;
    NTSTATUS Status;
    PVOID Address;
    PV3D_BO Bo;
    ULONG Length;

    switch (Code) {
    case IOCTL_BCMV3D_CREATE_BO:     Length = sizeof(BCMV3D_CREATE_BO); break;
    case IOCTL_BCMV3D_MMAP_BO:       Length = sizeof(BCMV3D_MMAP_BO); break;
    case IOCTL_BCMV3D_GET_PARAM:     Length = sizeof(BCMV3D_GET_PARAM); break;
    case IOCTL_BCMV3D_GET_BO_OFFSET: Length = sizeof(BCMV3D_GET_BO_OFFSET); break;
    case IOCTL_BCMV3D_GEM_CLOSE:     Length = sizeof(BCMV3D_GEM_CLOSE); break;
    case IOCTL_BCMV3D_SUBMIT_TFU:    Length = sizeof(BCMV3D_SUBMIT_TFU); break;
    case IOCTL_BCMV3D_SUBMIT_CL:     Length = sizeof(BCMV3D_SUBMIT_CL); break;
    case IOCTL_BCMV3D_WAIT_BO:       Length = sizeof(BCMV3D_WAIT_BO); break;
    case IOCTL_BCMV3D_GET_STATS:     Length = sizeof(BCMV3D_STATS); break;
    default:                         return STATUS_INVALID_DEVICE_REQUEST;
    }

    if (OutputLength < Length || (InputLength < Length && Code != IOCTL_BCMV3D_GET_STATS)) {
        return STATUS_BUFFER_TOO_SMALL;
    }

    if (Code == IOCTL_BCMV3D_GET_STATS) {
        RtlCopyMemory(Buffer, &Device->Stats, sizeof(BCMV3D_STATS));
        *Information = Length;
        return STATUS_SUCCESS;
    }

    if (!V3dStart(Device)) {
        return STATUS_DEVICE_NOT_READY;
    }

    *Information = Length;
    switch (Code) {
    case IOCTL_BCMV3D_CREATE_BO:
        return V3dCreateBo(Device, Owner, Create->size, &Create->handle, &Create->offset);

    case IOCTL_BCMV3D_MMAP_BO:
        Bo = V3dFindBo(Device, Owner, Map->handle);
        if (Bo == NULL) {
            return STATUS_INVALID_HANDLE;
        }

        Status = V3dMapBo(Bo, &Address);
        Map->offset = (ULONGLONG)(ULONG_PTR)Address;
        return Status;

    case IOCTL_BCMV3D_GET_BO_OFFSET:
        Bo = V3dFindBo(Device, Owner, Offset->handle);
        if (Bo == NULL) {
            return STATUS_INVALID_HANDLE;
        }

        Offset->offset = Bo->StartPage << V3D_MMU_PAGE_SHIFT;
        return STATUS_SUCCESS;

    case IOCTL_BCMV3D_GEM_CLOSE:
        Bo = V3dFindBo(Device, Owner, Close->handle);
        if (Bo == NULL) {
            return STATUS_INVALID_HANDLE;
        }

        V3dFreeBo(Device, Bo);
        return STATUS_SUCCESS;

    case IOCTL_BCMV3D_GET_PARAM:
        switch (Param->param) {
        case 0:  Param->value = V3D_READ(Device->Hub, V3D_HUB_UIFCFG); break;
        case 1:  Param->value = Device->Info.HubIdent[1]; break;
        case 2:  Param->value = Device->Info.HubIdent[2]; break;
        case 3:  Param->value = Device->Info.HubIdent[3]; break;
        case 4:  Param->value = Device->Info.CoreIdent[0]; break;
        case 5:  Param->value = Device->Info.CoreIdent[1]; break;
        case 6:  Param->value = Device->Info.CoreIdent[2]; break;
        case 7:  Param->value = 1; break;           // the texture formatting unit
        case 8:                                     // compute, cache flush, performance monitors,
        case 9:                                     // more than one synchronisation object: not yet
        case 10:
        case 11: Param->value = 0; break;
        default: return STATUS_INVALID_PARAMETER;
        }

        return STATUS_SUCCESS;

    case IOCTL_BCMV3D_SUBMIT_TFU:
        V3dSyncHandles(Device, Owner, ((PBCMV3D_SUBMIT_TFU)Buffer)->bo_handles, 4);
        Status = V3dSubmitTfu(Device, Owner, Buffer);
        V3dSyncHandles(Device, Owner, ((PBCMV3D_SUBMIT_TFU)Buffer)->bo_handles, 4);
        return Status;

    case IOCTL_BCMV3D_SUBMIT_CL:
        return V3dSubmitCl(Device, Owner, Buffer);

    case IOCTL_BCMV3D_WAIT_BO:

        //
        // A job is over when its request returns: nothing is ever outstanding on a buffer.
        //

        return V3dFindBo(Device, Owner, ((PBCMV3D_WAIT_BO)Buffer)->handle) != NULL ? STATUS_SUCCESS : STATUS_INVALID_HANDLE;
    }

    return STATUS_INVALID_DEVICE_REQUEST;
}

static NTSTATUS
V3dCleanup (
    IN PDEVICE_OBJECT DeviceObject,
    IN PIRP Irp
    )

/*++

Routine Description:

    The last handle of an open of the device is closed: its buffers go.

--*/

{
    PV3D_DEVICE Device = DeviceObject->DeviceExtension;
    PFILE_OBJECT Owner = IoGetCurrentIrpStackLocation(Irp)->FileObject;
    PLIST_ENTRY Entry;
    PLIST_ENTRY Next;
    PV3D_BO Bo;

    ExAcquireFastMutex(&Device->Lock);
    for (Entry = Device->BoList.Flink; Entry != &Device->BoList; Entry = Next) {
        Next = Entry->Flink;
        Bo = CONTAINING_RECORD(Entry, V3D_BO, Links);
        if (Bo->Owner == Owner) {
            V3dFreeBo(Device, Bo);
        }
    }

    ExReleaseFastMutex(&Device->Lock);
    Irp->IoStatus.Status = STATUS_SUCCESS;
    Irp->IoStatus.Information = 0;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return STATUS_SUCCESS;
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
        if (Device->Info.Status != BCMV3D_READY || !Device->Probed) {
            RtlZeroMemory(&Device->Info, sizeof(BCMV3D_INFO));
            V3dProbe(Device);
            Device->Probed = TRUE;
        }

        RtlCopyMemory(Irp->AssociatedIrp.SystemBuffer, &Device->Info, sizeof(BCMV3D_INFO));
        ExReleaseFastMutex(&Device->Lock);
        Information = sizeof(BCMV3D_INFO);
        Status = STATUS_SUCCESS;
        break;

    case IOCTL_BCMV3D_SELF_TEST:
        if (Stack->Parameters.DeviceIoControl.OutputBufferLength < sizeof(BCMV3D_TEST)) {
            Status = STATUS_BUFFER_TOO_SMALL;
            break;
        }

        ExAcquireFastMutex(&Device->Lock);
        if (Device->Info.Status != BCMV3D_READY || !Device->Probed) {
            RtlZeroMemory(&Device->Info, sizeof(BCMV3D_INFO));
            V3dProbe(Device);
            Device->Probed = TRUE;
        }

        V3dSelfTest(Device, (PBCMV3D_TEST)Irp->AssociatedIrp.SystemBuffer);
        ExReleaseFastMutex(&Device->Lock);
        Information = sizeof(BCMV3D_TEST);
        Status = STATUS_SUCCESS;
        break;

    default:
        ExAcquireFastMutex(&Device->Lock);
        if (Device->Info.Status != BCMV3D_READY || !Device->Probed) {
            RtlZeroMemory(&Device->Info, sizeof(BCMV3D_INFO));
            V3dProbe(Device);
            Device->Probed = TRUE;
        }

        Status = V3dRequest(Device, Stack->FileObject, Stack->Parameters.DeviceIoControl.IoControlCode,
                            Irp->AssociatedIrp.SystemBuffer, Stack->Parameters.DeviceIoControl.InputBufferLength,
                            Stack->Parameters.DeviceIoControl.OutputBufferLength, &Information);
        if (!NT_SUCCESS(Status)) {
            Information = 0;
        }

        ExReleaseFastMutex(&Device->Lock);
        break;
    }

    Irp->IoStatus.Status = Status;
    Irp->IoStatus.Information = Information;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return Status;
}

static VOID
V3dUnload (
    IN PDRIVER_OBJECT DriverObject
    )
{
    PDEVICE_OBJECT DeviceObject = DriverObject->DeviceObject;
    PV3D_DEVICE Device = DeviceObject->DeviceExtension;
    UNICODE_STRING DosName;

    RtlInitUnicodeString(&DosName, BCMV3D_DOS_NAME);
    IoDeleteSymbolicLink(&DosName);
    if (Device->Hub != NULL && Device->Started) {
        V3D_WRITE(Device->Hub, V3D_HUB_INT_MSK_SET, 0xFFFFFFFF);
        V3D_WRITE(Device->Core, V3D_CTL_INT_MSK_SET, 0xFFFFFFFF);
    }

    if (Device->Interrupt != NULL) {
        IoDisconnectInterrupt(Device->Interrupt);
        KeRemoveQueueDpc(&Device->Dpc);
    }

    if (Device->PageTable != NULL) {
        if (Device->Hub != NULL) {
            V3D_WRITE(Device->Hub, V3D_MMU_CTL, 0);
        }

        MmFreeContiguousMemorySpecifyCache(Device->PageTable, V3D_PT_LENGTH, MmNonCached);
    }

    if (Device->Scratch != NULL) {
        MmFreeContiguousMemorySpecifyCache(Device->Scratch, PAGE_SIZE, MmNonCached);
    }

    if (Device->Hub != NULL) {
        MmUnmapIoSpace(Device->Hub, V3D_HUB_LENGTH);
    }

    if (Device->Core != NULL) {
        MmUnmapIoSpace(Device->Core, V3D_CORE_LENGTH);
    }

    if (Device->Pm != NULL) {
        MmUnmapIoSpace(Device->Pm, PM_LENGTH);
    }

    if (Device->Asb != NULL) {
        MmUnmapIoSpace(Device->Asb, ASB_LENGTH);
    }

    IoDeleteDevice(DeviceObject);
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
    InitializeListHead(&Device->BoList);
    KeInitializeEvent(&Device->JobDone, NotificationEvent, FALSE);
    KeInitializeDpc(&Device->Dpc, V3dDpc, Device);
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
    DriverObject->MajorFunction[IRP_MJ_CLEANUP] = V3dCleanup;
    DriverObject->DriverUnload = V3dUnload;
    return STATUS_SUCCESS;
}
