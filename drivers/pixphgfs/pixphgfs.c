/*++

Module Name:

    pixphgfs.c

Abstract:

    A file system driver for the folders a VMware host shares with its
    guest: they are one drive (Z: unless the value DriveLetter of the
    driver's Parameters key names another), with each shared folder a
    directory at its root.

    The host is asked over the guest call of the hypervisor (halvmw.c of
    the HAL has its description): a request of the host-guest file system is
    the command "f " and a packet on a message channel, the answer "1 " and
    a packet. A packet starts with a number of the request and its
    operation (the answer: the number and a status); a name in a packet is
    its length and its parts in UTF-8 with a zero between them, the name of
    the share first. The operations are those of the first version of the
    protocol, which every host answers: open, read, write, close, the
    search of a directory, attributes, make and remove, rename, the size of
    the volume. One request is under way at a time.

    The driver is a plain one: its device is the file system (no volume is
    mounted), every open of a file has its own context, and nothing is
    cached: reads and writes go to the host as they come, 4 KB a request.
    A file can be mapped (programs run from the drive, Notepad opens its
    files so): the pages of a mapping are read and written by the same
    routines. There are no change notifications, no byte range locks, no
    security descriptors and no short names.

Environment:

    Kernel mode

--*/

#include <ntifs.h>

#define HG_TAG                  'fghP'

#define VMW_MAGIC               0x564D5868
#define VMW_PORT                0x5658
#define VMW_COMMAND_VERSION     10
#define VMW_COMMAND_MESSAGE     30
#define VMW_MESSAGE_OPEN        0
#define VMW_MESSAGE_SEND_SIZE   1
#define VMW_MESSAGE_SEND_DATA   2
#define VMW_MESSAGE_RECEIVE_SIZE 3
#define VMW_MESSAGE_RECEIVE_DATA 4
#define VMW_MESSAGE_RECEIVE_END 5
#define VMW_MESSAGE_CLOSE       6
#define VMW_PROTOCOL_RPCI       0x49435052
#define VMW_OPEN_COOKIE         0x80000000
#define VMW_STATUS_SUCCESS      0x0001
#define VMW_STATUS_RECEIVE      0x0002

#define HGFS_OPEN               0
#define HGFS_READ               1
#define HGFS_WRITE              2
#define HGFS_CLOSE              3
#define HGFS_SEARCH_OPEN        4
#define HGFS_SEARCH_READ        5
#define HGFS_SEARCH_CLOSE       6
#define HGFS_GET_ATTRIBUTES     7
#define HGFS_SET_ATTRIBUTES     8
#define HGFS_CREATE_DIRECTORY   9
#define HGFS_DELETE_FILE        10
#define HGFS_DELETE_DIRECTORY   11
#define HGFS_RENAME             12
#define HGFS_QUERY_VOLUME       13

#define HGFS_PACKET             6144
#define HGFS_CHUNK              4096
#define HGFS_ATTRIBUTES         45              // type, size, four times, permissions
#define HGFS_NAME_MAXIMUM       1024
#define HGFS_ENTRIES_MAXIMUM    8192

#define HGFS_CHANGE_SIZE        0x01
#define HGFS_CHANGE_CREATION    0x02
#define HGFS_CHANGE_ACCESS      0x04
#define HGFS_CHANGE_WRITE       0x08
#define HGFS_CHANGE_PERMISSIONS  0x20

#define HGFS_OPEN_EXISTING      0
#define HGFS_OPEN_EMPTY         1
#define HGFS_OPEN_NEW           3

//
// What the host says of a file.
//

typedef struct _HG_ATTRIBUTES {
    BOOLEAN Directory;
    BOOLEAN ReadOnly;
    ULONGLONG Size;
    LONGLONG Creation;
    LONGLONG Access;
    LONGLONG Write;
    LONGLONG Change;
} HG_ATTRIBUTES, *PHG_ATTRIBUTES;

typedef struct _HG_ENTRY {
    HG_ATTRIBUTES Attributes;
    USHORT NameLength;                          // in bytes
    WCHAR Name[256];
} HG_ENTRY, *PHG_ENTRY;

//
// An open file or directory: the context of its file object.
//

typedef struct _HG_FILE {
    FSRTL_COMMON_FCB_HEADER Header;
    SECTION_OBJECT_POINTERS Sections;
    ERESOURCE Resource;
    ERESOURCE PagingResource;
    BOOLEAN Directory;
    BOOLEAN Root;
    BOOLEAN DeleteOnClose;
    BOOLEAN HandleOpen;
    BOOLEAN HandleWrites;
    ULONG Handle;
    ULONG NameLength;                           // of Name, the name for the host
    UCHAR Name[HGFS_NAME_MAXIMUM + 4];
    USHORT PathLength;                          // of Path, the name here: "\share\..."; in bytes
    WCHAR Path[HGFS_NAME_MAXIMUM + 2];
    USHORT TargetLength;                        // of an open of a target directory: the last part
    WCHAR Target[258];

    //
    // Of a directory: its entries, read at the first query, and where the next query goes on.
    //

    PHG_ENTRY Entries;
    ULONG EntryCount;
    ULONG EntryNext;
    BOOLEAN Listed;
    UNICODE_STRING Pattern;
} HG_FILE, *PHG_FILE;

static PDEVICE_OBJECT HgDevice;
static FAST_MUTEX HgLock;
static ULONG HgNumber;
static UCHAR HgOut[HGFS_PACKET + 16];
static UCHAR HgIn[HGFS_PACKET + 16];
static ULONG HgInLength;
static WCHAR HgLinkName[] = L"\\DosDevices\\Z:";

//
// The guest call: six registers in (x0 to x5), the same six out; x7 names a
// 32-bit port read of an x86 machine, and the read of MDCCSR_EL0 into the
// zero register is what the hypervisor intercepts.
//

#pragma section(".vmcall", read, execute)

__declspec(allocate(".vmcall")) static const ULONG HgCallCode[] = {
    0xAA0003E8,                         // mov x8, x0
    0xA9400500,                         // ldp x0, x1, [x8]
    0xA9410D02,                         // ldp x2, x3, [x8, #16]
    0xA9421504,                         // ldp x4, x5, [x8, #32]
    0xD28001C7,                         // mov x7, #0xE
    0xF2C010C7,                         // movk x7, #0x86, lsl #32
    0xD533011F,                         // mrs xzr, mdccsr_el0
    0xA9000500,                         // stp x0, x1, [x8]
    0xA9010D02,                         // stp x2, x3, [x8, #16]
    0xA9021504,                         // stp x4, x5, [x8, #32]
    0xD65F03C0                          // ret
};

typedef VOID (*HG_CALL)(ULONG64 *Registers);

static BOOLEAN
HgMessage(
    ULONG64 *Registers,
    ULONG Kind,
    ULONG Value,
    ULONG Channel
    )

/*++

Routine Description:

    One call of the message command; the cookies of the channel stay in the
    registers from the call that opened it.

--*/

{
    Registers[0] = VMW_MAGIC;
    Registers[1] = Value;
    Registers[2] = VMW_COMMAND_MESSAGE | (Kind << 16);
    Registers[3] = VMW_PORT | (Channel << 16);
    ((HG_CALL)(ULONG_PTR)HgCallCode)(Registers);
    return (BOOLEAN)((((ULONG)Registers[2] >> 16) & VMW_STATUS_SUCCESS) != 0);
}

static LONG
Hg(
    ULONG Operation,
    ULONG Length
    )

/*++

Routine Description:

    Sends the request whose body is in HgOut (from offset 10: the command
    and the header of the packet are written here) and takes the answer into
    HgIn (its body from offset 10). With HgLock.

Arguments:

    Operation - Supplies the operation.

    Length - Supplies the length of the packet, with its 8 bytes of header.

Return Value:

    The status of the answer, 0 for success; -1 if the host gave none.

--*/

{
    ULONG64 Registers[6];
    ULONG Channel;
    ULONG Offset;
    ULONG Total;
    ULONG Word;
    LONG Result = -1;

    HgNumber += 1;
    HgOut[0] = 'f';
    HgOut[1] = ' ';
    RtlCopyMemory(HgOut + 2, &HgNumber, 4);
    RtlCopyMemory(HgOut + 6, &Operation, 4);
    HgInLength = 0;
    Length += 2;
    Registers[4] = 0;
    Registers[5] = 0;
    if (!HgMessage(Registers, VMW_MESSAGE_OPEN, VMW_PROTOCOL_RPCI | VMW_OPEN_COOKIE, 0)) {
        Registers[4] = 0;
        Registers[5] = 0;
        if (!HgMessage(Registers, VMW_MESSAGE_OPEN, VMW_PROTOCOL_RPCI, 0)) {
            return -1;
        }
    }

    Channel = (ULONG)Registers[3] >> 16;
    if (HgMessage(Registers, VMW_MESSAGE_SEND_SIZE, Length, Channel)) {
        for (Offset = 0; Offset < Length; Offset += 4) {
            Word = 0;
            RtlCopyMemory(&Word, HgOut + Offset, Length - Offset < 4 ? Length - Offset : 4);
            if (!HgMessage(Registers, VMW_MESSAGE_SEND_DATA, Word, Channel)) {
                break;
            }
        }

        if (Offset >= Length && HgMessage(Registers, VMW_MESSAGE_RECEIVE_SIZE, 0, Channel) &&
            ((((ULONG)Registers[2] >> 16) & VMW_STATUS_RECEIVE) != 0)) {

            Total = (ULONG)Registers[1];
            for (Offset = 0; Offset < Total; Offset += 4) {
                if (!HgMessage(Registers, VMW_MESSAGE_RECEIVE_DATA, VMW_STATUS_SUCCESS, Channel)) {
                    break;
                }

                Word = (ULONG)Registers[1];
                if (Offset + 4 <= sizeof(HgIn)) {
                    RtlCopyMemory(HgIn + Offset, &Word, 4);
                }
            }

            if (Offset >= Total) {
                HgMessage(Registers, VMW_MESSAGE_RECEIVE_END, VMW_STATUS_SUCCESS, Channel);
                HgInLength = Total < sizeof(HgIn) ? Total : sizeof(HgIn);
                if (HgInLength >= 10 && HgIn[0] == '1') {
                    RtlCopyMemory(&Result, HgIn + 6, 4);
                }
            }
        }
    }

    HgMessage(Registers, VMW_MESSAGE_CLOSE, 0, Channel);
    return Result;
}

static NTSTATUS
HgStatus(
    LONG Result
    )
{
    switch (Result) {
    case 0: return STATUS_SUCCESS;
    case 1: return STATUS_OBJECT_NAME_NOT_FOUND;
    case 2: return STATUS_INVALID_HANDLE;
    case 3: return STATUS_ACCESS_DENIED;
    case 4: return STATUS_OBJECT_NAME_COLLISION;
    case 5: return STATUS_NOT_A_DIRECTORY;
    case 6: return STATUS_DIRECTORY_NOT_EMPTY;
    case 8: return STATUS_ACCESS_DENIED;
    case 9: return STATUS_OBJECT_NAME_INVALID;
    case 11: return STATUS_SHARING_VIOLATION;
    case 12: return STATUS_DISK_FULL;
    case 13: return STATUS_NOT_SUPPORTED;
    case 14: return STATUS_OBJECT_NAME_INVALID;
    case -1: return STATUS_DEVICE_NOT_READY;
    default: return STATUS_UNSUCCESSFUL;
    }
}

static ULONG
HgPutName(
    PUCHAR To,
    PUCHAR Name,
    ULONG Length
    )
{
    RtlCopyMemory(To, &Length, 4);
    RtlCopyMemory(To + 4, Name, Length);
    To[4 + Length] = 0;
    return 4 + Length + 1;
}

static VOID
HgTakeAttributes(
    PUCHAR From,
    PHG_ATTRIBUTES Attributes
    )
{
    ULONG Type;

    RtlCopyMemory(&Type, From, 4);
    Attributes->Directory = (BOOLEAN)(Type == 1);
    RtlCopyMemory(&Attributes->Size, From + 4, 8);
    RtlCopyMemory(&Attributes->Creation, From + 12, 8);
    RtlCopyMemory(&Attributes->Access, From + 20, 8);
    RtlCopyMemory(&Attributes->Write, From + 28, 8);
    RtlCopyMemory(&Attributes->Change, From + 36, 8);
    Attributes->ReadOnly = (BOOLEAN)((From[44] & 2) == 0);
    if (Attributes->Directory) {
        Attributes->Size = 0;
    }
}

static NTSTATUS
HgGetAttributes(
    PUCHAR Name,
    ULONG NameLength,
    PHG_ATTRIBUTES Attributes
    )
{
    NTSTATUS Status;

    RtlZeroMemory(Attributes, sizeof(HG_ATTRIBUTES));
    if (NameLength == 0) {
        Attributes->Directory = TRUE;
        Attributes->ReadOnly = TRUE;
        return STATUS_SUCCESS;
    }

    ExAcquireFastMutex(&HgLock);
    Status = HgStatus(Hg(HGFS_GET_ATTRIBUTES, 8 + HgPutName(HgOut + 10, Name, NameLength)));
    if (NT_SUCCESS(Status)) {
        if (HgInLength < 10 + HGFS_ATTRIBUTES) {
            Status = STATUS_UNSUCCESSFUL;

        } else {
            HgTakeAttributes(HgIn + 10, Attributes);
        }
    }

    ExReleaseFastMutex(&HgLock);
    return Status;
}

static NTSTATUS
HgSimple(
    ULONG Operation,
    PUCHAR Name,
    ULONG NameLength,
    BOOLEAN Permissions
    )

/*++

Routine Description:

    A request of a name alone: delete a file, remove a directory, or (with
    permissions before the name) make a directory.

--*/

{
    NTSTATUS Status;
    ULONG Offset = 10;

    ExAcquireFastMutex(&HgLock);
    if (Permissions) {
        HgOut[Offset] = 7;
        Offset += 1;
    }

    Status = HgStatus(Hg(Operation, Offset - 2 + HgPutName(HgOut + Offset, Name, NameLength)));
    ExReleaseFastMutex(&HgLock);
    return Status;
}

static NTSTATUS
HgSetAttributes(
    PHG_FILE File,
    UCHAR Changes,
    PHG_ATTRIBUTES Attributes
    )
{
    NTSTATUS Status;
    PUCHAR To;

    ExAcquireFastMutex(&HgLock);
    To = HgOut + 10;
    To[0] = Changes;
    RtlZeroMemory(To + 1, HGFS_ATTRIBUTES);
    RtlCopyMemory(To + 1 + 4, &Attributes->Size, 8);
    RtlCopyMemory(To + 1 + 12, &Attributes->Creation, 8);
    RtlCopyMemory(To + 1 + 20, &Attributes->Access, 8);
    RtlCopyMemory(To + 1 + 28, &Attributes->Write, 8);
    RtlCopyMemory(To + 1 + 36, &Attributes->Change, 8);
    To[1 + 44] = Attributes->ReadOnly ? 4 : 6;
    Status = HgStatus(Hg(HGFS_SET_ATTRIBUTES,
                         8 + 1 + HGFS_ATTRIBUTES + HgPutName(To + 1 + HGFS_ATTRIBUTES, File->Name, File->NameLength)));

    ExReleaseFastMutex(&HgLock);
    return Status;
}

static NTSTATUS
HgOpenHandle(
    PHG_FILE File,
    BOOLEAN Write,
    ULONG How
    )

/*++

Routine Description:

    Opens the file at the host, for reading or for reading and writing.

Arguments:

    File - Supplies the file.

    Write - Supplies whether it is to be written too.

    How - Supplies what the host is to do with a file that is or is not
        there (HGFS_OPEN_*).

--*/

{
    NTSTATUS Status;
    ULONG Mode = Write ? 2 : 0;

    ExAcquireFastMutex(&HgLock);
    RtlCopyMemory(HgOut + 10, &Mode, 4);
    RtlCopyMemory(HgOut + 14, &How, 4);
    HgOut[18] = 6;
    Status = HgStatus(Hg(HGFS_OPEN, 17 + HgPutName(HgOut + 19, File->Name, File->NameLength)));
    if (NT_SUCCESS(Status)) {
        if (HgInLength < 14) {
            Status = STATUS_UNSUCCESSFUL;

        } else {
            RtlCopyMemory(&File->Handle, HgIn + 10, 4);
            File->HandleOpen = TRUE;
            File->HandleWrites = Write;
        }
    }

    ExReleaseFastMutex(&HgLock);
    return Status;
}

static VOID
HgCloseHandle(
    PHG_FILE File
    )
{
    if (File->HandleOpen) {
        ExAcquireFastMutex(&HgLock);
        RtlCopyMemory(HgOut + 10, &File->Handle, 4);
        Hg(HGFS_CLOSE, 12);
        ExReleaseFastMutex(&HgLock);
        File->HandleOpen = FALSE;
    }
}

static NTSTATUS
HgTransfer(
    PHG_FILE File,
    PUCHAR Buffer,
    ULONGLONG Offset,
    ULONG Length,
    BOOLEAN Write,
    PULONG Done
    )

/*++

Routine Description:

    Reads or writes a run of the file at the host, a request of 4 KB at a
    time. A read ends at the end of the file.

--*/

{
    NTSTATUS Status = STATUS_SUCCESS;
    ULONG Count;
    ULONG Got;

    *Done = 0;
    if (!File->HandleOpen || (Write && !File->HandleWrites)) {

        //
        // The file was opened for something else than its data (or to be read): now for this.
        //

        HgCloseHandle(File);
        Status = HgOpenHandle(File, Write, HGFS_OPEN_EXISTING);
        if (!NT_SUCCESS(Status) && Write) {
            return Status;
        }

        if (!NT_SUCCESS(Status)) {
            return Status;
        }
    }

    while (*Done < Length) {
        Count = Length - *Done < HGFS_CHUNK ? Length - *Done : HGFS_CHUNK;
        ExAcquireFastMutex(&HgLock);
        RtlCopyMemory(HgOut + 10, &File->Handle, 4);
        if (Write) {
            HgOut[14] = 0;
            RtlCopyMemory(HgOut + 15, &Offset, 8);
            RtlCopyMemory(HgOut + 23, &Count, 4);
            RtlCopyMemory(HgOut + 27, Buffer + *Done, Count);
            Status = HgStatus(Hg(HGFS_WRITE, 25 + Count));
            Got = 0;
            if (NT_SUCCESS(Status) && HgInLength >= 14) {
                RtlCopyMemory(&Got, HgIn + 10, 4);
            }

        } else {
            RtlCopyMemory(HgOut + 14, &Offset, 8);
            RtlCopyMemory(HgOut + 22, &Count, 4);
            Status = HgStatus(Hg(HGFS_READ, 24));
            Got = 0;
            if (NT_SUCCESS(Status) && HgInLength >= 14) {
                RtlCopyMemory(&Got, HgIn + 10, 4);
                if (Got > Count || 14 + Got > HgInLength) {
                    Got = 0;
                    Status = STATUS_UNSUCCESSFUL;

                } else {
                    RtlCopyMemory(Buffer + *Done, HgIn + 14, Got);
                }
            }
        }

        ExReleaseFastMutex(&HgLock);
        if (!NT_SUCCESS(Status) || Got == 0) {
            break;
        }

        *Done += Got;
        Offset += Got;
        if (Got < Count) {
            break;
        }
    }

    return Status;
}

//
// Names: UTF-16 here, UTF-8 at the host.
//

static ULONG
HgToUtf8(
    PWCHAR From,
    ULONG Count,
    PUCHAR To,
    ULONG Room
    )
{
    ULONG Length = 0;
    ULONG Index;
    ULONG Code;

    for (Index = 0; Index < Count; Index += 1) {
        Code = From[Index];
        if (Code >= 0xD800 && Code < 0xDC00 && Index + 1 < Count && From[Index + 1] >= 0xDC00 && From[Index + 1] < 0xE000) {
            Code = 0x10000 + ((Code - 0xD800) << 10) + (From[Index + 1] - 0xDC00);
            Index += 1;
        }

        if (Length + 4 > Room) {
            return 0xFFFFFFFF;
        }

        if (Code < 0x80) {
            To[Length++] = (UCHAR)Code;

        } else if (Code < 0x800) {
            To[Length++] = (UCHAR)(0xC0 | (Code >> 6));
            To[Length++] = (UCHAR)(0x80 | (Code & 0x3F));

        } else if (Code < 0x10000) {
            To[Length++] = (UCHAR)(0xE0 | (Code >> 12));
            To[Length++] = (UCHAR)(0x80 | ((Code >> 6) & 0x3F));
            To[Length++] = (UCHAR)(0x80 | (Code & 0x3F));

        } else {
            To[Length++] = (UCHAR)(0xF0 | (Code >> 18));
            To[Length++] = (UCHAR)(0x80 | ((Code >> 12) & 0x3F));
            To[Length++] = (UCHAR)(0x80 | ((Code >> 6) & 0x3F));
            To[Length++] = (UCHAR)(0x80 | (Code & 0x3F));
        }
    }

    return Length;
}

static ULONG
HgFromUtf8(
    PUCHAR From,
    ULONG Count,
    PWCHAR To,
    ULONG Room
    )
{
    ULONG Length = 0;
    ULONG Index = 0;
    ULONG Code;
    ULONG More;

    while (Index < Count && Length + 2 <= Room) {
        Code = From[Index++];
        More = Code >= 0xF0 ? 3 : Code >= 0xE0 ? 2 : Code >= 0xC0 ? 1 : 0;
        if (More != 0) {
            Code &= 0x3F >> More;
        }

        while (More != 0 && Index < Count) {
            Code = (Code << 6) | (From[Index++] & 0x3F);
            More -= 1;
        }

        if (Code >= 0x10000) {
            Code -= 0x10000;
            To[Length++] = (WCHAR)(0xD800 + (Code >> 10));
            To[Length++] = (WCHAR)(0xDC00 + (Code & 0x3FF));

        } else {
            To[Length++] = (WCHAR)Code;
        }
    }

    return Length;
}

static NTSTATUS
HgSetPath(
    PHG_FILE File,
    PWCHAR Path,
    ULONG Count
    )

/*++

Routine Description:

    Gives a file its name: here ("\share\directory\file", no backslash at
    the end; the root is the empty name) and for the host (the parts in
    UTF-8 with a zero between them).

--*/

{
    ULONG Length;
    ULONG Index;

    while (Count != 0 && Path[Count - 1] == L'\\') {
        Count -= 1;
    }

    while (Count != 0 && Path[0] == L'\\') {
        Path += 1;
        Count -= 1;
    }

    if (Count > HGFS_NAME_MAXIMUM / 2) {
        return STATUS_OBJECT_NAME_INVALID;
    }

    for (Index = 0; Index < Count; Index += 1) {
        if (Path[Index] == L':' || Path[Index] == L'*' || Path[Index] == L'?' || Path[Index] == L'"' ||
            Path[Index] == L'<' || Path[Index] == L'>' || Path[Index] == L'|' ||
            (Path[Index] == L'\\' && Index + 1 < Count && Path[Index + 1] == L'\\')) {

            return STATUS_OBJECT_NAME_INVALID;
        }
    }

    File->Path[0] = L'\\';
    RtlCopyMemory(&File->Path[1], Path, Count * sizeof(WCHAR));
    File->PathLength = (USHORT)(Count == 0 ? 0 : (Count + 1) * sizeof(WCHAR));
    Length = HgToUtf8(Path, Count, File->Name, HGFS_NAME_MAXIMUM);
    if (Length == 0xFFFFFFFF) {
        return STATUS_OBJECT_NAME_INVALID;
    }

    for (Index = 0; Index < Length; Index += 1) {
        if (File->Name[Index] == '\\') {
            File->Name[Index] = 0;
        }
    }

    File->Name[Length] = 0;
    File->NameLength = Length;
    File->Root = (BOOLEAN)(Count == 0);
    return STATUS_SUCCESS;
}

static VOID
HgSetSizes(
    PHG_FILE File,
    ULONGLONG Size
    )
{
    File->Header.FileSize.QuadPart = Size;
    File->Header.ValidDataLength.QuadPart = Size;
    File->Header.AllocationSize.QuadPart = (Size + 0xFFF) & ~(ULONGLONG)0xFFF;
}

static VOID
HgFreeFile(
    PHG_FILE File
    )
{
    if (File->Entries != NULL) {
        ExFreePool(File->Entries);
    }

    if (File->Pattern.Buffer != NULL) {
        ExFreePool(File->Pattern.Buffer);
    }

    ExDeleteResourceLite(&File->Resource);
    ExDeleteResourceLite(&File->PagingResource);
    ExFreePool(File);
}

static NTSTATUS
HgComplete(
    PIRP Irp,
    NTSTATUS Status,
    ULONG_PTR Information
    )
{
    Irp->IoStatus.Status = Status;
    Irp->IoStatus.Information = Information;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return Status;
}

//
// Create.
//

static NTSTATUS
HgCreate(
    PDEVICE_OBJECT DeviceObject,
    PIRP Irp
    )
{
    PIO_STACK_LOCATION Stack = IoGetCurrentIrpStackLocation(Irp);
    PFILE_OBJECT FileObject = Stack->FileObject;
    PHG_FILE Related = FileObject->RelatedFileObject != NULL ? FileObject->RelatedFileObject->FsContext : NULL;
    ULONG Options = Stack->Parameters.Create.Options;
    ULONG Disposition = Options >> 24;
    ACCESS_MASK Access = Stack->Parameters.Create.SecurityContext->DesiredAccess;
    HG_ATTRIBUTES Attributes;
    ULONG_PTR Information = FILE_OPENED;
    BOOLEAN Exists;
    BOOLEAN Write;
    BOOLEAN Data;
    PHG_FILE File;
    PWCHAR Path;
    ULONG Count;
    ULONG Last;
    NTSTATUS Status;

    File = ExAllocatePoolWithTag(NonPagedPool, sizeof(HG_FILE), HG_TAG);
    if (File == NULL) {
        return HgComplete(Irp, STATUS_INSUFFICIENT_RESOURCES, 0);
    }

    RtlZeroMemory(File, sizeof(HG_FILE));
    ExInitializeResourceLite(&File->Resource);
    ExInitializeResourceLite(&File->PagingResource);
    File->Header.NodeTypeCode = 0x4847;
    File->Header.NodeByteSize = sizeof(HG_FILE);
    File->Header.IsFastIoPossible = FastIoIsNotPossible;
    File->Header.Resource = &File->Resource;
    File->Header.PagingIoResource = &File->PagingResource;

    //
    // The whole name: that of the related file, if there is one, and the name given.
    //

    Count = FileObject->FileName.Length / sizeof(WCHAR);
    Path = ExAllocatePoolWithTag(PagedPool, (HGFS_NAME_MAXIMUM + Count + 4) * sizeof(WCHAR), HG_TAG);
    if (Path == NULL) {
        HgFreeFile(File);
        return HgComplete(Irp, STATUS_INSUFFICIENT_RESOURCES, 0);
    }

    Last = 0;
    if (Related != NULL) {
        RtlCopyMemory(Path, Related->Path, Related->PathLength);
        Last = Related->PathLength / sizeof(WCHAR);
    }

    if (Count != 0) {
        if (Last == 0 || FileObject->FileName.Buffer[0] != L'\\') {
            Path[Last++] = L'\\';
        }

        RtlCopyMemory(&Path[Last], FileObject->FileName.Buffer, Count * sizeof(WCHAR));
        Last += Count;
    }

    Count = Last;
    while (Count != 0 && Path[Count - 1] == L'\\') {
        Count -= 1;
    }

    if (Stack->Flags & SL_OPEN_TARGET_DIRECTORY) {

        //
        // The directory a name is in, for a rename: the last part is kept, and whether it is there.
        //

        for (Last = Count; Last != 0 && Path[Last - 1] != L'\\'; Last -= 1) {
        }

        if (Count - Last == 0 || Count - Last > 255) {
            Status = STATUS_OBJECT_NAME_INVALID;

        } else {
            Status = HgSetPath(File, Path, Count);
            if (NT_SUCCESS(Status)) {
                Information = NT_SUCCESS(HgGetAttributes(File->Name, File->NameLength, &Attributes)) ?
                              FILE_EXISTS : FILE_DOES_NOT_EXIST;

                File->TargetLength = (USHORT)((Count - Last) * sizeof(WCHAR));
                RtlCopyMemory(File->Target, &Path[Last], File->TargetLength);
                Status = HgSetPath(File, Path, Last);
            }

            if (NT_SUCCESS(Status)) {
                Status = HgGetAttributes(File->Name, File->NameLength, &Attributes);
                if (NT_SUCCESS(Status) && !Attributes.Directory) {
                    Status = STATUS_OBJECT_PATH_NOT_FOUND;
                }
            }
        }

        ExFreePool(Path);
        if (!NT_SUCCESS(Status)) {
            HgFreeFile(File);
            return HgComplete(Irp, Status, 0);
        }

        File->Directory = TRUE;
        FileObject->FsContext = File;
        return HgComplete(Irp, STATUS_SUCCESS, Information);
    }

    Status = HgSetPath(File, Path, Count);
    ExFreePool(Path);
    if (!NT_SUCCESS(Status)) {
        HgFreeFile(File);
        return HgComplete(Irp, Status, 0);
    }

    Status = HgGetAttributes(File->Name, File->NameLength, &Attributes);
    Exists = (BOOLEAN)NT_SUCCESS(Status);
    if (!Exists && Status != STATUS_OBJECT_NAME_NOT_FOUND) {
        HgFreeFile(File);
        return HgComplete(Irp, Status, 0);
    }

    Status = STATUS_SUCCESS;
    Write = (BOOLEAN)((Access & (FILE_WRITE_DATA | FILE_APPEND_DATA)) != 0);
    Data = (BOOLEAN)((Access & (FILE_READ_DATA | FILE_WRITE_DATA | FILE_APPEND_DATA | FILE_EXECUTE)) != 0);
    if (Exists) {
        if (Disposition == FILE_CREATE) {
            Status = STATUS_OBJECT_NAME_COLLISION;

        } else if (Attributes.Directory) {
            if (Options & FILE_NON_DIRECTORY_FILE) {
                Status = STATUS_FILE_IS_A_DIRECTORY;

            } else if (Disposition == FILE_SUPERSEDE || Disposition == FILE_OVERWRITE ||
                       Disposition == FILE_OVERWRITE_IF) {

                Status = STATUS_OBJECT_NAME_COLLISION;
            }

            File->Directory = TRUE;

        } else if (Options & FILE_DIRECTORY_FILE) {
            Status = STATUS_NOT_A_DIRECTORY;

        } else if (Attributes.ReadOnly &&
                   (Write || Disposition == FILE_SUPERSEDE || Disposition == FILE_OVERWRITE ||
                    Disposition == FILE_OVERWRITE_IF || (Options & FILE_DELETE_ON_CLOSE))) {

            //
            // A read-only file is not written, emptied or deleted. (The host would delete one: there
            // that is a matter of its directory.)
            //

            Status = (Options & FILE_DELETE_ON_CLOSE) ? STATUS_CANNOT_DELETE : STATUS_ACCESS_DENIED;

        } else if (Disposition == FILE_SUPERSEDE || Disposition == FILE_OVERWRITE || Disposition == FILE_OVERWRITE_IF) {
            Status = HgOpenHandle(File, TRUE, HGFS_OPEN_EMPTY);
            Attributes.Size = 0;
            Information = Disposition == FILE_SUPERSEDE ? FILE_SUPERSEDED : FILE_OVERWRITTEN;

        } else if (Data) {
            Status = HgOpenHandle(File, Write, HGFS_OPEN_EXISTING);
        }

    } else if (Disposition == FILE_OPEN || Disposition == FILE_OVERWRITE) {
        Status = STATUS_OBJECT_NAME_NOT_FOUND;

    } else if (File->Root) {
        Status = STATUS_ACCESS_DENIED;

    } else if (Options & FILE_DIRECTORY_FILE) {
        Status = HgSimple(HGFS_CREATE_DIRECTORY, File->Name, File->NameLength, TRUE);
        File->Directory = TRUE;
        Information = FILE_CREATED;

    } else {
        Status = HgOpenHandle(File, TRUE, HGFS_OPEN_NEW);
        Information = FILE_CREATED;
    }

    if (!NT_SUCCESS(Status)) {
        HgFreeFile(File);
        return HgComplete(Irp, Status, 0);
    }

    if ((Options & FILE_DELETE_ON_CLOSE) && !File->Root) {
        File->DeleteOnClose = TRUE;
    }

    HgSetSizes(File, File->Directory ? 0 : Attributes.Size);
    FileObject->FsContext = File;
    if (!File->Directory) {
        FileObject->SectionObjectPointer = &File->Sections;
    }

    return HgComplete(Irp, STATUS_SUCCESS, Information);
}

static NTSTATUS
HgCleanup(
    PDEVICE_OBJECT DeviceObject,
    PIRP Irp
    )
{
    PHG_FILE File = IoGetCurrentIrpStackLocation(Irp)->FileObject->FsContext;

    //
    // The last handle of the file is closed: a file to be deleted goes now (its pages in memory
    // first, if it was mapped).
    //

    if (File != NULL && File->DeleteOnClose) {
        if (!File->Directory) {
            MmFlushImageSection(&File->Sections, MmFlushForDelete);
            HgCloseHandle(File);
        }

        HgSimple(File->Directory ? HGFS_DELETE_DIRECTORY : HGFS_DELETE_FILE, File->Name, File->NameLength, FALSE);
        File->DeleteOnClose = FALSE;
    }

    return HgComplete(Irp, STATUS_SUCCESS, 0);
}

static NTSTATUS
HgClose(
    PDEVICE_OBJECT DeviceObject,
    PIRP Irp
    )
{
    PFILE_OBJECT FileObject = IoGetCurrentIrpStackLocation(Irp)->FileObject;
    PHG_FILE File = FileObject->FsContext;

    if (File != NULL) {
        HgCloseHandle(File);
        FileObject->FsContext = NULL;
        HgFreeFile(File);
    }

    return HgComplete(Irp, STATUS_SUCCESS, 0);
}

//
// Read and write.
//

static NTSTATUS
HgReadWrite(
    PDEVICE_OBJECT DeviceObject,
    PIRP Irp
    )
{
    PIO_STACK_LOCATION Stack = IoGetCurrentIrpStackLocation(Irp);
    PFILE_OBJECT FileObject = Stack->FileObject;
    PHG_FILE File = FileObject->FsContext;
    BOOLEAN Write = (BOOLEAN)(Stack->MajorFunction == IRP_MJ_WRITE);
    BOOLEAN Paging = (BOOLEAN)((Irp->Flags & IRP_PAGING_IO) != 0);
    ULONG Length = Write ? Stack->Parameters.Write.Length : Stack->Parameters.Read.Length;
    LARGE_INTEGER Offset = Write ? Stack->Parameters.Write.ByteOffset : Stack->Parameters.Read.ByteOffset;
    HG_ATTRIBUTES Attributes;
    PUCHAR Buffer;
    ULONG Done = 0;
    NTSTATUS Status;

    if (File == NULL || File->Directory) {
        return HgComplete(Irp, STATUS_INVALID_DEVICE_REQUEST, 0);
    }

    if (Length == 0) {
        return HgComplete(Irp, STATUS_SUCCESS, 0);
    }

    if (Irp->MdlAddress == NULL) {
        return HgComplete(Irp, STATUS_INVALID_USER_BUFFER, 0);
    }

    Buffer = MmGetSystemAddressForMdlSafe(Irp->MdlAddress, NormalPagePriority);
    if (Buffer == NULL) {
        return HgComplete(Irp, STATUS_INSUFFICIENT_RESOURCES, 0);
    }

    if (!Paging) {

        //
        // At the file's position, or (a write) at its end.
        //

        if (Offset.LowPart == FILE_USE_FILE_POINTER_POSITION && Offset.HighPart == -1) {
            Offset = FileObject->CurrentByteOffset;

        } else if (Write && Offset.LowPart == FILE_WRITE_TO_END_OF_FILE && Offset.HighPart == -1) {
            Status = HgGetAttributes(File->Name, File->NameLength, &Attributes);
            if (!NT_SUCCESS(Status)) {
                return HgComplete(Irp, Status, 0);
            }

            Offset.QuadPart = Attributes.Size;
        }

    } else if (Write) {

        //
        // The pages of a mapping do not make the file longer.
        //

        if (Offset.QuadPart >= File->Header.FileSize.QuadPart) {
            return HgComplete(Irp, STATUS_SUCCESS, Length);
        }

        if ((ULONGLONG)Offset.QuadPart + Length > (ULONGLONG)File->Header.FileSize.QuadPart) {
            Length = (ULONG)(File->Header.FileSize.QuadPart - Offset.QuadPart);
        }
    }

    Status = HgTransfer(File, Buffer, Offset.QuadPart, Length, Write, &Done);
    if (NT_SUCCESS(Status)) {
        if (!Write && Done == 0) {
            Status = STATUS_END_OF_FILE;

        } else if (!Write && Paging && Done < Length) {
            RtlZeroMemory(Buffer + Done, Length - Done);
        }

        if (!Paging) {
            if (FileObject->Flags & FO_SYNCHRONOUS_IO) {
                FileObject->CurrentByteOffset.QuadPart = Offset.QuadPart + Done;
            }

            if (Write && (ULONGLONG)Offset.QuadPart + Done > (ULONGLONG)File->Header.FileSize.QuadPart) {
                HgSetSizes(File, Offset.QuadPart + Done);
            }
        }
    }

    return HgComplete(Irp, Status, NT_SUCCESS(Status) ? Done : 0);
}

//
// Information.
//

static ULONG
HgFileAttributes(
    PHG_ATTRIBUTES Attributes
    )
{
    ULONG Value = Attributes->Directory ? FILE_ATTRIBUTE_DIRECTORY : 0;

    if (Attributes->ReadOnly && !Attributes->Directory) {
        Value |= FILE_ATTRIBUTE_READONLY;
    }

    return Value != 0 ? Value : FILE_ATTRIBUTE_NORMAL;
}

static NTSTATUS
HgQueryInformation(
    PDEVICE_OBJECT DeviceObject,
    PIRP Irp
    )
{
    PIO_STACK_LOCATION Stack = IoGetCurrentIrpStackLocation(Irp);
    PFILE_OBJECT FileObject = Stack->FileObject;
    PHG_FILE File = FileObject->FsContext;
    ULONG Length = Stack->Parameters.QueryFile.Length;
    PVOID Buffer = Irp->AssociatedIrp.SystemBuffer;
    HG_ATTRIBUTES Attributes;
    FILE_BASIC_INFORMATION Basic;
    FILE_STANDARD_INFORMATION Standard;
    PFILE_ALL_INFORMATION All;
    PFILE_NAME_INFORMATION Name;
    PFILE_NETWORK_OPEN_INFORMATION Network;
    ULONG Room;
    NTSTATUS Status;

    if (File == NULL) {
        return HgComplete(Irp, STATUS_INVALID_DEVICE_REQUEST, 0);
    }

    Status = HgGetAttributes(File->Name, File->NameLength, &Attributes);
    if (!NT_SUCCESS(Status)) {
        return HgComplete(Irp, Status, 0);
    }

    Basic.CreationTime.QuadPart = Attributes.Creation;
    Basic.LastAccessTime.QuadPart = Attributes.Access;
    Basic.LastWriteTime.QuadPart = Attributes.Write;
    Basic.ChangeTime.QuadPart = Attributes.Change;
    Basic.FileAttributes = HgFileAttributes(&Attributes);
    Standard.AllocationSize.QuadPart = (Attributes.Size + 0xFFF) & ~(ULONGLONG)0xFFF;
    Standard.EndOfFile.QuadPart = Attributes.Size;
    Standard.NumberOfLinks = 1;
    Standard.DeletePending = File->DeleteOnClose;
    Standard.Directory = Attributes.Directory;
    switch (Stack->Parameters.QueryFile.FileInformationClass) {
    case FileBasicInformation:
        if (Length < sizeof(Basic)) {
            return HgComplete(Irp, STATUS_INFO_LENGTH_MISMATCH, 0);
        }

        RtlCopyMemory(Buffer, &Basic, sizeof(Basic));
        return HgComplete(Irp, STATUS_SUCCESS, sizeof(Basic));

    case FileStandardInformation:
        if (Length < sizeof(Standard)) {
            return HgComplete(Irp, STATUS_INFO_LENGTH_MISMATCH, 0);
        }

        RtlCopyMemory(Buffer, &Standard, sizeof(Standard));
        return HgComplete(Irp, STATUS_SUCCESS, sizeof(Standard));

    case FileInternalInformation:
        if (Length < sizeof(FILE_INTERNAL_INFORMATION)) {
            return HgComplete(Irp, STATUS_INFO_LENGTH_MISMATCH, 0);
        }

        ((PFILE_INTERNAL_INFORMATION)Buffer)->IndexNumber.QuadPart = 0;
        return HgComplete(Irp, STATUS_SUCCESS, sizeof(FILE_INTERNAL_INFORMATION));

    case FileEaInformation:
        if (Length < sizeof(FILE_EA_INFORMATION)) {
            return HgComplete(Irp, STATUS_INFO_LENGTH_MISMATCH, 0);
        }

        ((PFILE_EA_INFORMATION)Buffer)->EaSize = 0;
        return HgComplete(Irp, STATUS_SUCCESS, sizeof(FILE_EA_INFORMATION));

    case FilePositionInformation:
        if (Length < sizeof(FILE_POSITION_INFORMATION)) {
            return HgComplete(Irp, STATUS_INFO_LENGTH_MISMATCH, 0);
        }

        ((PFILE_POSITION_INFORMATION)Buffer)->CurrentByteOffset = FileObject->CurrentByteOffset;
        return HgComplete(Irp, STATUS_SUCCESS, sizeof(FILE_POSITION_INFORMATION));

    case FileAttributeTagInformation:
        if (Length < sizeof(FILE_ATTRIBUTE_TAG_INFORMATION)) {
            return HgComplete(Irp, STATUS_INFO_LENGTH_MISMATCH, 0);
        }

        ((PFILE_ATTRIBUTE_TAG_INFORMATION)Buffer)->FileAttributes = Basic.FileAttributes;
        ((PFILE_ATTRIBUTE_TAG_INFORMATION)Buffer)->ReparseTag = 0;
        return HgComplete(Irp, STATUS_SUCCESS, sizeof(FILE_ATTRIBUTE_TAG_INFORMATION));

    case FileNetworkOpenInformation:
        if (Length < sizeof(FILE_NETWORK_OPEN_INFORMATION)) {
            return HgComplete(Irp, STATUS_INFO_LENGTH_MISMATCH, 0);
        }

        Network = Buffer;
        Network->CreationTime = Basic.CreationTime;
        Network->LastAccessTime = Basic.LastAccessTime;
        Network->LastWriteTime = Basic.LastWriteTime;
        Network->ChangeTime = Basic.ChangeTime;
        Network->AllocationSize = Standard.AllocationSize;
        Network->EndOfFile = Standard.EndOfFile;
        Network->FileAttributes = Basic.FileAttributes;
        return HgComplete(Irp, STATUS_SUCCESS, sizeof(FILE_NETWORK_OPEN_INFORMATION));

    case FileNameInformation:
        if (Length < FIELD_OFFSET(FILE_NAME_INFORMATION, FileName) + sizeof(WCHAR)) {
            return HgComplete(Irp, STATUS_INFO_LENGTH_MISMATCH, 0);
        }

        Name = Buffer;
        Room = Length - FIELD_OFFSET(FILE_NAME_INFORMATION, FileName);
        Name->FileNameLength = File->PathLength != 0 ? File->PathLength : sizeof(WCHAR);
        if (Room > Name->FileNameLength) {
            Room = Name->FileNameLength;
        }

        RtlCopyMemory(Name->FileName, File->PathLength != 0 ? File->Path : L"\\", Room);
        return HgComplete(Irp, Room < Name->FileNameLength ? STATUS_BUFFER_OVERFLOW : STATUS_SUCCESS,
                          FIELD_OFFSET(FILE_NAME_INFORMATION, FileName) + Room);

    case FileAllInformation:
        if (Length < FIELD_OFFSET(FILE_ALL_INFORMATION, NameInformation.FileName) + sizeof(WCHAR)) {
            return HgComplete(Irp, STATUS_INFO_LENGTH_MISMATCH, 0);
        }

        All = Buffer;
        RtlZeroMemory(All, FIELD_OFFSET(FILE_ALL_INFORMATION, NameInformation.FileName));
        All->BasicInformation = Basic;
        All->StandardInformation = Standard;
        All->PositionInformation.CurrentByteOffset = FileObject->CurrentByteOffset;
        Room = Length - FIELD_OFFSET(FILE_ALL_INFORMATION, NameInformation.FileName);
        All->NameInformation.FileNameLength = File->PathLength != 0 ? File->PathLength : sizeof(WCHAR);
        if (Room > All->NameInformation.FileNameLength) {
            Room = All->NameInformation.FileNameLength;
        }

        RtlCopyMemory(All->NameInformation.FileName, File->PathLength != 0 ? File->Path : L"\\", Room);
        return HgComplete(Irp, Room < All->NameInformation.FileNameLength ? STATUS_BUFFER_OVERFLOW : STATUS_SUCCESS,
                          FIELD_OFFSET(FILE_ALL_INFORMATION, NameInformation.FileName) + Room);

    default:
        return HgComplete(Irp, STATUS_INVALID_INFO_CLASS, 0);
    }
}

static NTSTATUS
HgRename(
    PHG_FILE File,
    PIO_STACK_LOCATION Stack,
    PFILE_RENAME_INFORMATION Rename
    )

/*++

Routine Description:

    Gives the file another name: one in the directory it is in, or (with
    the file object of a target directory, which the I/O system opened for
    a name with a path) one in that directory.

--*/

{
    PHG_FILE Target = Stack->Parameters.SetFile.FileObject != NULL ?
                      Stack->Parameters.SetFile.FileObject->FsContext : NULL;

    HG_ATTRIBUTES Attributes;
    UNICODE_STRING OldName;
    UNICODE_STRING NewName;
    PHG_FILE New;
    PWCHAR Path;
    ULONG Count;
    NTSTATUS Status;

    if (File->Root || File->NameLength == 0) {
        return STATUS_ACCESS_DENIED;
    }

    New = ExAllocatePoolWithTag(PagedPool, sizeof(HG_FILE) + (HGFS_NAME_MAXIMUM + 300) * sizeof(WCHAR), HG_TAG);
    if (New == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    Path = (PWCHAR)(New + 1);
    if (Target != NULL) {
        Count = Target->PathLength / sizeof(WCHAR);
        RtlCopyMemory(Path, Target->Path, Target->PathLength);
        Path[Count++] = L'\\';
        RtlCopyMemory(&Path[Count], Target->Target, Target->TargetLength);
        Count += Target->TargetLength / sizeof(WCHAR);

    } else {

        //
        // A name alone: in the directory of the file.
        //

        if (Rename->FileNameLength == 0 || Rename->FileNameLength > 255 * sizeof(WCHAR)) {
            ExFreePool(New);
            return STATUS_OBJECT_NAME_INVALID;
        }

        for (Count = File->PathLength / sizeof(WCHAR); Count != 0 && File->Path[Count - 1] != L'\\'; Count -= 1) {
        }

        RtlCopyMemory(Path, File->Path, Count * sizeof(WCHAR));
        RtlCopyMemory(&Path[Count], Rename->FileName, Rename->FileNameLength);
        Count += Rename->FileNameLength / sizeof(WCHAR);
    }

    Status = HgSetPath(New, Path, Count);
    OldName.Buffer = File->Path;
    OldName.Length = OldName.MaximumLength = File->PathLength;
    NewName.Buffer = New->Path;
    NewName.Length = NewName.MaximumLength = New->PathLength;
    if (NT_SUCCESS(Status) && !RtlEqualUnicodeString(&OldName, &NewName, TRUE) &&
        NT_SUCCESS(HgGetAttributes(New->Name, New->NameLength, &Attributes))) {

        //
        // A file of the new name is replaced only if that is asked for, and if it is neither
        // read-only nor a directory. (A name that differs from the old one in case alone is the
        // file itself.)
        //

        if (!Rename->ReplaceIfExists) {
            Status = STATUS_OBJECT_NAME_COLLISION;

        } else if (Attributes.ReadOnly || Attributes.Directory) {
            Status = STATUS_ACCESS_DENIED;
        }
    }

    if (NT_SUCCESS(Status)) {

        //
        // The host renames a file by its name: one that is open there is closed for it, and opened
        // again when it is next read or written.
        //

        HgCloseHandle(File);
        ExAcquireFastMutex(&HgLock);
        Count = HgPutName(HgOut + 10, File->Name, File->NameLength);
        Count += HgPutName(HgOut + 10 + Count, New->Name, New->NameLength);
        Status = HgStatus(Hg(HGFS_RENAME, 8 + Count));
        ExReleaseFastMutex(&HgLock);
        if (NT_SUCCESS(Status)) {
            RtlCopyMemory(File->Name, New->Name, New->NameLength + 1);
            File->NameLength = New->NameLength;
            RtlCopyMemory(File->Path, New->Path, New->PathLength);
            File->PathLength = New->PathLength;
        }
    }

    ExFreePool(New);
    return Status;
}

static NTSTATUS
HgSetInformation(
    PDEVICE_OBJECT DeviceObject,
    PIRP Irp
    )
{
    PIO_STACK_LOCATION Stack = IoGetCurrentIrpStackLocation(Irp);
    PFILE_OBJECT FileObject = Stack->FileObject;
    PHG_FILE File = FileObject->FsContext;
    ULONG Length = Stack->Parameters.SetFile.Length;
    PVOID Buffer = Irp->AssociatedIrp.SystemBuffer;
    PFILE_BASIC_INFORMATION Basic;
    HG_ATTRIBUTES Attributes;
    LARGE_INTEGER Size;
    UCHAR Changes;
    NTSTATUS Status;

    if (File == NULL) {
        return HgComplete(Irp, STATUS_INVALID_DEVICE_REQUEST, 0);
    }

    switch (Stack->Parameters.SetFile.FileInformationClass) {
    case FileBasicInformation:
        if (Length < sizeof(FILE_BASIC_INFORMATION)) {
            return HgComplete(Irp, STATUS_INFO_LENGTH_MISMATCH, 0);
        }

        //
        // The times that are given (a time of zero or of -1 is not).
        //

        Basic = Buffer;
        RtlZeroMemory(&Attributes, sizeof(Attributes));
        Changes = 0;
        if (Basic->CreationTime.QuadPart != 0 && Basic->CreationTime.QuadPart != -1) {
            Attributes.Creation = Basic->CreationTime.QuadPart;
            Changes |= HGFS_CHANGE_CREATION;
        }

        if (Basic->LastAccessTime.QuadPart != 0 && Basic->LastAccessTime.QuadPart != -1) {
            Attributes.Access = Basic->LastAccessTime.QuadPart;
            Changes |= HGFS_CHANGE_ACCESS;
        }

        if (Basic->LastWriteTime.QuadPart != 0 && Basic->LastWriteTime.QuadPart != -1) {
            Attributes.Write = Basic->LastWriteTime.QuadPart;
            Changes |= HGFS_CHANGE_WRITE;
        }

        //
        // The read-only attribute is the owner's permission to write at the host.
        //

        if (Basic->FileAttributes != 0 && !File->Directory) {
            Attributes.ReadOnly = (BOOLEAN)((Basic->FileAttributes & FILE_ATTRIBUTE_READONLY) != 0);
            Changes |= HGFS_CHANGE_PERMISSIONS;
        }

        Status = STATUS_SUCCESS;
        if (Changes != 0 && !File->Root) {
            Status = HgSetAttributes(File, Changes, &Attributes);
        }

        return HgComplete(Irp, Status, 0);

    case FileDispositionInformation:
        if (Length < sizeof(FILE_DISPOSITION_INFORMATION)) {
            return HgComplete(Irp, STATUS_INFO_LENGTH_MISMATCH, 0);
        }

        if (File->Root || File->NameLength == 0) {
            return HgComplete(Irp, STATUS_ACCESS_DENIED, 0);
        }

        if (((PFILE_DISPOSITION_INFORMATION)Buffer)->DeleteFile && !File->Directory) {
            if (!MmFlushImageSection(&File->Sections, MmFlushForDelete)) {
                return HgComplete(Irp, STATUS_CANNOT_DELETE, 0);
            }

            //
            // A read-only file is not deleted: its attribute is to be cleared first.
            //

            Status = HgGetAttributes(File->Name, File->NameLength, &Attributes);
            if (NT_SUCCESS(Status) && Attributes.ReadOnly) {
                return HgComplete(Irp, STATUS_CANNOT_DELETE, 0);
            }
        }

        File->DeleteOnClose = ((PFILE_DISPOSITION_INFORMATION)Buffer)->DeleteFile;
        FileObject->DeletePending = File->DeleteOnClose;
        return HgComplete(Irp, STATUS_SUCCESS, 0);

    case FilePositionInformation:
        if (Length < sizeof(FILE_POSITION_INFORMATION)) {
            return HgComplete(Irp, STATUS_INFO_LENGTH_MISMATCH, 0);
        }

        FileObject->CurrentByteOffset = ((PFILE_POSITION_INFORMATION)Buffer)->CurrentByteOffset;
        return HgComplete(Irp, STATUS_SUCCESS, 0);

    case FileAllocationInformation:

        //
        // Room for a file is not kept at the host.
        //

        return HgComplete(Irp, STATUS_SUCCESS, 0);

    case FileEndOfFileInformation:
        if (Length < sizeof(FILE_END_OF_FILE_INFORMATION) || File->Directory) {
            return HgComplete(Irp, STATUS_INVALID_PARAMETER, 0);
        }

        //
        // (The memory manager says so after it wrote pages: that is no change of the size.)
        //

        if (Stack->Parameters.SetFile.AdvanceOnly) {
            return HgComplete(Irp, STATUS_SUCCESS, 0);
        }

        Size = ((PFILE_END_OF_FILE_INFORMATION)Buffer)->EndOfFile;
        if (Size.QuadPart < File->Header.FileSize.QuadPart && !MmCanFileBeTruncated(&File->Sections, &Size)) {
            return HgComplete(Irp, STATUS_USER_MAPPED_FILE, 0);
        }

        RtlZeroMemory(&Attributes, sizeof(Attributes));
        Attributes.Size = Size.QuadPart;
        Status = HgSetAttributes(File, HGFS_CHANGE_SIZE, &Attributes);
        if (NT_SUCCESS(Status)) {
            HgSetSizes(File, Size.QuadPart);
        }

        return HgComplete(Irp, Status, 0);

    case FileRenameInformation:
        if (Length < sizeof(FILE_RENAME_INFORMATION) ||
            Length < FIELD_OFFSET(FILE_RENAME_INFORMATION, FileName) +
                     ((PFILE_RENAME_INFORMATION)Buffer)->FileNameLength) {

            return HgComplete(Irp, STATUS_INFO_LENGTH_MISMATCH, 0);
        }

        return HgComplete(Irp, HgRename(File, Stack, Buffer), 0);

    default:
        return HgComplete(Irp, STATUS_INVALID_INFO_CLASS, 0);
    }
}

//
// Directories.
//

static NTSTATUS
HgList(
    PHG_FILE File
    )

/*++

Routine Description:

    Reads the entries of a directory from the host: a search is opened,
    read entry by entry to the one without a name, and closed.

--*/

{
    NTSTATUS Status;
    PHG_ENTRY Entries = NULL;
    PHG_ENTRY Larger;
    ULONG Capacity = 0;
    ULONG Count = 0;
    ULONG Search;
    ULONG Length;

    ExAcquireFastMutex(&HgLock);
    Status = HgStatus(Hg(HGFS_SEARCH_OPEN, 8 + HgPutName(HgOut + 10, File->Name, File->NameLength)));
    if (NT_SUCCESS(Status) && HgInLength < 14) {
        Status = STATUS_UNSUCCESSFUL;
    }

    if (!NT_SUCCESS(Status)) {
        ExReleaseFastMutex(&HgLock);
        return Status;
    }

    RtlCopyMemory(&Search, HgIn + 10, 4);
    while (Count < HGFS_ENTRIES_MAXIMUM) {
        RtlCopyMemory(HgOut + 10, &Search, 4);
        RtlCopyMemory(HgOut + 14, &Count, 4);
        if (Hg(HGFS_SEARCH_READ, 16) != 0 || HgInLength < 10 + HGFS_ATTRIBUTES + 4) {
            break;
        }

        RtlCopyMemory(&Length, HgIn + 10 + HGFS_ATTRIBUTES, 4);
        if (Length == 0 || 10 + HGFS_ATTRIBUTES + 4 + Length > HgInLength) {
            break;
        }

        if (Count == Capacity) {
            Capacity = Capacity == 0 ? 32 : Capacity * 2;
            Larger = ExAllocatePoolWithTag(PagedPool, Capacity * sizeof(HG_ENTRY), HG_TAG);
            if (Larger == NULL) {
                Status = STATUS_INSUFFICIENT_RESOURCES;
                break;
            }

            if (Entries != NULL) {
                RtlCopyMemory(Larger, Entries, Count * sizeof(HG_ENTRY));
                ExFreePool(Entries);
            }

            Entries = Larger;
        }

        HgTakeAttributes(HgIn + 10, &Entries[Count].Attributes);
        if (File->Root) {

            //
            // (The host says little of a share itself: it is a directory.)
            //

            Entries[Count].Attributes.Directory = TRUE;
            Entries[Count].Attributes.Size = 0;
        }

        Entries[Count].NameLength = (USHORT)(HgFromUtf8(HgIn + 10 + HGFS_ATTRIBUTES + 4, Length, Entries[Count].Name,
                                                         255) * sizeof(WCHAR));

        Count += 1;
    }

    RtlCopyMemory(HgOut + 10, &Search, 4);
    Hg(HGFS_SEARCH_CLOSE, 12);
    ExReleaseFastMutex(&HgLock);
    if (!NT_SUCCESS(Status)) {
        if (Entries != NULL) {
            ExFreePool(Entries);
        }

        return Status;
    }

    if (File->Entries != NULL) {
        ExFreePool(File->Entries);
    }

    File->Entries = Entries;
    File->EntryCount = Count;
    File->EntryNext = 0;
    File->Listed = TRUE;
    return STATUS_SUCCESS;
}

static NTSTATUS
HgDirectoryControl(
    PDEVICE_OBJECT DeviceObject,
    PIRP Irp
    )
{
    PIO_STACK_LOCATION Stack = IoGetCurrentIrpStackLocation(Irp);
    PHG_FILE File = Stack->FileObject->FsContext;
    FILE_INFORMATION_CLASS Class = Stack->Parameters.QueryDirectory.FileInformationClass;
    PUNICODE_STRING Pattern = (PUNICODE_STRING)Stack->Parameters.QueryDirectory.FileName;
    ULONG Length = Stack->Parameters.QueryDirectory.Length;
    PUCHAR Buffer = Irp->UserBuffer;
    PFILE_BOTH_DIR_INFORMATION Both;
    PFILE_FULL_DIR_INFORMATION Full;
    PFILE_DIRECTORY_INFORMATION Plain;
    PFILE_NAMES_INFORMATION Names;
    UNICODE_STRING Name;
    PHG_ENTRY Entry;
    PULONG Previous = NULL;
    ULONG Offset = 0;
    ULONG Header;
    ULONG Size;
    ULONG Written = 0;
    BOOLEAN First;
    BOOLEAN Matches;
    NTSTATUS Status;

    if (Stack->MinorFunction != IRP_MN_QUERY_DIRECTORY) {
        return HgComplete(Irp, STATUS_NOT_IMPLEMENTED, 0);
    }

    if (File == NULL || !File->Directory) {
        return HgComplete(Irp, STATUS_INVALID_PARAMETER, 0);
    }

    switch (Class) {
    case FileBothDirectoryInformation: Header = FIELD_OFFSET(FILE_BOTH_DIR_INFORMATION, FileName); break;
    case FileFullDirectoryInformation: Header = FIELD_OFFSET(FILE_FULL_DIR_INFORMATION, FileName); break;
    case FileDirectoryInformation: Header = FIELD_OFFSET(FILE_DIRECTORY_INFORMATION, FileName); break;
    case FileNamesInformation: Header = FIELD_OFFSET(FILE_NAMES_INFORMATION, FileName); break;
    default: return HgComplete(Irp, STATUS_INVALID_INFO_CLASS, 0);
    }

    First = (BOOLEAN)!File->Listed;
    if (!File->Listed || (Stack->Flags & SL_RESTART_SCAN)) {
        Status = HgList(File);
        if (!NT_SUCCESS(Status)) {
            return HgComplete(Irp, Status, 0);
        }
    }

    //
    // What to look for is said with the first query: kept in upper case.
    //

    if (First && Pattern != NULL && Pattern->Length != 0 &&
        !(Pattern->Length == sizeof(WCHAR) && Pattern->Buffer[0] == L'*')) {

        File->Pattern.Buffer = ExAllocatePoolWithTag(PagedPool, Pattern->Length, HG_TAG);
        if (File->Pattern.Buffer != NULL) {
            File->Pattern.MaximumLength = Pattern->Length;
            RtlUpcaseUnicodeString(&File->Pattern, Pattern, FALSE);
        }
    }

    if (Stack->Flags & SL_INDEX_SPECIFIED) {
        File->EntryNext = Stack->Parameters.QueryDirectory.FileIndex;
    }

    //
    // The buffer of the caller is locked and described for the driver, its device being one of
    // direct I/O.
    //

    if (Irp->MdlAddress != NULL) {
        Buffer = MmGetSystemAddressForMdlSafe(Irp->MdlAddress, NormalPagePriority);
    }

    if (Buffer == NULL) {
        return HgComplete(Irp, STATUS_INVALID_USER_BUFFER, 0);
    }

    __try {
        if (Irp->MdlAddress == NULL && Irp->RequestorMode != KernelMode) {
            ProbeForWrite(Buffer, Length, 1);
        }

        while (File->EntryNext < File->EntryCount) {
            Entry = &File->Entries[File->EntryNext];
            Name.Buffer = Entry->Name;
            Name.Length = Name.MaximumLength = Entry->NameLength;
            Matches = TRUE;
            if (File->Pattern.Buffer != NULL) {
                Matches = FsRtlIsNameInExpression(&File->Pattern, &Name, TRUE, NULL);
            }

            if (!Matches) {
                File->EntryNext += 1;
                continue;
            }

            Size = Header + Entry->NameLength;
            if (Offset + Size > Length) {
                break;
            }

            RtlZeroMemory(Buffer + Offset, Header);
            switch (Class) {
            case FileBothDirectoryInformation:
                Both = (PFILE_BOTH_DIR_INFORMATION)(Buffer + Offset);
                Both->CreationTime.QuadPart = Entry->Attributes.Creation;
                Both->LastAccessTime.QuadPart = Entry->Attributes.Access;
                Both->LastWriteTime.QuadPart = Entry->Attributes.Write;
                Both->ChangeTime.QuadPart = Entry->Attributes.Change;
                Both->EndOfFile.QuadPart = Entry->Attributes.Size;
                Both->AllocationSize.QuadPart = (Entry->Attributes.Size + 0xFFF) & ~(ULONGLONG)0xFFF;
                Both->FileAttributes = HgFileAttributes(&Entry->Attributes);
                Both->FileNameLength = Entry->NameLength;
                RtlCopyMemory(Both->FileName, Entry->Name, Entry->NameLength);
                break;

            case FileFullDirectoryInformation:
                Full = (PFILE_FULL_DIR_INFORMATION)(Buffer + Offset);
                Full->CreationTime.QuadPart = Entry->Attributes.Creation;
                Full->LastAccessTime.QuadPart = Entry->Attributes.Access;
                Full->LastWriteTime.QuadPart = Entry->Attributes.Write;
                Full->ChangeTime.QuadPart = Entry->Attributes.Change;
                Full->EndOfFile.QuadPart = Entry->Attributes.Size;
                Full->AllocationSize.QuadPart = (Entry->Attributes.Size + 0xFFF) & ~(ULONGLONG)0xFFF;
                Full->FileAttributes = HgFileAttributes(&Entry->Attributes);
                Full->FileNameLength = Entry->NameLength;
                RtlCopyMemory(Full->FileName, Entry->Name, Entry->NameLength);
                break;

            case FileDirectoryInformation:
                Plain = (PFILE_DIRECTORY_INFORMATION)(Buffer + Offset);
                Plain->CreationTime.QuadPart = Entry->Attributes.Creation;
                Plain->LastAccessTime.QuadPart = Entry->Attributes.Access;
                Plain->LastWriteTime.QuadPart = Entry->Attributes.Write;
                Plain->ChangeTime.QuadPart = Entry->Attributes.Change;
                Plain->EndOfFile.QuadPart = Entry->Attributes.Size;
                Plain->AllocationSize.QuadPart = (Entry->Attributes.Size + 0xFFF) & ~(ULONGLONG)0xFFF;
                Plain->FileAttributes = HgFileAttributes(&Entry->Attributes);
                Plain->FileNameLength = Entry->NameLength;
                RtlCopyMemory(Plain->FileName, Entry->Name, Entry->NameLength);
                break;

            default:
                Names = (PFILE_NAMES_INFORMATION)(Buffer + Offset);
                Names->FileNameLength = Entry->NameLength;
                RtlCopyMemory(Names->FileName, Entry->Name, Entry->NameLength);
                break;
            }

            //
            // Each entry says where the next starts, at a multiple of 8; the last says 0.
            //

            if (Previous != NULL) {
                *Previous = (ULONG)((Buffer + Offset) - (PUCHAR)Previous);
            }

            Previous = (PULONG)(Buffer + Offset);
            Written = Offset + Size;
            Offset = (Offset + Size + 7) & ~7;
            File->EntryNext += 1;
            if (Stack->Flags & SL_RETURN_SINGLE_ENTRY) {
                break;
            }
        }

        Status = STATUS_SUCCESS;

    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Status = GetExceptionCode();
        Written = 0;
    }

    if (NT_SUCCESS(Status) && Written == 0) {
        if (File->EntryNext < File->EntryCount) {
            Status = STATUS_BUFFER_OVERFLOW;

        } else {
            Status = First ? STATUS_NO_SUCH_FILE : STATUS_NO_MORE_FILES;
        }
    }

    return HgComplete(Irp, Status, Written);
}

static NTSTATUS
HgQueryVolume(
    PDEVICE_OBJECT DeviceObject,
    PIRP Irp
    )
{
    static const WCHAR Label[] = L"Shared Folders";
    static const WCHAR System[] = L"HGFS";

    PIO_STACK_LOCATION Stack = IoGetCurrentIrpStackLocation(Irp);
    PHG_FILE File = Stack->FileObject->FsContext;
    ULONG Length = Stack->Parameters.QueryVolume.Length;
    PVOID Buffer = Irp->AssociatedIrp.SystemBuffer;
    PFILE_FS_VOLUME_INFORMATION Volume;
    PFILE_FS_ATTRIBUTE_INFORMATION Attribute;
    PFILE_FS_SIZE_INFORMATION Size;
    PFILE_FS_FULL_SIZE_INFORMATION FullSize;
    PFILE_FS_DEVICE_INFORMATION Device;
    ULONGLONG Free = 0;
    ULONGLONG Total = 0;
    ULONG Room;

    switch (Stack->Parameters.QueryVolume.FsInformationClass) {
    case FileFsVolumeInformation:
        if (Length < FIELD_OFFSET(FILE_FS_VOLUME_INFORMATION, VolumeLabel)) {
            return HgComplete(Irp, STATUS_INFO_LENGTH_MISMATCH, 0);
        }

        Volume = Buffer;
        Volume->VolumeCreationTime.QuadPart = 0;
        Volume->VolumeSerialNumber = 0x48474653;
        Volume->SupportsObjects = FALSE;
        Volume->VolumeLabelLength = sizeof(Label) - sizeof(WCHAR);
        Room = Length - FIELD_OFFSET(FILE_FS_VOLUME_INFORMATION, VolumeLabel);
        if (Room > Volume->VolumeLabelLength) {
            Room = Volume->VolumeLabelLength;
        }

        RtlCopyMemory(Volume->VolumeLabel, Label, Room);
        return HgComplete(Irp, Room < Volume->VolumeLabelLength ? STATUS_BUFFER_OVERFLOW : STATUS_SUCCESS,
                          FIELD_OFFSET(FILE_FS_VOLUME_INFORMATION, VolumeLabel) + Room);

    case FileFsAttributeInformation:
        if (Length < FIELD_OFFSET(FILE_FS_ATTRIBUTE_INFORMATION, FileSystemName)) {
            return HgComplete(Irp, STATUS_INFO_LENGTH_MISMATCH, 0);
        }

        Attribute = Buffer;
        Attribute->FileSystemAttributes = FILE_CASE_PRESERVED_NAMES | FILE_UNICODE_ON_DISK;
        Attribute->MaximumComponentNameLength = 255;
        Attribute->FileSystemNameLength = sizeof(System) - sizeof(WCHAR);
        Room = Length - FIELD_OFFSET(FILE_FS_ATTRIBUTE_INFORMATION, FileSystemName);
        if (Room > Attribute->FileSystemNameLength) {
            Room = Attribute->FileSystemNameLength;
        }

        RtlCopyMemory(Attribute->FileSystemName, System, Room);
        return HgComplete(Irp, Room < Attribute->FileSystemNameLength ? STATUS_BUFFER_OVERFLOW : STATUS_SUCCESS,
                          FIELD_OFFSET(FILE_FS_ATTRIBUTE_INFORMATION, FileSystemName) + Room);

    case FileFsDeviceInformation:
        if (Length < sizeof(FILE_FS_DEVICE_INFORMATION)) {
            return HgComplete(Irp, STATUS_INFO_LENGTH_MISMATCH, 0);
        }

        //
        // A disk that is not here, as the files of a network redirector say of themselves: a
        // program that asks what kind of file it has (the command processor, before it reads or
        // writes one) takes nothing else for a file.
        //

        Device = Buffer;
        Device->DeviceType = FILE_DEVICE_DISK;
        Device->Characteristics = FILE_REMOTE_DEVICE;
        return HgComplete(Irp, STATUS_SUCCESS, sizeof(FILE_FS_DEVICE_INFORMATION));

    case FileFsSizeInformation:
    case FileFsFullSizeInformation:

        //
        // The room of the share the file is in (at the root: of none).
        //

        if (File != NULL && File->NameLength != 0) {
            ExAcquireFastMutex(&HgLock);
            if (Hg(HGFS_QUERY_VOLUME, 8 + HgPutName(HgOut + 10, File->Name, File->NameLength)) == 0 && HgInLength >= 26) {
                RtlCopyMemory(&Free, HgIn + 10, 8);
                RtlCopyMemory(&Total, HgIn + 18, 8);
            }

            ExReleaseFastMutex(&HgLock);
        }

        if (Stack->Parameters.QueryVolume.FsInformationClass == FileFsSizeInformation) {
            if (Length < sizeof(FILE_FS_SIZE_INFORMATION)) {
                return HgComplete(Irp, STATUS_INFO_LENGTH_MISMATCH, 0);
            }

            Size = Buffer;
            Size->TotalAllocationUnits.QuadPart = Total / 4096;
            Size->AvailableAllocationUnits.QuadPart = Free / 4096;
            Size->SectorsPerAllocationUnit = 8;
            Size->BytesPerSector = 512;
            return HgComplete(Irp, STATUS_SUCCESS, sizeof(FILE_FS_SIZE_INFORMATION));
        }

        if (Length < sizeof(FILE_FS_FULL_SIZE_INFORMATION)) {
            return HgComplete(Irp, STATUS_INFO_LENGTH_MISMATCH, 0);
        }

        FullSize = Buffer;
        FullSize->TotalAllocationUnits.QuadPart = Total / 4096;
        FullSize->CallerAvailableAllocationUnits.QuadPart = Free / 4096;
        FullSize->ActualAvailableAllocationUnits.QuadPart = Free / 4096;
        FullSize->SectorsPerAllocationUnit = 8;
        FullSize->BytesPerSector = 512;
        return HgComplete(Irp, STATUS_SUCCESS, sizeof(FILE_FS_FULL_SIZE_INFORMATION));

    default:
        return HgComplete(Irp, STATUS_INVALID_INFO_CLASS, 0);
    }
}

static NTSTATUS
HgSucceed(
    PDEVICE_OBJECT DeviceObject,
    PIRP Irp
    )
{
    return HgComplete(Irp, STATUS_SUCCESS, 0);
}

static NTSTATUS
HgRefuse(
    PDEVICE_OBJECT DeviceObject,
    PIRP Irp
    )
{
    return HgComplete(Irp, STATUS_INVALID_DEVICE_REQUEST, 0);
}

static NTSTATUS
HgLetter(
    PWSTR ValueName,
    ULONG ValueType,
    PVOID ValueData,
    ULONG ValueLength,
    PVOID Context,
    PVOID EntryContext
    )
{
    PWCHAR Text = ValueData;

    //
    // The letter of the drive, from the registry: its first character.
    //

    if (ValueType == REG_SZ && ValueLength >= sizeof(WCHAR)) {
        if (Text[0] >= L'a' && Text[0] <= L'z') {
            HgLinkName[12] = Text[0] - L'a' + L'A';

        } else if (Text[0] >= L'D' && Text[0] <= L'Z') {
            HgLinkName[12] = Text[0];
        }
    }

    return STATUS_SUCCESS;
}

static VOID
HgUnload(
    PDRIVER_OBJECT DriverObject
    )
{
    UNICODE_STRING Link;

    if (HgDevice != NULL) {
        RtlInitUnicodeString(&Link, HgLinkName);
        IoDeleteSymbolicLink(&Link);
        IoDeleteDevice(HgDevice);
    }
}

NTSTATUS
DriverEntry(
    PDRIVER_OBJECT DriverObject,
    PUNICODE_STRING RegistryPath
    )
{
    RTL_QUERY_REGISTRY_TABLE Query[2];
    UNICODE_STRING Name;
    UNICODE_STRING Link;
    ULONG64 Registers[6];
    NTSTATUS Status;
    PWCHAR Path;
    ULONG Index;

    //
    // On a machine that is not VMware's the driver has nothing to show: the registers of the
    // version command come back as they went.
    //

    Registers[0] = VMW_MAGIC;
    Registers[1] = 0xFFFFFFFF;
    Registers[2] = VMW_COMMAND_VERSION;
    Registers[3] = VMW_PORT;
    Registers[4] = 0;
    Registers[5] = 0;
    ((HG_CALL)(ULONG_PTR)HgCallCode)(Registers);
    if ((ULONG)Registers[1] != VMW_MAGIC) {

        //
        // (Loaded and idle, without a device: a driver of every installation that failed to start
        // would be named in the event log at each start of a machine that is not VMware's.)
        //

        DriverObject->DriverUnload = HgUnload;
        return STATUS_SUCCESS;
    }

    Path = ExAllocatePoolWithTag(PagedPool, RegistryPath->Length + 32 * sizeof(WCHAR), HG_TAG);
    if (Path != NULL) {
        RtlCopyMemory(Path, RegistryPath->Buffer, RegistryPath->Length);
        RtlCopyMemory((PUCHAR)Path + RegistryPath->Length, L"\\Parameters", sizeof(L"\\Parameters"));
        RtlZeroMemory(Query, sizeof(Query));
        Query[0].QueryRoutine = HgLetter;
        Query[0].Name = L"DriveLetter";
        RtlQueryRegistryValues(RTL_REGISTRY_ABSOLUTE, Path, Query, NULL, NULL);
        ExFreePool(Path);
    }

    ExInitializeFastMutex(&HgLock);
    RtlInitUnicodeString(&Name, L"\\Device\\PixpHgfs");
    Status = IoCreateDevice(DriverObject, 0, &Name, FILE_DEVICE_NETWORK_FILE_SYSTEM, FILE_REMOTE_DEVICE, FALSE, &HgDevice);
    if (!NT_SUCCESS(Status)) {
        return Status;
    }

    HgDevice->Flags |= DO_DIRECT_IO;
    RtlInitUnicodeString(&Link, HgLinkName);
    Status = IoCreateSymbolicLink(&Link, &Name);
    if (!NT_SUCCESS(Status)) {
        IoDeleteDevice(HgDevice);
        return Status;
    }

    for (Index = 0; Index <= IRP_MJ_MAXIMUM_FUNCTION; Index += 1) {
        DriverObject->MajorFunction[Index] = HgRefuse;
    }

    DriverObject->MajorFunction[IRP_MJ_CREATE] = HgCreate;
    DriverObject->MajorFunction[IRP_MJ_CLEANUP] = HgCleanup;
    DriverObject->MajorFunction[IRP_MJ_CLOSE] = HgClose;
    DriverObject->MajorFunction[IRP_MJ_READ] = HgReadWrite;
    DriverObject->MajorFunction[IRP_MJ_WRITE] = HgReadWrite;
    DriverObject->MajorFunction[IRP_MJ_QUERY_INFORMATION] = HgQueryInformation;
    DriverObject->MajorFunction[IRP_MJ_SET_INFORMATION] = HgSetInformation;
    DriverObject->MajorFunction[IRP_MJ_DIRECTORY_CONTROL] = HgDirectoryControl;
    DriverObject->MajorFunction[IRP_MJ_QUERY_VOLUME_INFORMATION] = HgQueryVolume;
    DriverObject->MajorFunction[IRP_MJ_FLUSH_BUFFERS] = HgSucceed;
    DriverObject->DriverUnload = HgUnload;
    HgDevice->Flags &= ~DO_DEVICE_INITIALIZING;
    return STATUS_SUCCESS;
}
