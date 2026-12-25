/*++

Module Name:

    fwefi.c

Abstract:

    The EFI face of the ARM64 firmware.

    The loader of ARM64 is an EFI program (boot\efi, osloader.efi): on QEMU's
    virt machine and on PCs the machine's own firmware starts it. On the
    Raspberry Pi the firmware is this one, an ARC firmware, and it starts the
    same loader: this module loads an EFI program (a PE32+ image with
    relocations) and gives it a system table with the services the loader
    calls, each of them done by the firmware's own routines:

      - memory: the map, pages and pool, from the ARC memory descriptors;

      - handles and protocols: the loaded image, the SD card as a block
        device with its partitions and their device paths, the frame buffer
        (the graphics output protocol);

      - the text console, on the firmware's console (display, keyboard and
        serial port);

      - time, a stall, the reset, and the end of the boot services;

      - one configuration table: the firmware's ARC configuration tree
        (arctable.h), which has the board's devices.

    What the loader does not call is not here: such an entry of a table
    answers EFI_UNSUPPORTED. There are no variables (the loader then reads
    BOOT.INI), no events but the key of the console, no drivers and no
    configuration table of ACPI: no ACPI root, which tells the HAL that the
    machine is described by nothing but its kind.

    The program runs at exception level 1 in the firmware's identity mapping,
    as the firmware itself does; the loader adds the system half beside it.

--*/

#include "fwp.h"
#include "efi.h"
#include "bcmvdeo.h"
#include "arctable.h"

//
// The firmware's own, of other modules.
//

extern BCM_VIDEO_CONFIGURATION_DATA VideoData;
extern MONITOR_CONFIGURATION_DATA MonitorData;
extern BOOLEAN DisplayOutput;
extern LONG MaxRow;
extern LONG MaxColumn;

PTIME_FIELDS
FwGetTime (
    VOID
    );

VOID
FwpTransfer (
    IN ULONG ExecAddr,
    IN ULONG StackAddr,
    IN ULONG Argc,
    IN PCHAR Argv[],
    IN PCHAR Envp[]
    );

VOID
FwpEnterInteractiveMode (
    VOID
    );

#define EFI_PAGE 4096
#define EFI_PAGE_BITS 12

//
// The stack of the program, in pages.
//

#define FW_EFI_STACK_PAGES 128

//
// The SD card, as the firmware names it.
//

#define FW_EFI_DISK_NAME "scsi(0)disk(0)rdisk(0)partition(0)"
#define FW_EFI_SECTOR 512

//
// ---------------------------------------------------------------- memory
//
// The ranges of memory, in ascending order, none overlapping. A change of
// the ranges changes the key of the map.
//

typedef struct _FW_EFI_RANGE {
    ULONG64 Start;                      // (a page number)
    ULONG64 Pages;
    ULONG Type;
} FW_EFI_RANGE, *PFW_EFI_RANGE;

#define FW_EFI_RANGES 256

static FW_EFI_RANGE FwEfiRanges[FW_EFI_RANGES];
static ULONG FwEfiRangeCount;
static UINTN FwEfiMapKey;

//
// What a pool block begins with: the block is whole pages.
//

typedef struct _FW_EFI_POOL_HEADER {
    ULONG64 Signature;
    ULONG64 Pages;
} FW_EFI_POOL_HEADER, *PFW_EFI_POOL_HEADER;

#define FW_EFI_POOL_SIGNATURE 0x4c4f4f5049464546ui64


static
BOOLEAN
FwEfiInsertRange (
    IN ULONG Index,
    IN ULONG64 Start,
    IN ULONG64 Pages,
    IN ULONG Type
    )

/*++

Routine Description:

    Makes room at an index of the table of ranges and writes a range there.

Return Value:

    FALSE if the table is full.

--*/

{
    ULONG i;

    if (FwEfiRangeCount == FW_EFI_RANGES) {
        return FALSE;
    }

    for (i = FwEfiRangeCount; i > Index; i -= 1) {
        FwEfiRanges[i] = FwEfiRanges[i - 1];
    }
    FwEfiRanges[Index].Start = Start;
    FwEfiRanges[Index].Pages = Pages;
    FwEfiRanges[Index].Type = Type;
    FwEfiRangeCount += 1;
    return TRUE;
}


static
VOID
FwEfiMergeRanges (
    VOID
    )

/*++

Routine Description:

    Joins the ranges that follow one another and are of one type, and drops
    the empty ones.

--*/

{
    ULONG From;
    ULONG To = 0;

    for (From = 0; From < FwEfiRangeCount; From += 1) {
        if (FwEfiRanges[From].Pages == 0) {
            continue;
        }
        if ((To != 0) &&
            (FwEfiRanges[To - 1].Type == FwEfiRanges[From].Type) &&
            (FwEfiRanges[To - 1].Start + FwEfiRanges[To - 1].Pages == FwEfiRanges[From].Start)) {
            FwEfiRanges[To - 1].Pages += FwEfiRanges[From].Pages;
        } else {
            FwEfiRanges[To] = FwEfiRanges[From];
            To += 1;
        }
    }
    FwEfiRangeCount = To;
}


static
BOOLEAN
FwEfiSetRange (
    IN ULONG64 Start,
    IN ULONG64 Pages,
    IN ULONG From,
    IN ULONG To
    )

/*++

Routine Description:

    Gives pages that lie within one range another type.

Arguments:

    Start, Pages - the pages.

    From - the type the range they lie in must have; EfiMaxMemoryType for
        any.

    To - the type they get.

Return Value:

    FALSE if the pages are not all within one range of the type, or the
    table is full.

--*/

{
    PFW_EFI_RANGE Range;
    ULONG64 End = Start + Pages;
    ULONG64 RangeEnd;
    ULONG Type;
    ULONG i;

    for (i = 0; i < FwEfiRangeCount; i += 1) {
        Range = &FwEfiRanges[i];
        RangeEnd = Range->Start + Range->Pages;
        if ((Start < Range->Start) || (End > RangeEnd)) {
            continue;
        }
        if ((From != EfiMaxMemoryType) && (Range->Type != From)) {
            return FALSE;
        }
        if (FwEfiRangeCount + 2 > FW_EFI_RANGES) {
            return FALSE;
        }

        //
        // The range becomes what is below the pages; the pages and what is
        // above them follow it.
        //

        Type = Range->Type;
        Range->Pages = Start - Range->Start;
        FwEfiInsertRange(i + 1, Start, Pages, To);
        FwEfiInsertRange(i + 2, End, RangeEnd - End, Type);
        FwEfiMergeRanges();
        FwEfiMapKey += 1;
        return TRUE;
    }

    return FALSE;
}


static
VOID
FwEfiInitializeMemory (
    VOID
    )

/*++

Routine Description:

    Builds the ranges from the firmware's memory descriptors, which are new
    for each program: free memory is free, what the firmware keeps is
    reserved, and anything else is the boot services'.

--*/

{
    PMEMORY_DESCRIPTOR Descriptor;
    ULONG Type;
    ULONG i;

    FwEfiRangeCount = 0;
    for (Descriptor = ArcGetMemoryDescriptor(NULL);
         Descriptor != NULL;
         Descriptor = ArcGetMemoryDescriptor(Descriptor)) {

        if (Descriptor->PageCount == 0) {
            continue;
        }

        switch (Descriptor->MemoryType) {
        case MemoryFree:
            Type = EfiConventionalMemory;
            break;

        case MemoryFirmwarePermanent:
        case MemoryExceptionBlock:
        case MemorySystemBlock:
            Type = EfiReservedMemoryType;
            break;

        case MemoryBad:
            Type = EfiUnusableMemory;
            break;

        default:
            Type = EfiBootServicesData;
            break;
        }

        for (i = 0; i < FwEfiRangeCount; i += 1) {
            if (FwEfiRanges[i].Start > Descriptor->BasePage) {
                break;
            }
        }
        FwEfiInsertRange(i, Descriptor->BasePage, Descriptor->PageCount, Type);
    }

    FwEfiMergeRanges();
    FwEfiMapKey += 1;
}


static
EFI_STATUS
FwEfiAllocatePages (
    IN EFI_ALLOCATE_TYPE Type,
    IN EFI_MEMORY_TYPE MemoryType,
    IN UINTN Pages,
    IN OUT EFI_PHYSICAL_ADDRESS *Memory
    )

/*++

Routine Description:

    The boot service AllocatePages. Pages are taken from the highest free
    range that has them, at its end; the firmware and its programs address
    memory below 4 GB only, and so no page is given from above it.

--*/

{
    PFW_EFI_RANGE Range;
    ULONG64 Limit = 0x100000;           // (the page at 4 GB)
    ULONG64 Start;
    ULONG64 End;
    ULONG i;

    if ((Memory == NULL) || (Pages == 0)) {
        return EFI_INVALID_PARAMETER;
    }

    if (Type == AllocateAddress) {
        if ((*Memory & (EFI_PAGE - 1)) != 0) {
            return EFI_INVALID_PARAMETER;
        }
        Start = *Memory >> EFI_PAGE_BITS;
        if (!FwEfiSetRange(Start, Pages, EfiConventionalMemory, MemoryType)) {
            return EFI_NOT_FOUND;
        }
        return EFI_SUCCESS;
    }

    if (Type == AllocateMaxAddress) {
        if (((*Memory + 1) >> EFI_PAGE_BITS) < Limit) {
            Limit = (*Memory + 1) >> EFI_PAGE_BITS;
        }
    } else if (Type != AllocateAnyPages) {
        return EFI_INVALID_PARAMETER;
    }

    for (i = FwEfiRangeCount; i != 0; i -= 1) {
        Range = &FwEfiRanges[i - 1];
        if (Range->Type != EfiConventionalMemory) {
            continue;
        }
        End = Range->Start + Range->Pages;
        if (End > Limit) {
            End = Limit;
        }
        if ((End <= Range->Start) || (End - Range->Start < Pages)) {
            continue;
        }
        Start = End - Pages;
        if (!FwEfiSetRange(Start, Pages, EfiConventionalMemory, MemoryType)) {
            return EFI_OUT_OF_RESOURCES;
        }
        *Memory = Start << EFI_PAGE_BITS;
        return EFI_SUCCESS;
    }

    return EFI_OUT_OF_RESOURCES;
}


static
EFI_STATUS
FwEfiFreePages (
    IN EFI_PHYSICAL_ADDRESS Memory,
    IN UINTN Pages
    )

/*++

Routine Description:

    The boot service FreePages.

--*/

{
    PFW_EFI_RANGE Range;
    ULONG64 Start = Memory >> EFI_PAGE_BITS;
    ULONG i;

    if (((Memory & (EFI_PAGE - 1)) != 0) || (Pages == 0)) {
        return EFI_INVALID_PARAMETER;
    }

    //
    // Only what was allocated is freed: not free memory, and not what the
    // firmware keeps.
    //

    for (i = 0; i < FwEfiRangeCount; i += 1) {
        Range = &FwEfiRanges[i];
        if ((Start >= Range->Start) && (Start + Pages <= Range->Start + Range->Pages)) {
            if ((Range->Type == EfiConventionalMemory) ||
                (Range->Type == EfiReservedMemoryType) ||
                (Range->Type == EfiUnusableMemory)) {
                return EFI_NOT_FOUND;
            }
            if (!FwEfiSetRange(Start, Pages, Range->Type, EfiConventionalMemory)) {
                return EFI_OUT_OF_RESOURCES;
            }
            return EFI_SUCCESS;
        }
    }

    return EFI_NOT_FOUND;
}


static
EFI_STATUS
FwEfiGetMemoryMap (
    IN OUT UINTN *MemoryMapSize,
    IN OUT EFI_MEMORY_DESCRIPTOR *MemoryMap,
    OUT UINTN *MapKey,
    OUT UINTN *DescriptorSize,
    OUT UINT32 *DescriptorVersion
    )

/*++

Routine Description:

    The boot service GetMemoryMap.

--*/

{
    UINTN Size = FwEfiRangeCount * sizeof(EFI_MEMORY_DESCRIPTOR);
    ULONG i;

    if (MemoryMapSize == NULL) {
        return EFI_INVALID_PARAMETER;
    }
    if (DescriptorSize != NULL) {
        *DescriptorSize = sizeof(EFI_MEMORY_DESCRIPTOR);
    }
    if (DescriptorVersion != NULL) {
        *DescriptorVersion = EFI_MEMORY_DESCRIPTOR_VERSION;
    }

    if ((*MemoryMapSize < Size) || (MemoryMap == NULL)) {
        *MemoryMapSize = Size;
        return EFI_BUFFER_TOO_SMALL;
    }

    for (i = 0; i < FwEfiRangeCount; i += 1) {
        MemoryMap[i].Type = FwEfiRanges[i].Type;
        MemoryMap[i].PhysicalStart = FwEfiRanges[i].Start << EFI_PAGE_BITS;
        MemoryMap[i].VirtualStart = 0;
        MemoryMap[i].NumberOfPages = FwEfiRanges[i].Pages;
        MemoryMap[i].Attribute = EFI_MEMORY_WB;
    }

    *MemoryMapSize = Size;
    if (MapKey != NULL) {
        *MapKey = FwEfiMapKey;
    }
    return EFI_SUCCESS;
}


static
EFI_STATUS
FwEfiAllocatePool (
    IN EFI_MEMORY_TYPE PoolType,
    IN UINTN Size,
    OUT VOID **Buffer
    )

/*++

Routine Description:

    The boot service AllocatePool. A block of pool is whole pages with a
    header at their start: the programs of this firmware allocate little
    from the pool, and a block freed is memory free again at once.

--*/

{
    EFI_PHYSICAL_ADDRESS Memory;
    PFW_EFI_POOL_HEADER Header;
    EFI_STATUS Status;
    UINTN Pages;

    if (Buffer == NULL) {
        return EFI_INVALID_PARAMETER;
    }

    Pages = (Size + sizeof(FW_EFI_POOL_HEADER) + EFI_PAGE - 1) >> EFI_PAGE_BITS;
    Status = FwEfiAllocatePages(AllocateAnyPages, PoolType, Pages, &Memory);
    if (EFI_ERROR(Status)) {
        *Buffer = NULL;
        return Status;
    }

    Header = (PFW_EFI_POOL_HEADER)(ULONG_PTR)Memory;
    Header->Signature = FW_EFI_POOL_SIGNATURE;
    Header->Pages = Pages;
    *Buffer = Header + 1;
    return EFI_SUCCESS;
}


static
EFI_STATUS
FwEfiFreePool (
    IN VOID *Buffer
    )

/*++

Routine Description:

    The boot service FreePool.

--*/

{
    PFW_EFI_POOL_HEADER Header;
    UINTN Pages;

    if ((Buffer == NULL) ||
        (((ULONG_PTR)Buffer & (EFI_PAGE - 1)) != sizeof(FW_EFI_POOL_HEADER))) {
        return EFI_INVALID_PARAMETER;
    }

    Header = (PFW_EFI_POOL_HEADER)Buffer - 1;
    if (Header->Signature != FW_EFI_POOL_SIGNATURE) {
        return EFI_INVALID_PARAMETER;
    }

    Pages = Header->Pages;
    Header->Signature = 0;
    return FwEfiFreePages((EFI_PHYSICAL_ADDRESS)(ULONG_PTR)Header, Pages);
}

//
// ------------------------------------------------- handles and protocols
//

typedef struct _FW_EFI_PROTOCOL {
    EFI_GUID *Guid;
    PVOID Interface;
} FW_EFI_PROTOCOL;

#define FW_EFI_PROTOCOLS 2

typedef struct _FW_EFI_HANDLE {
    FW_EFI_PROTOCOL Protocol[FW_EFI_PROTOCOLS];
} FW_EFI_HANDLE, *PFW_EFI_HANDLE;

//
// The handles: the program's image, the frame buffer, and each disk with its
// four primary partitions: the card, and the NVMe drive on the PCI Express
// connector of a Raspberry Pi 5 where there is one (arcfw\arm\nvme.c).
//

#define FW_EFI_PARTITIONS 4
#define FW_EFI_PHYSICAL_DISKS 2
#define FW_EFI_DISK_SLOTS (1 + FW_EFI_PARTITIONS)
#define FW_EFI_HANDLES (2 + FW_EFI_PHYSICAL_DISKS * FW_EFI_DISK_SLOTS)

static FW_EFI_HANDLE FwEfiHandles[FW_EFI_HANDLES];
static ULONG FwEfiHandleCount;

static EFI_GUID FwEfiLoadedImageGuid = LOADED_IMAGE_PROTOCOL;
static EFI_GUID FwEfiDevicePathGuid = DEVICE_PATH_PROTOCOL;
static EFI_GUID FwEfiBlockIoGuid = BLOCK_IO_PROTOCOL;
static EFI_GUID FwEfiGraphicsOutputGuid =
    { 0x9042a9de, 0x23dc, 0x4a38, 0x96, 0xfb, 0x7a, 0xde, 0xd0, 0x80, 0x51, 0x6a };


static
PFW_EFI_HANDLE
FwEfiNewHandle (
    IN EFI_GUID *Guid1,
    IN PVOID Interface1,
    IN EFI_GUID *Guid2 OPTIONAL,
    IN PVOID Interface2 OPTIONAL
    )

/*++

Routine Description:

    Makes a handle with one or two protocols.

--*/

{
    PFW_EFI_HANDLE Handle = &FwEfiHandles[FwEfiHandleCount];

    FwEfiHandleCount += 1;
    Handle->Protocol[0].Guid = Guid1;
    Handle->Protocol[0].Interface = Interface1;
    Handle->Protocol[1].Guid = Guid2;
    Handle->Protocol[1].Interface = Interface2;
    return Handle;
}


static
PVOID
FwEfiInterface (
    IN PFW_EFI_HANDLE Handle,
    IN EFI_GUID *Guid
    )

/*++

Routine Description:

    Returns the interface of a protocol of a handle, or NULL.

--*/

{
    ULONG i;

    for (i = 0; i < FW_EFI_PROTOCOLS; i += 1) {
        if ((Handle->Protocol[i].Guid != NULL) &&
            (RtlCompareMemory(Handle->Protocol[i].Guid, Guid, sizeof(EFI_GUID)) ==
                sizeof(EFI_GUID))) {
            return Handle->Protocol[i].Interface;
        }
    }
    return NULL;
}


//
// The block devices this firmware makes are of 512 byte blocks, whatever the
// disk: an NVMe drive of 4096 byte blocks is read and written through them
// like any other. The partition table of such a drive counts in its own
// blocks, though, and the loader of Windows (boot\efi\arcemul.c), which reads
// the table itself, takes a number of it for sectors of 512 bytes. It asks
// with this protocol, which no other firmware has: {50695850-4453-4B53-8C2E-
// 5A1F2F8C6E3B}, an interface of two 32-bit numbers, a version (1) and the
// bytes of a sector as the table counts them.
//

typedef struct _FW_EFI_PIXP_DISK {
    UINT32 Version;
    UINT32 TableSectorBytes;
} FW_EFI_PIXP_DISK;

#define FW_EFI_PIXP_DISK_PROTOCOL { 0x50695850, 0x4453, 0x4b53, { 0x8c, 0x2e, 0x5a, 0x1f, 0x2f, 0x8c, 0x6e, 0x3b } }

static EFI_GUID FwEfiPixpDiskGuid = FW_EFI_PIXP_DISK_PROTOCOL;
static FW_EFI_PIXP_DISK FwEfiPixpDisk[2];
static PFW_EFI_HANDLE FwEfiDiskHandles[FW_EFI_PHYSICAL_DISKS * FW_EFI_DISK_SLOTS];

static
EFI_STATUS
FwEfiHandleProtocol (
    IN EFI_HANDLE Handle,
    IN EFI_GUID *Protocol,
    OUT VOID **Interface
    )

/*++

Routine Description:

    The boot service HandleProtocol.

--*/

{
    ULONG i;

    if ((Protocol == NULL) || (Interface == NULL)) {
        return EFI_INVALID_PARAMETER;
    }

    //
    // The port's own protocol of a disk: the size of the sectors its
    // partition table counts in (FW_EFI_PIXP_DISK below). Answered for the
    // handle of a disk and for those of its partitions.
    //

    if (RtlEqualMemory(Protocol, &FwEfiPixpDiskGuid, sizeof(EFI_GUID))) {
        for (i = 0; i < FW_EFI_PHYSICAL_DISKS * FW_EFI_DISK_SLOTS; i += 1) {
            if ((FwEfiDiskHandles[i] != NULL) && (Handle == (EFI_HANDLE)FwEfiDiskHandles[i])) {
                FwEfiPixpDisk[i / FW_EFI_DISK_SLOTS].Version = 1;
                FwEfiPixpDisk[i / FW_EFI_DISK_SLOTS].TableSectorBytes = FW_EFI_SECTOR * FwDiskSectorScale(i / FW_EFI_DISK_SLOTS);
                *Interface = &FwEfiPixpDisk[i / FW_EFI_DISK_SLOTS];
                return EFI_SUCCESS;
            }
        }

        *Interface = NULL;
        return EFI_UNSUPPORTED;
    }

    for (i = 0; i < FwEfiHandleCount; i += 1) {
        if (Handle == (EFI_HANDLE)&FwEfiHandles[i]) {
            *Interface = FwEfiInterface(&FwEfiHandles[i], Protocol);
            return (*Interface != NULL) ? EFI_SUCCESS : EFI_UNSUPPORTED;
        }
    }

    *Interface = NULL;
    return EFI_INVALID_PARAMETER;
}


static
EFI_STATUS
FwEfiLocateHandle (
    IN EFI_LOCATE_SEARCH_TYPE SearchType,
    IN EFI_GUID *Protocol OPTIONAL,
    IN VOID *SearchKey OPTIONAL,
    IN OUT UINTN *BufferSize,
    OUT EFI_HANDLE *Buffer
    )

/*++

Routine Description:

    The boot service LocateHandle: all the handles, or those of a protocol.

--*/

{
    UINTN Size = 0;
    ULONG i;

    UNREFERENCED_PARAMETER(SearchKey);

    if ((BufferSize == NULL) ||
        ((SearchType != AllHandles) && ((SearchType != ByProtocol) || (Protocol == NULL)))) {
        return EFI_INVALID_PARAMETER;
    }

    for (i = 0; i < FwEfiHandleCount; i += 1) {
        if ((SearchType == AllHandles) ||
            (FwEfiInterface(&FwEfiHandles[i], Protocol) != NULL)) {
            if ((Buffer != NULL) && (Size + sizeof(EFI_HANDLE) <= *BufferSize)) {
                *(EFI_HANDLE *)((PUCHAR)Buffer + Size) = (EFI_HANDLE)&FwEfiHandles[i];
            }
            Size += sizeof(EFI_HANDLE);
        }
    }

    if (Size == 0) {
        return EFI_NOT_FOUND;
    }
    if ((Buffer == NULL) || (Size > *BufferSize)) {
        *BufferSize = Size;
        return EFI_BUFFER_TOO_SMALL;
    }
    *BufferSize = Size;
    return EFI_SUCCESS;
}

//
// --------------------------------------------------------------- the card
//
// The card and each of its partitions is a block device: the same card,
// from a first sector on. The device path of the card is one node of this
// firmware's own; a partition's is that node and the node of the partition.
//

typedef struct _FW_EFI_DISK {
    EFI_BLOCK_IO BlockIo;
    EFI_BLOCK_IO_MEDIA Media;
    ULONG Physical;                 // the disk it is, or is a partition of
    ULONG64 FirstSector;
    ULONG64 Sectors;
    UCHAR DevicePath[24 + 42 + 4];
} FW_EFI_DISK, *PFW_EFI_DISK;

//
// The block devices of the card are the first FW_EFI_DISK_SLOTS (the card,
// then its partitions), those of the second disk the next.
//

static FW_EFI_DISK FwEfiDisks[FW_EFI_PHYSICAL_DISKS * FW_EFI_DISK_SLOTS];
static ULONG FwEfiDiskFiles[FW_EFI_PHYSICAL_DISKS];
static BOOLEAN FwEfiDiskOpened[FW_EFI_PHYSICAL_DISKS];
#define FwEfiDiskOpen FwEfiDiskOpened[0]

static const PCHAR FwEfiDiskNames[FW_EFI_PHYSICAL_DISKS] = {
    FW_EFI_DISK_NAME,
    "scsi(0)disk(1)rdisk(0)partition(0)"
};

//
// The node of the card: a vendor's hardware node (type 1, subtype 4) of 24
// bytes with this firmware's identifier.
//

static const UCHAR FwEfiCardNode[24] = {
    0x01, 0x04, 24, 0,
    0x5a, 0x1f, 0x2f, 0x8c, 0x6e, 0x3b, 0x0c, 0x4d,
    0x9a, 0x51, 0x50, 0x69, 0x58, 0x50, 0x53, 0x44,
    0, 0, 0, 0
};

static const UCHAR FwEfiEndNode[4] = { 0x7f, 0xff, 4, 0 };


static
EFI_STATUS
FwEfiDiskTransfer (
    IN EFI_BLOCK_IO *This,
    IN UINT32 MediaId,
    IN EFI_LBA Lba,
    IN UINTN BufferSize,
    IN OUT VOID *Buffer,
    IN BOOLEAN Read
    )

/*++

Routine Description:

    Reads or writes sectors of the card or of a partition of it.

--*/

{
    PFW_EFI_DISK Disk = CONTAINING_RECORD(This, FW_EFI_DISK, BlockIo);
    LARGE_INTEGER Position;
    ARC_STATUS Status;
    PUCHAR Next = Buffer;
    ULONG Length;
    ULONG Count;

    if (!FwEfiDiskOpened[Disk->Physical]) {
        return EFI_DEVICE_ERROR;
    }
    if (MediaId != Disk->Media.MediaId) {
        return EFI_MEDIA_CHANGED;
    }
    if ((BufferSize % FW_EFI_SECTOR) != 0) {
        return EFI_BAD_BUFFER_SIZE;
    }
    if ((Lba > Disk->Sectors) || (BufferSize / FW_EFI_SECTOR > Disk->Sectors - Lba)) {
        return EFI_INVALID_PARAMETER;
    }
    if (BufferSize == 0) {
        return EFI_SUCCESS;
    }
    if (Buffer == NULL) {
        return EFI_INVALID_PARAMETER;
    }

    Position.QuadPart = (Disk->FirstSector + Lba) * FW_EFI_SECTOR;
    Status = ArcSeek(FwEfiDiskFiles[Disk->Physical], &Position, SeekAbsolute);
    while ((Status == ESUCCESS) && (BufferSize != 0)) {
        Length = (BufferSize > 0x100000) ? 0x100000 : (ULONG)BufferSize;
        if (Read) {
            Status = ArcRead(FwEfiDiskFiles[Disk->Physical], Next, Length, &Count);
        } else {
            Status = ArcWrite(FwEfiDiskFiles[Disk->Physical], Next, Length, &Count);
        }
        if ((Status == ESUCCESS) && (Count != Length)) {
            Status = EIO;
        }
        Next += Length;
        BufferSize -= Length;
    }

    return (Status == ESUCCESS) ? EFI_SUCCESS : EFI_DEVICE_ERROR;
}


static
EFI_STATUS
FwEfiDiskRead (
    IN EFI_BLOCK_IO *This,
    IN UINT32 MediaId,
    IN EFI_LBA Lba,
    IN UINTN BufferSize,
    OUT VOID *Buffer
    )
{
    return FwEfiDiskTransfer(This, MediaId, Lba, BufferSize, Buffer, TRUE);
}


static
EFI_STATUS
FwEfiDiskWrite (
    IN EFI_BLOCK_IO *This,
    IN UINT32 MediaId,
    IN EFI_LBA Lba,
    IN UINTN BufferSize,
    IN VOID *Buffer
    )
{
    return FwEfiDiskTransfer(This, MediaId, Lba, BufferSize, Buffer, FALSE);
}


static
EFI_STATUS
FwEfiDiskSuccess (
    VOID
    )

/*++

Routine Description:

    The reset and the flush of a block device: there is nothing to do, the
    firmware writes a sector when it is told to.

--*/

{
    return EFI_SUCCESS;
}


static
VOID
FwEfiMakeDisk (
    IN ULONG Index,
    IN ULONG64 FirstSector,
    IN ULONG64 Sectors,
    IN ULONG Partition,
    IN ULONG Signature,
    IN UCHAR MbrType
    )

/*++

Routine Description:

    Makes the block device of the card (partition number 0) or of a
    partition of it, with its device path and its handle.

--*/

{
    PFW_EFI_DISK Disk = &FwEfiDisks[Index];
    HARDDRIVE_DEVICE_PATH Node;
    PUCHAR Path = Disk->DevicePath;

    RtlZeroMemory(Disk, sizeof(FW_EFI_DISK));
    Disk->Physical = Index / FW_EFI_DISK_SLOTS;
    Disk->FirstSector = FirstSector;
    Disk->Sectors = Sectors;

    Disk->Media.MediaId = 1;
    Disk->Media.RemovableMedia = TRUE;
    Disk->Media.MediaPresent = TRUE;
    Disk->Media.LogicalPartition = (BOOLEAN)(Partition != 0);
    Disk->Media.BlockSize = FW_EFI_SECTOR;
    Disk->Media.IoAlign = 1;
    Disk->Media.LastBlock = Sectors - 1;

    Disk->BlockIo.Revision = EFI_BLOCK_IO_INTERFACE_REVISION;
    Disk->BlockIo.Media = &Disk->Media;
    Disk->BlockIo.Reset = (EFI_BLOCK_RESET)FwEfiDiskSuccess;
    Disk->BlockIo.ReadBlocks = (EFI_BLOCK_READ)FwEfiDiskRead;
    Disk->BlockIo.WriteBlocks = (EFI_BLOCK_WRITE)FwEfiDiskWrite;
    Disk->BlockIo.FlushBlocks = (EFI_BLOCK_FLUSH)FwEfiDiskSuccess;

    RtlCopyMemory(Path, FwEfiCardNode, sizeof(FwEfiCardNode));

    //
    // (the last four bytes of the node are the number of the disk: 0 the
    // card, 1 the NVMe drive)
    //

    Path[20] = (UCHAR)Disk->Physical;
    Path += sizeof(FwEfiCardNode);
    if (Partition != 0) {

        //
        // (The node is 42 bytes, which is where the structure's last member
        // ends.)
        //

        RtlZeroMemory(&Node, sizeof(Node));
        Node.Header.Type = MEDIA_DEVICE_PATH;
        Node.Header.SubType = MEDIA_HARDDRIVE_DP;
        Node.Header.Length[0] = 42;
        Node.PartitionNumber = Partition;
        Node.PartitionStart = FirstSector;
        Node.PartitionSize = Sectors;
        RtlCopyMemory(Node.Signature, &Signature, sizeof(ULONG));
        Node.MBRType = MbrType;
        Node.SignatureType = 1;
        RtlCopyMemory(Path, &Node, 42);
        Path += 42;
    }
    RtlCopyMemory(Path, FwEfiEndNode, sizeof(FwEfiEndNode));

    FwEfiDiskHandles[Index] = FwEfiNewHandle(&FwEfiBlockIoGuid,
                                             &Disk->BlockIo,
                                             &FwEfiDevicePathGuid,
                                             Disk->DevicePath);
}


static
VOID
FwEfiInitializeDisks (
    VOID
    )

/*++

Routine Description:

    Opens the card and makes the block devices of the card and of the
    primary partitions of its master boot record. The handle of partition
    n is FwEfiDiskHandles[n], NULL if there is none; the card's is the
    first.

--*/

{
    static ULONG SectorBuffer[FW_EFI_SECTOR / sizeof(ULONG)];
    PUCHAR Sector = (PUCHAR)SectorBuffer;
    FILE_INFORMATION Information;
    LARGE_INTEGER Position;
    ULONG64 Sectors;
    PUCHAR Entry;
    ULONG Signature;
    ULONG First;
    ULONG Length;
    ULONG Count;
    ULONG i;

    ULONG Physical;
    ULONG Base;
    ULONG64 FirstSector;
    ULONG64 LengthSectors;

    RtlZeroMemory(FwEfiDiskHandles, sizeof(FwEfiDiskHandles));
    for (Physical = 0; Physical < FW_EFI_PHYSICAL_DISKS; Physical += 1) {
        Base = Physical * FW_EFI_DISK_SLOTS;
        FwEfiDiskOpened[Physical] = FALSE;
        if (ArcOpen(FwEfiDiskNames[Physical], ArcOpenReadWrite, &FwEfiDiskFiles[Physical]) != ESUCCESS) {
            continue;
        }
        if (ArcGetFileInformation(FwEfiDiskFiles[Physical], &Information) != ESUCCESS) {
            ArcClose(FwEfiDiskFiles[Physical]);
            continue;
        }
        Sectors = (ULONG64)Information.EndingAddress.QuadPart / FW_EFI_SECTOR;
        if (Sectors == 0) {
            ArcClose(FwEfiDiskFiles[Physical]);
            continue;
        }

        FwEfiDiskOpened[Physical] = TRUE;
        FwEfiMakeDisk(Base, 0, Sectors, 0, 0, 0);

        Position.QuadPart = 0;
        if ((ArcSeek(FwEfiDiskFiles[Physical], &Position, SeekAbsolute) != ESUCCESS) ||
            (ArcRead(FwEfiDiskFiles[Physical], Sector, FW_EFI_SECTOR, &Count) != ESUCCESS) ||
            (Count != FW_EFI_SECTOR) ||
            (Sector[510] != 0x55) || (Sector[511] != 0xaa)) {
            continue;
        }

        RtlCopyMemory(&Signature, Sector + 0x1b8, sizeof(ULONG));
        for (i = 0; i < FW_EFI_PARTITIONS; i += 1) {
            Entry = Sector + 0x1be + 16 * i;
            RtlCopyMemory(&First, Entry + 8, sizeof(ULONG));
            RtlCopyMemory(&Length, Entry + 12, sizeof(ULONG));

            //
            // (Not an unused entry, an extended partition or the cover of a
            // GUID partition table.)
            //

            if ((Entry[4] == 0) || (Entry[4] == 0x05) || (Entry[4] == 0x0f) || (Entry[4] == 0xee) ||
                (Length == 0)) {
                continue;
            }

            //
            // (The table counts in the sectors of the disk, which on an NVMe
            // drive may be of 4096 bytes; the block devices made here are of
            // 512 byte blocks for every disk, FW_EFI_SECTOR, so the place and
            // the size of a partition are put into those. The file system of
            // the partition says its own sector size, and the loader reads it
            // by bytes.)
            //

            FirstSector = (ULONG64)First * FwDiskSectorScale(Physical);
            LengthSectors = (ULONG64)Length * FwDiskSectorScale(Physical);
            if ((FirstSector >= Sectors) || (LengthSectors > Sectors - FirstSector)) {
                continue;
            }
            FwEfiMakeDisk(Base + i + 1, FirstSector, LengthSectors, i + 1, Signature, 1);
        }
    }
}

//
// ------------------------------------------------------ the frame buffer
//
// The graphics output protocol, of which a program reads the mode: the
// frame buffer is the one the firmware's display has, and no other mode
// can be set.
//

typedef struct _FW_EFI_GRAPHICS_INFORMATION {
    UINT32 Version;
    UINT32 HorizontalResolution;
    UINT32 VerticalResolution;
    UINT32 PixelFormat;
    UINT32 RedMask;
    UINT32 GreenMask;
    UINT32 BlueMask;
    UINT32 ReservedMask;
    UINT32 PixelsPerScanLine;
} FW_EFI_GRAPHICS_INFORMATION;

#define FW_EFI_PIXEL_BITMASK 2

typedef struct _FW_EFI_GRAPHICS_MODE {
    UINT32 MaxMode;
    UINT32 Mode;
    FW_EFI_GRAPHICS_INFORMATION *Info;
    UINTN SizeOfInfo;
    EFI_PHYSICAL_ADDRESS FrameBufferBase;
    UINTN FrameBufferSize;
} FW_EFI_GRAPHICS_MODE;

typedef struct _FW_EFI_GRAPHICS_OUTPUT {
    PVOID QueryMode;
    PVOID SetMode;
    PVOID Blt;
    FW_EFI_GRAPHICS_MODE *Mode;
} FW_EFI_GRAPHICS_OUTPUT;

static FW_EFI_GRAPHICS_INFORMATION FwEfiGraphicsInformation;
static FW_EFI_GRAPHICS_MODE FwEfiGraphicsMode;
static FW_EFI_GRAPHICS_OUTPUT FwEfiGraphicsOutput;


static
EFI_STATUS
FwEfiUnsupported (
    VOID
    )

/*++

Routine Description:

    A service or a function of a protocol that this firmware does not have.

--*/

{
    return EFI_UNSUPPORTED;
}


static
VOID
FwEfiInitializeGraphics (
    VOID
    )

/*++

Routine Description:

    Makes the handle of the frame buffer, if the firmware has a display.

--*/

{
    if (!DisplayOutput || (VideoData.FrameBase == 0) || (VideoData.BitsPerPixel != 32)) {
        return;
    }

    FwEfiGraphicsInformation.Version = 0;
    FwEfiGraphicsInformation.HorizontalResolution = MonitorData.HorizontalResolution;
    FwEfiGraphicsInformation.VerticalResolution = MonitorData.VerticalResolution;
    FwEfiGraphicsInformation.PixelFormat = FW_EFI_PIXEL_BITMASK;
    FwEfiGraphicsInformation.GreenMask = 0x0000ff00;
    if (VideoData.PixelOrder == BCM_PIXEL_ORDER_RGB) {
        FwEfiGraphicsInformation.RedMask = 0x000000ff;
        FwEfiGraphicsInformation.BlueMask = 0x00ff0000;
    } else {
        FwEfiGraphicsInformation.RedMask = 0x00ff0000;
        FwEfiGraphicsInformation.BlueMask = 0x000000ff;
    }
    FwEfiGraphicsInformation.ReservedMask = 0xff000000;
    FwEfiGraphicsInformation.PixelsPerScanLine = VideoData.BytesPerScanLine / 4;

    FwEfiGraphicsMode.MaxMode = 1;
    FwEfiGraphicsMode.Mode = 0;
    FwEfiGraphicsMode.Info = &FwEfiGraphicsInformation;
    FwEfiGraphicsMode.SizeOfInfo = sizeof(FwEfiGraphicsInformation);
    FwEfiGraphicsMode.FrameBufferBase = VideoData.FrameBase;
    FwEfiGraphicsMode.FrameBufferSize = VideoData.FrameSize;

    FwEfiGraphicsOutput.QueryMode = (PVOID)FwEfiUnsupported;
    FwEfiGraphicsOutput.SetMode = (PVOID)FwEfiUnsupported;
    FwEfiGraphicsOutput.Blt = (PVOID)FwEfiUnsupported;
    FwEfiGraphicsOutput.Mode = &FwEfiGraphicsMode;

    FwEfiNewHandle(&FwEfiGraphicsOutputGuid, &FwEfiGraphicsOutput, NULL, NULL);
}

//
// ------------------------------------------------------------ the console
//
// Text goes to the firmware's console as bytes with the control sequences
// of an ARC console; keys come from it the same way.
//

static SIMPLE_TEXT_OUTPUT_MODE FwEfiTextMode;
static SIMPLE_TEXT_OUTPUT_INTERFACE FwEfiTextOutput;
static SIMPLE_INPUT_INTERFACE FwEfiTextInput;

//
// The line drawing and block characters of Unicode a loader prints, as the
// characters of the firmware's font (code page 437).
//

static const struct {
    USHORT Unicode;
    UCHAR Oem;
} FwEfiCharacters[] = {
    { 0x2500, 0xc4 }, { 0x2502, 0xb3 }, { 0x250c, 0xda }, { 0x2510, 0xbf },
    { 0x2514, 0xc0 }, { 0x2518, 0xd9 }, { 0x251c, 0xc3 }, { 0x2524, 0xb4 },
    { 0x252c, 0xc2 }, { 0x2534, 0xc1 }, { 0x253c, 0xc5 }, { 0x2550, 0xcd },
    { 0x2551, 0xba }, { 0x2554, 0xc9 }, { 0x2557, 0xbb }, { 0x255a, 0xc8 },
    { 0x255d, 0xbc }, { 0x2560, 0xcc }, { 0x2563, 0xb9 }, { 0x2566, 0xcb },
    { 0x2569, 0xca }, { 0x256c, 0xce }, { 0x2588, 0xdb }, { 0x2591, 0xb0 },
    { 0x2592, 0xb1 }, { 0x2593, 0xb2 }, { 0x25a0, 0xfe }, { 0x25b2, 0x1e },
    { 0x25ba, 0x10 }, { 0x25bc, 0x1f }, { 0x25c4, 0x11 }, { 0x2191, 0x18 },
    { 0x2193, 0x19 }
};

//
// The colors of an EFI attribute (blue 1, green 2, red 4) as those of an
// ARC console (red 1, green 2, blue 4).
//

static const UCHAR FwEfiColors[8] = { 0, 4, 2, 6, 1, 5, 3, 7 };


static
VOID
FwEfiConsoleSize (
    OUT PULONG Columns,
    OUT PULONG Rows
    )

/*++

Routine Description:

    Returns the size of the console: the display's, or that of a terminal
    on the serial port.

--*/

{
    if (DisplayOutput && (MaxColumn > 0) && (MaxRow > 0)) {
        *Columns = MaxColumn + 1;
        *Rows = MaxRow + 1;
    } else {
        *Columns = 80;
        *Rows = 25;
    }
}


static
EFI_STATUS
FwEfiOutputString (
    IN SIMPLE_TEXT_OUTPUT_INTERFACE *This,
    IN CHAR16 *String
    )

/*++

Routine Description:

    Writes a string to the console, and follows the cursor.

--*/

{
    UCHAR Buffer[128];
    ULONG Columns;
    ULONG Rows;
    ULONG Length = 0;
    ULONG Count;
    USHORT Character;
    UCHAR Oem;
    ULONG i;

    UNREFERENCED_PARAMETER(This);

    if (String == NULL) {
        return EFI_INVALID_PARAMETER;
    }

    FwEfiConsoleSize(&Columns, &Rows);
    while ((Character = *String++) != 0) {
        if (Character < 0x80) {
            Oem = (UCHAR)Character;
        } else {
            Oem = '?';
            for (i = 0; i < sizeof(FwEfiCharacters) / sizeof(FwEfiCharacters[0]); i += 1) {
                if (FwEfiCharacters[i].Unicode == Character) {
                    Oem = FwEfiCharacters[i].Oem;
                    break;
                }
            }
        }

        if (Oem == '\r') {
            FwEfiTextMode.CursorColumn = 0;
        } else if (Oem == '\n') {
            if (FwEfiTextMode.CursorRow < (INT32)Rows - 1) {
                FwEfiTextMode.CursorRow += 1;
            }
        } else if (Oem == '\b') {
            if (FwEfiTextMode.CursorColumn > 0) {
                FwEfiTextMode.CursorColumn -= 1;
            }
        } else if (FwEfiTextMode.CursorColumn < (INT32)Columns - 1) {
            FwEfiTextMode.CursorColumn += 1;
        }

        Buffer[Length++] = Oem;
        if (Length == sizeof(Buffer)) {
            ArcWrite(ARC_CONSOLE_OUTPUT, Buffer, Length, &Count);
            Length = 0;
        }
    }

    if (Length != 0) {
        ArcWrite(ARC_CONSOLE_OUTPUT, Buffer, Length, &Count);
    }
    return EFI_SUCCESS;
}


static
EFI_STATUS
FwEfiQueryMode (
    IN SIMPLE_TEXT_OUTPUT_INTERFACE *This,
    IN UINTN ModeNumber,
    OUT UINTN *Columns,
    OUT UINTN *Rows
    )
{
    ULONG ConsoleColumns;
    ULONG ConsoleRows;

    UNREFERENCED_PARAMETER(This);

    if (ModeNumber != 0) {
        return EFI_UNSUPPORTED;
    }
    FwEfiConsoleSize(&ConsoleColumns, &ConsoleRows);
    *Columns = ConsoleColumns;
    *Rows = ConsoleRows;
    return EFI_SUCCESS;
}


static
EFI_STATUS
FwEfiSetAttribute (
    IN SIMPLE_TEXT_OUTPUT_INTERFACE *This,
    IN UINTN Attribute
    )

/*++

Routine Description:

    Sets the colors of the text: the foreground in the low four bits of the
    attribute (bit 3 the high intensity), the background in the next three.

--*/

{
    UNREFERENCED_PARAMETER(This);

    FwEfiTextMode.Attribute = (INT32)Attribute;
    FwPrint("%c0m", ASCII_CSI);
    if ((Attribute & 8) != 0) {
        FwPrint("%c1m", ASCII_CSI);
    }
    FwPrint("%c3%dm", ASCII_CSI, FwEfiColors[Attribute & 7]);
    FwPrint("%c4%dm", ASCII_CSI, FwEfiColors[(Attribute >> 4) & 7]);
    return EFI_SUCCESS;
}


static
EFI_STATUS
FwEfiSetCursorPosition (
    IN SIMPLE_TEXT_OUTPUT_INTERFACE *This,
    IN UINTN Column,
    IN UINTN Row
    )
{
    ULONG Columns;
    ULONG Rows;

    UNREFERENCED_PARAMETER(This);

    FwEfiConsoleSize(&Columns, &Rows);
    if ((Column >= Columns) || (Row >= Rows)) {
        return EFI_UNSUPPORTED;
    }
    FwEfiTextMode.CursorColumn = (INT32)Column;
    FwEfiTextMode.CursorRow = (INT32)Row;
    FwSetPosition((ULONG)Row, (ULONG)Column);
    return EFI_SUCCESS;
}


static
EFI_STATUS
FwEfiClearScreen (
    IN SIMPLE_TEXT_OUTPUT_INTERFACE *This
    )
{
    FwClearScreen();
    return FwEfiSetCursorPosition(This, 0, 0);
}


static
EFI_STATUS
FwEfiTextReset (
    IN SIMPLE_TEXT_OUTPUT_INTERFACE *This,
    IN BOOLEAN ExtendedVerification
    )
{
    UNREFERENCED_PARAMETER(ExtendedVerification);

    FwEfiSetAttribute(This, EFI_LIGHTGRAY);
    return FwEfiClearScreen(This);
}


static
EFI_STATUS
FwEfiTextSuccess (
    VOID
    )

/*++

Routine Description:

    The functions of the text output that have nothing to do here: the test
    of a string (what cannot be shown is shown as a question mark), the one
    mode set again, and the cursor, which the firmware's console does not
    show.

--*/

{
    return EFI_SUCCESS;
}


static
BOOLEAN
FwEfiNextByte (
    OUT PUCHAR Byte
    )

/*++

Routine Description:

    Reads the next byte of a key's sequence from the console, if it comes
    at once.

--*/

{
    ULONG Count;
    ULONG Tries;

    for (Tries = 0; Tries < 20; Tries += 1) {
        if (ArcGetReadStatus(ARC_CONSOLE_INPUT) == ESUCCESS) {
            return (BOOLEAN)((ArcRead(ARC_CONSOLE_INPUT, Byte, 1, &Count) == ESUCCESS) &&
                             (Count == 1));
        }
        FwStallExecution(1000);
    }
    return FALSE;
}


static
EFI_STATUS
FwEfiReadKeyStroke (
    IN SIMPLE_INPUT_INTERFACE *This,
    OUT EFI_INPUT_KEY *Key
    )

/*++

Routine Description:

    Reads a key, if there is one. The keys that are no characters come from
    the firmware's keyboard as a control sequence (the introducer, a letter,
    and for a function key one more); a terminal on the serial port sends
    the introducer as an escape and a bracket.

--*/

{
    static const struct {
        UCHAR Final;
        UINT16 ScanCode;
    } Keys[] = {
        { 'A', SCAN_UP }, { 'B', SCAN_DOWN }, { 'C', SCAN_RIGHT }, { 'D', SCAN_LEFT },
        { 'H', SCAN_HOME }, { 'K', SCAN_END }, { '@', SCAN_INSERT }, { 'P', SCAN_DELETE },
        { '?', SCAN_PAGE_UP }, { '/', SCAN_PAGE_DOWN }
    }, FunctionKeys[] = {
        { 'P', SCAN_F1 }, { 'Q', SCAN_F2 }, { 'w', SCAN_F3 }, { 'x', SCAN_F4 },
        { 't', SCAN_F5 }, { 'u', SCAN_F6 }, { 'q', SCAN_F7 }, { 'r', SCAN_F8 },
        { 'p', SCAN_F9 }, { 'M', SCAN_F10 }
    };
    UCHAR Byte;
    ULONG Count;
    ULONG i;

    UNREFERENCED_PARAMETER(This);

    if (Key == NULL) {
        return EFI_INVALID_PARAMETER;
    }
    if (ArcGetReadStatus(ARC_CONSOLE_INPUT) != ESUCCESS) {
        return EFI_NOT_READY;
    }
    if ((ArcRead(ARC_CONSOLE_INPUT, &Byte, 1, &Count) != ESUCCESS) || (Count != 1)) {
        return EFI_DEVICE_ERROR;
    }

    Key->ScanCode = SCAN_NULL;
    // ARC keyboards send LF for Enter. The EFI loader expects CR.
    Key->UnicodeChar = (Byte == '\n') ? '\r' : Byte;

    if (Byte == ASCII_ESC) {
        if (!FwEfiNextByte(&Byte)) {
            Key->ScanCode = SCAN_ESC;
            Key->UnicodeChar = 0;
            return EFI_SUCCESS;
        }
        if (Byte != '[') {

            //
            // (An escape and a key: the escape is given, the key is lost.)
            //

            Key->ScanCode = SCAN_ESC;
            Key->UnicodeChar = 0;
            return EFI_SUCCESS;
        }
        Byte = ASCII_CSI;
    }

    if (Byte == ASCII_CSI) {
        Key->UnicodeChar = 0;
        if (!FwEfiNextByte(&Byte)) {
            return EFI_NOT_READY;
        }
        if (Byte == 'O') {
            if (!FwEfiNextByte(&Byte)) {
                return EFI_NOT_READY;
            }
            for (i = 0; i < sizeof(FunctionKeys) / sizeof(FunctionKeys[0]); i += 1) {
                if (FunctionKeys[i].Final == Byte) {
                    Key->ScanCode = FunctionKeys[i].ScanCode;
                    return EFI_SUCCESS;
                }
            }
            return EFI_NOT_READY;
        }
        for (i = 0; i < sizeof(Keys) / sizeof(Keys[0]); i += 1) {
            if (Keys[i].Final == Byte) {
                Key->ScanCode = Keys[i].ScanCode;
                return EFI_SUCCESS;
            }
        }
        return EFI_NOT_READY;
    }

    return EFI_SUCCESS;
}


static
EFI_STATUS
FwEfiInputReset (
    IN SIMPLE_INPUT_INTERFACE *This,
    IN BOOLEAN ExtendedVerification
    )

/*++

Routine Description:

    Drops the keys that wait.

--*/

{
    UCHAR Byte;
    ULONG Count;

    UNREFERENCED_PARAMETER(This);
    UNREFERENCED_PARAMETER(ExtendedVerification);

    while (ArcGetReadStatus(ARC_CONSOLE_INPUT) == ESUCCESS) {
        if (ArcRead(ARC_CONSOLE_INPUT, &Byte, 1, &Count) != ESUCCESS) {
            break;
        }
    }
    return EFI_SUCCESS;
}


static
EFI_STATUS
FwEfiWaitForEvent (
    IN UINTN NumberOfEvents,
    IN EFI_EVENT *Event,
    OUT UINTN *Index
    )

/*++

Routine Description:

    The boot service WaitForEvent. The one event there is is the key of the
    console.

--*/

{
    UINTN i;

    if ((NumberOfEvents == 0) || (Event == NULL) || (Index == NULL)) {
        return EFI_INVALID_PARAMETER;
    }
    for (i = 0; i < NumberOfEvents; i += 1) {
        if (Event[i] != FwEfiTextInput.WaitForKey) {
            return EFI_INVALID_PARAMETER;
        }
    }

    while (ArcGetReadStatus(ARC_CONSOLE_INPUT) != ESUCCESS) {
        FwStallExecution(1000);
    }
    *Index = 0;
    return EFI_SUCCESS;
}


static
EFI_STATUS
FwEfiCheckEvent (
    IN EFI_EVENT Event
    )

/*++

Routine Description:

    The boot service CheckEvent.

--*/

{
    if (Event != FwEfiTextInput.WaitForKey) {
        return EFI_INVALID_PARAMETER;
    }
    return (ArcGetReadStatus(ARC_CONSOLE_INPUT) == ESUCCESS) ? EFI_SUCCESS : EFI_NOT_READY;
}

//
// ------------------------------------------------------ the other services
//

static EFI_SYSTEM_TABLE FwEfiSystemTable;
static EFI_BOOT_SERVICES FwEfiBootServices;
static EFI_RUNTIME_SERVICES FwEfiRuntimeServices;
static EFI_LOADED_IMAGE FwEfiLoadedImage;
static BOOLEAN FwEfiBootServicesEnded;

// FwPrint follows the console once the menu opens. Keep handoff markers
// on UART10 even when USB and HDMI are the selected console.
static VOID
FwEfiPi5Trace(PCHAR Text)
{
    while (*Text) {
        if (SerialBootWrite(*Text++, SERIAL_PORT0_BASE) != ESUCCESS) {
            break;
        }
    }
}


static
VOID
FwEfiCloseDisk (
    VOID
    )
{
    ULONG Physical;

    for (Physical = 0; Physical < FW_EFI_PHYSICAL_DISKS; Physical += 1) {
        if (FwEfiDiskOpened[Physical]) {
            ArcClose(FwEfiDiskFiles[Physical]);
            FwEfiDiskOpened[Physical] = FALSE;
        }
    }
}


static
EFI_TPL
FwEfiRaiseTpl (
    IN EFI_TPL NewTpl
    )

/*++

Routine Description:

    The boot service RaiseTPL: there are no events that a level would hold
    off.

--*/

{
    UNREFERENCED_PARAMETER(NewTpl);

    return TPL_APPLICATION;
}


static
VOID
FwEfiRestoreTpl (
    IN EFI_TPL OldTpl
    )
{
    UNREFERENCED_PARAMETER(OldTpl);
}


static
EFI_STATUS
FwEfiStall (
    IN UINTN Microseconds
    )
{
    FwStallExecution((ULONG)Microseconds);
    return EFI_SUCCESS;
}


static
EFI_STATUS
FwEfiSetWatchdogTimer (
    IN UINTN Timeout,
    IN UINT64 WatchdogCode,
    IN UINTN DataSize,
    IN CHAR16 *WatchdogData OPTIONAL
    )

/*++

Routine Description:

    The boot service SetWatchdogTimer: this firmware sets no watchdog on a
    program, and so there is none to set again or to stop.

--*/

{
    UNREFERENCED_PARAMETER(Timeout);
    UNREFERENCED_PARAMETER(WatchdogCode);
    UNREFERENCED_PARAMETER(DataSize);
    UNREFERENCED_PARAMETER(WatchdogData);

    return EFI_SUCCESS;
}


static
EFI_STATUS
FwEfiExit (
    IN EFI_HANDLE ImageHandle,
    IN EFI_STATUS ExitStatus,
    IN UINTN ExitDataSize,
    IN CHAR16 *ExitData OPTIONAL
    )

/*++

Routine Description:

    The boot service Exit: the program ends where it is, and the firmware
    goes back to its menu.

--*/

{
    UCHAR Byte;
    ULONG Count;

    UNREFERENCED_PARAMETER(ImageHandle);
    UNREFERENCED_PARAMETER(ExitDataSize);
    UNREFERENCED_PARAMETER(ExitData);

    FwEfiCloseDisk();
    FwPrint("\r\nThe program ended with the status %lx. Press any key.\r\n", (ULONG)ExitStatus);
    ArcRead(ARC_CONSOLE_INPUT, &Byte, 1, &Count);
    FwpEnterInteractiveMode();
    return EFI_SUCCESS;
}


static
EFI_STATUS
FwEfiExitBootServices (
    IN EFI_HANDLE ImageHandle,
    IN UINTN MapKey
    )

/*++

Routine Description:

    The boot service ExitBootServices: the program has the machine from
    here. It must have read the memory map as it is.

--*/

{
    UNREFERENCED_PARAMETER(ImageHandle);

    if (MapKey != FwEfiMapKey) {
        return EFI_INVALID_PARAMETER;
    }

    if (FwBcm2712) {
        FwEfiPi5Trace("Pi 5: ExitBootServices, stopping USB\r\n");
        if (!UsbHaltRp1()) {
            FwEfiPi5Trace("Pi 5: xHCI halt failed\r\n");
            return EFI_DEVICE_ERROR;
        }
    }
    FwEfiCloseDisk();
    if (FwBcm2712) {
        FwEfiPi5Trace("Pi 5: USB stopped, disk closed, leaving EFI\r\n");
    }
    FwEfiBootServicesEnded = TRUE;
    return EFI_SUCCESS;
}


static
EFI_STATUS
FwEfiGetTime (
    OUT EFI_TIME *Time,
    OUT EFI_TIME_CAPABILITIES *Capabilities OPTIONAL
    )

/*++

Routine Description:

    The run time service GetTime: the firmware's time (the board has no
    clock that keeps it).

--*/

{
    PTIME_FIELDS Fields;

    if (Time == NULL) {
        return EFI_INVALID_PARAMETER;
    }

    Fields = FwGetTime();
    RtlZeroMemory(Time, sizeof(EFI_TIME));
    Time->Year = (UINT16)Fields->Year;
    Time->Month = (UINT8)Fields->Month;
    Time->Day = (UINT8)Fields->Day;
    Time->Hour = (UINT8)Fields->Hour;
    Time->Minute = (UINT8)Fields->Minute;
    Time->Second = (UINT8)Fields->Second;
    Time->TimeZone = EFI_UNSPECIFIED_TIMEZONE;

    if (Capabilities != NULL) {
        Capabilities->Resolution = 1;
        Capabilities->Accuracy = 0;
        Capabilities->SetsToZero = FALSE;
    }
    return EFI_SUCCESS;
}


static
EFI_STATUS
FwEfiNoVariable (
    VOID
    )

/*++

Routine Description:

    The run time services GetVariable and GetNextVariableName: the firmware
    keeps no variables of this kind.

--*/

{
    return EFI_NOT_FOUND;
}


static
EFI_STATUS
FwEfiResetSystem (
    IN EFI_RESET_TYPE ResetType,
    IN EFI_STATUS ResetStatus,
    IN UINTN DataSize,
    IN CHAR16 *ResetData OPTIONAL
    )
{
    UNREFERENCED_PARAMETER(ResetType);
    UNREFERENCED_PARAMETER(ResetStatus);
    UNREFERENCED_PARAMETER(DataSize);
    UNREFERENCED_PARAMETER(ResetData);

    ArcReboot();
    return EFI_DEVICE_ERROR;
}


//
// The one configuration table: the ARC configuration tree.
//

#define FW_EFI_TREE_PAGES 16

static EFI_CONFIGURATION_TABLE FwEfiConfigurationTable;
static EFI_GUID FwEfiTreeGuid = ARC_TREE_TABLE_GUID;


static
VOID
FwEfiWriteTree (
    IN PARC_TREE_TABLE Table,
    IN ULONG Limit,
    IN PCONFIGURATION_COMPONENT Component,
    IN ULONG Depth
    )

/*++

Routine Description:

    Writes the records of a component, of its children and of its peers to
    the table, the component before its children. What does not fit is left
    out.

Arguments:

    Table - the table.

    Limit - the size of its memory.

    Component - the first component.

    Depth - how deep in the tree it is.

--*/

{
    PARC_TREE_RECORD Record;
    ULONG Length;

    for (; Component != NULL; Component = ArcGetPeer(Component)) {
        Length = sizeof(ARC_TREE_RECORD) +
                 ARC_TREE_ROUND(Component->IdentifierLength) +
                 ARC_TREE_ROUND(Component->ConfigurationDataLength);

        if (Table->Length + Length > Limit) {
            return;
        }

        Record = (PARC_TREE_RECORD)((PUCHAR)Table + Table->Length);
        RtlZeroMemory(Record, Length);
        Record->Depth = Depth;
        Record->Class = Component->Class;
        Record->Type = Component->Type;
        RtlCopyMemory(&Record->Flags, &Component->Flags, sizeof(ULONG));
        Record->Version = Component->Version;
        Record->Revision = Component->Revision;
        Record->Key = Component->Key;
        Record->AffinityMask = Component->AffinityMask;
        Record->ConfigurationDataLength = Component->ConfigurationDataLength;
        Record->IdentifierLength = Component->IdentifierLength;
        if ((Component->Identifier != NULL) && (Component->IdentifierLength != 0)) {
            RtlCopyMemory(Record + 1, Component->Identifier, Component->IdentifierLength);
        }
        if ((Component->ConfigurationDataLength != 0) &&
            (ArcGetConfigurationData((PUCHAR)(Record + 1) +
                                         ARC_TREE_ROUND(Component->IdentifierLength),
                                     Component) != ESUCCESS)) {
            Record->ConfigurationDataLength = 0;
            Length = sizeof(ARC_TREE_RECORD) + ARC_TREE_ROUND(Component->IdentifierLength);
        }

        Table->Length += Length;
        Table->Count += 1;
        FwEfiWriteTree(Table, Limit, ArcGetChild(Component), Depth + 1);
    }
}


static
VOID
FwEfiInitializeTree (
    VOID
    )

/*++

Routine Description:

    Makes the configuration table with the ARC configuration tree, in
    memory of the boot services: the program reads it while they last.

--*/

{
    EFI_PHYSICAL_ADDRESS Memory;
    PARC_TREE_TABLE Table;

    if (EFI_ERROR(FwEfiAllocatePages(AllocateAnyPages,
                                     EfiBootServicesData,
                                     FW_EFI_TREE_PAGES,
                                     &Memory))) {
        return;
    }

    Table = (PARC_TREE_TABLE)(ULONG_PTR)Memory;
    Table->Signature = ARC_TREE_TABLE_SIGNATURE;
    Table->Length = sizeof(ARC_TREE_TABLE);
    Table->Count = 0;
    Table->Reserved = 0;
    FwEfiWriteTree(Table, FW_EFI_TREE_PAGES * EFI_PAGE, ArcGetChild(NULL), 0);

    RtlCopyMemory(&FwEfiConfigurationTable.VendorGuid, &FwEfiTreeGuid, sizeof(EFI_GUID));
    FwEfiConfigurationTable.VendorTable = Table;
    FwEfiSystemTable.NumberOfTableEntries = 1;
    FwEfiSystemTable.ConfigurationTable = &FwEfiConfigurationTable;
}


static
VOID
FwEfiInitializeTables (
    VOID
    )

/*++

Routine Description:

    Fills in the system table and the tables of the services.

--*/

{
    PVOID *Entry;
    ULONG i;

    //
    // Every service is one this firmware does not have, but those below.
    //

    RtlZeroMemory(&FwEfiBootServices, sizeof(FwEfiBootServices));
    Entry = (PVOID *)(&FwEfiBootServices.Hdr + 1);
    for (i = 0; i < (sizeof(FwEfiBootServices) - sizeof(EFI_TABLE_HEADER)) / sizeof(PVOID); i += 1) {
        Entry[i] = (PVOID)FwEfiUnsupported;
    }

    RtlZeroMemory(&FwEfiRuntimeServices, sizeof(FwEfiRuntimeServices));
    Entry = (PVOID *)(&FwEfiRuntimeServices.Hdr + 1);
    for (i = 0; i < (sizeof(FwEfiRuntimeServices) - sizeof(EFI_TABLE_HEADER)) / sizeof(PVOID); i += 1) {
        Entry[i] = (PVOID)FwEfiUnsupported;
    }

    FwEfiBootServices.Hdr.Signature = EFI_BOOT_SERVICES_SIGNATURE;
    FwEfiBootServices.Hdr.Revision = EFI_BOOT_SERVICES_REVISION;
    FwEfiBootServices.Hdr.HeaderSize = sizeof(FwEfiBootServices);
    FwEfiBootServices.RaiseTPL = (EFI_RAISE_TPL)FwEfiRaiseTpl;
    FwEfiBootServices.RestoreTPL = (EFI_RESTORE_TPL)FwEfiRestoreTpl;
    FwEfiBootServices.AllocatePages = (EFI_ALLOCATE_PAGES)FwEfiAllocatePages;
    FwEfiBootServices.FreePages = (EFI_FREE_PAGES)FwEfiFreePages;
    FwEfiBootServices.GetMemoryMap = (EFI_GET_MEMORY_MAP)FwEfiGetMemoryMap;
    FwEfiBootServices.AllocatePool = (EFI_ALLOCATE_POOL)FwEfiAllocatePool;
    FwEfiBootServices.FreePool = (EFI_FREE_POOL)FwEfiFreePool;
    FwEfiBootServices.WaitForEvent = (EFI_WAIT_FOR_EVENT)FwEfiWaitForEvent;
    FwEfiBootServices.CheckEvent = (EFI_CHECK_EVENT)FwEfiCheckEvent;
    FwEfiBootServices.HandleProtocol = (EFI_HANDLE_PROTOCOL)FwEfiHandleProtocol;
    FwEfiBootServices.PCHandleProtocol = (EFI_HANDLE_PROTOCOL)FwEfiHandleProtocol;
    FwEfiBootServices.LocateHandle = (EFI_LOCATE_HANDLE)FwEfiLocateHandle;
    FwEfiBootServices.Exit = (EFI_EXIT)FwEfiExit;
    FwEfiBootServices.ExitBootServices = (EFI_EXIT_BOOT_SERVICES)FwEfiExitBootServices;
    FwEfiBootServices.Stall = (EFI_STALL)FwEfiStall;
    FwEfiBootServices.SetWatchdogTimer = (EFI_SET_WATCHDOG_TIMER)FwEfiSetWatchdogTimer;

    FwEfiRuntimeServices.Hdr.Signature = EFI_RUNTIME_SERVICES_SIGNATURE;
    FwEfiRuntimeServices.Hdr.Revision = EFI_RUNTIME_SERVICES_REVISION;
    FwEfiRuntimeServices.Hdr.HeaderSize = sizeof(FwEfiRuntimeServices);
    FwEfiRuntimeServices.GetTime = (EFI_GET_TIME)FwEfiGetTime;
    FwEfiRuntimeServices.GetVariable = (EFI_GET_VARIABLE)FwEfiNoVariable;
    FwEfiRuntimeServices.GetNextVariableName = (EFI_GET_NEXT_VARIABLE_NAME)FwEfiNoVariable;
    FwEfiRuntimeServices.ResetSystem = (EFI_RESET_SYSTEM)FwEfiResetSystem;

    RtlZeroMemory(&FwEfiTextMode, sizeof(FwEfiTextMode));
    FwEfiTextMode.MaxMode = 1;
    FwEfiTextMode.Attribute = EFI_LIGHTGRAY;

    FwEfiTextOutput.Reset = (EFI_TEXT_RESET)FwEfiTextReset;
    FwEfiTextOutput.OutputString = (EFI_TEXT_OUTPUT_STRING)FwEfiOutputString;
    FwEfiTextOutput.TestString = (EFI_TEXT_TEST_STRING)FwEfiTextSuccess;
    FwEfiTextOutput.QueryMode = (EFI_TEXT_QUERY_MODE)FwEfiQueryMode;
    FwEfiTextOutput.SetMode = (EFI_TEXT_SET_MODE)FwEfiTextSuccess;
    FwEfiTextOutput.SetAttribute = (EFI_TEXT_SET_ATTRIBUTE)FwEfiSetAttribute;
    FwEfiTextOutput.ClearScreen = (EFI_TEXT_CLEAR_SCREEN)FwEfiClearScreen;
    FwEfiTextOutput.SetCursorPosition = (EFI_TEXT_SET_CURSOR_POSITION)FwEfiSetCursorPosition;
    FwEfiTextOutput.EnableCursor = (EFI_TEXT_ENABLE_CURSOR)FwEfiTextSuccess;
    FwEfiTextOutput.Mode = &FwEfiTextMode;

    FwEfiTextInput.Reset = (EFI_INPUT_RESET)FwEfiInputReset;
    FwEfiTextInput.ReadKeyStroke = (EFI_INPUT_READ_KEY)FwEfiReadKeyStroke;
    FwEfiTextInput.WaitForKey = (EFI_EVENT)&FwEfiTextInput;

    RtlZeroMemory(&FwEfiSystemTable, sizeof(FwEfiSystemTable));
    FwEfiSystemTable.Hdr.Signature = EFI_SYSTEM_TABLE_SIGNATURE;
    FwEfiSystemTable.Hdr.Revision = EFI_SYSTEM_TABLE_REVISION;
    FwEfiSystemTable.Hdr.HeaderSize = sizeof(FwEfiSystemTable);
    FwEfiSystemTable.FirmwareVendor = L"PiXPSP1";
    FwEfiSystemTable.FirmwareRevision = 1;
    FwEfiSystemTable.ConIn = &FwEfiTextInput;
    FwEfiSystemTable.ConOut = &FwEfiTextOutput;
    FwEfiSystemTable.StdErr = &FwEfiTextOutput;
    FwEfiSystemTable.RuntimeServices = &FwEfiRuntimeServices;
    FwEfiSystemTable.BootServices = &FwEfiBootServices;
    FwEfiSystemTable.NumberOfTableEntries = 0;
    FwEfiSystemTable.ConfigurationTable = NULL;
}

//
// ------------------------------------------------------------ the program
//

static
ARC_STATUS
FwEfiReadFile (
    IN ULONG FileId,
    IN ULONG Offset,
    OUT PVOID Buffer,
    IN ULONG Length
    )

/*++

Routine Description:

    Reads bytes of a file from an offset: all of them, or it fails.

--*/

{
    LARGE_INTEGER Position;
    ARC_STATUS Status;
    ULONG Count;

    Position.QuadPart = Offset;
    Status = ArcSeek(FileId, &Position, SeekAbsolute);
    if (Status == ESUCCESS) {
        Status = ArcRead(FileId, Buffer, Length, &Count);
        if ((Status == ESUCCESS) && (Count != Length)) {
            Status = EBADF;
        }
    }
    return Status;
}


static
ARC_STATUS
FwEfiLoadImage (
    IN ULONG FileId,
    IN PIMAGE_NT_HEADERS64 FileHeaders,
    IN ULONG HeadersOffset,
    OUT PULONG_PTR ImageBase,
    OUT PULONG_PTR EntryPoint
    )

/*++

Routine Description:

    Loads an image of 64 bits into pages of its own: the headers and the
    sections where the headers say, the rest zero; and relocates it from
    the base it was linked for to where it is.

Arguments:

    FileId - the open file.

    FileHeaders - the headers of the file, read by the caller.

    HeadersOffset - where they are in the file.

Return Value:

    ESUCCESS; ENOMEM if there is no memory for the image; EBADF if the
    image is not sound.

--*/

{
    EFI_PHYSICAL_ADDRESS Memory;
    PIMAGE_NT_HEADERS64 Headers;
    PIMAGE_SECTION_HEADER Section;
    PIMAGE_DATA_DIRECTORY Directory;
    PIMAGE_BASE_RELOCATION Block;
    PIMAGE_BASE_RELOCATION End;
    PUCHAR Base;
    PUSHORT Entry;
    ULONG64 UNALIGNED *Address;
    ULONG64 Delta;
    ARC_STATUS Status;
    ULONG ImageSize = FileHeaders->OptionalHeader.SizeOfImage;
    ULONG HeadersSize = FileHeaders->OptionalHeader.SizeOfHeaders;
    ULONG Length;
    ULONG Count;
    ULONG i;

    if ((ImageSize == 0) || (HeadersSize > ImageSize) ||
        (HeadersOffset + sizeof(IMAGE_NT_HEADERS64) > HeadersSize)) {
        return EBADF;
    }

    if (EFI_ERROR(FwEfiAllocatePages(AllocateAnyPages,
                                     EfiLoaderCode,
                                     (ImageSize + EFI_PAGE - 1) >> EFI_PAGE_BITS,
                                     &Memory))) {
        return ENOMEM;
    }
    Base = (PUCHAR)(ULONG_PTR)Memory;
    RtlZeroMemory(Base, ImageSize);

    Status = FwEfiReadFile(FileId, 0, Base, HeadersSize);
    if (Status != ESUCCESS) {
        return Status;
    }

    Headers = (PIMAGE_NT_HEADERS64)(Base + HeadersOffset);
    Section = (PIMAGE_SECTION_HEADER)((PUCHAR)&Headers->OptionalHeader +
                                      Headers->FileHeader.SizeOfOptionalHeader);
    if ((PUCHAR)(Section + Headers->FileHeader.NumberOfSections) > Base + HeadersSize) {
        return EBADF;
    }

    for (i = 0; i < Headers->FileHeader.NumberOfSections; i += 1, Section += 1) {
        Length = Section->SizeOfRawData;
        if ((Section->Misc.VirtualSize != 0) && (Section->Misc.VirtualSize < Length)) {
            Length = Section->Misc.VirtualSize;
        }
        if ((Length == 0) || (Section->PointerToRawData == 0)) {
            continue;
        }
        if ((Section->VirtualAddress > ImageSize) || (Length > ImageSize - Section->VirtualAddress)) {
            return EBADF;
        }
        Status = FwEfiReadFile(FileId, Section->PointerToRawData, Base + Section->VirtualAddress, Length);
        if (Status != ESUCCESS) {
            return Status;
        }
    }

    //
    // The relocations: each block names the addresses of one page.
    //

    Delta = (ULONG64)(ULONG_PTR)Base - Headers->OptionalHeader.ImageBase;
    Directory = &Headers->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
    if ((Delta != 0) && (Headers->OptionalHeader.NumberOfRvaAndSizes > IMAGE_DIRECTORY_ENTRY_BASERELOC)) {
        if ((Headers->FileHeader.Characteristics & IMAGE_FILE_RELOCS_STRIPPED) != 0) {
            return EBADF;
        }
        if ((Directory->VirtualAddress > ImageSize) ||
            (Directory->Size > ImageSize - Directory->VirtualAddress)) {
            return EBADF;
        }

        Block = (PIMAGE_BASE_RELOCATION)(Base + Directory->VirtualAddress);
        End = (PIMAGE_BASE_RELOCATION)((PUCHAR)Block + Directory->Size);
        while (((PUCHAR)Block + sizeof(IMAGE_BASE_RELOCATION) <= (PUCHAR)End) &&
               (Block->SizeOfBlock >= sizeof(IMAGE_BASE_RELOCATION)) &&
               (Block->SizeOfBlock <= (ULONG)((PUCHAR)End - (PUCHAR)Block))) {

            Entry = (PUSHORT)(Block + 1);
            Count = (Block->SizeOfBlock - sizeof(IMAGE_BASE_RELOCATION)) / sizeof(USHORT);
            for (i = 0; i < Count; i += 1) {
                if ((Entry[i] >> 12) == IMAGE_REL_BASED_ABSOLUTE) {
                    continue;
                }
                if (((Entry[i] >> 12) != IMAGE_REL_BASED_DIR64) ||
                    (Block->VirtualAddress > ImageSize - sizeof(ULONG64) - 0xfff)) {
                    return EBADF;
                }
                Address = (ULONG64 UNALIGNED *)(Base + Block->VirtualAddress + (Entry[i] & 0xfff));
                *Address += Delta;
            }
            Block = (PIMAGE_BASE_RELOCATION)((PUCHAR)Block + Block->SizeOfBlock);
        }
        Headers->OptionalHeader.ImageBase = (ULONG64)(ULONG_PTR)Base;
    }

    *ImageBase = (ULONG_PTR)Base;
    *EntryPoint = (ULONG_PTR)Base + Headers->OptionalHeader.AddressOfEntryPoint;
    return ESUCCESS;
}


BOOLEAN
FwEfiExecute (
    IN PCHAR Path,
    OUT ARC_STATUS *Result
    )

/*++

Routine Description:

    Loads and runs a program if it is an EFI program: an image of 64 bits
    for this processor whose subsystem is that of an EFI application. Called
    by FwPrivateExecute with the memory descriptors new, before it looks at
    the file as an ARC program.

Arguments:

    Path - the ARC path of the file.

    Result - set, if the file is an EFI program, to ESUCCESS when the
        program ran and returned, or to why it was not run.

Return Value:

    FALSE if the file is not an EFI program (or cannot be read: the caller
    then finds that out itself).

--*/

{
    static ULONG HeaderBuffer[1024 / sizeof(ULONG)];
    PIMAGE_DOS_HEADER DosHeader = (PIMAGE_DOS_HEADER)HeaderBuffer;
    PIMAGE_NT_HEADERS64 Headers;
    EFI_PHYSICAL_ADDRESS Stack;
    PFW_EFI_HANDLE ImageHandle;
    ULONG_PTR ImageBase;
    ULONG_PTR EntryPoint;
    ARC_STATUS Status;
    ULONG Partition;
    ULONG FileId;
    ULONG Count;

    if (ArcOpen(Path, ArcOpenReadOnly, &FileId) != ESUCCESS) {
        return FALSE;
    }
    if ((ArcRead(FileId, HeaderBuffer, sizeof(HeaderBuffer), &Count) != ESUCCESS) ||
        (Count < sizeof(IMAGE_DOS_HEADER)) ||
        (DosHeader->e_magic != IMAGE_DOS_SIGNATURE) ||
        (DosHeader->e_lfanew < 0) ||
        ((ULONG)DosHeader->e_lfanew + sizeof(IMAGE_NT_HEADERS64) > Count)) {
        ArcClose(FileId);
        return FALSE;
    }

    Headers = (PIMAGE_NT_HEADERS64)((PUCHAR)HeaderBuffer + DosHeader->e_lfanew);
    if ((Headers->Signature != IMAGE_NT_SIGNATURE) ||
        (Headers->FileHeader.Machine != IMAGE_FILE_MACHINE_ARM64) ||
        (Headers->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) ||
        (Headers->OptionalHeader.Subsystem != IMAGE_SUBSYSTEM_EFI_APPLICATION)) {
        ArcClose(FileId);
        return FALSE;
    }

    //
    // An EFI program. What it is given is made anew for it.
    //

    FwEfiHandleCount = 0;
    FwEfiBootServicesEnded = FALSE;
    if (FwBcm2712) {
        FwPrint("Pi 5: ARM64 EFI image found, loading\r\n");
    }
    FwEfiInitializeMemory();
    FwEfiInitializeTables();
    FwEfiInitializeTree();

    Status = FwEfiLoadImage(FileId, Headers, DosHeader->e_lfanew, &ImageBase, &EntryPoint);
    ArcClose(FileId);
    if (Status != ESUCCESS) {
        *Result = Status;
        return TRUE;
    }
    Headers = (PIMAGE_NT_HEADERS64)(ImageBase + ((PIMAGE_DOS_HEADER)ImageBase)->e_lfanew);

    if (EFI_ERROR(FwEfiAllocatePages(AllocateAnyPages, EfiLoaderData, FW_EFI_STACK_PAGES, &Stack))) {
        *Result = ENOMEM;
        return TRUE;
    }

    //
    // The handles: the image's first, then the devices. The image's device
    // is the partition of the card its path names, or the card.
    //

    ImageHandle = FwEfiNewHandle(&FwEfiLoadedImageGuid, &FwEfiLoadedImage, NULL, NULL);
    FwEfiInitializeDisks();
    FwEfiInitializeGraphics();

    RtlZeroMemory(&FwEfiLoadedImage, sizeof(FwEfiLoadedImage));
    FwEfiLoadedImage.Revision = EFI_IMAGE_INFORMATION_REVISION;
    FwEfiLoadedImage.SystemTable = &FwEfiSystemTable;
    FwEfiLoadedImage.ImageBase = (PVOID)ImageBase;
    FwEfiLoadedImage.ImageSize = Headers->OptionalHeader.SizeOfImage;
    FwEfiLoadedImage.ImageCodeType = EfiLoaderCode;
    FwEfiLoadedImage.ImageDataType = EfiLoaderData;
    FwEfiLoadedImage.Unload = (EFI_IMAGE_UNLOAD)FwEfiUnsupported;
    if ((FwGetPathMnemonicKey(Path, "partition", &Partition) == 0) &&
        (Partition <= FW_EFI_PARTITIONS)) {
        FwEfiLoadedImage.DeviceHandle = (EFI_HANDLE)FwEfiDiskHandles[Partition];
    }
    if (FwEfiLoadedImage.DeviceHandle == NULL) {
        FwEfiLoadedImage.DeviceHandle = (EFI_HANDLE)FwEfiDiskHandles[0];
    }

    if (FwBcm2712) {
        FwEfiPi5Trace("Pi 5: entering Windows loader\r\n");
        FwPrint("Pi 5: entering EFI loader at %08lx\r\n", (ULONG)(ULONG_PTR)EntryPoint);
    }
    ArcFlushAllCaches();

    //
    // The program is entered with its handle and the system table, on its
    // own stack. (All of this is below 4 GB.)
    //

    FwpTransfer((ULONG)EntryPoint,
                (ULONG)Stack + FW_EFI_STACK_PAGES * EFI_PAGE,
                (ULONG)(ULONG_PTR)ImageHandle,
                (PCHAR *)&FwEfiSystemTable,
                NULL);

    FwEfiCloseDisk();
    *Result = ESUCCESS;
    return TRUE;
}
