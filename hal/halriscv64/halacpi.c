/*++

Module Name:

    halacpi.c

Abstract:

    What the RISC-V HAL needs before memory management and the ACPI driver
    exist: a way to map device registers, the firmware's description of the
    processors, the interrupt controller and the serial port, and output on
    the serial port.

    The loader hands over the address of the ACPI root pointer, a map of all
    memory (HAL_MEMORY), by which the tables are read, and page tables for the
    HAL's range of addresses, empty. The HAL writes page table entries there
    itself, through the window of the page tables: the pages of the range for
    good, in order of use, and the frame buffer at its place.

    The tables read: the multiple APIC description table (the processors and
    the PLIC), the RISC-V hart capabilities table (the rate of the time, what
    the processors can do), the serial port console redirection table, the
    memory mapped configuration space of PCI, and the fixed description table.

Environment:

    Kernel mode, phase 0 of system initialization.

--*/

#include "halp.h"
#include <stdio.h>

//
// The serial port: a 16550.
//

#define UART_DATA               0
#define UART_STATUS             5
#define UART_STATUS_EMPTY       0x20

#define SPCR_INTERFACE_16550        0x00
#define SPCR_INTERFACE_16450        0x01
#define SPCR_INTERFACE_16550_WIDTH  0x12

//
// The access size of a generic address: how its registers are read. The
// registers of a 16550 are four bytes apart if it is a word, else one.
//

#define ACPI_ACCESS_WORD32      3

HALP_HART HalpHarts[MAXIMUM_PROCESSORS];
ULONG HalpProcessorCount;
ULONG HalpTimebase;
BOOLEAN HalpTimerCompare;
ULONG HalpCacheBlock;
BOOLEAN HalpDmaCoherent = TRUE;

PHYSICAL_ADDRESS HalpPlicPhysical;
ULONG HalpPlicLength;
ULONG HalpPlicSources;

PHYSICAL_ADDRESS HalpUartPhysical;
PUCHAR HalpUart;
static BOOLEAN HalpUartWords;

PHYSICAL_ADDRESS HalpDsdtPhysical;
CHAR HalpOemId[6];
PHYSICAL_ADDRESS HalpPciEcamPhysical;
ULONG HalpPciEcamFirstBus;
ULONG HalpPciEcamLastBus;

//
// The port the kernel debugger uses, which its port driver sets (kdcom), or
// NULL.
//

PUCHAR KdComPortInUse = NULL;

//
// The serial port console redirection table, kept for that driver.
//

static UCHAR HalpSerialPortTable[80];
static BOOLEAN HalpSerialPortTablePresent;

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

    CachePolicy - Supplies how the pages are cached, which a processor without
        page based memory types takes from the address.

--*/

{

    PHARDWARE_PTE Pte;
    HARDWARE_PTE Entry;

    if ((KeProcessorExtensions & KRISCV64_SVPBMT) == 0) {
        CachePolicy = CACHED_POLICY;
    }

    Pte = (PHARDWARE_PTE)(PTE_BASE +
              ((VirtualAddress >> PAGE_SHIFT) & 0x7FFFFFF) * sizeof(HARDWARE_PTE));

    while (Pages != 0) {
        *(PULONG64)&Entry = 0;
        Entry.Valid = 1;
        Entry.Read = 1;
        Entry.Write = 1;
        Entry.Global = 1;
        Entry.Accessed = 1;
        Entry.Dirty = 1;
        Entry.PageFrameNumber = PageFrame;
        Entry.CachePolicy = CachePolicy;
        *(volatile ULONG64 *)Pte = *(PULONG64)&Entry;
        Pte += 1;
        PageFrame += 1;
        Pages -= 1;
    }

    KiRiscv64FlushTb();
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
VOID
HalpReadMadt (
    IN PUCHAR Table,
    IN ULONG Length
    )

/*++

Routine Description:

    Reads the multiple APIC description table: the processors and the PLIC.
    A machine with an interrupt controller of the advanced architecture has
    other entries in place of the PLIC's, which this HAL does not read.

--*/

{

    ULONG Offset = 44;
    PUCHAR Entry;

    while ((Offset + 2) <= Length) {
        Entry = Table + Offset;
        if ((Entry[1] < 2) || ((Offset + Entry[1]) > Length)) {
            break;
        }

        if ((Entry[0] == 0x18) && (Entry[1] >= 24)) {

            //
            // A processor, if it is enabled. The identifier of its external
            // interrupts has the number of the PLIC in the upper eight bits
            // and the context in the lower sixteen.
            //

            if (((*(ULONG UNALIGNED *)(Entry + 4) & 1) != 0) &&
                (HalpProcessorCount < MAXIMUM_PROCESSORS)) {

                HalpHarts[HalpProcessorCount].HartId = *(ULONG64 UNALIGNED *)(Entry + 8);
                HalpHarts[HalpProcessorCount].PlicContext =
                    *(ULONG UNALIGNED *)(Entry + 20) & 0xFFFF;

                HalpProcessorCount += 1;
            }

        } else if ((Entry[0] == 0x1b) && (Entry[1] >= 36) &&
                   (HalpPlicPhysical.QuadPart == 0)) {

            HalpPlicSources = *(USHORT UNALIGNED *)(Entry + 12);
            HalpPlicLength = *(ULONG UNALIGNED *)(Entry + 20);
            HalpPlicPhysical.QuadPart = *(ULONG64 UNALIGNED *)(Entry + 24);
        }

        Offset += Entry[1];
    }
}


static
BOOLEAN
HalpHasExtension (
    IN PUCHAR Isa,
    IN ULONG Length,
    IN PCHAR Name
    )

/*++

Routine Description:

    Says whether the string of what a processor can do names an extension of
    more than one letter: such names are each preceded by an underscore.

--*/

{

    ULONG NameLength = (ULONG)strlen(Name);
    ULONG Index;

    for (Index = 1; (Index + NameLength) <= Length; Index += 1) {
        if ((Isa[Index - 1] == '_') &&
            (RtlCompareMemory(Isa + Index, Name, NameLength) == NameLength) &&
            (((Index + NameLength) == Length) ||
             (Isa[Index + NameLength] == '_') ||
             (Isa[Index + NameLength] == 0))) {

            return TRUE;
        }
    }

    return FALSE;
}


static
VOID
HalpReadRhct (
    IN PUCHAR Table,
    IN ULONG Length
    )

/*++

Routine Description:

    Reads the hart capabilities table: the rate of the time, and what the
    processors can do that the system uses where it is there. What one
    processor of several does not have is not used.

--*/

{

    ULONG Offset;
    ULONG NodeLength;
    ULONG IsaLength;
    PUCHAR Node;
    BOOLEAN First = TRUE;
    BOOLEAN Timer;
    BOOLEAN MemoryTypes;
    BOOLEAN CacheBlocks = FALSE;
    ULONG CacheBlock = 0;

    if (Length < 56) {
        return;
    }

    HalpTimebase = (ULONG)*(ULONG64 UNALIGNED *)(Table + 40);
    for (Offset = *(ULONG UNALIGNED *)(Table + 52);
         (Offset + 8) <= Length;
         Offset += NodeLength) {

        Node = Table + Offset;
        NodeLength = *(USHORT UNALIGNED *)(Node + 2);
        if ((NodeLength < 8) || ((Offset + NodeLength) > Length)) {
            break;
        }

        if (*(USHORT UNALIGNED *)Node == 0) {
            IsaLength = *(USHORT UNALIGNED *)(Node + 6);
            if (IsaLength > (NodeLength - 8)) {
                IsaLength = NodeLength - 8;
            }

            Timer = HalpHasExtension(Node + 8, IsaLength, "sstc");
            MemoryTypes = HalpHasExtension(Node + 8, IsaLength, "svpbmt");
            if (First) {
                HalpTimerCompare = Timer;
                CacheBlocks = HalpHasExtension(Node + 8, IsaLength, "zicbom");
                if (MemoryTypes) {
                    KeProcessorExtensions |= KRISCV64_SVPBMT;
                }

                First = FALSE;

            } else {
                HalpTimerCompare = (BOOLEAN)(HalpTimerCompare && Timer);
                CacheBlocks = (BOOLEAN)(CacheBlocks &&
                                        HalpHasExtension(Node + 8, IsaLength, "zicbom"));

                if (MemoryTypes == FALSE) {
                    KeProcessorExtensions &= ~KRISCV64_SVPBMT;
                }
            }

        } else if ((*(USHORT UNALIGNED *)Node == 1) && (NodeLength >= 10) &&
                   (Node[7] >= 4) && (Node[7] <= 12)) {

            //
            // The smallest block there is serves all.
            //

            if ((CacheBlock == 0) || ((1UL << Node[7]) < CacheBlock)) {
                CacheBlock = 1UL << Node[7];
            }
        }
    }

    HalpCacheBlock = CacheBlocks ? CacheBlock : 0;
}


BOOLEAN
HalpReadFirmwareTables (
    IN PLOADER_PARAMETER_BLOCK LoaderBlock
    )

/*++

Routine Description:

    Finds the ACPI tables the HAL needs, takes from them what it has to know,
    and maps the serial port.

Arguments:

    LoaderBlock - Supplies a pointer to the loader parameter block.

Return Value:

    TRUE if the tables describe a machine the HAL can run on.

--*/

{

    ULONG64 Root = LoaderBlock->u.RiscV64.AcpiRsdp;
    ULONG64 Xsdt;
    ULONG Count;
    ULONG Length;
    ULONG Index;
    PUCHAR Tables;
    PUCHAR Table;
    CHAR Text[200];

    HalpTimebase = LoaderBlock->u.RiscV64.TimebaseFrequency;

    //
    // (Firmware without ACPI tables describes the machine in a device tree:
    // not read yet.)
    //

    if (Root == 0) {
        return FALSE;
    }

    Table = HAL_MEMORY(Root);
    if ((RtlCompareMemory(Table, "RSD PTR ", 8) != 8) || (Table[15] < 2)) {
        return FALSE;
    }

    Xsdt = *(ULONG64 UNALIGNED *)(Table + 24);
    if (Xsdt == 0) {
        return FALSE;
    }

    Tables = HAL_MEMORY(Xsdt);
    Length = *(ULONG UNALIGNED *)(Tables + 4);
    if ((RtlCompareMemory(Tables, "XSDT", 4) != 4) || (Length < 36)) {
        return FALSE;
    }

    RtlCopyMemory(HalpOemId, Tables + 10, sizeof(HalpOemId));
    Count = (Length - 36) / 8;
    for (Index = 0; Index < Count; Index += 1) {
        Table = HAL_MEMORY(*(ULONG64 UNALIGNED *)(Tables + 36 + Index * 8));
        Length = *(ULONG UNALIGNED *)(Table + 4);

        if (RtlCompareMemory(Table, "APIC", 4) == 4) {
            HalpReadMadt(Table, Length);

        } else if (RtlCompareMemory(Table, "RHCT", 4) == 4) {
            HalpReadRhct(Table, Length);

        } else if ((RtlCompareMemory(Table, "SPCR", 4) == 4) && (Length >= 52)) {

            //
            // The serial port, if it is a 16550 in memory.
            //

            if (((Table[36] == SPCR_INTERFACE_16550) ||
                 (Table[36] == SPCR_INTERFACE_16450) ||
                 (Table[36] == SPCR_INTERFACE_16550_WIDTH)) && (Table[40] == 0)) {

                HalpUartPhysical.QuadPart = *(ULONG64 UNALIGNED *)(Table + 44);
                HalpUartWords = (BOOLEAN)(Table[43] == ACPI_ACCESS_WORD32);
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

        } else if ((RtlCompareMemory(Table, "FACP", 4) == 4) && (Length >= 44)) {
            if ((Length >= 148) && (*(ULONG64 UNALIGNED *)(Table + 140) != 0)) {
                HalpDsdtPhysical.QuadPart = *(ULONG64 UNALIGNED *)(Table + 140);

            } else {
                HalpDsdtPhysical.QuadPart = *(ULONG UNALIGNED *)(Table + 40);
            }
        }
    }

    //
    // (Mapped after all tables are read: how a page is cached depends on
    // what the processors can do.)
    //

    if (HalpUartPhysical.QuadPart != 0) {
        HalpUart = HalpMapEarly(HalpUartPhysical, 8 * sizeof(ULONG), TRUE);
    }

    //
    // On the serial port, if there is one: what the tables gave.
    //

    sprintf(Text,
            "HAL: \"%.6s\": PLIC %I64X (%X, %u sources), %u processor(s), time %u Hz%s%s, cache block %u\n",
            HalpOemId,
            HalpPlicPhysical.QuadPart,
            HalpPlicLength,
            HalpPlicSources,
            HalpProcessorCount,
            HalpTimebase,
            HalpTimerCompare ? ", sstc" : "",
            ((KeProcessorExtensions & KRISCV64_SVPBMT) != 0) ? ", svpbmt" : "",
            HalpCacheBlock);

    HalpSerialOutput(Text);
    return (BOOLEAN)((HalpPlicPhysical.QuadPart != 0) &&
                     (HalpProcessorCount != 0) &&
                     (HalpTimebase != 0));
}


PVOID
HalpKdGetAcpiTablePhase0 (
    IN PLOADER_PARAMETER_BLOCK LoaderBlock,
    IN ULONG Signature
    )

/*++

Routine Description:

    Gives the kernel debugger's port driver (kdcom, which runs before the
    HAL is initialized) the table that names its port. It asks for the debug
    port table ("DBGP"); the firmware of these machines has the serial port
    console redirection table ("SPCR") instead, of the same layout up to the
    fields kdcom reads.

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


static
VOID
HalpSerialCharacter (
    IN UCHAR Character
    )

{

    ULONG Poll;
    ULONG Status;

    for (Poll = 0; Poll < 1000000; Poll += 1) {     // (not for ever: a port that does not drain)
        Status = HalpUartWords ? HAL_REG(HalpUart + UART_STATUS * sizeof(ULONG)) :
                                 HAL_REG8(HalpUart + UART_STATUS);

        if ((Status & UART_STATUS_EMPTY) != 0) {
            break;
        }
    }

    if (HalpUartWords) {
        HAL_REG(HalpUart + UART_DATA) = Character;

    } else {
        HAL_REG8(HalpUart + UART_DATA) = Character;
    }
}


VOID
HalpSerialOutput (
    IN PCHAR String
    )

/*++

Routine Description:

    Writes a string to the serial port, if the firmware named one.

--*/

{
    if (HalpUart == NULL) {
        return;
    }

    for (; *String != 0; String += 1) {
        if (*String == '\n') {
            HalpSerialCharacter('\r');
        }

        HalpSerialCharacter((UCHAR)*String);
    }
}
