/*++

Module Name:

    redir.c

Abstract:

    arm!32 (arm32p.h): the x86 files of Windows.

    An x86 process is told the same system directory as any other, system32, and asks for its DLLs
    there; those are this machine's. The x86 files of Windows are in a directory of their own
    (A32_X86_DIRECTORY, beside system32). A file service of the x86 side that names a file of
    system32 gets the file of that name in the directory of x86 files when there is one, and the
    file of system32 otherwise: the x86 DLLs and programs come before this machine's, and
    everything that is the same for both (the registry's files, fonts, national language tables,
    drivers\etc) is in one place.

    WoW64 redirects all of system32 and keeps a list of exceptions; here the list is the directory
    itself, read once at the start of the process. Files in directories below system32 are not
    redirected.

--*/

#include "arm32p.h"

#define A32_NAME_BUCKETS 2048

typedef struct _A32_NAME {
    struct _A32_NAME *Next;
    USHORT Length;                      // bytes
    WCHAR Name[1];                      // upper case
} A32_NAME, *PA32_NAME;

static PA32_NAME A32Names[A32_NAME_BUCKETS];
static WCHAR A32DosSystem32[300], A32NtSystem32[] = L"\\SystemRoot\\system32\\";
static WCHAR A32DosX86[300];
static UNICODE_STRING A32Prefix[2];
static ULONG A32DosX86Bytes;

static
ULONG
A32HashName (
    PCWSTR Name,
    ULONG Bytes
    )
{
    ULONG Hash = 2166136261u;
    ULONG i;

    for (i = 0; i < Bytes / sizeof(WCHAR); i += 1) {
        Hash = (Hash ^ RtlUpcaseUnicodeChar(Name[i])) * 16777619u;
    }

    return Hash % A32_NAME_BUCKETS;
}

static
BOOLEAN
A32HaveName (
    PCWSTR Name,
    ULONG Bytes
    )
{
    PA32_NAME Entry;
    ULONG i;

    for (Entry = A32Names[A32HashName(Name, Bytes)]; Entry != NULL; Entry = Entry->Next) {
        if (Entry->Length != Bytes) {
            continue;
        }
        for (i = 0; i < Bytes / sizeof(WCHAR); i += 1) {
            if (RtlUpcaseUnicodeChar(Name[i]) != Entry->Name[i]) {
                break;
            }
        }
        if (i == Bytes / sizeof(WCHAR)) {
            return TRUE;
        }
    }

    return FALSE;
}

VOID
A32InitRedirection (
    VOID
    )
{
    static UNICODE_STRING Directory = RTL_CONSTANT_STRING(L"\\SystemRoot\\" A32_X86_DIRECTORY);
    OBJECT_ATTRIBUTES Obja;
    IO_STATUS_BLOCK Iosb;
    HANDLE Handle;
    PFILE_NAMES_INFORMATION Info;
    PA32_NAME Entry;
    PUCHAR Buffer;
    ULONG Bucket, Count = 0, i;
    NTSTATUS Status;

    _snwprintf(A32DosSystem32, 299, L"\\??\\%ws\\system32\\", USER_SHARED_DATA->NtSystemRoot);
    _snwprintf(A32DosX86, 299, L"\\??\\%ws\\" A32_X86_DIRECTORY L"\\", USER_SHARED_DATA->NtSystemRoot);
    RtlInitUnicodeString(&A32Prefix[0], A32DosSystem32);
    RtlInitUnicodeString(&A32Prefix[1], A32NtSystem32);
    A32DosX86Bytes = (ULONG)wcslen(A32DosX86) * sizeof(WCHAR);

    InitializeObjectAttributes(&Obja, &Directory, OBJ_CASE_INSENSITIVE, NULL, NULL);
    Status = NtOpenFile(&Handle, FILE_LIST_DIRECTORY | SYNCHRONIZE, &Obja, &Iosb,
                        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                        FILE_SYNCHRONOUS_IO_NONALERT | FILE_DIRECTORY_FILE);
    if (!NT_SUCCESS(Status)) {
        A32Fatal("the directory of x86 files cannot be read", Status);
    }

    Buffer = RtlAllocateHeap(A32Heap, 0, 0x8000);
    if (Buffer == NULL) {
        A32Fatal("no memory for the names of the x86 files", STATUS_NO_MEMORY);
    }

    for (;;) {
        Status = NtQueryDirectoryFile(Handle, NULL, NULL, NULL, &Iosb, Buffer, 0x8000, FileNamesInformation, FALSE,
                                      NULL, FALSE);
        if (!NT_SUCCESS(Status)) {
            break;
        }

        Info = (PFILE_NAMES_INFORMATION)Buffer;
        for (;;) {
            Entry = RtlAllocateHeap(A32Heap, 0, sizeof(A32_NAME) + Info->FileNameLength);
            if (Entry == NULL) {
                A32Fatal("no memory for the names of the x86 files", STATUS_NO_MEMORY);
            }
            Entry->Length = (USHORT)Info->FileNameLength;
            for (i = 0; i < Info->FileNameLength / sizeof(WCHAR); i += 1) {
                Entry->Name[i] = RtlUpcaseUnicodeChar(Info->FileName[i]);
            }
            Bucket = A32HashName(Info->FileName, Info->FileNameLength);
            Entry->Next = A32Names[Bucket];
            A32Names[Bucket] = Entry;
            Count += 1;

            if (Info->NextEntryOffset == 0) {
                break;
            }
            Info = (PFILE_NAMES_INFORMATION)((PUCHAR)Info + Info->NextEntryOffset);
        }
    }

    RtlFreeHeap(A32Heap, 0, Buffer);
    NtClose(Handle);
    A32Log(1, "arm32: %u x86 files in %ws\n", Count, A32DosX86);
}

POBJECT_ATTRIBUTES
A32RedirectFile (
    POBJECT_ATTRIBUTES Attributes,
    POBJECT_ATTRIBUTES Local,
    PUNICODE_STRING LocalName,
    PWCHAR Buffer,
    ULONG BufferBytes
    )

/*++

Routine Description:

    The object attributes to open a file of the x86 side with: Attributes itself, or Local (with
    LocalName, in Buffer) when they name a file of system32 that the directory of x86 files has.

--*/

{
    PUNICODE_STRING Name;
    PCWSTR Rest;
    ULONG RestBytes;
    ULONG i, p;

    if (Attributes == NULL || Attributes->RootDirectory != NULL || Attributes->ObjectName == NULL) {
        return Attributes;
    }

    Name = Attributes->ObjectName;
    for (p = 0; p < 2; p += 1) {
        if (Name->Length > A32Prefix[p].Length && RtlPrefixUnicodeString(&A32Prefix[p], Name, TRUE)) {
            break;
        }
    }
    if (p == 2) {
        return Attributes;
    }

    Rest = Name->Buffer + A32Prefix[p].Length / sizeof(WCHAR);
    RestBytes = Name->Length - A32Prefix[p].Length;
    for (i = 0; i < RestBytes / sizeof(WCHAR); i += 1) {
        if (Rest[i] == L'\\') {
            return Attributes;
        }
    }

    if (!A32HaveName(Rest, RestBytes) || A32DosX86Bytes + RestBytes + sizeof(WCHAR) > BufferBytes) {
        return Attributes;
    }

    RtlCopyMemory(Buffer, A32DosX86, A32DosX86Bytes);
    RtlCopyMemory((PUCHAR)Buffer + A32DosX86Bytes, Rest, RestBytes);
    Buffer[(A32DosX86Bytes + RestBytes) / sizeof(WCHAR)] = 0;
    LocalName->Buffer = Buffer;
    LocalName->Length = (USHORT)(A32DosX86Bytes + RestBytes);
    LocalName->MaximumLength = LocalName->Length + sizeof(WCHAR);
    *Local = *Attributes;
    Local->ObjectName = LocalName;
    return Local;
}
