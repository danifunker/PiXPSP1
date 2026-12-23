/*++

Module Name:

    halacpi.c

Abstract:

    What the ARM64 HAL needs before memory management and the ACPI driver
    exist: a way to map device registers and firmware tables, the firmware's
    description of the interrupt controller, the timer and the serial port,
    and output on the serial port.

    The loader hands over the address of the ACPI root pointer and page
    tables for the HAL's range of addresses, empty (ARM64.md, "The loader
    and what it hands the kernel"). The HAL writes page table entries there
    itself, through the mapping of the page tables onto themselves: the
    first pages of the range for good, in order of use; the last sixteen as
    a window that is moved from table to table.

    The tables read: the multiple APIC description table (the GIC's
    distributor and the processor interface), the generic timer description
    table (the interrupt of the virtual timer), the serial port console
    redirection table (the UART), and the fixed description table (how the
    firmware's power interface is called).

Environment:

    Kernel mode, phase 0 of system initialization.

--*/

#include "halp.h"
#include <stdio.h>

#if !defined(PTE_BASE)
#define PTE_BASE 0xFFFFF68000000000UI64
#endif

#define HAL_WINDOW_PAGES    16
#define HAL_WINDOW          (HAL_VA_START + HAL_VA_SIZE - HAL_WINDOW_PAGES * PAGE_SIZE)

//
// The serial port: an ARM PL011. Its data register, and the flag register
// with the bit that says the transmit FIFO is full.
//

#define PL011_DR            0x00
#define PL011_FR            0x18
#define PL011_FR_TXFF       0x20

#define SPCR_INTERFACE_PL011        0x03
#define SPCR_INTERFACE_SBSA_32BIT   0x0d
#define SPCR_INTERFACE_SBSA         0x0e

PHYSICAL_ADDRESS HalpGicDistributorPhysical;
PHYSICAL_ADDRESS HalpGicInterfacePhysical;
PHYSICAL_ADDRESS HalpUartPhysical;
ULONG HalpGicVersion;
PHYSICAL_ADDRESS HalpGicRedistributorPhysical;
ULONG HalpGicRedistributorLength;

//
// The differentiated system description table (its address in the fixed
// table): halpci.c reads the routing of the PCI interrupts out of it on a
// machine it does not know.
//

PHYSICAL_ADDRESS HalpDsdtPhysical;
ULONG HalpTimerVector;
BOOLEAN HalpTimerLatched;
BOOLEAN HalpPsciUseHvc;
CHAR HalpOemId[6];
PHYSICAL_ADDRESS HalpPciEcamPhysical;
ULONG HalpPciEcamFirstBus;
ULONG HalpPciEcamLastBus;

PUCHAR HalpUart;

//
// The port the kernel debugger uses, which its port driver sets (kdcom), or
// NULL.
//

PUCHAR KdComPortInUse = NULL;

//
// The serial port console redirection table of the firmware, which has the
// layout of the debug port table the kernel debugger's port driver reads.
//

static UCHAR HalpSerialPortTable[80];
static BOOLEAN HalpSerialPortTablePresent;

ULONG HalpProcessorCount;
ULONG64 HalpProcessorMpidr[MAXIMUM_PROCESSORS];

static ULONG HalpEarlyPages;


static
VOID
HalpMapPages (
    IN ULONG_PTR VirtualAddress,
    IN ULONG64 PageFrame,
    IN ULONG Pages,
    IN ULONG CachePolicy
    )

/*++

Routine Description:

    Writes the page table entries of pages in the HAL's range.

Arguments:

    VirtualAddress - Supplies the address of the first page.

    PageFrame - Supplies its physical page number.

    Pages - Supplies the number of pages.

    CachePolicy - Supplies how the pages are cached: device registers, memory,
        or memory that is not cached (a frame buffer).

--*/

{

    PHARDWARE_PTE Pte;
    HARDWARE_PTE Entry;

    Pte = (PHARDWARE_PTE)(PTE_BASE +
              ((VirtualAddress >> PAGE_SHIFT) & 0xfffffffffUI64) * sizeof(HARDWARE_PTE));

    while (Pages != 0) {
        *(PULONG64)&Entry = 0;
        Entry.Valid = 1;
        Entry.Table = 1;
        Entry.CachePolicy = CachePolicy;
        Entry.Shared = 3;
        Entry.Accessed = 1;
        Entry.PageFrameNumber = PageFrame;
        Entry.UserNoExecute = 1;
        Entry.PrivilegedNoExecute = 1;
        Entry.Dirty = 1;
        Entry.Write = 1;
        *Pte = Entry;
        Pte += 1;
        PageFrame += 1;
        Pages -= 1;
    }

    KeFlushCurrentTb();
}


PVOID
HalpMapEarly (
    IN PHYSICAL_ADDRESS PhysicalAddress,
    IN ULONG NumberOfBytes,
    IN BOOLEAN Device
    )

/*++

Routine Description:

    Maps physical addresses in the HAL's range of virtual addresses, for
    good.

Arguments:

    PhysicalAddress - Supplies the physical address.

    NumberOfBytes - Supplies the number of bytes to map.

    Device - Supplies whether the addresses are device registers or memory.

Return Value:

    The virtual address, or NULL if the range is used up.

--*/

{

    ULONG Offset = (ULONG)PhysicalAddress.QuadPart & (PAGE_SIZE - 1);
    ULONG Pages = (Offset + NumberOfBytes + PAGE_SIZE - 1) >> PAGE_SHIFT;
    ULONG_PTR Va;

    if ((HalpEarlyPages + Pages) > ((HAL_FRAME_BUFFER_VA - HAL_VA_START) >> PAGE_SHIFT)) {
        return NULL;
    }

    Va = HAL_VA_START + ((ULONG_PTR)HalpEarlyPages << PAGE_SHIFT);
    HalpEarlyPages += Pages;
    HalpMapPages(Va,
                 (ULONG64)PhysicalAddress.QuadPart >> PAGE_SHIFT,
                 Pages,
                 (Device != FALSE) ? UNCACHED_POLICY : CACHED_POLICY);

    return (PVOID)(Va + Offset);
}


PVOID
HalpMapFrameBuffer (
    IN ULONG64 PhysicalAddress,
    IN ULONG64 NumberOfBytes
    )

/*++

Routine Description:

    Maps the frame buffer of the firmware's display at its place in the
    HAL's range (HAL_FRAME_BUFFER_VA), as memory that is not cached.

Return Value:

    The virtual address, or NULL if the frame buffer is larger than its
    place.

--*/

{

    ULONG Offset = (ULONG)PhysicalAddress & (PAGE_SIZE - 1);

    if ((NumberOfBytes == 0) || ((NumberOfBytes + Offset) > HAL_FRAME_BUFFER_MAXIMUM)) {
        return NULL;
    }

    HalpMapPages(HAL_FRAME_BUFFER_VA,
                 PhysicalAddress >> PAGE_SHIFT,
                 (ULONG)((Offset + NumberOfBytes + PAGE_SIZE - 1) >> PAGE_SHIFT),
                 WRITECOMBINED_POLICY);

    return (PVOID)(HAL_FRAME_BUFFER_VA + Offset);
}


static
PUCHAR
HalpWindow (
    IN ULONG64 PhysicalAddress
    )

/*++

Routine Description:

    Moves the HAL's window to a physical address: sixteen pages of memory
    from the page of the address on.

Return Value:

    The virtual address of the physical address in the window.

--*/

{
    HalpMapPages(HAL_WINDOW, PhysicalAddress >> PAGE_SHIFT, HAL_WINDOW_PAGES, CACHED_POLICY);
    return (PUCHAR)(HAL_WINDOW + (PhysicalAddress & (PAGE_SIZE - 1)));
}


static
VOID
HalpReadMadt (
    IN PUCHAR Table,
    IN ULONG Length
    )

/*++

Routine Description:

    Reads the multiple APIC description table: the first processor's GIC
    interface and the distributor.

--*/

{

    ULONG Offset = 44;
    PUCHAR Entry;
    ULONG64 FirstFrames = 0;
    ULONG64 LastFrames = 0;
    ULONG64 Frames;

    while ((Offset + 2) <= Length) {
        Entry = Table + Offset;
        if (Entry[1] < 2) {
            break;
        }

        if ((Entry[0] == 0x0b) && (Entry[1] >= 76) &&
            ((*(ULONG UNALIGNED *)(Entry + 12) & 1) != 0) &&
            (HalpProcessorCount < MAXIMUM_PROCESSORS)) {

            //
            // A processor that is enabled: its affinity.
            //

            HalpProcessorMpidr[HalpProcessorCount] = *(ULONG64 UNALIGNED *)(Entry + 68);
            HalpProcessorCount += 1;

            //
            // Its redistributor, where the table gives one with each
            // processor and no range of them (VMware Fusion).
            //

            Frames = *(ULONG64 UNALIGNED *)(Entry + 60);
            if (Frames != 0) {
                if ((FirstFrames == 0) || (Frames < FirstFrames)) {
                    FirstFrames = Frames;
                }

                if (Frames > LastFrames) {
                    LastFrames = Frames;
                }
            }
        }

        if ((Entry[0] == 0x0b) && (Entry[1] >= 40) &&
            (HalpGicInterfacePhysical.QuadPart == 0)) {

            //
            // A GIC processor interface: the address of the interface of a
            // GIC of version 2.
            //

            HalpGicInterfacePhysical.QuadPart = *(ULONG64 UNALIGNED *)(Entry + 32);

        } else if ((Entry[0] == 0x0c) && (Entry[1] >= 24)) {

            //
            // The GIC distributor, and the version of the GIC.
            //

            HalpGicDistributorPhysical.QuadPart = *(ULONG64 UNALIGNED *)(Entry + 8);
            HalpGicVersion = Entry[20];

        } else if ((Entry[0] == 0x0e) && (Entry[1] >= 16) &&
                   (HalpGicRedistributorPhysical.QuadPart == 0)) {

            //
            // The redistributors of a GIC of version 3, one after the
            // other: the first range of them (a machine with more
            // processors than a range holds has a second, which is not
            // taken).
            //

            HalpGicRedistributorPhysical.QuadPart = *(ULONG64 UNALIGNED *)(Entry + 4);
            HalpGicRedistributorLength = *(ULONG UNALIGNED *)(Entry + 12);
        }

        Offset += Entry[1];
    }

    //
    // No range of redistributors: the frames the processors gave, taken as
    // one range from the lowest to the highest (two frames of 64 KB each).
    //

    if ((HalpGicRedistributorPhysical.QuadPart == 0) && (FirstFrames != 0)) {
        HalpGicRedistributorPhysical.QuadPart = FirstFrames;
        HalpGicRedistributorLength = (ULONG)(LastFrames - FirstFrames) + 0x20000;
    }
}


BOOLEAN
HalpReadFirmwareTables (
    IN PLOADER_PARAMETER_BLOCK LoaderBlock
    )

/*++

Routine Description:

    Finds the ACPI tables the HAL needs and takes from them where the
    interrupt controller and the serial port are and which interrupt the
    timer has, and maps the serial port.

Arguments:

    LoaderBlock - Supplies a pointer to the loader parameter block.

Return Value:

    TRUE if the tables describe an interrupt controller the HAL knows.

--*/

{

    ULONG64 Root = LoaderBlock->u.Arm64.AcpiRsdp;
    ULONG64 Xsdt;
    ULONG64 Tables[64];
    ULONG Count;
    ULONG Length;
    ULONG Index;
    PUCHAR Table;

    //
    // Firmware without ACPI tables: a machine the HAL knows by its kind
    // (halrpi.c), or none it can run on.
    //

    if (Root == 0) {
        if (HalpReadBoard() == FALSE) {
            return FALSE;
        }
        HalpUart = HalpMapEarly(HalpUartPhysical, PAGE_SIZE, TRUE);
        return TRUE;
    }

    Table = HalpWindow(Root);
    if ((RtlCompareMemory(Table, "RSD PTR ", 8) != 8) || (Table[15] < 2)) {
        return FALSE;
    }

    Xsdt = *(ULONG64 UNALIGNED *)(Table + 24);
    if (Xsdt == 0) {
        return FALSE;
    }

    Table = HalpWindow(Xsdt);
    Length = *(ULONG UNALIGNED *)(Table + 4);
    if ((RtlCompareMemory(Table, "XSDT", 4) != 4) || (Length < 36) ||
        (Length > (HAL_WINDOW_PAGES - 1) * PAGE_SIZE)) {
        return FALSE;
    }

    //
    // (The name of who made the tables: the HAL knows some machines by it.)
    //

    RtlCopyMemory(HalpOemId, Table + 10, sizeof(HalpOemId));
    HalpVmwareProbe();
    Count = (Length - 36) / 8;
    if (Count > 64) {
        Count = 64;
    }

    for (Index = 0; Index < Count; Index += 1) {
        Tables[Index] = *(ULONG64 UNALIGNED *)(Table + 36 + Index * 8);
    }

    for (Index = 0; Index < Count; Index += 1) {
        Table = HalpWindow(Tables[Index]);
        Length = *(ULONG UNALIGNED *)(Table + 4);
        if (Length > (HAL_WINDOW_PAGES - 1) * PAGE_SIZE) {
            Length = (HAL_WINDOW_PAGES - 1) * PAGE_SIZE;
        }

        //
        // (In the log of a VMware machine: every table by name, and those
        // of the processors, the timer and the serial port whole.)
        //

        if (HalpVmware) {
            CHAR Text[80];

            sprintf(Text, "HAL: table %.4s at %I64X, %u bytes\n", Table, Tables[Index], *(ULONG UNALIGNED *)(Table + 4));
            HalpVmwareOutput(Text);
            if ((RtlCompareMemory(Table, "APIC", 4) == 4) || (RtlCompareMemory(Table, "GTDT", 4) == 4) ||
                (RtlCompareMemory(Table, "SPCR", 4) == 4) || (RtlCompareMemory(Table, "DBG2", 4) == 4) ||
                (RtlCompareMemory(Table, "MCFG", 4) == 4)) {

                HalpVmwareDump((PCHAR)Table, Table, Length);
            }
        }

        if (RtlCompareMemory(Table, "APIC", 4) == 4) {
            HalpReadMadt(Table, Length);

        } else if ((RtlCompareMemory(Table, "GTDT", 4) == 4) && (Length >= 72)) {

            //
            // The interrupt of the virtual timer, and whether it is edge
            // triggered.
            //

            HalpTimerVector = *(ULONG UNALIGNED *)(Table + 64);
            HalpTimerLatched = (BOOLEAN)((*(ULONG UNALIGNED *)(Table + 68) & 1) != 0);

        } else if ((RtlCompareMemory(Table, "SPCR", 4) == 4) && (Length >= 52)) {

            //
            // The serial port, if it is a PL011 (or the subset of one the
            // server base system architecture names) in memory.
            //

            if (((Table[36] == SPCR_INTERFACE_PL011) ||
                 (Table[36] == SPCR_INTERFACE_SBSA_32BIT) ||
                 (Table[36] == SPCR_INTERFACE_SBSA)) && (Table[40] == 0)) {
                HalpUartPhysical.QuadPart = *(ULONG64 UNALIGNED *)(Table + 44);

                //
                // The table is kept for the kernel debugger's port driver
                // (HalpKdGetAcpiTablePhase0).
                //

                RtlZeroMemory(HalpSerialPortTable, sizeof(HalpSerialPortTable));
                RtlCopyMemory(HalpSerialPortTable,
                              Table,
                              (Length < sizeof(HalpSerialPortTable)) ?
                                  Length : sizeof(HalpSerialPortTable));

                HalpSerialPortTablePresent = TRUE;
            }

        } else if ((RtlCompareMemory(Table, "MCFG", 4) == 4) && (Length >= 60) &&
                   (HalpPciEcamPhysical.QuadPart == 0)) {

            //
            // The memory mapped configuration space of PCI: the first
            // segment's address and buses.
            //

            if (*(USHORT UNALIGNED *)(Table + 52) == 0) {
                HalpPciEcamFirstBus = Table[54];
                HalpPciEcamLastBus = Table[55];
                HalpPciEcamPhysical.QuadPart = *(ULONG64 UNALIGNED *)(Table + 44) +
                                               ((ULONG64)HalpPciEcamFirstBus << 20);
            }

        } else if ((RtlCompareMemory(Table, "FACP", 4) == 4) && (Length >= 131)) {

            //
            // The ARM boot flags: whether the power interface is called by
            // a hypervisor call.
            //

            HalpPsciUseHvc = (BOOLEAN)((*(USHORT UNALIGNED *)(Table + 129) & 2) != 0);
            if ((Length >= 148) && (*(ULONG64 UNALIGNED *)(Table + 140) != 0)) {
                HalpDsdtPhysical.QuadPart = *(ULONG64 UNALIGNED *)(Table + 140);

            } else {
                HalpDsdtPhysical.QuadPart = *(ULONG UNALIGNED *)(Table + 40);
            }
        }
    }

    if (HalpUartPhysical.QuadPart != 0) {
        HalpUart = HalpMapEarly(HalpUartPhysical, PAGE_SIZE, TRUE);
    }

    //
    // The version of the GIC, where the table leaves it open: 3 if there
    // are redistributors, else 2. Version 4 is version 3 to this HAL.
    //

    if (HalpGicVersion == 0) {
        HalpGicVersion = (HalpGicRedistributorPhysical.QuadPart != 0) ? 3 : 2;
    }

    if (HalpGicVersion > 3) {
        HalpGicVersion = 3;
    }

    //
    // On the serial port, if there is one: what the tables gave.
    //

    if ((HalpUart != NULL) || HalpVmware) {
        CHAR Text[200];

        sprintf(Text,
                "HAL: \"%.6s\": GIC version %u, distributor %I64X, redistributors %I64X (%X), interface %I64X, "
                "%u processor(s), timer %u\n",
                HalpOemId,
                HalpGicVersion,
                HalpGicDistributorPhysical.QuadPart,
                HalpGicRedistributorPhysical.QuadPart,
                HalpGicRedistributorLength,
                HalpGicInterfacePhysical.QuadPart,
                HalpProcessorCount,
                HalpTimerVector);

        HalpSerialOutput(Text);
    }

    return (BOOLEAN)((HalpGicDistributorPhysical.QuadPart != 0) &&
                     ((HalpGicVersion == 3) ?
                         (HalpGicRedistributorPhysical.QuadPart != 0) :
                         (HalpGicInterfacePhysical.QuadPart != 0)) &&
                     (HalpTimerVector != 0));
}


PVOID
HalpKdGetAcpiTablePhase0 (
    IN PLOADER_PARAMETER_BLOCK LoaderBlock,
    IN ULONG Signature
    )

/*++

Routine Description:

    Gives the kernel debugger's port driver (kdcom, which runs before the
    HAL is initialized) the table that names its port. It asks for the
    debug port table ("DBGP"); the firmware of these machines has the
    serial port console redirection table ("SPCR") instead, of the same
    layout up to the fields kdcom reads (the interface type, the address
    of the registers), and that is what it gets: the port of the firmware's
    console.

Arguments:

    LoaderBlock - Supplies a pointer to the loader parameter block.

    Signature - Supplies the signature of the table.

Return Value:

    The table, or NULL.

--*/

{
    UNREFERENCED_PARAMETER(LoaderBlock);

    if (((Signature == 0x50474244) || (Signature == 0x52435053)) &&
        (HalpSerialPortTablePresent != FALSE)) {

        return HalpSerialPortTable;
    }

    return NULL;
}


PVOID
HalpKdMapPhysicalMemory64 (
    IN PHYSICAL_ADDRESS PhysicalAddress,
    IN ULONG NumberPages
    )

/*++

Routine Description:

    Maps device registers for the kernel debugger's port driver, for good:
    the serial port the HAL itself writes to is mapped once.

--*/

{
    if ((HalpUart != NULL) && (NumberPages == 1) &&
        ((PhysicalAddress.QuadPart >> PAGE_SHIFT) == (HalpUartPhysical.QuadPart >> PAGE_SHIFT))) {

        return HalpUart - ((ULONG_PTR)HalpUart & (PAGE_SIZE - 1)) +
               ((ULONG)PhysicalAddress.QuadPart & (PAGE_SIZE - 1));
    }

    return HalpMapEarly(PhysicalAddress, NumberPages * PAGE_SIZE, TRUE);
}


VOID
HalpSerialOutput (
    IN PCHAR String
    )

/*++

Routine Description:

    Writes a string to the serial port, if the firmware named one.

Arguments:

    String - Supplies the string.

--*/

{

    ULONG Poll;
    BOOLEAN Prefix;

    if (HalpVmware) {
        HalpVmwareOutput(String);
    }

    if (HalpUart == NULL) {
        return;
    }

    Prefix = FALSE;
    while (*String != 0) {
        Poll = 0;
        while ((HAL_REG(HalpUart + PL011_FR) & PL011_FR_TXFF) != 0) {
            if (HalpBcm2712 && ++Poll == 100000) {
                return;
            }
        }

        if (*String == '\n' && !Prefix) {
            HAL_REG(HalpUart + PL011_DR) = '\r';
            Prefix = TRUE;
        } else {
            HAL_REG(HalpUart + PL011_DR) = (UCHAR)*String++;
            Prefix = FALSE;
        }
    }
}
