/*++

Module Name:

    twin.c

Abstract:

    The tables the processor walks (docs\riscv-paging.md).

    The memory manager's top level table (the root) and its directories have
    entries of the form of the entry of a page, which is what lets the root
    map them all in the window at PTE_BASE. To a RISC-V processor such an
    entry is a page and never a pointer to a table. So it walks these:

        The hardware table, one for each process, which satp names
        (KPROCESS.DirectoryTableBase[0]). Its entries are pointers to the
        twins. That of the window is a pointer to the map. Those of the
        direct map of memory are pages of a gigabyte; the root does not have
        them.

        A twin for each directory: the valid entries of the directory as
        pointers.

        The map, one for each process: the valid entries of the root as
        pointers, to the memory manager's own directories.

    The page tables, the last level, are shared by both.

    Who owns the twins:

        System space: made when the system starts, with all directories of
        it, and the same in every process.

        User space: made when the processor first needs one. A directory
        without a twin is allowed there: the page fault that follows comes to
        MiMakeDirectoryTwin. The twin stays until the process is deleted; a
        directory that is no longer valid had no valid entries, and its twin
        has none.

        Hyperspace: made with the process.

        Session space: made with the session, kept until its last process is
        deleted.

    Twins are not mapped by what they describe. They are reached through the
    direct map, at any IRQL.

Environment:

    Kernel mode only.

--*/

#include "mi.h"

#define MI_TWIN_TAG 'wTmM'

//
// The entries of a table of the processor: a pointer has the frame and the
// valid bit and nothing else.
//

#define MI_TWIN_POINTER(_Frame) (((ULONG64)(_Frame) << 10) | 1)

#define MI_TWIN_FRAME(_Entry) \
    ((PFN_NUMBER)(((_Entry) >> 10) & (((ULONG64)1 << 44) - 1)))

#define MI_TWIN_IS_PAGE(_Entry) (((_Entry) & 0xE) != 0)

#define MI_TWIN_TABLE(_Frame) \
    ((volatile ULONG64 *)MI_DIRECT_MAP_ADDRESS (_Frame))

//
// The entries of the top level that are not the same in all processes.
//

#define MI_WINDOW_SLOT  MiGetPpeOffset (PTE_BASE)
#define MI_HYPER_SLOT   MiGetPpeOffset (HYPER_SPACE)
#define MI_SESSION_SLOT MiGetPpeOffset (MM_SESSION_SPACE_DEFAULT)

//
// The first one that is copied to a new process, from the one that creates
// it. Session space is among them.
//

#define MI_FIRST_SHARED_SLOT MiGetPpeOffset (KI_USER_SHARED_DATA)

#define MI_TWIN_FENCE() __asm__ __volatile__ ("fence rw, rw" : : : "memory")

FORCEINLINE
volatile ULONG64 *
MiCurrentHardwareTable (
    VOID
    )
{
    ULONG64 Satp;

    //
    // (The same in whatever processor the thread goes on.)
    //

    __asm__ __volatile__ ("csrr %0, satp" : "=r" (Satp));
    return MI_TWIN_TABLE (Satp & (((ULONG64)1 << 44) - 1));
}

FORCEINLINE
volatile ULONG64 *
MiHardwareTable (
    IN ULONG_PTR DirectoryTableBase
    )
{
    return MI_TWIN_TABLE (DirectoryTableBase >> PAGE_SHIFT);
}


VOID
MiWriteDirectoryEntry (
    IN PVOID PointerPte,
    IN ULONG64 PteContents
    )

/*++

Routine Description:

    This routine writes an entry of a directory or of the top level table of
    the current address space, and the entry the processor walks.

    The processor is never shown a table before the memory manager has it, and
    never has one the memory manager no longer has.

Arguments:

    PointerPte - Supplies the address of the entry, between PDE_BASE and
        PDE_TOP.

    PteContents - Supplies the contents.

Environment:

    Kernel mode, any IRQL. An entry that is valid is made invalid with the PFN
    lock held, as everywhere in the memory manager (MiMakeDirectoryTwin).

--*/

{
    MMPTE TempPte;
    ULONG64 Pointer;
    ULONG_PTR Offset;
    ULONG Slot;
    ULONG Index;
    volatile ULONG64 *Hardware;
    volatile ULONG64 *Table;
    ULONG64 Entry;

    ASSERT (MI_IS_DIRECTORY_ENTRY (PointerPte));

    TempPte.u.Long = PteContents;

    Offset = ((ULONG_PTR)PointerPte - PDE_BASE) / sizeof (MMPTE);
    Slot = (ULONG)(Offset / PDE_PER_PAGE);
    Index = (ULONG)(Offset % PDE_PER_PAGE);

    Hardware = MiCurrentHardwareTable ();

    Pointer = 0;
    if (TempPte.u.Hard.Valid == 1) {
        ASSERT (TempPte.u.Hard.LargePage == 0);
        ASSERT (TempPte.u.Hard.Owner == 0);
        Pointer = MI_TWIN_POINTER (TempPte.u.Hard.PageFrameNumber);
    }

    if (Slot == MI_WINDOW_SLOT) {

        //
        // An entry of the top level table: the window shows the directory,
        // or no longer shows it. The twin of the directory is not changed;
        // that of session space goes with it, as it may be freed.
        //

        Table = MI_TWIN_TABLE (MI_TWIN_FRAME (Hardware[MI_WINDOW_SLOT]));

        if ((Pointer == 0) && (Index == MI_SESSION_SLOT)) {
            Hardware[Index] = 0;
        }
    }
    else {

        //
        // An entry of a directory.
        //

        Entry = Hardware[Slot];

        if (Pointer != 0) {

            //
            // The directory is written first and the twin looked for after
            // it; who makes the twin does it the other way round, so that
            // one of the two sees the other.
            //

            MI_TWIN_FENCE ();
            *(volatile ULONG64 *)PointerPte = PteContents;
            MI_TWIN_FENCE ();
            Entry = Hardware[Slot];
        }

        if (Entry == 0) {
            ASSERT (Slot < MM_USER_PPES);
            if (Pointer == 0) {
                *(volatile ULONG64 *)PointerPte = PteContents;
            }
            else {
                KiRiscv64FlushTb ();
            }
            return;
        }

        ASSERT (!MI_TWIN_IS_PAGE (Entry));
        Table = MI_TWIN_TABLE (MI_TWIN_FRAME (Entry));
    }

    if (Pointer != 0) {
        MI_TWIN_FENCE ();
        *(volatile ULONG64 *)PointerPte = PteContents;
        MI_TWIN_FENCE ();
        Table[Index] = Pointer;

        //
        // The caller goes on with the table, through the window. The
        // processor may remember that it was not there. (Another processor
        // that does takes a page fault for nothing, KiMemoryManagementFault.)
        //

        KiRiscv64FlushTb ();
    }
    else {

        //
        // The caller flushes the translation buffers before the table is
        // used for anything else, as for the entry of a page.
        //

        Table[Index] = 0;
        MI_TWIN_FENCE ();
        *(volatile ULONG64 *)PointerPte = PteContents;
    }
}


static
PFN_NUMBER
MiAllocateTwin (
    VOID
    )

/*++

Routine Description:

    This routine allocates a zeroed page for a table of the processor.

Return Value:

    The page frame number, zero if there is no pool.

--*/

{
    PVOID Page;

    Page = ExAllocatePoolWithTag (NonPagedPool, PAGE_SIZE, MI_TWIN_TAG);

    if (Page == NULL) {
        return 0;
    }

    ASSERT (BYTE_OFFSET (Page) == 0);
    ASSERT (!MI_IS_PHYSICAL_ADDRESS (Page));

    RtlZeroMemory (Page, PAGE_SIZE);

    return MI_GET_PAGE_FRAME_FROM_PTE (MiGetPteAddress (Page));
}


VOID
MiFreeTwin (
    IN PFN_NUMBER TwinFrame
    )

/*++

Routine Description:

    This routine frees a page of MiAllocateTwin, by its frame: the page is
    mapped once, by the pool, and the PFN database knows where.

Environment:

    Kernel mode, DISPATCH_LEVEL or below, the PFN lock not held.

--*/

{
    PVOID Page;

    Page = MiGetVirtualAddressMappedByPte (MI_PFN_ELEMENT (TwinFrame)->PteAddress);

    ASSERT (MI_GET_PAGE_FRAME_FROM_PTE (MiGetPteAddress (Page)) == TwinFrame);

    ExFreePoolWithTag (Page, MI_TWIN_TAG);
}


LOGICAL
MiMakeDirectoryTwin (
    IN PVOID VirtualAddress
    )

/*++

Routine Description:

    This routine gives a directory of user space its twin, if the directory is
    valid and has none. It is called for every page fault of a user address.

Arguments:

    VirtualAddress - Supplies an address the directory maps.

Return Value:

    FALSE if there is no pool for it.

Environment:

    Kernel mode, APC_LEVEL or below. The working set mutex may be held.

--*/

{
    KIRQL OldIrql;
    ULONG Slot;
    ULONG Index;
    PMMPTE PointerPpe;
    PMMPTE PointerPde;
    PFN_NUMBER TwinFrame;
    volatile ULONG64 *Hardware;
    volatile ULONG64 *Twin;

    Slot = MiGetPpeOffset (VirtualAddress);
    PointerPpe = MiGetPpeAddress (VirtualAddress);
    Hardware = MiCurrentHardwareTable ();

    ASSERT (Slot < MM_USER_PPES);

    if ((Hardware[Slot] != 0) || (PointerPpe->u.Hard.Valid == 0)) {
        return TRUE;
    }

    TwinFrame = MiAllocateTwin ();

    if (TwinFrame == 0) {
        return FALSE;
    }

    //
    // With the PFN lock held no valid entry of the directory is made invalid,
    // and the directory is not taken away.
    //

    LOCK_PFN (OldIrql);

    if (Hardware[Slot] == 0) {

        Hardware[Slot] = MI_TWIN_POINTER (TwinFrame);
        MI_TWIN_FENCE ();

        if (PointerPpe->u.Hard.Valid == 1) {

            Twin = MI_TWIN_TABLE (TwinFrame);
            PointerPde = MiGetVirtualAddressMappedByPte (PointerPpe);

            for (Index = 0; Index < PDE_PER_PAGE; Index += 1, PointerPde += 1) {
                MMPTE TempPte;

                TempPte = *(volatile MMPTE *)PointerPde;
                if (TempPte.u.Hard.Valid == 1) {
                    Twin[Index] = MI_TWIN_POINTER (TempPte.u.Hard.PageFrameNumber);
                }
            }
        }

        TwinFrame = 0;
    }

    UNLOCK_PFN (OldIrql);

    //
    // Another thread was faster.
    //

    if (TwinFrame != 0) {
        MiFreeTwin (TwinFrame);
    }

    KiRiscv64FlushTb ();
    return TRUE;
}


LOGICAL
MiCreateTwins (
    OUT PULONG_PTR DirectoryTableBase
    )

/*++

Routine Description:

    This routine allocates the hardware table, the map and the twin of the
    directory of hyperspace for a new process.

Arguments:

    DirectoryTableBase - Receives the physical address of the hardware table.

Return Value:

    FALSE if there is no pool for it.

Environment:

    Kernel mode, the PFN lock not held.

--*/

{
    PFN_NUMBER HardwareFrame;
    PFN_NUMBER MapFrame;
    PFN_NUMBER HyperFrame;
    volatile ULONG64 *Hardware;

    HardwareFrame = MiAllocateTwin ();
    MapFrame = MiAllocateTwin ();
    HyperFrame = MiAllocateTwin ();

    if ((HardwareFrame == 0) || (MapFrame == 0) || (HyperFrame == 0)) {

        if (HardwareFrame != 0) {
            MiFreeTwin (HardwareFrame);
        }
        if (MapFrame != 0) {
            MiFreeTwin (MapFrame);
        }
        if (HyperFrame != 0) {
            MiFreeTwin (HyperFrame);
        }
        return FALSE;
    }

    Hardware = MI_TWIN_TABLE (HardwareFrame);
    Hardware[MI_WINDOW_SLOT] = MI_TWIN_POINTER (MapFrame);
    Hardware[MI_HYPER_SLOT] = MI_TWIN_POINTER (HyperFrame);

    *DirectoryTableBase = (ULONG_PTR)HardwareFrame << PAGE_SHIFT;
    return TRUE;
}


VOID
MiInSwapTwins (
    IN ULONG_PTR DirectoryTableBase,
    IN PFN_NUMBER RootFrame,
    IN PFN_NUMBER HyperDirectoryFrame,
    IN PFN_NUMBER HyperTableFrame
    )

/*++

Routine Description:

    This routine sets the pointers to the root and to the directory and page
    table of hyperspace of a process that does not run: one that is made, or
    that comes back into memory with these in other pages.

--*/

{
    volatile ULONG64 *Hardware;
    volatile ULONG64 *Map;
    volatile ULONG64 *Twin;

    Hardware = MiHardwareTable (DirectoryTableBase);
    Map = MI_TWIN_TABLE (MI_TWIN_FRAME (Hardware[MI_WINDOW_SLOT]));
    Twin = MI_TWIN_TABLE (MI_TWIN_FRAME (Hardware[MI_HYPER_SLOT]));

    Map[MI_WINDOW_SLOT] = MI_TWIN_POINTER (RootFrame);
    Map[MI_HYPER_SLOT] = MI_TWIN_POINTER (HyperDirectoryFrame);
    Twin[MiGetPdeOffset (HYPER_SPACE)] = MI_TWIN_POINTER (HyperTableFrame);
    MI_TWIN_FENCE ();
}


VOID
MiOutSwapTwins (
    IN ULONG_PTR DirectoryTableBase
    )

/*++

Routine Description:

    This routine clears what MiInSwapTwins sets, when the pages leave a
    process that does not run.

--*/

{
    volatile ULONG64 *Hardware;
    volatile ULONG64 *Map;
    volatile ULONG64 *Twin;

    Hardware = MiHardwareTable (DirectoryTableBase);
    Map = MI_TWIN_TABLE (MI_TWIN_FRAME (Hardware[MI_WINDOW_SLOT]));
    Twin = MI_TWIN_TABLE (MI_TWIN_FRAME (Hardware[MI_HYPER_SLOT]));

    Twin[MiGetPdeOffset (HYPER_SPACE)] = 0;
    Map[MI_HYPER_SLOT] = 0;
    Map[MI_WINDOW_SLOT] = 0;
    MI_TWIN_FENCE ();
}


VOID
MiFillTwins (
    IN ULONG_PTR DirectoryTableBase,
    IN PFN_NUMBER RootFrame,
    IN PFN_NUMBER HyperDirectoryFrame,
    IN PFN_NUMBER HyperTableFrame
    )

/*++

Routine Description:

    This routine completes the tables of a new process: system space,
    session space included, is that of the current process, in the root and in
    the tables of the processor.

Arguments:

    DirectoryTableBase - Supplies what MiCreateTwins returned.

    RootFrame, HyperDirectoryFrame, HyperTableFrame - Supply the frames of the
        root and of the directory and page table of hyperspace.

--*/

{
    ULONG Slot;
    PMMPTE Root;
    PMMPTE CurrentRoot;
    volatile ULONG64 *Hardware;
    volatile ULONG64 *Map;
    volatile ULONG64 *CurrentHardware;
    volatile ULONG64 *CurrentMap;

    Hardware = MiHardwareTable (DirectoryTableBase);
    Map = MI_TWIN_TABLE (MI_TWIN_FRAME (Hardware[MI_WINDOW_SLOT]));
    CurrentHardware = MiCurrentHardwareTable ();
    CurrentMap = MI_TWIN_TABLE (MI_TWIN_FRAME (CurrentHardware[MI_WINDOW_SLOT]));

    Root = (PMMPTE)MI_DIRECT_MAP_ADDRESS (RootFrame);
    CurrentRoot = (PMMPTE)PPE_BASE;

    for (Slot = MI_FIRST_SHARED_SLOT; Slot < PPE_PER_PAGE; Slot += 1) {
        Root[Slot] = CurrentRoot[Slot];
        Map[Slot] = CurrentMap[Slot];
        Hardware[Slot] = CurrentHardware[Slot];
    }

    MiInSwapTwins (DirectoryTableBase,
                   RootFrame,
                   HyperDirectoryFrame,
                   HyperTableFrame);
}


VOID
MiDeleteTwins (
    IN ULONG_PTR DirectoryTableBase
    )

/*++

Routine Description:

    This routine frees the tables of the processor of a process that is
    deleted.

Environment:

    Kernel mode, the PFN lock not held. No processor has the address space.

--*/

{
    ULONG Slot;
    volatile ULONG64 *Hardware;

    Hardware = MiHardwareTable (DirectoryTableBase);

    for (Slot = 0; Slot < MM_USER_PPES; Slot += 1) {
        if (Hardware[Slot] != 0) {
            MiFreeTwin (MI_TWIN_FRAME (Hardware[Slot]));
        }
    }

    MiFreeTwin (MI_TWIN_FRAME (Hardware[MI_HYPER_SLOT]));
    MiFreeTwin (MI_TWIN_FRAME (Hardware[MI_WINDOW_SLOT]));
    MiFreeTwin (DirectoryTableBase >> PAGE_SHIFT);
}


PFN_NUMBER
MiGetRootFrame (
    IN ULONG_PTR DirectoryTableBase
    )

/*++

Routine Description:

    This routine returns the frame of the root of a process, zero if the
    process is swapped out.

--*/

{
    volatile ULONG64 *Map;

    Map = MI_TWIN_TABLE (MI_TWIN_FRAME (MiHardwareTable (DirectoryTableBase)[MI_WINDOW_SLOT]));

    return MI_TWIN_FRAME (Map[MI_WINDOW_SLOT]);
}


PFN_NUMBER
MiCreateSessionTwin (
    VOID
    )

/*++

Routine Description:

    This routine allocates the twin of the directory of a new session.

Return Value:

    The page frame number, zero if there is no pool.

--*/

{
    return MiAllocateTwin ();
}


VOID
MiAttachSessionTwin (
    IN PFN_NUMBER TwinFrame
    )

/*++

Routine Description:

    This routine gives the current address space the twin of a session. It
    follows the write of the entry of the session in the top level table, or
    precedes it; the entry made invalid takes the twin away.

--*/

{
    MiCurrentHardwareTable ()[MI_SESSION_SLOT] = MI_TWIN_POINTER (TwinFrame);
    MI_TWIN_FENCE ();
    KiRiscv64FlushTb ();
}


VOID
MiClearSessionTwin (
    IN PFN_NUMBER TwinFrame
    )

/*++

Routine Description:

    This routine empties the twin of a session whose page tables are deleted.
    Processes that left the session before keep the twin until they are
    deleted, and must not have pointers to pages that are used again.

--*/

{
    ULONG Index;
    volatile ULONG64 *Twin;

    Twin = MI_TWIN_TABLE (TwinFrame);
    for (Index = 0; Index < PDE_PER_PAGE; Index += 1) {
        Twin[Index] = 0;
    }
    MI_TWIN_FENCE ();
}


VOID
MiAddTwinsToCrashDump (
    IN struct _MM_KERNEL_DUMP_CONTEXT *Context
    )

/*++

Routine Description:

    This routine adds the tables the processor walks for the current address
    space to a crash dump.

Environment:

    Kernel mode, after a bug check.

--*/

{
    ULONG Slot;
    ULONG64 Entry;
    volatile ULONG64 *Hardware;

    Hardware = MiCurrentHardwareTable ();

    Context->SetDumpRange (Context,
                           (PVOID)(PCR->CurrentPdr >> PAGE_SHIFT),
                           1,
                           2);

    for (Slot = 0; Slot < PPE_PER_PAGE; Slot += 1) {

        Entry = Hardware[Slot];

        if ((Entry != 0) &&
            (!MI_TWIN_IS_PAGE (Entry)) &&
            (MI_TWIN_FRAME (Entry) <= MmHighestPhysicalPage)) {

            Context->SetDumpRange (Context,
                                   (PVOID)MI_TWIN_FRAME (Entry),
                                   1,
                                   2);
        }
    }
}
