/*
 * A small model of the Raspberry Pi RP1 south bridge for the Raspberry Pi 5
 * machine of swva's rpi5_machine (QEMU 11.1): the PCI function behind PCIe2
 * with its three memory BARs, SYSINFO, the Ethernet controller (QEMU's
 * cadence_gem) and the two USB hosts (QEMU's xHCI, as the DWC3 cores are in
 * host mode). Of the interrupts only the Ethernet controller's is delivered:
 * MSI-X vector 6, through the MSIX_CFG register of the vector (enable, and
 * the acknowledge of a level interrupt: no second message until IACK is
 * written, one more then if the line is still high). The USB hosts are
 * polled; the clocks, the pins and every other peripheral read as zero.
 *
 *   -device pixp-rp1,bus=pcie2.0,netdev=n0 -netdev user,id=n0
 *   -device usb-kbd,bus=rp1-usb0.0
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qemu/osdep.h"
#include "qemu/units.h"
#include "qapi/error.h"
#include "hw/pci/pci_device.h"
#include "hw/pci/msix.h"
#include "hw/core/irq.h"
#include "hw/net/cadence_gem.h"
#include "hw/usb/hcd-xhci-sysbus.h"
#include "hw/core/qdev-properties.h"
#include "hw/core/sysbus.h"
#include "qom/object.h"

#define TYPE_PIXP_RP1 "pixp-rp1"
OBJECT_DECLARE_SIMPLE_TYPE(PixpRp1State, PIXP_RP1)

#define RP1_SYSINFO_CHIP_ID 0x20001927
#define RP1_ETH             0x100000
#define RP1_USB0            0x200000
#define RP1_USB1            0x300000
#define RP1_MSIX_CFG        0x108008        /* + 4 * vector; set at +0x800, clear at +0xc00 */
#define RP1_VECTORS         61
#define RP1_INT_ETH         6
#define MSIX_CFG_ENABLE     1
#define MSIX_CFG_IACK       4
#define MSIX_CFG_IACK_EN    8

struct PixpRp1State {
    PCIDevice parent_obj;
    MemoryRegion cfg;
    MemoryRegion periph;
    MemoryRegion sram;
    CadenceGEMState gem;
    XHCISysbusState usb[2];
    uint32_t msix_cfg[64];
    bool eth_level;
    bool eth_sent;
};

static void pixp_rp1_eth_update(PixpRp1State *s)
{
    uint32_t cfg = s->msix_cfg[RP1_INT_ETH];

    if (!s->eth_level) {
        if (!(cfg & MSIX_CFG_IACK_EN)) {
            s->eth_sent = false;
        }
        return;
    }
    if ((cfg & MSIX_CFG_ENABLE) && !s->eth_sent) {
        s->eth_sent = true;
        msix_notify(PCI_DEVICE(s), RP1_INT_ETH);
    }
}

static void pixp_rp1_eth_irq(void *opaque, int n, int level)
{
    PixpRp1State *s = opaque;

    s->eth_level = level;
    pixp_rp1_eth_update(s);
}

static uint64_t pixp_rp1_read(void *opaque, hwaddr addr, unsigned size)
{
    PixpRp1State *s = opaque;

    if (addr >= RP1_MSIX_CFG && addr < RP1_MSIX_CFG + 4 * 64) {
        return s->msix_cfg[(addr - RP1_MSIX_CFG) / 4];
    }
    return addr == 0 ? RP1_SYSINFO_CHIP_ID : 0;
}

static void pixp_rp1_write(void *opaque, hwaddr addr, uint64_t v, unsigned size)
{
    PixpRp1State *s = opaque;
    hwaddr reg = addr & ~0xc00ULL;
    unsigned mode = (addr >> 10) & 3;       /* 0 write, 2 set, 3 clear */
    uint32_t *cfg;

    if (reg < RP1_MSIX_CFG || reg >= RP1_MSIX_CFG + 4 * 64) {
        return;
    }
    cfg = &s->msix_cfg[(reg - RP1_MSIX_CFG) / 4];
    if (mode != 3 && (v & MSIX_CFG_IACK) && cfg == &s->msix_cfg[RP1_INT_ETH]) {
        s->eth_sent = false;
    }
    v &= ~MSIX_CFG_IACK;
    *cfg = mode == 2 ? *cfg | v : mode == 3 ? *cfg & ~v : v;
    pixp_rp1_eth_update(s);
}

static uint64_t pixp_rp1_cfg_read(void *opaque, hwaddr addr, unsigned size)
{
    return 0;
}

static void pixp_rp1_cfg_write(void *opaque, hwaddr addr, uint64_t v, unsigned size)
{
}

static const MemoryRegionOps pixp_rp1_cfg_ops = {
    .read = pixp_rp1_cfg_read,
    .write = pixp_rp1_cfg_write,
    .endianness = DEVICE_LITTLE_ENDIAN,
};

static const MemoryRegionOps pixp_rp1_ops = {
    .read = pixp_rp1_read,
    .write = pixp_rp1_write,
    .endianness = DEVICE_LITTLE_ENDIAN,
    .valid = { .min_access_size = 4, .max_access_size = 4 },
};

static void pixp_rp1_realize(PCIDevice *pdev, Error **errp)
{
    PixpRp1State *s = PIXP_RP1(pdev);
    Object *dma = OBJECT(&pdev->bus_master_container_region);

    memory_region_init_io(&s->cfg, OBJECT(s), &pixp_rp1_cfg_ops, s, "rp1.cfg", 64 * KiB);
    memory_region_init_io(&s->periph, OBJECT(s), &pixp_rp1_ops, s, "rp1.periph", 4 * MiB);
    memory_region_init_ram(&s->sram, OBJECT(s), "rp1.sram", 64 * KiB, &error_fatal);
    pci_register_bar(pdev, 0, PCI_BASE_ADDRESS_SPACE_MEMORY, &s->cfg);
    pci_register_bar(pdev, 1, PCI_BASE_ADDRESS_SPACE_MEMORY, &s->periph);
    pci_register_bar(pdev, 2, PCI_BASE_ADDRESS_SPACE_MEMORY, &s->sram);
    if (msix_init(pdev, RP1_VECTORS, &s->cfg, 0, 0, &s->cfg, 0, 0x8000, 0, errp) < 0) {
        return;
    }
    for (int i = 0; i < RP1_VECTORS; i++) {
        msix_vector_use(pdev, i);
    }

    qdev_prop_set_uint8(DEVICE(&s->gem), "phy-addr", 1);
    object_property_set_link(OBJECT(&s->gem), "dma", dma, &error_abort);
    if (!sysbus_realize(SYS_BUS_DEVICE(&s->gem), errp)) {
        return;
    }
    memory_region_add_subregion(&s->periph, RP1_ETH,
                                sysbus_mmio_get_region(SYS_BUS_DEVICE(&s->gem), 0));
    sysbus_connect_irq(SYS_BUS_DEVICE(&s->gem), 0,
                       qemu_allocate_irq(pixp_rp1_eth_irq, s, 0));

    for (int i = 0; i < 2; i++) {
        qdev_prop_set_uint32(DEVICE(&s->usb[i]), "intrs", 1);
        qdev_prop_set_uint32(DEVICE(&s->usb[i]), "slots", 16);
        qdev_prop_set_uint32(DEVICE(&s->usb[i]), "p2", 2);
        qdev_prop_set_uint32(DEVICE(&s->usb[i]), "p3", 1);
        object_property_set_link(OBJECT(&s->usb[i]), "dma", dma, &error_abort);
        if (!sysbus_realize(SYS_BUS_DEVICE(&s->usb[i]), errp)) {
            return;
        }
        memory_region_add_subregion(&s->periph, i ? RP1_USB1 : RP1_USB0,
                                    sysbus_mmio_get_region(SYS_BUS_DEVICE(&s->usb[i]), 0));
    }
}

static void pixp_rp1_init(Object *obj)
{
    PixpRp1State *s = PIXP_RP1(obj);

    object_initialize_child(obj, "gem", &s->gem, TYPE_CADENCE_GEM);
    object_property_add_alias(obj, "netdev", OBJECT(&s->gem), "netdev");
    object_property_add_alias(obj, "mac", OBJECT(&s->gem), "mac");
    object_initialize_child(obj, "usb0", &s->usb[0], TYPE_XHCI_SYSBUS);
    object_initialize_child(obj, "usb1", &s->usb[1], TYPE_XHCI_SYSBUS);
}

static void pixp_rp1_class_init(ObjectClass *klass, const void *data)
{
    PCIDeviceClass *k = PCI_DEVICE_CLASS(klass);
    DeviceClass *dc = DEVICE_CLASS(klass);

    k->realize = pixp_rp1_realize;
    k->vendor_id = 0x1de4;
    k->device_id = 0x0001;
    k->class_id = PCI_CLASS_NETWORK_ETHERNET;
    dc->desc = "Raspberry Pi RP1 (Ethernet and USB only)";
    set_bit(DEVICE_CATEGORY_MISC, dc->categories);
}

static const TypeInfo pixp_rp1_info = {
    .name = TYPE_PIXP_RP1,
    .parent = TYPE_PCI_DEVICE,
    .instance_size = sizeof(PixpRp1State),
    .instance_init = pixp_rp1_init,
    .class_init = pixp_rp1_class_init,
    .interfaces = (const InterfaceInfo[]) {
        { INTERFACE_PCIE_DEVICE },
        { },
    },
};

static void pixp_rp1_register(void)
{
    type_register_static(&pixp_rp1_info);
}

type_init(pixp_rp1_register)
