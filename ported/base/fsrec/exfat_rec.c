/*++

Module Name:

    exfat_rec.c

Abstract:

    The recognizer for exFAT volumes, of the port: XP SP1 has no exFAT. It is made as the NTFS
    recognizer beside it is (ntfs_rec.c): a mount request is answered with
    STATUS_FS_DRIVER_REQUIRED when the first sector of the volume is the boot sector of an exFAT
    volume, and the load request that follows loads exfat.sys (base\fs\exfat of the port).

--*/

#include "fs_rec.h"

#ifdef ALLOC_PRAGMA
#pragma alloc_text(PAGE,ExFatRecFsControl)
#endif

static
BOOLEAN
IsExFatVolume(
    IN PUCHAR BootSector,
    IN ULONG BytesPerSector
    )
{
    static const UCHAR name[8] = { 'E', 'X', 'F', 'A', 'T', ' ', ' ', ' ' };
    ULONG i;

    //
    // The name of the file system after the jump, zeroes where a FAT volume has its parameter
    // block, the size of a sector as the device has it, one FAT or two, and the signature.
    //

    if (RtlCompareMemory( BootSector + 3, name, 8 ) != 8) {
        return FALSE;
    }

    for (i = 11; i < 64; i++) {
        if (BootSector[i] != 0) {
            return FALSE;
        }
    }

    if (BootSector[108] < 9 || BootSector[108] > 12 ||
        (1u << BootSector[108]) != BytesPerSector ||
        (BootSector[110] != 1 && BootSector[110] != 2) ||
        BootSector[510] != 0x55 || BootSector[511] != 0xAA) {
        return FALSE;
    }

    return TRUE;
}

NTSTATUS
ExFatRecFsControl(
    IN PDEVICE_OBJECT DeviceObject,
    IN PIRP Irp
    )

/*++

Routine Description:

    This function performs the mount and driver reload functions for this mini-
    file system recognizer driver.

Arguments:

    DeviceObject - Pointer to this driver's device object.

    Irp - Pointer to the I/O Request Packet (IRP) representing the function to
        be performed.

Return Value:

    The function value is the final status of the operation.

--*/

{
    NTSTATUS status;
    PIO_STACK_LOCATION irpSp;
    PDEVICE_OBJECT targetDevice;
    PUCHAR buffer;
    LARGE_INTEGER byteOffset;
    ULONG bytesPerSector;

    PAGED_CODE();

    irpSp = IoGetCurrentIrpStackLocation( Irp );

    switch ( irpSp->MinorFunction ) {

    case IRP_MN_MOUNT_VOLUME:

        status = STATUS_UNRECOGNIZED_VOLUME;

        targetDevice = irpSp->Parameters.MountVolume.DeviceObject;

        if (FsRecGetDeviceSectorSize( targetDevice,
                                      &bytesPerSector )) {

            byteOffset.QuadPart = 0;
            buffer = NULL;

            if (FsRecReadBlock( targetDevice,
                                &byteOffset,
                                512,
                                bytesPerSector,
                                (PVOID *)&buffer,
                                NULL ) &&
                IsExFatVolume( buffer, bytesPerSector )) {

                status = STATUS_FS_DRIVER_REQUIRED;
            }

            if (buffer != NULL) {
                ExFreePool( buffer );
            }
        }

        break;

    case IRP_MN_LOAD_FILE_SYSTEM:

        status = FsRecLoadFileSystem( DeviceObject,
                                      L"\\Registry\\Machine\\System\\CurrentControlSet\\Services\\exfat" );
        break;

    default:

        status = STATUS_INVALID_DEVICE_REQUEST;

    }

    Irp->IoStatus.Status = status;
    IoCompleteRequest( Irp, IO_NO_INCREMENT );

    return status;
}
