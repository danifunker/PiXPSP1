/*
 * info.c: information of files and of the volume, renaming, deleting, the listing of a directory,
 * byte range locks.
 */

#include "exfat.h"

static ULONG
ExfAttributes(PEXF_FCB Fcb)
{
    ULONG Attributes = Fcb->Attributes & (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN |
                                          FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_ARCHIVE);

    if (IsDir(Fcb)) {
        Attributes |= FILE_ATTRIBUTE_DIRECTORY;
    }
    return Attributes != 0 ? Attributes : FILE_ATTRIBUTE_NORMAL;
}

static VOID
ExfBasic(PEXF_FCB Fcb, PFILE_BASIC_INFORMATION Info)
{
    Info->CreationTime = Fcb->Create;
    Info->LastAccessTime = Fcb->Access;
    Info->LastWriteTime = Fcb->Modify;
    Info->ChangeTime = Fcb->Modify;
    Info->FileAttributes = ExfAttributes(Fcb);
}

static VOID
ExfStandard(PEXF_FCB Fcb, PFILE_STANDARD_INFORMATION Info)
{
    if (IsDir(Fcb)) {
        Info->AllocationSize.QuadPart = 0;
        Info->EndOfFile.QuadPart = 0;
    } else {
        Info->AllocationSize = Fcb->Header.AllocationSize;
        Info->EndOfFile = Fcb->Header.FileSize;
    }
    Info->NumberOfLinks = 1;
    Info->DeletePending = (BOOLEAN)((Fcb->Flags & FCB_DELETE_PENDING) != 0);
    Info->Directory = (BOOLEAN)IsDir(Fcb);
}

static LONGLONG
ExfFileId(PEXF_FCB Fcb)
{
    if (Fcb->Parent == NULL) {
        return (LONGLONG)Fcb->Vcb->RootCluster << 32;
    }
    return ((LONGLONG)(Fcb->Parent->FirstCluster) << 32) | Fcb->DirOffset;
}

/* The name into a buffer that may be too short for it. */
static NTSTATUS
ExfName(PEXF_FCB Fcb, PFILE_NAME_INFORMATION Info, PULONG Length)
{
    ULONG Room = *Length - FIELD_OFFSET(FILE_NAME_INFORMATION, FileName);
    ULONG Bytes = Fcb->Name.Length;
    NTSTATUS Status = STATUS_SUCCESS;

    Info->FileNameLength = Bytes;
    if (Bytes > Room) {
        Bytes = Room & ~1;
        Status = STATUS_BUFFER_OVERFLOW;
    }
    RtlCopyMemory(Info->FileName, Fcb->Name.Buffer, Bytes);
    *Length = FIELD_OFFSET(FILE_NAME_INFORMATION, FileName) + Bytes;
    return Status;
}

NTSTATUS
ExfQueryInformation(PEXF_VCB Vcb, PIRP Irp)
{
    PIO_STACK_LOCATION IrpSp = IoGetCurrentIrpStackLocation(Irp);
    PFILE_OBJECT FileObject = IrpSp->FileObject;
    PEXF_FCB Fcb = (PEXF_FCB)FileObject->FsContext;
    PVOID Buffer = Irp->AssociatedIrp.SystemBuffer;
    ULONG Length = IrpSp->Parameters.QueryFile.Length;
    ULONG Used = 0;
    NTSTATUS Status = STATUS_SUCCESS;

    if (Fcb->Flags & FCB_VOLUME) {
        return STATUS_INVALID_PARAMETER;
    }

    ExAcquireResourceSharedLite(&Vcb->Lock, TRUE);
    ExAcquireResourceSharedLite(&Fcb->Main, TRUE);

    switch (IrpSp->Parameters.QueryFile.FileInformationClass) {

    case FileBasicInformation:
        if (Length < sizeof(FILE_BASIC_INFORMATION)) {
            Status = STATUS_BUFFER_TOO_SMALL;
            break;
        }
        ExfBasic(Fcb, Buffer);
        Used = sizeof(FILE_BASIC_INFORMATION);
        break;

    case FileStandardInformation:
        if (Length < sizeof(FILE_STANDARD_INFORMATION)) {
            Status = STATUS_BUFFER_TOO_SMALL;
            break;
        }
        ExfStandard(Fcb, Buffer);
        Used = sizeof(FILE_STANDARD_INFORMATION);
        break;

    case FileInternalInformation:
        if (Length < sizeof(FILE_INTERNAL_INFORMATION)) {
            Status = STATUS_BUFFER_TOO_SMALL;
            break;
        }
        ((PFILE_INTERNAL_INFORMATION)Buffer)->IndexNumber.QuadPart = ExfFileId(Fcb);
        Used = sizeof(FILE_INTERNAL_INFORMATION);
        break;

    case FileEaInformation:
        if (Length < sizeof(FILE_EA_INFORMATION)) {
            Status = STATUS_BUFFER_TOO_SMALL;
            break;
        }
        ((PFILE_EA_INFORMATION)Buffer)->EaSize = 0;
        Used = sizeof(FILE_EA_INFORMATION);
        break;

    case FilePositionInformation:
        if (Length < sizeof(FILE_POSITION_INFORMATION)) {
            Status = STATUS_BUFFER_TOO_SMALL;
            break;
        }
        ((PFILE_POSITION_INFORMATION)Buffer)->CurrentByteOffset = FileObject->CurrentByteOffset;
        Used = sizeof(FILE_POSITION_INFORMATION);
        break;

    case FileNameInformation:
        if (Length < sizeof(FILE_NAME_INFORMATION)) {
            Status = STATUS_BUFFER_TOO_SMALL;
            break;
        }
        Used = Length;
        Status = ExfName(Fcb, Buffer, &Used);
        break;

    case FileNetworkOpenInformation: {
        PFILE_NETWORK_OPEN_INFORMATION Info = Buffer;
        FILE_STANDARD_INFORMATION Standard;

        if (Length < sizeof(FILE_NETWORK_OPEN_INFORMATION)) {
            Status = STATUS_BUFFER_TOO_SMALL;
            break;
        }
        ExfStandard(Fcb, &Standard);
        Info->CreationTime = Fcb->Create;
        Info->LastAccessTime = Fcb->Access;
        Info->LastWriteTime = Fcb->Modify;
        Info->ChangeTime = Fcb->Modify;
        Info->AllocationSize = Standard.AllocationSize;
        Info->EndOfFile = Standard.EndOfFile;
        Info->FileAttributes = ExfAttributes(Fcb);
        Used = sizeof(FILE_NETWORK_OPEN_INFORMATION);
        break;
    }

    case FileAttributeTagInformation:
        if (Length < sizeof(FILE_ATTRIBUTE_TAG_INFORMATION)) {
            Status = STATUS_BUFFER_TOO_SMALL;
            break;
        }
        ((PFILE_ATTRIBUTE_TAG_INFORMATION)Buffer)->FileAttributes = ExfAttributes(Fcb);
        ((PFILE_ATTRIBUTE_TAG_INFORMATION)Buffer)->ReparseTag = 0;
        Used = sizeof(FILE_ATTRIBUTE_TAG_INFORMATION);
        break;

    case FileAllInformation: {
        PFILE_ALL_INFORMATION Info = Buffer;

        if (Length < sizeof(FILE_ALL_INFORMATION)) {
            Status = STATUS_BUFFER_TOO_SMALL;
            break;
        }
        ExfBasic(Fcb, &Info->BasicInformation);
        ExfStandard(Fcb, &Info->StandardInformation);
        Info->InternalInformation.IndexNumber.QuadPart = ExfFileId(Fcb);
        Info->EaInformation.EaSize = 0;
        Info->PositionInformation.CurrentByteOffset = FileObject->CurrentByteOffset;
        Used = Length - FIELD_OFFSET(FILE_ALL_INFORMATION, NameInformation);
        Status = ExfName(Fcb, &Info->NameInformation, &Used);
        Used += FIELD_OFFSET(FILE_ALL_INFORMATION, NameInformation);
        break;
    }

    default:
        Status = STATUS_INVALID_PARAMETER;
        break;
    }

    ExReleaseResourceLite(&Fcb->Main);
    ExReleaseResourceLite(&Vcb->Lock);
    Irp->IoStatus.Information = Used;
    return Status;
}

/* ---------------------------------------------------------------- set */

static NTSTATUS
ExfRename(PEXF_VCB Vcb, PIRP Irp, PEXF_FCB Fcb)
{
    PIO_STACK_LOCATION IrpSp = IoGetCurrentIrpStackLocation(Irp);
    PFILE_RENAME_INFORMATION Info = Irp->AssociatedIrp.SystemBuffer;
    PFILE_OBJECT Target = IrpSp->Parameters.SetFile.FileObject;
    BOOLEAN Replace = IrpSp->Parameters.SetFile.ReplaceIfExists;
    ULONG Filter = IsDir(Fcb) ? FILE_NOTIFY_CHANGE_DIR_NAME : FILE_NOTIFY_CHANGE_FILE_NAME;
    PEXF_FCB NewDir;
    PEXF_FCB OldDir = Fcb->Parent;
    UNICODE_STRING Name;
    UNICODE_STRING Path;
    EXF_ENTRY Set[EXF_MAX_SET];
    ULONG Count;
    ULONG Offset;
    ULONG OldOffset = Fcb->DirOffset;
    ULONG OldCount = Fcb->SetCount;
    NTSTATUS Status;

    if ((Fcb->Flags & (FCB_ROOT | FCB_VOLUME | FCB_DELETED)) || OldDir == NULL) {
        return STATUS_INVALID_PARAMETER;
    }
    if (Vcb->Flags & VCB_READONLY) {
        return STATUS_MEDIA_WRITE_PROTECTED;
    }

    if (Target == NULL) {
        NewDir = OldDir;
        Name.Buffer = Info->FileName;
        Name.Length = Name.MaximumLength = (USHORT)Info->FileNameLength;
    } else {
        USHORT Chars;
        USHORT Start;

        NewDir = (PEXF_FCB)Target->FsContext;
        if (NewDir == NULL || NewDir->Vcb != Vcb || !IsDir(NewDir)) {
            return STATUS_NOT_SAME_DEVICE;
        }
        Name = Target->FileName;
        while (Name.Length >= sizeof(WCHAR) && Name.Buffer[Name.Length / sizeof(WCHAR) - 1] == L'\\') {
            Name.Length -= sizeof(WCHAR);
        }
        Chars = Name.Length / sizeof(WCHAR);
        for (Start = Chars; Start > 0 && Name.Buffer[Start - 1] != L'\\'; Start--) {
            NOTHING;
        }
        Name.Buffer += Start;
        Name.Length = Name.MaximumLength = (USHORT)((Chars - Start) * sizeof(WCHAR));
    }
    if (!ExfNameValid(&Name)) {
        return STATUS_OBJECT_NAME_INVALID;
    }
    if (NewDir->Flags & (FCB_DELETED | FCB_DELETE_PENDING)) {
        return STATUS_DELETE_PENDING;
    }
    if (IsDir(Fcb) && ExfHasOpenDescendant(Fcb)) {
        return STATUS_ACCESS_DENIED;
    }

    Status = ExfDirFind(NewDir, &Name, &Offset, Set, &Count);
    if (NT_SUCCESS(Status)) {
        if (NewDir == OldDir && Offset == OldOffset) {
            NOTHING;                        /* the file itself, written another way */
        } else if (!Replace) {
            return STATUS_OBJECT_NAME_COLLISION;
        } else if (Set[0].File.Attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_READONLY)) {
            return STATUS_ACCESS_DENIED;
        } else {
            /*
             * The file in the way goes. It may still be held with no handle open, by the cache
             * that has not written it yet: that is no reason to refuse; a handle is.
             */
            PEXF_FCB Victim = ExfFindFcb(Vcb, NewDir, Offset);

            if (Victim != NULL) {
                if (Victim->Handles != 0) {
                    return STATUS_ACCESS_DENIED;
                }
                Victim->References += 1;
            } else {
                Status = ExfOpenChild(NewDir, Set, Count, Offset, &Victim);
                if (!NT_SUCCESS(Status)) {
                    return Status;
                }
            }
            ExAcquireResourceExclusiveLite(&Victim->Main, TRUE);
            if (!MmFlushImageSection(&Victim->Sections, MmFlushForDelete)) {
                Status = STATUS_ACCESS_DENIED;
            } else {
                ExAcquireResourceExclusiveLite(&Victim->Paging, TRUE);
                Victim->Header.FileSize.QuadPart = 0;
                Victim->Header.ValidDataLength.QuadPart = 0;
                Victim->ValidOnDisk = 0;
                ExReleaseResourceLite(&Victim->Paging);
                CcPurgeCacheSection(&Victim->Sections, NULL, 0, FALSE);
                ExfNotify(Victim, FILE_NOTIFY_CHANGE_FILE_NAME, FILE_ACTION_REMOVED);
                Status = ExfDeleteOnDisk(Victim);
                Victim->Header.AllocationSize.QuadPart = 0;
            }
            ExReleaseResourceLite(&Victim->Main);
            ExfDereferenceFcb(Victim);
            if (!NT_SUCCESS(Status)) {
                return Status;
            }
        }
    } else if (Status != STATUS_OBJECT_NAME_NOT_FOUND) {
        return Status;
    }

    Status = ExfChildPath(NewDir, Name.Buffer, Name.Length / sizeof(WCHAR), &Path);
    if (!NT_SUCCESS(Status)) {
        return Status;
    }

    ExfBuildSet(Fcb, &Name, Set, &Count);
    ExAcquireResourceExclusiveLite(&Vcb->Meta, TRUE);
    Status = ExfDirAdd(NewDir, Set, Count, &Offset);
    if (NT_SUCCESS(Status)) {
        ExfDirRemove(OldDir, OldOffset, OldCount);
        Fcb->DirOffset = Offset;
        Fcb->SetCount = Count;
    }
    ExReleaseResourceLite(&Vcb->Meta);
    if (!NT_SUCCESS(Status)) {
        ExfFree(Path.Buffer);
        return Status;
    }

    ExfNotify(Fcb, Filter, NewDir == OldDir ? FILE_ACTION_RENAMED_OLD_NAME : FILE_ACTION_REMOVED);

    ExfFree(Fcb->Name.Buffer);
    Fcb->Name = Path;
    if (NewDir != OldDir) {
        NewDir->References += 1;
        Fcb->Parent = NewDir;
        ExfDereferenceFcb(OldDir);
    }

    ExfNotify(Fcb, Filter, NewDir == OldDir ? FILE_ACTION_RENAMED_NEW_NAME : FILE_ACTION_ADDED);
    return STATUS_SUCCESS;
}

NTSTATUS
ExfSetInformation(PEXF_VCB Vcb, PIRP Irp)
{
    PIO_STACK_LOCATION IrpSp = IoGetCurrentIrpStackLocation(Irp);
    PFILE_OBJECT FileObject = IrpSp->FileObject;
    PEXF_FCB Fcb = (PEXF_FCB)FileObject->FsContext;
    PVOID Buffer = Irp->AssociatedIrp.SystemBuffer;
    FILE_INFORMATION_CLASS Class = IrpSp->Parameters.SetFile.FileInformationClass;
    NTSTATUS Status = STATUS_SUCCESS;

    if (Fcb->Flags & FCB_VOLUME) {
        return STATUS_INVALID_PARAMETER;
    }

    /* the lazy writer telling how far it wrote: the disk path keeps that itself */
    if ((Class == FileEndOfFileInformation || Class == FileAllocationInformation) &&
        IrpSp->Parameters.SetFile.AdvanceOnly) {
        return STATUS_SUCCESS;
    }
    if (Class == FilePositionInformation) {
        FileObject->CurrentByteOffset = ((PFILE_POSITION_INFORMATION)Buffer)->CurrentByteOffset;
        return STATUS_SUCCESS;
    }

    ExAcquireResourceExclusiveLite(&Vcb->Lock, TRUE);
    ExAcquireResourceExclusiveLite(&Fcb->Main, TRUE);

    if (Vcb->Flags & (VCB_DISMOUNTED | VCB_GONE)) {
        Status = STATUS_VOLUME_DISMOUNTED;
    } else if (Fcb->Flags & FCB_DELETED) {
        Status = STATUS_FILE_DELETED;
    } else switch (Class) {

    case FileBasicInformation: {
        PFILE_BASIC_INFORMATION Info = Buffer;
        ULONG Filter = 0;

        if (Fcb->Flags & FCB_ROOT) {
            break;
        }
        if (Vcb->Flags & VCB_READONLY) {
            Status = STATUS_MEDIA_WRITE_PROTECTED;
            break;
        }
        if (Info->CreationTime.QuadPart != 0 && Info->CreationTime.QuadPart != -1) {
            Fcb->Create = Info->CreationTime;
            Filter |= FILE_NOTIFY_CHANGE_CREATION;
        }
        if (Info->LastAccessTime.QuadPart != 0 && Info->LastAccessTime.QuadPart != -1) {
            Fcb->Access = Info->LastAccessTime;
            Filter |= FILE_NOTIFY_CHANGE_LAST_ACCESS;
        }
        if (Info->LastWriteTime.QuadPart != 0 && Info->LastWriteTime.QuadPart != -1) {
            Fcb->Modify = Info->LastWriteTime;
            Filter |= FILE_NOTIFY_CHANGE_LAST_WRITE;
        }
        if (Info->FileAttributes != 0) {
            Fcb->Attributes = (USHORT)((Fcb->Attributes & FILE_ATTRIBUTE_DIRECTORY) |
                (Info->FileAttributes & (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN |
                                         FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_ARCHIVE)));
            Filter |= FILE_NOTIFY_CHANGE_ATTRIBUTES;
        }
        if (Filter != 0) {
            Fcb->Flags |= FCB_DIRTY;
            Status = ExfUpdateEntry(Fcb);
            ExfNotify(Fcb, Filter, FILE_ACTION_MODIFIED);
        }
        break;
    }

    case FileDispositionInformation:
        if (!((PFILE_DISPOSITION_INFORMATION)Buffer)->DeleteFile) {
            Fcb->Flags &= ~FCB_DELETE_PENDING;
            FileObject->DeletePending = FALSE;
        } else if (Fcb->Flags & FCB_ROOT) {
            Status = STATUS_CANNOT_DELETE;
        } else if (Vcb->Flags & VCB_READONLY) {
            Status = STATUS_MEDIA_WRITE_PROTECTED;
        } else if (Fcb->Attributes & FILE_ATTRIBUTE_READONLY) {
            Status = STATUS_CANNOT_DELETE;
        } else if (IsDir(Fcb)) {
            Status = ExfHasOpenDescendant(Fcb) ? STATUS_DIRECTORY_NOT_EMPTY : ExfDirIsEmpty(Fcb);
            if (NT_SUCCESS(Status)) {
                Fcb->Flags |= FCB_DELETE_PENDING;
                FileObject->DeletePending = TRUE;
            }
        } else if (!MmFlushImageSection(&Fcb->Sections, MmFlushForDelete)) {
            Status = STATUS_CANNOT_DELETE;
        } else {
            Fcb->Flags |= FCB_DELETE_PENDING;
            FileObject->DeletePending = TRUE;
        }
        break;

    case FileRenameInformation:
        Status = ExfRename(Vcb, Irp, Fcb);
        break;

    case FileEndOfFileInformation:
    case FileAllocationInformation: {
        ULONGLONG Size = (ULONGLONG)((PFILE_END_OF_FILE_INFORMATION)Buffer)->EndOfFile.QuadPart;
        ULONGLONG Old = (ULONGLONG)Fcb->Header.FileSize.QuadPart;

        if (IsDir(Fcb)) {
            Status = STATUS_INVALID_DEVICE_REQUEST;
            break;
        }
        if ((LONGLONG)Size < 0) {
            Status = STATUS_INVALID_PARAMETER;
            break;
        }
        if (Class == FileAllocationInformation && Size >= Old) {
            break;                          /* a file has the clusters of its size, no more */
        }
        if (Size == Old) {
            break;
        }
        if (Vcb->Flags & VCB_READONLY) {
            Status = STATUS_MEDIA_WRITE_PROTECTED;
            break;
        }
        if (Size < Old) {
            LARGE_INTEGER New;

            New.QuadPart = (LONGLONG)Size;
            if (!MmCanFileBeTruncated(&Fcb->Sections, &New)) {
                Status = STATUS_USER_MAPPED_FILE;
                break;
            }
        }
        Status = ExfSetFileSize(Fcb, FileObject, Size);
        if (NT_SUCCESS(Status)) {
            FileObject->Flags |= FO_FILE_MODIFIED | FO_FILE_SIZE_CHANGED;
            ExfUpdateEntry(Fcb);
            ExfNotify(Fcb, FILE_NOTIFY_CHANGE_SIZE, FILE_ACTION_MODIFIED);
        }
        break;
    }

    default:
        Status = STATUS_INVALID_PARAMETER;
        break;
    }

    ExReleaseResourceLite(&Fcb->Main);
    ExReleaseResourceLite(&Vcb->Lock);
    return Status;
}

/* ---------------------------------------------------------------- the volume */

NTSTATUS
ExfQueryVolume(PEXF_VCB Vcb, PIRP Irp)
{
    PIO_STACK_LOCATION IrpSp = IoGetCurrentIrpStackLocation(Irp);
    PVOID Buffer = Irp->AssociatedIrp.SystemBuffer;
    ULONG Length = IrpSp->Parameters.QueryVolume.Length;
    ULONG Used = 0;
    NTSTATUS Status = STATUS_SUCCESS;

    ExAcquireResourceSharedLite(&Vcb->Lock, TRUE);

    switch (IrpSp->Parameters.QueryVolume.FsInformationClass) {

    case FileFsVolumeInformation: {
        PFILE_FS_VOLUME_INFORMATION Info = Buffer;
        ULONG Bytes = Vcb->LabelLength * sizeof(WCHAR);

        if (Length < (ULONG)FIELD_OFFSET(FILE_FS_VOLUME_INFORMATION, VolumeLabel)) {
            Status = STATUS_BUFFER_TOO_SMALL;
            break;
        }
        Info->VolumeCreationTime.QuadPart = 0;
        Info->VolumeSerialNumber = Vcb->Serial;
        Info->VolumeLabelLength = Bytes;
        Info->SupportsObjects = FALSE;
        Used = FIELD_OFFSET(FILE_FS_VOLUME_INFORMATION, VolumeLabel);
        if (Bytes > Length - Used) {
            Bytes = (Length - Used) & ~1;
            Status = STATUS_BUFFER_OVERFLOW;
        }
        RtlCopyMemory(Info->VolumeLabel, Vcb->Label, Bytes);
        Used += Bytes;
        break;
    }

    case FileFsSizeInformation: {
        PFILE_FS_SIZE_INFORMATION Info = Buffer;

        if (Length < sizeof(FILE_FS_SIZE_INFORMATION)) {
            Status = STATUS_BUFFER_TOO_SMALL;
            break;
        }
        Info->TotalAllocationUnits.QuadPart = Vcb->ClusterCount;
        Info->AvailableAllocationUnits.QuadPart = Vcb->FreeClusters;
        Info->SectorsPerAllocationUnit = Vcb->ClusterSize / Vcb->SectorSize;
        Info->BytesPerSector = Vcb->SectorSize;
        Used = sizeof(FILE_FS_SIZE_INFORMATION);
        break;
    }

    case FileFsFullSizeInformation: {
        PFILE_FS_FULL_SIZE_INFORMATION Info = Buffer;

        if (Length < sizeof(FILE_FS_FULL_SIZE_INFORMATION)) {
            Status = STATUS_BUFFER_TOO_SMALL;
            break;
        }
        Info->TotalAllocationUnits.QuadPart = Vcb->ClusterCount;
        Info->CallerAvailableAllocationUnits.QuadPart = Vcb->FreeClusters;
        Info->ActualAvailableAllocationUnits.QuadPart = Vcb->FreeClusters;
        Info->SectorsPerAllocationUnit = Vcb->ClusterSize / Vcb->SectorSize;
        Info->BytesPerSector = Vcb->SectorSize;
        Used = sizeof(FILE_FS_FULL_SIZE_INFORMATION);
        break;
    }

    case FileFsDeviceInformation: {
        PFILE_FS_DEVICE_INFORMATION Info = Buffer;

        if (Length < sizeof(FILE_FS_DEVICE_INFORMATION)) {
            Status = STATUS_BUFFER_TOO_SMALL;
            break;
        }
        Info->DeviceType = FILE_DEVICE_DISK;
        Info->Characteristics = Vcb->Vpb->RealDevice->Characteristics;
        Used = sizeof(FILE_FS_DEVICE_INFORMATION);
        break;
    }

    case FileFsAttributeInformation: {
        PFILE_FS_ATTRIBUTE_INFORMATION Info = Buffer;
        static const WCHAR Name[] = L"exFAT";
        ULONG Bytes = sizeof(Name) - sizeof(WCHAR);

        if (Length < (ULONG)FIELD_OFFSET(FILE_FS_ATTRIBUTE_INFORMATION, FileSystemName)) {
            Status = STATUS_BUFFER_TOO_SMALL;
            break;
        }
        Info->FileSystemAttributes = FILE_CASE_PRESERVED_NAMES | FILE_UNICODE_ON_DISK;
        Info->MaximumComponentNameLength = EXF_MAX_NAME;
        Info->FileSystemNameLength = Bytes;
        Used = FIELD_OFFSET(FILE_FS_ATTRIBUTE_INFORMATION, FileSystemName);
        if (Bytes > Length - Used) {
            Bytes = (Length - Used) & ~1;
            Status = STATUS_BUFFER_OVERFLOW;
        }
        RtlCopyMemory(Info->FileSystemName, Name, Bytes);
        Used += Bytes;
        break;
    }

    default:
        Status = STATUS_INVALID_PARAMETER;
        break;
    }

    ExReleaseResourceLite(&Vcb->Lock);
    Irp->IoStatus.Information = Used;
    return Status;
}

/* The label: a Volume Label entry of the root directory. */
NTSTATUS
ExfSetVolume(PEXF_VCB Vcb, PIRP Irp)
{
    PIO_STACK_LOCATION IrpSp = IoGetCurrentIrpStackLocation(Irp);
    PFILE_FS_LABEL_INFORMATION Info = Irp->AssociatedIrp.SystemBuffer;
    PEXF_FCB Root = Vcb->Root;
    EXF_ENTRY Entry;
    EXF_ENTRY Label;
    ULONG Chars;
    ULONG At;
    ULONG Found = (ULONG)-1;
    NTSTATUS Status = STATUS_SUCCESS;

    if (IrpSp->Parameters.SetVolume.FsInformationClass != FileFsLabelInformation) {
        return STATUS_INVALID_PARAMETER;
    }
    Chars = Info->VolumeLabelLength / sizeof(WCHAR);
    if (Chars > 11) {
        return STATUS_INVALID_VOLUME_LABEL;
    }
    if (Vcb->Flags & VCB_READONLY) {
        return STATUS_MEDIA_WRITE_PROTECTED;
    }

    RtlZeroMemory(&Label, sizeof(Label));
    Label.Label.Type = EXF_TYPE_LABEL;
    Label.Label.Count = (UCHAR)Chars;
    RtlCopyMemory(Label.Label.Label, Info->VolumeLabel, Chars * sizeof(WCHAR));

    ExAcquireResourceExclusiveLite(&Vcb->Lock, TRUE);
    ExAcquireResourceExclusiveLite(&Vcb->Meta, TRUE);

    for (At = 0; At + 32 <= (Root->Clusters << Vcb->ClusterShift); At += 32) {
        Status = ExfDirRead(Root, At, 32, &Entry);
        if (!NT_SUCCESS(Status) || Entry.Raw[0] == EXF_TYPE_END) {
            break;
        }
        if ((Entry.Raw[0] | EXF_TYPE_INUSE) == EXF_TYPE_LABEL) {
            Found = At;
            break;
        }
    }
    if (NT_SUCCESS(Status)) {
        if (Found != (ULONG)-1) {
            Status = ExfDirWrite(Root, Found, 32, &Label);
        } else {
            Status = ExfDirAdd(Root, &Label, 1, &Found);
        }
    }
    if (NT_SUCCESS(Status)) {
        RtlZeroMemory(Vcb->Label, sizeof(Vcb->Label));
        RtlCopyMemory(Vcb->Label, Info->VolumeLabel, Chars * sizeof(WCHAR));
        Vcb->LabelLength = Chars;
        Vcb->Vpb->VolumeLabelLength = (USHORT)(Chars * sizeof(WCHAR));
        RtlCopyMemory(Vcb->Vpb->VolumeLabel, Vcb->Label, Chars * sizeof(WCHAR));
    }

    ExReleaseResourceLite(&Vcb->Meta);
    ExReleaseResourceLite(&Vcb->Lock);
    return Status;
}

/* ---------------------------------------------------------------- the listing of a directory */

typedef struct _EXF_LISTED {
    PCWSTR Name;
    ULONG Chars;
    LARGE_INTEGER Create;
    LARGE_INTEGER Access;
    LARGE_INTEGER Modify;
    LARGE_INTEGER Size;
    LARGE_INTEGER Allocation;
    ULONG Attributes;
    LONGLONG Id;
} EXF_LISTED;

static ULONG
ExfListBase(FILE_INFORMATION_CLASS Class)
{
    switch (Class) {
    case FileDirectoryInformation:      return FIELD_OFFSET(FILE_DIRECTORY_INFORMATION, FileName);
    case FileFullDirectoryInformation:  return FIELD_OFFSET(FILE_FULL_DIR_INFORMATION, FileName);
    case FileBothDirectoryInformation:  return FIELD_OFFSET(FILE_BOTH_DIR_INFORMATION, FileName);
    case FileNamesInformation:          return FIELD_OFFSET(FILE_NAMES_INFORMATION, FileName);
    case FileIdBothDirectoryInformation: return FIELD_OFFSET(FILE_ID_BOTH_DIR_INFORMATION, FileName);
    case FileIdFullDirectoryInformation: return FIELD_OFFSET(FILE_ID_FULL_DIR_INFORMATION, FileName);
    default:                            return 0;
    }
}

/* One entry of the answer; Name points at where its name goes. */
static VOID
ExfListFill(FILE_INFORMATION_CLASS Class, PVOID Entry, EXF_LISTED *File, PWCHAR *Name)
{
    PFILE_BOTH_DIR_INFORMATION Both = Entry;

    if (Class == FileNamesInformation) {
        PFILE_NAMES_INFORMATION Names = Entry;

        Names->NextEntryOffset = 0;
        Names->FileIndex = 0;
        Names->FileNameLength = File->Chars * sizeof(WCHAR);
        *Name = Names->FileName;
        return;
    }

    /* the classes that are left begin alike, to the length of the name */
    Both->NextEntryOffset = 0;
    Both->FileIndex = 0;
    Both->CreationTime = File->Create;
    Both->LastAccessTime = File->Access;
    Both->LastWriteTime = File->Modify;
    Both->ChangeTime = File->Modify;
    Both->EndOfFile = File->Size;
    Both->AllocationSize = File->Allocation;
    Both->FileAttributes = File->Attributes;
    Both->FileNameLength = File->Chars * sizeof(WCHAR);

    switch (Class) {
    case FileDirectoryInformation:
        *Name = ((PFILE_DIRECTORY_INFORMATION)Entry)->FileName;
        break;
    case FileFullDirectoryInformation:
        ((PFILE_FULL_DIR_INFORMATION)Entry)->EaSize = 0;
        *Name = ((PFILE_FULL_DIR_INFORMATION)Entry)->FileName;
        break;
    case FileBothDirectoryInformation:
        Both->EaSize = 0;
        Both->ShortNameLength = 0;
        RtlZeroMemory(Both->ShortName, sizeof(Both->ShortName));
        *Name = Both->FileName;
        break;
    case FileIdBothDirectoryInformation: {
        PFILE_ID_BOTH_DIR_INFORMATION Id = Entry;

        Id->EaSize = 0;
        Id->ShortNameLength = 0;
        RtlZeroMemory(Id->ShortName, sizeof(Id->ShortName));
        Id->FileId.QuadPart = File->Id;
        *Name = Id->FileName;
        break;
    }
    default: {
        PFILE_ID_FULL_DIR_INFORMATION Id = Entry;

        Id->EaSize = 0;
        Id->FileId.QuadPart = File->Id;
        *Name = Id->FileName;
        break;
    }
    }
}

static NTSTATUS
ExfQueryDirectory(PEXF_VCB Vcb, PIRP Irp, PEXF_FCB Dir, PEXF_CCB Ccb)
{
    PIO_STACK_LOCATION IrpSp = IoGetCurrentIrpStackLocation(Irp);
    FILE_INFORMATION_CLASS Class = IrpSp->Parameters.QueryDirectory.FileInformationClass;
    PUNICODE_STRING Pattern = (PUNICODE_STRING)IrpSp->Parameters.QueryDirectory.FileName;
    ULONG Length = IrpSp->Parameters.QueryDirectory.Length;
    BOOLEAN Single = (BOOLEAN)((IrpSp->Flags & SL_RETURN_SINGLE_ENTRY) != 0);
    BOOLEAN First = (BOOLEAN)((Ccb->Flags & CCB_STARTED) == 0);
    ULONG Base = ExfListBase(Class);
    PUCHAR Buffer;
    PWCHAR Found;
    EXF_ENTRY Set[EXF_MAX_SET];
    ULONG Used = 0;
    ULONG Last = (ULONG)-1;
    ULONG Entries = 0;
    NTSTATUS Status = STATUS_SUCCESS;

    if (Base == 0) {
        return STATUS_INVALID_INFO_CLASS;
    }
    Buffer = Irp->MdlAddress != NULL ? MmGetSystemAddressForMdlSafe(Irp->MdlAddress, NormalPagePriority)
                                     : Irp->UserBuffer;
    if (Buffer == NULL) {
        return STATUS_INVALID_USER_BUFFER;
    }
    Found = ExfAlloc(PagedPool, (EXF_MAX_NAME + 15) * sizeof(WCHAR));
    if (Found == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    ExAcquireResourceSharedLite(&Vcb->Lock, TRUE);
    ExAcquireResourceExclusiveLite(&Dir->Main, TRUE);

    if (First) {
        if (Pattern != NULL && Pattern->Length != 0 &&
            !(Pattern->Length == sizeof(WCHAR) && Pattern->Buffer[0] == L'*')) {
            Status = RtlUpcaseUnicodeString(&Ccb->Pattern, Pattern, TRUE);
        } else {
            Ccb->Flags |= CCB_MATCH_ALL;
        }
        Ccb->Flags |= CCB_STARTED;
        Ccb->Stage = (Dir->Flags & FCB_ROOT) ? 2 : 0;
        Ccb->Offset = 0;
    }
    if (IrpSp->Flags & SL_RESTART_SCAN) {
        Ccb->Stage = (Dir->Flags & FCB_ROOT) ? 2 : 0;
        Ccb->Offset = 0;
    }

    while (NT_SUCCESS(Status)) {
        EXF_LISTED File;
        ULONG Count = 0;
        ULONG At = Ccb->Offset;
        ULONG Need;
        ULONG Bytes;
        PWCHAR Name;
        UNICODE_STRING Candidate;

        RtlZeroMemory(&File, sizeof(File));
        if (Ccb->Stage < 2) {
            File.Name = L"..";
            File.Chars = Ccb->Stage + 1;
            File.Create = Dir->Create;
            File.Access = Dir->Access;
            File.Modify = Dir->Modify;
            File.Attributes = FILE_ATTRIBUTE_DIRECTORY;
        } else {
            PEXF_FCB Open;

            Status = ExfDirNext(Dir, &At, Set, &Count, Found, &File.Chars);
            if (!NT_SUCCESS(Status)) {
                break;
            }
            File.Name = Found;
            File.Attributes = Set[0].File.Attributes & (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN |
                              FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_ARCHIVE);
            File.Id = ((LONGLONG)Dir->FirstCluster << 32) | At;
            Open = ExfFindFcb(Vcb, Dir, At);
            if (Open != NULL) {
                File.Create = Open->Create;
                File.Access = Open->Access;
                File.Modify = Open->Modify;
                File.Attributes = Open->Attributes;
                if (!IsDir(Open)) {
                    File.Size = Open->Header.FileSize;
                    File.Allocation = Open->Header.AllocationSize;
                }
            } else {
                ExfTimeToNt(Vcb, Set[0].File.Create, Set[0].File.Create10, Set[0].File.CreateTz, &File.Create);
                ExfTimeToNt(Vcb, Set[0].File.Modify, Set[0].File.Modify10, Set[0].File.ModifyTz, &File.Modify);
                ExfTimeToNt(Vcb, Set[0].File.Access, 0, Set[0].File.AccessTz, &File.Access);
                if (!(File.Attributes & FILE_ATTRIBUTE_DIRECTORY)) {
                    File.Size.QuadPart = (LONGLONG)Set[1].Stream.DataLength;
                    File.Allocation.QuadPart =
                        (LONGLONG)((ULONGLONG)ClustersOf(Vcb, Set[1].Stream.DataLength) << Vcb->ClusterShift);
                }
            }
            if (File.Attributes == 0) {
                File.Attributes = FILE_ATTRIBUTE_NORMAL;
            }
        }

        Candidate.Buffer = (PWCHAR)File.Name;
        Candidate.Length = Candidate.MaximumLength = (USHORT)(File.Chars * sizeof(WCHAR));
        if ((Ccb->Flags & CCB_MATCH_ALL) || FsRtlIsNameInExpression(&Ccb->Pattern, &Candidate, TRUE, NULL)) {

            ULONG Start = (Used + 7) & ~7;

            Bytes = File.Chars * sizeof(WCHAR);
            Need = Base + Bytes;
            if (Start + Need > Length) {
                if (Entries != 0) {
                    break;                  /* this one opens the next answer */
                }
                if (Start + Base > Length) {
                    Status = STATUS_BUFFER_TOO_SMALL;
                    break;
                }
                Bytes = (Length - Start - Base) & ~1;
                Status = STATUS_BUFFER_OVERFLOW;
            }
            try {
                if (Last != (ULONG)-1) {
                    *(PULONG)(Buffer + Last) = Start - Last;
                }
                RtlZeroMemory(Buffer + Start, Base);
                ExfListFill(Class, Buffer + Start, &File, &Name);
                RtlCopyMemory(Name, File.Name, Bytes);
            } except (EXCEPTION_EXECUTE_HANDLER) {
                Status = GetExceptionCode();
                break;
            }
            Last = Start;
            Used = Start + Base + Bytes;
            Entries += 1;
        }

        if (Ccb->Stage < 2) {
            Ccb->Stage += 1;
        } else {
            Ccb->Offset = At + Count * 32;
        }
        if (Entries != 0 && Single) {
            break;
        }
    }

    if (Entries == 0 && (NT_SUCCESS(Status) || Status == STATUS_NO_MORE_FILES)) {
        Status = First ? STATUS_NO_SUCH_FILE : STATUS_NO_MORE_FILES;
    } else if (Entries != 0 && Status == STATUS_NO_MORE_FILES) {
        Status = STATUS_SUCCESS;
    }

    ExReleaseResourceLite(&Dir->Main);
    ExReleaseResourceLite(&Vcb->Lock);
    ExfFree(Found);
    Irp->IoStatus.Information = Used;
    return Status;
}

NTSTATUS
ExfDirectoryControl(PEXF_VCB Vcb, PIRP Irp)
{
    PIO_STACK_LOCATION IrpSp = IoGetCurrentIrpStackLocation(Irp);
    PFILE_OBJECT FileObject = IrpSp->FileObject;
    PEXF_FCB Fcb = (PEXF_FCB)FileObject->FsContext;
    PEXF_CCB Ccb = (PEXF_CCB)FileObject->FsContext2;

    if (!IsDir(Fcb) || Ccb == NULL) {
        return STATUS_INVALID_PARAMETER;
    }

    switch (IrpSp->MinorFunction) {

    case IRP_MN_QUERY_DIRECTORY:
        return ExfQueryDirectory(Vcb, Irp, Fcb, Ccb);

    case IRP_MN_NOTIFY_CHANGE_DIRECTORY:
        ExAcquireResourceSharedLite(&Vcb->Lock, TRUE);
        if (Fcb->Flags & (FCB_DELETED | FCB_DELETE_PENDING)) {
            ExReleaseResourceLite(&Vcb->Lock);
            return STATUS_DELETE_PENDING;
        }
        FsRtlNotifyFullChangeDirectory(Vcb->NotifySync, &Vcb->NotifyList, Ccb, (PSTRING)&Fcb->Name,
                                       (BOOLEAN)((IrpSp->Flags & SL_WATCH_TREE) != 0), FALSE,
                                       IrpSp->Parameters.NotifyDirectory.CompletionFilter, Irp, NULL, NULL);
        ExReleaseResourceLite(&Vcb->Lock);
        return STATUS_PENDING;              /* the request is with the notify package */

    default:
        return STATUS_INVALID_DEVICE_REQUEST;
    }
}

/* ---------------------------------------------------------------- byte range locks */

NTSTATUS
ExfLockControl(PEXF_VCB Vcb, PIRP Irp)
{
    PIO_STACK_LOCATION IrpSp = IoGetCurrentIrpStackLocation(Irp);
    PEXF_FCB Fcb = (PEXF_FCB)IrpSp->FileObject->FsContext;

    UNREFERENCED_PARAMETER(Vcb);

    if ((Fcb->Flags & FCB_VOLUME) || IsDir(Fcb)) {
        Irp->IoStatus.Status = STATUS_INVALID_PARAMETER;
        IoCompleteRequest(Irp, IO_NO_INCREMENT);
        return STATUS_INVALID_PARAMETER;
    }
    return FsRtlProcessFileLock(&Fcb->Lock, Irp, NULL);     /* completes the request */
}
