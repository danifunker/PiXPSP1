/*
 * mount.c: mounting, verifying, locking and dismounting a volume; removal of its device; shutdown.
 *
 * The volume parameter block. While a volume is mounted its VPB is the device's. When the volume is
 * dismounted with files still open, the device gets another VPB (the spare one made at the mount, or
 * the one the I/O manager makes after a verify that answers "wrong volume"), and the old one is ours:
 * it is marked persistent so that the I/O manager does not free it under us, and it goes when the
 * volume goes (ExfTeardown).
 */

#include "exfat.h"

static VOID
ExfDeleteVcb(PEXF_VCB Vcb)
{
    ULONG i;

    if (Vcb->Link.Flink != NULL) {
        RemoveEntryList(&Vcb->Link);
    }
    if (Vcb->Root != NULL) {
        ExfFreeFcb(Vcb->Root);
    }
    if (Vcb->Volume != NULL) {
        ExfFreeFcb(Vcb->Volume);
    }
    if (Vcb->NotifySync != NULL) {
        FsRtlNotifyUninitializeSync(&Vcb->NotifySync);
    }
    for (i = 0; i < EXF_FAT_BLOCKS; i++) {
        if (Vcb->Fat[i].Data != NULL) {
            ExfFree(Vcb->Fat[i].Data);
        }
    }
    if (Vcb->BitmapBuffer != NULL) {
        ExfFree(Vcb->BitmapBuffer);
    }
    if (Vcb->BitmapRuns != NULL) {
        ExfFree(Vcb->BitmapRuns);
    }
    if (Vcb->Upcase != NULL) {
        ExfFree(Vcb->Upcase);
    }
    if (Vcb->SpareVpb != NULL) {
        ExfFree(Vcb->SpareVpb);
    }
    ExDeleteResourceLite(&Vcb->Lock);
    ExDeleteResourceLite(&Vcb->Meta);
    ObDereferenceObject(Vcb->Target);
    IoDeleteDevice(Vcb->Device);
}

static BOOLEAN
ExfBootValid(PEXF_BOOT Boot, ULONG SectorSize)
{
    static const UCHAR Name[8] = { 'E', 'X', 'F', 'A', 'T', ' ', ' ', ' ' };
    ULONG i;

    if (RtlCompareMemory(Boot->Name, Name, 8) != 8 || Boot->Signature != 0xAA55) {
        return FALSE;
    }
    for (i = 0; i < sizeof(Boot->Zero); i++) {
        if (Boot->Zero[i] != 0) {
            return FALSE;
        }
    }
    if (Boot->SectorShift < 9 || Boot->SectorShift > 12 || (1u << Boot->SectorShift) != SectorSize ||
        Boot->ClusterShift > 25 - Boot->SectorShift || (Boot->Fats != 1 && Boot->Fats != 2) ||
        (Boot->Revision >> 8) != 1) {
        return FALSE;
    }
    if (Boot->ClusterCount == 0 || Boot->ClusterCount > 0xFFFFFFF5 || Boot->FatOffset < 24 ||
        Boot->HeapOffset < Boot->FatOffset + Boot->FatLength ||
        Boot->RootCluster < 2 || Boot->RootCluster >= Boot->ClusterCount + 2 ||
        Boot->HeapOffset < Boot->FatOffset + (ULONGLONG)Boot->FatLength * Boot->Fats ||
        ((ULONGLONG)Boot->FatLength << Boot->SectorShift) < ((ULONGLONG)Boot->ClusterCount + 2) * 4 ||
        (ULONGLONG)Boot->HeapOffset + ((ULONGLONG)Boot->ClusterCount << Boot->ClusterShift) > Boot->VolumeLength) {
        return FALSE;
    }
    return TRUE;
}

/* The bitmap, the up-case table and the label: three entries of the root directory. */
static NTSTATUS
ExfLoadSystemFiles(PEXF_VCB Vcb)
{
    PEXF_FCB Root = Vcb->Root;
    EXF_ENTRY Entry;
    EXF_ENTRY Bitmap;
    EXF_ENTRY Upcase;
    ULONG Size = Root->Clusters << Vcb->ClusterShift;
    ULONG At;
    ULONG i;
    ULONG Cluster;
    NTSTATUS Status = STATUS_SUCCESS;

    RtlZeroMemory(&Bitmap, sizeof(Bitmap));
    RtlZeroMemory(&Upcase, sizeof(Upcase));

    for (At = 0; At + 32 <= Size; At += 32) {
        Status = ExfDirRead(Root, At, 32, &Entry);
        if (!NT_SUCCESS(Status)) {
            return Status;
        }
        if (Entry.Raw[0] == EXF_TYPE_END) {
            break;
        }
        if (Entry.Raw[0] == EXF_TYPE_BITMAP && Bitmap.Raw[0] == 0 &&
            (Entry.Bitmap.Flags & 1) == ((Vcb->BootFlags & 1) && (Vcb->Flags & VCB_READONLY) ? 1 : 0)) {
            Bitmap = Entry;
        } else if (Entry.Raw[0] == EXF_TYPE_UPCASE && Upcase.Raw[0] == 0) {
            Upcase = Entry;
        } else if (Entry.Raw[0] == EXF_TYPE_LABEL && Entry.Label.Count <= 11) {
            Vcb->LabelLength = Entry.Label.Count;
            RtlCopyMemory(Vcb->Label, Entry.Label.Label, Entry.Label.Count * sizeof(WCHAR));
        }
    }

    /* the bitmap */
    if (Bitmap.Raw[0] == 0 || !ValidCluster(Vcb, Bitmap.Bitmap.FirstCluster) ||
        Bitmap.Bitmap.DataLength < ((ULONGLONG)Vcb->ClusterCount + 7) / 8 ||
        Bitmap.Bitmap.DataLength > 0x20000000) {
        return STATUS_DISK_CORRUPT_ERROR;
    }
    Vcb->BitmapFirst = Bitmap.Bitmap.FirstCluster;
    Vcb->BitmapClusters = ClustersOf(Vcb, Bitmap.Bitmap.DataLength);
    Vcb->BitmapRuns = ExfAlloc(PagedPool, Vcb->BitmapClusters * sizeof(ULONG));
    Vcb->BitmapBuffer = ExfAlloc(PagedPool, Vcb->BitmapClusters << Vcb->ClusterShift);
    if (Vcb->BitmapRuns == NULL || Vcb->BitmapBuffer == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }
    Cluster = Vcb->BitmapFirst;
    for (i = 0; i < Vcb->BitmapClusters; i++) {
        if (!ValidCluster(Vcb, Cluster)) {
            return STATUS_DISK_CORRUPT_ERROR;
        }
        Vcb->BitmapRuns[i] = Cluster;
        Status = ExfMetaRead(Vcb, ClusterLbo(Vcb, Cluster), Vcb->ClusterSize,
                             (PUCHAR)Vcb->BitmapBuffer + ((SIZE_T)i << Vcb->ClusterShift));
        if (NT_SUCCESS(Status) && i + 1 < Vcb->BitmapClusters) {
            Status = ExfFatGet(Vcb, Cluster, &Cluster);
        }
        if (!NT_SUCCESS(Status)) {
            return Status;
        }
    }
    RtlInitializeBitMap(&Vcb->Bitmap, Vcb->BitmapBuffer, Vcb->ClusterCount);
    Vcb->FreeClusters = RtlNumberOfClearBits(&Vcb->Bitmap);
    Vcb->Hint = 2;

    /* the up-case table: the characters in order; 0xFFFF and a count stand for that many unchanged */
    Vcb->Upcase = ExfAlloc(PagedPool, 65536 * sizeof(WCHAR));
    if (Vcb->Upcase == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }
    for (i = 0; i < 65536; i++) {
        Vcb->Upcase[i] = (WCHAR)i;
    }
    if (Upcase.Raw[0] != 0 && ValidCluster(Vcb, Upcase.Upcase.FirstCluster) &&
        Upcase.Upcase.DataLength >= 2 && Upcase.Upcase.DataLength <= 65536 * 2 * sizeof(WCHAR)) {
        ULONG Bytes = (ULONG)Upcase.Upcase.DataLength;
        ULONG Clusters = ClustersOf(Vcb, Bytes);
        PWCHAR Table = ExfAlloc(PagedPool, Clusters << Vcb->ClusterShift);
        ULONG In = 0;
        ULONG Out = 0;

        if (Table == NULL) {
            return STATUS_INSUFFICIENT_RESOURCES;
        }
        Cluster = Upcase.Upcase.FirstCluster;
        for (i = 0; i < Clusters && NT_SUCCESS(Status); i++) {
            if (!ValidCluster(Vcb, Cluster)) {
                Status = STATUS_DISK_CORRUPT_ERROR;
                break;
            }
            Status = ExfMetaRead(Vcb, ClusterLbo(Vcb, Cluster), Vcb->ClusterSize,
                                 (PUCHAR)Table + ((SIZE_T)i << Vcb->ClusterShift));
            if (NT_SUCCESS(Status) && i + 1 < Clusters) {
                Status = ExfFatGet(Vcb, Cluster, &Cluster);
            }
        }
        if (NT_SUCCESS(Status)) {
            while (In < Bytes / sizeof(WCHAR) && Out < 65536) {
                if (Table[In] == 0xFFFF && In + 1 < Bytes / sizeof(WCHAR)) {
                    Out += Table[In + 1];
                    In += 2;
                } else {
                    Vcb->Upcase[Out++] = Table[In++];
                }
            }
        }
        ExfFree(Table);
        if (!NT_SUCCESS(Status)) {
            return Status;
        }
    } else {
        for (i = 0; i < 65536; i++) {
            Vcb->Upcase[i] = RtlUpcaseUnicodeChar((WCHAR)i);
        }
    }
    return STATUS_SUCCESS;
}

NTSTATUS
ExfMount(PIRP Irp)
{
    PIO_STACK_LOCATION IrpSp = IoGetCurrentIrpStackLocation(Irp);
    PDEVICE_OBJECT Target = IrpSp->Parameters.MountVolume.DeviceObject;
    PVPB Vpb = IrpSp->Parameters.MountVolume.Vpb;
    PDEVICE_OBJECT Device = NULL;
    PEXF_VCB Vcb = NULL;
    PEXF_BOOT Boot = NULL;
    DISK_GEOMETRY Geometry;
    UNICODE_STRING Name;
    ULONG SectorSize;
    ULONG i;
    NTSTATUS Status;

    if (Target->DeviceType != FILE_DEVICE_DISK && Target->DeviceType != FILE_DEVICE_VIRTUAL_DISK) {
        return STATUS_UNRECOGNIZED_VOLUME;
    }

    ExAcquireResourceExclusiveLite(&ExfData.Lock, TRUE);
    ExfReap();

    Status = ExfDeviceIoctl(Target, IOCTL_DISK_GET_DRIVE_GEOMETRY, NULL, 0, &Geometry, sizeof(Geometry), TRUE);
    if (!NT_SUCCESS(Status)) {
        goto Done;
    }
    SectorSize = Geometry.BytesPerSector;
    if (SectorSize < 512 || SectorSize > 4096 || (SectorSize & (SectorSize - 1))) {
        Status = STATUS_UNRECOGNIZED_VOLUME;
        goto Done;
    }

    Boot = ExfAlloc(NonPagedPool, 4096);
    if (Boot == NULL) {
        Status = STATUS_INSUFFICIENT_RESOURCES;
        goto Done;
    }
    Status = ExfDeviceIo(NULL, Target, IRP_MJ_READ, 0, SectorSize, Boot, NULL, 0, TRUE);
    if (!NT_SUCCESS(Status)) {
        goto Done;
    }
    if (!ExfBootValid(Boot, SectorSize)) {
        Status = STATUS_UNRECOGNIZED_VOLUME;
        goto Done;
    }

    Status = IoCreateDevice(ExfData.Driver, sizeof(EXF_VCB), NULL, FILE_DEVICE_DISK_FILE_SYSTEM, 0, FALSE, &Device);
    if (!NT_SUCCESS(Status)) {
        Device = NULL;
        goto Done;
    }
    Device->StackSize = (CCHAR)(Target->StackSize + 1);
    if (Target->AlignmentRequirement > Device->AlignmentRequirement) {
        Device->AlignmentRequirement = Target->AlignmentRequirement;
    }
    Device->SectorSize = (USHORT)SectorSize;

    Vcb = Device->DeviceExtension;
    RtlZeroMemory(Vcb, sizeof(EXF_VCB));
    Vcb->Signature = EXF_VCB_SIGNATURE;
    Vcb->Device = Device;
    Vcb->Target = Target;
    ObReferenceObject(Target);
    Vcb->Vpb = Vpb;
    Vcb->Flags = VCB_MOUNTING;
    ExInitializeResourceLite(&Vcb->Lock);
    ExInitializeResourceLite(&Vcb->Meta);
    InitializeListHead(&Vcb->Fcbs);
    InitializeListHead(&Vcb->NotifyList);
    FsRtlNotifyInitializeSync(&Vcb->NotifySync);

    Vcb->SectorSize = SectorSize;
    Vcb->SectorShift = Boot->SectorShift;
    Vcb->ClusterShift = Boot->SectorShift + Boot->ClusterShift;
    Vcb->ClusterSize = 1u << Vcb->ClusterShift;
    Vcb->FatStart = (ULONGLONG)Boot->FatOffset << Boot->SectorShift;

    /*
     * A volume with two FATs is a TexFAT volume, of Windows CE: two FATs and two bitmaps, one pair of
     * them the active one (the first flag of the boot sector). It is mounted to be read, by the
     * active pair; keeping both in step is not done here.
     */
    if (Boot->Fats == 2) {
        Vcb->Flags |= VCB_READONLY;
        if (Boot->Flags & 1) {
            Vcb->FatStart += (ULONGLONG)Boot->FatLength << Boot->SectorShift;
        }
    }
    Vcb->FatBytes = (ULONGLONG)Boot->FatLength << Boot->SectorShift;
    Vcb->HeapStart = (ULONGLONG)Boot->HeapOffset << Boot->SectorShift;
    Vcb->ClusterCount = Boot->ClusterCount;
    Vcb->RootCluster = Boot->RootCluster;
    Vcb->Serial = Boot->Serial;
    Vcb->BootFlags = Boot->Flags;
    if (Boot->Flags & EXF_VOLUME_DIRTY) {
        Vcb->Flags |= VCB_DIRTY | VCB_WAS_DIRTY;
    }

    Status = STATUS_INSUFFICIENT_RESOURCES;
    for (i = 0; i < EXF_FAT_BLOCKS; i++) {
        Vcb->Fat[i].Index = (ULONG)-1;
        Vcb->Fat[i].Data = ExfAlloc(PagedPool, EXF_FAT_BLOCK);
        if (Vcb->Fat[i].Data == NULL) {
            goto Done;
        }
    }
    Vcb->SpareVpb = ExfAlloc(NonPagedPool, sizeof(VPB));
    if (Vcb->SpareVpb == NULL) {
        goto Done;
    }
    RtlZeroMemory(Vcb->SpareVpb, sizeof(VPB));

    RtlInitUnicodeString(&Name, L"\\");
    Vcb->Root = ExfCreateFcb(Vcb, NULL, &Name, FCB_DIR | FCB_ROOT);
    RtlInitUnicodeString(&Name, L"");
    Vcb->Volume = ExfCreateFcb(Vcb, NULL, &Name, FCB_VOLUME);
    if (Vcb->Root == NULL || Vcb->Volume == NULL) {
        goto Done;
    }
    Vcb->Root->References = 1;
    Vcb->Volume->References = 1;
    Vcb->Root->Attributes = FILE_ATTRIBUTE_DIRECTORY;
    Vcb->Root->FirstCluster = Vcb->RootCluster;

    ExAcquireResourceExclusiveLite(&Vcb->Meta, TRUE);
    Status = ExfCountChain(Vcb, Vcb->RootCluster, &Vcb->Root->Clusters);
    if (NT_SUCCESS(Status) && ((ULONGLONG)Vcb->Root->Clusters << Vcb->ClusterShift) > EXF_MAX_DIR) {
        Status = STATUS_DISK_CORRUPT_ERROR;
    }
    if (NT_SUCCESS(Status)) {
        Vcb->Root->Header.AllocationSize.QuadPart = (LONGLONG)((ULONGLONG)Vcb->Root->Clusters << Vcb->ClusterShift);
        Vcb->Root->Header.FileSize = Vcb->Root->Header.AllocationSize;
        Vcb->Root->Header.ValidDataLength = Vcb->Root->Header.AllocationSize;
        Status = ExfLoadSystemFiles(Vcb);
    }
    ExReleaseResourceLite(&Vcb->Meta);
    if (!NT_SUCCESS(Status)) {
        if (Status == STATUS_DISK_CORRUPT_ERROR || Status == STATUS_FILE_CORRUPT_ERROR) {
            Status = STATUS_UNRECOGNIZED_VOLUME;
        }
        goto Done;
    }

    if (ExfDeviceIoctl(Target, IOCTL_DISK_IS_WRITABLE, NULL, 0, NULL, 0, TRUE) == STATUS_MEDIA_WRITE_PROTECTED) {
        Vcb->Flags |= VCB_READONLY;
    }

    Vcb->Flags &= ~VCB_MOUNTING;
    Vpb->DeviceObject = Device;
    Vpb->SerialNumber = Vcb->Serial;
    Vpb->VolumeLabelLength = (USHORT)(Vcb->LabelLength * sizeof(WCHAR));
    RtlCopyMemory(Vpb->VolumeLabel, Vcb->Label, Vcb->LabelLength * sizeof(WCHAR));
    Vpb->RealDevice->Flags &= ~DO_VERIFY_VOLUME;
    Device->Flags &= ~DO_DEVICE_INITIALIZING;
    InsertTailList(&ExfData.Vcbs, &Vcb->Link);
    Status = STATUS_SUCCESS;
    Vcb = NULL;

Done:
    if (Vcb != NULL) {
        ExfDeleteVcb(Vcb);
    } else if (!NT_SUCCESS(Status) && Device != NULL) {
        IoDeleteDevice(Device);
    }
    if (Boot != NULL) {
        ExfFree(Boot);
    }
    ExReleaseResourceLite(&ExfData.Lock);
    return Status;
}

/*
 * The device asks whether the volume in it is still this one. Anything but "yes" is answered with
 * STATUS_WRONG_VOLUME, on which the I/O manager gives the device a new VPB and mounts what is there.
 */
NTSTATUS
ExfVerify(PEXF_VCB Vcb, PIRP Irp)
{
    PEXF_BOOT Boot;
    NTSTATUS Status;
    KIRQL Irql;

    UNREFERENCED_PARAMETER(Irp);

    ExAcquireResourceExclusiveLite(&Vcb->Lock, TRUE);

    Status = STATUS_WRONG_VOLUME;
    if (!(Vcb->Flags & (VCB_DISMOUNTED | VCB_GONE))) {
        Boot = ExfAlloc(NonPagedPool, 4096);
        if (Boot != NULL) {
            if (NT_SUCCESS(ExfDeviceIo(Vcb, Vcb->Target, IRP_MJ_READ, 0, Vcb->SectorSize, Boot, NULL, 0, TRUE)) &&
                ExfBootValid(Boot, Vcb->SectorSize) && Boot->Serial == Vcb->Serial &&
                Boot->ClusterCount == Vcb->ClusterCount && Boot->RootCluster == Vcb->RootCluster &&
                ((ULONGLONG)Boot->HeapOffset << Boot->SectorShift) == Vcb->HeapStart &&
                ((ULONGLONG)Boot->FatOffset << Boot->SectorShift) == Vcb->FatStart) {
                Status = STATUS_SUCCESS;
            }
            ExfFree(Boot);
        }
    }

    if (NT_SUCCESS(Status)) {
        Vcb->Vpb->RealDevice->Flags &= ~DO_VERIFY_VOLUME;
    } else {
        Vcb->Flags |= VCB_DISMOUNTED;
        IoAcquireVpbSpinLock(&Irql);
        if (Vcb->Vpb->RealDevice->Vpb == Vcb->Vpb) {
            Vcb->Vpb->Flags |= VPB_PERSISTENT;      /* about to be replaced: ours from here on */
        }
        IoReleaseVpbSpinLock(Irql);
    }

    ExReleaseResourceLite(&Vcb->Lock);
    return Status;
}

/* ---------------------------------------------------------------- dismount */

static VOID
ExfSwapVpb(PEXF_VCB Vcb)
{
    PVPB Old = Vcb->Vpb;
    PVPB New = Vcb->SpareVpb;

    New->Type = IO_TYPE_VPB;
    New->Size = sizeof(VPB);
    New->RealDevice = Old->RealDevice;
    New->Flags = (USHORT)(Old->Flags & VPB_REMOVE_PENDING);
    Old->RealDevice->Vpb = New;
    Old->Flags |= VPB_PERSISTENT;
    Vcb->SpareVpb = NULL;
}

/* The volume is no longer what the device holds for new opens. Vcb->Lock is held exclusively. */
VOID
ExfDismount(PEXF_VCB Vcb)
{
    KIRQL Irql;

    Vcb->Flags |= VCB_DISMOUNTED;
    ExfFatDiscard(Vcb);

    IoAcquireVpbSpinLock(&Irql);
    if (Vcb->Vpb->RealDevice->Vpb == Vcb->Vpb) {
        if (Vcb->Vpb->ReferenceCount == 0) {
            Vcb->Vpb->Flags &= ~VPB_MOUNTED;
            Vcb->Vpb->DeviceObject = NULL;
        } else if (Vcb->SpareVpb != NULL) {
            ExfSwapVpb(Vcb);
        }
    }
    IoReleaseVpbSpinLock(Irql);
}

/*
 * Takes a dismounted volume away when nothing of it is open any more. OwnReferences is 1 when
 * called from the close of the last file, whose reference to the VPB the I/O manager drops only
 * after the close. The list of volumes is locked; the volume is not. TRUE when it is gone.
 */
BOOLEAN
ExfTeardown(PEXF_VCB Vcb, ULONG OwnReferences)
{
    PVPB Vpb = Vcb->Vpb;
    BOOLEAN Go;
    BOOLEAN Detached;
    BOOLEAN FreeVpb = FALSE;
    KIRQL Irql;

    ExAcquireResourceExclusiveLite(&Vcb->Lock, TRUE);

    Go = (BOOLEAN)((Vcb->Flags & VCB_DISMOUNTED) != 0 &&
                   Vcb->Root->References == 1 && Vcb->Volume->References == 1 &&
                   Vcb->Fcbs.Flink->Flink->Flink == &Vcb->Fcbs);

    if (Go) {
        IoAcquireVpbSpinLock(&Irql);
        Detached = (BOOLEAN)(Vpb->RealDevice->Vpb != Vpb);
        if (!Detached) {
            if (Vpb->ReferenceCount == 0) {
                Vpb->Flags &= ~(VPB_MOUNTED | VPB_PERSISTENT);
                Vpb->DeviceObject = NULL;
            } else if (Vpb->ReferenceCount <= OwnReferences && Vcb->SpareVpb != NULL) {
                ExfSwapVpb(Vcb);
                Detached = TRUE;
            } else {
                Go = FALSE;
            }
        }
        if (Go && Detached) {
            if (Vpb->ReferenceCount > OwnReferences) {
                Go = FALSE;
            } else if (Vpb->ReferenceCount == 0) {
                FreeVpb = TRUE;
            } else {
                Vpb->Flags &= ~VPB_PERSISTENT;      /* freed by the I/O manager with the last reference */
            }
        }
        IoReleaseVpbSpinLock(Irql);
    }

    ExReleaseResourceLite(&Vcb->Lock);

    if (!Go) {
        return FALSE;
    }
    if (FreeVpb) {
        ExfFree(Vpb);
    }
    ExfDeleteVcb(Vcb);
    return TRUE;
}

/* The dismounted volumes that were left when their last file closed. The list is locked. */
VOID
ExfReap(VOID)
{
    PLIST_ENTRY Entry = ExfData.Vcbs.Flink;

    while (Entry != &ExfData.Vcbs) {
        PEXF_VCB Vcb = CONTAINING_RECORD(Entry, EXF_VCB, Link);

        Entry = Entry->Flink;
        if (Vcb->Flags & VCB_DISMOUNTED) {
            ExfTeardown(Vcb, 0);
        }
    }
}

/*
 * Lets go of every file that only the cache or a section holds. Vcb->Lock is held exclusively.
 * STATUS_ACCESS_DENIED when something stays (a handle, a mapped image).
 */
NTSTATUS
ExfPurgeVolume(PEXF_VCB Vcb)
{
    PLIST_ENTRY Entry = Vcb->Fcbs.Flink;

    while (Entry != &Vcb->Fcbs) {
        PEXF_FCB Fcb = CONTAINING_RECORD(Entry, EXF_FCB, Link);

        Fcb->References += 1;
        if (!(Fcb->Flags & (FCB_DIR | FCB_VOLUME))) {
            ExAcquireResourceExclusiveLite(&Fcb->Main, TRUE);
            MmFlushImageSection(&Fcb->Sections, MmFlushForWrite);
            CcPurgeCacheSection(&Fcb->Sections, NULL, 0, FALSE);
            ExReleaseResourceLite(&Fcb->Main);
        }
        Entry = Entry->Flink;
        ExfDereferenceFcb(Fcb);
    }

    if (Vcb->Handles != 0 || Vcb->Fcbs.Flink->Flink->Flink != &Vcb->Fcbs) {
        return STATUS_ACCESS_DENIED;
    }
    return STATUS_SUCCESS;
}

/* ---------------------------------------------------------------- requests of the user */

NTSTATUS
ExfUserFsctl(PEXF_VCB Vcb, PIRP Irp)
{
    PIO_STACK_LOCATION IrpSp = IoGetCurrentIrpStackLocation(Irp);
    PFILE_OBJECT FileObject = IrpSp->FileObject;
    PEXF_FCB Fcb = (PEXF_FCB)FileObject->FsContext;
    ULONG Code = IrpSp->Parameters.FileSystemControl.FsControlCode;
    NTSTATUS Status;

    switch (Code) {

    case FSCTL_LOCK_VOLUME:
        if (!(Fcb->Flags & FCB_VOLUME)) {
            return STATUS_INVALID_PARAMETER;
        }
        ExAcquireResourceExclusiveLite(&Vcb->Lock, TRUE);
        if (Vcb->Flags & VCB_LOCKED) {
            Status = STATUS_ACCESS_DENIED;
        } else {
            ExfFlushVolume(Vcb);
            Status = ExfPurgeVolume(Vcb);
            if (NT_SUCCESS(Status) && Fcb->Handles > 1) {
                Status = STATUS_ACCESS_DENIED;
            }
            if (NT_SUCCESS(Status)) {
                Vcb->Flags |= VCB_LOCKED;
                Vcb->LockOwner = FileObject;
            }
        }
        ExReleaseResourceLite(&Vcb->Lock);
        if (NT_SUCCESS(Status)) {
            ExfMarkVolume(Vcb, FALSE);
            FsRtlNotifyVolumeEvent(FileObject, FSRTL_VOLUME_LOCK);
        } else {
            FsRtlNotifyVolumeEvent(FileObject, FSRTL_VOLUME_LOCK_FAILED);
        }
        return Status;

    case FSCTL_UNLOCK_VOLUME:
        if (!(Fcb->Flags & FCB_VOLUME)) {
            return STATUS_INVALID_PARAMETER;
        }
        ExAcquireResourceExclusiveLite(&Vcb->Lock, TRUE);
        if ((Vcb->Flags & VCB_LOCKED) && Vcb->LockOwner == FileObject) {
            Vcb->Flags &= ~VCB_LOCKED;
            Vcb->LockOwner = NULL;
            Status = STATUS_SUCCESS;
        } else {
            Status = STATUS_NOT_LOCKED;
        }
        ExReleaseResourceLite(&Vcb->Lock);
        if (NT_SUCCESS(Status)) {
            FsRtlNotifyVolumeEvent(FileObject, FSRTL_VOLUME_UNLOCK);
        }
        return Status;

    case FSCTL_DISMOUNT_VOLUME:
        if (!(Fcb->Flags & FCB_VOLUME)) {
            return STATUS_INVALID_PARAMETER;
        }
        FsRtlNotifyVolumeEvent(FileObject, FSRTL_VOLUME_DISMOUNT);
        ExAcquireResourceExclusiveLite(&Vcb->Lock, TRUE);
        ExfFlushVolume(Vcb);
        if (ExfPurgeVolume(Vcb) == STATUS_SUCCESS) {
            ExfMarkVolume(Vcb, FALSE);
        }
        ExfDismount(Vcb);
        ExReleaseResourceLite(&Vcb->Lock);
        return STATUS_SUCCESS;

    case FSCTL_IS_VOLUME_MOUNTED:
        return STATUS_SUCCESS;

    case FSCTL_IS_VOLUME_DIRTY:
        if (IrpSp->Parameters.FileSystemControl.OutputBufferLength < sizeof(ULONG) ||
            Irp->AssociatedIrp.SystemBuffer == NULL) {
            return STATUS_INVALID_USER_BUFFER;
        }
        *(PULONG)Irp->AssociatedIrp.SystemBuffer = (Vcb->Flags & VCB_WAS_DIRTY) ? VOLUME_IS_DIRTY : 0;
        Irp->IoStatus.Information = sizeof(ULONG);
        return STATUS_SUCCESS;

    case FSCTL_MARK_VOLUME_DIRTY:
        Status = ExfMarkVolume(Vcb, TRUE);
        if (NT_SUCCESS(Status)) {
            Vcb->Flags |= VCB_WAS_DIRTY;
        }
        return Status;

    default:
        return STATUS_INVALID_DEVICE_REQUEST;
    }
}

/* ---------------------------------------------------------------- the device going away */

static NTSTATUS
ExfForwardDone(PDEVICE_OBJECT DeviceObject, PIRP Irp, PVOID Context)
{
    UNREFERENCED_PARAMETER(DeviceObject);
    UNREFERENCED_PARAMETER(Irp);
    KeSetEvent((PKEVENT)Context, IO_NO_INCREMENT, FALSE);
    return STATUS_MORE_PROCESSING_REQUIRED;
}

static NTSTATUS
ExfForward(PEXF_VCB Vcb, PIRP Irp)
{
    KEVENT Event;
    NTSTATUS Status;

    KeInitializeEvent(&Event, NotificationEvent, FALSE);
    IoCopyCurrentIrpStackLocationToNext(Irp);
    IoSetCompletionRoutine(Irp, ExfForwardDone, &Event, TRUE, TRUE, TRUE);
    Status = IoCallDriver(Vcb->Target, Irp);
    if (Status == STATUS_PENDING) {
        KeWaitForSingleObject(&Event, Executive, KernelMode, FALSE, NULL);
        Status = Irp->IoStatus.Status;
    }
    return Status;
}

NTSTATUS
ExfPnp(PEXF_VCB Vcb, PIRP Irp, PBOOLEAN Completed)
{
    PIO_STACK_LOCATION IrpSp = IoGetCurrentIrpStackLocation(Irp);
    NTSTATUS Status;

    *Completed = FALSE;

    switch (IrpSp->MinorFunction) {

    case IRP_MN_QUERY_REMOVE_DEVICE:
        ExAcquireResourceExclusiveLite(&Vcb->Lock, TRUE);
        Status = STATUS_SUCCESS;
        if (!(Vcb->Flags & (VCB_DISMOUNTED | VCB_GONE))) {
            ExfFlushVolume(Vcb);
            Status = ExfPurgeVolume(Vcb);
            if (NT_SUCCESS(Status) && ((Vcb->Flags & VCB_LOCKED) || Vcb->Volume->Handles != 0)) {
                Status = STATUS_ACCESS_DENIED;
            }
            if (NT_SUCCESS(Status)) {
                ExfMarkVolume(Vcb, FALSE);
                Vcb->Flags |= VCB_LOCKED;       /* nobody's: until the removal or its cancelling */
                Vcb->LockOwner = NULL;
            }
        }
        ExReleaseResourceLite(&Vcb->Lock);
        if (NT_SUCCESS(Status)) {
            Status = ExfForward(Vcb, Irp);
            if (!NT_SUCCESS(Status)) {
                ExAcquireResourceExclusiveLite(&Vcb->Lock, TRUE);
                if (Vcb->LockOwner == NULL) {
                    Vcb->Flags &= ~VCB_LOCKED;
                }
                ExReleaseResourceLite(&Vcb->Lock);
            }
        }
        return Status;

    case IRP_MN_CANCEL_REMOVE_DEVICE:
        ExAcquireResourceExclusiveLite(&Vcb->Lock, TRUE);
        if ((Vcb->Flags & VCB_LOCKED) && Vcb->LockOwner == NULL) {
            Vcb->Flags &= ~VCB_LOCKED;
        }
        ExReleaseResourceLite(&Vcb->Lock);
        break;

    case IRP_MN_SURPRISE_REMOVAL:
        ExAcquireResourceExclusiveLite(&Vcb->Lock, TRUE);
        Vcb->Flags |= VCB_GONE;
        ExfDismount(Vcb);
        ExReleaseResourceLite(&Vcb->Lock);
        break;

    case IRP_MN_REMOVE_DEVICE:
        Status = ExfForward(Vcb, Irp);
        Irp->IoStatus.Status = Status;
        IoCompleteRequest(Irp, IO_NO_INCREMENT);
        *Completed = TRUE;

        ExAcquireResourceExclusiveLite(&ExfData.Lock, TRUE);
        ExAcquireResourceExclusiveLite(&Vcb->Lock, TRUE);
        Vcb->Flags |= VCB_GONE;
        ExfDismount(Vcb);
        ExReleaseResourceLite(&Vcb->Lock);
        ExfTeardown(Vcb, 0);
        ExReleaseResourceLite(&ExfData.Lock);
        return Status;

    default:
        break;
    }

    IoSkipCurrentIrpStackLocation(Irp);
    *Completed = TRUE;
    return IoCallDriver(Vcb->Target, Irp);
}

VOID
ExfShutdown(VOID)
{
    PLIST_ENTRY Entry;

    ExAcquireResourceExclusiveLite(&ExfData.Lock, TRUE);
    for (Entry = ExfData.Vcbs.Flink; Entry != &ExfData.Vcbs; Entry = Entry->Flink) {
        PEXF_VCB Vcb = CONTAINING_RECORD(Entry, EXF_VCB, Link);

        ExAcquireResourceExclusiveLite(&Vcb->Lock, TRUE);
        if (!(Vcb->Flags & (VCB_DISMOUNTED | VCB_GONE))) {
            ExfFlushVolume(Vcb);
            ExfMarkVolume(Vcb, FALSE);
        }
        ExReleaseResourceLite(&Vcb->Lock);
    }
    ExReleaseResourceLite(&ExfData.Lock);
}
