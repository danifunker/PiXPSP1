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

        //
        // (The memory of the PCI bus of a Raspberry Pi 4 is a window above
        // 4 GB of the processor's address space.)
        //

        if ((HalpPciBcm2711 != NULL) && (InterfaceType == PCIBus) &&
            ((ULONG64)BusAddress.QuadPart >= BCM2711_PCIE_WINDOW_BUS) &&
            ((ULONG64)BusAddress.QuadPart < (ULONG64)BCM2711_PCIE_WINDOW_BUS + BCM2711_PCIE_WINDOW_LENGTH)) {
            TranslatedAddress->QuadPart = BCM2711_PCIE_WINDOW_PHYSICAL +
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

        Physical.QuadPart = BCM2711_PCIE_PHYSICAL;
        HalpPciBcm2711 = MmMapIoSpace(Physical, BCM2711_PCIE_LENGTH, MmNonCached);
        if (HalpPciBcm2711 == NULL) {
            return;
        }

        KeInitializeSpinLock(&HalpPciConfigLock);
        HalpPciFirstBus = 0;
        HalpPciLastBus = BCM2711_PCIE_LINK_BUS;
        HalpPciPresent = TRUE;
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

    if ((HalpPciPresent == FALSE) || (HalpPciMachine == NULL)) {
        return FALSE;
    }

    *IoLength = HalpPciMachine->IoLength;
    *MemoryBase = HalpPciMachine->MemoryBase;
    *MemoryLength = HalpPciMachine->MemoryLimit - HalpPciMachine->MemoryBase + 1;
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

    Slot.u.AsULONG = SlotNumber;
    if ((HalpPciReadConfig(BusNumber, Slot.u.bits.DeviceNumber, Slot.u.bits.FunctionNumber,
                           &Config, 0, PCI_COMMON_HDR_LENGTH) != PCI_COMMON_HDR_LENGTH) ||
        (Config.VendorID == PCI_INVALID_VENDORID) ||
        ((Config.HeaderType & 0x7F) != 0)) {
        return STATUS_NO_SUCH_DEVICE;
    }

    Base = Config.u.type0.BaseAddresses[0];
    if (((Base & 1) != 0) || ((Base & ~0xFUL) == 0)) {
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
    return STATUS_SUCCESS;
}
