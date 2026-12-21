/*++

Module Name:

    crashdmp.c

Abstract:

    The crash dump setup of the SD card driver. NT 4.0 writes a crash dump
    (all of memory) through a private copy of the driver of the boot disk,
    which diskdump.sys drives by polling, into the pagefile of the boot
    partition, which must hold all of memory and a page; it reads whether to
    from Control\CrashControl right after the boot drivers start. This driver
    is one: with the CRASHDUMP load option, which the ARC firmware adds for
    crash_dump=1 of config.txt, it sets CrashDumpEnabled and a pagefile on C:
    of the size of memory (keeping the pagefile setting it replaces, which it
    puts back when the option goes); without it, dumps are off. After a crash
    the pagefile holds the dump, which savedump copies to C:\WINNT\MEMORY.DMP
    at the next start.

    The firmware passes CRASHDUMP only with total_mem= (the Pi firmware's
    memory limit) too, so that the dump fits.

Environment:

    kernel mode only

--*/

#include <ntddk.h>
#include <stdio.h>
#include <stdarg.h>

#define CONTROL_PATH        L"\\Registry\\Machine\\System\\CurrentControlSet\\Control"
#define CRASH_CONTROL_PATH  CONTROL_PATH L"\\CrashControl"
#define MEMORY_PATH         CONTROL_PATH L"\\Session Manager\\Memory Management"
#define SAVED_PAGING_FILES  L"PintSavedPagingFiles"

//
// SystemBasicInformation of ZwQuerySystemInformation.
//

typedef struct _BCM_BASIC_INFORMATION {
    ULONG Reserved;
    ULONG TimerResolution;
    ULONG PageSize;
    ULONG NumberOfPhysicalPages;
    ULONG LowestPhysicalPageNumber;
    ULONG HighestPhysicalPageNumber;
    ULONG AllocationGranularity;
    ULONG MinimumUserModeAddress;
    ULONG MaximumUserModeAddress;
    ULONG ActiveProcessorsAffinityMask;
    CCHAR NumberOfProcessors;
} BCM_BASIC_INFORMATION;

NTSYSAPI
NTSTATUS
NTAPI
ZwQuerySystemInformation(
    IN ULONG SystemInformationClass,
    OUT PVOID SystemInformation,
    IN ULONG SystemInformationLength,
    OUT PULONG ReturnLength OPTIONAL
    );

VOID
BcmEmmcSetCrashDump(
    VOID
    );

//
// A value of a key, read whole (the caller frees it), or NULL.
//

static PKEY_VALUE_PARTIAL_INFORMATION
ReadValue(
    IN PWSTR Path,
    IN PWSTR Name
    )
{
    UNICODE_STRING KeyName;
    UNICODE_STRING ValueName;
    OBJECT_ATTRIBUTES Attributes;
    PKEY_VALUE_PARTIAL_INFORMATION Value = NULL;
    HANDLE Key;
    ULONG Length = 0;

    RtlInitUnicodeString(&KeyName, Path);
    RtlInitUnicodeString(&ValueName, Name);
    InitializeObjectAttributes(&Attributes, &KeyName, OBJ_CASE_INSENSITIVE, NULL, NULL);
    if (!NT_SUCCESS(ZwOpenKey(&Key, KEY_READ, &Attributes))) {
        return NULL;
    }

    ZwQueryValueKey(Key, &ValueName, KeyValuePartialInformation, NULL, 0, &Length);
    if (Length != 0) {
        Value = ExAllocatePool(PagedPool, Length + sizeof(WCHAR) * 2);
        if (Value != NULL) {
            RtlZeroMemory(Value, Length + sizeof(WCHAR) * 2);
            if (!NT_SUCCESS(ZwQueryValueKey(Key, &ValueName, KeyValuePartialInformation, Value, Length, &Length))) {
                ExFreePool(Value);
                Value = NULL;
            }
        }
    }

    ZwClose(Key);
    return Value;
}

static VOID
WriteValue(
    IN PWSTR Path,
    IN PWSTR Name,
    IN ULONG Type,
    IN PVOID Data,
    IN ULONG Length
    )
{
    RtlWriteRegistryValue(RTL_REGISTRY_ABSOLUTE, Path, Name, Type, Data, Length);
}

static BOOLEAN
SameValue(
    IN PKEY_VALUE_PARTIAL_INFORMATION Value,
    IN PVOID Data,
    IN ULONG Length
    )
{
    return Value != NULL && Value->DataLength == Length && RtlCompareMemory(Value->Data, Data, Length) == Length;
}

//
// Whether the load options (SystemStartOptions) hold the word Option (in
// upper case).
//

BOOLEAN
BcmEmmcLoadOption(
    IN PWCHAR Option
    )
{
    PKEY_VALUE_PARTIAL_INFORMATION Value = ReadValue(CONTROL_PATH, L"SystemStartOptions");
    PWCHAR Text;
    PWCHAR Word;
    BOOLEAN Found = FALSE;
    ULONG Size;
    ULONG Index;

    for (Size = 0; Option[Size] != 0; Size += 1) {
    }

    if (Value == NULL) {
        return FALSE;
    }

    if (Value->Type == REG_SZ) {
        Text = (PWCHAR)Value->Data;
        while (*Text != 0 && !Found) {
            while (*Text == L' ' || *Text == L'/') {
                Text += 1;
            }

            Word = Text;
            while (*Text != 0 && *Text != L' ') {
                Text += 1;
            }

            if ((ULONG)(Text - Word) == Size) {
                for (Index = 0; Index < Size && RtlUpcaseUnicodeChar(Word[Index]) == Option[Index]; Index += 1) {
                }

                Found = (BOOLEAN)(Index == Size);
            }
        }
    }

    ExFreePool(Value);
    return Found;
}

//
// Whether the system runs in QEMU: the ARC firmware marks the audio device it
// describes (the configuration data of the AudioController of the hardware
// tree, a resource list that ends in the data of the sound driver,
// drivers\bcmsound\bcmsoundhw.h) as emulated when the VideoCore firmware is
// not a real one.
//

//
// What the EMMC2 of ARM64 runs with this boot (bcmemmc.c, BCMEMMC_FAST), under the driver's service
// key, for a board's speed test to show: SdClockMHz the card's clock; SdDmaState 0 for ADMA2 (otherwise
// why not: 1 no ADMA2, 2 an unknown board, 3 and 4 a read of the check failed, 5 the check's reads differ,
// 7 the load option SDPIO); SdUhsMode 4 DDR50 or 1 SDR25 at 1.8 V, or 0x10 and why not (0x11 not a Pi 4B,
// 0x12 the controller lacks it, 0x13 the card asked for none, 0x14 the switch to 1.8 V failed, 0x16 the load
// option SDNOUHS); SdBaseClockMHz the controller's; SdBoardRevision, SdBusBase. Written as the
// driver starts: a transfer that fails later, after which the boot goes on more slowly, is told by the
// trace only (SDTRACE).
//

#define SERVICE_PATH        L"\\Registry\\Machine\\System\\CurrentControlSet\\Services\\bcmemmc"

VOID
BcmEmmcReport(
    IN ULONG ClockMHz,
    IN ULONG DmaState,
    IN ULONG BoardRevision,
    IN ULONG BusBase,
    IN ULONG Uhs,
    IN ULONG BaseMHz
    )
{
    WriteValue(SERVICE_PATH, L"SdClockMHz", REG_DWORD, &ClockMHz, sizeof(ULONG));
    WriteValue(SERVICE_PATH, L"SdDmaState", REG_DWORD, &DmaState, sizeof(ULONG));
    WriteValue(SERVICE_PATH, L"SdBoardRevision", REG_DWORD, &BoardRevision, sizeof(ULONG));
    WriteValue(SERVICE_PATH, L"SdBusBase", REG_DWORD, &BusBase, sizeof(ULONG));
    WriteValue(SERVICE_PATH, L"SdUhsMode", REG_DWORD, &Uhs, sizeof(ULONG));
    WriteValue(SERVICE_PATH, L"SdBaseClockMHz", REG_DWORD, &BaseMHz, sizeof(ULONG));
}

#define AUDIO_PATH          L"\\Registry\\Machine\\Hardware\\Description\\System\\MultifunctionAdapter\\0\\AudioController\\0"
#define AUDIO_DATA_SIZE     24
#define AUDIO_FLAGS_OFFSET  20
#define AUDIO_EMULATED      0x00000002

BOOLEAN
BcmEmmcEmulated(
    VOID
    )
{
    PKEY_VALUE_PARTIAL_INFORMATION Value = ReadValue(AUDIO_PATH, L"Configuration Data");
    PCM_FULL_RESOURCE_DESCRIPTOR Full;
    PCM_PARTIAL_RESOURCE_DESCRIPTOR Partial;
    BOOLEAN Emulated = FALSE;
    ULONG Count;
    ULONG Flags;

    if (Value == NULL) {
        return FALSE;
    }

    Full = (PCM_FULL_RESOURCE_DESCRIPTOR)Value->Data;
    if (Value->DataLength >= FIELD_OFFSET(CM_FULL_RESOURCE_DESCRIPTOR, PartialResourceList.PartialDescriptors)) {
        Count = Full->PartialResourceList.Count;
        Partial = Full->PartialResourceList.PartialDescriptors;
        if (Count != 0 &&
            (ULONG)((PUCHAR)(Partial + Count) - Value->Data) + AUDIO_DATA_SIZE <= Value->DataLength &&
            Partial[Count - 1].Type == CmResourceTypeDeviceSpecific &&
            Partial[Count - 1].u.DeviceSpecificData.DataSize >= AUDIO_DATA_SIZE) {

            RtlCopyMemory(&Flags, (PUCHAR)(Partial + Count) + AUDIO_FLAGS_OFFSET, sizeof(Flags));
            Emulated = (BOOLEAN)((Flags & AUDIO_EMULATED) != 0);
        }
    }

    ExFreePool(Value);
    return Emulated;
}

VOID
BcmEmmcSetCrashDump(
    VOID
    )

/*++

Routine Description:

    This routine sets crash dumps on or off for this boot from the CRASHDUMP
    load option, before the I/O system reads Control\CrashControl (right after
    the boot drivers) and the session manager the pagefiles.

Arguments:

    None.

Return Value:

    None.

--*/

{
    BCM_BASIC_INFORMATION Basic;
    PKEY_VALUE_PARTIAL_INFORMATION Current;
    PKEY_VALUE_PARTIAL_INFORMATION Saved;
    WCHAR PagingFiles[64];
    ULONG Enabled;
    ULONG Megabytes;
    ULONG Length;
    BOOLEAN Dump = BcmEmmcLoadOption(L"CRASHDUMP");

    Enabled = Dump ? 1 : 0;
    Current = ReadValue(CRASH_CONTROL_PATH, L"CrashDumpEnabled");
    if (!SameValue(Current, &Enabled, sizeof(Enabled))) {
        WriteValue(CRASH_CONTROL_PATH, L"CrashDumpEnabled", REG_DWORD, &Enabled, sizeof(Enabled));
    }

    if (Current != NULL) {
        ExFreePool(Current);
    }

    Current = ReadValue(MEMORY_PATH, L"PagingFiles");
    Saved = ReadValue(CRASH_CONTROL_PATH, SAVED_PAGING_FILES);

    if (Dump) {

        //
        // A pagefile on C: of all of memory, a page and a megabyte to spare,
        // in megabytes (a REG_MULTI_SZ: the string and an empty one).
        //

        Megabytes = 64;
        if (NT_SUCCESS(ZwQuerySystemInformation(0, &Basic, sizeof(Basic), NULL)) && Basic.PageSize != 0) {
            Megabytes = (Basic.NumberOfPhysicalPages + (0x100000 / Basic.PageSize) - 1) /
                        (0x100000 / Basic.PageSize) + 2;
        }

        RtlZeroMemory(PagingFiles, sizeof(PagingFiles));
        swprintf(PagingFiles, L"C:\\pagefile.sys %u %u", Megabytes, Megabytes);
        Length = (wcslen(PagingFiles) + 2) * sizeof(WCHAR);
        if (!SameValue(Current, PagingFiles, Length)) {
            if (Saved == NULL && Current != NULL) {
                WriteValue(CRASH_CONTROL_PATH, SAVED_PAGING_FILES, Current->Type, Current->Data, Current->DataLength);
            }

            WriteValue(MEMORY_PATH, L"PagingFiles", REG_MULTI_SZ, PagingFiles, Length);
        }
    } else if (Saved != NULL) {

        //
        // Dumps off: the pagefile setting the dump one replaced.
        //

        WriteValue(MEMORY_PATH, L"PagingFiles", Saved->Type, Saved->Data, Saved->DataLength);
        RtlDeleteRegistryValue(RTL_REGISTRY_ABSOLUTE, CRASH_CONTROL_PATH, SAVED_PAGING_FILES);
    }

    if (Current != NULL) {
        ExFreePool(Current);
    }

    if (Saved != NULL) {
        ExFreePool(Saved);
    }
}


//
// The trace of the driver's steps, for a board on which it finds no disk: with the load option SDTRACE
// (config.txt sd_trace=1), each step and what the controller answered, a line at a time on the serial
// port, written to the PL011 UART (the firmware's console, 115200 8N1 as it set it up) directly, so
// that it comes out however far the boot got. Off without the option: nothing is written.
//

#define UART_OFFSET     0x201000            // the PL011, from the base of the peripherals
#define UART_DR         0x00
#define UART_FR         0x18
#define UART_FR_TXFF    0x20                // the transmit FIFO is full

BOOLEAN BcmEmmcTracing = FALSE;
static volatile ULONG *BcmEmmcUart = NULL;

VOID
BcmEmmcTraceStart(
    VOID
    )
{
    BcmEmmcTracing = BcmEmmcLoadOption(L"SDTRACE");
}

VOID
BcmEmmcTraceUart(
    IN ULONG PeripheralBase,
    IN BOOLEAN Bcm2712
    )

//
// UART10 is outside the GPIO peripheral window on Pi 5.
//

{
    PHYSICAL_ADDRESS Address;

    if ((BcmEmmcTracing || Bcm2712) && BcmEmmcUart == NULL) {
        Address.QuadPart = Bcm2712 ? 0x107D001000UI64 : PeripheralBase + UART_OFFSET;
        BcmEmmcUart = (volatile ULONG *)MmMapIoSpace(Address, PAGE_SIZE, MmNonCached);
    }
}

static VOID
BcmEmmcTraceText(
    IN PCHAR Text
    )
{
    ULONG Wait;

    for (; *Text != 0; Text += 1) {
        for (Wait = 0; Wait < 100000 && (BcmEmmcUart[UART_FR / 4] & UART_FR_TXFF) != 0; Wait += 1) {
        }

        if (Wait == 100000) {
            return;
        }
        BcmEmmcUart[UART_DR / 4] = (UCHAR)*Text;
    }
}

VOID
BcmEmmcTrace(
    IN PCHAR Format,
    ...
    )
{
    CHAR Line[160];
    va_list Arguments;
    LONG Length;

    if (BcmEmmcUart == NULL) {
        return;
    }

    va_start(Arguments, Format);
    Length = _vsnprintf(Line, sizeof(Line) - 8, Format, Arguments);
    va_end(Arguments);
    if (Length < 0) {
        Length = sizeof(Line) - 8;
    }

    Line[Length] = 0;
    BcmEmmcTraceText("\r\nbcmemmc: ");
    BcmEmmcTraceText(Line);
    BcmEmmcTraceText("\r\n");
}

//
// A start that found no card it can use, on ARM64: the system has no disk
// then and stops with INACCESSIBLE_BOOT_DEVICE a moment later, which says
// nothing of why. The driver stops it here instead, with what it knows: a
// board without a serial cable shows it on its screen.
//
//   STOP 0xBC2711EC (stage, command, interrupt register, status register)
//
//   The first number: the stage in its low byte, what went wrong with the
//   mailbox in the next (bcmemmc.c, BcmEmmcMailboxFault: 1 full, 2 no answer,
//   4 a stray message read, 8 no success, 0x10 the clock rate assumed), and
//   in the third byte the number of the driver's diagnostic state
//   (BCMEMMC_DIAGNOSTIC).
//
//   stage 0x10         the VideoCore gave no clock rate for the controller
//                      (then: the address of the property buffer, the
//                      clock asked for, the response word of the buffer)
//   stage 1            the controller did not come out of its reset
//   stage 2, 3         ACMD41 failed, or the card did not become ready
//   stage 4, 5         CMD2 or CMD3, CMD9
//   stage 6            CMD7, or the clock for transfers
//   stage 7            CMD16
//   command            the last command the controller did not complete
//                      (0xFFFFFFFF: none failed)
//

extern BOOLEAN BcmEmmcSystemCopy;

VOID
BcmEmmcFail(
    ULONG Stage,
    ULONG Command,
    ULONG Interrupt,
    ULONG Status
    )
{
#if defined(_ARM64_)

    if (BcmEmmcSystemCopy) {
        KeBugCheckEx(0xBC2711EC, Stage, Command, Interrupt, Status);
    }

#else

    UNREFERENCED_PARAMETER(Stage);
    UNREFERENCED_PARAMETER(Command);
    UNREFERENCED_PARAMETER(Interrupt);
    UNREFERENCED_PARAMETER(Status);

#endif
}
