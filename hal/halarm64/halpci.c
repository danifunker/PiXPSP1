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

    The PCI driver finds the root bus as a device of the HAL's Plug and
    Play driver (halpnp.c) and reads and writes configuration space through
    that device's interface; HalGetBusDataByOffset and its like serve the
    code that does not come that way.

Environment:

    Kernel mode.

--*/

#include "halp.h"
#include "pci.h"

#define HAL_PCI_MAPPED_BUSES    16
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

    { "BOCHS ", 0x3eff0000, 0x10000, 0x10000000, 0x3efeffff, 32 + 3 }
};

BOOLEAN HalpPciPresent;
ULONG HalpPciFirstBus;
ULONG HalpPciLastBus;
const HALP_PCI_MACHINE *HalpPciMachine;

static PUCHAR HalpPciConfiguration[HAL_PCI_MAPPED_BUSES];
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

    if ((HalpPciPresent == FALSE) || (Bus < HalpPciFirstBus) || (Bus > HalpPciLastBus) ||
        ((Bus - HalpPciFirstBus) >= HAL_PCI_MAPPED_BUSES) ||
        (HalpPciConfiguration[Bus - HalpPciFirstBus] == NULL) ||
        (Device >= PCI_MAX_DEVICES) || (Function >= PCI_MAX_FUNCTION)) {
        return NULL;
    }

    return HalpPciConfiguration[Bus - HalpPciFirstBus] + (Device << 15) + (Function << 12);
}


ULONG
HalpPciReadConfig (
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

    return HalpPciReadConfig(BusNumber,
                             Slot.u.bits.DeviceNumber,
                             Slot.u.bits.FunctionNumber,
                             Buffer,
                             Offset,
                             Length);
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

                Line = (UCHAR)(HalpPciMachine->InterruptBase + ((Pin + Number) & 3));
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
        return;
    }

    KeInitializeSpinLock(&HalpPciConfigLock);
    HalpPciFirstBus = HalpPciEcamFirstBus;
    HalpPciLastBus = HalpPciEcamLastBus;
    Buses = HalpPciLastBus - HalpPciFirstBus + 1;
    if (Buses > HAL_PCI_MAPPED_BUSES) {
        Buses = HAL_PCI_MAPPED_BUSES;
        HalpPciLastBus = HalpPciFirstBus + Buses - 1;
    }

    for (Index = 0; Index < Buses; Index += 1) {
        Physical.QuadPart = HalpPciEcamPhysical.QuadPart + (ULONG64)Index * HAL_PCI_BUS_SIZE;
        HalpPciConfiguration[Index] = MmMapIoSpace(Physical, HAL_PCI_BUS_SIZE, MmNonCached);
        if (HalpPciConfiguration[Index] == NULL) {
            HalpPciLastBus = HalpPciFirstBus + Index - 1;
            break;
        }
    }

    if (HalpPciConfiguration[0] == NULL) {
        return;
    }

    HalpPciPresent = TRUE;
    HalpPciRouteBus(HalpPciFirstBus, 0, NULL);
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

    if (HalpPciPresent == FALSE) {
        return FALSE;
    }

    *IoLength = HalpPciMachine->IoLength;
    *MemoryBase = HalpPciMachine->MemoryBase;
    *MemoryLength = HalpPciMachine->MemoryLimit - HalpPciMachine->MemoryBase + 1;
    return TRUE;
}
