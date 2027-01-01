/*++

Module Name:

    halfw.c

Abstract:

    The calls of the firmware's run-time services from the RISC-V HAL, and
    the real time clock, which is the firmware's to tell (GetTime, SetTime).

    The loader left the run-time services as the firmware runs them itself,
    at their physical addresses. The HAL makes an address space for them: its
    first half maps what the firmware's memory map marks as run-time (code,
    data, the registers of the devices the services use) at its physical
    address, its second half is the system's. For the time of a call it is
    the address space of the calling processor, with interrupts disabled, one
    call at a time.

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

typedef ULONG64 (*PHALP_RUNTIME_SERVICE)(PVOID Argument1, PVOID Argument2);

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
// Table entries: a pointer to a table; a page of memory (read, written and
// executed); a page of registers, with its memory type where there is one.
//

#define HAL_ENTRY_VALID     0x01UI64
#define HAL_ENTRY_MEMORY    0xCFUI64            // V, R, W, X, A, D
#define HAL_ENTRY_DEVICE    0xC7UI64            // V, R, W, A, D
#define HAL_ENTRY_TYPE(Policy) ((ULONG64)(Policy) << 61)
#define HAL_ENTRY_FRAME(Entry) (((Entry) >> 10) & 0xFFFFFFFFFFFUI64)
#define HAL_TABLE(Frame)    ((PULONG64)HAL_MEMORY((ULONG64)(Frame) << PAGE_SHIFT))

static KSPIN_LOCK HalpFirmwareLock;
static PULONG64 HalpFirmwareRoot;
static ULONG64 HalpFirmwareSatp;
static ULONG64 HalpFirmwareSystemTable;


static
PULONG64
HalpNewTable (
    OUT PULONG64 Frame
    )

{

    PULONG64 Table = ExAllocatePoolWithTag(NonPagedPool, PAGE_SIZE, 'tIpH');

    if (Table != NULL) {
        RtlZeroMemory(Table, PAGE_SIZE);
        *Frame = (ULONG64)MmGetPhysicalAddress(Table).QuadPart >> PAGE_SHIFT;
    }

    return Table;
}


static
BOOLEAN
HalpIdentityMapRange (
    IN PULONG64 Root,
    IN ULONG64 Physical,
    IN ULONG64 Length,
    IN BOOLEAN Device
    )

/*++

Routine Description:

    Maps a range of physical addresses at those addresses, two megabytes at
    once where the range has them whole.

Return Value:

    TRUE if the range is mapped.

--*/

{

    ULONG64 Attributes = HAL_ENTRY_MEMORY;
    ULONG64 Address;
    ULONG64 End = Physical + Length;
    ULONG64 Frame;
    ULONG64 Step;
    PULONG64 Entry;

    if (Device) {
        Attributes = HAL_ENTRY_DEVICE;
        if ((KeProcessorExtensions & KRISCV64_SVPBMT) != 0) {
            Attributes |= HAL_ENTRY_TYPE(UNCACHED_POLICY);
        }
    }

    for (Address = Physical & ~(ULONG64)(PAGE_SIZE - 1); Address < End; Address += Step) {
        if ((Address >> 38) != 0) {
            return FALSE;
        }

        Entry = Root + ((Address >> 30) & 0x1FF);
        if (*Entry == 0) {
            if (HalpNewTable(&Frame) == NULL) {
                return FALSE;
            }

            *Entry = (Frame << 10) | HAL_ENTRY_VALID;
        }

        Entry = HAL_TABLE(HAL_ENTRY_FRAME(*Entry)) + ((Address >> 21) & 0x1FF);
        Step = 0x200000;
        if ((*Entry & 0xE) != 0) {
            Step -= Address & 0x1FFFFF;         // (mapped already)
            continue;
        }

        if ((*Entry == 0) && ((Address & 0x1FFFFF) == 0) && ((End - Address) >= 0x200000)) {
            *Entry = ((Address >> PAGE_SHIFT) << 10) | Attributes;
            continue;
        }

        if (*Entry == 0) {
            if (HalpNewTable(&Frame) == NULL) {
                return FALSE;
            }

            *Entry = (Frame << 10) | HAL_ENTRY_VALID;
        }

        Entry = HAL_TABLE(HAL_ENTRY_FRAME(*Entry)) + ((Address >> PAGE_SHIFT) & 0x1FF);
        *Entry = ((Address >> PAGE_SHIFT) << 10) | Attributes;
        Step = PAGE_SIZE;
    }

    return TRUE;
}


VOID
HalpInitializeFirmwareCalls (
    IN PLOADER_PARAMETER_BLOCK LoaderBlock
    )

/*++

Routine Description:

    Makes the address space the run-time services of the firmware are called
    in, from the firmware's memory map in the loader block (phase 1: the pool
    is there, and the loader block still is). Without it the services are not
    called, and the time is not known.

Arguments:

    LoaderBlock - Supplies a pointer to the loader parameter block.

--*/

{

    PRISCV64_LOADER_BLOCK Block = &LoaderBlock->u.RiscV64;
    PUCHAR Descriptor = (PUCHAR)Block->EfiMemoryMap;
    PUCHAR End = Descriptor + Block->EfiMemoryMapSize;
    PULONG64 Root;
    ULONG64 Frame;
    ULONG Type;

    KeInitializeSpinLock(&HalpFirmwareLock);
    if ((Block->EfiSystemTable == 0) || (Descriptor == NULL) || (Block->EfiDescriptorSize < 40)) {
        return;
    }

    Root = HalpNewTable(&Frame);
    if (Root == NULL) {
        return;
    }

    for (; (Descriptor + Block->EfiDescriptorSize) <= End; Descriptor += Block->EfiDescriptorSize) {
        if ((EFI_DESCRIPTOR_ATTRIBUTE(Descriptor) & EFI_MEMORY_RUNTIME) == 0) {
            continue;
        }

        Type = EFI_DESCRIPTOR_TYPE(Descriptor);
        if (HalpIdentityMapRange(Root,
                                 EFI_DESCRIPTOR_START(Descriptor),
                                 EFI_DESCRIPTOR_PAGES(Descriptor) << PAGE_SHIFT,
                                 (BOOLEAN)((Type == EFI_MEMORY_MAPPED_IO) ||
                                           (Type == EFI_MEMORY_MAPPED_IO_PORT_SPACE))) == FALSE) {

            HalDisplayString((PUCHAR)"HAL: the firmware's run-time services could not be mapped: no real time clock\n");
            return;
        }
    }

    HalpFirmwareSystemTable = Block->EfiSystemTable;
    HalpFirmwareSatp = RISCV64_SATP_SV39 | Frame;
    HalpFirmwareRoot = Root;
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

    Calls a run-time service of the firmware that takes two arguments, in the
    address space that maps the firmware where it runs.

Arguments:

    Service - Supplies the place of the service in the table of the
        run-time services.

    Argument1, Argument2 - Supply its arguments (addresses of the system,
        which are there in that address space too).

Return Value:

    TRUE if the service returned success.

--*/

{

    PHALP_RUNTIME_SERVICE Function = NULL;
    PULONG64 Current;
    ULONG64 Status = (ULONG64)-1;
    ULONG64 Services;
    ULONG64 Enable;
    ULONG64 Satp;
    ULONG Index;

    if (HalpFirmwareRoot == NULL) {
        return FALSE;
    }

    Enable = HalpDisableInterrupts();
    KiAcquireSpinLock(&HalpFirmwareLock);

    //
    // The system's half is that of the address space in force: the stack is
    // in it, and what the arguments name.
    //

    Satp = __riscv_read_csr(satp);
    Current = HAL_TABLE(Satp & RISCV64_SATP_FRAME);
    for (Index = 256; Index < 512; Index += 1) {
        HalpFirmwareRoot[Index] = Current[Index];
    }

    KeMemoryBarrier();
    __riscv_write_csr(satp, HalpFirmwareSatp);
    KiRiscv64FlushTb();
    Services = *(volatile ULONG64 *)(ULONG_PTR)(HalpFirmwareSystemTable + EFI_SYSTEM_TABLE_RUNTIME_SERVICES);
    if (Services != 0) {
        Function = *(PHALP_RUNTIME_SERVICE volatile *)(ULONG_PTR)(Services + Service);
    }

    if (Function != NULL) {
        Status = Function(Argument1, Argument2);
    }

    __riscv_write_csr(satp, Satp);
    KiRiscv64FlushTb();
    KiReleaseSpinLock(&HalpFirmwareLock);
    HalpRestoreInterrupts(Enable);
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
