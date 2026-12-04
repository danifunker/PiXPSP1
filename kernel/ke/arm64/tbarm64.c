/*++

Module Name:

    tbarm64.c

Abstract:

    The translation buffer routines of the ARM64 kernel.

    The processor walks the page tables of memory management itself, so
    nothing here fills the translation buffer or keeps tables of its own
    (the 32-bit port's ke\arm\tbarm.c does both): these routines write an
    entry of memory management's tables when asked to, and flush the
    translation buffer. The flush instructions are the ones the processors
    broadcast among themselves, so there is no interprocessor interrupt for
    a flush, and AllProcessors makes no difference.

    There are no address space identifiers yet: every flush is of all
    identifiers, and a change of address space flushes what is not global
    (ctxswc.c, KiSwapAddressSpace).

Environment:

    Kernel mode only.

--*/

#include "ki.h"


VOID
KiFlushMultipleTb (
    IN BOOLEAN Invalid,
    IN PVOID *Virtual,
    IN ULONG Count
    )

/*++

Routine Description:

    This function flushes multiple entries from the translation buffer.

Arguments:

    Invalid - Supplies a boolean variable that determines the reason
        that the TB entries are being flushed.

    Virtual - Supplies a pointer to an array of virtual addresses that
        are within the pages whose translation buffer entries are to be
        flushed.

    Count - Supplies the number of entries in the array.

--*/

{

    ULONG Index;

    for (Index = 0; Index < Count; Index += 1) {
        KiFlushSingleTb(Invalid, Virtual[Index]);
    }
}


VOID
KeFlushEntireTb (
    IN BOOLEAN Invalid,
    IN BOOLEAN AllProcessors
    )

/*++

Routine Description:

    This function flushes the entire translation buffer (TB) on all
    processors.

Arguments:

    Invalid - Supplies a boolean value that specifies the reason for
        flushing the translation buffer.

    AllProcessors - Supplies a boolean value that determines which
        translation buffers are to be flushed.

--*/

{

    UNREFERENCED_PARAMETER(Invalid);
    UNREFERENCED_PARAMETER(AllProcessors);

    KeFlushCurrentTb();
    InterlockedIncrement((PLONG)&KiTbFlushTimeStamp);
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

    This function flushes multiple entries from the translation buffer on
    all processors, and optionally writes the page table entries first.

Arguments:

    Number - Supplies the number of TB entries to flush.

    Virtual - Supplies a pointer to an array of virtual addresses that
        are within the pages whose translation buffer entries are to be
        flushed.

    Invalid - Supplies a boolean value that specifies the reason for
        flushing the translation buffer.

    AllProcessors - Supplies a boolean value that determines which
        translation buffers are to be flushed.

    PtePointer - Supplies an optional pointer to an array of pointers to
        page table entries that receive the specified page table entry
        value.

    PteValue - Supplies the the new page table entry value.

--*/

{

    ULONG Index;

    UNREFERENCED_PARAMETER(AllProcessors);

    if (ARGUMENT_PRESENT(PtePointer)) {
        for (Index = 0; Index < Number; Index += 1) {
            *PtePointer[Index] = PteValue;
        }
    }

    KiFlushMultipleTb(Invalid, Virtual, Number);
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
    translation buffer on all processors.

Arguments:

    Virtual - Supplies a virtual address that is within the page whose
        translation buffer entry is to be flushed.

    Invalid - Supplies a boolean value that specifies the reason for
        flushing the translation buffer.

    AllProcessors - Supplies a boolean value that determines which
        translation buffers are to be flushed.

    PtePointer - Supplies a pointer to the page table entry which receives
        the specified value.

    PteValue - Supplies the the new page table entry value.

Return Value:

    The previous contents of the specified page table entry.

--*/

{

    HARDWARE_PTE OldPte;

    UNREFERENCED_PARAMETER(AllProcessors);

    OldPte = *PtePointer;
    *PtePointer = PteValue;
    KiFlushSingleTb(Invalid, Virtual);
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
