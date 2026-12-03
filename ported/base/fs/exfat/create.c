/*
 * create.c: opening and creating files and directories; cleanup and close.
 */

#include "exfat.h"

static VOID
ExfSetName(PEXF_ENTRY Set, PWCHAR Name, PULONG Chars)
{
    ULONG Length = Set[1].Stream.NameLength;
    ULONG i;

    for (i = 0; i < (Length + 14) / 15; i++) {
        RtlCopyMemory(Name + i * 15, Set[2 + i].Name.Name, 15 * sizeof(WCHAR));
    }
    *Chars = Length;
}

/* The path of a child of Dir, in memory of the caller's to free. */
NTSTATUS
ExfChildPath(PEXF_FCB Dir, PCWSTR Name, ULONG Chars, PUNICODE_STRING Path)
{
    ULONG Length = Dir->Name.Length + sizeof(WCHAR) + Chars * sizeof(WCHAR);

    if (Length > 0xFFF0) {
        return STATUS_OBJECT_NAME_INVALID;
    }
    Path->Buffer = ExfAlloc(PagedPool, Length);
    if (Path->Buffer == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }
    Path->MaximumLength = (USHORT)Length;
    Path->Length = 0;
    if (!(Dir->Flags & FCB_ROOT)) {
        RtlCopyMemory(Path->Buffer, Dir->Name.Buffer, Dir->Name.Length);
        Path->Length = Dir->Name.Length;
    }
    Path->Buffer[Path->Length / sizeof(WCHAR)] = L'\\';
    Path->Length += sizeof(WCHAR);
    RtlCopyMemory(Path->Buffer + Path->Length / sizeof(WCHAR), Name, Chars * sizeof(WCHAR));
    Path->Length = (USHORT)(Path->Length + Chars * sizeof(WCHAR));
    return STATUS_SUCCESS;
}

/*
 * The open file for the entries found at Offset of Dir: the one there is, or a new one. It comes
 * back with a reference of the caller's.
 */
NTSTATUS
ExfOpenChild(PEXF_FCB Dir, PEXF_ENTRY Set, ULONG Count, ULONG Offset, PEXF_FCB *Child)
{
    PEXF_VCB Vcb = Dir->Vcb;
    PEXF_FCB Fcb;
    UNICODE_STRING Path;
    WCHAR Name[EXF_MAX_NAME + 15];
    ULONG Chars;
    NTSTATUS Status;

    Fcb = ExfFindFcb(Vcb, Dir, Offset);
    if (Fcb != NULL) {
        Fcb->References += 1;
        *Child = Fcb;
        return STATUS_SUCCESS;
    }

    if (Set[1].Stream.DataLength != 0 && Set[1].Stream.FirstCluster != 0 &&
        (!ValidCluster(Vcb, Set[1].Stream.FirstCluster) ||
         Set[1].Stream.DataLength > ((ULONGLONG)Vcb->ClusterCount << Vcb->ClusterShift))) {
        return STATUS_FILE_CORRUPT_ERROR;
    }
    if ((Set[0].File.Attributes & FILE_ATTRIBUTE_DIRECTORY) && Set[1].Stream.DataLength > EXF_MAX_DIR) {
        return STATUS_FILE_CORRUPT_ERROR;
    }

    ExfSetName(Set, Name, &Chars);
    Status = ExfChildPath(Dir, Name, Chars, &Path);
    if (!NT_SUCCESS(Status)) {
        return Status;
    }
    Fcb = ExfCreateFcb(Vcb, Dir, &Path, 0);
    ExfFree(Path.Buffer);
    if (Fcb == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }
    ExfFcbFromSet(Fcb, Set, Count, Offset);
    Fcb->References = 1;
    *Child = Fcb;
    return STATUS_SUCCESS;
}

/* A new file or directory in Dir. It comes back with a reference of the caller's. */
static NTSTATUS
ExfCreateChild(PEXF_FCB Dir, PCUNICODE_STRING Name, BOOLEAN Directory, ULONG Attributes, PEXF_FCB *Child)
{
    PEXF_VCB Vcb = Dir->Vcb;
    PEXF_FCB Fcb;
    UNICODE_STRING Path;
    EXF_ENTRY Set[EXF_MAX_SET];
    ULONG Count;
    ULONG Offset;
    NTSTATUS Status;

    if (!ExfNameValid(Name)) {
        return STATUS_OBJECT_NAME_INVALID;
    }
    if (Vcb->Flags & VCB_READONLY) {
        return STATUS_MEDIA_WRITE_PROTECTED;
    }
    Status = ExfMarkVolume(Vcb, TRUE);
    if (!NT_SUCCESS(Status)) {
        return Status;
    }

    Status = ExfChildPath(Dir, Name->Buffer, Name->Length / sizeof(WCHAR), &Path);
    if (!NT_SUCCESS(Status)) {
        return Status;
    }
    Fcb = ExfCreateFcb(Vcb, Dir, &Path, Directory ? FCB_DIR : 0);
    ExfFree(Path.Buffer);
    if (Fcb == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }
    Fcb->References = 1;

    Fcb->Attributes = (USHORT)(Attributes & (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN |
                                              FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_ARCHIVE));
    Fcb->Attributes |= Directory ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_ARCHIVE;
    KeQuerySystemTime(&Fcb->Create);
    Fcb->Modify = Fcb->Create;
    Fcb->Access = Fcb->Create;

    if (Directory) {
        Status = ExfSetClusters(Fcb, 1, TRUE);
        if (NT_SUCCESS(Status)) {
            Fcb->Header.AllocationSize.QuadPart = Vcb->ClusterSize;
            Fcb->Header.FileSize.QuadPart = Vcb->ClusterSize;
            Fcb->Header.ValidDataLength.QuadPart = Vcb->ClusterSize;
            Fcb->ValidOnDisk = Vcb->ClusterSize;
        }
    }
    if (NT_SUCCESS(Status)) {
        ExfBuildSet(Fcb, Name, Set, &Count);
        Status = ExfDirAdd(Dir, Set, Count, &Offset);
    }
    if (!NT_SUCCESS(Status)) {
        ExfSetClusters(Fcb, 0, FALSE);
        Fcb->Flags |= FCB_DELETED;
        ExfDereferenceFcb(Fcb);
        return Status;
    }

    Fcb->DirOffset = Offset;
    Fcb->SetCount = Count;
    *Child = Fcb;
    return STATUS_SUCCESS;
}

NTSTATUS
ExfCreate(PEXF_VCB Vcb, PIRP Irp)
{
    PIO_STACK_LOCATION IrpSp = IoGetCurrentIrpStackLocation(Irp);
    PFILE_OBJECT FileObject = IrpSp->FileObject;
    PFILE_OBJECT Related = FileObject->RelatedFileObject;
    ULONG Options = IrpSp->Parameters.Create.Options & 0x00FFFFFF;
    ULONG Disposition = (IrpSp->Parameters.Create.Options >> 24) & 0xFF;
    ACCESS_MASK Access = IrpSp->Parameters.Create.SecurityContext->DesiredAccess;
    USHORT Share = IrpSp->Parameters.Create.ShareAccess;
    BOOLEAN TargetDirectory = (BOOLEAN)((IrpSp->Flags & SL_OPEN_TARGET_DIRECTORY) != 0);
    BOOLEAN TrailingSlash = FALSE;
    BOOLEAN Created = FALSE;
    BOOLEAN Existed = TRUE;
    UNICODE_STRING Rest;
    UNICODE_STRING Part;
    PEXF_FCB Current;
    PEXF_FCB Fcb = NULL;
    PEXF_CCB Ccb;
    EXF_ENTRY Set[EXF_MAX_SET];
    ULONG Count;
    ULONG Offset;
    ULONG_PTR Information = FILE_OPENED;
    NTSTATUS Status = STATUS_SUCCESS;

    if (Options & FILE_OPEN_BY_FILE_ID) {
        return STATUS_NOT_IMPLEMENTED;
    }
    if (IrpSp->Flags & SL_OPEN_PAGING_FILE) {
        return STATUS_INVALID_PARAMETER;
    }
    if (Irp->AssociatedIrp.SystemBuffer != NULL && IrpSp->Parameters.Create.EaLength != 0) {
        return STATUS_EAS_NOT_SUPPORTED;
    }

    ExAcquireResourceExclusiveLite(&Vcb->Lock, TRUE);

    if (Vcb->Flags & VCB_DISMOUNTED) {
        ExReleaseResourceLite(&Vcb->Lock);
        return STATUS_VOLUME_DISMOUNTED;
    }
    if ((Vcb->Flags & VCB_LOCKED) && Vcb->LockOwner != Related) {
        ExReleaseResourceLite(&Vcb->Lock);
        return STATUS_ACCESS_DENIED;
    }

    Rest = FileObject->FileName;
    Current = Vcb->Root;
    if (Related != NULL) {
        Current = (PEXF_FCB)Related->FsContext;
        if (Current->Flags & FCB_VOLUME) {
            Current = Rest.Length == 0 ? Current : Vcb->Root;
        } else if (!IsDir(Current)) {
            ExReleaseResourceLite(&Vcb->Lock);
            return STATUS_INVALID_PARAMETER;
        }
        if (Rest.Length != 0 && Rest.Buffer[0] == L'\\') {
            ExReleaseResourceLite(&Vcb->Lock);
            return STATUS_OBJECT_NAME_INVALID;
        }
    } else if (Rest.Length == 0) {
        Current = Vcb->Volume;
    }

    /* the volume itself */
    if (Current->Flags & FCB_VOLUME) {
        if ((Options & FILE_DIRECTORY_FILE) || TargetDirectory ||
            (Disposition != FILE_OPEN && Disposition != FILE_OPEN_IF)) {
            Status = STATUS_INVALID_PARAMETER;
        } else if (Current->Handles > 0) {
            Status = IoCheckShareAccess(Access, Share, FileObject, &Current->Share, TRUE);
        } else {
            IoSetShareAccess(Access, Share, FileObject, &Current->Share);
        }
        if (NT_SUCCESS(Status)) {
            Ccb = ExfAlloc(PagedPool, sizeof(EXF_CCB));
            if (Ccb == NULL) {
                IoRemoveShareAccess(FileObject, &Current->Share);
                Status = STATUS_INSUFFICIENT_RESOURCES;
            } else {
                RtlZeroMemory(Ccb, sizeof(EXF_CCB));
                Current->References += 1;
                Current->Handles += 1;
                FileObject->FsContext = Current;
                FileObject->FsContext2 = Ccb;
                FileObject->Vpb = Vcb->Vpb;
                FileObject->Flags |= FO_NO_INTERMEDIATE_BUFFERING;
                Irp->IoStatus.Information = FILE_OPENED;
            }
        }
        ExReleaseResourceLite(&Vcb->Lock);
        return Status;
    }

    while (Rest.Length >= sizeof(WCHAR) && Rest.Buffer[Rest.Length / sizeof(WCHAR) - 1] == L'\\') {
        Rest.Length -= sizeof(WCHAR);
        TrailingSlash = TRUE;
    }

    Current->References += 1;

    /* down the path, to the last part of it */
    for (;;) {
        USHORT i;

        while (Rest.Length >= sizeof(WCHAR) && Rest.Buffer[0] == L'\\') {
            Rest.Buffer += 1;
            Rest.Length -= sizeof(WCHAR);
        }
        if (Rest.Length == 0) {
            Fcb = Current;                  /* the directory the path began at */
            Part.Length = 0;
            Part.Buffer = NULL;
            break;
        }
        for (i = 0; i < Rest.Length / sizeof(WCHAR) && Rest.Buffer[i] != L'\\'; i++) {
            NOTHING;
        }
        Part.Buffer = Rest.Buffer;
        Part.Length = Part.MaximumLength = (USHORT)(i * sizeof(WCHAR));
        Rest.Buffer += i;
        Rest.Length = (USHORT)(Rest.Length - i * sizeof(WCHAR));

        if (!IsDir(Current)) {
            Status = STATUS_OBJECT_PATH_NOT_FOUND;
            break;
        }
        if (Current->Flags & (FCB_DELETED | FCB_DELETE_PENDING)) {
            Status = STATUS_DELETE_PENDING;
            break;
        }
        if (Rest.Length == 0 && TargetDirectory) {
            Status = ExfDirFind(Current, &Part, &Offset, Set, &Count);
            Existed = (BOOLEAN)NT_SUCCESS(Status);
            if (Status == STATUS_OBJECT_NAME_NOT_FOUND || NT_SUCCESS(Status)) {
                Status = STATUS_SUCCESS;
                Fcb = Current;
            }
            break;
        }

        Status = ExfDirFind(Current, &Part, &Offset, Set, &Count);
        if (Status == STATUS_OBJECT_NAME_NOT_FOUND) {
            if (Rest.Length != 0) {
                Status = STATUS_OBJECT_PATH_NOT_FOUND;
            }
            break;                          /* the last part is not there: Fcb stays NULL */
        }
        if (!NT_SUCCESS(Status)) {
            break;
        }
        {
            PEXF_FCB Child;

            Status = ExfOpenChild(Current, Set, Count, Offset, &Child);
            if (!NT_SUCCESS(Status)) {
                break;
            }
            ExfDereferenceFcb(Current);
            Current = Child;
        }
        if (Rest.Length == 0) {
            Fcb = Current;
            break;
        }
    }

    if (Status != STATUS_OBJECT_NAME_NOT_FOUND && !NT_SUCCESS(Status)) {
        ExfDereferenceFcb(Current);
        ExReleaseResourceLite(&Vcb->Lock);
        return Status;
    }

    if (TargetDirectory) {
        if (Fcb == NULL || !IsDir(Fcb)) {
            ExfDereferenceFcb(Current);
            ExReleaseResourceLite(&Vcb->Lock);
            return STATUS_OBJECT_PATH_NOT_FOUND;
        }
        Information = Existed ? FILE_EXISTS : FILE_DOES_NOT_EXIST;
        Options &= ~(FILE_NON_DIRECTORY_FILE | FILE_DELETE_ON_CLOSE);
        Disposition = FILE_OPEN;
    }

    if (Fcb == NULL) {

        /* not there */
        if (Disposition == FILE_OPEN || Disposition == FILE_OVERWRITE) {
            Status = STATUS_OBJECT_NAME_NOT_FOUND;
        } else if (TrailingSlash && !(Options & FILE_DIRECTORY_FILE)) {
            Status = STATUS_OBJECT_NAME_INVALID;
        } else if ((Options & FILE_DIRECTORY_FILE) && (Options & FILE_NON_DIRECTORY_FILE)) {
            Status = STATUS_INVALID_PARAMETER;
        } else {
            Status = ExfCreateChild(Current, &Part, (BOOLEAN)((Options & FILE_DIRECTORY_FILE) != 0),
                                    IrpSp->Parameters.Create.FileAttributes, &Fcb);
        }
        if (!NT_SUCCESS(Status)) {
            ExfDereferenceFcb(Current);
            ExReleaseResourceLite(&Vcb->Lock);
            return Status;
        }
        ExfDereferenceFcb(Current);         /* the child holds its directory */
        Created = TRUE;
        Information = FILE_CREATED;
        IoSetShareAccess(Access, Share, FileObject, &Fcb->Share);

    } else {

        /* there */
        if (Fcb->Flags & (FCB_DELETE_PENDING | FCB_DELETED)) {
            Status = STATUS_DELETE_PENDING;
        } else if (Disposition == FILE_CREATE) {
            Status = STATUS_OBJECT_NAME_COLLISION;
        } else if (IsDir(Fcb)) {
            if (Options & FILE_NON_DIRECTORY_FILE) {
                Status = STATUS_FILE_IS_A_DIRECTORY;
            } else if (Disposition != FILE_OPEN && Disposition != FILE_OPEN_IF) {
                Status = STATUS_OBJECT_NAME_COLLISION;
            } else if ((Options & FILE_DELETE_ON_CLOSE) && (Fcb->Flags & FCB_ROOT)) {
                Status = STATUS_CANNOT_DELETE;
            }
        } else {
            if ((Options & FILE_DIRECTORY_FILE) || TrailingSlash) {
                Status = STATUS_NOT_A_DIRECTORY;
            } else if ((Fcb->Attributes & FILE_ATTRIBUTE_READONLY) &&
                       ((Access & (FILE_WRITE_DATA | FILE_APPEND_DATA)) ||
                        Disposition == FILE_SUPERSEDE || Disposition == FILE_OVERWRITE ||
                        Disposition == FILE_OVERWRITE_IF)) {
                Status = STATUS_ACCESS_DENIED;
            }
        }
        if (NT_SUCCESS(Status) && (Options & FILE_DELETE_ON_CLOSE) &&
            (Fcb->Attributes & FILE_ATTRIBUTE_READONLY)) {
            Status = STATUS_CANNOT_DELETE;
        }
        if (NT_SUCCESS(Status) && (Vcb->Flags & VCB_READONLY) &&
            ((Options & FILE_DELETE_ON_CLOSE) || Disposition == FILE_SUPERSEDE ||
             Disposition == FILE_OVERWRITE || Disposition == FILE_OVERWRITE_IF)) {
            Status = STATUS_MEDIA_WRITE_PROTECTED;
        }

        if (NT_SUCCESS(Status)) {
            if (Fcb->Handles > 0) {
                Status = IoCheckShareAccess(Access, Share, FileObject, &Fcb->Share, TRUE);
            } else {
                IoSetShareAccess(Access, Share, FileObject, &Fcb->Share);
            }
        }

        /* the file is emptied */
        if (NT_SUCCESS(Status) && !IsDir(Fcb) &&
            (Disposition == FILE_SUPERSEDE || Disposition == FILE_OVERWRITE ||
             Disposition == FILE_OVERWRITE_IF)) {
            LARGE_INTEGER Zero;

            Zero.QuadPart = 0;
            ExAcquireResourceExclusiveLite(&Fcb->Main, TRUE);
            if (!MmCanFileBeTruncated(&Fcb->Sections, &Zero)) {
                Status = STATUS_USER_MAPPED_FILE;
            } else {
                FileObject->SectionObjectPointer = &Fcb->Sections;
                Status = ExfSetFileSize(Fcb, FileObject, 0);
                CcPurgeCacheSection(&Fcb->Sections, NULL, 0, FALSE);
            }
            if (NT_SUCCESS(Status)) {
                Fcb->Attributes = (USHORT)((Fcb->Attributes & FILE_ATTRIBUTE_DIRECTORY) |
                    (IrpSp->Parameters.Create.FileAttributes &
                     (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) |
                    FILE_ATTRIBUTE_ARCHIVE);
                KeQuerySystemTime(&Fcb->Modify);
                Fcb->Access = Fcb->Modify;
                if (Disposition == FILE_SUPERSEDE) {
                    Fcb->Create = Fcb->Modify;
                }
                Fcb->Flags |= FCB_DIRTY;
                ExfUpdateEntry(Fcb);
                Information = Disposition == FILE_SUPERSEDE ? FILE_SUPERSEDED : FILE_OVERWRITTEN;
            } else {
                FileObject->SectionObjectPointer = NULL;
                IoRemoveShareAccess(FileObject, &Fcb->Share);
            }
            ExReleaseResourceLite(&Fcb->Main);
        }

        if (!NT_SUCCESS(Status)) {
            ExfDereferenceFcb(Fcb);
            ExReleaseResourceLite(&Vcb->Lock);
            return Status;
        }
    }

    Ccb = ExfAlloc(PagedPool, sizeof(EXF_CCB));
    if (Ccb == NULL) {
        IoRemoveShareAccess(FileObject, &Fcb->Share);
        if (Created) {
            ExfDeleteOnDisk(Fcb);
        }
        FileObject->SectionObjectPointer = NULL;
        ExfDereferenceFcb(Fcb);
        ExReleaseResourceLite(&Vcb->Lock);
        return STATUS_INSUFFICIENT_RESOURCES;
    }
    RtlZeroMemory(Ccb, sizeof(EXF_CCB));
    if (Options & FILE_DELETE_ON_CLOSE) {
        Ccb->Flags |= CCB_DELETE_ON_CLOSE;
    }

    Fcb->Handles += 1;
    InterlockedIncrement(&Vcb->Handles);
    FileObject->FsContext = Fcb;
    FileObject->FsContext2 = Ccb;
    FileObject->Vpb = Vcb->Vpb;
    FileObject->PrivateCacheMap = NULL;
    FileObject->SectionObjectPointer = IsDir(Fcb) ? NULL : &Fcb->Sections;

    if (Created) {
        ExfNotify(Fcb, IsDir(Fcb) ? FILE_NOTIFY_CHANGE_DIR_NAME : FILE_NOTIFY_CHANGE_FILE_NAME,
                  FILE_ACTION_ADDED);
    } else if (Information == FILE_OVERWRITTEN || Information == FILE_SUPERSEDED) {
        ExfNotify(Fcb, FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_ATTRIBUTES,
                  FILE_ACTION_MODIFIED);
    }

    Irp->IoStatus.Information = Information;
    ExReleaseResourceLite(&Vcb->Lock);
    return STATUS_SUCCESS;
}

/* ---------------------------------------------------------------- cleanup and close */

NTSTATUS
ExfCleanup(PEXF_VCB Vcb, PIRP Irp)
{
    PIO_STACK_LOCATION IrpSp = IoGetCurrentIrpStackLocation(Irp);
    PFILE_OBJECT FileObject = IrpSp->FileObject;
    PEXF_FCB Fcb = (PEXF_FCB)FileObject->FsContext;
    PEXF_CCB Ccb = (PEXF_CCB)FileObject->FsContext2;
    LARGE_INTEGER Zero;
    BOOLEAN Alive;

    if (Fcb == NULL) {
        return STATUS_SUCCESS;
    }
    Zero.QuadPart = 0;

    ExAcquireResourceExclusiveLite(&Vcb->Lock, TRUE);
    Alive = (BOOLEAN)((Vcb->Flags & (VCB_DISMOUNTED | VCB_GONE)) == 0);

    if (Fcb->Flags & FCB_VOLUME) {
        if (Vcb->LockOwner == FileObject) {
            Vcb->LockOwner = NULL;
            Vcb->Flags &= ~VCB_LOCKED;
            FsRtlNotifyVolumeEvent(FileObject, FSRTL_VOLUME_UNLOCK);
        }
        Fcb->Handles -= 1;
        IoRemoveShareAccess(FileObject, &Fcb->Share);
        FileObject->Flags |= FO_CLEANUP_COMPLETE;
        ExReleaseResourceLite(&Vcb->Lock);
        return STATUS_SUCCESS;
    }

    ExAcquireResourceExclusiveLite(&Fcb->Main, TRUE);

    if (IsDir(Fcb)) {
        FsRtlNotifyCleanup(Vcb->NotifySync, &Vcb->NotifyList, Ccb);
    } else {
        FsRtlFastUnlockAll(&Fcb->Lock, FileObject, IoGetRequestorProcess(Irp), NULL);
    }

    if (Ccb != NULL && (Ccb->Flags & CCB_DELETE_ON_CLOSE)) {
        Fcb->Flags |= FCB_DELETE_PENDING;
    }

    Fcb->Handles -= 1;
    InterlockedDecrement(&Vcb->Handles);
    IoRemoveShareAccess(FileObject, &Fcb->Share);

    if (Fcb->Handles == 0 && (Fcb->Flags & FCB_DELETE_PENDING) && !(Fcb->Flags & FCB_DELETED) && Alive &&
        (!IsDir(Fcb) || ExfDirIsEmpty(Fcb) == STATUS_SUCCESS)) {

        /* the last handle of a file to delete */
        if (!IsDir(Fcb)) {
            ExAcquireResourceExclusiveLite(&Fcb->Paging, TRUE);
            Fcb->Header.FileSize.QuadPart = 0;
            Fcb->Header.ValidDataLength.QuadPart = 0;
            Fcb->ValidOnDisk = 0;
            ExReleaseResourceLite(&Fcb->Paging);
        }
        ExfNotify(Fcb, IsDir(Fcb) ? FILE_NOTIFY_CHANGE_DIR_NAME : FILE_NOTIFY_CHANGE_FILE_NAME,
                  FILE_ACTION_REMOVED);
        ExfDeleteOnDisk(Fcb);
        if (!IsDir(Fcb)) {
            Fcb->Header.AllocationSize.QuadPart = 0;
            CcUninitializeCacheMap(FileObject, &Zero, NULL);
        }

    } else {

        if (!IsDir(Fcb)) {
            if ((FileObject->Flags & FO_FILE_MODIFIED) && Alive && !(Fcb->Flags & FCB_DELETED)) {
                KeQuerySystemTime(&Fcb->Modify);
                Fcb->Access = Fcb->Modify;
                Fcb->Attributes |= FILE_ATTRIBUTE_ARCHIVE;
                Fcb->Flags |= FCB_DIRTY;
                ExfNotify(Fcb, FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_SIZE |
                               FILE_NOTIFY_CHANGE_ATTRIBUTES, FILE_ACTION_MODIFIED);
            }
            CcUninitializeCacheMap(FileObject, Alive ? NULL : &Zero, NULL);
        }
        if (FcbDirty(Fcb) && Alive && !(Fcb->Flags & FCB_DELETED)) {
            ExfUpdateEntry(Fcb);
        }
    }

    FileObject->Flags |= FO_CLEANUP_COMPLETE;
    ExReleaseResourceLite(&Fcb->Main);
    ExReleaseResourceLite(&Vcb->Lock);
    return STATUS_SUCCESS;
}

NTSTATUS
ExfClose(PEXF_VCB Vcb, PIRP Irp)
{
    PIO_STACK_LOCATION IrpSp = IoGetCurrentIrpStackLocation(Irp);
    PFILE_OBJECT FileObject = IrpSp->FileObject;
    PEXF_FCB Fcb = (PEXF_FCB)FileObject->FsContext;
    PEXF_CCB Ccb = (PEXF_CCB)FileObject->FsContext2;
    BOOLEAN Dismounted;

    if (Fcb == NULL) {
        return STATUS_SUCCESS;
    }

    ExAcquireResourceExclusiveLite(&Vcb->Lock, TRUE);

    if (Ccb != NULL) {
        if (Ccb->Pattern.Buffer != NULL) {
            ExfFree(Ccb->Pattern.Buffer);
        }
        ExfFree(Ccb);
    }
    FileObject->FsContext = NULL;
    FileObject->FsContext2 = NULL;
    ExfDereferenceFcb(Fcb);

    /* nothing open any more: the volume is as it should be on the disk */
    if (Vcb->Fcbs.Flink == &Vcb->Root->Link && Vcb->Root->Link.Flink == &Vcb->Volume->Link &&
        Vcb->Volume->Link.Flink == &Vcb->Fcbs && !(Vcb->Flags & (VCB_DISMOUNTED | VCB_GONE))) {
        ExAcquireResourceExclusiveLite(&Vcb->Meta, TRUE);
        ExfFatFlush(Vcb);
        ExReleaseResourceLite(&Vcb->Meta);
        ExfMarkVolume(Vcb, FALSE);
    }

    Dismounted = (BOOLEAN)((Vcb->Flags & VCB_DISMOUNTED) != 0);
    ExReleaseResourceLite(&Vcb->Lock);

    /*
     * A volume that is dismounted goes with its last file. The list of volumes is locked before a
     * volume everywhere else, so here it is only tried: a volume left over is taken away at the
     * next mount (ExfReap).
     */
    if (Dismounted && ExAcquireResourceExclusiveLite(&ExfData.Lock, FALSE)) {
        ExfTeardown(Vcb, 1);
        ExReleaseResourceLite(&ExfData.Lock);
    }
    return STATUS_SUCCESS;
}
