/*++

Module Name:

    efidisk.c

Abstract:

    The disks of the ARM64 loader (in place of the routines of biosdrv.c that
    find the disks of an IA64 machine).

    The loader names a disk multi(0)disk(0)rdisk(n). IA64's routines number
    the disks whose device path ends in an ATAPI or a SCSI node, or in a
    vendor's node, and nothing else. The disks of these machines are none of
    that: an SD card, a USB or NVMe or SATA disk, a virtio disk of a virtual
    machine, each with a device path of its own kind, and the card the
    system starts from is removable media.

    Here a disk is every device with the block I/O protocol that is a whole
    device and not a partition of one, has media in it, and is not a CD.
    The disks are numbered in the order the firmware lists them, which is
    the same throughout one run of the loader; the kernel does not rely on
    the numbers but finds each disk by its signature (ARC_DISK_INFORMATION).

--*/

#include "bldr.h"
#include "bootarm64.h"
#include "efi.h"
#include "efip.h"
#include "..\biosdrv.h"
#include "extern.h"

//
// (as biosdrv.c has it)
//

#define DEVICE_NOT_FOUND 0xFEEBEE

//
// The handles of the disks, in a buffer of the firmware's pool, found at
// the first use.
//

static EFI_HANDLE *BlpDisks = NULL;
static ULONG BlpDiskCount = 0;
static BOOLEAN BlpDisksKnown = FALSE;


static
VOID
BlpFindDisks (
    VOID
    )

/*++

Routine Description:

    Lists the disks, once.

--*/

{
    EFI_HANDLE *Handles = NULL;
    EFI_BLOCK_IO *BlkIo;
    EFI_BLOCK_IO_MEDIA *Media;
    EFI_STATUS Status;
    UINTN Size = 0;
    ULONG Count;
    ULONG Disks;
    ULONG i;

    if (BlpDisksKnown) {
        return;
    }
    BlpDisksKnown = TRUE;

    FlipToPhysical();

    Status = EfiBS->LocateHandle(ByProtocol, &EfiBlockIoProtocol, NULL, &Size, NULL);
    if (Status == EFI_BUFFER_TOO_SMALL) {
        Status = EfiBS->AllocatePool(EfiLoaderData, Size, &Handles);
        if (!EFI_ERROR(Status)) {
            Status = EfiBS->LocateHandle(ByProtocol,
                                         &EfiBlockIoProtocol,
                                         NULL,
                                         &Size,
                                         Handles);
        }
    }

    if (!EFI_ERROR(Status)) {
        Count = (ULONG)(Size / sizeof(EFI_HANDLE));
        Disks = 0;
        for (i = 0; i < Count; i += 1) {
            Status = EfiBS->HandleProtocol(Handles[i], &EfiBlockIoProtocol, &BlkIo);
            if (EFI_ERROR(Status)) {
                continue;
            }
            Media = BlkIo->Media;
            if (Media->LogicalPartition || !Media->MediaPresent) {
                continue;
            }

            //
            // (A CD: its sectors are 2048 bytes and it cannot be written.)
            //

            if (Media->RemovableMedia && Media->ReadOnly && (Media->BlockSize == 2048)) {
                continue;
            }

            //
            // (Not a disk at all: a block device whose blocks are not 512
            // bytes. The firmware of QEMU's "virt" machine has its flash
            // memory, where it keeps its variables, as one with blocks of
            // 256 KB, and the shared sources of the loader read a sector
            // of every disk into a buffer of 512 bytes: the firmware then
            // wrote 256 KB over the loader's stack.)
            //

            if (Media->BlockSize != 512) {
                continue;
            }

            Handles[Disks] = Handles[i];
            Disks += 1;
        }
        BlpDisks = Handles;
        BlpDiskCount = Disks;
    }

    FlipToVirtual();
}


ULONG
GetDriveCount (
    VOID
    )

/*++

Routine Description:

    Returns the number of disks.

--*/

{
    BlpFindDisks();
    return BlpDiskCount;
}


EFI_HANDLE
GetHardDrive (
    ULONG DriveId
    )

/*++

Routine Description:

    Returns the firmware's handle of a disk.

Arguments:

    DriveId - the number of the disk: the n of rdisk(n).

Return Value:

    The handle, or DEVICE_NOT_FOUND.

--*/

{
    BlpFindDisks();
    if (DriveId >= BlpDiskCount) {
        return (EFI_HANDLE)DEVICE_NOT_FOUND;
    }
    return BlpDisks[DriveId];
}


ULONG
BlArm64BootDriveId (
    VOID
    )

/*++

Routine Description:

    Returns the number of the disk the loader was started from: the disk
    whose device path the path of the loader's own device (a partition of
    it) begins with.

Return Value:

    The number of the disk; zero if the loader's device is none of the
    disks (the first disk is then the best guess there is).

--*/

{
    EFI_LOADED_IMAGE *Image;
    EFI_DEVICE_PATH *BootPath;
    EFI_DEVICE_PATH *DiskPath;
    EFI_DEVICE_PATH UNALIGNED *Boot;
    EFI_DEVICE_PATH UNALIGNED *Disk;
    EFI_STATUS Status;
    ULONG Found = 0;
    ULONG Length;
    ULONG i;

    BlpFindDisks();

    FlipToPhysical();

    Status = EfiBS->HandleProtocol(EfiImageHandle, &EfiLoadedImageProtocol, &Image);
    if (!EFI_ERROR(Status)) {
        Status = EfiBS->HandleProtocol(Image->DeviceHandle, &EfiDevicePathProtocol, &BootPath);
    }

    if (!EFI_ERROR(Status)) {
        for (i = 0; i < BlpDiskCount; i += 1) {
            Status = EfiBS->HandleProtocol(BlpDisks[i], &EfiDevicePathProtocol, &DiskPath);
            if (EFI_ERROR(Status)) {
                continue;
            }

            Boot = BootPath;
            Disk = DiskPath;
            while (!IsDevicePathEnd(Disk)) {
                Length = DevicePathNodeLength(Disk);
                if (IsDevicePathEnd(Boot) ||
                    (DevicePathNodeLength(Boot) != Length) ||
                    (Length < sizeof(EFI_DEVICE_PATH)) ||
                    (RtlCompareMemory(Boot, Disk, Length) != Length)) {
                    break;
                }
                Boot = (EFI_DEVICE_PATH UNALIGNED *)((PUCHAR)Boot + Length);
                Disk = (EFI_DEVICE_PATH UNALIGNED *)((PUCHAR)Disk + Length);
            }
            if (IsDevicePathEnd(Disk)) {
                Found = i;
                break;
            }
        }
    }

    FlipToVirtual();
    return Found;
}
