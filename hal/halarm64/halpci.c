/*++

Module Name:

    halpci.c

Abstract:

    PCI in the ARM64 HAL: the configuration space, the bus data routines
    over it, the translation of a bus address, and the interrupts of the
    bus.

    The configuration space is the memory mapped one of PCI Express, which
    the firmware describes in the MCFG table (halacpi.c): a megabyte for
    each bus, 4 KB for each function. The first sixteen buses are mapped.

    What ACPI describes in its name space and not in a table, the HAL does
    not read (there is no interpreter of ACPI's byte code here): the windows
    of the root bus in the processor's address space and the routing of the
    bus's interrupt pins. They are taken from a table of the machines the
    HAL knows, by the name the firmware's tables carry: QEMU's virt machine
    so far. On a machine that is not in the table there is no PCI bus.

    The firmware has given every device its addresses and every bridge its
    buses; the HAL leaves them. It writes the interrupt line of each
    function (the interrupt ID of the GIC its pin arrives at), which this
    firmware does not, for the PCI driver to read.

    The Raspberry Pi 4 has no such configuration space and no such tables.
    Its root complex (the BCM2711's) has its own configuration space in its
    registers, and an index and a data window to that of the buses behind
    it; the link of its root port carries one device, number 0: the USB 3
    host of the board. The firmware brings up the link, gives the device
    its memory in the one window of the bridge and writes the interrupt ID
    its pin arrives at into its interrupt line, and says so by an adapter
    "PCI" in the configuration tree. As on the 32-bit port the bus is not a
    device of Plug and Play there (the PCI driver does not run on it): the
    port driver of the USB host finds its controller with HalGetBusData and
    takes what the firmware assigned from HalAssignSlotResources.

    The PCI driver finds the root bus as a device of the HAL's Plug and
    Play driver (halpnp.c) and reads and writes configuration space through
    that device's interface; HalGetBusDataByOffset and its like serve the
    code that does not come that way.

Environment:

    Kernel mode.

--*/

#include "halp.h"
#include "pci.h"
#include <stdio.h>

#define HAL_PCI_MAPPED_BUSES    256
#define HAL_PCI_BUS_SIZE        0x100000

//
// The machines whose PCI root bus the HAL knows.
//

typedef struct _HALP_PCI_MACHINE {
    CHAR OemId[7];
    ULONG64 IoPhysical;                 // where the bus's I/O space is in memory
    ULONG IoLength;
    ULONG MemoryBase;                   // the window of the bus's memory space
    ULONG MemoryLimit;
    ULONG InterruptBase;                // the GIC's interrupt ID of the root's pin A, device 0
} HALP_PCI_MACHINE, *PHALP_PCI_MACHINE;

static const HALP_PCI_MACHINE HalpPciMachines[] = {

    //
    // QEMU's virt machine: its PCI Express host (hw\arm\virt.c): the I/O
    // window, the 32-bit memory window, and shared peripheral interrupts 3
    // to 6, which a device's pin reaches by its device number.
    //

#if defined(_RISCV64_)

    //
    // The one of QEMU for RISC-V (hw\riscv\virt.c) has the same name and
    // other addresses: sources 32 to 35 of the PLIC.
    //

    { "BOCHS ", 0x03000000, 0x10000, 0x40000000, 0x7fffffff, 32 }

#else

    { "BOCHS ", 0x3eff0000, 0x10000, 0x10000000, 0x3efeffff, 32 + 3 }

#endif

};

//
// The PCI Express connector of a Raspberry Pi 5: no I/O space, the 64 MB of
// the bus the firmware opened as its memory, and INTA of the link, the GIC
// interrupt 251, by the place the HAL has for it (halp.h; arcfw\arm\pcie.c,
// PcieInitializeExternal).
//

static const HALP_PCI_MACHINE HalpPciPi5 = { "RPI5  ", 0, 0, 0xF8000000, 0xFBFFFFFF, HAL_PI5_PCIE1_SLOT };

//
// A machine that is not in the table (VMware Fusion, and whatever else has
// ACPI tables and the memory mapped configuration space): its windows are
// what holds the memory the firmware gave the devices, below 4 GB and
// above, it has no I/O space, and the interrupt ID of each pin of each
// device of the root bus is read out of the DSDT (HalpPciReadRouting):
// zero where it is not known.
//

static HALP_PCI_MACHINE HalpPciGeneric;

static
VOID
HalpPciKeepDisplay (
    VOID
    );
static UCHAR HalpPciRoute[PCI_MAX_DEVICES][4];
static ULONG64 HalpPciLow[2];
static ULONG64 HalpPciHigh[2];

//
// The ranges of memory the functions and bridges of an unknown machine
// have below 4 GB, as the scan met them, and the windows made of them for
// the root bus: ranges near each other together, the others apart. One
// window from the lowest to the highest covered, on a VMware machine, its
// memory and the configuration space of its PCI bus (3D500000 to FFCFFFFF
// with memory at 80000000): the bus did not come up and text setup found
// no disk (0x7B; Fusion, 2026-12-23).
//

#define HAL_PCI_NOTED       160
#define HAL_PCI_WINDOWS     6

static ULONG64 HalpPciNoted[HAL_PCI_NOTED][2];
static ULONG HalpPciNotedCount;
static ULONG64 HalpPciWindows[HAL_PCI_WINDOWS][2];
static ULONG HalpPciWindowCount;
static BOOLEAN HalpPciWindowOfFirmware;

BOOLEAN HalpPciPresent;
ULONG HalpPciFirstBus;
ULONG HalpPciLastBus;
const HALP_PCI_MACHINE *HalpPciMachine;

static PUCHAR HalpPciConfiguration[HAL_PCI_MAPPED_BUSES];

//
// The root complex of the BCM2711 (Raspberry Pi 4): its registers, the
// index and the data window of the configuration space behind it, and its
// memory window: where it is in the processor's address space and on the
// bus (what the firmware sets, arcfw\arm\pcie.c).
//

#define BCM2711_PCIE_PHYSICAL           0xFD500000
#define BCM2711_PCIE_LENGTH             0xA000
#define BCM2711_PCIE_CONFIG_DATA        0x8000
#define BCM2711_PCIE_CONFIG_INDEX       0x9000
#define BCM2711_PCIE_LINK_BUS           1
#define BCM2711_PCIE_WINDOW_PHYSICAL    0x600000000UI64
#define BCM2711_PCIE_WINDOW_BUS         0xF8000000
#define BCM2711_PCIE_WINDOW_LENGTH      0x04000000

//
// The root complex of the PCI Express connector of the BCM2712 (Raspberry
// Pi 5), which the firmware sets up like the one above when a device is on
// the connector: the same kind of registers at another place, the same
// window of the bus at another place of the processor (arcfw\arm\pcie.c,
// PcieInitializeExternal). The RP1's link is not a bus of Windows.
//

#define BCM2712_PCIE1_PHYSICAL          0x1000110000UI64
#define BCM2712_PCIE1_WINDOW_PHYSICAL   0x1BF8000000UI64

#define HalpPciBcmPhysical()        (HalpBcm2712 ? BCM2712_PCIE1_PHYSICAL : (ULONG64)BCM2711_PCIE_PHYSICAL)
#define HalpPciBcmWindowPhysical()  (HalpBcm2712 ? BCM2712_PCIE1_WINDOW_PHYSICAL : BCM2711_PCIE_WINDOW_PHYSICAL)

static PUCHAR HalpPciBcm2711;

//
// The functions the buses of the board cannot have: the bridge is alone on
// bus 0, and the link carries one device. They read as all ones, as an
// empty slot does (their cycles are not run).
//

#define HAL_BCM2711_NO_FUNCTION(Bus, Device, Function) \
    ((((Bus) <= BCM2711_PCIE_LINK_BUS) && ((Device) != 0)) || (((Bus) == 0) && ((Function) != 0)))
static KSPIN_LOCK HalpPciConfigLock;


static
PUCHAR
HalpPciFunction (
    IN ULONG Bus,
    IN ULONG Device,
    IN ULONG Function
    )

/*++

Routine Description:

    Returns the address of the configuration space of a function, or NULL
    if its bus is not one the HAL has mapped.

--*/

{

    if (HalpPciBcm2711 != NULL) {

        //
        // The bridge itself on bus 0; behind it the function the index
        // names (the caller holds the lock of the configuration space).
        //

        if ((Bus > HalpPciLastBus) || (Device >= PCI_MAX_DEVICES) || (Function >= PCI_MAX_FUNCTION) ||
            HAL_BCM2711_NO_FUNCTION(Bus, Device, Function)) {
            return NULL;
        }

        if (Bus == 0) {
            return HalpPciBcm2711;
        }

        WRITE_REGISTER_ULONG((PULONG)(HalpPciBcm2711 + BCM2711_PCIE_CONFIG_INDEX),
                             (Bus << 20) | (Device << 15) | (Function << 12));
        return HalpPciBcm2711 + BCM2711_PCIE_CONFIG_DATA;
    }

    if ((HalpPciPresent == FALSE) || (Bus < HalpPciFirstBus) || (Bus > HalpPciLastBus) ||
        ((Bus - HalpPciFirstBus) >= HAL_PCI_MAPPED_BUSES) ||
        (HalpPciConfiguration[Bus - HalpPciFirstBus] == NULL) ||
        (Device >= PCI_MAX_DEVICES) || (Function >= PCI_MAX_FUNCTION)) {
        return NULL;
    }

    return HalpPciConfiguration[Bus - HalpPciFirstBus] + (Device << 15) + (Function << 12);
}


static
ULONG
HalpPciReadSpace (
    IN ULONG Bus,
    IN ULONG Device,
    IN ULONG Function,
    OUT PVOID Buffer,
    IN ULONG Offset,
    IN ULONG Length
    )

/*++

Routine Description:

    Reads the configuration space of a function, each register in its own
    width where the range allows.

Return Value:

    The number of bytes read: Length, or zero if there is no such bus. (A
    function that is not there reads as all ones.)

--*/

{

    PUCHAR Space = HalpPciFunction(Bus, Device, Function);
    PUCHAR Data = Buffer;
    ULONG End = Offset + Length;

    if ((Space == NULL) && (HalpPciBcm2711 != NULL) && (Bus <= HalpPciLastBus) && (End <= 0x1000) &&
        (Device < PCI_MAX_DEVICES) && (Function < PCI_MAX_FUNCTION)) {
        RtlFillMemory(Buffer, Length, 0xFF);
        return Length;
    }

    if ((Space == NULL) || (End > 0x1000)) {
        return 0;
    }

    while (Offset < End) {
        if (((Offset & 1) != 0) || ((End - Offset) < 2)) {
            *Data = READ_REGISTER_UCHAR(Space + Offset);
            Data += 1;
            Offset += 1;

        } else if (((Offset & 2) != 0) || ((End - Offset) < 4)) {
            *(USHORT UNALIGNED *)Data = READ_REGISTER_USHORT((PUSHORT)(Space + Offset));
            Data += 2;
            Offset += 2;

        } else {
            *(ULONG UNALIGNED *)Data = READ_REGISTER_ULONG((PULONG)(Space + Offset));
            Data += 4;
            Offset += 4;
        }
    }

    return Length;
}


static
ULONG
HalpPciWriteSpace (
    IN ULONG Bus,
    IN ULONG Device,
    IN ULONG Function,
    IN PVOID Buffer,
    IN ULONG Offset,
    IN ULONG Length
    )

/*++

Routine Description:

    Writes the configuration space of a function.

Return Value:

    The number of bytes written: Length, or zero if there is no such bus.

--*/

{

    PUCHAR Space = HalpPciFunction(Bus, Device, Function);
    PUCHAR Data = Buffer;
    ULONG End = Offset + Length;

    if ((Space == NULL) || (End > 0x1000)) {
        return 0;
    }

    while (Offset < End) {
        if (((Offset & 1) != 0) || ((End - Offset) < 2)) {
            WRITE_REGISTER_UCHAR(Space + Offset, *Data);
            Data += 1;
            Offset += 1;

        } else if (((Offset & 2) != 0) || ((End - Offset) < 4)) {
            WRITE_REGISTER_USHORT((PUSHORT)(Space + Offset), *(USHORT UNALIGNED *)Data);
            Data += 2;
            Offset += 2;

        } else {
            WRITE_REGISTER_ULONG((PULONG)(Space + Offset), *(ULONG UNALIGNED *)Data);
            Data += 4;
            Offset += 4;
        }
    }

    return Length;
}


ULONG
HalpPciReadConfig (
    IN ULONG Bus,
    IN ULONG Device,
    IN ULONG Function,
    IN PVOID Buffer,
    IN ULONG Offset,
    IN ULONG Length
    )

/*++

Routine Description:

    Reads the configuration space of a function. Where the space is behind
    an index (the Raspberry Pi 4), the index is held for the read.

--*/

{

    KIRQL OldIrql;
    ULONG Read;

    if (HalpPciBcm2711 == NULL) {
        return HalpPciReadSpace(Bus, Device, Function, Buffer, Offset, Length);
    }

    KeAcquireSpinLock(&HalpPciConfigLock, &OldIrql);
    Read = HalpPciReadSpace(Bus, Device, Function, Buffer, Offset, Length);
    KeReleaseSpinLock(&HalpPciConfigLock, OldIrql);
    return Read;
}


ULONG
HalpPciWriteConfig (
    IN ULONG Bus,
    IN ULONG Device,
    IN ULONG Function,
    IN PVOID Buffer,
    IN ULONG Offset,
    IN ULONG Length
    )

/*++

Routine Description:

    Writes the configuration space of a function, as HalpPciReadConfig
    reads it.

--*/

{

    KIRQL OldIrql;
    ULONG Written;

    if (HalpPciBcm2711 == NULL) {
        return HalpPciWriteSpace(Bus, Device, Function, Buffer, Offset, Length);
    }

    KeAcquireSpinLock(&HalpPciConfigLock, &OldIrql);
    Written = HalpPciWriteSpace(Bus, Device, Function, Buffer, Offset, Length);
    KeReleaseSpinLock(&HalpPciConfigLock, OldIrql);
    return Written;
}


static
ULONG
HalpPciIoRegisters (
    IN ULONG Bus,
    IN ULONG Device,
    IN ULONG Function
    )

/*++

Routine Description:

    Says which base address registers of a function are for I/O: a bit for
    each of the six (two of a bridge), by what they hold.

--*/

{
    UCHAR Header = 0;
    ULONG Registers;
    ULONG Index;
    ULONG Raw;
    ULONG Set = 0;

    HalpPciReadConfig(Bus, Device, Function, &Header, 0x0E, 1);
    Header &= ~PCI_MULTIFUNCTION;
    if (Header == PCI_BRIDGE_TYPE) {
        Registers = 2;
    } else if (Header == PCI_DEVICE_TYPE) {
        Registers = 6;
    } else {
        return 0;
    }

    for (Index = 0; Index < Registers; Index += 1) {
        Raw = 0;
        HalpPciReadConfig(Bus, Device, Function, &Raw, 0x10 + Index * 4, sizeof(Raw));
        if ((Raw & PCI_ADDRESS_IO_SPACE) != 0) {
            Set |= 1 << Index;
        } else if ((Raw & PCI_ADDRESS_MEMORY_TYPE_MASK) == PCI_TYPE_64BIT) {
            Index += 1;
        }
    }

    return Set;
}


BOOLEAN
HalpPciWithoutIo (
    VOID
    )

/*++

Routine Description:

    Says whether the machine has a PCI bus with no I/O space at all: one
    the HAL has no table entry for, whose firmware names no I/O window (a
    VMware machine for ARM).

--*/

{
    return (BOOLEAN)(HalpPciPresent && (HalpPciMachine == &HalpPciGeneric) && (HalpPciGeneric.IoLength == 0));
}


static
VOID
HalpPciHideIo (
    IN ULONG Bus,
    IN ULONG Device,
    IN ULONG Function,
    IN OUT PVOID Buffer,
    IN ULONG Offset,
    IN ULONG Length
    )

/*++

Routine Description:

    Takes the I/O space out of what the PCI driver reads of a function's
    configuration, on a machine that has none: a bridge's I/O window reads
    as closed (base above limit), a base address register for I/O as not
    there (zero, as it also reads when it is sized).

    The firmware of such a machine leaves every bridge with an I/O window
    of 0 to FFF, which is an open one; the PCI driver took it for what the
    bridge needs, the root had no I/O to give, the bridges did not start
    and nothing behind them was found: the disk controller of a VMware
    machine, whose text setup stopped with 0x7B (Fusion, 2026-12-23).

--*/

{
    PUCHAR Bytes = Buffer;
    UCHAR Header = 0;
    ULONG Registers;
    ULONG Index;
    ULONG Raw;
    ULONG At;

    if ((Offset >= 0x28) || (Offset + Length <= 0x10)) {
        return;
    }

    HalpPciReadConfig(Bus, Device, Function, &Header, 0x0E, 1);
    Header &= ~PCI_MULTIFUNCTION;
    if (Header == PCI_BRIDGE_TYPE) {

        //
        // (A bridge's I/O window is closed in the bridge itself, once:
        // HalpPciCloseIo. Read as closed while the registers said
        // something else, the PCI driver's start of what is behind the
        // bridge failed.)
        //

        Registers = 2;

    } else if (Header == PCI_DEVICE_TYPE) {
        Registers = 6;

    } else {
        return;
    }

    for (Index = 0; Index < Registers; Index += 1) {
        Raw = 0;
        HalpPciReadConfig(Bus, Device, Function, &Raw, 0x10 + Index * 4, sizeof(Raw));
        if ((Raw & PCI_ADDRESS_IO_SPACE) != 0) {
            for (At = 0; At < Length; At += 1) {
                if ((Offset + At >= 0x10 + Index * 4) && (Offset + At < 0x14 + Index * 4)) {
                    Bytes[At] = 0;
                }
            }

        } else if ((Raw & PCI_ADDRESS_MEMORY_TYPE_MASK) == PCI_TYPE_64BIT) {

            //
            // (The upper half of a 64-bit memory address is not a register
            // of its own.)
            //

            Index += 1;
        }
    }
}


ULONG
HalGetBusDataByOffset (
    IN BUS_DATA_TYPE BusDataType,
    IN ULONG BusNumber,
    IN ULONG SlotNumber,
    IN PVOID Buffer,
    IN ULONG Offset,
    IN ULONG Length
    )

/*++

Routine Description:

    This function returns the bus data for a slot or address: the
    configuration space of a PCI function.

Return Value:

    The amount of data stored into the buffer: zero if there is no such bus,
    two if there is no such function (the buffer then has the vendor
    identifier that says so).

--*/

{

    PCI_SLOT_NUMBER Slot;
    USHORT Vendor;

    if ((BusDataType != PCIConfiguration) || (Length == 0)) {
        return 0;
    }

    Slot.u.AsULONG = SlotNumber;
    if (HalpPciReadConfig(BusNumber,
                          Slot.u.bits.DeviceNumber,
                          Slot.u.bits.FunctionNumber,
                          &Vendor,
                          0,
                          sizeof(Vendor)) == 0) {
        return 0;
    }

    if (Vendor == PCI_INVALID_VENDORID) {
        if ((Offset == 0) && (Length >= sizeof(USHORT))) {
            *(USHORT UNALIGNED *)Buffer = PCI_INVALID_VENDORID;
            return sizeof(USHORT);
        }

        return 0;
    }

    Length = HalpPciReadConfig(BusNumber,
                               Slot.u.bits.DeviceNumber,
                               Slot.u.bits.FunctionNumber,
                               Buffer,
                               Offset,
                               Length);

    if ((Length != 0) && HalpPciWithoutIo()) {
        HalpPciHideIo(BusNumber, Slot.u.bits.DeviceNumber, Slot.u.bits.FunctionNumber, Buffer, Offset, Length);
    }

    if (HalpVmwareTrace && (BusNumber < 256)) {
        static UCHAR Seen[32];

        if ((Seen[BusNumber >> 3] & (1 << (BusNumber & 7))) == 0) {
            CHAR Text[100];

            Seen[BusNumber >> 3] |= (UCHAR)(1 << (BusNumber & 7));
            sprintf(Text, "HAL: the configuration of PCI bus %lu is read (function %lu.%lu first)\n", BusNumber,
                    (ULONG)Slot.u.bits.DeviceNumber, (ULONG)Slot.u.bits.FunctionNumber);
            HalpSerialOutput(Text);
        }
    }

    return Length;
}


ULONG
HalSetBusDataByOffset (
    IN BUS_DATA_TYPE BusDataType,
    IN ULONG BusNumber,
    IN ULONG SlotNumber,
    IN PVOID Buffer,
    IN ULONG Offset,
    IN ULONG Length
    )

/*++

Routine Description:

    This function sets the bus data for a slot or address: the
    configuration space of a PCI function.

Return Value:

    The amount of data written.

--*/

{

    PCI_SLOT_NUMBER Slot;
    USHORT Vendor;

    if ((BusDataType != PCIConfiguration) || (Length == 0)) {
        return 0;
    }

    Slot.u.AsULONG = SlotNumber;
    if ((HalpPciReadConfig(BusNumber,
                           Slot.u.bits.DeviceNumber,
                           Slot.u.bits.FunctionNumber,
                           &Vendor,
                           0,
                           sizeof(Vendor)) == 0) ||
        (Vendor == PCI_INVALID_VENDORID)) {
        return 0;
    }

    if (HalpVmwareTrace && (BusNumber != 0) && (Offset <= 4) && (Offset + Length >= 6)) {
        static ULONG Written;

        if (Written < 48) {
            CHAR Text[100];

            Written += 1;
            sprintf(Text, "HAL: PCI %lu.%lu.%lu command written: %04X\n", BusNumber, (ULONG)Slot.u.bits.DeviceNumber,
                    (ULONG)Slot.u.bits.FunctionNumber, *(USHORT UNALIGNED *)((PUCHAR)Buffer + 4 - Offset));
            HalpSerialOutput(Text);
        }
    }

    //
    // On a machine without I/O space a function's I/O stays as the
    // firmware left it and off: a write does not reach an I/O base address
    // register (they read as absent, HalpPciHideIo, and the PCI driver,
    // which sizes a function by writing its registers and putting back
    // what it read, put zero into them), and does not set the I/O bit of
    // the command register. With several functions' I/O at port 0 and
    // enabled the virtual machine itself gave up (VMware Fusion: an
    // unrecoverable error in its I/O space, 2026-12-23).
    //

    if (HalpPciWithoutIo() && (Offset < 0x28) && (Length <= 256)) {
        UCHAR Copy[256];
        ULONG Hidden = HalpPciIoRegisters(BusNumber, Slot.u.bits.DeviceNumber, Slot.u.bits.FunctionNumber);
        ULONG At;
        ULONG Start;

        RtlCopyMemory(Copy, Buffer, Length);
        if ((Offset <= 4) && (Offset + Length > 4)) {
            Copy[4 - Offset] &= ~PCI_ENABLE_IO_SPACE;
        }

        for (At = 0; At < Length; ) {
            ULONG Register = Offset + At;

            if ((Register >= 0x10) && (Register < 0x28) && ((Hidden & (1 << ((Register - 0x10) / 4))) != 0)) {
                At += 1;
                continue;
            }

            Start = At;
            while ((At < Length) &&
                   !((Offset + At >= 0x10) && (Offset + At < 0x28) &&
                     ((Hidden & (1 << ((Offset + At - 0x10) / 4))) != 0))) {

                At += 1;
            }

            HalpPciWriteConfig(BusNumber, Slot.u.bits.DeviceNumber, Slot.u.bits.FunctionNumber, Copy + Start,
                               Offset + Start, At - Start);
        }

        return Length;
    }

    return HalpPciWriteConfig(BusNumber,
                              Slot.u.bits.DeviceNumber,
                              Slot.u.bits.FunctionNumber,
                              Buffer,
                              Offset,
                              Length);
}


ULONG
HalGetBusData (
    IN BUS_DATA_TYPE BusDataType,
    IN ULONG BusNumber,
    IN ULONG SlotNumber,
    IN PVOID Buffer,
    IN ULONG Length
    )

{
    return HalGetBusDataByOffset(BusDataType, BusNumber, SlotNumber, Buffer, 0, Length);
}


ULONG
HalSetBusData (
    IN BUS_DATA_TYPE BusDataType,
    IN ULONG BusNumber,
    IN ULONG SlotNumber,
    IN PVOID Buffer,
    IN ULONG Length
    )

{
    return HalSetBusDataByOffset(BusDataType, BusNumber, SlotNumber, Buffer, 0, Length);
}


BOOLEAN
HalTranslateBusAddress (
    IN INTERFACE_TYPE InterfaceType,
    IN ULONG BusNumber,
    IN PHYSICAL_ADDRESS BusAddress,
    IN OUT PULONG AddressSpace,
    OUT PPHYSICAL_ADDRESS TranslatedAddress
    )

/*++

Routine Description:

    This function translates a bus-relative address into a system physical
    address. Memory of every bus is at the address the bus names. The I/O
    space of the PCI bus is a window in memory: a port translates to an
    address in the window, in memory.

Return Value:

    TRUE if the address was translated.

--*/

{

    UNREFERENCED_PARAMETER(BusNumber);

    if (*AddressSpace == 0) {

        //
        // (The memory of the PCI bus of a Raspberry Pi 4 is a window above
        // 4 GB of the processor's address space.)
        //

        if ((HalpPciBcm2711 != NULL) && (InterfaceType == PCIBus) &&
            ((ULONG64)BusAddress.QuadPart >= BCM2711_PCIE_WINDOW_BUS) &&
            ((ULONG64)BusAddress.QuadPart < (ULONG64)BCM2711_PCIE_WINDOW_BUS + BCM2711_PCIE_WINDOW_LENGTH)) {
            TranslatedAddress->QuadPart = HalpPciBcmWindowPhysical() +
                                          ((ULONG64)BusAddress.QuadPart - BCM2711_PCIE_WINDOW_BUS);
            return TRUE;
        }

        *TranslatedAddress = BusAddress;
        return TRUE;
    }

    if ((HalpPciMachine == NULL) ||
        ((InterfaceType != PCIBus) && (InterfaceType != Isa) && (InterfaceType != Internal)) ||
        ((ULONG64)BusAddress.QuadPart >= HalpPciMachine->IoLength)) {
        return FALSE;
    }

    TranslatedAddress->QuadPart = HalpPciMachine->IoPhysical + BusAddress.QuadPart;
    *AddressSpace = 0;
    return TRUE;
}


static
VOID
HalpPciRouteBus (
    IN ULONG Bus,
    IN ULONG Depth,
    IN PUCHAR Bridges
    )

/*++

Routine Description:

    Writes the interrupt line of every function of a bus and of the buses
    below it: the interrupt ID of the GIC that the function's pin arrives
    at. A pin of a device behind bridges turns by the device's number at
    each bridge on its way to the root, and at the root by the number of
    the last bridge.

Arguments:

    Bus - Supplies the number of the bus.

    Depth - Supplies the number of bridges between the root and the bus.

    Bridges - Supplies the device numbers of those bridges, from the root.

--*/

{

    PCI_COMMON_CONFIG Config;
    UCHAR Chain[8];
    ULONG Device;
    ULONG Function;
    ULONG Pin;
    ULONG Number;
    ULONG Level;
    UCHAR Line;

    for (Device = 0; Device < PCI_MAX_DEVICES; Device += 1) {
        for (Function = 0; Function < PCI_MAX_FUNCTION; Function += 1) {
            if ((HalpPciReadConfig(Bus, Device, Function, &Config, 0, PCI_COMMON_HDR_LENGTH) == 0) ||
                (Config.VendorID == PCI_INVALID_VENDORID)) {
                if (Function == 0) {
                    break;
                }

                continue;
            }

            if ((Config.u.type0.InterruptPin >= 1) && (Config.u.type0.InterruptPin <= 4)) {
                Pin = Config.u.type0.InterruptPin - 1;
                Number = Device;
                for (Level = Depth; Level != 0; Level -= 1) {
                    Pin = (Pin + Number) & 3;
                    Number = Bridges[Level - 1];
                }

                if (HalpPciMachine == &HalpPciGeneric) {
                    Line = HalpPciRoute[Number & (PCI_MAX_DEVICES - 1)][Pin];
                    if (Line == 0) {
                        Line = 0xFF;
                    }

                } else {
                    Line = (UCHAR)(HalpPciMachine->InterruptBase + ((Pin + Number) & 3));
                }

                HalpPciWriteConfig(Bus,
                                   Device,
                                   Function,
                                   &Line,
                                   FIELD_OFFSET(PCI_COMMON_CONFIG, u.type0.InterruptLine),
                                   sizeof(Line));
            }

            if (((Config.HeaderType & ~PCI_MULTIFUNCTION) == PCI_BRIDGE_TYPE) &&
                (Config.u.type1.SecondaryBus > Bus) && (Depth < sizeof(Chain))) {
                RtlCopyMemory(Chain, Bridges, Depth);
                Chain[Depth] = (UCHAR)Device;
                HalpPciRouteBus(Config.u.type1.SecondaryBus, Depth + 1, Chain);
            }

            if ((Function == 0) && ((Config.HeaderType & PCI_MULTIFUNCTION) == 0)) {
                break;
            }
        }
    }
}


static
VOID
HalpPciNoteMemory (
    IN ULONG64 Base,
    IN ULONG64 Length
    )
{
    PULONG64 Window = (Base >= 0x100000000UI64) ? HalpPciHigh : HalpPciLow;

    if ((Base == 0) || (Length == 0)) {
        return;
    }

    if ((Window == HalpPciLow) && (HalpPciNotedCount < HAL_PCI_NOTED)) {
        HalpPciNoted[HalpPciNotedCount][0] = Base & ~0xFFFFFUI64;
        HalpPciNoted[HalpPciNotedCount][1] = (Base + Length + 0xFFFFF) & ~0xFFFFFUI64;
        HalpPciNotedCount += 1;
    }

    if ((Window[1] == 0) || (Base < Window[0])) {
        Window[0] = Base;
    }

    if ((Base + Length) > Window[1]) {
        Window[1] = Base + Length;
    }
}

static
VOID
HalpPciMakeWindows (
    VOID
    )

/*++

Routine Description:

    Makes the windows of the root bus below 4 GB: the one the firmware's
    tables name, if they name one that holds everything found; else the
    ranges the scan noted, those within a distance of each other merged,
    the distance doubled until no more than HAL_PCI_WINDOWS are left.

--*/

{
    ULONG64 Gap = 0x1000000;
    ULONG64 Swap;
    ULONG Index;
    ULONG Other;

    HalpPciWindowCount = 0;
    if (HalpPciWindowOfFirmware || (HalpPciNotedCount == 0) || (HalpPciNotedCount == HAL_PCI_NOTED)) {
        if (HalpPciGeneric.MemoryLimit > HalpPciGeneric.MemoryBase) {
            HalpPciWindows[0][0] = HalpPciGeneric.MemoryBase;
            HalpPciWindows[0][1] = (ULONG64)HalpPciGeneric.MemoryLimit + 1;
            HalpPciWindowCount = 1;
        }

        return;
    }

    for (Index = 1; Index < HalpPciNotedCount; Index += 1) {
        for (Other = Index; (Other != 0) && (HalpPciNoted[Other][0] < HalpPciNoted[Other - 1][0]); Other -= 1) {
            Swap = HalpPciNoted[Other][0];
            HalpPciNoted[Other][0] = HalpPciNoted[Other - 1][0];
            HalpPciNoted[Other - 1][0] = Swap;
            Swap = HalpPciNoted[Other][1];
            HalpPciNoted[Other][1] = HalpPciNoted[Other - 1][1];
            HalpPciNoted[Other - 1][1] = Swap;
        }
    }

    for (;;) {
        ULONG Count = 0;
        ULONG64 Start = HalpPciNoted[0][0];
        ULONG64 End = HalpPciNoted[0][1];

        for (Index = 1; Index <= HalpPciNotedCount; Index += 1) {
            if ((Index < HalpPciNotedCount) && (HalpPciNoted[Index][0] <= End + Gap)) {
                if (HalpPciNoted[Index][1] > End) {
                    End = HalpPciNoted[Index][1];
                }

                continue;
            }

            if (Count < HAL_PCI_WINDOWS) {
                HalpPciWindows[Count][0] = Start;
                HalpPciWindows[Count][1] = End;
            }

            Count += 1;
            if (Index < HalpPciNotedCount) {
                Start = HalpPciNoted[Index][0];
                End = HalpPciNoted[Index][1];
            }
        }

        if (Count <= HAL_PCI_WINDOWS) {
            HalpPciWindowCount = Count;
            return;
        }

        Gap *= 2;
    }
}


BOOLEAN
HalpPciLowWindow (
    IN ULONG Index,
    OUT PULONG Base,
    OUT PULONG Length
    )

/*++

Routine Description:

    Gives a window of the root bus below 4 GB, on a machine the HAL has no
    table entry for.

Return Value:

    FALSE if there is no window of that number.

--*/

{
    if ((HalpPciMachine != &HalpPciGeneric) || (Index >= HalpPciWindowCount)) {
        return FALSE;
    }

    *Base = (ULONG)HalpPciWindows[Index][0];
    *Length = (ULONG)(HalpPciWindows[Index][1] - HalpPciWindows[Index][0]);
    return TRUE;
}


static
VOID
HalpPciCloseIo (
    VOID
    )

/*++

Routine Description:

    Closes the I/O window of every bridge, on a machine that has no I/O
    space: the base above the limit, as a bridge without I/O behind it has
    it. The firmware of a VMware machine leaves the bridges that have
    devices behind them with windows (B000, D000, E000, F000) although
    there is no I/O space for them to be in; the PCI driver took each for
    what the bridge needs, the root bus had none to give, the bridges did
    not start and the disk controller behind one was not found (0x7B;
    Fusion, 2026-12-23).

--*/

{
    PCI_COMMON_CONFIG Config;
    ULONG Bus;
    ULONG Device;
    ULONG Function;
    ULONG Zero = 0;
    USHORT Closed = 0x00F0;
    CHAR Text[100];

    for (Bus = HalpPciFirstBus; Bus <= HalpPciLastBus; Bus += 1) {
        for (Device = 0; Device < PCI_MAX_DEVICES; Device += 1) {
            for (Function = 0; Function < PCI_MAX_FUNCTION; Function += 1) {
                if ((HalpPciReadConfig(Bus, Device, Function, &Config, 0, PCI_COMMON_HDR_LENGTH) == 0) ||
                    (Config.VendorID == PCI_INVALID_VENDORID)) {

                    if (Function == 0) {
                        break;
                    }

                    continue;
                }

                if ((Config.Command & PCI_ENABLE_IO_SPACE) != 0) {
                    USHORT Command = Config.Command & ~PCI_ENABLE_IO_SPACE;

                    HalpPciWriteConfig(Bus, Device, Function, &Command, FIELD_OFFSET(PCI_COMMON_CONFIG, Command),
                                       sizeof(Command));
                }

                if (((Config.HeaderType & ~PCI_MULTIFUNCTION) == PCI_BRIDGE_TYPE) &&
                    ((Config.u.type1.IOBase & 0xF0) <= (Config.u.type1.IOLimit & 0xF0))) {

                    HalpPciWriteConfig(Bus, Device, Function, &Closed, 0x1C, sizeof(Closed));
                    HalpPciWriteConfig(Bus, Device, Function, &Zero, 0x30, sizeof(Zero));
                    sprintf(Text, "HAL: PCI %lu.%lu.%lu: I/O window %02X-%02X closed\n", Bus, Device, Function,
                            Config.u.type1.IOBase, Config.u.type1.IOLimit);
                    HalpSerialOutput(Text);
                }

                if ((Function == 0) && ((Config.HeaderType & PCI_MULTIFUNCTION) == 0)) {
                    break;
                }
            }
        }
    }
}


static
VOID
HalpPciScanWindows (
    IN ULONG Bus,
    IN ULONG Depth
    )

/*++

Routine Description:

    Notes the memory the firmware gave the functions of a bus and of the
    buses below it: each memory base register (its length found as the PCI
    driver finds it, by writing ones) and the memory windows of a bridge.

Arguments:

    Bus - Supplies the number of the bus.

    Depth - Supplies the number of bridges between the root and the bus.

--*/

{
    PCI_COMMON_CONFIG Config;
    ULONG Device;
    ULONG Function;
    ULONG Index;
    ULONG Count;
    ULONG Offset;
    ULONG Low;
    ULONG High;
    ULONG Ones;
    ULONG Mask;
    ULONG64 Base;
    ULONG64 Limit;
    BOOLEAN Wide;
    USHORT Command;

    for (Device = 0; Device < PCI_MAX_DEVICES; Device += 1) {
        for (Function = 0; Function < PCI_MAX_FUNCTION; Function += 1) {
            if ((HalpPciReadConfig(Bus, Device, Function, &Config, 0, PCI_COMMON_HDR_LENGTH) == 0) ||
                (Config.VendorID == PCI_INVALID_VENDORID)) {

                if (Function == 0) {
                    break;
                }

                continue;
            }

            Count = ((Config.HeaderType & ~PCI_MULTIFUNCTION) == PCI_BRIDGE_TYPE) ? 2 :
                    ((Config.HeaderType & ~PCI_MULTIFUNCTION) == PCI_DEVICE_TYPE) ? 6 : 0;

            for (Index = 0; Index < Count; Index += 1) {
                Offset = FIELD_OFFSET(PCI_COMMON_CONFIG, u.type0.BaseAddresses) + Index * sizeof(ULONG);
                Low = Config.u.type0.BaseAddresses[Index];
                if ((Low & PCI_ADDRESS_IO_SPACE) != 0) {
                    continue;
                }

                Wide = (BOOLEAN)((Low & PCI_ADDRESS_MEMORY_TYPE_MASK) == PCI_TYPE_64BIT);
                High = (Wide && (Index + 1 < Count)) ? Config.u.type0.BaseAddresses[Index + 1] : 0;
                Base = ((ULONG64)High << 32) | (Low & ~0xFUL);
                if (Base != 0) {

                    //
                    // The size is read with the device's memory decoding
                    // off: with ones in the register and decoding on, the
                    // device answers at the top of the address space for a
                    // moment, over whatever is there.
                    //

                    Command = Config.Command & ~PCI_ENABLE_MEMORY_SPACE;
                    if (Command != Config.Command) {
                        HalpPciWriteConfig(Bus, Device, Function, &Command,
                                           FIELD_OFFSET(PCI_COMMON_CONFIG, Command), sizeof(USHORT));
                    }

                    Ones = 0xFFFFFFFF;
                    HalpPciWriteConfig(Bus, Device, Function, &Ones, Offset, sizeof(ULONG));
                    HalpPciReadConfig(Bus, Device, Function, &Mask, Offset, sizeof(ULONG));
                    HalpPciWriteConfig(Bus, Device, Function, &Low, Offset, sizeof(ULONG));
                    if (Command != Config.Command) {
                        HalpPciWriteConfig(Bus, Device, Function, &Config.Command,
                                           FIELD_OFFSET(PCI_COMMON_CONFIG, Command), sizeof(USHORT));
                    }

                    Mask &= ~0xFUL;
                    if (Mask != 0) {
                        HalpPciNoteMemory(Base, (ULONG64)(~Mask + 1));
                    }
                }

                if (Wide) {
                    Index += 1;
                }
            }

            if ((Config.HeaderType & ~PCI_MULTIFUNCTION) == PCI_BRIDGE_TYPE) {
                Base = (ULONG64)(Config.u.type1.MemoryBase & 0xFFF0) << 16;
                Limit = ((ULONG64)(Config.u.type1.MemoryLimit & 0xFFF0) << 16) | 0xFFFFF;
                if ((Base != 0) && (Limit > Base)) {
                    HalpPciNoteMemory(Base, Limit - Base + 1);
                }

                Base = ((ULONG64)Config.u.type1.PrefetchBaseUpper32 << 32) |
                       ((ULONG64)(Config.u.type1.PrefetchBase & 0xFFF0) << 16);

                Limit = ((ULONG64)Config.u.type1.PrefetchLimitUpper32 << 32) |
                        ((ULONG64)(Config.u.type1.PrefetchLimit & 0xFFF0) << 16) | 0xFFFFF;

                if ((Base != 0) && (Limit > Base)) {
                    HalpPciNoteMemory(Base, Limit - Base + 1);
                }

                if ((Config.u.type1.SecondaryBus > Bus) && (Config.u.type1.SecondaryBus <= HalpPciLastBus) &&
                    (Depth < 8)) {

                    HalpPciScanWindows(Config.u.type1.SecondaryBus, Depth + 1);
                }
            }

            if ((Function == 0) && ((Config.HeaderType & PCI_MULTIFUNCTION) == 0)) {
                break;
            }
        }
    }
}

//
// The byte code of ACPI, as far as HalpPciReadRouting reads it: a package
// length, an integer, a name.
//

static
ULONG
HalpAmlLength (
    IN PUCHAR Code,
    IN ULONG Remaining,
    OUT PULONG Value
    )

/*++

Return Value:

    The number of bytes of the package length at Code, zero if it does not
    fit; Value receives the length, which counts those bytes.

--*/

{
    ULONG Bytes;
    ULONG Index;

    if (Remaining == 0) {
        return 0;
    }

    Bytes = Code[0] >> 6;
    if (Remaining < Bytes + 1) {
        return 0;
    }

    if (Bytes == 0) {
        *Value = Code[0] & 0x3F;
        return 1;
    }

    *Value = Code[0] & 0x0F;
    for (Index = 0; Index < Bytes; Index += 1) {
        *Value |= (ULONG)Code[1 + Index] << (4 + 8 * Index);
    }

    return Bytes + 1;
}

static
ULONG
HalpAmlInteger (
    IN PUCHAR Code,
    IN ULONG Remaining,
    OUT PULONG Value
    )

/*++

Return Value:

    The number of bytes of the integer at Code, zero if there is none.

--*/

{
    if (Remaining == 0) {
        return 0;
    }

    switch (Code[0]) {
    case 0x00:
    case 0x01:
        *Value = Code[0];
        return 1;

    case 0xFF:
        *Value = 0xFFFFFFFF;
        return 1;

    case 0x0A:
        if (Remaining < 2) {
            return 0;
        }

        *Value = Code[1];
        return 2;

    case 0x0B:
        if (Remaining < 3) {
            return 0;
        }

        *Value = *(USHORT UNALIGNED *)(Code + 1);
        return 3;

    case 0x0C:
        if (Remaining < 5) {
            return 0;
        }

        *Value = *(ULONG UNALIGNED *)(Code + 1);
        return 5;

    case 0x0E:
        if (Remaining < 9) {
            return 0;
        }

        *Value = *(ULONG UNALIGNED *)(Code + 1);
        return 9;
    }

    return 0;
}

static
ULONG
HalpAmlName (
    IN PUCHAR Code,
    IN ULONG Remaining,
    OUT PUCHAR *Last
    )

/*++

Return Value:

    The number of bytes of the name at Code, zero if there is none; Last
    receives its last segment (four characters).

--*/

{
    ULONG Offset = 0;
    ULONG Segments;

    while ((Offset < Remaining) && ((Code[Offset] == '\\') || (Code[Offset] == '^'))) {
        Offset += 1;
    }

    if (Offset >= Remaining) {
        return 0;
    }

    if (Code[Offset] == 0x2E) {
        Segments = 2;
        Offset += 1;

    } else if (Code[Offset] == 0x2F) {
        if (Offset + 1 >= Remaining) {
            return 0;
        }

        Segments = Code[Offset + 1];
        Offset += 2;

    } else {
        Segments = 1;
    }

    if ((Segments == 0) || (Offset + Segments * 4 > Remaining)) {
        return 0;
    }

    *Last = Code + Offset + (Segments - 1) * 4;
    if (!((((*Last)[0] >= 'A') && ((*Last)[0] <= 'Z')) || ((*Last)[0] == '_'))) {
        return 0;
    }

    return Offset + Segments * 4;
}

static
ULONG
HalpAmlLinkInterrupt (
    IN PUCHAR Dsdt,
    IN ULONG Length,
    IN PUCHAR Segment
    )

/*++

Routine Description:

    Finds the interrupt of an interrupt link device: the device of that
    name, and in it the first extended interrupt descriptor after the name
    of its current or its possible resources.

Return Value:

    The interrupt, or zero.

--*/

{
    ULONG Offset;
    ULONG Bytes;
    ULONG Package;
    ULONG Named;
    ULONG End;
    ULONG Scan;
    PUCHAR Last;

    for (Offset = 36; Offset + 8 < Length; Offset += 1) {
        if ((Dsdt[Offset] != 0x5B) || (Dsdt[Offset + 1] != 0x82)) {
            continue;
        }

        Bytes = HalpAmlLength(Dsdt + Offset + 2, Length - Offset - 2, &Package);
        if ((Bytes == 0) || (Package < Bytes + 4) || (Offset + 2 + Package > Length)) {
            continue;
        }

        Named = HalpAmlName(Dsdt + Offset + 2 + Bytes, Package - Bytes, &Last);
        if ((Named == 0) || (RtlCompareMemory(Last, Segment, 4) != 4)) {
            continue;
        }

        End = Offset + 2 + Package;
        for (Scan = Offset + 2 + Bytes + Named; Scan + 12 < End; Scan += 1) {
            if ((RtlCompareMemory(Dsdt + Scan, "_CRS", 4) != 4) && (RtlCompareMemory(Dsdt + Scan, "_PRS", 4) != 4)) {
                continue;
            }

            for (Scan += 4; Scan + 9 <= End; Scan += 1) {
                if ((Dsdt[Scan] == 0x89) && (*(USHORT UNALIGNED *)(Dsdt + Scan + 1) >= 6) && (Dsdt[Scan + 4] >= 1) &&
                    (*(ULONG UNALIGNED *)(Dsdt + Scan + 5) != 0) && (*(ULONG UNALIGNED *)(Dsdt + Scan + 5) < 1020)) {

                    return *(ULONG UNALIGNED *)(Dsdt + Scan + 5);
                }
            }
        }
    }

    return 0;
}

static
ULONG
HalpAmlRouting (
    IN PUCHAR Dsdt,
    IN ULONG Length,
    IN ULONG Offset,
    OUT UCHAR Route[PCI_MAX_DEVICES][4]
    )

/*++

Routine Description:

    Reads a routing table at Offset, if one is there: a package of packages
    of four (the address of a device, a pin, an interrupt link device or
    zero, an interrupt).

Return Value:

    The number of entries whose interrupt was found.

--*/

{
    ULONG Bytes;
    ULONG Package;
    ULONG End;
    ULONG Entries;
    ULONG Entry;
    ULONG Inner;
    ULONG InnerEnd;
    ULONG Address;
    ULONG Pin;
    ULONG Source;
    ULONG Interrupt;
    ULONG Taken;
    ULONG Found = 0;
    PUCHAR Last;

    BOOLEAN Variable;

    //
    // A package, or one whose number of elements is an integer (more than
    // 255 of them, or as the compiler of the table wrote it).
    //

    if ((Offset + 3 >= Length) || ((Dsdt[Offset] != 0x12) && (Dsdt[Offset] != 0x13))) {
        return 0;
    }

    Variable = (BOOLEAN)(Dsdt[Offset] == 0x13);

    Bytes = HalpAmlLength(Dsdt + Offset + 1, Length - Offset - 1, &Package);
    if ((Bytes == 0) || (Offset + 1 + Package > Length) || (Package < Bytes + 1)) {
        return 0;
    }

    End = Offset + 1 + Package;
    Offset += 1 + Bytes;
    if (Variable) {
        Taken = HalpAmlInteger(Dsdt + Offset, End - Offset, &Entries);
        if (Taken == 0) {
            return 0;
        }

        Offset += Taken;

    } else {
        Entries = Dsdt[Offset];
        Offset += 1;
    }

    for (Entry = 0; (Entry < Entries) && (Offset + 3 < End); Entry += 1) {
        if (Dsdt[Offset] != 0x12) {
            break;
        }

        Bytes = HalpAmlLength(Dsdt + Offset + 1, End - Offset - 1, &Inner);
        if ((Bytes == 0) ||
            (Inner < Bytes + 1) ||              // (a length that does not hold its own header and count)
            (Offset + 1 + Inner > End) ||
            (Dsdt[Offset + 1 + Bytes] != 4)) {
            break;
        }

        InnerEnd = Offset + 1 + Inner;
        Offset += 1 + Bytes + 1;
        Taken = HalpAmlInteger(Dsdt + Offset, InnerEnd - Offset, &Address);
        if (Taken == 0) {
            break;
        }

        Offset += Taken;
        Taken = HalpAmlInteger(Dsdt + Offset, InnerEnd - Offset, &Pin);
        if (Taken == 0) {
            break;
        }

        Offset += Taken;
        Interrupt = 0;
        Taken = HalpAmlInteger(Dsdt + Offset, InnerEnd - Offset, &Source);
        if (Taken != 0) {

            //
            // No link device: the interrupt itself follows.
            //

            Offset += Taken;
            if (HalpAmlInteger(Dsdt + Offset, InnerEnd - Offset, &Interrupt) == 0) {
                break;
            }

        } else {
            Taken = HalpAmlName(Dsdt + Offset, InnerEnd - Offset, &Last);
            if (Taken == 0) {
                break;
            }

            Interrupt = HalpAmlLinkInterrupt(Dsdt, Length, Last);
        }

        if ((Pin < 4) && ((Address >> 16) < PCI_MAX_DEVICES) && (Interrupt != 0) && (Interrupt < 255)) {
            Route[Address >> 16][Pin] = (UCHAR)Interrupt;
            Found += 1;
        }

        Offset = InnerEnd;
    }

    return Found;
}

static
VOID
HalpPciReadRouting (
    VOID
    )

/*++

Routine Description:

    Reads the routing of the interrupt pins of the root bus out of the
    DSDT, without running its byte code: the routing table (_PRT) that
    says the most, where it is a package written out (as a name, or as what
    a method returns), with the interrupts in it or by link devices whose
    resources are written out. A table that is computed is not read: the
    pins of the bus have no interrupt then, and the drivers that can do
    without run without.

--*/

{
    UCHAR Route[PCI_MAX_DEVICES][4];
    PUCHAR Header;
    PUCHAR Dsdt;
    ULONG Length;
    ULONG Offset;
    ULONG Scan;
    ULONG Found;
    ULONG Best = 0;

    if (HalpDsdtPhysical.QuadPart == 0) {
        return;
    }

    Header = MmMapIoSpace(HalpDsdtPhysical, PAGE_SIZE, MmCached);
    if (Header == NULL) {
        return;
    }

    Length = *(ULONG UNALIGNED *)(Header + 4);
    if ((RtlCompareMemory(Header, "DSDT", 4) != 4) || (Length < 40) || (Length > 0x400000)) {
        MmUnmapIoSpace(Header, PAGE_SIZE);
        return;
    }

    MmUnmapIoSpace(Header, PAGE_SIZE);
    Dsdt = MmMapIoSpace(HalpDsdtPhysical, Length, MmCached);
    if (Dsdt == NULL) {
        return;
    }

    for (Offset = 36; Offset + 8 < Length; Offset += 1) {
        if (RtlCompareMemory(Dsdt + Offset, "_PRT", 4) != 4) {
            continue;
        }

        //
        // The package follows the name, or a return in a method of the
        // name.
        //

        for (Scan = Offset + 4; (Scan < Offset + 12) && (Scan < Length); Scan += 1) {
            if ((Dsdt[Scan] != 0x12) && (Dsdt[Scan] != 0x13)) {
                continue;
            }

            RtlZeroMemory(Route, sizeof(Route));
            Found = HalpAmlRouting(Dsdt, Length, Scan, Route);
            if (Found > Best) {
                Best = Found;
                RtlCopyMemory(HalpPciRoute, Route, sizeof(Route));
            }

            break;
        }
    }

    //
    // The windows of the root bus, where its resources are written out in
    // the table: address space descriptors of 32 or 64 bits. The first of
    // I/O space is the bus's I/O space, in memory at its translation; one
    // of memory that holds what the firmware gave the devices, below 4 GB
    // or above, is that window of the bus (others describe other things:
    // the configuration space).
    //

    for (Offset = 36; Offset + 46 <= Length; Offset += 1) {
        ULONG64 Minimum;
        ULONG64 Maximum;
        ULONG64 Translation;
        ULONG64 Range;

        if ((Dsdt[Offset] == 0x87) && (*(USHORT UNALIGNED *)(Dsdt + Offset + 1) == 0x17)) {
            Minimum = *(ULONG UNALIGNED *)(Dsdt + Offset + 10);
            Maximum = *(ULONG UNALIGNED *)(Dsdt + Offset + 14);
            Translation = *(ULONG UNALIGNED *)(Dsdt + Offset + 18);
            Range = *(ULONG UNALIGNED *)(Dsdt + Offset + 22);

        } else if ((Dsdt[Offset] == 0x8A) && (*(USHORT UNALIGNED *)(Dsdt + Offset + 1) == 0x2B)) {
            Minimum = *(ULONG64 UNALIGNED *)(Dsdt + Offset + 14);
            Maximum = *(ULONG64 UNALIGNED *)(Dsdt + Offset + 22);
            Translation = *(ULONG64 UNALIGNED *)(Dsdt + Offset + 30);
            Range = *(ULONG64 UNALIGNED *)(Dsdt + Offset + 38);

        } else {
            continue;
        }

        if ((Maximum < Minimum) || (Range == 0) || (Range != Maximum - Minimum + 1)) {
            continue;
        }

        if (Dsdt[Offset + 3] == 1) {
            if ((HalpPciGeneric.IoLength == 0) && (Minimum == 0) && (Translation != 0)) {
                HalpPciGeneric.IoPhysical = Translation;
                HalpPciGeneric.IoLength = (Range > 0x10000) ? 0x10000 : (ULONG)Range;
            }

        } else if ((Dsdt[Offset + 3] == 0) && (Translation == 0)) {
            if ((HalpPciLow[1] != 0) && (Maximum < 0x100000000UI64) && (Minimum <= HalpPciLow[0]) &&
                (Maximum >= HalpPciLow[1] - 1)) {

                HalpPciGeneric.MemoryBase = (ULONG)Minimum;
                HalpPciGeneric.MemoryLimit = (ULONG)Maximum;
                HalpPciWindowOfFirmware = TRUE;

            } else if ((HalpPciHigh[1] != 0) && (Minimum >= 0x100000000UI64) && (Minimum <= HalpPciHigh[0]) &&
                       (Maximum >= HalpPciHigh[1] - 1)) {

                HalpPciHigh[0] = Minimum;
                HalpPciHigh[1] = Maximum + 1;
            }
        }
    }

    //
    // No routing read: the table goes to the serial port, in hexadecimal,
    // for whoever teaches this routine the way it is written.
    //

    if (Best == 0) {
        static const CHAR Digits[] = "0123456789ABCDEF";
        CHAR Line[80];
        ULONG Column;

        HalpSerialOutput("HAL: no PCI interrupt routing read; the DSDT:\n");
        for (Offset = 0; Offset < Length; Offset += 32) {
            for (Column = 0; (Column < 32) && (Offset + Column < Length); Column += 1) {
                Line[Column * 2] = Digits[Dsdt[Offset + Column] >> 4];
                Line[Column * 2 + 1] = Digits[Dsdt[Offset + Column] & 15];
            }

            Line[Column * 2] = '\n';
            Line[Column * 2 + 1] = 0;
            HalpSerialOutput(Line);
        }

        HalpSerialOutput("HAL: end of the DSDT\n");
    }

    MmUnmapIoSpace(Dsdt, Length);
    HalpPciGeneric.InterruptBase = Best;
}

VOID
HalpInitializePci (
    VOID
    )

/*++

Routine Description:

    Maps the configuration space of the PCI buses, if the firmware
    describes one and the machine is one whose root bus the HAL knows, and
    writes the interrupt lines. Phase 1 of system initialization.

--*/

{

    PHYSICAL_ADDRESS Physical;
    ULONG Index;
    ULONG Buses;
    ULONG Needed;
    PCONFIGURATION_COMPONENT_DATA Adapter;

    if (HalpRaspberryPi) {

        //
        // The root complex of the board, if the firmware brought up its
        // link: an adapter "PCI" of the configuration tree says so (the
        // adapters are siblings under the root).
        //

        if ((HalpLoaderBlock == NULL) || (HalpLoaderBlock->ConfigurationRoot == NULL)) {
            return;
        }

        for (Adapter = HalpLoaderBlock->ConfigurationRoot->Child; Adapter != NULL; Adapter = Adapter->Sibling) {
            if ((Adapter->ComponentEntry.Class == AdapterClass) &&
                (Adapter->ComponentEntry.Type == MultiFunctionAdapter) &&
                (Adapter->ComponentEntry.Identifier != NULL) &&
                (strcmp(Adapter->ComponentEntry.Identifier, "PCI") == 0)) {
                break;
            }
        }

        if (Adapter == NULL) {
            return;
        }

        Physical.QuadPart = HalpPciBcmPhysical();
        HalpPciBcm2711 = MmMapIoSpace(Physical, BCM2711_PCIE_LENGTH, MmNonCached);
        if (HalpPciBcm2711 == NULL) {
            return;
        }

        KeInitializeSpinLock(&HalpPciConfigLock);
        HalpPciFirstBus = 0;
        HalpPciLastBus = BCM2711_PCIE_LINK_BUS;
        HalpPciPresent = TRUE;

        //
        // On a Raspberry Pi 5 the bus is a bus of Windows: its root is
        // reported to Plug and Play with the window as its memory
        // (HalpPciRootResources), the PCI driver finds what is on the
        // connector, and a drive there gets the NVMe driver by its class.
        // (On a Pi 4 the one device of the bus, the USB 3 host, is the USB
        // driver's own, found through the bus data alone: no root there.)
        // The interrupt line of the device is the firmware's.
        //

        if (HalpBcm2712) {
            ULONG Buses;

            HalpPciMachine = &HalpPciPi5;

            //
            // (and the buses behind a switch on the connector, which the
            // firmware numbered: the last is the root bridge's subordinate
            // bus)
            //

            Buses = READ_REGISTER_ULONG((PULONG)(HalpPciBcm2711 + 0x18));
            if (((Buses >> 16) & 0xFF) > BCM2711_PCIE_LINK_BUS && ((Buses >> 16) & 0xFF) < 32) {
                HalpPciLastBus = (Buses >> 16) & 0xFF;
            }
        }

        return;
    }

    if (HalpPciEcamPhysical.QuadPart == 0) {
        return;
    }

    for (Index = 0; Index < sizeof(HalpPciMachines) / sizeof(HalpPciMachines[0]); Index += 1) {
        if (RtlCompareMemory(HalpPciMachines[Index].OemId, HalpOemId, 6) == 6) {
            HalpPciMachine = &HalpPciMachines[Index];
            break;
        }
    }

    if (HalpPciMachine == NULL) {
        RtlCopyMemory(HalpPciGeneric.OemId, HalpOemId, 6);
        HalpPciMachine = &HalpPciGeneric;
    }

    KeInitializeSpinLock(&HalpPciConfigLock);
    HalpPciFirstBus = HalpPciEcamFirstBus;
    HalpPciLastBus = HalpPciEcamLastBus;
    Buses = HalpPciLastBus - HalpPciFirstBus + 1;
    if (Buses > HAL_PCI_MAPPED_BUSES) {
        Buses = HAL_PCI_MAPPED_BUSES;
        HalpPciLastBus = HalpPciFirstBus + Buses - 1;
    }

    //
    // The configuration space of the buses that are there, a megabyte
    // each: the first, and those the bridges found so far lead to (their
    // subordinate bus numbers, as the firmware set them). A fixed 16 buses
    // were mapped before, and a VMware machine has its disk controller on
    // bus 18, behind the third of its four root ports: Windows did not
    // see its disk (Fusion, 2026-12-23).
    //

    Needed = 1;
    for (Index = 0; Index < Buses && Index < Needed; Index += 1) {
        PUCHAR Space;
        ULONG Slot;

        Physical.QuadPart = HalpPciEcamPhysical.QuadPart + (ULONG64)Index * HAL_PCI_BUS_SIZE;
        Space = MmMapIoSpace(Physical, HAL_PCI_BUS_SIZE, MmNonCached);
        HalpPciConfiguration[Index] = Space;
        if (Space == NULL) {
            break;
        }

        for (Slot = 0; Slot < PCI_MAX_DEVICES * PCI_MAX_FUNCTION; Slot += 1) {
            PUCHAR Function = Space + (Slot << 12);

            if ((READ_REGISTER_USHORT((PUSHORT)Function) != PCI_INVALID_VENDORID) &&
                ((READ_REGISTER_UCHAR(Function + 0x0E) & ~PCI_MULTIFUNCTION) != PCI_DEVICE_TYPE)) {

                ULONG Subordinate = READ_REGISTER_UCHAR(Function + 0x1A);

                if ((Subordinate >= HalpPciFirstBus) && (Subordinate - HalpPciFirstBus + 1 > Needed)) {
                    Needed = Subordinate - HalpPciFirstBus + 1;
                }
            }
        }
    }

    HalpPciLastBus = HalpPciFirstBus + Index - 1;

    if (HalpPciConfiguration[0] == NULL) {
        return;
    }

    HalpPciPresent = TRUE;
    HalpPciKeepDisplay();
    if (HalpPciMachine == &HalpPciGeneric) {
        HalpPciScanWindows(HalpPciFirstBus, 0);
        if (HalpPciLow[1] != 0) {
            HalpPciGeneric.MemoryBase = (ULONG)(HalpPciLow[0] & ~0xFFFFFUI64);
            HalpPciGeneric.MemoryLimit = (ULONG)(((HalpPciLow[1] + 0xFFFFF) & ~0xFFFFFUI64) - 1);
        }

        if (HalpPciHigh[1] != 0) {
            HalpPciHigh[0] &= ~0xFFFFFUI64;
            HalpPciHigh[1] = (HalpPciHigh[1] + 0xFFFFF) & ~0xFFFFFUI64;
        }

        HalpPciReadRouting();
        if (HalpVmwareTrace && !HalpVmware) {
            HalpPciWindowOfFirmware = FALSE;
            HalpPciGeneric.IoLength = 0;
        }

        HalpPciMakeWindows();
        if (HalpPciGeneric.IoLength == 0) {
            HalpPciCloseIo();
        }

        for (Index = 0; Index < HalpPciWindowCount; Index += 1) {
            CHAR Line[80];

            sprintf(Line, "HAL: PCI window %I64X-%I64X\n", HalpPciWindows[Index][0], HalpPciWindows[Index][1] - 1);
            HalpSerialOutput(Line);
        }

        //
        // On the serial port, for a machine that is new: what was found.
        //

        {
            CHAR Text[160];
            ULONG Device;


        //
        // (QEMU's virt machine under the name of a VMware one stands in
        // for it where the HAL's lines are tried: it is taken to have no
        // I/O space either, so that this path runs somewhere but in
        // Fusion.)
        //

        if (HalpVmwareTrace && !HalpVmware) {
            HalpPciGeneric.IoLength = 0;
        }
            sprintf(Text, "HAL: PCI of \"%.6s\": memory %08X-%08X, above 4 GB %I64X-%I64X, I/O %u at %I64X, %u pins\n",
                    HalpOemId, HalpPciGeneric.MemoryBase, HalpPciGeneric.MemoryLimit, HalpPciHigh[0], HalpPciHigh[1],
                    HalpPciGeneric.IoLength, HalpPciGeneric.IoPhysical, HalpPciGeneric.InterruptBase);

            HalpSerialOutput(Text);
            for (Device = 0; Device < PCI_MAX_DEVICES; Device += 1) {
                if ((HalpPciRoute[Device][0] | HalpPciRoute[Device][1] | HalpPciRoute[Device][2] |
                     HalpPciRoute[Device][3]) != 0) {

                    sprintf(Text, "HAL: PCI device %u pins: %u %u %u %u\n", Device, HalpPciRoute[Device][0],
                            HalpPciRoute[Device][1], HalpPciRoute[Device][2], HalpPciRoute[Device][3]);

                    HalpSerialOutput(Text);
                    if (Device >= 3) {
                        break;
                    }
                }
            }
        }
    }

    HalpPciRouteBus(HalpPciFirstBus, 0, NULL);
}

static
VOID
HalpVmwareDisplay (
    IN PPCI_COMMON_CONFIG Config
    )

/*++

Routine Description:

    Has the SVGA device of a VMware machine for ARM (15AD:0406, its
    registers in memory at the first base address, 32 bits each by their
    number) show what is written to its frame buffer. The firmware's
    driver sends the device a command for every part of the screen it
    changes; this system writes to the frame buffer and nothing else, and
    the screen went black at the hand-over (Fusion, 2026-12-23). With the
    register "traces" set the device follows the writes to the frame
    buffer by itself.

    The registers are believed where the width and the height they give
    are those of the frame buffer the firmware handed over.

--*/

{
    PHYSICAL_ADDRESS Physical;
    volatile ULONG *Registers;
    ULONG Low = Config->u.type0.BaseAddresses[0];
    CHAR Text[200];

    if (((Low & PCI_ADDRESS_IO_SPACE) != 0) || ((Low & ~0xFUL) == 0) || (HalpLoaderBlock == NULL)) {
        HalpSerialOutput("HAL: the SVGA device has no registers in memory\n");
        return;
    }

    Physical.QuadPart = Low & ~0xFUL;
    if ((Low & PCI_ADDRESS_MEMORY_TYPE_MASK) == PCI_TYPE_64BIT) {
        Physical.QuadPart |= (ULONG64)Config->u.type0.BaseAddresses[1] << 32;
    }

    Registers = (volatile ULONG *)HalpMapEarly(Physical, PAGE_SIZE, TRUE);
    if (Registers == NULL) {
        return;
    }

    sprintf(Text, "HAL: SVGA registers at %I64X: id %08lX enable %lX, %lux%lu, %lu bits, line %lu, config done %lX, traces %lX\n",
            Physical.QuadPart, Registers[0], Registers[1], Registers[2], Registers[3], Registers[7], Registers[12],
            Registers[20], Registers[45]);
    HalpSerialOutput(Text);
    if ((Registers[2] == HalpLoaderBlock->u.Arm64.FrameBufferWidth) &&
        (Registers[3] == HalpLoaderBlock->u.Arm64.FrameBufferHeight)) {

        Registers[1] = 1;
        Registers[45] = 1;
        sprintf(Text, "HAL: SVGA: traces set: enable %lX, traces %lX\n", Registers[1], Registers[45]);
        HalpSerialOutput(Text);

    } else {
        HalpSerialOutput("HAL: SVGA: the registers do not give the size of the frame buffer: left alone\n");
    }
}


static
VOID
HalpPciKeepDisplay (
    VOID
    )

/*++

Routine Description:

    Turns the memory of the PCI function on that holds the frame buffer
    the firmware handed over, if it is off, and says on the serial port
    which function that is. A firmware may leave a device with its
    decoding off when it hands the machine over (QEMU's leaves the xHCI its
    own driver ran so: command 0000). Whether one does that to its display
    is not known: no display of QEMU's virt machine has a frame buffer in
    a PCI range with this firmware, so this has run nowhere; it is here
    for VMware Fusion, whose frame buffer is its SVGA device's.

--*/

{
    PCI_COMMON_CONFIG Config;
    ULONG64 Frame;
    ULONG64 Base;
    ULONG Bus;
    ULONG Device;
    ULONG Function;
    ULONG Index;
    ULONG Low;
    USHORT Command;
    CHAR Text[200];
    BOOLEAN Found = FALSE;

    if ((HalpLoaderBlock == NULL) || (HalpLoaderBlock->u.Arm64.FrameBufferBase == 0)) {
        return;
    }

    Frame = HalpLoaderBlock->u.Arm64.FrameBufferBase;
    for (Bus = HalpPciFirstBus; Bus <= HalpPciLastBus; Bus += 1) {
        for (Device = 0; Device < PCI_MAX_DEVICES; Device += 1) {
            for (Function = 0; Function < PCI_MAX_FUNCTION; Function += 1) {
                if ((HalpPciReadConfig(Bus, Device, Function, &Config, 0, PCI_COMMON_HDR_LENGTH) == 0) ||
                    (Config.VendorID == PCI_INVALID_VENDORID)) {

                    if (Function == 0) {
                        break;
                    }

                    continue;
                }

                //
                // (In the log of a VMware machine: every function there is,
                // and behind which bridge.)
                //

                if (HalpVmware) {
                    BOOLEAN Bridge = (BOOLEAN)((Config.HeaderType & ~PCI_MULTIFUNCTION) != PCI_DEVICE_TYPE);

                    sprintf(Text, "HAL: PCI %u.%u.%u %04X:%04X class %02X.%02X.%02X command %04X%s, buses %u-%u, pin %u line %u\n",
                            Bus, Device, Function, Config.VendorID, Config.DeviceID, Config.BaseClass,
                            Config.SubClass, Config.ProgIf, Config.Command, Bridge ? " bridge" : "",
                            Bridge ? Config.u.type1.SecondaryBus : 0, Bridge ? Config.u.type1.SubordinateBus : 0,
                            Config.u.type0.InterruptPin, Config.u.type0.InterruptLine);
                    HalpSerialOutput(Text);

                    //
                    // (What the firmware gave it: the six base addresses of
                    // a device; of a bridge its two and the words of its
                    // windows, 18h to 33h.)
                    //

                    sprintf(Text, "HAL:     %08lX %08lX %08lX %08lX %08lX %08lX %08lX\n",
                            Config.u.type0.BaseAddresses[0], Config.u.type0.BaseAddresses[1],
                            Config.u.type0.BaseAddresses[2], Config.u.type0.BaseAddresses[3],
                            Config.u.type0.BaseAddresses[4], Config.u.type0.BaseAddresses[5],
                            Bridge ? *(ULONG UNALIGNED *)((PUCHAR)&Config + 0x28) : 0);
                    HalpSerialOutput(Text);
                    if (Bridge) {
                        sprintf(Text, "HAL:     prefetchable limit high %08lX, I/O high %08lX\n",
                                *(ULONG UNALIGNED *)((PUCHAR)&Config + 0x2C),
                                *(ULONG UNALIGNED *)((PUCHAR)&Config + 0x30));
                        HalpSerialOutput(Text);
                    }
                }

                if (!Found && ((Config.HeaderType & ~PCI_MULTIFUNCTION) == PCI_DEVICE_TYPE)) {
                    for (Index = 0; Index < 6; Index += 1) {
                        Low = Config.u.type0.BaseAddresses[Index];
                        if ((Low & PCI_ADDRESS_IO_SPACE) != 0) {
                            continue;
                        }

                        Base = Low & ~0xFUL;
                        if (((Low & PCI_ADDRESS_MEMORY_TYPE_MASK) == PCI_TYPE_64BIT) && (Index < 5)) {
                            Base |= (ULONG64)Config.u.type0.BaseAddresses[Index + 1] << 32;
                            Index += 1;
                        }

                        //
                        // (The length of the range is not asked for: a frame
                        // buffer is within 256 MB of the start of its range.)
                        //

                        if ((Base != 0) && (Frame >= Base) && (Frame < Base + 0x10000000)) {
                            Command = Config.Command;
                            if ((Command & PCI_ENABLE_MEMORY_SPACE) == 0) {
                                Command |= PCI_ENABLE_MEMORY_SPACE;
                                HalpPciWriteConfig(Bus, Device, Function, &Command,
                                                   FIELD_OFFSET(PCI_COMMON_CONFIG, Command), sizeof(USHORT));
                            }

                            sprintf(Text, "HAL: the frame buffer %I64X is PCI %u.%u.%u (%04X:%04X), command %04X -> %04X\n",
                                    Frame, Bus, Device, Function, Config.VendorID, Config.DeviceID, Config.Command,
                                    Command);

                            HalpSerialOutput(Text);
                            Found = TRUE;
                            if ((Config.VendorID == 0x15AD) && (Config.DeviceID == 0x0406)) {
                                HalpVmwareDisplay(&Config);
                            }

                            if (!HalpVmware) {
                                return;
                            }

                            break;
                        }
                    }
                }

                if ((Function == 0) && ((Config.HeaderType & PCI_MULTIFUNCTION) == 0)) {
                    break;
                }
            }
        }
    }
}

BOOLEAN
HalpPciHasXhci (
    VOID
    )

/*++

Routine Description:

    Says whether a function of the PCI buses is a USB 3 host controller
    (class 0C, subclass 03, interface 30).

--*/

{
    PCI_COMMON_CONFIG Config;
    ULONG Bus;
    ULONG Device;
    ULONG Function;

    if ((HalpPciPresent == FALSE) || (HalpPciConfiguration[0] == NULL)) {
        return FALSE;
    }

    for (Bus = HalpPciFirstBus; Bus <= HalpPciLastBus; Bus += 1) {
        for (Device = 0; Device < PCI_MAX_DEVICES; Device += 1) {
            for (Function = 0; Function < PCI_MAX_FUNCTION; Function += 1) {
                if ((HalpPciReadConfig(Bus, Device, Function, &Config, 0, PCI_COMMON_HDR_LENGTH) == 0) ||
                    (Config.VendorID == PCI_INVALID_VENDORID)) {

                    if (Function == 0) {
                        break;
                    }

                    continue;
                }

                if ((Config.BaseClass == 0x0C) && (Config.SubClass == 0x03) && (Config.ProgIf == 0x30)) {
                    return TRUE;
                }

                if ((Function == 0) && ((Config.HeaderType & PCI_MULTIFUNCTION) == 0)) {
                    break;
                }
            }
        }
    }

    return FALSE;
}

VOID
HalpPciHighWindow (
    OUT PULONG64 Base,
    OUT PULONG64 Length
    )

/*++

Routine Description:

    Returns the memory of the PCI root bus above 4 GB, if it has any
    (a machine that is not in the table, whose firmware put devices there).

--*/

{
    *Base = HalpPciHigh[0];
    *Length = (HalpPciHigh[1] > HalpPciHigh[0]) ? HalpPciHigh[1] - HalpPciHigh[0] : 0;
    if (*Length > 0xFFF00000UI64) {
        *Length = 0xFFF00000UI64;
    }
}


LONGLONG
HalpPciMemoryOffset (
    VOID
    )

/*++

Routine Description:

    Returns what is added to an address of memory on the PCI bus to make
    the address the processor reaches it by: 0 on a machine whose windows
    are at the same addresses on both sides, and the distance of the window
    on a Raspberry Pi, whose root complex has its window of the bus
    elsewhere in the processor's address space.

--*/

{

    if (HalpPciBcm2711 == NULL) {
        return 0;
    }

    return (LONGLONG)(HalpPciBcmWindowPhysical() - BCM2711_PCIE_WINDOW_BUS);
}

BOOLEAN
HalpPciRootResources (
    OUT PULONG IoLength,
    OUT PULONG MemoryBase,
    OUT PULONG MemoryLength
    )

/*++

Routine Description:

    Returns the windows of the PCI root bus: the length of its I/O space,
    which starts at port zero, and its memory.

Return Value:

    FALSE if there is no PCI bus.

--*/

{

    if ((HalpPciPresent == FALSE) || (HalpPciMachine == NULL)) {
        return FALSE;
    }

    *IoLength = HalpPciMachine->IoLength;
    *MemoryBase = HalpPciMachine->MemoryBase;
    *MemoryLength = (HalpPciMachine->MemoryLimit > HalpPciMachine->MemoryBase) ?
                        HalpPciMachine->MemoryLimit - HalpPciMachine->MemoryBase + 1 : 0;
    return TRUE;
}


NTSTATUS
HalpPciAssignSlotResources (
    IN ULONG BusNumber,
    IN ULONG SlotNumber,
    OUT PCM_RESOURCE_LIST *AllocatedResources
    )

/*++

Routine Description:

    HalAssignSlotResources for a function of a PCI bus: nothing is assigned,
    the firmware has done it; what the function has is reported, its
    interrupt (the interrupt ID in its interrupt line) and its first memory
    range, whose length is read from the base register. For a driver that
    finds its device by the bus data and not through Plug and Play: the
    port driver of the USB host, on a Raspberry Pi 4 (whose bus the PCI
    driver does not run) and for the xHCI of a virtual machine.

Return Value:

    STATUS_SUCCESS with a resource list from the paged pool, which the
    caller frees.

--*/

{

    PCI_SLOT_NUMBER Slot;
    PCI_COMMON_CONFIG Config;
    PCM_RESOURCE_LIST List;
    PCM_PARTIAL_RESOURCE_DESCRIPTOR Partial;
    ULONG Base;
    ULONG High;
    ULONG Mask;
    ULONG Ones = 0xFFFFFFFF;
    USHORT Command;
    USHORT Off;
    KIRQL Irql;
    KAFFINITY Affinity;

    *AllocatedResources = NULL;
    if (HalpPciPresent == FALSE) {
        return STATUS_NOT_SUPPORTED;
    }

    {
        CHAR Trace[80];

        sprintf(Trace, "HAL: PCI bus %u slot %X asked for by a driver\n", BusNumber, SlotNumber);
        HalpSerialOutput(Trace);
    }

    Slot.u.AsULONG = SlotNumber;
    if ((HalpPciReadConfig(BusNumber, Slot.u.bits.DeviceNumber, Slot.u.bits.FunctionNumber,
                           &Config, 0, PCI_COMMON_HDR_LENGTH) != PCI_COMMON_HDR_LENGTH) ||
        (Config.VendorID == PCI_INVALID_VENDORID) ||
        ((Config.HeaderType & 0x7F) != 0)) {
        return STATUS_NO_SUCH_DEVICE;
    }

    //
    // (A 64-bit range that starts at a multiple of 4 GB has a low half of
    // zero: QEMU's firmware puts the first such range at 0x80_0000_0000,
    // and an xHCI that got it was taken for one with no memory.)
    //

    Base = Config.u.type0.BaseAddresses[0];
    if (((Base & 1) != 0) ||
        (((Base & ~0xFUL) == 0) && (((Base & 6) != 4) || (Config.u.type0.BaseAddresses[1] == 0)))) {
        return STATUS_NO_SUCH_DEVICE;
    }

    //
    // (A 64-bit range has the high half of its address in the next
    // register.)
    //

    High = ((Base & 6) == 4) ? Config.u.type0.BaseAddresses[1] : 0;

    //
    // The length of the range: the bits of the register that can be
    // written, with the function's decoding off meanwhile.
    //

    Command = Config.Command;
    Off = (USHORT)(Command & ~(PCI_ENABLE_MEMORY_SPACE | PCI_ENABLE_IO_SPACE));
    HalpPciWriteConfig(BusNumber, Slot.u.bits.DeviceNumber, Slot.u.bits.FunctionNumber,
                       &Off, FIELD_OFFSET(PCI_COMMON_CONFIG, Command), sizeof(USHORT));
    HalpPciWriteConfig(BusNumber, Slot.u.bits.DeviceNumber, Slot.u.bits.FunctionNumber,
                       &Ones, FIELD_OFFSET(PCI_COMMON_CONFIG, u.type0.BaseAddresses[0]), sizeof(ULONG));
    HalpPciReadConfig(BusNumber, Slot.u.bits.DeviceNumber, Slot.u.bits.FunctionNumber,
                      &Mask, FIELD_OFFSET(PCI_COMMON_CONFIG, u.type0.BaseAddresses[0]), sizeof(ULONG));
    HalpPciWriteConfig(BusNumber, Slot.u.bits.DeviceNumber, Slot.u.bits.FunctionNumber,
                       &Base, FIELD_OFFSET(PCI_COMMON_CONFIG, u.type0.BaseAddresses[0]), sizeof(ULONG));
    HalpPciWriteConfig(BusNumber, Slot.u.bits.DeviceNumber, Slot.u.bits.FunctionNumber,
                       &Command, FIELD_OFFSET(PCI_COMMON_CONFIG, Command), sizeof(USHORT));
    Mask &= ~0xFUL;
    if (Mask == 0) {
        return STATUS_NO_SUCH_DEVICE;
    }

    List = ExAllocatePoolWithTag(PagedPool,
                                 sizeof(CM_RESOURCE_LIST) + sizeof(CM_PARTIAL_RESOURCE_DESCRIPTOR),
                                 'cPaH');
    if (List == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    RtlZeroMemory(List, sizeof(CM_RESOURCE_LIST) + sizeof(CM_PARTIAL_RESOURCE_DESCRIPTOR));
    List->Count = 1;
    List->List[0].InterfaceType = PCIBus;
    List->List[0].BusNumber = BusNumber;
    List->List[0].PartialResourceList.Version = 1;
    List->List[0].PartialResourceList.Revision = 1;
    List->List[0].PartialResourceList.Count = 2;
    Partial = List->List[0].PartialResourceList.PartialDescriptors;

    Partial->Type = CmResourceTypeMemory;
    Partial->ShareDisposition = CmResourceShareDeviceExclusive;
    Partial->Flags = CM_RESOURCE_MEMORY_READ_WRITE;
    Partial->u.Memory.Start.LowPart = Base & ~0xFUL;
    Partial->u.Memory.Start.HighPart = (LONG)High;
    Partial->u.Memory.Length = ~Mask + 1;
    Partial += 1;

    Partial->Type = CmResourceTypeInterrupt;
    Partial->ShareDisposition = CmResourceShareShared;
    Partial->Flags = CM_RESOURCE_INTERRUPT_LEVEL_SENSITIVE;
    Partial->u.Interrupt.Level = Config.u.type0.InterruptLine;
    Partial->u.Interrupt.Vector = Config.u.type0.InterruptLine;
    HalGetInterruptVector(PCIBus, BusNumber, Config.u.type0.InterruptLine, Config.u.type0.InterruptLine,
                          &Irql, &Affinity);
    Partial->u.Interrupt.Affinity = Affinity;

    *AllocatedResources = List;

    //
    // On the serial port: who took what (a driver that finds its device by
    // the bus data: the keyboard port driver and its xHCI).
    //

    {
        CHAR Text[120];

        sprintf(Text, "HAL: PCI %u.%u.%u taken by a driver: memory %08X%08X (%X), interrupt %u, command %04X\n",
                BusNumber, Slot.u.bits.DeviceNumber, Slot.u.bits.FunctionNumber, High, Base & ~0xFUL, ~Mask + 1,
                Config.u.type0.InterruptLine, Command);

        HalpSerialOutput(Text);
    }
    return STATUS_SUCCESS;
}
