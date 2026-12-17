/*++

Module Name:

    pixpgrow.c

Abstract:

    pixpgrow.exe: grows the volume Windows is installed on to the end of its disk.

    A prepared image (sysprep -reseal) is made small, its NTFS volume cut down to what it holds, and is
    written to cards of any size. At its first start the session manager runs this program from the
    SetupExecute value of its key (Sysprep of the port puts it there, ahead of setupcl.exe), before
    mini-setup and before anything else uses the volume much. The program

      - finds the volume of \SystemRoot and the disk it is on,
      - asks the disk driver to grow its partition into the free space that follows it
        (IOCTL_DISK_GROW_PARTITION: a logical drive grows with its extended partition),
      - asks NTFS to extend the file system to the new size (FSCTL_EXTEND_VOLUME),
      - takes itself off SetupExecute.

    Nothing is done when less than 32 MB follow the partition. A failure is shown and the start goes on:
    the system then has the size it was made with. The program runs only when Sysprep has put it on
    SetupExecute (sysprep -nogrow leaves it out), and once.

    Written for the port (Windows XP on the Raspberry Pi); MIT licence, LICENSE at the top of the repository.

--*/

#include <nt.h>
#include <ntrtl.h>
#include <nturtl.h>
#include <ntddstor.h>
#include <ntdddisk.h>
#include <ntioapi.h>
#include <stdio.h>
#include <string.h>

#define SESSION_MANAGER L"\\Registry\\Machine\\SYSTEM\\CurrentControlSet\\Control\\Session Manager"
#define MINIMUM_GROWTH  (32 * 1024 * 1024)

static
VOID
Show (
    PCWSTR Text
    )
{
    UNICODE_STRING String;

    RtlInitUnicodeString(&String, Text);
    NtDisplayString(&String);
}

static
VOID
ShowNumber (
    PCWSTR Before,
    ULONGLONG Value,
    PCWSTR After
    )
{
    WCHAR Buffer[32];
    ULONG i = 31;

    Buffer[31] = 0;
    do {
        Buffer[--i] = (WCHAR)(L'0' + Value % 10);
        Value /= 10;
    } while (Value != 0 && i > 0);
    Show(Before);
    Show(Buffer + i);
    Show(After);
}

static
NTSTATUS
Control (
    HANDLE Handle,
    ULONG Code,
    BOOLEAN FileSystem,
    PVOID In,
    ULONG InLength,
    PVOID Out,
    ULONG OutLength
    )
{
    IO_STATUS_BLOCK Io;
    NTSTATUS Status;

    if (FileSystem) {
        Status = NtFsControlFile(Handle, NULL, NULL, NULL, &Io, Code, In, InLength, Out, OutLength);
    } else {
        Status = NtDeviceIoControlFile(Handle, NULL, NULL, NULL, &Io, Code, In, InLength, Out, OutLength);
    }
    if (Status == STATUS_PENDING) {
        NtWaitForSingleObject(Handle, FALSE, NULL);
        Status = Io.Status;
    }
    return Status;
}

static
NTSTATUS
OpenDevice (
    PCWSTR Name,
    PHANDLE Handle
    )
{
    UNICODE_STRING String;
    OBJECT_ATTRIBUTES Attributes;
    IO_STATUS_BLOCK Io;

    RtlInitUnicodeString(&String, Name);
    InitializeObjectAttributes(&Attributes, &String, OBJ_CASE_INSENSITIVE, NULL, NULL);
    return NtOpenFile(Handle,
                      FILE_READ_DATA | FILE_WRITE_DATA | SYNCHRONIZE,
                      &Attributes,
                      &Io,
                      FILE_SHARE_READ | FILE_SHARE_WRITE,
                      FILE_SYNCHRONOUS_IO_NONALERT);
}

static
NTSTATUS
SystemVolumeName (
    PWSTR Name,
    ULONG Characters
    )

/*++

    The device of the volume \SystemRoot is on: the symbolic link \SystemRoot names it with the directory of
    Windows after it (\Device\Harddisk0\Partition2\WINDOWS), and is followed to the name that is no link.

--*/

{
    UNICODE_STRING String;
    OBJECT_ATTRIBUTES Attributes;
    HANDLE Link;
    NTSTATUS Status;
    ULONG i, Slashes;

    RtlInitUnicodeString(&String, L"\\SystemRoot");
    InitializeObjectAttributes(&Attributes, &String, OBJ_CASE_INSENSITIVE, NULL, NULL);
    Status = NtOpenSymbolicLinkObject(&Link, SYMBOLIC_LINK_QUERY, &Attributes);
    if (!NT_SUCCESS(Status)) {
        return Status;
    }
    String.Buffer = Name;
    String.Length = 0;
    String.MaximumLength = (USHORT)((Characters - 1) * sizeof(WCHAR));
    Status = NtQuerySymbolicLinkObject(Link, &String, NULL);
    NtClose(Link);
    if (!NT_SUCCESS(Status)) {
        return Status;
    }
    Name[String.Length / sizeof(WCHAR)] = 0;

    //
    // \Device\X\Y\WINDOWS or \Device\X\WINDOWS: the last part is the directory.
    //

    for (i = String.Length / sizeof(WCHAR), Slashes = 0; i > 0; i -= 1) {
        if (Name[i - 1] == L'\\') {
            Name[i - 1] = 0;
            break;
        }
    }
    return i > 1 ? STATUS_SUCCESS : STATUS_OBJECT_PATH_SYNTAX_BAD;
}

static
VOID
RemoveFromSetupExecute (
    VOID
    )

/*++

    The entries of SetupExecute (a REG_MULTI_SZ) without those that begin with the name of this program;
    the value itself goes when none is left.

--*/

{
    UNICODE_STRING String;
    OBJECT_ATTRIBUTES Attributes;
    HANDLE Key;
    UCHAR Buffer[sizeof(KEY_VALUE_PARTIAL_INFORMATION) + 2048];
    PKEY_VALUE_PARTIAL_INFORMATION Info = (PKEY_VALUE_PARTIAL_INFORMATION)Buffer;
    WCHAR Kept[1024];
    static const WCHAR Mine[] = L"pixpgrow";
    PWSTR p;
    ULONG Length, n = 0, i;

    RtlInitUnicodeString(&String, SESSION_MANAGER);
    InitializeObjectAttributes(&Attributes, &String, OBJ_CASE_INSENSITIVE, NULL, NULL);
    if (!NT_SUCCESS(NtOpenKey(&Key, KEY_READ | KEY_SET_VALUE, &Attributes))) {
        return;
    }
    RtlInitUnicodeString(&String, L"SetupExecute");
    RtlZeroMemory(Buffer, sizeof(Buffer));
    if (NT_SUCCESS(NtQueryValueKey(Key, &String, KeyValuePartialInformation, Info, sizeof(Buffer) - 2 * sizeof(WCHAR), &Length)) &&
        Info->Type == REG_MULTI_SZ) {
        for (p = (PWSTR)Info->Data; *p != 0; p += wcslen(p) + 1) {
            for (i = 0; i < 8 && (p[i] | 0x20) == Mine[i]; i += 1) {
            }
            if (i == 8) {
                continue;
            }
            Length = (ULONG)wcslen(p) + 1;
            if (n + Length + 1 > sizeof(Kept) / sizeof(WCHAR)) {
                break;
            }
            RtlCopyMemory(Kept + n, p, Length * sizeof(WCHAR));
            n += Length;
        }
        if (n == 0) {
            NtDeleteValueKey(Key, &String);
        } else {
            Kept[n++] = 0;
            NtSetValueKey(Key, &String, 0, REG_MULTI_SZ, Kept, n * sizeof(WCHAR));
        }
        NtFlushKey(Key);
    }
    NtClose(Key);
}

static
NTSTATUS
Grow (
    VOID
    )
{
    WCHAR VolumeName[260];
    WCHAR DiskName[64];
    HANDLE Volume, Disk;
    STORAGE_DEVICE_NUMBER Number;
    PARTITION_INFORMATION Partition;
    GET_LENGTH_INFORMATION DiskLength;
    DISK_GROW_PARTITION GrowBy;
    DISK_GEOMETRY Geometry;
    LONGLONG Sectors;
    LONGLONG Before;
    ULONG BytesPerSector;
    NTSTATUS Status;

    Status = SystemVolumeName(VolumeName, sizeof(VolumeName) / sizeof(WCHAR));
    if (!NT_SUCCESS(Status)) {
        return Status;
    }
    Status = OpenDevice(VolumeName, &Volume);
    if (!NT_SUCCESS(Status)) {
        return Status;
    }

    Status = Control(Volume, IOCTL_STORAGE_GET_DEVICE_NUMBER, FALSE, NULL, 0, &Number, sizeof(Number));
    if (NT_SUCCESS(Status)) {
        Status = Control(Volume, IOCTL_DISK_GET_PARTITION_INFO, FALSE, NULL, 0, &Partition, sizeof(Partition));
    }
    if (!NT_SUCCESS(Status)) {
        NtClose(Volume);
        return Status;
    }

    _snwprintf(DiskName, sizeof(DiskName) / sizeof(WCHAR), L"\\Device\\Harddisk%u\\Partition0", Number.DeviceNumber);
    Status = OpenDevice(DiskName, &Disk);
    if (!NT_SUCCESS(Status)) {
        NtClose(Volume);
        return Status;
    }

    //
    // (the size of the disk as it is now: the card may be larger than the one the image was made on)
    //

    Control(Disk, IOCTL_DISK_UPDATE_DRIVE_SIZE, FALSE, NULL, 0, &Geometry, sizeof(Geometry));
    BytesPerSector = 512;
    if (NT_SUCCESS(Control(Disk, IOCTL_DISK_GET_DRIVE_GEOMETRY, FALSE, NULL, 0, &Geometry, sizeof(Geometry))) &&
        Geometry.BytesPerSector != 0) {
        BytesPerSector = Geometry.BytesPerSector;
    }
    Status = Control(Disk, IOCTL_DISK_GET_LENGTH_INFO, FALSE, NULL, 0, &DiskLength, sizeof(DiskLength));
    if (NT_SUCCESS(Status)) {
        Before = Partition.PartitionLength.QuadPart;
        GrowBy.PartitionNumber = Partition.PartitionNumber;
        GrowBy.BytesToGrow.QuadPart = DiskLength.Length.QuadPart -
                                      (Partition.StartingOffset.QuadPart + Partition.PartitionLength.QuadPart);
        if (GrowBy.BytesToGrow.QuadPart < MINIMUM_GROWTH) {
            Status = STATUS_SUCCESS;
        } else {
            Show(L"Extending the Windows volume to the size of the disk...\n");
            Status = Control(Disk, IOCTL_DISK_GROW_PARTITION, FALSE, &GrowBy, sizeof(GrowBy), NULL, 0);
            if (NT_SUCCESS(Status)) {
                Status = Control(Volume, IOCTL_DISK_GET_PARTITION_INFO, FALSE, NULL, 0, &Partition, sizeof(Partition));
            }
            if (NT_SUCCESS(Status) && Partition.PartitionLength.QuadPart > Before) {

                //
                // NTFS is given the sectors of the partition: it keeps the last for the copy of the boot
                // sector itself (NtfsExtendVolume: the new size is one sector less than the number given).
                //

                Sectors = Partition.PartitionLength.QuadPart / BytesPerSector;
                Status = Control(Volume, FSCTL_EXTEND_VOLUME, TRUE, &Sectors, sizeof(Sectors), NULL, 0);
                if (NT_SUCCESS(Status)) {
                    ShowNumber(L"The volume is now ", (ULONGLONG)Partition.PartitionLength.QuadPart / (1024 * 1024), L" MB.\n");
                }
            }
        }
    }

    NtClose(Disk);
    NtClose(Volume);
    return Status;
}

int
__cdecl
main (
    int argc,
    char **argv,
    char **envp,
    ULONG DebugParameter
    )
{
    NTSTATUS Status;

    UNREFERENCED_PARAMETER(argc);
    UNREFERENCED_PARAMETER(argv);
    UNREFERENCED_PARAMETER(envp);
    UNREFERENCED_PARAMETER(DebugParameter);

    Status = Grow();
    if (!NT_SUCCESS(Status)) {
        ShowNumber(L"The Windows volume was not extended (status ", (ULONG)Status, L"); it keeps its size.\n");
    }

    RemoveFromSetupExecute();
    return NT_SUCCESS(Status) ? 0 : 1;
}
