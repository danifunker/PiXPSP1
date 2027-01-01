/*++

Module Name:

    tables.c

Abstract:

    The page tables of the RISC-V loader (the part of arm64\memory.c that is
    about the processor; the rest of that file is shared).

    The tables are the kernel's (docs\riscv-paging.md). Memory management has
    its own top level table and directories, whose entries have the form of a
    page's entry; the processor walks others, made here beside them:

      - Hardware, which satp names: a pointer to the twin of each directory,
        a pointer to Map for the window at PTE_BASE, and pages of a gigabyte
        for the direct map of memory;

      - a twin for each directory: its entries as pointers;

      - Map: the entries of memory management's top level table as pointers,
        to its own directories.

    The last level, the page tables, is the same for both.

    There is one translation of the whole address space here, not one for each
    half as on ARM64, and the firmware's has to stay until the loader leaves
    it. The firmware may run without one (U-Boot), or with three, four or five
    levels (EDK2 takes the most the processor has). With one of its own, the
    kernel's half is joined to it: the upper half of a table of three levels
    is copied, and a table of more levels gets a pointer to Hardware in its
    last entry, since the addresses of the kernel's half are the last ones of
    each form. Without one, Hardware is given the first 256 GB as they are and
    is used at once.

--*/

#include "bldr.h"
#include "bootarm64.h"
#include "efi.h"
#include "extern.h"

extern ULONG BlArm64TablePoolPages;
extern ULONG BlArm64TablePagesUsed;

//
// The tables, at their physical addresses. The one of the two forms the rest
// of the loader knows is BlArm64RootTable: Hardware.
//

typedef volatile ULONGLONG *PTABLE;

static PTABLE BlpHardware;
static PTABLE BlpMap;
static PTABLE BlpRoot;

//
// The firmware's table of three levels, which has a copy of the upper half of
// Hardware; NULL if it is joined in another way.
//

static PTABLE BlpFirmwareTable;

#define SLOT(Va) ((ULONG)(((Va) >> PPI_SHIFT) & 0x1ff))
#define PDE_INDEX(Va) ((ULONG)(((Va) >> PDI_SHIFT) & 0x1ff))
#define PTE_INDEX(Va) ((ULONG)(((Va) >> PTI_SHIFT) & 0x1ff))

//
// The bits of an entry: a pointer; a page of the system that is read, written
// and executed (and a directory or a page table, to memory management); one
// that is not executed. Accessed and dirty are set: the processor may fault
// for them. The type of memory is not named: not every processor knows how.
//

#define ENTRY_POINTER   0x01
#define ENTRY_PAGE      0xef
#define ENTRY_DATA      0xe7
#define ENTRY_TABLE     0xcf
#define ENTRY_FIRMWARE  0xcf

#define ENTRY(Pa, Bits) ((((Pa) >> PAGE_SHIFT) << 10) | (Bits))
#define ENTRY_TARGET(Entry) ((((Entry) >> 10) & RISCV64_SATP_FRAME) << PAGE_SHIFT)

#define _1GB_ENTRY(n, Bits) ENTRY((ULONGLONG)(n) << PPI_SHIFT, Bits)


static
PTABLE
BlpAllocateTable (
    VOID
    )

/*++

Routine Description:

    Takes a page for a page table from the pool at the start of the arena,
    which was cleared when the arena was taken.

Return Value:

    The page, or NULL if the pool is used up.

--*/

{
    ULONGLONG Page;

    if (BlArm64TablePagesUsed >= BlArm64TablePoolPages) {
        return NULL;
    }

    Page = BlArm64ArenaBase + ((ULONGLONG)BlArm64TablePagesUsed << PAGE_SHIFT);
    BlArm64TablePagesUsed += 1;
    return (PTABLE)Page;
}


static
VOID
BlpSetHardware (
    IN ULONG Slot,
    IN ULONGLONG Entry
    )

/*++

Routine Description:

    Writes an entry of the table the processor walks, and of the firmware's
    table if that is the one in use.

--*/

{
    BlpHardware[Slot] = Entry;
    if (BlpFirmwareTable != NULL) {
        BlpFirmwareTable[Slot] = Entry;
    }
}


static
PTABLE
BlpPageTable (
    IN ULONGLONG Va
    )

/*++

Routine Description:

    Returns the page table of an address of the system, making it and what
    leads to it if they are not there.

Return Value:

    The page table, or NULL if no page is left for one.

--*/

{
    PTABLE Directory;
    PTABLE Twin;
    PTABLE Table;
    ULONG Slot = SLOT(Va);
    ULONG Index = PDE_INDEX(Va);

    if (BlpRoot[Slot] == 0) {
        Directory = BlpAllocateTable();
        Twin = BlpAllocateTable();
        if ((Directory == NULL) || (Twin == NULL)) {
            return NULL;
        }
        BlpRoot[Slot] = ENTRY((ULONGLONG)Directory, ENTRY_TABLE);
        BlpMap[Slot] = ENTRY((ULONGLONG)Directory, ENTRY_POINTER);
        BlpSetHardware(Slot, ENTRY((ULONGLONG)Twin, ENTRY_POINTER));
    }

    Directory = (PTABLE)ENTRY_TARGET(BlpRoot[Slot]);
    Twin = (PTABLE)ENTRY_TARGET(BlpHardware[Slot]);

    if (Directory[Index] == 0) {
        Table = BlpAllocateTable();
        if (Table == NULL) {
            return NULL;
        }
        Directory[Index] = ENTRY((ULONGLONG)Table, ENTRY_TABLE);
        Twin[Index] = ENTRY((ULONGLONG)Table, ENTRY_POINTER);
    }

    return (PTABLE)ENTRY_TARGET(Directory[Index]);
}


ARC_STATUS
BlRiscv64MakeTables (
    VOID
    )

/*++

Routine Description:

    Makes the top level tables: the window of the page tables and the direct
    map of memory. Called when the arena is taken, before anything is mapped.

--*/

{
    ULONG Slot;

    BlpHardware = BlpAllocateTable();
    BlpMap = BlpAllocateTable();
    BlpRoot = BlpAllocateTable();
    if ((BlpHardware == NULL) || (BlpMap == NULL) || (BlpRoot == NULL)) {
        return ENOMEM;
    }
    BlArm64RootTable = (ULONGLONG)BlpHardware;

    Slot = SLOT(PTE_BASE);
    BlpRoot[Slot] = ENTRY((ULONGLONG)BlpRoot, ENTRY_TABLE);
    BlpMap[Slot] = ENTRY((ULONGLONG)BlpRoot, ENTRY_POINTER);
    BlpHardware[Slot] = ENTRY((ULONGLONG)BlpMap, ENTRY_POINTER);

    for (Slot = 0; Slot < (ULONG)(MM_DIRECT_MAP_SIZE >> PPI_SHIFT); Slot += 1) {
        BlpHardware[SLOT(MM_DIRECT_MAP_BASE) + Slot] = _1GB_ENTRY(Slot, ENTRY_DATA);
    }

    return ESUCCESS;
}


ARC_STATUS
BlArm64ReserveTables (
    IN ULONGLONG VirtualAddress,
    IN ULONGLONG Size
    )

/*++

Routine Description:

    Makes the page tables of a range of the system's addresses without mapping
    a page: the kernel and the HAL find them in place for what they map before
    memory management runs.

--*/

{
    ULONGLONG Va = VirtualAddress & ~((1UI64 << PDI_SHIFT) - 1);
    ULONGLONG End = VirtualAddress + Size - 1;

    for (;;) {
        if (BlpPageTable(Va) == NULL) {
            return ENOMEM;
        }
        if ((End - Va) < (1UI64 << PDI_SHIFT)) {
            return ESUCCESS;
        }
        Va += 1UI64 << PDI_SHIFT;
    }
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

    Maps pages of physical memory at an address of the system half, in both
    forms of the kernel's page tables.

Arguments:

    VirtualAddress - the address of the first page.

    PhysicalAddress - the physical address of the first page.

    PageCount - the number of pages.

    Device - TRUE for the registers of a device (not executed; what memory
        they are the processor knows from the address), FALSE for memory.

Return Value:

    ESUCCESS, or ENOMEM if the pages kept for tables are used up.

--*/

{
    PTABLE Table;

    while (PageCount != 0) {
        Table = BlpPageTable(VirtualAddress);
        if (Table == NULL) {
            return ENOMEM;
        }
        Table[PTE_INDEX(VirtualAddress)] = ENTRY(PhysicalAddress, Device ? ENTRY_DATA : ENTRY_PAGE);
        VirtualAddress += PAGE_SIZE;
        PhysicalAddress += PAGE_SIZE;
        PageCount -= 1;
    }

    //
    // (The processor may remember that an address was not valid.)
    //

    __asm__ __volatile__ ("sfence.vma" : : : "memory");
    return ESUCCESS;
}


VOID
BlArm64EnableSystemHalf (
    IN ULONGLONG RootTable
    )

/*++

Routine Description:

    Has the processor translate the kernel's half of the address space beside
    what the firmware has in the other (see the head of this file).

Arguments:

    RootTable - the physical address of Hardware.

--*/

{
    ULONGLONG Satp = __riscv_read_csr(satp);
    ULONG Mode = (ULONG)(Satp >> 60);
    PTABLE Table = (PTABLE)((Satp & RISCV64_SATP_FRAME) << PAGE_SHIFT);
    PTABLE Middle;
    ULONG Slot;

    switch (Mode) {

    case 0:
        for (Slot = 0; Slot < 256; Slot += 1) {
            BlpHardware[Slot] = _1GB_ENTRY(Slot, ENTRY_FIRMWARE);
        }
        __asm__ __volatile__ ("sfence.vma" : : : "memory");
        __riscv_write_csr(satp, RISCV64_SATP_SV39 | (RootTable >> PAGE_SHIFT));
        break;

    case 8:
        BlpFirmwareTable = Table;
        for (Slot = 256; Slot < 512; Slot += 1) {
            Table[Slot] = BlpHardware[Slot];
        }
        break;

    case 9:
        Table[511] = ENTRY(RootTable, ENTRY_POINTER);
        break;

    //
    // (The pool has room: it was made for more tables than this.)
    //

    default:
        Middle = BlpAllocateTable();
        Middle[511] = ENTRY(RootTable, ENTRY_POINTER);
        Table[511] = ENTRY((ULONGLONG)Middle, ENTRY_POINTER);
        break;
    }

    __asm__ __volatile__ ("sfence.vma" : : : "memory");
}
