/*
 * disk.c: the device under the volume, the FAT, the allocation bitmap, the clusters of a file.
 */

#include "exfat.h"

/* ---------------------------------------------------------------- the device */

static NTSTATUS
ExfIoDone(PDEVICE_OBJECT DeviceObject, PIRP Irp, PVOID Context)
{
    UNREFERENCED_PARAMETER(DeviceObject);
    UNREFERENCED_PARAMETER(Irp);
    KeSetEvent((PKEVENT)Context, IO_NO_INCREMENT, FALSE);
    return STATUS_MORE_PROCESSING_REQUIRED;
}

/*
 * One read or write of the device, waited for. Buffer is memory of the system (locked here for the
 * time of the transfer), or Mdl with MdlOffset is a part of a buffer that is locked already. Works at
 * APC_LEVEL: the request is ours and is not completed through an APC.
 */
NTSTATUS
ExfDeviceIo(PEXF_VCB Vcb, PDEVICE_OBJECT Target, UCHAR Major, ULONGLONG Offset, ULONG Length,
            PVOID Buffer, PMDL Mdl, ULONG MdlOffset, BOOLEAN Override)
{
    PIRP Irp;
    PMDL Own;
    PIO_STACK_LOCATION Next;
    KEVENT Event;
    NTSTATUS Status;
    BOOLEAN Locked = FALSE;

    UNREFERENCED_PARAMETER(Vcb);

    if (Length == 0) {
        return STATUS_SUCCESS;
    }

    Irp = IoAllocateIrp(Target->StackSize, FALSE);
    if (Irp == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    if (Buffer != NULL) {
        Own = IoAllocateMdl(Buffer, Length, FALSE, FALSE, NULL);
        if (Own == NULL) {
            IoFreeIrp(Irp);
            return STATUS_INSUFFICIENT_RESOURCES;
        }
        try {
            MmProbeAndLockPages(Own, KernelMode, Major == IRP_MJ_READ ? IoWriteAccess : IoReadAccess);
            Locked = TRUE;
        } except (EXCEPTION_EXECUTE_HANDLER) {
            IoFreeMdl(Own);
            IoFreeIrp(Irp);
            return GetExceptionCode();
        }
    } else {
        PUCHAR Va = (PUCHAR)MmGetMdlVirtualAddress(Mdl) + MdlOffset;

        Own = IoAllocateMdl(Va, Length, FALSE, FALSE, NULL);
        if (Own == NULL) {
            IoFreeIrp(Irp);
            return STATUS_INSUFFICIENT_RESOURCES;
        }
        IoBuildPartialMdl(Mdl, Own, Va, Length);
    }

    Irp->MdlAddress = Own;
    Irp->Tail.Overlay.Thread = PsGetCurrentThread();
    Irp->RequestorMode = KernelMode;

    Next = IoGetNextIrpStackLocation(Irp);
    Next->MajorFunction = Major;
    Next->Parameters.Read.Length = Length;
    Next->Parameters.Read.ByteOffset.QuadPart = (LONGLONG)Offset;
    if (Override) {
        Next->Flags |= SL_OVERRIDE_VERIFY_VOLUME;
    }

    KeInitializeEvent(&Event, NotificationEvent, FALSE);
    IoSetCompletionRoutine(Irp, ExfIoDone, &Event, TRUE, TRUE, TRUE);

    Status = IoCallDriver(Target, Irp);
    if (Status == STATUS_PENDING) {
        KeWaitForSingleObject(&Event, Executive, KernelMode, FALSE, NULL);
    }
    Status = Irp->IoStatus.Status;
    if (NT_SUCCESS(Status) && Irp->IoStatus.Information != Length) {
        Status = STATUS_IO_DEVICE_ERROR;
    }

    if (Locked) {
        MmUnlockPages(Own);
    }
    IoFreeMdl(Own);
    IoFreeIrp(Irp);
    return Status;
}

NTSTATUS
ExfDeviceIoctl(PDEVICE_OBJECT Target, ULONG Code, PVOID In, ULONG InLength, PVOID Out, ULONG OutLength,
               BOOLEAN Override)
{
    PIRP Irp;
    KEVENT Event;
    IO_STATUS_BLOCK Iosb;
    NTSTATUS Status;

    KeInitializeEvent(&Event, NotificationEvent, FALSE);
    Irp = IoBuildDeviceIoControlRequest(Code, Target, In, InLength, Out, OutLength, FALSE, &Event, &Iosb);
    if (Irp == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }
    if (Override) {
        IoGetNextIrpStackLocation(Irp)->Flags |= SL_OVERRIDE_VERIFY_VOLUME;
    }
    Status = IoCallDriver(Target, Irp);
    if (Status == STATUS_PENDING) {
        KeWaitForSingleObject(&Event, Executive, KernelMode, FALSE, NULL);
        Status = Iosb.Status;
    }
    return Status;
}

NTSTATUS
ExfMetaRead(PEXF_VCB Vcb, ULONGLONG Offset, ULONG Length, PVOID Buffer)
{
    return ExfDeviceIo(Vcb, Vcb->Target, IRP_MJ_READ, Offset, Length, Buffer, NULL, 0,
                       (BOOLEAN)((Vcb->Flags & VCB_MOUNTING) != 0));
}

NTSTATUS
ExfMetaWrite(PEXF_VCB Vcb, ULONGLONG Offset, ULONG Length, PVOID Buffer)
{
    if (Vcb->Flags & VCB_READONLY) {
        return STATUS_MEDIA_WRITE_PROTECTED;
    }
    return ExfDeviceIo(Vcb, Vcb->Target, IRP_MJ_WRITE, Offset, Length, Buffer, NULL, 0, FALSE);
}

/*
 * The VolumeDirty flag of the boot sector: set before the first change, cleared when nothing is
 * open any more. The checksum of the boot region leaves the flags out, so the sector is written alone.
 */
NTSTATUS
ExfMarkVolume(PEXF_VCB Vcb, BOOLEAN Dirty)
{
    PEXF_BOOT Boot;
    NTSTATUS Status = STATUS_SUCCESS;

    if (Vcb->Flags & VCB_READONLY) {
        return Dirty ? STATUS_MEDIA_WRITE_PROTECTED : STATUS_SUCCESS;
    }
    if (((Vcb->Flags & VCB_DIRTY) != 0) == (Dirty != FALSE) || (!Dirty && (Vcb->Flags & VCB_WAS_DIRTY))) {
        return STATUS_SUCCESS;
    }

    ExAcquireResourceExclusiveLite(&Vcb->Meta, TRUE);
    if (((Vcb->Flags & VCB_DIRTY) != 0) != (Dirty != FALSE)) {
        Boot = ExfAlloc(NonPagedPool, Vcb->SectorSize);
        if (Boot == NULL) {
            Status = STATUS_INSUFFICIENT_RESOURCES;
        } else {
            Status = ExfMetaRead(Vcb, 0, Vcb->SectorSize, Boot);
            if (NT_SUCCESS(Status)) {
                if (Dirty) {
                    Boot->Flags |= EXF_VOLUME_DIRTY;
                    Boot->PercentInUse = 0xFF;
                } else {
                    Boot->Flags &= ~EXF_VOLUME_DIRTY;
                }
                Status = ExfMetaWrite(Vcb, 0, Vcb->SectorSize, Boot);
            }
            if (NT_SUCCESS(Status)) {
                if (Dirty) {
                    Vcb->Flags |= VCB_DIRTY;
                } else {
                    Vcb->Flags &= ~VCB_DIRTY;
                }
            }
            ExfFree(Boot);
        }
    }
    ExReleaseResourceLite(&Vcb->Meta);
    return Status;
}

/* ---------------------------------------------------------------- the FAT */

static NTSTATUS
ExfFatWriteBlock(PEXF_VCB Vcb, EXF_FATBLOCK *Block)
{
    ULONGLONG Offset = (ULONGLONG)Block->Index * EXF_FAT_BLOCK;
    ULONG Length = EXF_FAT_BLOCK;
    NTSTATUS Status;

    if (Offset + Length > Vcb->FatBytes) {
        Length = (ULONG)(Vcb->FatBytes - Offset);
    }
    Status = ExfMetaWrite(Vcb, Vcb->FatStart + Offset, Length, Block->Data);
    if (NT_SUCCESS(Status)) {
        Block->Dirty = FALSE;
    }
    return Status;
}

static NTSTATUS
ExfFatBlock(PEXF_VCB Vcb, ULONG Cluster, EXF_FATBLOCK **Found)
{
    ULONG Index = (ULONG)(((ULONGLONG)Cluster * 4) / EXF_FAT_BLOCK);
    ULONGLONG Offset = (ULONGLONG)Index * EXF_FAT_BLOCK;
    ULONG Length = EXF_FAT_BLOCK;
    EXF_FATBLOCK *Block = NULL;
    ULONG i;
    NTSTATUS Status;

    if (Offset >= Vcb->FatBytes) {
        return STATUS_FILE_CORRUPT_ERROR;
    }

    for (i = 0; i < EXF_FAT_BLOCKS; i++) {
        if (Vcb->Fat[i].Index == Index) {
            Vcb->Fat[i].Stamp = ++Vcb->FatStamp;
            *Found = &Vcb->Fat[i];
            return STATUS_SUCCESS;
        }
        if (Block == NULL || Vcb->Fat[i].Index == (ULONG)-1 ||
            (Block->Index != (ULONG)-1 && Vcb->Fat[i].Stamp < Block->Stamp)) {
            Block = &Vcb->Fat[i];
        }
    }

    if (Block->Index != (ULONG)-1 && Block->Dirty) {
        Status = ExfFatWriteBlock(Vcb, Block);
        if (!NT_SUCCESS(Status)) {
            return Status;
        }
    }

    Block->Index = (ULONG)-1;
    if (Offset + Length > Vcb->FatBytes) {
        Length = (ULONG)(Vcb->FatBytes - Offset);
        RtlZeroMemory(Block->Data, EXF_FAT_BLOCK);
    }
    Status = ExfMetaRead(Vcb, Vcb->FatStart + Offset, Length, Block->Data);
    if (!NT_SUCCESS(Status)) {
        return Status;
    }
    Block->Index = Index;
    Block->Dirty = FALSE;
    Block->Stamp = ++Vcb->FatStamp;
    *Found = Block;
    return STATUS_SUCCESS;
}

/* The three of the FAT are called with Vcb->Meta held. */

NTSTATUS
ExfFatGet(PEXF_VCB Vcb, ULONG Cluster, PULONG Next)
{
    EXF_FATBLOCK *Block;
    NTSTATUS Status;

    if (!ValidCluster(Vcb, Cluster)) {
        return STATUS_FILE_CORRUPT_ERROR;
    }
    Status = ExfFatBlock(Vcb, Cluster, &Block);
    if (NT_SUCCESS(Status)) {
        *Next = *(ULONG UNALIGNED *)(Block->Data + (((ULONGLONG)Cluster * 4) % EXF_FAT_BLOCK));
    }
    return Status;
}

NTSTATUS
ExfFatSet(PEXF_VCB Vcb, ULONG Cluster, ULONG Next)
{
    EXF_FATBLOCK *Block;
    NTSTATUS Status;

    if (!ValidCluster(Vcb, Cluster)) {
        return STATUS_FILE_CORRUPT_ERROR;
    }
    Status = ExfFatBlock(Vcb, Cluster, &Block);
    if (NT_SUCCESS(Status)) {
        *(ULONG UNALIGNED *)(Block->Data + (((ULONGLONG)Cluster * 4) % EXF_FAT_BLOCK)) = Next;
        Block->Dirty = TRUE;
    }
    return Status;
}

NTSTATUS
ExfFatFlush(PEXF_VCB Vcb)
{
    NTSTATUS Status = STATUS_SUCCESS;
    NTSTATUS One;
    ULONG i;

    for (i = 0; i < EXF_FAT_BLOCKS; i++) {
        if (Vcb->Fat[i].Index != (ULONG)-1 && Vcb->Fat[i].Dirty) {
            One = ExfFatWriteBlock(Vcb, &Vcb->Fat[i]);
            if (!NT_SUCCESS(One)) {
                Status = One;
            }
        }
    }
    return Status;
}

VOID
ExfFatDiscard(PEXF_VCB Vcb)
{
    ULONG i;

    for (i = 0; i < EXF_FAT_BLOCKS; i++) {
        Vcb->Fat[i].Index = (ULONG)-1;
        Vcb->Fat[i].Dirty = FALSE;
    }
}

NTSTATUS
ExfCountChain(PEXF_VCB Vcb, ULONG First, PULONG Count)
{
    ULONG Cluster = First;
    ULONG n = 0;
    NTSTATUS Status;

    while (ValidCluster(Vcb, Cluster)) {
        if (++n > Vcb->ClusterCount) {
            return STATUS_FILE_CORRUPT_ERROR;
        }
        Status = ExfFatGet(Vcb, Cluster, &Cluster);
        if (!NT_SUCCESS(Status)) {
            return Status;
        }
    }
    if (Cluster != EXF_EOC && n != 0) {
        return STATUS_FILE_CORRUPT_ERROR;
    }
    *Count = n;
    return STATUS_SUCCESS;
}

/* ---------------------------------------------------------------- the bitmap */

/* Writes the sectors of the bitmap that hold the bits First to Last. */
static NTSTATUS
ExfBitmapWrite(PEXF_VCB Vcb, ULONG First, ULONG Last)
{
    ULONG Byte = (First / 8) & ~(Vcb->SectorSize - 1);
    ULONG End = ((Last / 8) | (Vcb->SectorSize - 1)) + 1;
    NTSTATUS Status = STATUS_SUCCESS;

    while (Byte < End && NT_SUCCESS(Status)) {
        ULONG Index = Byte >> Vcb->ClusterShift;
        ULONG In = Byte & (Vcb->ClusterSize - 1);
        ULONG Length = Vcb->ClusterSize - In;

        if (Length > End - Byte) {
            Length = End - Byte;
        }
        if (Index >= Vcb->BitmapClusters) {
            return STATUS_FILE_CORRUPT_ERROR;
        }
        Status = ExfMetaWrite(Vcb, ClusterLbo(Vcb, Vcb->BitmapRuns[Index]) + In, Length,
                              (PUCHAR)Vcb->BitmapBuffer + Byte);
        Byte += Length;
    }
    return Status;
}

/*
 * Frees Count clusters from First on: those that follow First when NoChain, those of the chain
 * otherwise (the entries of the FAT are left as they are: the format gives those of free clusters
 * no meaning). Vcb->Meta is held.
 */
NTSTATUS
ExfFreeChain(PEXF_VCB Vcb, ULONG First, ULONG Count, BOOLEAN NoChain)
{
    ULONG Cluster = First;
    ULONG Low = (ULONG)-1;
    ULONG High = 0;
    NTSTATUS Status = STATUS_SUCCESS;

    while (Count != 0 && ValidCluster(Vcb, Cluster)) {
        ULONG Bit = Cluster - 2;
        ULONG Next;

        if (NoChain) {
            Next = Cluster + 1;
        } else {
            Status = ExfFatGet(Vcb, Cluster, &Next);
            if (!NT_SUCCESS(Status)) {
                break;
            }
        }
        if (RtlCheckBit(&Vcb->Bitmap, Bit)) {
            RtlClearBits(&Vcb->Bitmap, Bit, 1);
            Vcb->FreeClusters += 1;
        }
        if (Bit < Low) {
            Low = Bit;
        }
        if (Bit > High) {
            High = Bit;
        }
        Cluster = Next;
        Count -= 1;
    }

    if (Low != (ULONG)-1) {
        NTSTATUS Written = ExfBitmapWrite(Vcb, Low, High);

        if (NT_SUCCESS(Status)) {
            Status = Written;
        }
        if (Low + 2 < Vcb->Hint) {
            Vcb->Hint = Low + 2;
        }
    }
    return Status;
}

/* ---------------------------------------------------------------- the clusters of a file */

/*
 * The cluster that holds cluster Index of the file, and how many follow it on the disk. A file with
 * a chain has it walked as far as asked and a little further, and kept.
 */
NTSTATUS
ExfMapCluster(PEXF_FCB Fcb, ULONG Index, PULONG Cluster, PULONG Run)
{
    PEXF_VCB Vcb = Fcb->Vcb;
    NTSTATUS Status = STATUS_SUCCESS;
    LONGLONG Lbn;
    LONGLONG Length;
    ULONG Target;

    if (Index >= Fcb->Clusters) {
        return STATUS_END_OF_FILE;
    }

    ExAcquireResourceExclusiveLite(&Vcb->Meta, TRUE);

    if (Fcb->Flags & FCB_NOCHAIN) {
        *Cluster = Fcb->FirstCluster + Index;
        *Run = Fcb->Clusters - Index;
        if (!ValidCluster(Vcb, *Cluster) || !ValidCluster(Vcb, Fcb->FirstCluster + Fcb->Clusters - 1)) {
            Status = STATUS_FILE_CORRUPT_ERROR;
        }
        ExReleaseResourceLite(&Vcb->Meta);
        return Status;
    }

    if (Index >= Fcb->Mapped) {
        Target = Index + 1024;
        if (Target > Fcb->Clusters || Target < Index) {
            Target = Fcb->Clusters;
        }
        try {
            if (Fcb->Mapped == 0) {
                if (!ValidCluster(Vcb, Fcb->FirstCluster)) {
                    Status = STATUS_FILE_CORRUPT_ERROR;
                } else {
                    FsRtlAddLargeMcbEntry(&Fcb->Mcb, 0, Fcb->FirstCluster, 1);
                    Fcb->Mapped = 1;
                    Fcb->MappedLast = Fcb->FirstCluster;
                }
            }
            while (NT_SUCCESS(Status) && Fcb->Mapped < Target) {
                ULONG Next;

                Status = ExfFatGet(Vcb, Fcb->MappedLast, &Next);
                if (NT_SUCCESS(Status) && !ValidCluster(Vcb, Next)) {
                    Status = STATUS_FILE_CORRUPT_ERROR;
                }
                if (NT_SUCCESS(Status)) {
                    FsRtlAddLargeMcbEntry(&Fcb->Mcb, Fcb->Mapped, Next, 1);
                    Fcb->Mapped += 1;
                    Fcb->MappedLast = Next;
                }
            }
        } except (EXCEPTION_EXECUTE_HANDLER) {
            Status = GetExceptionCode();
        }
        if (Index < Fcb->Mapped) {
            Status = STATUS_SUCCESS;        /* far enough for this request */
        }
    }

    if (NT_SUCCESS(Status)) {
        if (FsRtlLookupLargeMcbEntry(&Fcb->Mcb, Index, &Lbn, &Length, NULL, NULL, NULL) && Lbn > 0) {
            *Cluster = (ULONG)Lbn;
            *Run = (ULONG)Length;
            if (*Run > Fcb->Mapped - Index) {
                *Run = Fcb->Mapped - Index;
            }
        } else {
            Status = STATUS_FILE_CORRUPT_ERROR;
        }
    }

    ExReleaseResourceLite(&Vcb->Meta);
    return Status;
}

static VOID
ExfForgetMap(PEXF_FCB Fcb)
{
    try {
        FsRtlTruncateLargeMcb(&Fcb->Mcb, 0);
    } except (EXCEPTION_EXECUTE_HANDLER) {
        NOTHING;
    }
    Fcb->Mapped = 0;
    Fcb->MappedLast = 0;
}

static NTSTATUS
ExfZeroClusters(PEXF_VCB Vcb, ULONG Cluster, ULONG Count)
{
    ULONG Chunk = Vcb->ClusterSize < 65536 ? Vcb->ClusterSize : 65536;
    ULONGLONG Offset = ClusterLbo(Vcb, Cluster);
    ULONGLONG Left = (ULONGLONG)Count << Vcb->ClusterShift;
    PVOID Zero;
    NTSTATUS Status = STATUS_SUCCESS;

    Zero = ExfAlloc(NonPagedPool, Chunk);
    if (Zero == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }
    RtlZeroMemory(Zero, Chunk);
    while (Left != 0 && NT_SUCCESS(Status)) {
        Status = ExfMetaWrite(Vcb, Offset, Chunk, Zero);
        Offset += Chunk;
        Left -= Chunk;
    }
    ExfFree(Zero);
    return Status;
}

/*
 * Gives the file Count clusters: frees those past it, or allocates more, after its last cluster
 * where they are free. A file whose clusters follow one another has no chain (NoFatChain); the chain
 * is written when the file stops being so. The caller has the file exclusively and writes the entry.
 */
NTSTATUS
ExfSetClusters(PEXF_FCB Fcb, ULONG Count, BOOLEAN Zero)
{
    PEXF_VCB Vcb = Fcb->Vcb;
    NTSTATUS Status = STATUS_SUCCESS;
    ULONG Tail = 0;
    ULONG Run;
    ULONG i;

    if (Count == Fcb->Clusters) {
        return STATUS_SUCCESS;
    }
    Status = ExfMarkVolume(Vcb, TRUE);
    if (!NT_SUCCESS(Status)) {
        return Status;
    }

    ExAcquireResourceExclusiveLite(&Vcb->Meta, TRUE);

    if (Count < Fcb->Clusters) {

        if (Count == 0) {
            Status = ExfFreeChain(Vcb, Fcb->FirstCluster, Fcb->Clusters, (BOOLEAN)((Fcb->Flags & FCB_NOCHAIN) != 0));
            Fcb->FirstCluster = 0;
            Fcb->Flags &= ~FCB_NOCHAIN;
        } else if (Fcb->Flags & FCB_NOCHAIN) {
            Status = ExfFreeChain(Vcb, Fcb->FirstCluster + Count, Fcb->Clusters - Count, TRUE);
        } else {
            ULONG Next;

            Status = ExfMapCluster(Fcb, Count - 1, &Tail, &Run);
            if (NT_SUCCESS(Status)) {
                Status = ExfFatGet(Vcb, Tail, &Next);
            }
            if (NT_SUCCESS(Status)) {
                Status = ExfFatSet(Vcb, Tail, EXF_EOC);
            }
            if (NT_SUCCESS(Status)) {
                Status = ExfFatFlush(Vcb);
            }
            if (NT_SUCCESS(Status)) {
                Status = ExfFreeChain(Vcb, Next, Fcb->Clusters - Count, FALSE);
            }
        }
        if (NT_SUCCESS(Status)) {
            Fcb->Clusters = Count;
        }
        ExfForgetMap(Fcb);
        ExReleaseResourceLite(&Vcb->Meta);
        return Status;
    }

    if (Count - Fcb->Clusters > Vcb->FreeClusters) {
        ExReleaseResourceLite(&Vcb->Meta);
        return STATUS_DISK_FULL;
    }

    if (Fcb->Clusters != 0) {
        if (Fcb->Flags & FCB_NOCHAIN) {
            Tail = Fcb->FirstCluster + Fcb->Clusters - 1;
        } else {
            Status = ExfMapCluster(Fcb, Fcb->Clusters - 1, &Tail, &Run);
        }
    }

    while (NT_SUCCESS(Status) && Fcb->Clusters < Count) {
        ULONG Want = Count - Fcb->Clusters;
        ULONG Start;
        ULONG Bit;

        if (Tail != 0 && Tail + 1 < Vcb->ClusterCount + 2 && !RtlCheckBit(&Vcb->Bitmap, Tail + 1 - 2)) {
            Bit = Tail + 1 - 2;
        } else {
            ULONG From = ValidCluster(Vcb, Vcb->Hint) ? Vcb->Hint - 2 : 0;

            Bit = (ULONG)-1;
            if (Tail == 0) {
                Bit = RtlFindClearBits(&Vcb->Bitmap, Want, From);
            }
            if (Bit == (ULONG)-1) {
                Bit = RtlFindClearBits(&Vcb->Bitmap, 1, From);
            }
            if (Bit == (ULONG)-1) {
                Status = STATUS_DISK_FULL;
                break;
            }
        }

        for (Run = 1; Run < Want && Bit + Run < Vcb->ClusterCount && !RtlCheckBit(&Vcb->Bitmap, Bit + Run); Run++) {
            NOTHING;
        }
        Start = Bit + 2;

        RtlSetBits(&Vcb->Bitmap, Bit, Run);
        Vcb->FreeClusters -= Run;
        Status = ExfBitmapWrite(Vcb, Bit, Bit + Run - 1);
        if (!NT_SUCCESS(Status)) {
            break;
        }
        if (Zero) {
            Status = ExfZeroClusters(Vcb, Start, Run);
            if (!NT_SUCCESS(Status)) {
                break;
            }
        }

        if (Tail == 0) {
            Fcb->FirstCluster = Start;
            Fcb->Flags |= FCB_NOCHAIN;
        } else {
            if ((Fcb->Flags & FCB_NOCHAIN) && Start != Tail + 1) {
                /* no longer in one piece: the clusters so far get their chain */
                for (i = Fcb->FirstCluster; i < Tail && NT_SUCCESS(Status); i++) {
                    Status = ExfFatSet(Vcb, i, i + 1);
                }
                Fcb->Flags &= ~FCB_NOCHAIN;
                ExfForgetMap(Fcb);
            }
            if (NT_SUCCESS(Status) && !(Fcb->Flags & FCB_NOCHAIN)) {
                Status = ExfFatSet(Vcb, Tail, Start);
            }
        }
        if (NT_SUCCESS(Status) && !(Fcb->Flags & FCB_NOCHAIN)) {
            for (i = 0; i + 1 < Run && NT_SUCCESS(Status); i++) {
                Status = ExfFatSet(Vcb, Start + i, Start + i + 1);
            }
            if (NT_SUCCESS(Status)) {
                Status = ExfFatSet(Vcb, Start + Run - 1, EXF_EOC);
            }
        }
        if (!NT_SUCCESS(Status)) {
            break;
        }

        Tail = Start + Run - 1;
        Fcb->Clusters += Run;
        Vcb->Hint = Tail + 1;
    }

    {
        NTSTATUS Flushed = ExfFatFlush(Vcb);

        if (NT_SUCCESS(Status)) {
            Status = Flushed;
        }
    }

    ExReleaseResourceLite(&Vcb->Meta);
    return Status;
}

/* ---------------------------------------------------------------- the data of a file */

/*
 * Reads or writes a part of a file that lies within its clusters, by the pieces they make on the
 * disk. Offset and Length are whole sectors; Mdl describes the buffer from its start.
 */
NTSTATUS
ExfFileIo(PEXF_FCB Fcb, PMDL Mdl, ULONGLONG Offset, ULONG Length, BOOLEAN Write)
{
    PEXF_VCB Vcb = Fcb->Vcb;
    ULONG Done = 0;
    NTSTATUS Status = STATUS_SUCCESS;

    if (Write && (Vcb->Flags & VCB_READONLY)) {
        return STATUS_MEDIA_WRITE_PROTECTED;
    }

    while (Done < Length && NT_SUCCESS(Status)) {
        ULONG Index = (ULONG)(Offset >> Vcb->ClusterShift);
        ULONG In = (ULONG)(Offset & (Vcb->ClusterSize - 1));
        ULONG Cluster;
        ULONG Run;
        ULONGLONG Bytes;

        Status = ExfMapCluster(Fcb, Index, &Cluster, &Run);
        if (!NT_SUCCESS(Status)) {
            break;
        }
        Bytes = ((ULONGLONG)Run << Vcb->ClusterShift) - In;
        if (Bytes > Length - Done) {
            Bytes = Length - Done;
        }
        Status = ExfDeviceIo(Vcb, Vcb->Target, (UCHAR)(Write ? IRP_MJ_WRITE : IRP_MJ_READ),
                             ClusterLbo(Vcb, Cluster) + In, (ULONG)Bytes, NULL, Mdl, Done, FALSE);
        Done += (ULONG)Bytes;
        Offset += Bytes;
    }
    return Status;
}

/*
 * Zeroes the file on the disk from From (anywhere in a sector) to To (the start of a sector): what
 * lies between the valid data and a write that begins past it.
 */
NTSTATUS
ExfZeroOnDisk(PEXF_FCB Fcb, ULONGLONG From, ULONGLONG To)
{
    PEXF_VCB Vcb = Fcb->Vcb;
    ULONG Chunk = 65536;
    PUCHAR Buffer;
    NTSTATUS Status = STATUS_SUCCESS;
    ULONG Cluster;
    ULONG Run;

    if (From >= To) {
        return STATUS_SUCCESS;
    }
    Buffer = ExfAlloc(NonPagedPool, Chunk);
    if (Buffer == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    if (From & (Vcb->SectorSize - 1)) {
        ULONGLONG Sector = From & ~(ULONGLONG)(Vcb->SectorSize - 1);
        ULONG In = (ULONG)(From - Sector);

        Status = ExfMapCluster(Fcb, (ULONG)(Sector >> Vcb->ClusterShift), &Cluster, &Run);
        if (NT_SUCCESS(Status)) {
            ULONGLONG Lbo = ClusterLbo(Vcb, Cluster) + (Sector & (Vcb->ClusterSize - 1));

            Status = ExfMetaRead(Vcb, Lbo, Vcb->SectorSize, Buffer);
            if (NT_SUCCESS(Status)) {
                RtlZeroMemory(Buffer + In, Vcb->SectorSize - In);
                Status = ExfMetaWrite(Vcb, Lbo, Vcb->SectorSize, Buffer);
            }
        }
        From = Sector + Vcb->SectorSize;
    }

    RtlZeroMemory(Buffer, Chunk);
    while (NT_SUCCESS(Status) && From < To) {
        ULONG In = (ULONG)(From & (Vcb->ClusterSize - 1));
        ULONGLONG Bytes;

        Status = ExfMapCluster(Fcb, (ULONG)(From >> Vcb->ClusterShift), &Cluster, &Run);
        if (!NT_SUCCESS(Status)) {
            break;
        }
        Bytes = ((ULONGLONG)Run << Vcb->ClusterShift) - In;
        if (Bytes > To - From) {
            Bytes = To - From;
        }
        if (Bytes > Chunk) {
            Bytes = Chunk;
        }
        Status = ExfMetaWrite(Vcb, ClusterLbo(Vcb, Cluster) + In, (ULONG)Bytes, Buffer);
        From += Bytes;
    }

    ExfFree(Buffer);
    return Status;
}
