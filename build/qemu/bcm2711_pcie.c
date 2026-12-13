/*
 * The PCI Express root complex of the BCM2711 (Raspberry Pi 4), as far as a
 * guest needs it to reach the USB 3 host of the board behind it.
 *
 * Written for the PiXP project (QEMU has no such device through 11.1.1; the
 * file goes to hw/arm/ of the QEMU tree, see build/qemu/README).
 *
 * What is here:
 *   - the registers at 0xFD500000: the configuration space of the bridge
 *     (bus 0) in the first page, the indexed window to the configuration
 *     space of the buses behind it (EXT_CFG_INDEX at 0x9000, EXT_CFG_DATA at
 *     0x8000), the link status (up once PERST is released), the MDIO bus of
 *     the PHY (always done, the spread spectrum clock locked); everything
 *     else reads back what was written;
 *   - one outbound memory window, 64 MB at 0x6_00000000 of the processor,
 *     at the bus address the guest writes to MISC_MEM_WIN0_LO (0xF8000000
 *     until then);
 *   - INTA to INTD of the link as four interrupt lines (GIC SPI 143 to 146);
 *   - bus master access of the devices to the memory of the system at the
 *     same addresses (the inbound window is not looked at).
 *
 * What is not: MSI, the I/O window, the registers of the link's speed and
 * state, power management, reset of the devices by PERST.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qemu/osdep.h"
#include "qapi/error.h"
#include "qemu/module.h"
#include "qemu/log.h"
#include "qemu/units.h"
#include "hw/core/irq.h"
#include "hw/core/sysbus.h"
#include "hw/pci/pci.h"
#include "hw/core/qdev-properties.h"
#include "hw/pci/pci_bus.h"
#include "hw/pci/pci_device.h"
#include "hw/pci/pci_host.h"
#include "hw/pci/pci_bridge.h"
#include "qom/object.h"

#define TYPE_BCM2711_PCIE "bcm2711-pcie"
OBJECT_DECLARE_SIMPLE_TYPE(BCM2711PcieState, BCM2711_PCIE)

#define BCM2711_PCIE_REGS_SIZE      0x9400
#define BCM2711_PCIE_WINDOW_SIZE    (64 * MiB)
#define BCM2711_PCIE_WINDOW_BUS     0xF8000000u

#define RC_DL_MDIO_ADDR             0x1100
#define RC_DL_MDIO_WR_DATA          0x1104
#define RC_DL_MDIO_RD_DATA          0x1108
#define MISC_MEM_WIN0_LO            0x400C
#define MISC_PCIE_STATUS            0x4068
#define MISC_REVISION               0x406C
#define EXT_CFG_DATA                0x8000
#define EXT_CFG_INDEX               0x9000
#define RGR1_SW_INIT_1              0x9210

#define SW_INIT_PERST               0x00000001
#define STATUS_PHYLINKUP            0x00000010
#define STATUS_DL_ACTIVE            0x00000020
#define STATUS_PORT_RC              0x00000080
#define MDIO_DONE                   0x80000000u
#define MDIO_SSC_LOCKED             0x00000C00

struct BCM2711PcieState {
    PCIHostState parent_obj;

    MemoryRegion regs;
    MemoryRegion pci_mmio;
    MemoryRegion pci_io;
    MemoryRegion window;
    qemu_irq irq[4];
    PCIDevice *bridge;
    uint32_t reg[BCM2711_PCIE_REGS_SIZE / 4];
};

static PCIDevice *bcm2711_pcie_find(BCM2711PcieState *s, uint32_t index)
{
    PCIBus *root = PCI_HOST_BRIDGE(s)->bus;
    int bus = (index >> 20) & 0xFF;
    int devfn = (index >> 12) & 0xFF;

    /* one device at each end of the link */
    if (bus == 0 && devfn != 0) {
        return NULL;
    }
    return pci_find_device(root, bus, devfn);
}

static uint64_t bcm2711_pcie_read(void *opaque, hwaddr addr, unsigned size)
{
    BCM2711PcieState *s = opaque;
    PCIDevice *dev;

    if (addr < 0x100) {
        return pci_host_config_read_common(s->bridge, addr,
                                           pci_config_size(s->bridge), size);
    }
    if (addr >= EXT_CFG_DATA && addr < EXT_CFG_DATA + 0x1000) {
        dev = bcm2711_pcie_find(s, s->reg[EXT_CFG_INDEX / 4]);
        if (dev == NULL || (addr - EXT_CFG_DATA) >= pci_config_size(dev)) {
            return extract64(UINT64_MAX, 0, size * 8);
        }
        return pci_host_config_read_common(dev, addr - EXT_CFG_DATA,
                                           pci_config_size(dev), size);
    }

    switch (addr & ~3) {
    case MISC_PCIE_STATUS:
        return STATUS_PORT_RC |
               ((s->reg[RGR1_SW_INIT_1 / 4] & SW_INIT_PERST) ? 0 :
                STATUS_PHYLINKUP | STATUS_DL_ACTIVE);
    case MISC_REVISION:
        return 0x0304;
    case RC_DL_MDIO_WR_DATA:
        return s->reg[addr / 4] & ~MDIO_DONE;
    case RC_DL_MDIO_RD_DATA:
        return MDIO_DONE | MDIO_SSC_LOCKED;
    default:
        return s->reg[addr / 4] >> ((addr & 3) * 8);
    }
}

static void bcm2711_pcie_write(void *opaque, hwaddr addr, uint64_t value,
                               unsigned size)
{
    BCM2711PcieState *s = opaque;
    PCIDevice *dev;

    if (addr < 0x100) {
        pci_host_config_write_common(s->bridge, addr,
                                     pci_config_size(s->bridge), value, size);
        return;
    }
    if (addr >= EXT_CFG_DATA && addr < EXT_CFG_DATA + 0x1000) {
        dev = bcm2711_pcie_find(s, s->reg[EXT_CFG_INDEX / 4]);
        if (dev != NULL && (addr - EXT_CFG_DATA) < pci_config_size(dev)) {
            pci_host_config_write_common(dev, addr - EXT_CFG_DATA,
                                         pci_config_size(dev), value, size);
        }
        return;
    }
    if (size != 4) {
        qemu_log_mask(LOG_UNIMP, "bcm2711-pcie: write of %u bytes at 0x%"
                      HWADDR_PRIx "\n", size, addr);
        return;
    }
    s->reg[addr / 4] = value;
    if (addr == MISC_MEM_WIN0_LO) {
        memory_region_set_alias_offset(&s->window, value & ~0xFFFFFu);
    }
}

static const MemoryRegionOps bcm2711_pcie_ops = {
    .read = bcm2711_pcie_read,
    .write = bcm2711_pcie_write,
    .endianness = DEVICE_LITTLE_ENDIAN,
    .valid.min_access_size = 1,
    .valid.max_access_size = 4,
    .impl.min_access_size = 1,
    .impl.max_access_size = 4,
};

static void bcm2711_pcie_set_irq(void *opaque, int irq_num, int level)
{
    BCM2711PcieState *s = opaque;

    qemu_set_irq(s->irq[irq_num], level);
}

static int bcm2711_pcie_map_irq(PCIDevice *pci_dev, int pin)
{
    return pin;
}

static void bcm2711_pcie_reset(DeviceState *dev)
{
    BCM2711PcieState *s = BCM2711_PCIE(dev);

    memset(s->reg, 0, sizeof(s->reg));
    s->reg[RGR1_SW_INIT_1 / 4] = 0x3;
    memory_region_set_alias_offset(&s->window, BCM2711_PCIE_WINDOW_BUS);
}

static void bcm2711_pcie_realize(DeviceState *dev, Error **errp)
{
    BCM2711PcieState *s = BCM2711_PCIE(dev);
    PCIHostState *pci = PCI_HOST_BRIDGE(dev);
    SysBusDevice *sbd = SYS_BUS_DEVICE(dev);
    int i;

    memory_region_init_io(&s->regs, OBJECT(s), &bcm2711_pcie_ops, s,
                          "bcm2711-pcie", BCM2711_PCIE_REGS_SIZE);
    memory_region_init(&s->pci_mmio, OBJECT(s), "bcm2711-pcie-mmio",
                       4 * GiB);
    memory_region_init(&s->pci_io, OBJECT(s), "bcm2711-pcie-io", 64 * KiB);
    memory_region_init_alias(&s->window, OBJECT(s), "bcm2711-pcie-window",
                             &s->pci_mmio, BCM2711_PCIE_WINDOW_BUS,
                             BCM2711_PCIE_WINDOW_SIZE);
    sysbus_init_mmio(sbd, &s->regs);
    sysbus_init_mmio(sbd, &s->window);
    for (i = 0; i < 4; i++) {
        sysbus_init_irq(sbd, &s->irq[i]);
    }

    pci->bus = pci_register_root_bus(dev, "pcie.0", bcm2711_pcie_set_irq,
                                     bcm2711_pcie_map_irq, s, &s->pci_mmio,
                                     &s->pci_io, 0, 4, TYPE_PCIE_BUS);

    /* the bridge of the root complex: the link is its secondary bus */
    s->bridge = pci_new(PCI_DEVFN(0, 0), "pcie-root-port");
    qdev_prop_set_uint8(DEVICE(s->bridge), "chassis", 1);
    pci_bridge_map_irq(PCI_BRIDGE(s->bridge), "pcie.1",
                       pci_swizzle_map_irq_fn);
    pci_realize_and_unref(s->bridge, pci->bus, &error_fatal);
}

static void bcm2711_pcie_class_init(ObjectClass *oc, const void *data)
{
    DeviceClass *dc = DEVICE_CLASS(oc);

    dc->realize = bcm2711_pcie_realize;
    device_class_set_legacy_reset(dc, bcm2711_pcie_reset);
    dc->user_creatable = false;
    set_bit(DEVICE_CATEGORY_BRIDGE, dc->categories);
}

static const TypeInfo bcm2711_pcie_info = {
    .name          = TYPE_BCM2711_PCIE,
    .parent        = TYPE_PCI_HOST_BRIDGE,
    .instance_size = sizeof(BCM2711PcieState),
    .class_init    = bcm2711_pcie_class_init,
};

static void bcm2711_pcie_register_types(void)
{
    type_register_static(&bcm2711_pcie_info);
}

type_init(bcm2711_pcie_register_types)
