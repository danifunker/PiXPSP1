/*
 * fcb.c: what the driver holds of an open file or directory.
 */

#include "exfat.h"

/* Name is the whole path of the file from the root. The parent gains a reference. */
PEXF_FCB
ExfCreateFcb(PEXF_VCB Vcb, PEXF_FCB Parent, PCUNICODE_STRING Name, ULONG Flags)
{
    PEXF_FCB Fcb;

    Fcb = ExfAlloc(NonPagedPool, sizeof(EXF_FCB));
    if (Fcb == NULL) {
        return NULL;
    }
    RtlZeroMemory(Fcb, sizeof(EXF_FCB));

    Fcb->Name.Buffer = ExfAlloc(PagedPool, Name->Length + sizeof(WCHAR));
    if (Fcb->Name.Buffer == NULL) {
        ExfFree(Fcb);
        return NULL;
    }
    RtlCopyMemory(Fcb->Name.Buffer, Name->Buffer, Name->Length);
    Fcb->Name.Length = Name->Length;
    Fcb->Name.MaximumLength = Name->Length + sizeof(WCHAR);
    Fcb->Name.Buffer[Name->Length / sizeof(WCHAR)] = 0;

    try {
        FsRtlInitializeLargeMcb(&Fcb->Mcb, PagedPool);
    } except (EXCEPTION_EXECUTE_HANDLER) {
        ExfFree(Fcb->Name.Buffer);
        ExfFree(Fcb);
        return NULL;
    }

    Fcb->Header.NodeTypeCode = 0x0702;
    Fcb->Header.NodeByteSize = sizeof(EXF_FCB);
    Fcb->Header.IsFastIoPossible = FastIoIsQuestionable;
    Fcb->Header.Resource = &Fcb->Main;
    Fcb->Header.PagingIoResource = &Fcb->Paging;
    ExInitializeFastMutex(&Fcb->HeaderMutex);
    FsRtlSetupAdvancedHeader(&Fcb->Header, &Fcb->HeaderMutex);
    ExInitializeResourceLite(&Fcb->Main);
    ExInitializeResourceLite(&Fcb->Paging);
    ExInitializeResourceLite(&Fcb->Valid);
    FsRtlInitializeFileLock(&Fcb->Lock, NULL, NULL);

    Fcb->Vcb = Vcb;
    Fcb->Flags = Flags;
    Fcb->Parent = Parent;
    if (Parent != NULL) {
        Parent->References += 1;
    }
    InsertTailList(&Vcb->Fcbs, &Fcb->Link);
    return Fcb;
}

VOID
ExfFreeFcb(PEXF_FCB Fcb)
{
    RemoveEntryList(&Fcb->Link);
    FsRtlTeardownPerStreamContexts(&Fcb->Header);
    FsRtlUninitializeFileLock(&Fcb->Lock);
    FsRtlUninitializeLargeMcb(&Fcb->Mcb);
    ExDeleteResourceLite(&Fcb->Main);
    ExDeleteResourceLite(&Fcb->Paging);
    ExDeleteResourceLite(&Fcb->Valid);
    ExfDropDirCache(Fcb);
    ExfFree(Fcb->Name.Buffer);
    ExfFree(Fcb);
}

/* An open file by where its entries are. Vcb->Lock is held. */
PEXF_FCB
ExfFindFcb(PEXF_VCB Vcb, PEXF_FCB Parent, ULONG DirOffset)
{
    PLIST_ENTRY Entry;

    for (Entry = Vcb->Fcbs.Flink; Entry != &Vcb->Fcbs; Entry = Entry->Flink) {
        PEXF_FCB Fcb = CONTAINING_RECORD(Entry, EXF_FCB, Link);

        if (Fcb->Parent == Parent && Fcb->DirOffset == DirOffset &&
            !(Fcb->Flags & (FCB_DELETED | FCB_ROOT | FCB_VOLUME))) {
            return Fcb;
        }
    }
    return NULL;
}

VOID
ExfFcbFromSet(PEXF_FCB Fcb, PEXF_ENTRY Set, ULONG Count, ULONG DirOffset)
{
    PEXF_VCB Vcb = Fcb->Vcb;
    ULONGLONG Length = Set[1].Stream.DataLength;
    ULONGLONG Valid = Set[1].Stream.ValidLength;
    UCHAR Ms10 = 0;

    Fcb->DirOffset = DirOffset;
    Fcb->SetCount = Count;
    Fcb->Attributes = Set[0].File.Attributes;
    ExfTimeToNt(Vcb, Set[0].File.Create, Set[0].File.Create10, Set[0].File.CreateTz, &Fcb->Create);
    ExfTimeToNt(Vcb, Set[0].File.Modify, Set[0].File.Modify10, Set[0].File.ModifyTz, &Fcb->Modify);
    ExfTimeToNt(Vcb, Set[0].File.Access, Ms10, Set[0].File.AccessTz, &Fcb->Access);

    Fcb->FirstCluster = Set[1].Stream.FirstCluster;
    Fcb->Flags &= ~FCB_NOCHAIN;
    if (Set[1].Stream.Flags & EXF_STREAM_NOCHAIN) {
        Fcb->Flags |= FCB_NOCHAIN;
    }
    if (Fcb->FirstCluster == 0) {
        Length = 0;
    }
    if (Valid > Length) {
        Valid = Length;
    }
    Fcb->Clusters = ClustersOf(Vcb, Length);
    if (Fcb->Clusters == 0) {
        Fcb->FirstCluster = 0;
        Fcb->Flags &= ~FCB_NOCHAIN;
    }
    Fcb->Header.AllocationSize.QuadPart = (LONGLONG)((ULONGLONG)Fcb->Clusters << Vcb->ClusterShift);
    if (Fcb->Attributes & FILE_ATTRIBUTE_DIRECTORY) {
        Fcb->Flags |= FCB_DIR;
        Fcb->Header.FileSize = Fcb->Header.AllocationSize;
        Fcb->Header.ValidDataLength = Fcb->Header.AllocationSize;
        Fcb->ValidOnDisk = (ULONGLONG)Fcb->Header.AllocationSize.QuadPart;
    } else {
        Fcb->Header.FileSize.QuadPart = (LONGLONG)Length;
        Fcb->Header.ValidDataLength.QuadPart = (LONGLONG)Valid;
        Fcb->ValidOnDisk = Valid;
    }
}

/*
 * Drops a reference; the file that has none left has its entries brought up to date and goes, and
 * its directory loses the reference it held for it. Vcb->Lock is held exclusively.
 */
VOID
ExfDereferenceFcb(PEXF_FCB Fcb)
{
    while (Fcb != NULL) {
        PEXF_FCB Parent = Fcb->Parent;

        Fcb->References -= 1;
        if (Fcb->References > 0 || (Fcb->Flags & (FCB_ROOT | FCB_VOLUME))) {
            return;
        }
        if (FcbDirty(Fcb) && !(Fcb->Flags & FCB_DELETED) &&
            !(Fcb->Vcb->Flags & VCB_DISMOUNTED)) {
            ExfUpdateEntry(Fcb);
        }
        ExfFreeFcb(Fcb);
        Fcb = Parent;
    }
}

BOOLEAN
ExfHasOpenDescendant(PEXF_FCB Dir)
{
    PEXF_VCB Vcb = Dir->Vcb;
    PLIST_ENTRY Entry;

    for (Entry = Vcb->Fcbs.Flink; Entry != &Vcb->Fcbs; Entry = Entry->Flink) {
        PEXF_FCB Fcb = CONTAINING_RECORD(Entry, EXF_FCB, Link);
        PEXF_FCB Up;

        for (Up = Fcb->Parent; Up != NULL; Up = Up->Parent) {
            if (Up == Dir) {
                return TRUE;
            }
        }
    }
    return FALSE;
}

VOID
ExfNotify(PEXF_FCB Fcb, ULONG Filter, ULONG Action)
{
    PEXF_VCB Vcb = Fcb->Vcb;
    USHORT Last = Fcb->Name.Length / sizeof(WCHAR);

    if (Fcb->Flags & (FCB_ROOT | FCB_VOLUME)) {
        return;
    }
    while (Last > 0 && Fcb->Name.Buffer[Last - 1] != L'\\') {
        Last -= 1;
    }
    FsRtlNotifyFullReportChange(Vcb->NotifySync, &Vcb->NotifyList, (PSTRING)&Fcb->Name,
                                (USHORT)(Last * sizeof(WCHAR)), NULL, NULL, Filter, Action, NULL);
}

/* Takes the file out of its directory and frees its clusters. */
NTSTATUS
ExfDeleteOnDisk(PEXF_FCB Fcb)
{
    NTSTATUS Status;

    Status = ExfDirRemove(Fcb->Parent, Fcb->DirOffset, Fcb->SetCount);
    if (!NT_SUCCESS(Status)) {
        return Status;
    }
    Fcb->Flags |= FCB_DELETED;
    Fcb->Flags &= ~FCB_DIRTY;
    ExfDropDirCache(Fcb);
    return ExfSetClusters(Fcb, 0, FALSE);
}

/*
 * Makes the file Size bytes long, with the clusters for it. The caller holds Fcb->Main exclusively
 * and, to shorten a file, has asked the memory manager whether it may.
 */
NTSTATUS
ExfSetFileSize(PEXF_FCB Fcb, PFILE_OBJECT FileObject, ULONGLONG Size)
{
    PEXF_VCB Vcb = Fcb->Vcb;
    ULONGLONG Old = (ULONGLONG)Fcb->Header.FileSize.QuadPart;
    ULONG Clusters;
    NTSTATUS Status = STATUS_SUCCESS;

    if (Size > ((ULONGLONG)Vcb->ClusterCount << Vcb->ClusterShift)) {
        return STATUS_DISK_FULL;
    }
    Clusters = ClustersOf(Vcb, Size);

    if (Clusters > Fcb->Clusters) {
        Status = ExfSetClusters(Fcb, Clusters, FALSE);
        if (!NT_SUCCESS(Status)) {
            ExfSetClusters(Fcb, ClustersOf(Vcb, Old), FALSE);
            return Status;
        }
    }

    ExAcquireResourceExclusiveLite(&Fcb->Paging, TRUE);
    Fcb->Header.FileSize.QuadPart = (LONGLONG)Size;
    if ((ULONGLONG)Fcb->Header.ValidDataLength.QuadPart > Size) {
        Fcb->Header.ValidDataLength.QuadPart = (LONGLONG)Size;
    }
    if (Fcb->ValidOnDisk > Size) {
        Fcb->ValidOnDisk = Size;
    }
    if (Clusters < Fcb->Clusters) {
        Status = ExfSetClusters(Fcb, Clusters, FALSE);
    }
    Fcb->Header.AllocationSize.QuadPart = (LONGLONG)((ULONGLONG)Fcb->Clusters << Vcb->ClusterShift);
    ExReleaseResourceLite(&Fcb->Paging);

    if (FileObject != NULL && FileObject->SectionObjectPointer != NULL &&
        FileObject->SectionObjectPointer->SharedCacheMap != NULL) {
        CcSetFileSizes(FileObject, (PCC_FILE_SIZES)&Fcb->Header.AllocationSize);
    }
    Fcb->Flags |= FCB_DIRTY;
    return Status;
}
