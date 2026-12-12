/*++

Module Name:

    halfw.c

Abstract:

    The calls of the firmware's run-time services from the ARM64 HAL, and
    the real time clock, which is the firmware's to tell (GetTime, SetTime).

    The loader left the firmware's run-time services as the firmware runs
    them itself, at their physical addresses (it does not call
    SetVirtualAddressMap). The kernel has no mapping of memory at its
    physical address, so the HAL makes one: a translation table of the user
    half's size that maps what the firmware's memory map marks as run-time
    (code, data, the registers of the devices the services use) at its
    physical address. For the time of a call it takes the place of the user
    half's table on the calling processor, with interrupts disabled, one
    call at a time.

    The tables made here are also what a processor that is started turns
    its translation on with (halmp.c).

Environment:

    Kernel mode.

--*/

#include "halp.h"

//
// The firmware's memory map: a descriptor (its size is the loader block's),
// the types that are device registers, and the attribute of what the
// run-time services use.
//

#define EFI_DESCRIPTOR_TYPE(d)      (*(ULONG UNALIGNED *)(d))
#define EFI_DESCRIPTOR_START(d)     (*(ULONG64 UNALIGNED *)((PUCHAR)(d) + 8))
#define EFI_DESCRIPTOR_PAGES(d)     (*(ULONG64 UNALIGNED *)((PUCHAR)(d) + 24))
#define EFI_DESCRIPTOR_ATTRIBUTE(d) (*(ULONG64 UNALIGNED *)((PUCHAR)(d) + 32))

#define EFI_MEMORY_MAPPED_IO            11
#define EFI_MEMORY_MAPPED_IO_PORT_SPACE 12
#define EFI_MEMORY_RUNTIME              0x8000000000000000UI64

//
// The system table's pointer to the run-time services, and the services
// called, by their place in the table of them.
//

#define EFI_SYSTEM_TABLE_RUNTIME_SERVICES   88
#define EFI_RUNTIME_GET_TIME                24
#define EFI_RUNTIME_SET_TIME                32

typedef struct _HALP_EFI_TIME {
    USHORT Year;
    UCHAR Month;
    UCHAR Day;
    UCHAR Hour;
    UCHAR Minute;
    UCHAR Second;
    UCHAR Pad1;
    ULONG Nanosecond;
    SHORT TimeZone;
    UCHAR Daylight;
    UCHAR Pad2;
} HALP_EFI_TIME, *PHALP_EFI_TIME;

//
// A translation table entry: a table, a page of memory (cached, read and
// write, executable), a page of device registers.
//

#define HAL_TABLE_ENTRY     0x3UI64
#define HAL_MEMORY_ENTRY    (0x3UI64 | ((ULONG64)CACHED_POLICY << 2) | (3UI64 << 8) | (1UI64 << 10))
#define HAL_DEVICE_ENTRY    (0x3UI64 | ((ULONG64)UNCACHED_POLICY << 2) | (1UI64 << 10) | (3UI64 << 53))
#define HAL_ENTRY_ADDRESS   0x0000FFFFFFFFF000UI64

//
// The pages of the tables made, to find a table by its physical address.
//

#define HAL_TABLE_PAGES 128

typedef struct _HALP_TABLE_PAGE {
    ULONG64 Physical;
    PULONG64 Virtual;
} HALP_TABLE_PAGE;

static HALP_TABLE_PAGE HalpTablePages[HAL_TABLE_PAGES];
static ULONG HalpTablePageCount;

static KSPIN_LOCK HalpFirmwareLock;
static ULONG64 HalpFirmwareTable;
static ULONG64 HalpFirmwareSystemTable;

ULONG64
HalpSwitchUserTable (
    IN ULONG64 Table
    );

ULONG64
HalpCallFirmware (
    IN ULONG64 Function,
    IN ULONG64 Argument1,
    IN ULONG64 Argument2
    );


static
PULONG64
HalpNewTable (
    OUT PULONG64 Physical
    )

{

    PULONG64 Table;

    if (HalpTablePageCount == HAL_TABLE_PAGES) {
        return NULL;
    }

    Table = ExAllocatePoolWithTag(NonPagedPool, PAGE_SIZE, 'tIpH');
    if (Table == NULL) {
        return NULL;
    }

    RtlZeroMemory(Table, PAGE_SIZE);
    *Physical = (ULONG64)MmGetPhysicalAddress(Table).QuadPart;
    HalpTablePages[HalpTablePageCount].Physical = *Physical;
    HalpTablePages[HalpTablePageCount].Virtual = Table;
    HalpTablePageCount += 1;
    return Table;
}


static
PULONG64
HalpTableOf (
    IN ULONG64 Physical
    )

{

    ULONG i;

    for (i = 0; i < HalpTablePageCount; i += 1) {
        if (HalpTablePages[i].Physical == Physical) {
            return HalpTablePages[i].Virtual;
        }
    }

    return NULL;
}


ULONG64
HalpCreateIdentityTable (
    VOID
    )

/*++

Routine Description:

    Makes an empty translation table of the user half's size, for memory
    mapped at its physical address (HalpIdentityMap).

Return Value:

    The physical address of the table, or zero.

--*/

{

    ULONG64 Physical;

    if (HalpNewTable(&Physical) == NULL) {
        return 0;
    }

    return Physical;
}


BOOLEAN
HalpIdentityMap (
    IN ULONG64 Table,
    IN ULONG64 Physical,
    IN ULONG64 Length,
    IN BOOLEAN Device
    )

/*++

Routine Description:

    Maps a range of physical addresses at those addresses in a table of
    HalpCreateIdentityTable.

Arguments:

    Table - Supplies the physical address of the table.

    Physical - Supplies the first address.

    Length - Supplies the number of bytes.

    Device - Supplies whether the range is device registers or memory.

Return Value:

    TRUE if the range is mapped.

--*/

{

    static const ULONG Shifts[3] = { 39, 30, 21 };
    ULONG64 Address;
    ULONG64 End = Physical + Length;
    ULONG64 Next;
    PULONG64 Level;
    ULONG Index;
    ULONG i;

    for (Address = Physical & ~(ULONG64)(PAGE_SIZE - 1); Address < End; Address += PAGE_SIZE) {
        if ((Address >> 47) != 0) {
            return FALSE;
        }

        Level = HalpTableOf(Table);
        for (i = 0; (i < 3) && (Level != NULL); i += 1) {
            Index = (ULONG)((Address >> Shifts[i]) & 0x1ff);
            if (Level[Index] == 0) {
                if (HalpNewTable(&Next) == NULL) {
                    return FALSE;
                }

                Level[Index] = Next | HAL_TABLE_ENTRY;
            }

            Level = HalpTableOf(Level[Index] & HAL_ENTRY_ADDRESS);
        }

        if (Level == NULL) {
            return FALSE;
        }

        Level[(Address >> PAGE_SHIFT) & 0x1ff] =
            Address | ((Device != FALSE) ? HAL_DEVICE_ENTRY : HAL_MEMORY_ENTRY);
    }

    return TRUE;
}


VOID
HalpCleanIdentityTables (
    VOID
    )

/*++

Routine Description:

    Writes the tables made here back from the data cache, for a processor
    that reads them before its caches are on.

--*/

{

    ULONG i;

    for (i = 0; i < HalpTablePageCount; i += 1) {
        HalpCleanDcacheRange(HalpTablePages[i].Virtual, PAGE_SIZE);
    }
}


VOID
HalpInitializeFirmwareCalls (
    IN PLOADER_PARAMETER_BLOCK LoaderBlock
    )

/*++

Routine Description:

    Makes the table the run-time services of the firmware are called on,
    from the firmware's memory map in the loader block (phase 1: the pool
    is there, and the loader block still is). Without it the services are
    not called, and the time is not known.

Arguments:

    LoaderBlock - Supplies a pointer to the loader parameter block.

--*/

{

    PARM64_LOADER_BLOCK Block = &LoaderBlock->u.Arm64;
    PUCHAR Descriptor = (PUCHAR)Block->EfiMemoryMap;
    PUCHAR End = Descriptor + Block->EfiMemoryMapSize;
    ULONG64 Table;
    ULONG Type;

    KeInitializeSpinLock(&HalpFirmwareLock);
    if ((Block->EfiSystemTable == 0) || (Descriptor == NULL) || (Block->EfiDescriptorSize < 40)) {
        return;
    }

    //
    // (The Raspberry Pi's firmware has no run-time services: the clock is
    // one in memory, halrpi.c.)
    //

    if (HalpRaspberryPi) {
        HalpRaspberryPiClockStart(LoaderBlock);
        return;
    }

    Table = HalpCreateIdentityTable();
    if (Table == 0) {
        return;
    }

    for (; (Descriptor + Block->EfiDescriptorSize) <= End; Descriptor += Block->EfiDescriptorSize) {
        if ((EFI_DESCRIPTOR_ATTRIBUTE(Descriptor) & EFI_MEMORY_RUNTIME) == 0) {
            continue;
        }

        Type = EFI_DESCRIPTOR_TYPE(Descriptor);
        if (HalpIdentityMap(Table,
                            EFI_DESCRIPTOR_START(Descriptor),
                            EFI_DESCRIPTOR_PAGES(Descriptor) << PAGE_SHIFT,
                            (BOOLEAN)((Type == EFI_MEMORY_MAPPED_IO) ||
                                      (Type == EFI_MEMORY_MAPPED_IO_PORT_SPACE))) == FALSE) {

            HalDisplayString((PUCHAR)"HAL: the firmware's run-time services could not be mapped: no real time clock\n");
            return;
        }
    }

    HalpFirmwareSystemTable = Block->EfiSystemTable;
    HalpFirmwareTable = Table;
}


static
BOOLEAN
HalpRuntimeService (
    IN ULONG Service,
    IN PVOID Argument1,
    IN PVOID Argument2
    )

/*++

Routine Description:

    Calls a run-time service of the firmware that takes two arguments, on
    the table that maps the firmware where it runs.

Arguments:

    Service - Supplies the place of the service in the table of the
        run-time services.

    Argument1, Argument2 - Supply its arguments (addresses of the system:
        the system half of the translation stays).

Return Value:

    TRUE if the service returned success.

--*/

{

    ULONG64 Function;
    ULONG64 Status;
    ULONG64 Services;
    ULONG64 Table;
    ULONG64 Psr;

    if (HalpFirmwareTable == 0) {
        return FALSE;
    }

    Psr = HalpDisableInterrupts();
    KiAcquireSpinLock(&HalpFirmwareLock);
    Table = HalpSwitchUserTable(HalpFirmwareTable);
    Services = *(PULONG64)(ULONG_PTR)(HalpFirmwareSystemTable + EFI_SYSTEM_TABLE_RUNTIME_SERVICES);
    Function = (Services != 0) ? *(PULONG64)(ULONG_PTR)(Services + Service) : 0;
    Status = (Function != 0) ?
                 HalpCallFirmware(Function, (ULONG64)(ULONG_PTR)Argument1, (ULONG64)(ULONG_PTR)Argument2) :
                 (ULONG64)-1;

    HalpSwitchUserTable(Table);
    KiReleaseSpinLock(&HalpFirmwareLock);
    HalpRestoreInterrupts(Psr);
    return (BOOLEAN)(Status == 0);
}


BOOLEAN
HalQueryRealTimeClock (
    OUT PTIME_FIELDS TimeFields
    )

/*++

Routine Description:

    This routine queries the realtime clock: the firmware's GetTime.

Arguments:

    TimeFields - Supplies a pointer to a time structure that receives
        the realtime clock information.

Return Value:

    If the firmware told a time that is one, then a value of TRUE is
    returned. Otherwise, a value of FALSE is returned.

--*/

{

    static const UCHAR Offsets[12] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
    HALP_EFI_TIME Time;
    ULONG Year;

    if (HalpRaspberryPi) {
        return HalpRaspberryPiQueryClock(TimeFields);
    }

    RtlZeroMemory(&Time, sizeof(Time));
    if ((HalpRuntimeService(EFI_RUNTIME_GET_TIME, &Time, NULL) == FALSE) ||
        (Time.Year < 1998) || (Time.Year > 9999) ||
        (Time.Month < 1) || (Time.Month > 12) ||
        (Time.Day < 1) || (Time.Day > 31) ||
        (Time.Hour > 23) || (Time.Minute > 59) || (Time.Second > 59)) {

        return FALSE;
    }

    TimeFields->Year = (CSHORT)Time.Year;
    TimeFields->Month = (CSHORT)Time.Month;
    TimeFields->Day = (CSHORT)Time.Day;
    TimeFields->Hour = (CSHORT)Time.Hour;
    TimeFields->Minute = (CSHORT)Time.Minute;
    TimeFields->Second = (CSHORT)Time.Second;
    TimeFields->Milliseconds = (CSHORT)((Time.Nanosecond / 1000000) % 1000);

    //
    // The day of the week, Sunday zero.
    //

    Year = Time.Year - ((Time.Month < 3) ? 1 : 0);
    TimeFields->Weekday =
        (CSHORT)((Year + Year / 4 - Year / 100 + Year / 400 + Offsets[Time.Month - 1] + Time.Day) % 7);

    return TRUE;
}


BOOLEAN
HalSetRealTimeClock (
    IN PTIME_FIELDS TimeFields
    )

/*++

Routine Description:

    This routine sets the realtime clock: the firmware's SetTime, with the
    time zone and the daylight saving the firmware has.

Arguments:

    TimeFields - Supplies a pointer to a time structure that specifies the
        realtime clock information.

Return Value:

    If the firmware took the time, then a value of TRUE is returned.
    Otherwise, a value of FALSE is returned.

--*/

{

    HALP_EFI_TIME Time;

    if (HalpRaspberryPi) {
        return HalpRaspberryPiSetClock(TimeFields);
    }

    RtlZeroMemory(&Time, sizeof(Time));
    if (HalpRuntimeService(EFI_RUNTIME_GET_TIME, &Time, NULL) == FALSE) {
        Time.TimeZone = 2047;
        Time.Daylight = 0;
    }

    Time.Year = (USHORT)TimeFields->Year;
    Time.Month = (UCHAR)TimeFields->Month;
    Time.Day = (UCHAR)TimeFields->Day;
    Time.Hour = (UCHAR)TimeFields->Hour;
    Time.Minute = (UCHAR)TimeFields->Minute;
    Time.Second = (UCHAR)TimeFields->Second;
    Time.Pad1 = 0;
    Time.Nanosecond = (ULONG)TimeFields->Milliseconds * 1000000;
    Time.Pad2 = 0;
    return HalpRuntimeService(EFI_RUNTIME_SET_TIME, &Time, NULL);
}
