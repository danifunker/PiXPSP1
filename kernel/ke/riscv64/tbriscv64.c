/*++

Module Name:

    tbriscv64.c

Abstract:

    The translation buffer routines of the RISC-V 64 kernel.

    The processor walks the page tables itself, so nothing here fills the
    translation buffer. sfence.vma flushes that of the processor that executes
    it and no other, so a flush that is for others as well goes to them as an
    interprocessor request, as on x86: to all processors, or to those that run
    the process, if the address is one of the process.

    What a flush of one address covers is the last level entry alone. An
    address in the window where memory management has its page tables
    (PTE_BASE) is the entry of a page table: when it is flushed, a directory
    entry has changed, and what the processor remembers of that is flushed only
    with everything else.

    There are no address space identifiers yet: every flush is of all
    identifiers, and a change of address space flushes everything (ctxswc.c,
    KiSwapAddressSpace).

Environment:

    Kernel mode only.

--*/

#include "ki.h"

//
// The window of the page tables (docs\riscv-paging.md).
//

#define KI_PAGE_TABLE_WINDOW_START PTE_BASE
#define KI_PAGE_TABLE_WINDOW_SIZE 0x40000000UI64


#define KI_PAGE_TABLE_ADDRESS(Virtual)                                       \
    (((ULONG64)(Virtual) - KI_PAGE_TABLE_WINDOW_START) < KI_PAGE_TABLE_WINDOW_SIZE)

//
// Write a page table entry: in one store, as the processor may read it at any
// moment. An entry of a directory has a twin, which is what the processor
// reads (mm\riscv64\twin.c).
//

VOID
MiWriteDirectoryEntry (
    IN PVOID PointerPte,
    IN ULONG64 PteContents
    );

FORCEINLINE
VOID
KiWritePte (
    IN PHARDWARE_PTE PointerPte,
    IN HARDWARE_PTE PteContents
    )
{
    if (((ULONG64)PointerPte - PDE_BASE) <= (PDE_TOP - PDE_BASE)) {
        MiWriteDirectoryEntry(PointerPte, *(ULONG64 *)&PteContents);

    } else {
        *(volatile ULONG64 *)PointerPte = *(ULONG64 *)&PteContents;
    }
}


VOID
KeFlushCurrentTb (
    VOID
    )

/*++

Routine Description:

    This function flushes the entire translation buffer of the current
    processor.

--*/

{
    BOOLEAN Enable;

    //
    // (Interrupts are disabled so that the processor whose flag is cleared is
    // the one that is flushed.)
    //

    Enable = KiDisableInterrupts();
    PCR->KernelTbStale = 0;
    MemoryBarrier();
    KiRiscv64FlushTb();
    KiRestoreInterrupts(Enable);
}


VOID
KiFlushSingleTb (
    IN BOOLEAN Invalid,
    IN PVOID Virtual
    )

/*++

Routine Description:

    This function flushes the translation of one page from the translation
    buffer of the current processor.

Arguments:

    Invalid - Supplies a boolean variable that determines the reason that the
        TB entry is being flushed.

    Virtual - Supplies an address in the page.

--*/

{
    UNREFERENCED_PARAMETER(Invalid);

    if (KI_PAGE_TABLE_ADDRESS(Virtual)) {
        KiRiscv64FlushTb();

    } else {
        KiRiscv64FlushTbAddress(Virtual);
    }
}


VOID
KiFlushMultipleTb (
    IN BOOLEAN Invalid,
    IN PVOID *Virtual,
    IN ULONG Count
    )

/*++

Routine Description:

    This function flushes multiple entries from the translation buffer of the
    current processor.

Arguments:

    Invalid - Supplies a boolean variable that determines the reason that the
        TB entries are being flushed.

    Virtual - Supplies a pointer to an array of virtual addresses that are
        within the pages whose translation buffer entries are to be flushed.

    Count - Supplies the number of entries in the array.

--*/

{
    ULONG Index;

    for (Index = 0; Index < Count; Index += 1) {
        KiFlushSingleTb(Invalid, Virtual[Index]);
    }
}

#if !defined(NT_UP)


static
VOID
KiFlushEntireTbTarget (
    IN PKIPI_CONTEXT SignalDone,
    IN PVOID Parameter1,
    IN PVOID Parameter2,
    IN PVOID Parameter3
    )

/*++

Routine Description:

    This function flushes the entire translation buffer of a target processor.

Arguments:

    SignalDone - Supplies what signals the completion of the request.

    Parameter1 - Parameter3 - Not used.

--*/

{
    UNREFERENCED_PARAMETER(Parameter1);
    UNREFERENCED_PARAMETER(Parameter2);
    UNREFERENCED_PARAMETER(Parameter3);

    KeFlushCurrentTb();
    KiIpiSignalPacketDone(SignalDone);
}


static
VOID
KiFlushMultipleTbTarget (
    IN PKIPI_CONTEXT SignalDone,
    IN PVOID Number,
    IN PVOID Virtual,
    IN PVOID Parameter3
    )

/*++

Routine Description:

    This function flushes entries from the translation buffer of a target
    processor.

Arguments:

    SignalDone - Supplies what signals the completion of the request.

    Number - Supplies the number of entries.

    Virtual - Supplies a pointer to the array of virtual addresses. It is
        memory of the kernel: the target may run another process.

    Parameter3 - Not used.

--*/

{
    UNREFERENCED_PARAMETER(Parameter3);

    KiFlushMultipleTb(TRUE, (PVOID *)Virtual, (ULONG)(ULONG_PTR)Number);
    KiIpiSignalPacketDone(SignalDone);
}

#endif


static
VOID
KiFlushTb (
    IN ULONG Number,
    IN PVOID *Virtual,
    IN BOOLEAN AllProcessors
    )

/*++

Routine Description:

    This function flushes entries, or everything, from the translation buffer
    of the current processor and of the others concerned, and returns when all
    have done it. The page table entries have been written.

Arguments:

    Number - Supplies the number of entries; zero for everything.

    Virtual - Supplies a pointer to an array of virtual addresses, in memory of
        the kernel.

    AllProcessors - Supplies whether all processors are concerned, or those
        that run the current process.

--*/

{
#if !defined(NT_UP)
    KIRQL OldIrql;
    PKPROCESS Process;
    KAFFINITY TargetProcessors;

    ASSERT(KeGetCurrentIrql() <= SYNCH_LEVEL);

    OldIrql = KeRaiseIrqlToSynchLevel();

    //
    // The entries are written before the active processors are read: one that
    // swaps to the process meanwhile is either seen here, or reads the
    // entries as they are now (KiSwapAddressSpace).
    //

    MemoryBarrier();

    if (AllProcessors != FALSE) {
        TargetProcessors = KeActiveProcessors;

    } else {
        Process = KeGetCurrentThread()->ApcState.Process;
        TargetProcessors = Process->ActiveProcessors;
    }

    TargetProcessors &= PCR->NotMember;
    if (TargetProcessors != 0) {
        if (Number == 0) {
            KiIpiSendPacket(TargetProcessors,
                            KiFlushEntireTbTarget,
                            NULL,
                            NULL,
                            NULL);

        } else {
            KiIpiSendPacket(TargetProcessors,
                            KiFlushMultipleTbTarget,
                            (PVOID)(ULONG_PTR)Number,
                            (PVOID)Virtual,
                            NULL);
        }
    }
#else
    UNREFERENCED_PARAMETER(AllProcessors);
#endif

    if (Number == 0) {
        KeFlushCurrentTb();

    } else {
        KiFlushMultipleTb(TRUE, Virtual, Number);
    }

#if !defined(NT_UP)
    if (TargetProcessors != 0) {
        KiIpiStallOnPacketTargets(TargetProcessors);
    }

    KeLowerIrql(OldIrql);
#endif
}


VOID
KeFlushEntireTb (
    IN BOOLEAN Invalid,
    IN BOOLEAN AllProcessors
    )

/*++

Routine Description:

    This function flushes the entire translation buffer.

Arguments:

    Invalid - Supplies a boolean value that specifies the reason for flushing
        the translation buffer.

    AllProcessors - Supplies whether all processors are concerned, or those
        that run the current process.

--*/

{
    UNREFERENCED_PARAMETER(Invalid);

    KiFlushTb(0, NULL, AllProcessors);

    //
    // (Memory management takes a change of the count for a flush of every
    // processor.)
    //

    if (AllProcessors != FALSE) {
        InterlockedIncrement((PLONG)&KiTbFlushTimeStamp);
    }
}


VOID
KeFlushMultipleTb (
    IN ULONG Number,
    IN PVOID *Virtual,
    IN BOOLEAN Invalid,
    IN BOOLEAN AllProcessors,
    IN PHARDWARE_PTE *PtePointer OPTIONAL,
    IN HARDWARE_PTE PteValue
    )

/*++

Routine Description:

    This function flushes multiple entries from the translation buffer, and
    optionally writes the page table entries first.

Arguments:

    Number - Supplies the number of TB entries to flush.

    Virtual - Supplies a pointer to an array of virtual addresses that are
        within the pages whose translation buffer entries are to be flushed.

    Invalid - Supplies a boolean value that specifies the reason for flushing
        the translation buffer.

    AllProcessors - Supplies whether all processors are concerned, or those
        that run the current process.

    PtePointer - Supplies an optional pointer to an array of pointers to page
        table entries that receive the specified page table entry value.

    PteValue - Supplies the the new page table entry value.

--*/

{
    ULONG Index;

    UNREFERENCED_PARAMETER(Invalid);

    if (ARGUMENT_PRESENT(PtePointer)) {
        for (Index = 0; Index < Number; Index += 1) {
            KiWritePte(PtePointer[Index], PteValue);
        }
    }

    if (Number != 0) {
        KiFlushTb(Number, Virtual, AllProcessors);
    }
}


HARDWARE_PTE
KeFlushSingleTb (
    IN PVOID Virtual,
    IN BOOLEAN Invalid,
    IN BOOLEAN AllProcessors,
    IN PHARDWARE_PTE PtePointer,
    IN HARDWARE_PTE PteValue
    )

/*++

Routine Description:

    This function writes a page table entry and flushes its page from the
    translation buffer.

    (An entry may be replaced by another valid one without being invalid in
    between, which ARM64 does not allow.)

Arguments:

    Virtual - Supplies a virtual address that is within the page whose
        translation buffer entry is to be flushed.

    Invalid - Supplies a boolean value that specifies the reason for flushing
        the translation buffer.

    AllProcessors - Supplies whether all processors are concerned, or those
        that run the current process.

    PtePointer - Supplies a pointer to the page table entry which receives the
        specified value.

    PteValue - Supplies the the new page table entry value.

Return Value:

    The previous contents of the specified page table entry.

--*/

{
    HARDWARE_PTE OldPte;

    UNREFERENCED_PARAMETER(Invalid);

    OldPte = *PtePointer;
    KiWritePte(PtePointer, PteValue);
    KiFlushTb(1, &Virtual, AllProcessors);
    return OldPte;
}


VOID
KiSynchronizeProcessIds (
    VOID
    )

/*++

Routine Description:

    There are no address space identifiers to synchronize.

--*/

{
    return;
}
