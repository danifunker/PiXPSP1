/*
 * dir.c: directories: entry sets, names, times.
 *
 * A file is a set of entries of 32 bytes: one File entry (attributes, times), one Stream Extension
 * (sizes, first cluster, length and hash of the name) and the File Name entries, fifteen characters
 * each. The set has a checksum; an entry that is not in use has the top bit of its type clear, and a
 * type of zero ends the directory.
 */

#include "exfat.h"

/* ---------------------------------------------------------------- times */

VOID
ExfTimeToNt(PEXF_VCB Vcb, ULONG Stamp, UCHAR Ms10, UCHAR Tz, PLARGE_INTEGER Time)
{
    TIME_FIELDS Fields;
    LARGE_INTEGER Local;

    UNREFERENCED_PARAMETER(Vcb);

    Fields.Second = (CSHORT)((Stamp & 0x1F) * 2);
    Fields.Minute = (CSHORT)((Stamp >> 5) & 0x3F);
    Fields.Hour = (CSHORT)((Stamp >> 11) & 0x1F);
    Fields.Day = (CSHORT)((Stamp >> 16) & 0x1F);
    Fields.Month = (CSHORT)((Stamp >> 21) & 0x0F);
    Fields.Year = (CSHORT)(((Stamp >> 25) & 0x7F) + 1980);
    Fields.Milliseconds = 0;
    Fields.Weekday = 0;

    if (!RtlTimeFieldsToTime(&Fields, &Local)) {
        Time->QuadPart = 0;
        return;
    }
    if (Ms10 < 200) {
        Local.QuadPart += (LONGLONG)Ms10 * 100000;
    }
    if (Tz & 0x80) {
        LONG Quarters = Tz & 0x7F;

        if (Quarters & 0x40) {
            Quarters -= 128;
        }
        Time->QuadPart = Local.QuadPart - (LONGLONG)Quarters * 15 * 60 * 10000000;
    } else {
        ExLocalTimeToSystemTime(&Local, Time);
    }
}

VOID
ExfNtToTime(PEXF_VCB Vcb, PLARGE_INTEGER Time, PULONG Stamp, PUCHAR Ms10, PUCHAR Tz)
{
    TIME_FIELDS Fields;
    LARGE_INTEGER Local;
    LONG Quarters;

    UNREFERENCED_PARAMETER(Vcb);

    ExSystemTimeToLocalTime(Time, &Local);
    Quarters = (LONG)((Local.QuadPart - Time->QuadPart) / ((LONGLONG)15 * 60 * 10000000));
    RtlTimeToTimeFields(&Local, &Fields);

    if (Fields.Year < 1980 || Fields.Year > 2107) {
        *Stamp = (1 << 21) | (1 << 16);     /* 1980-01-01 */
        *Ms10 = 0;
    } else {
        *Stamp = ((ULONG)(Fields.Year - 1980) << 25) | ((ULONG)Fields.Month << 21) |
                 ((ULONG)Fields.Day << 16) | ((ULONG)Fields.Hour << 11) |
                 ((ULONG)Fields.Minute << 5) | ((ULONG)Fields.Second / 2);
        *Ms10 = (UCHAR)((Fields.Second & 1) * 100 + Fields.Milliseconds / 10);
    }
    *Tz = (UCHAR)(0x80 | (Quarters & 0x7F));
}

/* ---------------------------------------------------------------- names and sums */

USHORT
ExfSetChecksum(PEXF_ENTRY Set, ULONG Count)
{
    PUCHAR Bytes = (PUCHAR)Set;
    USHORT Sum = 0;
    ULONG i;

    for (i = 0; i < Count * 32; i++) {
        if (i == 2 || i == 3) {
            continue;
        }
        Sum = (USHORT)(((Sum & 1) ? 0x8000 : 0) + (Sum >> 1) + Bytes[i]);
    }
    return Sum;
}

static USHORT
ExfNameHash(PEXF_VCB Vcb, PCWSTR Name, ULONG Chars)
{
    USHORT Hash = 0;
    ULONG i;

    for (i = 0; i < Chars; i++) {
        WCHAR Up = Vcb->Upcase[Name[i]];

        Hash = (USHORT)(((Hash & 1) ? 0x8000 : 0) + (Hash >> 1) + (Up & 0xFF));
        Hash = (USHORT)(((Hash & 1) ? 0x8000 : 0) + (Hash >> 1) + (Up >> 8));
    }
    return Hash;
}

BOOLEAN
ExfNamesEqual(PEXF_VCB Vcb, PCWSTR A, PCWSTR B, ULONG Chars)
{
    ULONG i;

    for (i = 0; i < Chars; i++) {
        if (A[i] != B[i] && Vcb->Upcase[A[i]] != Vcb->Upcase[B[i]]) {
            return FALSE;
        }
    }
    return TRUE;
}

BOOLEAN
ExfNameValid(PCUNICODE_STRING Name)
{
    ULONG Chars = Name->Length / sizeof(WCHAR);
    ULONG i;

    if (Chars == 0 || Chars > EXF_MAX_NAME) {
        return FALSE;
    }
    if (Name->Buffer[0] == L'.' && (Chars == 1 || (Chars == 2 && Name->Buffer[1] == L'.'))) {
        return FALSE;
    }
    for (i = 0; i < Chars; i++) {
        WCHAR c = Name->Buffer[i];

        if (c < 0x20 || c == L'"' || c == L'*' || c == L'/' || c == L':' || c == L'<' ||
            c == L'>' || c == L'?' || c == L'\\' || c == L'|') {
            return FALSE;
        }
    }
    return TRUE;
}

/* ---------------------------------------------------------------- the bytes of a directory */

static ULONG
ExfDirSize(PEXF_FCB Dir)
{
    return Dir->Clusters << Dir->Vcb->ClusterShift;
}

/* Whole sectors of a directory, to or from the disk. */
static NTSTATUS
ExfDirDisk(PEXF_FCB Dir, ULONG Offset, ULONG Length, PVOID Buffer, BOOLEAN Write)
{
    PEXF_VCB Vcb = Dir->Vcb;
    ULONG Done = 0;
    NTSTATUS Status = STATUS_SUCCESS;

    while (Done < Length && NT_SUCCESS(Status)) {
        ULONG In = (Offset + Done) & (Vcb->ClusterSize - 1);
        ULONG Bytes = Vcb->ClusterSize - In;
        ULONG Cluster;
        ULONG Run;

        if (Bytes > Length - Done) {
            Bytes = Length - Done;
        }
        Status = ExfMapCluster(Dir, (Offset + Done) >> Vcb->ClusterShift, &Cluster, &Run);
        if (!NT_SUCCESS(Status)) {
            break;
        }
        if (Write) {
            Status = ExfMetaWrite(Vcb, ClusterLbo(Vcb, Cluster) + In, Bytes, (PUCHAR)Buffer + Done);
        } else {
            Status = ExfMetaRead(Vcb, ClusterLbo(Vcb, Cluster) + In, Bytes, (PUCHAR)Buffer + Done);
        }
        Done += Bytes;
    }
    return Status;
}

VOID
ExfDropDirCache(PEXF_FCB Dir)
{
    if (Dir->DirCache != NULL) {
        ExfFree(Dir->DirCache);
        Dir->DirCache = NULL;
        Dir->DirCacheSize = 0;
    }
}

static VOID
ExfLoadDirCache(PEXF_FCB Dir)
{
    ULONG Size = ExfDirSize(Dir);

    if (Dir->DirCache != NULL && Dir->DirCacheSize == Size) {
        return;
    }
    ExfDropDirCache(Dir);
    if (Size == 0 || Size > EXF_DIR_CACHE_MAX) {
        return;
    }
    Dir->DirCache = ExfAlloc(PagedPool, Size);
    if (Dir->DirCache == NULL) {
        return;
    }
    if (!NT_SUCCESS(ExfDirDisk(Dir, 0, Size, Dir->DirCache, FALSE))) {
        ExfFree(Dir->DirCache);
        Dir->DirCache = NULL;
        return;
    }
    Dir->DirCacheSize = Size;
}

/* Vcb->Meta is held for the two that follow. */

NTSTATUS
ExfDirRead(PEXF_FCB Dir, ULONG Offset, ULONG Length, PVOID Buffer)
{
    PEXF_VCB Vcb = Dir->Vcb;
    ULONG Start;
    ULONG Size;
    PUCHAR Temp;
    NTSTATUS Status;

    if (Offset + Length > ExfDirSize(Dir) || Offset + Length < Offset) {
        return STATUS_END_OF_FILE;
    }
    ExfLoadDirCache(Dir);
    if (Dir->DirCache != NULL) {
        RtlCopyMemory(Buffer, Dir->DirCache + Offset, Length);
        return STATUS_SUCCESS;
    }

    Start = Offset & ~(Vcb->SectorSize - 1);
    Size = ((Offset + Length + Vcb->SectorSize - 1) & ~(Vcb->SectorSize - 1)) - Start;
    Temp = ExfAlloc(NonPagedPool, Size);
    if (Temp == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }
    Status = ExfDirDisk(Dir, Start, Size, Temp, FALSE);
    if (NT_SUCCESS(Status)) {
        RtlCopyMemory(Buffer, Temp + (Offset - Start), Length);
    }
    ExfFree(Temp);
    return Status;
}

NTSTATUS
ExfDirWrite(PEXF_FCB Dir, ULONG Offset, ULONG Length, PVOID Buffer)
{
    PEXF_VCB Vcb = Dir->Vcb;
    ULONG Start = Offset & ~(Vcb->SectorSize - 1);
    ULONG Size = ((Offset + Length + Vcb->SectorSize - 1) & ~(Vcb->SectorSize - 1)) - Start;
    PUCHAR Temp;
    NTSTATUS Status;

    if (Offset + Length > ExfDirSize(Dir) || Offset + Length < Offset) {
        return STATUS_END_OF_FILE;
    }
    Status = ExfMarkVolume(Vcb, TRUE);
    if (!NT_SUCCESS(Status)) {
        return Status;
    }

    ExfLoadDirCache(Dir);
    if (Dir->DirCache != NULL) {
        RtlCopyMemory(Dir->DirCache + Offset, Buffer, Length);
        Status = ExfDirDisk(Dir, Start, Size, Dir->DirCache + Start, TRUE);
        if (!NT_SUCCESS(Status)) {
            ExfDropDirCache(Dir);           /* what is on the disk is not known any more */
        }
        return Status;
    }

    Temp = ExfAlloc(NonPagedPool, Size);
    if (Temp == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }
    Status = ExfDirDisk(Dir, Start, Size, Temp, FALSE);
    if (NT_SUCCESS(Status)) {
        RtlCopyMemory(Temp + (Offset - Start), Buffer, Length);
        Status = ExfDirDisk(Dir, Start, Size, Temp, TRUE);
    }
    ExfFree(Temp);
    return Status;
}

/* ---------------------------------------------------------------- entry sets */

/*
 * The next file of the directory at or after *Offset: its set, the number of its entries, its name.
 * *Offset is where the set is. STATUS_NO_MORE_FILES at the end. A set that is not whole or whose
 * checksum is wrong is passed over.
 */
NTSTATUS
ExfDirNext(PEXF_FCB Dir, PULONG Offset, PEXF_ENTRY Set, PULONG Count, PWCHAR Name, PULONG Chars)
{
    PEXF_VCB Vcb = Dir->Vcb;
    ULONG Size;
    ULONG At = *Offset;
    NTSTATUS Status = STATUS_NO_MORE_FILES;

    ExAcquireResourceExclusiveLite(&Vcb->Meta, TRUE);
    Size = ExfDirSize(Dir);

    while (At + 32 <= Size) {
        ULONG n;
        ULONG i;
        ULONG Length;

        Status = ExfDirRead(Dir, At, 32, &Set[0]);
        if (!NT_SUCCESS(Status)) {
            break;
        }
        if (Set[0].Raw[0] == EXF_TYPE_END) {
            Status = STATUS_NO_MORE_FILES;
            break;
        }
        if (Set[0].Raw[0] != EXF_TYPE_FILE) {
            At += 32;
            continue;
        }
        n = Set[0].File.Secondary;
        if (n < 2 || n + 1 > EXF_MAX_SET || At + (n + 1) * 32 > Size) {
            At += 32;
            continue;
        }
        Status = ExfDirRead(Dir, At + 32, n * 32, &Set[1]);
        if (!NT_SUCCESS(Status)) {
            break;
        }
        Length = Set[1].Stream.NameLength;
        if (Set[1].Raw[0] != EXF_TYPE_STREAM || Length == 0 || (Length + 14) / 15 > n - 1 ||
            ExfSetChecksum(Set, n + 1) != Set[0].File.Checksum) {
            At += 32;
            continue;
        }
        for (i = 0; i < (Length + 14) / 15; i++) {
            if (Set[2 + i].Raw[0] != EXF_TYPE_NAME) {
                break;
            }
            if (Name != NULL) {
                RtlCopyMemory(Name + i * 15, Set[2 + i].Name.Name, 15 * sizeof(WCHAR));
            }
        }
        if (i < (Length + 14) / 15) {
            At += 32;
            continue;
        }
        *Offset = At;
        *Count = n + 1;
        if (Chars != NULL) {
            *Chars = Length;
        }
        Status = STATUS_SUCCESS;
        break;
    }
    if (At + 32 > Size && Status != STATUS_SUCCESS && NT_SUCCESS(Status)) {
        Status = STATUS_NO_MORE_FILES;
    }
    if (Status == STATUS_SUCCESS && At + 32 > Size) {
        Status = STATUS_NO_MORE_FILES;
    }

    ExReleaseResourceLite(&Vcb->Meta);
    return Status;
}

NTSTATUS
ExfDirFind(PEXF_FCB Dir, PCUNICODE_STRING Name, PULONG Offset, PEXF_ENTRY Set, PULONG Count)
{
    PEXF_VCB Vcb = Dir->Vcb;
    ULONG Chars = Name->Length / sizeof(WCHAR);
    USHORT Hash;
    PWCHAR Found;
    ULONG FoundChars;
    ULONG At = 0;
    NTSTATUS Status;

    if (Chars == 0 || Chars > EXF_MAX_NAME) {
        return STATUS_OBJECT_NAME_NOT_FOUND;
    }
    Found = ExfAlloc(PagedPool, (EXF_MAX_NAME + 15) * sizeof(WCHAR));
    if (Found == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }
    Hash = ExfNameHash(Vcb, Name->Buffer, Chars);

    ExAcquireResourceExclusiveLite(&Vcb->Meta, TRUE);
    for (;;) {
        Status = ExfDirNext(Dir, &At, Set, Count, Found, &FoundChars);
        if (!NT_SUCCESS(Status)) {
            if (Status == STATUS_NO_MORE_FILES) {
                Status = STATUS_OBJECT_NAME_NOT_FOUND;
            }
            break;
        }
        if (FoundChars == Chars && Set[1].Stream.NameHash == Hash &&
            ExfNamesEqual(Vcb, Found, Name->Buffer, Chars)) {
            *Offset = At;
            break;
        }
        At += *Count * 32;
    }
    ExReleaseResourceLite(&Vcb->Meta);

    ExfFree(Found);
    return Status;
}

NTSTATUS
ExfDirIsEmpty(PEXF_FCB Dir)
{
    EXF_ENTRY Set[EXF_MAX_SET];
    ULONG At = 0;
    ULONG Count;
    NTSTATUS Status;

    Status = ExfDirNext(Dir, &At, Set, &Count, NULL, NULL);
    if (Status == STATUS_NO_MORE_FILES) {
        return STATUS_SUCCESS;
    }
    return NT_SUCCESS(Status) ? STATUS_DIRECTORY_NOT_EMPTY : Status;
}

/*
 * Puts a set into the first place of the directory that holds it; the directory gets another
 * cluster when there is none.
 */
NTSTATUS
ExfDirAdd(PEXF_FCB Dir, PEXF_ENTRY Set, ULONG Count, PULONG Offset)
{
    PEXF_VCB Vcb = Dir->Vcb;
    ULONG Size;
    ULONG At;
    ULONG RunStart = 0;
    ULONG Run = 0;
    UCHAR Entry[32];
    NTSTATUS Status = STATUS_SUCCESS;

    ExAcquireResourceExclusiveLite(&Vcb->Meta, TRUE);
    Size = ExfDirSize(Dir);

    for (At = 0; At < Size && Run < Count; At += 32) {
        Status = ExfDirRead(Dir, At, 32, Entry);
        if (!NT_SUCCESS(Status)) {
            break;
        }
        if (Entry[0] & EXF_TYPE_INUSE) {
            Run = 0;
        } else {
            if (Run == 0) {
                RunStart = At;
            }
            Run += 1;
        }
    }

    if (NT_SUCCESS(Status) && Run < Count) {
        if (Run == 0) {
            RunStart = Size;
        }
        if (Size + Vcb->ClusterSize > EXF_MAX_DIR) {
            Status = STATUS_DISK_FULL;
        } else {
            Status = ExfSetClusters(Dir, Dir->Clusters + 1, TRUE);
        }
        if (NT_SUCCESS(Status)) {
            ExfDropDirCache(Dir);
            Dir->Header.FileSize.QuadPart = ExfDirSize(Dir);
            Dir->Header.AllocationSize.QuadPart = ExfDirSize(Dir);
            Dir->Header.ValidDataLength.QuadPart = ExfDirSize(Dir);
            Dir->ValidOnDisk = ExfDirSize(Dir);
            Dir->Flags |= FCB_DIRTY;
            Status = ExfUpdateEntry(Dir);
        }
    }

    if (NT_SUCCESS(Status)) {
        Status = ExfDirWrite(Dir, RunStart, Count * 32, Set);
        *Offset = RunStart;
    }

    ExReleaseResourceLite(&Vcb->Meta);
    return Status;
}

NTSTATUS
ExfDirRemove(PEXF_FCB Dir, ULONG Offset, ULONG Count)
{
    PEXF_VCB Vcb = Dir->Vcb;
    EXF_ENTRY Set[EXF_MAX_SET];
    NTSTATUS Status;
    ULONG i;

    if (Count == 0 || Count > EXF_MAX_SET) {
        return STATUS_INVALID_PARAMETER;
    }
    ExAcquireResourceExclusiveLite(&Vcb->Meta, TRUE);
    Status = ExfDirRead(Dir, Offset, Count * 32, Set);
    if (NT_SUCCESS(Status)) {
        for (i = 0; i < Count; i++) {
            Set[i].Raw[0] &= ~EXF_TYPE_INUSE;
        }
        Status = ExfDirWrite(Dir, Offset, Count * 32, Set);
    }
    ExReleaseResourceLite(&Vcb->Meta);
    return Status;
}

static VOID
ExfFillSet(PEXF_FCB Fcb, PEXF_ENTRY Set)
{
    PEXF_VCB Vcb = Fcb->Vcb;

    Set[0].File.Attributes = Fcb->Attributes;
    ExfNtToTime(Vcb, &Fcb->Create, &Set[0].File.Create, &Set[0].File.Create10, &Set[0].File.CreateTz);
    ExfNtToTime(Vcb, &Fcb->Modify, &Set[0].File.Modify, &Set[0].File.Modify10, &Set[0].File.ModifyTz);
    {
        UCHAR Ms10;

        ExfNtToTime(Vcb, &Fcb->Access, &Set[0].File.Access, &Ms10, &Set[0].File.AccessTz);
    }

    Set[1].Stream.Flags = EXF_STREAM_ALLOCATED;
    if (Fcb->Clusters != 0 && (Fcb->Flags & FCB_NOCHAIN)) {
        Set[1].Stream.Flags |= EXF_STREAM_NOCHAIN;
    }
    Set[1].Stream.FirstCluster = Fcb->Clusters != 0 ? Fcb->FirstCluster : 0;
    if (IsDir(Fcb)) {
        Set[1].Stream.DataLength = (ULONGLONG)Fcb->Clusters << Vcb->ClusterShift;
        Set[1].Stream.ValidLength = Set[1].Stream.DataLength;
    } else {
        ULONGLONG Size = (ULONGLONG)Fcb->Header.FileSize.QuadPart;

        Set[1].Stream.DataLength = Size;
        Set[1].Stream.ValidLength = Fcb->ValidOnDisk < Size ? Fcb->ValidOnDisk : Size;
    }
}

/* A new set for the file under Name (the last part of a path). */
VOID
ExfBuildSet(PEXF_FCB Fcb, PCUNICODE_STRING Name, PEXF_ENTRY Set, PULONG Count)
{
    ULONG Chars = Name->Length / sizeof(WCHAR);
    ULONG Names = (Chars + 14) / 15;
    ULONG i;

    RtlZeroMemory(Set, (2 + Names) * sizeof(EXF_ENTRY));
    Set[0].File.Type = EXF_TYPE_FILE;
    Set[0].File.Secondary = (UCHAR)(1 + Names);
    Set[1].Stream.Type = EXF_TYPE_STREAM;
    Set[1].Stream.NameLength = (UCHAR)Chars;
    Set[1].Stream.NameHash = ExfNameHash(Fcb->Vcb, Name->Buffer, Chars);
    for (i = 0; i < Names; i++) {
        ULONG Part = Chars - i * 15 > 15 ? 15 : Chars - i * 15;

        Set[2 + i].Name.Type = EXF_TYPE_NAME;
        RtlCopyMemory(Set[2 + i].Name.Name, Name->Buffer + i * 15, Part * sizeof(WCHAR));
    }
    ExfFillSet(Fcb, Set);
    Set[0].File.Checksum = ExfSetChecksum(Set, 2 + Names);
    *Count = 2 + Names;
}

/* Writes what the file is now into its entries: attributes, times, sizes, first cluster. */
NTSTATUS
ExfUpdateEntry(PEXF_FCB Fcb)
{
    PEXF_VCB Vcb = Fcb->Vcb;
    EXF_ENTRY Set[EXF_MAX_SET];
    NTSTATUS Status;

    if ((Fcb->Flags & (FCB_ROOT | FCB_VOLUME | FCB_DELETED)) || Fcb->Parent == NULL) {
        Fcb->Flags &= ~FCB_DIRTY;
        return STATUS_SUCCESS;
    }
    if (Vcb->Flags & (VCB_READONLY | VCB_GONE)) {
        return STATUS_SUCCESS;
    }

    InterlockedExchange(&Fcb->ValidMoved, 0);
    ExAcquireResourceExclusiveLite(&Vcb->Meta, TRUE);
    Status = ExfDirRead(Fcb->Parent, Fcb->DirOffset, Fcb->SetCount * 32, Set);
    if (NT_SUCCESS(Status)) {
        if (Set[0].Raw[0] != EXF_TYPE_FILE || Set[1].Raw[0] != EXF_TYPE_STREAM) {
            Status = STATUS_FILE_CORRUPT_ERROR;
        } else {
            ExfFillSet(Fcb, Set);
            Set[0].File.Checksum = ExfSetChecksum(Set, Fcb->SetCount);
            Status = ExfDirWrite(Fcb->Parent, Fcb->DirOffset, Fcb->SetCount * 32, Set);
        }
    }
    if (NT_SUCCESS(Status)) {
        Fcb->Flags &= ~FCB_DIRTY;
    }
    ExReleaseResourceLite(&Vcb->Meta);
    return Status;
}
