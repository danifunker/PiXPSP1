/*
 * rw.c: reading, writing, flushing.
 *
 * A file has two valid data lengths: the one of its header, which the cache manager goes by, and the
 * one on the disk (ValidOnDisk), which moves when data is written to the disk and is what the
 * directory entry gets. A read from the disk past it gives zeroes; a write to the disk that begins
 * past it zeroes what lies between first.
 */

#include "exfat.h"

static PVOID
ExfBuffer(PIRP Irp)
{
    if (Irp->MdlAddress != NULL) {
        return MmGetSystemAddressForMdlSafe(Irp->MdlAddress, NormalPagePriority);
    }
    return Irp->UserBuffer;
}

static NTSTATUS
ExfLockBuffer(PIRP Irp, ULONG Length, LOCK_OPERATION Operation)
{
    PMDL Mdl;

    if (Irp->MdlAddress != NULL) {
        return STATUS_SUCCESS;
    }
    Mdl = IoAllocateMdl(Irp->UserBuffer, Length, FALSE, FALSE, Irp);
    if (Mdl == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }
    try {
        MmProbeAndLockPages(Mdl, Irp->RequestorMode, Operation);
    } except (EXCEPTION_EXECUTE_HANDLER) {
        IoFreeMdl(Mdl);
        Irp->MdlAddress = NULL;
        return STATUS_INVALID_USER_BUFFER;
    }
    return STATUS_SUCCESS;
}

static ULONGLONG
ExfValidOnDisk(PEXF_FCB Fcb)
{
    ULONGLONG Valid;

    ExAcquireFastMutex(&Fcb->HeaderMutex);
    Valid = Fcb->ValidOnDisk;
    ExReleaseFastMutex(&Fcb->HeaderMutex);
    return Valid;
}

NTSTATUS
ExfDeviceFlush(PEXF_VCB Vcb)
{
    PIRP Irp;
    KEVENT Event;
    IO_STATUS_BLOCK Iosb;
    NTSTATUS Status;

    if (KeGetCurrentIrql() != PASSIVE_LEVEL) {
        return STATUS_SUCCESS;
    }
    KeInitializeEvent(&Event, NotificationEvent, FALSE);
    Irp = IoBuildSynchronousFsdRequest(IRP_MJ_FLUSH_BUFFERS, Vcb->Target, NULL, 0, NULL, &Event, &Iosb);
    if (Irp == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }
    Status = IoCallDriver(Vcb->Target, Irp);
    if (Status == STATUS_PENDING) {
        KeWaitForSingleObject(&Event, Executive, KernelMode, FALSE, NULL);
        Status = Iosb.Status;
    }
    return Status;
}

/* Sectors of the volume itself, for a handle of the volume. */
static NTSTATUS
ExfVolumeIo(PEXF_VCB Vcb, PIRP Irp, BOOLEAN Write)
{
    PIO_STACK_LOCATION IrpSp = IoGetCurrentIrpStackLocation(Irp);
    ULONG Length = IrpSp->Parameters.Read.Length;
    LARGE_INTEGER Offset = IrpSp->Parameters.Read.ByteOffset;
    NTSTATUS Status;

    if (Length == 0) {
        return STATUS_SUCCESS;
    }
    if ((Offset.LowPart & (Vcb->SectorSize - 1)) || (Length & (Vcb->SectorSize - 1)) || Offset.QuadPart < 0) {
        return STATUS_INVALID_PARAMETER;
    }
    if (Write && (Vcb->Flags & VCB_READONLY)) {
        return STATUS_MEDIA_WRITE_PROTECTED;
    }
    Status = ExfLockBuffer(Irp, Length, Write ? IoReadAccess : IoWriteAccess);
    if (!NT_SUCCESS(Status)) {
        return Status;
    }
    Status = ExfDeviceIo(Vcb, Vcb->Target, (UCHAR)(Write ? IRP_MJ_WRITE : IRP_MJ_READ),
                         (ULONGLONG)Offset.QuadPart, Length, NULL, Irp->MdlAddress, 0, FALSE);
    if (NT_SUCCESS(Status)) {
        Irp->IoStatus.Information = Length;
        if (IrpSp->FileObject->Flags & FO_SYNCHRONOUS_IO) {
            IrpSp->FileObject->CurrentByteOffset.QuadPart = Offset.QuadPart + Length;
        }
    }
    return Status;
}

static VOID
ExfStartCaching(PEXF_FCB Fcb, PFILE_OBJECT FileObject)
{
    if (FileObject->PrivateCacheMap == NULL) {
        CcInitializeCacheMap(FileObject, (PCC_FILE_SIZES)&Fcb->Header.AllocationSize, FALSE,
                             &ExfData.CacheCallbacks, Fcb);
        CcSetReadAheadGranularity(FileObject, 0x10000);
    }
}

NTSTATUS
ExfRead(PEXF_VCB Vcb, PIRP Irp)
{
    PIO_STACK_LOCATION IrpSp = IoGetCurrentIrpStackLocation(Irp);
    PFILE_OBJECT FileObject = IrpSp->FileObject;
    PEXF_FCB Fcb = (PEXF_FCB)FileObject->FsContext;
    ULONG Length = IrpSp->Parameters.Read.Length;
    LARGE_INTEGER Offset = IrpSp->Parameters.Read.ByteOffset;
    BOOLEAN Paging = (BOOLEAN)((Irp->Flags & IRP_PAGING_IO) != 0);
    BOOLEAN NoCache = (BOOLEAN)((Irp->Flags & IRP_NOCACHE) != 0);
    PERESOURCE Resource;
    ULONGLONG FileSize;
    NTSTATUS Status = STATUS_SUCCESS;

    Irp->IoStatus.Information = 0;

    if (IrpSp->MinorFunction & IRP_MN_COMPLETE) {
        CcMdlReadComplete(FileObject, Irp->MdlAddress);
        Irp->MdlAddress = NULL;
        return STATUS_SUCCESS;
    }
    if (Fcb->Flags & FCB_VOLUME) {
        return ExfVolumeIo(Vcb, Irp, FALSE);
    }
    if (IsDir(Fcb)) {
        return STATUS_INVALID_DEVICE_REQUEST;
    }
    if (Length == 0) {
        return STATUS_SUCCESS;
    }
    if (Offset.QuadPart < 0) {
        return STATUS_INVALID_PARAMETER;
    }
    if (NoCache && !Paging &&
        ((Offset.LowPart & (Vcb->SectorSize - 1)) || (Length & (Vcb->SectorSize - 1)))) {
        return STATUS_INVALID_PARAMETER;
    }

    Resource = Paging ? &Fcb->Paging : &Fcb->Main;
    ExAcquireResourceSharedLite(Resource, TRUE);

    FileSize = (ULONGLONG)Fcb->Header.FileSize.QuadPart;
    if (!Paging && !FsRtlCheckLockForReadAccess(&Fcb->Lock, Irp)) {
        Status = STATUS_FILE_LOCK_CONFLICT;
    } else if ((ULONGLONG)Offset.QuadPart >= FileSize) {
        Status = STATUS_END_OF_FILE;
    } else {
        if ((ULONGLONG)Offset.QuadPart + Length > FileSize) {
            Length = (ULONG)(FileSize - (ULONGLONG)Offset.QuadPart);
        }

        if (!Paging && !NoCache) {

            try {
                ExfStartCaching(Fcb, FileObject);
                if (IrpSp->MinorFunction & IRP_MN_MDL) {
                    CcMdlRead(FileObject, &Offset, Length, &Irp->MdlAddress, &Irp->IoStatus);
                } else {
                    PVOID Buffer = ExfBuffer(Irp);

                    if (Buffer == NULL) {
                        Irp->IoStatus.Status = STATUS_INSUFFICIENT_RESOURCES;
                    } else {
                        CcCopyRead(FileObject, &Offset, Length, TRUE, Buffer, &Irp->IoStatus);
                    }
                }
                Status = Irp->IoStatus.Status;
            } except (EXCEPTION_EXECUTE_HANDLER) {
                Status = GetExceptionCode();
                Irp->IoStatus.Information = 0;
            }

        } else {

            ULONG Rounded = (Length + Vcb->SectorSize - 1) & ~(Vcb->SectorSize - 1);
            ULONGLONG Valid;
            PUCHAR System;

            if (!Paging && Fcb->Sections.DataSectionObject != NULL) {
                IO_STATUS_BLOCK Iosb;

                CcFlushCache(&Fcb->Sections, &Offset, Length, &Iosb);
            }
            Status = ExfLockBuffer(Irp, Rounded, IoWriteAccess);
            System = NT_SUCCESS(Status) ? MmGetSystemAddressForMdlSafe(Irp->MdlAddress, NormalPagePriority) : NULL;
            if (NT_SUCCESS(Status) && System == NULL) {
                Status = STATUS_INSUFFICIENT_RESOURCES;
            }
            if (NT_SUCCESS(Status)) {
                Valid = ExfValidOnDisk(Fcb);
                if ((ULONGLONG)Offset.QuadPart >= Valid) {
                    RtlZeroMemory(System, Rounded);
                } else {
                    ULONGLONG OnDisk = Valid - (ULONGLONG)Offset.QuadPart;
                    ULONG DiskLength = Rounded;

                    if (OnDisk < Rounded) {
                        DiskLength = ((ULONG)OnDisk + Vcb->SectorSize - 1) & ~(Vcb->SectorSize - 1);
                    }
                    Status = ExfFileIo(Fcb, Irp->MdlAddress, (ULONGLONG)Offset.QuadPart, DiskLength, FALSE);
                    if (NT_SUCCESS(Status) && OnDisk < Rounded) {
                        RtlZeroMemory(System + (ULONG)OnDisk, Rounded - (ULONG)OnDisk);
                    }
                }
            }
            if (NT_SUCCESS(Status)) {
                Irp->IoStatus.Information = Length;
            }
        }
    }

    if (NT_SUCCESS(Status) && !Paging && (FileObject->Flags & FO_SYNCHRONOUS_IO)) {
        FileObject->CurrentByteOffset.QuadPart = Offset.QuadPart + Irp->IoStatus.Information;
    }
    ExReleaseResourceLite(Resource);
    return Status;
}

/* Data to the disk: Length bytes that count, Rounded bytes that are written. */
static NTSTATUS
ExfWriteDisk(PEXF_FCB Fcb, PMDL Mdl, ULONGLONG Offset, ULONG Length, ULONG Rounded)
{
    ULONGLONG End = Offset + Length;
    ULONGLONG Valid = ExfValidOnDisk(Fcb);
    BOOLEAN Held = FALSE;
    NTSTATUS Status = STATUS_SUCCESS;

    if (End > Valid) {
        ExAcquireResourceExclusiveLite(&Fcb->Valid, TRUE);
        Held = TRUE;
        Valid = ExfValidOnDisk(Fcb);
        if (Offset > Valid) {
            Status = ExfZeroOnDisk(Fcb, Valid, Offset);
        }
    }
    if (NT_SUCCESS(Status)) {
        Status = ExfFileIo(Fcb, Mdl, Offset, Rounded, TRUE);
    }
    if (Held) {
        if (NT_SUCCESS(Status)) {
            ExAcquireFastMutex(&Fcb->HeaderMutex);
            if (End > Fcb->ValidOnDisk) {
                Fcb->ValidOnDisk = End;
            }
            if (End > (ULONGLONG)Fcb->Header.ValidDataLength.QuadPart) {
                Fcb->Header.ValidDataLength.QuadPart = (LONGLONG)End;
            }
            ExReleaseFastMutex(&Fcb->HeaderMutex);
            InterlockedExchange(&Fcb->ValidMoved, 1);
        }
        ExReleaseResourceLite(&Fcb->Valid);
    }
    return Status;
}

NTSTATUS
ExfWrite(PEXF_VCB Vcb, PIRP Irp)
{
    PIO_STACK_LOCATION IrpSp = IoGetCurrentIrpStackLocation(Irp);
    PFILE_OBJECT FileObject = IrpSp->FileObject;
    PEXF_FCB Fcb = (PEXF_FCB)FileObject->FsContext;
    ULONG Length = IrpSp->Parameters.Write.Length;
    LARGE_INTEGER Offset = IrpSp->Parameters.Write.ByteOffset;
    BOOLEAN Paging = (BOOLEAN)((Irp->Flags & IRP_PAGING_IO) != 0);
    BOOLEAN NoCache = (BOOLEAN)((Irp->Flags & IRP_NOCACHE) != 0);
    BOOLEAN Extended = FALSE;
    ULONGLONG FileSize;
    ULONGLONG End;
    NTSTATUS Status = STATUS_SUCCESS;

    Irp->IoStatus.Information = 0;

    if (IrpSp->MinorFunction & IRP_MN_COMPLETE) {
        CcMdlWriteComplete(FileObject, &Offset, Irp->MdlAddress);
        Irp->MdlAddress = NULL;
        return STATUS_SUCCESS;
    }
    if (Fcb->Flags & FCB_VOLUME) {
        return ExfVolumeIo(Vcb, Irp, TRUE);
    }
    if (IsDir(Fcb)) {
        return STATUS_INVALID_DEVICE_REQUEST;
    }
    if (Length == 0) {
        return STATUS_SUCCESS;
    }
    if (Vcb->Flags & VCB_READONLY) {
        return STATUS_MEDIA_WRITE_PROTECTED;
    }

    if (Paging) {
        ULONG Whole = Length;

        if (Irp->MdlAddress == NULL) {
            return STATUS_INVALID_PARAMETER;
        }
        ExAcquireResourceSharedLite(&Fcb->Paging, TRUE);
        FileSize = (ULONGLONG)Fcb->Header.FileSize.QuadPart;
        if ((ULONGLONG)Offset.QuadPart < FileSize && !(Fcb->Flags & FCB_DELETED)) {
            if ((ULONGLONG)Offset.QuadPart + Length > FileSize) {
                Length = (ULONG)(FileSize - (ULONGLONG)Offset.QuadPart);
            }
            Status = ExfWriteDisk(Fcb, Irp->MdlAddress, (ULONGLONG)Offset.QuadPart, Length,
                                  (Length + Vcb->SectorSize - 1) & ~(Vcb->SectorSize - 1));
        }
        if (NT_SUCCESS(Status)) {
            Irp->IoStatus.Information = Whole;
        }
        ExReleaseResourceLite(&Fcb->Paging);
        return Status;
    }

    ExAcquireResourceExclusiveLite(&Fcb->Main, TRUE);

    FileSize = (ULONGLONG)Fcb->Header.FileSize.QuadPart;
    if (Offset.LowPart == FILE_WRITE_TO_END_OF_FILE && Offset.HighPart == -1) {
        Offset.QuadPart = (LONGLONG)FileSize;
    }
    End = (ULONGLONG)Offset.QuadPart + Length;

    if (Offset.QuadPart < 0 || End < (ULONGLONG)Offset.QuadPart) {
        Status = STATUS_INVALID_PARAMETER;
    } else if (NoCache && ((Offset.LowPart & (Vcb->SectorSize - 1)) || (Length & (Vcb->SectorSize - 1)))) {
        Status = STATUS_INVALID_PARAMETER;
    } else if (!FsRtlCheckLockForWriteAccess(&Fcb->Lock, Irp)) {
        Status = STATUS_FILE_LOCK_CONFLICT;
    } else if (Fcb->Flags & FCB_DELETED) {
        Status = STATUS_FILE_DELETED;
    }

    if (NT_SUCCESS(Status) && End > FileSize) {
        Status = ExfSetFileSize(Fcb, FileObject, End);
        Extended = (BOOLEAN)NT_SUCCESS(Status);
    }

    if (NT_SUCCESS(Status)) {
        if (!NoCache) {

            try {
                ExfStartCaching(Fcb, FileObject);
                if (Extended) {
                    CcSetFileSizes(FileObject, (PCC_FILE_SIZES)&Fcb->Header.AllocationSize);
                }
                if (Offset.QuadPart > Fcb->Header.ValidDataLength.QuadPart) {
                    LARGE_INTEGER From = Fcb->Header.ValidDataLength;

                    CcZeroData(FileObject, &From, &Offset, TRUE);
                }
                if (IrpSp->MinorFunction & IRP_MN_MDL) {
                    CcPrepareMdlWrite(FileObject, &Offset, Length, &Irp->MdlAddress, &Irp->IoStatus);
                    Status = Irp->IoStatus.Status;
                } else {
                    PVOID Buffer = ExfBuffer(Irp);

                    if (Buffer == NULL) {
                        Status = STATUS_INSUFFICIENT_RESOURCES;
                    } else {
                        CcCopyWrite(FileObject, &Offset, Length, TRUE, Buffer);
                    }
                }
            } except (EXCEPTION_EXECUTE_HANDLER) {
                Status = GetExceptionCode();
            }

        } else {

            if (Fcb->Sections.DataSectionObject != NULL) {
                IO_STATUS_BLOCK Iosb;

                CcFlushCache(&Fcb->Sections, &Offset, Length, &Iosb);
                CcPurgeCacheSection(&Fcb->Sections, &Offset, Length, FALSE);
            }
            Status = ExfLockBuffer(Irp, Length, IoReadAccess);
            if (NT_SUCCESS(Status)) {
                Status = ExfWriteDisk(Fcb, Irp->MdlAddress, (ULONGLONG)Offset.QuadPart, Length, Length);
            }
        }
    }

    if (NT_SUCCESS(Status)) {
        ExAcquireFastMutex(&Fcb->HeaderMutex);
        if (End > (ULONGLONG)Fcb->Header.ValidDataLength.QuadPart) {
            Fcb->Header.ValidDataLength.QuadPart = (LONGLONG)End;
        }
        ExReleaseFastMutex(&Fcb->HeaderMutex);
        Fcb->Flags |= FCB_DIRTY;
        FileObject->Flags |= FO_FILE_MODIFIED;
        if (Extended) {
            FileObject->Flags |= FO_FILE_SIZE_CHANGED;
        }
        Irp->IoStatus.Information = Length;
        if (FileObject->Flags & FO_SYNCHRONOUS_IO) {
            FileObject->CurrentByteOffset.QuadPart = (LONGLONG)End;
        }
    }

    ExReleaseResourceLite(&Fcb->Main);
    return Status;
}

/* ---------------------------------------------------------------- flush */

/*
 * Everything of the volume that is in memory goes to the disk. Vcb->Lock is held exclusively; a
 * file is kept by a reference while it is flushed, since the flush may close others.
 */
NTSTATUS
ExfFlushVolume(PEXF_VCB Vcb)
{
    PLIST_ENTRY Entry;
    NTSTATUS Status = STATUS_SUCCESS;
    IO_STATUS_BLOCK Iosb;

    if (Vcb->Flags & (VCB_READONLY | VCB_GONE | VCB_DISMOUNTED)) {
        return STATUS_SUCCESS;
    }

    Entry = Vcb->Fcbs.Flink;
    while (Entry != &Vcb->Fcbs) {
        PEXF_FCB Fcb = CONTAINING_RECORD(Entry, EXF_FCB, Link);

        Fcb->References += 1;
        if (!(Fcb->Flags & (FCB_DIR | FCB_VOLUME | FCB_DELETED))) {
            ExAcquireResourceExclusiveLite(&Fcb->Main, TRUE);
            if (Fcb->Sections.DataSectionObject != NULL) {
                CcFlushCache(&Fcb->Sections, NULL, 0, &Iosb);
                if (!NT_SUCCESS(Iosb.Status)) {
                    Status = Iosb.Status;
                }
            }
            if (FcbDirty(Fcb)) {
                ExfUpdateEntry(Fcb);
            }
            ExReleaseResourceLite(&Fcb->Main);
        } else if (FcbDirty(Fcb) && !(Fcb->Flags & FCB_DELETED)) {
            ExfUpdateEntry(Fcb);
        }
        Entry = Entry->Flink;               /* never a directory above Fcb: those come before it */
        ExfDereferenceFcb(Fcb);
    }

    ExAcquireResourceExclusiveLite(&Vcb->Meta, TRUE);
    {
        NTSTATUS Fat = ExfFatFlush(Vcb);

        if (NT_SUCCESS(Status)) {
            Status = Fat;
        }
    }
    ExReleaseResourceLite(&Vcb->Meta);
    ExfDeviceFlush(Vcb);
    return Status;
}

NTSTATUS
ExfFlush(PEXF_VCB Vcb, PIRP Irp)
{
    PIO_STACK_LOCATION IrpSp = IoGetCurrentIrpStackLocation(Irp);
    PFILE_OBJECT FileObject = IrpSp->FileObject;
    PEXF_FCB Fcb = (PEXF_FCB)FileObject->FsContext;
    NTSTATUS Status = STATUS_SUCCESS;
    IO_STATUS_BLOCK Iosb;

    if (Fcb->Flags & (FCB_VOLUME | FCB_ROOT)) {
        ExAcquireResourceExclusiveLite(&Vcb->Lock, TRUE);
        Status = ExfFlushVolume(Vcb);
        ExReleaseResourceLite(&Vcb->Lock);
        return Status;
    }
    if (IsDir(Fcb)) {
        return STATUS_SUCCESS;
    }

    ExAcquireResourceSharedLite(&Vcb->Lock, TRUE);
    ExAcquireResourceExclusiveLite(&Fcb->Main, TRUE);
    if (Fcb->Sections.DataSectionObject != NULL) {
        CcFlushCache(&Fcb->Sections, NULL, 0, &Iosb);
        Status = Iosb.Status;
    }
    if (FcbDirty(Fcb) && !(Fcb->Flags & FCB_DELETED)) {
        if (FileObject->Flags & FO_FILE_MODIFIED) {
            KeQuerySystemTime(&Fcb->Modify);
        }
        ExfUpdateEntry(Fcb);
    }
    ExReleaseResourceLite(&Fcb->Main);
    ExReleaseResourceLite(&Vcb->Lock);

    ExAcquireResourceExclusiveLite(&Vcb->Meta, TRUE);
    ExfFatFlush(Vcb);
    ExReleaseResourceLite(&Vcb->Meta);
    ExfDeviceFlush(Vcb);
    return Status;
}
