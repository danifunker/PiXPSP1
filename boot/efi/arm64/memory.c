/*++

Module Name:

    memory.c

Abstract:

    The memory of the ARM64 loader (in place of ia64\memory.c and the IA64
    parts of sumain.c).

    The loader is an EFI program: the firmware has loaded it somewhere in
    memory and runs it on the firmware's page tables, which map memory at its
    physical addresses in the first half of the address space (TTBR0_EL1).
    The second half belongs to no one while the firmware runs, and it is where
    the kernel lives. So the loader:

      - takes one run of memory from the firmware at its start (the arena),
        below 4 GB, and allocates everything it loads from it: BlUsableBase
        and BlUsableLimit are its bounds. The loader library computes
        addresses from 32-bit page numbers, as on every machine;

      - builds the kernel's top level page table at once, with the arena and
        the loader's own image mapped at KSEG0_BASE plus their physical
        addresses, and gives its second half to TTBR1_EL1. From then on the
        loader reaches what it loads through KSEG0, as the loader of every
        other machine does, and the firmware's memory at its physical
        addresses; the image is relocated to run in KSEG0 (miscc.c), so that
        what the loader block points at in the loader's own data is where
        the kernel will find it;

      - describes the rest of memory by the firmware's map: what the firmware
        gives up when its boot services end is free to the kernel
        (firmware temporary), what it keeps is firmware permanent.

    The page tables are the kernel's: four levels, one top level table for
    both halves of the address space (ntos\inc\arm64.h), mapped onto
    themselves at PXE_SELFMAP. An entry that points at a table is written so
    that it is also a valid entry for a page when the processor reaches it
    through the self map: the bits of a page's attributes are ignored in it.

--*/

#include "bldr.h"
#include "bootarm64.h"
#include "efi.h"
#include "extern.h"

extern ULONGLONG MemoryMapKey;

//
// The descriptors of memory the ARC emulation hands out (arcemul.c), built
// here.
//

PMEMORY_DESCRIPTOR MDArray;
ULONG NumberDescriptors = 0;
ULONG MaxDescriptors = 0;

//
// The arena, the pages at its start kept for page tables and how many of
// them are in use, the top level table and the loader's own image: physical
// addresses, set before the image is relocated.
//

ULONGLONG BlArm64ArenaBase;
ULONG BlArm64ArenaPages;
ULONG BlArm64TablePoolPages;
ULONG BlArm64TablePagesUsed;
ULONGLONG BlArm64RootTable;
ULONGLONG BlArm64LoaderBase;
ULONGLONG BlArm64LoaderSize;
ULONG BlArm64EntryLevel;

//
// The buffer the shared sources format their trace messages in.
//

WCHAR DebugBuffer[512];

//
// The sizes of the arena that are tried, in megabytes, and the pages of
// tables kept beyond those the arena itself needs: the loader's image, the
// shared data page, the HAL's range and the levels above them.
//

static const ULONG BlArm64ArenaSizes[] = { 256, 128, 96, 64, 48 };

#define ARENA_EXTRA_TABLES (64 + (ULONG)(HAL_VA_SIZE >> PDI_SHIFT))

//
// (RISC-V shares this file. Its page tables are not these: from here to
// BlArm64TakeMemory, and where they are first made in it, riscv64\tables.c
// has its own.)
//

#define EFI_PAGE_SHIFT_4K 12

#if !defined(_RISCV64_)

#define PXE_INDEX(Va) ((ULONG)(((Va) >> PXI_SHIFT) & 0x1ff))
#define PPE_INDEX(Va) ((ULONG)(((Va) >> PPI_SHIFT) & 0x1ff))
#define PDE_INDEX(Va) ((ULONG)(((Va) >> PDI_SHIFT) & 0x1ff))
#define PTE_INDEX(Va) ((ULONG)(((Va) >> PTI_SHIFT) & 0x1ff))


static
ULONGLONG
BlpArm64AllocateTable (
    VOID
    )

/*++

Routine Description:

    Takes a page for a page table from the pool at the start of the arena.
    The page is zero (the pool is cleared when the arena is taken).

Return Value:

    The physical address of the page, or zero if the pool is used up.

--*/

{
    ULONGLONG Page;

    if (BlArm64TablePagesUsed >= BlArm64TablePoolPages) {
        return 0;
    }

    Page = BlArm64ArenaBase + ((ULONGLONG)BlArm64TablePagesUsed << PAGE_SHIFT);
    BlArm64TablePagesUsed += 1;
    return Page;
}


static
VOID
BlpArm64MakeEntry (
    OUT PHARDWARE_PTE Entry,
    IN ULONGLONG PhysicalAddress,
    IN BOOLEAN Device,
    IN BOOLEAN Execute
    )

/*++

Routine Description:

    Writes an entry for a page of the system or for a page table: valid,
    the kernel's alone to read and write, global.

--*/

{
    HARDWARE_PTE Pte;

    *(PULONGLONG)&Pte = 0;
    Pte.Valid = 1;
    Pte.Table = 1;
    Pte.CachePolicy = Device ? UNCACHED_POLICY : CACHED_POLICY;
    Pte.Shared = Device ? 0 : 3;
    Pte.Accessed = 1;
    Pte.PageFrameNumber = PhysicalAddress >> PAGE_SHIFT;
    Pte.UserNoExecute = 1;
    Pte.PrivilegedNoExecute = Execute ? 0 : 1;
    Pte.Dirty = 1;
    Pte.Write = 1;

    //
    // (The tables are reached at their physical addresses, which the
    // firmware maps until the loader leaves it.)
    //

    *(volatile HARDWARE_PTE *)Entry = Pte;
}


static
PHARDWARE_PTE
BlpArm64NextTable (
    IN PHARDWARE_PTE Table,
    IN ULONG Index
    )

/*++

Routine Description:

    Returns the table an entry of a higher level table points at, making it
    if there is none yet.

Return Value:

    The table (at its physical address), or NULL if no page is left for it.

--*/

{
    ULONGLONG Next;

    if (Table[Index].Valid == 0) {
        Next = BlpArm64AllocateTable();
        if (Next == 0) {
            return NULL;
        }
        BlpArm64MakeEntry(&Table[Index], Next, FALSE, FALSE);
    }

    return (PHARDWARE_PTE)((ULONGLONG)Table[Index].PageFrameNumber << PAGE_SHIFT);
}


ARC_STATUS
BlArm64ReserveTables (
    IN ULONGLONG VirtualAddress,
    IN ULONGLONG Size
    )

/*++

Routine Description:

    Makes the page tables of a range of the system's addresses, down to the
    last level, without mapping a page: the kernel and the HAL find them in
    place for what they map before memory management runs.

--*/

{
    PHARDWARE_PTE Table;
    ULONGLONG Va;
    ULONGLONG End;

    End = VirtualAddress + Size - 1;
    for (Va = VirtualAddress & ~((1UI64 << PDI_SHIFT) - 1); ; Va += 1UI64 << PDI_SHIFT) {
        Table = (PHARDWARE_PTE)BlArm64RootTable;
        if (((Table = BlpArm64NextTable(Table, PXE_INDEX(Va))) == NULL) ||
            ((Table = BlpArm64NextTable(Table, PPE_INDEX(Va))) == NULL) ||
            ((Table = BlpArm64NextTable(Table, PDE_INDEX(Va))) == NULL)) {
            return ENOMEM;
        }
        if ((End - Va) < (1UI64 << PDI_SHIFT)) {
            break;
        }
    }

    return ESUCCESS;
}


ARC_STATUS
BlArm64MapPages (
    IN ULONGLONG VirtualAddress,
    IN ULONGLONG PhysicalAddress,
    IN ULONG PageCount,
    IN BOOLEAN Device
    )

/*++

Routine Description:

    Maps pages of physical memory at an address of the system half, in the
    kernel's page tables.

Arguments:

    VirtualAddress - the address of the first page.

    PhysicalAddress - the physical address of the first page.

    PageCount - the number of pages.

    Device - TRUE for the registers of a device (not cached, not executed),
        FALSE for memory.

Return Value:

    ESUCCESS, or ENOMEM if the pages kept for tables are used up.

--*/

{
    PHARDWARE_PTE Table;
    ULONGLONG Va;
    ULONGLONG Pa;

    Va = VirtualAddress;
    Pa = PhysicalAddress;
    while (PageCount != 0) {
        Table = (PHARDWARE_PTE)BlArm64RootTable;
        if (((Table = BlpArm64NextTable(Table, PXE_INDEX(Va))) == NULL) ||
            ((Table = BlpArm64NextTable(Table, PPE_INDEX(Va))) == NULL) ||
            ((Table = BlpArm64NextTable(Table, PDE_INDEX(Va))) == NULL)) {
            return ENOMEM;
        }
        BlpArm64MakeEntry(&Table[PTE_INDEX(Va)], Pa, Device, (BOOLEAN)!Device);
        Va += PAGE_SIZE;
        Pa += PAGE_SIZE;
        PageCount -= 1;
    }

    return ESUCCESS;
}


static
VOID
BlpArm64Level1Table (
    IN PULONGLONG Table,
    IN ULONG Entries,
    IN ULONG Level
    )

/*++

Routine Description:

    Makes one table of the firmware's translation, and the tables below it,
    good for exception level 1 (BlArm64Level1Tables).

Arguments:

    Table - the table.

    Entries - the number of its entries.

    Level - its level: 3 is a table of pages.

--*/

{
    ULONGLONG Entry;
    ULONG i;

    for (i = 0; i < Entries; i += 1) {
        Entry = Table[i];
        if ((Entry & 1) == 0) {
            continue;
        }
        if ((Level < 3) && ((Entry & 2) != 0)) {
            BlpArm64Level1Table((PULONGLONG)(Entry & 0x0000FFFFFFFFF000UI64), 512, Level + 1);
        } else if ((Entry & 0x40) != 0) {
            Table[i] = Entry & ~0x40UI64;
        }
    }
}


VOID
BlArm64Level1Tables (
    VOID
    )

/*++

Routine Description:

    Prepares the translation of firmware that runs at exception level 2 for
    use at level 1, before the loader takes the firmware there
    (BlArm64LeaveLevel2).

    The entries of the two levels have the same form but for the access
    permission bit that at level 1 opens a page to level 0, user mode: level
    2 has no user mode below it and ignores the bit, and firmware may leave
    it set. At level 1 a page that user mode can write is one that
    privileged code cannot execute, which would stop the firmware at its
    next instruction. The bit is cleared in every entry; level 2 does not
    notice.

    (The bit that keeps level 2 from executing a page is, at level 1, the
    one that keeps user mode from it: at level 1 the firmware's data is
    executable to the firmware. Nothing depends on it.)

    Only the granule of 4 KB is known here, which is what UEFI demands.

--*/

{
    ULONGLONG Control = BlArm64Level2Control();
    ULONG Bits;
    ULONG Level;

    if (((Control >> 14) & 3) != 0) {
        return;
    }

    //
    // The level of the first table and the number of its entries follow
    // from the size of the address space: 12 bits of a page and 9 bits for
    // each level.
    //

    Bits = 64 - (ULONG)(Control & 0x3f);
    if ((Bits < 25) || (Bits > 48)) {
        return;
    }
    Level = 3 - ((Bits - 13) / 9);
    BlpArm64Level1Table((PULONGLONG)(BlArm64Level2Table() & 0x0000FFFFFFFFF000UI64),
                        1 << (Bits - 12 - (9 * (3 - Level))),
                        Level);
}

#endif // !defined(_RISCV64_)


EFI_STATUS
BlArm64TakeMemory (
    IN EFI_HANDLE ImageHandle,
    IN EFI_SYSTEM_TABLE *SystemTable
    )

/*++

Routine Description:

    The first thing the loader does (main, miscc.c), still running where the
    firmware put it: takes the arena from the firmware, builds the top level
    page table with the arena and the loader's image at their addresses in
    KSEG0, and has the processor use it for the system half of the address
    space.

Arguments:

    ImageHandle - the handle of the loader's image.

    SystemTable - the firmware's system table.

Return Value:

    EFI_SUCCESS, or the reason there is no memory for the loader.

--*/

{
    EFI_GUID LoadedImage = LOADED_IMAGE_PROTOCOL;
    EFI_BOOT_SERVICES *Bs = SystemTable->BootServices;
    EFI_LOADED_IMAGE *Image;
    EFI_PHYSICAL_ADDRESS Address;
    EFI_STATUS Status;
    ULONG Pages;
    ULONG i;

    Status = Bs->HandleProtocol(ImageHandle, &LoadedImage, &Image);
    if (EFI_ERROR(Status)) {
        return Status;
    }
    BlArm64LoaderBase = (ULONGLONG)Image->ImageBase;
    BlArm64LoaderSize = (Image->ImageSize + PAGE_SIZE - 1) & ~((ULONGLONG)PAGE_SIZE - 1);

    //
    // The arena: the largest of the sizes the firmware has in one piece
    // below 4 GB.
    //

    Status = EFI_OUT_OF_RESOURCES;
    for (i = 0; i < sizeof(BlArm64ArenaSizes) / sizeof(BlArm64ArenaSizes[0]); i += 1) {
        Pages = BlArm64ArenaSizes[i] << (20 - PAGE_SHIFT);
        Address = 0xffffffff;
        Status = Bs->AllocatePages(AllocateMaxAddress, EfiLoaderData, Pages, &Address);
        if (!EFI_ERROR(Status)) {
            break;
        }
    }
    if (EFI_ERROR(Status)) {
        return Status;
    }

    BlArm64ArenaBase = Address;
    BlArm64ArenaPages = Pages;

    //
    // The pages for tables: one for each 2 MB of the arena, and the rest.
    //

    BlArm64TablePoolPages = (Pages >> (PDI_SHIFT - PTI_SHIFT)) + ARENA_EXTRA_TABLES;
    BlArm64TablePagesUsed = 0;
    RtlZeroMemory((PVOID)BlArm64ArenaBase, (SIZE_T)BlArm64TablePoolPages << PAGE_SHIFT);

    //
    // The top level table, mapped onto itself, and the two ranges.
    //

#if defined(_RISCV64_)
    if (BlRiscv64MakeTables() != ESUCCESS) {
        return EFI_OUT_OF_RESOURCES;
    }
#else
    BlArm64RootTable = BlpArm64AllocateTable();
    BlpArm64MakeEntry(&((PHARDWARE_PTE)BlArm64RootTable)[PXE_INDEX(PXE_SELFMAP)],
                      BlArm64RootTable,
                      FALSE,
                      FALSE);
#endif

    if ((BlArm64MapPages(KSEG0_BASE | BlArm64ArenaBase,
                         BlArm64ArenaBase,
                         BlArm64ArenaPages,
                         FALSE) != ESUCCESS) ||
        (BlArm64MapPages(KSEG0_BASE | BlArm64LoaderBase,
                         BlArm64LoaderBase,
                         (ULONG)(BlArm64LoaderSize >> PAGE_SHIFT),
                         FALSE) != ESUCCESS)) {
        return EFI_OUT_OF_RESOURCES;
    }

    BlArm64EnableSystemHalf(BlArm64RootTable);
    return EFI_SUCCESS;
}


MEMORY_TYPE
BlArm64MemoryType (
    IN UINT32 EfiType
    )

/*++

Routine Description:

    Says what a range of the firmware's memory map is to the system.

Return Value:

    MemoryFirmwareTemporary for what is free once the firmware's boot
    services have ended, MemoryFirmwarePermanent for what the firmware keeps,
    MemoryBad, or MemoryMaximum for what is not memory.

--*/

{
    switch (EfiType) {
    case EfiConventionalMemory:
    case EfiLoaderCode:
    case EfiLoaderData:
    case EfiBootServicesCode:
    case EfiBootServicesData:
        return MemoryFirmwareTemporary;

    case EfiUnusableMemory:
        return MemoryBad;

    case EfiMemoryMappedIO:
    case EfiMemoryMappedIOPortSpace:
        return MemoryMaximum;

    //
    // The firmware's run time services and their data, the ACPI tables and
    // the memory ACPI keeps, and whatever else the firmware reserves or
    // this loader does not know.
    //

    default:
        return MemoryFirmwarePermanent;
    }
}


static
VOID
BlpArm64InsertRange (
    IN ULONGLONG Start,
    IN ULONGLONG End,
    IN MEMORY_TYPE Type
    )

/*++

Routine Description:

    Enters a range of the firmware's memory map in the descriptors, cut
    where the loader's own ranges begin and end: the page tables at the
    start of the arena (memory management's data, which the kernel keeps),
    the rest of the arena (free: what the loader allocates from) and the
    loader's image (the loaded program).

Arguments:

    Start, End - the range, as page numbers.

    Type - what the firmware's map says the range is.

--*/

{
    ULONGLONG Cut[6];
    MEMORY_TYPE CutType[3];
    ULONGLONG Next;
    MEMORY_TYPE This;
    ULONG i;

    Cut[0] = BlArm64ArenaBase >> PAGE_SHIFT;
    Cut[1] = Cut[0] + BlArm64TablePoolPages;
    CutType[0] = (MEMORY_TYPE)LoaderMemoryData;
    Cut[2] = Cut[1];
    Cut[3] = Cut[0] + BlArm64ArenaPages;
    CutType[1] = MemoryFree;
    Cut[4] = BlArm64LoaderBase >> PAGE_SHIFT;
    Cut[5] = Cut[4] + (BlArm64LoaderSize >> PAGE_SHIFT);
    CutType[2] = MemoryLoadedProgram;

    while (Start < End) {
        Next = End;
        This = Type;
        for (i = 0; i < 3; i += 1) {
            if ((Start >= Cut[2 * i]) && (Start < Cut[2 * i + 1])) {
                This = CutType[i];
                if (Cut[2 * i + 1] < Next) {
                    Next = Cut[2 * i + 1];
                }
                break;
            }
            if ((Start < Cut[2 * i]) && (Cut[2 * i] < Next)) {
                Next = Cut[2 * i];
            }
        }
        if (This != MemoryMaximum) {
            InsertDescriptor((ULONG)Start, (ULONG)(Next - Start), This);
        }
        Start = Next;
    }
}


VOID
ConstructMemoryDescriptors (
    VOID
    )

/*++

Routine Description:

    Builds the memory descriptors of the ARC emulation (MDArray) from the
    firmware's memory map, as sumain.c does for IA64. The arena is the only
    free memory there is for the loader; the rest of what the firmware has
    free, and what it will free, is firmware temporary: the kernel takes it.

    The firmware may still take memory after this, where this map says there
    is none in use. That is right as long as it gives the memory up with its
    boot services; BlSetupForNt looks at the map again when they have ended.

Return Value:

    None. A failure ends the program.

--*/

{
    EFI_MEMORY_DESCRIPTOR *EfiMd;
    EFI_MEMORY_DESCRIPTOR *Md;
    EFI_STATUS Status;
    ULONGLONG MemoryMapSize;
    ULONGLONG BufferSize;
    ULONGLONG DescriptorSize;
    ULONG DescriptorVersion;
    ULONGLONG Start;
    ULONGLONG End;
    ULONG Count;
    ULONG i;

    //
    // The size of the map, with room for what the two allocations below
    // add to it.
    //

    MemoryMapSize = 0;
    Status = EfiBS->GetMemoryMap(&MemoryMapSize,
                                 NULL,
                                 &MemoryMapKey,
                                 &DescriptorSize,
                                 &DescriptorVersion);
    if (Status != EFI_BUFFER_TOO_SMALL) {
        EfiST->ConOut->OutputString(EfiST->ConOut, L"SuMain: GetMemoryMap failed\r\n");
        EfiBS->Exit(EfiImageHandle, Status, 0, 0);
    }

    BufferSize = MemoryMapSize + 8 * DescriptorSize;
    Count = (ULONG)(BufferSize / DescriptorSize);
    EfiMd = NULL;
    MDArray = NULL;
    Status = EfiBS->AllocatePool(EfiLoaderData, BufferSize, &EfiMd);
    if (!EFI_ERROR(Status)) {

        //
        // (A range of the map is cut in at most seven by the loader's three
        // ranges; the array ends with an empty descriptor.)
        //

        MaxDescriptors = Count + 8;
        Status = EfiBS->AllocatePool(EfiLoaderData,
                                     (MaxDescriptors + 1) * sizeof(MEMORY_DESCRIPTOR),
                                     &MDArray);
    }
    if (EFI_ERROR(Status)) {
        EfiST->ConOut->OutputString(EfiST->ConOut, L"SuMain: AllocatePool failed\r\n");
        EfiBS->Exit(EfiImageHandle, Status, 0, 0);
    }
    RtlZeroMemory(MDArray, (MaxDescriptors + 1) * sizeof(MEMORY_DESCRIPTOR));

    MemoryMapSize = BufferSize;
    Status = EfiBS->GetMemoryMap(&MemoryMapSize,
                                 EfiMd,
                                 &MemoryMapKey,
                                 &DescriptorSize,
                                 &DescriptorVersion);
    if (EFI_ERROR(Status)) {
        EfiST->ConOut->OutputString(EfiST->ConOut, L"SuMain: GetMemoryMap failed\r\n");
        EfiBS->Exit(EfiImageHandle, Status, 0, 0);
    }

    Md = EfiMd;
    for (i = 0; i < (ULONG)(MemoryMapSize / DescriptorSize); i += 1) {
        Start = Md->PhysicalStart >> EFI_PAGE_SHIFT_4K;
        End = Start + Md->NumberOfPages;

        //
        // (A page number is 32 bits in the loader's descriptors and in the
        // kernel's: memory beyond 2^44 is not described.)
        //

        if (End > 0xffffffffUI64) {
            End = 0xffffffffUI64;
        }
        if (Start < End) {
            BlpArm64InsertRange(Start, End, BlArm64MemoryType(Md->Type));
        }
        Md = (EFI_MEMORY_DESCRIPTOR *)((PUCHAR)Md + DescriptorSize);
    }

    EfiBS->FreePool(EfiMd);
}


ARC_STATUS
InitializeMemorySubsystem (
    PBOOT_CONTEXT BootContext
    )

/*++

Routine Description:

    Called when the loader's globals are set up (entry.c): the memory is
    in place since the loader's first instructions, so this only gives the
    loader library the bounds of what it may allocate.

Return Value:

    ESUCCESS.

--*/

{
    UNREFERENCED_PARAMETER(BootContext);

    BlUsableBase = (ULONG)(BlArm64ArenaBase >> PAGE_SHIFT);
    BlUsableLimit = BlUsableBase + BlArm64ArenaPages;
    return ESUCCESS;
}
