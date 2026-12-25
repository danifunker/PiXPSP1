/*++

Module Name:

    pcie.c

Abstract:

    This module brings up the PCI Express root complex of the BCM2711 and
    the device on its link: on the Raspberry Pi 4 Model B and 400 the VIA
    VL805, the USB 3 host of their USB-A ports, an xHCI.

    The root complex is reset and its windows set up: inbound, the first
    4 GB of the bus are the memory of the processor at the same addresses,
    for the DMA of the device (the wrapper of the root complex reaches the
    first 3 GB); outbound, 64 MB of the processor at 0x6_0000_0000 are the
    bus addresses from 0xF8000000, which the firmware maps at 0xF8000000.
    The link is trained, then the bridge of the root complex is given the
    bus behind it and the outbound window, and the device its memory space
    there, and its interrupt line. The VideoCore is told the host was reset,
    and loads its firmware into it if it has none. The bus is then added to
    the configuration tree, for the HAL.

    The configuration space of the root complex is its registers; that of
    the device behind it is reached through an index and a data window. A
    BCM2711 without the root complex (QEMU's) is found by a probe of its
    reset register, the one that answers while the bridge is held in reset
    (the others answer with a bus error then).

--*/

#include "fwp.h"

#ifdef _ARM64_
#include "../../drivers/bcmusb/usbhost.h"
//
// (the Raspberry Pi 5 has two root complexes in use: the one of the RP1 and,
// while PcieExternal names it, the one of its PCI Express connector)
//
static ULONGLONG PcieExternal;
#define PCIE_BASE               (PcieExternal != 0 ? PcieExternal : (FwBcm2712 ? FW_PI5_PCIE : 0xFD500000))
#else
#define PCIE_BASE               0xFD500000
#endif
#define PCIE(Offset)            (*(volatile ULONG *)(PCIE_BASE + (Offset)))

#define RC_CFG_VENDOR_SPECIFIC_REG1     0x0188
#define RC_CFG_PRIV1_ID_VAL3            0x043C
#define RC_CFG_PRIV1_LINK_CAPABILITY    0x04DC
#define RC_DL_MDIO_ADDR                 0x1100
#define RC_DL_MDIO_WR_DATA              0x1104
#define RC_DL_MDIO_RD_DATA              0x1108
#define MISC_CTRL                       0x4008
#define MISC_MEM_WIN0_LO                0x400C
#define MISC_MEM_WIN0_HI                0x4010
#define MISC_RC_BAR1_CONFIG_LO          0x402C
#define MISC_RC_BAR2_CONFIG_LO          0x4034
#define MISC_RC_BAR2_CONFIG_HI          0x4038
#define MISC_RC_BAR3_CONFIG_LO          0x403C
#define MISC_PCIE_STATUS                0x4068
#define MISC_MEM_WIN0_BASE_LIMIT        0x4070
#define MISC_MEM_WIN0_BASE_HI           0x4080
#define MISC_MEM_WIN0_LIMIT_HI          0x4084
#define MISC_HARD_PCIE_HARD_DEBUG       0x4204
#define MSI_INTR2_CLR                   0x4508
#define MSI_INTR2_MASK_SET              0x4510
#define EXT_CFG_DATA                    0x8000
#define EXT_CFG_INDEX                   0x9000
#define RGR1_SW_INIT_1                  0x9210

#define SW_INIT_PERST                   0x00000001
#define SW_INIT_INIT                    0x00000002
#define HARD_DEBUG_SERDES_IDDQ          0x08000000
#define MISC_CTRL_SCB_ACCESS_EN         0x00001000
#define MISC_CTRL_CFG_READ_UR_MODE      0x00002000
#define MISC_CTRL_MAX_BURST_MASK        0x00300000
#define MISC_CTRL_SCB0_SIZE_SHIFT       27
#define MISC_CTRL_SCB0_SIZE_MASK        0xF8000000
#define BAR_SIZE_MASK                   0x0000001F
#define STATUS_PHYLINKUP                0x00000010
#define STATUS_DL_ACTIVE                0x00000020
#define STATUS_PORT_RC                  0x00000080
#define ENDIAN_MODE_BAR2_MASK           0x0000000C
#define LINK_CAPABILITY_ASPM            0x00000C00
#define CLASS_CODE_MASK                 0x00FFFFFF
#define CLASS_BRIDGE_PCI                0x00060400
#define CLASS_USB_XHCI                  0x000C0330

//
// The inbound window: 4 GB (its size field: log2 of the size less 15), and
// the outbound window, in megabytes of the processor, and its bus address.
//

#define INBOUND_SIZE                    17
#define OUTBOUND_BASE_MB                0x6000
#define OUTBOUND_LIMIT_MB               (OUTBOUND_BASE_MB + 63)
#define OUTBOUND_BUS                    0xF8000000

//
// The spread spectrum clock of the link, through the MDIO bus of its PHY.
//

#define MDIO_READ                       1
#define MDIO_WRITE                      0
#define MDIO_DONE                       0x80000000
#define MDIO_SET_ADDRESS                0x1F
#define MDIO_SSC_REGISTERS              0x1100
#define MDIO_SSC_CONTROL                0x02
#define MDIO_SSC_STATUS                 0x01
#define SSC_CONTROL_OVERRIDE            0xC000
#define SSC_STATUS_LOCKED               0x0C00

//
// The configuration space: the bridge's, and the device's; the VL805 keeps
// the version of its firmware at 0x50.
//

#define PCI_ID                          0x00
#define PCI_COMMAND                     0x04
#define PCI_CLASS                       0x08
#define PCI_BAR0                        0x10
#define PCI_BAR1                        0x14
#define PCI_BUS_NUMBERS                 0x18
#define PCI_IO_WINDOW                   0x1C
#define PCI_MEMORY_WINDOW               0x20
#define PCI_PREFETCH_WINDOW             0x24
#define PCI_INTERRUPT                   0x3C
#define COMMAND_MEMORY                  0x0002
#define COMMAND_MASTER                  0x0004
#define VL805_ID                        0x34831106
#define VL805_FIRMWARE_VERSION          0x50
#define VL805_ADDRESS                   (1 << 20)
#define VL805_LOAD_MS                   100

//
// The interrupt of the device, INTA of the link: the GIC interrupt ID it
// reaches, which the device's interrupt line holds for the HAL.
//

#define PCIE_INTA_VECTOR                175

static ULONG
PcieConfigRead (
    IN ULONG Bus,
    IN ULONG Offset
    )
{
    if (Bus == 0) {
        return PCIE(Offset);
    }

    PCIE(EXT_CFG_INDEX) = Bus << 20;
    return PCIE(EXT_CFG_DATA + Offset);
}

static VOID
PcieConfigWrite (
    IN ULONG Bus,
    IN ULONG Offset,
    IN ULONG Value
    )
{
    if (Bus == 0) {
        PCIE(Offset) = Value;
        return;
    }

    PCIE(EXT_CFG_INDEX) = Bus << 20;
    PCIE(EXT_CFG_DATA + Offset) = Value;
}

static BOOLEAN
PcieMdio (
    IN ULONG Command,
    IN ULONG Register,
    IN OUT PULONG Value
    )
{
    ULONG Start = FwGetMicroseconds();
    ULONG Data;

    PCIE(RC_DL_MDIO_ADDR) = (Command << 20) | Register;
    PCIE(RC_DL_MDIO_ADDR);
    if (Command == MDIO_WRITE) {
        PCIE(RC_DL_MDIO_WR_DATA) = MDIO_DONE | *Value;
    }

    for (;;) {
        Data = PCIE(Command == MDIO_WRITE ? RC_DL_MDIO_WR_DATA : RC_DL_MDIO_RD_DATA);
        if (Command == MDIO_WRITE ? (Data & MDIO_DONE) == 0 : (Data & MDIO_DONE) != 0) {
            break;
        }

        if (FwGetMicroseconds() - Start >= 100) {
            return FALSE;
        }
    }

    if (Command == MDIO_READ) {
        *Value = Data & ~MDIO_DONE;
    }

    return TRUE;
}

static BOOLEAN
PcieSetSpreadSpectrum (
    VOID
    )
{
    ULONG Value = MDIO_SSC_REGISTERS;

    if (!PcieMdio(MDIO_WRITE, MDIO_SET_ADDRESS, &Value) || !PcieMdio(MDIO_READ, MDIO_SSC_CONTROL, &Value)) {
        return FALSE;
    }

    Value |= SSC_CONTROL_OVERRIDE;
    if (!PcieMdio(MDIO_WRITE, MDIO_SSC_CONTROL, &Value)) {
        return FALSE;
    }

    FwStallExecution(1000);
    return PcieMdio(MDIO_READ, MDIO_SSC_STATUS, &Value) && (Value & SSC_STATUS_LOCKED) == SSC_STATUS_LOCKED;
}

BOOLEAN
PcieInitialize (
    OUT PULONG_PTR Registers
    )

/*++

Routine Description:

    This routine brings up the root complex and the link, and the USB 3 host
    behind it.

Arguments:

    Registers - Receives the address of the registers of the host.

Return Value:

    TRUE if an xHCI is on the link, else FALSE.

--*/

{
    BOOLEAN SpreadSpectrum;
    ULONG Status;
    ULONG Class;
    ULONG Version;
    ULONG Start;
    ULONG Id;

    if (!FwProbeRead(PCIE_BASE + RGR1_SW_INIT_1, &Status)) {
        FwPrint("PCIe: no root complex\r\n");
        return FALSE;
    }

    PCIE(RGR1_SW_INIT_1) |= SW_INIT_INIT | SW_INIT_PERST;
    FwStallExecution(100);
    PCIE(RGR1_SW_INIT_1) &= ~SW_INIT_INIT;
    PCIE(MISC_HARD_PCIE_HARD_DEBUG) &= ~HARD_DEBUG_SERDES_IDDQ;
    FwStallExecution(100);

    PCIE(MISC_CTRL) = (PCIE(MISC_CTRL) & ~MISC_CTRL_MAX_BURST_MASK) |
                      MISC_CTRL_SCB_ACCESS_EN | MISC_CTRL_CFG_READ_UR_MODE;
    PCIE(MISC_RC_BAR2_CONFIG_LO) = INBOUND_SIZE;
    PCIE(MISC_RC_BAR2_CONFIG_HI) = 0;
    PCIE(MISC_CTRL) = (PCIE(MISC_CTRL) & ~MISC_CTRL_SCB0_SIZE_MASK) | (INBOUND_SIZE << MISC_CTRL_SCB0_SIZE_SHIFT);
    PCIE(MISC_RC_BAR1_CONFIG_LO) &= ~BAR_SIZE_MASK;
    PCIE(MISC_RC_BAR3_CONFIG_LO) &= ~BAR_SIZE_MASK;
    PCIE(MSI_INTR2_MASK_SET) = 0xFFFFFFFF;
    PCIE(MSI_INTR2_CLR) = 0xFFFFFFFF;

    PCIE(RGR1_SW_INIT_1) &= ~SW_INIT_PERST;
    FwStallExecution(100 * 1000);
    Start = FwGetMicroseconds();
    do {
        Status = PCIE(MISC_PCIE_STATUS);
        if ((Status & (STATUS_PHYLINKUP | STATUS_DL_ACTIVE)) == (STATUS_PHYLINKUP | STATUS_DL_ACTIVE)) {
            break;
        }

        FwStallExecution(5000);
    } while (FwGetMicroseconds() - Start < 100 * 1000);

    if ((Status & (STATUS_PHYLINKUP | STATUS_DL_ACTIVE)) != (STATUS_PHYLINKUP | STATUS_DL_ACTIVE) ||
        (Status & STATUS_PORT_RC) == 0) {
        FwPrint("PCIe: no link (%08lx)\r\n", Status);
        return FALSE;
    }

    PCIE(MISC_MEM_WIN0_LO) = OUTBOUND_BUS;
    PCIE(MISC_MEM_WIN0_HI) = 0;
    PCIE(MISC_MEM_WIN0_BASE_LIMIT) = ((OUTBOUND_LIMIT_MB & 0xFFF) << 20) | ((OUTBOUND_BASE_MB & 0xFFF) << 4);
    PCIE(MISC_MEM_WIN0_BASE_HI) = OUTBOUND_BASE_MB >> 12;
    PCIE(MISC_MEM_WIN0_LIMIT_HI) = OUTBOUND_LIMIT_MB >> 12;
    PCIE(RC_CFG_PRIV1_ID_VAL3) = (PCIE(RC_CFG_PRIV1_ID_VAL3) & ~CLASS_CODE_MASK) | CLASS_BRIDGE_PCI;
    SpreadSpectrum = PcieSetSpreadSpectrum();
    PCIE(RC_CFG_VENDOR_SPECIFIC_REG1) &= ~ENDIAN_MODE_BAR2_MASK;
    PCIE(RC_CFG_PRIV1_LINK_CAPABILITY) &= ~LINK_CAPABILITY_ASPM;

    //
    // The bridge: bus 1 behind it, the outbound window as its memory window
    // (no I/O or prefetchable window), and memory and bus master enabled.
    //

    PcieConfigWrite(0, PCI_BUS_NUMBERS, 0x00010100);
    PcieConfigWrite(0, PCI_IO_WINDOW, 0x000000F0);
    PcieConfigWrite(0, PCI_MEMORY_WINDOW, (OUTBOUND_BUS >> 16) | OUTBOUND_BUS);
    PcieConfigWrite(0, PCI_PREFETCH_WINDOW, 0x0000FFF0);
    PcieConfigWrite(0, PCI_COMMAND, PcieConfigRead(0, PCI_COMMAND) | COMMAND_MEMORY | COMMAND_MASTER);

    Id = PcieConfigRead(1, PCI_ID);
    Class = PcieConfigRead(1, PCI_CLASS) >> 8;
    if (Class != CLASS_USB_XHCI) {
        FwPrint("PCIe: %04lx:%04lx class %06lx, not a USB 3 host\r\n", Id & 0xFFFF, Id >> 16, Class);
        return FALSE;
    }

    PcieConfigWrite(1, PCI_BAR0, OUTBOUND_BUS);
    PcieConfigWrite(1, PCI_BAR1, 0);
    PcieConfigWrite(1, PCI_COMMAND, PcieConfigRead(1, PCI_COMMAND) | COMMAND_MEMORY);
    PcieConfigWrite(1, PCI_INTERRUPT, (PcieConfigRead(1, PCI_INTERRUPT) & ~0xFF) | PCIE_INTA_VECTOR);
    Version = PcieConfigRead(1, VL805_FIRMWARE_VERSION);
    if (Id == VL805_ID && Version == 0) {
        MailboxNotifyXhciReset(VL805_ADDRESS);
        Start = FwGetMicroseconds();
        do {
            FwStallExecution(1000);
            Version = PcieConfigRead(1, VL805_FIRMWARE_VERSION);
        } while (Version == 0 && FwGetMicroseconds() - Start < VL805_LOAD_MS * 1000);
    }

    PcieConfigWrite(1, PCI_COMMAND, PcieConfigRead(1, PCI_COMMAND) | COMMAND_MASTER);
    FwPrint("USB 3: %04lx:%04lx on PCIe%s, firmware %08lx\r\n", Id & 0xFFFF, Id >> 16,
            SpreadSpectrum ? "" : " (no SSC)", Version);
    FwAddPciBus();
#if defined(_ARM64_)

    //
    // (The 64-bit firmware runs at the addresses of the processor: the
    // window is where the bridge has it, above 4 GB.)
    //

    *Registers = (ULONG_PTR)OUTBOUND_BASE_MB << 20;

#else

    *Registers = OUTBOUND_BUS;

#endif
    return TRUE;
}

#ifdef _ARM64_

#define RP1_ID                  0x00011DE4
#define RP1_WINDOW_MB           (FW_PI5_RP1 >> 20)
#define RP1_DMA_SIZE            21UL    // 64 GiB, log2(bytes) - 15
#define RP1_RESET               (*(volatile ULONG *)FW_PI5_RESET)
#define RP1_RELEASE             (*(volatile ULONG *)(FW_PI5_RESET + 4))
#define RESCAL                  (*(volatile ULONG *)0x1000119500ui64)
#define RESCAL_STATUS           (*(volatile ULONG *)0x1000119508ui64)
#define PCIE2_CTRL              0x4064
#define PCIE2_PERSTB            4
#define PCIE2_STATUS            (STATUS_PHYLINKUP | STATUS_DL_ACTIVE | STATUS_PORT_RC)

//
// The interrupt of the RP1's Ethernet controller. The RP1 signals its
// peripherals' interrupts as MSI-X messages, one vector each (the Ethernet
// controller's is 6): a write of the vector's data to its address. On the
// BCM2712 the messages of this link go to the MIP (0x10_00130000), which
// raises shared peripheral interrupt 128 + n of the GIC for a write of n to
// its first register; the device tree of Linux has the address of the
// messages at 0xFF_FFFFF000 of the PCI bus, which an inbound window of the
// root complex (the third) leads to the MIP.
//
// Here: that window, entry 6 of the RP1's MSI-X table (in its BAR0) and
// MSI-X on, and vector 6 of the MIP an edge for the host, not masked. The
// miniport enables the vector at the RP1 (MSIX_CFG) and the controller's
// sources. The other vectors stay masked in the table: the USB hosts are
// polled. PcieRp1EthernetVector is the GIC interrupt, 0 if there is none.
//

#define MIP0                    0x1000130000ui64
#define MIP_INT_CLEAR           0x10
#define MIP_INT_CFGL_HOST       0x20
#define MIP_INT_MASKL_HOST      0x40
#define MIP_INT_MASKL_VPU       0x60
#define MIP_REGISTER(Offset)    (*(volatile ULONG *)(MIP0 + (Offset)))
#define MIP_MESSAGE_LOW         0xFFFFF000
#define MIP_MESSAGE_HIGH        0xFF
#define MIP_FIRST_SPI           128
#define MISC_RC_BAR3_CONFIG_HI  0x4040
#define MISC_UBUS_BAR3_REMAP    0x40BC
#define MISC_UBUS_BAR3_REMAP_HI 0x40C0
#define INBOUND_SIZE_4K         0x1C
#define UBUS_ACCESS_EN          1
#define RP1_INT_ETH             6
#define RP1_BAR0                0x410000
#define PCI_STATUS_CAPABILITIES 0x00100000
#define PCI_CAPABILITY_POINTER  0x34
#define PCI_CAPABILITY_MSIX     0x11
#define MSIX_ENABLE             0x80000000
#define MSIX_FUNCTION_MASK      0x40000000
#define MSIX_ENTRY_SIZE         16

ULONG PcieRp1EthernetVector;

static VOID
PcieRp1EthernetInterrupt(VOID)
{
    volatile ULONG *Entry;
    ULONG Capability, Header, Table, Index;

    PcieRp1EthernetVector = 0;
    if ((PcieConfigRead(1, PCI_COMMAND) & PCI_STATUS_CAPABILITIES) == 0) {
        FwPrint("RP1: no capabilities, Ethernet is polled\r\n");
        return;
    }
    Capability = PcieConfigRead(1, PCI_CAPABILITY_POINTER) & 0xFC;
    for (Index = 0; Capability != 0 && Index < 48; Index++) {
        Header = PcieConfigRead(1, Capability);
        if ((Header & 0xFF) == PCI_CAPABILITY_MSIX) {
            break;
        }
        Capability = (Header >> 8) & 0xFC;
    }
    if (Capability == 0 || Index == 48 || ((Header >> 16) & 0x7FF) < RP1_INT_ETH) {
        FwPrint("RP1: no MSI-X, Ethernet is polled\r\n");
        return;
    }
    Table = PcieConfigRead(1, Capability + 4);
    if ((Table & 7) != 0 || (Table & ~7UL) + (RP1_INT_ETH + 1) * MSIX_ENTRY_SIZE > 0x10000) {
        FwPrint("RP1: MSI-X table at %08lx, Ethernet is polled\r\n", Table);
        return;
    }

    PCIE(MISC_RC_BAR3_CONFIG_LO) = MIP_MESSAGE_LOW | INBOUND_SIZE_4K;
    PCIE(MISC_RC_BAR3_CONFIG_HI) = MIP_MESSAGE_HIGH;
    PCIE(MISC_UBUS_BAR3_REMAP_HI) = (ULONG)(MIP0 >> 32);
    PCIE(MISC_UBUS_BAR3_REMAP) = (ULONG)MIP0 | UBUS_ACCESS_EN;

    MIP_REGISTER(MIP_INT_MASKL_VPU) |= 1UL << RP1_INT_ETH;
    MIP_REGISTER(MIP_INT_CFGL_HOST) |= 1UL << RP1_INT_ETH;
    MIP_REGISTER(MIP_INT_CLEAR) = RP1_INT_ETH;
    MIP_REGISTER(MIP_INT_MASKL_HOST) &= ~(1UL << RP1_INT_ETH);

    Entry = (volatile ULONG *)(FW_PI5_RP1 + RP1_BAR0 + (Table & ~7UL) + RP1_INT_ETH * MSIX_ENTRY_SIZE);
    Entry[0] = MIP_MESSAGE_LOW;
    Entry[1] = MIP_MESSAGE_HIGH;
    Entry[2] = RP1_INT_ETH;
    Entry[3] = 0;
    PcieConfigWrite(1, Capability, (Header | MSIX_ENABLE) & ~MSIX_FUNCTION_MASK);
    PcieRp1EthernetVector = 32 + MIP_FIRST_SPI + RP1_INT_ETH;
    FwPrint("RP1: Ethernet interrupt %lu (MSI-X %08lx, table %08lx)\r\n", PcieRp1EthernetVector,
            PcieConfigRead(1, Capability), Table);
}

BOOLEAN
PcieInitializeRp1(VOID)
{
    // BCM2712 54 MHz reference clock sequence from Linux brcmstb and Circle.
    static const USHORT Pll[][2] = {
        {MDIO_SET_ADDRESS, 0x1600}, {0x16, 0x50B9}, {0x17, 0xBDA1},
        {0x18, 0x0094}, {0x19, 0x97B4}, {0x1B, 0x5030},
        {0x1C, 0x5030}, {0x1E, 0x0007}
    };
    ULONG Index, Value, Start;

    RESCAL |= 1;
    Start = FwGetMicroseconds();
    while (!(RESCAL_STATUS & 1)) {
        if (FwGetMicroseconds() - Start >= 1000) {
            RESCAL &= ~1;
            FwPrint("RP1: RESCAL timeout\r\n");
            return FALSE;
        }
    }
    RESCAL &= ~1;

    // Reset controller 44, bank 1. Leave the external PCIe port alone.
    RP1_RESET = 1 << 12;
    FwStallExecution(100);
    RP1_RELEASE = 1 << 12;
    PCIE(0x4304) &= ~HARD_DEBUG_SERDES_IDDQ;
    FwStallExecution(100);
    for (Index = 0; Index < sizeof(Pll) / sizeof(Pll[0]); Index++) {
        Value = Pll[Index][1];
        if (!PcieMdio(MDIO_WRITE, Pll[Index][0], &Value)) {
            FwPrint("RP1: PHY timeout %lu\r\n", Index);
            return FALSE;
        }
    }
    FwStallExecution(100);
    PCIE(0x184C) = (PCIE(0x184C) & ~0xFF) | 0x12;

    // Inbound RAM, 256-byte bursts and read completion boundary settings.
    PCIE(MISC_CTRL) = (PCIE(MISC_CTRL) & ~(MISC_CTRL_MAX_BURST_MASK | MISC_CTRL_SCB0_SIZE_MASK)) |
        MISC_CTRL_SCB_ACCESS_EN | MISC_CTRL_CFG_READ_UR_MODE | 0x100480 |
        (RP1_DMA_SIZE << MISC_CTRL_SCB0_SIZE_SHIFT);
    PCIE(MISC_RC_BAR1_CONFIG_LO) &= ~BAR_SIZE_MASK;
    PCIE(MISC_RC_BAR3_CONFIG_LO) &= ~BAR_SIZE_MASK;
    PCIE(MISC_RC_BAR2_CONFIG_LO) = RP1_DMA_SIZE;
    PCIE(MISC_RC_BAR2_CONFIG_HI) = RP1_DMA_HIGH;
    PCIE(0x40B4) = 1; // UBUS BAR2 remap to physical zero
    PCIE(0x40B8) = 0;

    // Suppress AXI errors for absent targets, bound config retries, apply
    // Linux's D0 QoS fixes (reserved bits read back zero on C1).
    PCIE(0x40A4) |= (1 << 13) | (1 << 19);
    PCIE(0x4170) = 0xFFFFFFFF;
    PCIE(0x40A8) = 0x0B2D0000;
    PCIE(0x405C) = 0x0ABA0000;
    PCIE(0x416C) = (PCIE(0x416C) & ~0x80) | 0x3800;

    // Route the first 8 MiB of PCI memory to the RP1 window.
    PCIE(MISC_MEM_WIN0_LO) = 0;
    PCIE(MISC_MEM_WIN0_HI) = 0;
    PCIE(MISC_MEM_WIN0_BASE_LIMIT) = 7 << 20;
    PCIE(MISC_MEM_WIN0_BASE_HI) = RP1_WINDOW_MB >> 12;
    PCIE(MISC_MEM_WIN0_LIMIT_HI) = RP1_WINDOW_MB >> 12;
    PCIE(RC_CFG_PRIV1_ID_VAL3) = (PCIE(RC_CFG_PRIV1_ID_VAL3) & ~CLASS_CODE_MASK) | CLASS_BRIDGE_PCI;
    PCIE(RC_CFG_VENDOR_SPECIFIC_REG1) &= ~ENDIAN_MODE_BAR2_MASK;
    PCIE(RC_CFG_PRIV1_LINK_CAPABILITY) &= ~LINK_CAPABILITY_ASPM;
    PCIE(PCIE2_CTRL) |= PCIE2_PERSTB;
    FwStallExecution(100000);
    Start = FwGetMicroseconds();
    while ((PCIE(MISC_PCIE_STATUS) & PCIE2_STATUS) != PCIE2_STATUS) {
        if (FwGetMicroseconds() - Start >= 500000) {
            FwPrint("RP1: link down %08lx\r\n", PCIE(MISC_PCIE_STATUS));
            return FALSE;
        }
        FwStallExecution(5000);
    }
    PcieConfigWrite(0, PCI_BUS_NUMBERS, 0x10100);
    PcieConfigWrite(0, PCI_IO_WINDOW, 0xF0);
    PcieConfigWrite(0, PCI_MEMORY_WINDOW, 7 << 20);
    PcieConfigWrite(0, PCI_PREFETCH_WINDOW, 0xFFF0);
    PcieConfigWrite(0, PCI_COMMAND, COMMAND_MEMORY | COMMAND_MASTER);
    Value = PcieConfigRead(1, PCI_ID);
    if (Value != RP1_ID || PcieConfigRead(1, PCI_CLASS) >> 8 != 0x020000) {
        FwPrint("RP1: unexpected endpoint %08lx\r\n", Value);
        return FALSE;
    }

    // BAR0 config follows BAR1 peripherals (4 MiB) and BAR2 SRAM (64 KiB).
    // Both hosts poll their event rings. Keep INTx disabled.
    PcieConfigWrite(1, PCI_COMMAND, 0x400);
    PcieConfigWrite(1, PCI_BAR0, 0x410000);
    PcieConfigWrite(1, PCI_BAR1, 0);
    PcieConfigWrite(1, 0x18, 0x400000);
    PcieConfigWrite(1, PCI_COMMAND, 0x400 | COMMAND_MEMORY | COMMAND_MASTER);
    // Validate the peripheral window before allowing any DWC3 accesses.
    Value = *(volatile ULONG *)FW_PI5_RP1;
    if (Value != 0x20001927) {
        FwPrint("RP1: unexpected SYSINFO %08lx\r\n", Value);
        PcieConfigWrite(1, PCI_COMMAND, 0x400);
        return FALSE;
    }
    FwPrint("RP1: PCIe2 %08lx chip %08lx\r\n", RP1_ID, Value);
    PcieRp1EthernetInterrupt();
    return TRUE;
}

//
// The PCI Express connector of the Raspberry Pi 5 (the root complex "pcie1",
// one lane, at 0x10_00110000), where a board with an M.2 socket puts an NVMe
// drive.
//
// The windows. Inbound, the first 64 GB of the bus are the memory of the
// processor at the same addresses, so a device does its DMA with the
// physical addresses Windows hands it (Linux puts the memory at 0x10_00000000
// of the bus and gives each driver the difference; the SCSI port of Windows
// XP knows no such difference). Outbound, 64 MB of the bus from 0xF8000000,
// the place the root complex of the Pi 4 has its window, are 0x1B_F8000000
// of the processor: registers of a device are below 4 GB of the bus, as the
// memory window of a PCI bridge must be. A board with 4 GB or more has
// memory at those addresses of the processor, which a device could then not
// reach: PcieExternalWindow says so, and the memory map leaves it out
// (FwPcieExternalPresent).
//
// The interrupt: INTA of the link is the GIC interrupt 251 (SPI 219). The
// HAL has places for interrupts to 223 only, and keeps 222 for this one: that
// number is what the device's interrupt line holds for the HAL. Message
// signalled interrupts are left off: the PCI driver of Windows XP has none.
//
// The sequence is that of the RP1's link above with the reset of this
// root complex (43) and its own windows. Run in the emulated Pi 5 with an
// NVMe device on pcie1.0; not on a board (2026-12-24).
//

#define FW_PI5_PCIE1            0x1000110000ui64
#define PCIE1_RESET_BIT         (1 << 11)       // reset 43: bank 1, bit 11
#define PCIE1_INBOUND_SIZE      21UL            // 64 GB: log2(bytes) - 15
#define PCIE1_OUTBOUND_BUS      0xF8000000UL
#define PCIE1_OUTBOUND_BASE_MB  0x1BF80UL       // 0x1B_F8000000
#define PCIE1_OUTBOUND_LIMIT_MB (PCIE1_OUTBOUND_BASE_MB + 63)
#define PCIE1_INTA_VECTOR       219             // the HAL's places for the pins A to D of the link, GIC interrupts 251-254: 219-222 (halp.h, HAL_PI5_PCIE1_SLOT)
#define CLASS_NVME              0x00010802

BOOLEAN FwPcieExternalPresent;
ULONG FwPcieExternalClass;

//
// The configuration space of a function behind the bridge of the root
// complex, and the setting up of what is on the connector (below).
//

#define PCIE1_OUTBOUND_END      (PCIE1_OUTBOUND_BUS + 0x04000000UL)
#define PCI_HEADER_TYPE         0x0C
#define PCI_CAPABILITIES        0x34
#define PCI_CAPABILITY_EXPRESS  0x10
#define EXPRESS_UPSTREAM_PORT   5

ULONG FwPcieNvmeRegisters;              // where the first NVMe controller's registers are on the bus, or 0
static ULONG PcieNextBus, PcieNextMemory, PcieExternalFunctions;

static ULONG
PcieFunctionRead (
    IN ULONG Bus,
    IN ULONG Device,
    IN ULONG Function,
    IN ULONG Offset
    )
{
    PCIE(EXT_CFG_INDEX) = (Bus << 20) | (Device << 15) | (Function << 12);
    return PCIE(EXT_CFG_DATA + Offset);
}

static VOID
PcieFunctionWrite (
    IN ULONG Bus,
    IN ULONG Device,
    IN ULONG Function,
    IN ULONG Offset,
    IN ULONG Value
    )
{
    PCIE(EXT_CFG_INDEX) = (Bus << 20) | (Device << 15) | (Function << 12);
    PCIE(EXT_CFG_DATA + Offset) = Value;
}

static VOID
PcieScanBus (
    IN ULONG Bus,
    IN ULONG PinOffset,
    IN BOOLEAN Internal
    )

/*++

Routine Description:

    Sets up the functions of a bus. A bus that is a link (below the root
    port or a port of a switch) has device 0 alone; the bus inside a switch
    has its ports as devices.

Arguments:

    Bus - The bus.

    PinOffset - The sum of the device numbers of the bridges above, by which
        an interrupt pin of this bus turns on its way to the connector.

    Internal - Whether the bus is the one inside a switch.

--*/

{
    ULONG Device, Function, Functions, Id, Class, Header, Index, Bar, Size, Value, Pin, Base, Secondary, Pointer;
    BOOLEAN Upstream;

    for (Device = 0; Device < (ULONG)(Internal ? 32 : 1); Device += 1) {
        Functions = 1;
        for (Function = 0; Function < Functions; Function += 1) {
            Id = PcieFunctionRead(Bus, Device, Function, PCI_ID);
            if (Id == 0xFFFFFFFF || Id == 0) {
                continue;
            }

            Header = (PcieFunctionRead(Bus, Device, Function, PCI_HEADER_TYPE) >> 16) & 0xFF;
            if (Function == 0 && (Header & 0x80)) {
                Functions = 8;
            }

            Class = PcieFunctionRead(Bus, Device, Function, PCI_CLASS) >> 8;
            PcieExternalFunctions += 1;
            Value = PcieFunctionRead(Bus, Device, Function, PCI_COMMAND);
            PcieFunctionWrite(Bus, Device, Function, PCI_COMMAND, Value & ~(COMMAND_MEMORY | COMMAND_MASTER));

            if ((Header & 0x7F) == 1) {

                //
                // A bridge: the next bus number, and as its window what the
                // functions behind it take, in whole megabytes.
                //

                if (PcieNextBus >= 31) {
                    FwPrint("PCIe1: bridge %lu.%lu.%lu left alone, too many buses\r\n", Bus, Device, Function);
                    continue;
                }

                Upstream = FALSE;
                Pointer = PcieFunctionRead(Bus, Device, Function, PCI_CAPABILITIES) & 0xFC;
                for (Index = 0; Index < 48 && Pointer != 0; Index += 1) {
                    Value = PcieFunctionRead(Bus, Device, Function, Pointer);
                    if ((Value & 0xFF) == PCI_CAPABILITY_EXPRESS) {
                        Upstream = (BOOLEAN)(((Value >> 20) & 0xF) == EXPRESS_UPSTREAM_PORT);
                        break;
                    }
                    Pointer = (Value >> 8) & 0xFC;
                }

                Secondary = ++PcieNextBus;
                PcieFunctionWrite(Bus, Device, Function, PCI_BUS_NUMBERS, (0xFF << 16) | (Secondary << 8) | Bus);
                PcieNextMemory = (PcieNextMemory + 0xFFFFF) & ~0xFFFFFUL;
                Base = PcieNextMemory;
                PcieScanBus(Secondary, PinOffset + Device, Upstream);
                PcieNextMemory = (PcieNextMemory + 0xFFFFF) & ~0xFFFFFUL;
                PcieFunctionWrite(Bus, Device, Function, PCI_BUS_NUMBERS, (PcieNextBus << 16) | (Secondary << 8) | Bus);
                PcieFunctionWrite(Bus, Device, Function, PCI_IO_WINDOW,
                                  (PcieFunctionRead(Bus, Device, Function, PCI_IO_WINDOW) & 0xFFFF0000) | 0x00F0);
                PcieFunctionWrite(Bus, Device, Function, PCI_PREFETCH_WINDOW, 0x0000FFF0);
                if (PcieNextMemory > Base) {
                    PcieFunctionWrite(Bus, Device, Function, PCI_MEMORY_WINDOW,
                                      ((PcieNextMemory - 0x100000) & 0xFFF00000) | ((Base >> 16) & 0xFFF0));
                } else {
                    PcieFunctionWrite(Bus, Device, Function, PCI_MEMORY_WINDOW, 0x0000FFF0);
                }

                PcieFunctionWrite(Bus, Device, Function, PCI_COMMAND,
                                  (PcieFunctionRead(Bus, Device, Function, PCI_COMMAND) & ~0x400) |
                                  COMMAND_MEMORY | COMMAND_MASTER);
                FwPrint("PCIe1: %lu.%lu.%lu %04lx:%04lx bridge to bus %lu-%lu, window %08lx-%08lx\r\n", Bus, Device,
                        Function, Id & 0xFFFF, Id >> 16, Secondary, PcieNextBus, Base, PcieNextMemory);
                continue;
            }

            //
            // A device: its memory ranges out of the window, each at a
            // multiple of its size (64 bits wide where the function has it
            // so: the high half 0); ranges of I/O ports are left, the bus has
            // no I/O space. Interrupts by the pin, memory and bus master on.
            //

            for (Index = 0; Index < 6; Index += 1) {
                Bar = PcieFunctionRead(Bus, Device, Function, PCI_BAR0 + 4 * Index);
                PcieFunctionWrite(Bus, Device, Function, PCI_BAR0 + 4 * Index, 0xFFFFFFFF);
                Size = PcieFunctionRead(Bus, Device, Function, PCI_BAR0 + 4 * Index);
                PcieFunctionWrite(Bus, Device, Function, PCI_BAR0 + 4 * Index, 0);
                if ((Size & 1) || (Size & ~0xFUL) == 0) {
                    continue;
                }

                Size = ~(Size & ~0xFUL) + 1;
                if (Size < 0x1000) {
                    Size = 0x1000;
                }

                Base = (PcieNextMemory + Size - 1) & ~(Size - 1);
                if (Base < PcieNextMemory || Base >= PCIE1_OUTBOUND_END || Size > PCIE1_OUTBOUND_END - Base) {
                    FwPrint("PCIe1: %lu.%lu.%lu range %lu of %lu KB has no room in the window\r\n", Bus, Device,
                            Function, Index, Size / 1024);
                } else {
                    PcieFunctionWrite(Bus, Device, Function, PCI_BAR0 + 4 * Index, Base);
                    PcieNextMemory = Base + Size;
                    if (Index == 0 && Class == CLASS_NVME && FwPcieNvmeRegisters == 0) {
                        FwPcieNvmeRegisters = Base;
                    }
                }

                if ((Bar & 6) == 4 && Index < 5) {
                    Index += 1;
                    PcieFunctionWrite(Bus, Device, Function, PCI_BAR0 + 4 * Index, 0);
                }
            }

            Value = PcieFunctionRead(Bus, Device, Function, PCI_INTERRUPT);
            Pin = (Value >> 8) & 0xFF;
            if (Pin >= 1 && Pin <= 4) {
                Pin = (Pin - 1 + Device + PinOffset) & 3;
                PcieFunctionWrite(Bus, Device, Function, PCI_INTERRUPT, (Value & ~0xFF) | (PCIE1_INTA_VECTOR + Pin));
            } else {
                Pin = 4;
            }

            PcieFunctionWrite(Bus, Device, Function, PCI_COMMAND,
                              (PcieFunctionRead(Bus, Device, Function, PCI_COMMAND) & ~0x400) |
                              COMMAND_MEMORY | COMMAND_MASTER);
            FwPrint("PCIe1: %lu.%lu.%lu %04lx:%04lx class %06lx%s, interrupt %lu\r\n", Bus, Device, Function,
                    Id & 0xFFFF, Id >> 16, Class, Class == CLASS_NVME ? " (NVMe)" : "",
                    (Pin <= 3) ? (ULONG)(PCIE1_INTA_VECTOR + Pin) : 0);
        }
    }
}

BOOLEAN
PcieInitializeExternal(VOID)
{
    static const USHORT Pll[][2] = {
        {MDIO_SET_ADDRESS, 0x1600}, {0x16, 0x50B9}, {0x17, 0xBDA1},
        {0x18, 0x0094}, {0x19, 0x97B4}, {0x1B, 0x5030},
        {0x1C, 0x5030}, {0x1E, 0x0007}
    };
    ULONG Index, Value, Start, Id, Class;
    BOOLEAN Found = FALSE;

    if (!FwBcm2712) {
        return FALSE;
    }

    PcieExternal = FW_PI5_PCIE1;
    if (!FwProbeRead(PCIE_BASE + MISC_PCIE_STATUS, &Value)) {
        FwPrint("PCIe1: no root complex\r\n");
        goto Done;
    }

    RP1_RESET = PCIE1_RESET_BIT;
    FwStallExecution(100);
    RP1_RELEASE = PCIE1_RESET_BIT;
    PCIE(0x4304) &= ~HARD_DEBUG_SERDES_IDDQ;
    FwStallExecution(100);
    for (Index = 0; Index < sizeof(Pll) / sizeof(Pll[0]); Index++) {
        Value = Pll[Index][1];
        if (!PcieMdio(MDIO_WRITE, Pll[Index][0], &Value)) {
            FwPrint("PCIe1: PHY timeout %lu\r\n", Index);
            goto Done;
        }
    }
    FwStallExecution(100);
    PCIE(0x184C) = (PCIE(0x184C) & ~0xFF) | 0x12;

    PCIE(MISC_CTRL) = (PCIE(MISC_CTRL) & ~(MISC_CTRL_MAX_BURST_MASK | MISC_CTRL_SCB0_SIZE_MASK)) |
        MISC_CTRL_SCB_ACCESS_EN | MISC_CTRL_CFG_READ_UR_MODE | 0x100480 |
        (PCIE1_INBOUND_SIZE << MISC_CTRL_SCB0_SIZE_SHIFT);
    PCIE(MISC_RC_BAR1_CONFIG_LO) &= ~BAR_SIZE_MASK;
    PCIE(MISC_RC_BAR3_CONFIG_LO) &= ~BAR_SIZE_MASK;
    PCIE(MISC_RC_BAR2_CONFIG_LO) = PCIE1_INBOUND_SIZE;
    PCIE(MISC_RC_BAR2_CONFIG_HI) = 0;
    PCIE(0x40B4) = 1;       // the inbound window is the memory from address 0
    PCIE(0x40B8) = 0;
    PCIE(0x40A4) |= (1 << 13) | (1 << 19);
    PCIE(0x4170) = 0xFFFFFFFF;
    PCIE(0x40A8) = 0x0B2D0000;
    PCIE(0x405C) = 0x0ABA0000;
    PCIE(0x416C) = (PCIE(0x416C) & ~0x80) | 0x3800;
    PCIE(MSI_INTR2_MASK_SET) = 0xFFFFFFFF;
    PCIE(MSI_INTR2_CLR) = 0xFFFFFFFF;

    PCIE(MISC_MEM_WIN0_LO) = PCIE1_OUTBOUND_BUS;
    PCIE(MISC_MEM_WIN0_HI) = 0;
    PCIE(MISC_MEM_WIN0_BASE_LIMIT) = ((PCIE1_OUTBOUND_LIMIT_MB & 0xFFF) << 20) | ((PCIE1_OUTBOUND_BASE_MB & 0xFFF) << 4);
    PCIE(MISC_MEM_WIN0_BASE_HI) = PCIE1_OUTBOUND_BASE_MB >> 12;
    PCIE(MISC_MEM_WIN0_LIMIT_HI) = PCIE1_OUTBOUND_LIMIT_MB >> 12;
    PCIE(RC_CFG_PRIV1_ID_VAL3) = (PCIE(RC_CFG_PRIV1_ID_VAL3) & ~CLASS_CODE_MASK) | CLASS_BRIDGE_PCI;
    PCIE(RC_CFG_VENDOR_SPECIFIC_REG1) &= ~ENDIAN_MODE_BAR2_MASK;
    PCIE(RC_CFG_PRIV1_LINK_CAPABILITY) &= ~LINK_CAPABILITY_ASPM;
    PCIE(PCIE2_CTRL) |= PCIE2_PERSTB;

    //
    // A drive needs a moment after its reset ends; a connector with nothing
    // on it costs a start a third of a second.
    //

    FwStallExecution(100000);
    Start = FwGetMicroseconds();
    while ((PCIE(MISC_PCIE_STATUS) & PCIE2_STATUS) != PCIE2_STATUS) {
        if (FwGetMicroseconds() - Start >= 200000) {
            FwPrint("PCIe1: nothing on the connector (%08lx)\r\n", PCIE(MISC_PCIE_STATUS));
            goto Done;
        }
        FwStallExecution(5000);
    }

    PcieConfigWrite(0, PCI_BUS_NUMBERS, 0x10100);
    PcieConfigWrite(0, PCI_IO_WINDOW, 0xF0);
    PcieConfigWrite(0, PCI_MEMORY_WINDOW, (PCIE1_OUTBOUND_BUS >> 16) | (PCIE1_OUTBOUND_BUS + 0x03F00000));
    PcieConfigWrite(0, PCI_PREFETCH_WINDOW, 0xFFF0);
    PcieConfigWrite(0, PCI_COMMAND, PcieConfigRead(0, PCI_COMMAND) | COMMAND_MEMORY | COMMAND_MASTER);

    Id = PcieConfigRead(1, PCI_ID);
    Class = PcieConfigRead(1, PCI_CLASS) >> 8;
    if (Id == 0xFFFFFFFF || Id == 0) {
        FwPrint("PCIe1: the link is up and no device answers\r\n");
        goto Done;
    }

    //
    // What is on the connector: one device (a drive), or a switch with
    // devices behind its ports (a board with a drive and a network chip).
    // Windows XP gives a bridge no bus numbers and no window that its
    // firmware has not, so every bridge and every function is set up here:
    // bus numbers in the order found, memory ranges out of the window,
    // interrupts by the pin as it arrives at the connector.
    //

    PcieNextBus = 1;
    PcieNextMemory = PCIE1_OUTBOUND_BUS;
    FwPcieNvmeRegisters = 0;
    PcieExternalFunctions = 0;
    PcieConfigWrite(0, PCI_BUS_NUMBERS, 0xFF0100);     // every bus passes while they are numbered
    PcieScanBus(1, 0, FALSE);
    PcieConfigWrite(0, PCI_BUS_NUMBERS, (PcieNextBus << 16) | 0x0100);
    FwPcieExternalPresent = (BOOLEAN)(PcieExternalFunctions != 0);
    FwPcieExternalClass = Class;
    Found = FwPcieExternalPresent;
    FwPrint("PCIe1: %lu function%s on %lu bus%s, %lu KB of the window used\r\n", PcieExternalFunctions,
            PcieExternalFunctions == 1 ? "" : "s", PcieNextBus, PcieNextBus == 1 ? "" : "es",
            (PcieNextMemory - PCIE1_OUTBOUND_BUS) / 1024);

Done:
    PcieExternal = 0;
    return Found;
}

#endif
