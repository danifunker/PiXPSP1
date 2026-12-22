/*
 * A small model of the Raspberry Pi RP1 south bridge for the Raspberry Pi 5
 * machine of swva's rpi5_machine (QEMU 11.1): the PCI function behind PCIe2
 * with its three memory BARs, SYSINFO, the Ethernet controller (QEMU's
 * cadence_gem) and the two USB hosts (QEMU's xHCI, as the DWC3 cores are in
 * host mode). Enough for the PiXP firmware and drivers, which poll: no
 * interrupt is delivered (the MSI-X configuration is not modelled), and the
 * clocks, the pins and every other peripheral read as zero.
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

struct PixpRp1State {
    PCIDevice parent_obj;
    MemoryRegion cfg;
    MemoryRegion periph;
    MemoryRegion sram;
    CadenceGEMState gem;
    XHCISysbusState usb[2];
    uint32_t scratch[0x100];
};

static uint64_t pixp_rp1_read(void *opaque, hwaddr addr, unsigned size)
{
    return addr == 0 ? RP1_SYSINFO_CHIP_ID : 0;
}

static void pixp_rp1_write(void *opaque, hwaddr addr, uint64_t v, unsigned size)
{
}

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

    memory_region_init_io(&s->cfg, OBJECT(s), &pixp_rp1_ops, s, "rp1.cfg", 16 * KiB);
    memory_region_init_io(&s->periph, OBJECT(s), &pixp_rp1_ops, s, "rp1.periph", 4 * MiB);
    memory_region_init_ram(&s->sram, OBJECT(s), "rp1.sram", 64 * KiB, &error_fatal);
    pci_register_bar(pdev, 0, PCI_BASE_ADDRESS_SPACE_MEMORY, &s->cfg);
    pci_register_bar(pdev, 1, PCI_BASE_ADDRESS_SPACE_MEMORY, &s->periph);
    pci_register_bar(pdev, 2, PCI_BASE_ADDRESS_SPACE_MEMORY, &s->sram);

    qdev_prop_set_uint8(DEVICE(&s->gem), "phy-addr", 1);
    object_property_set_link(OBJECT(&s->gem), "dma", dma, &error_abort);
    if (!sysbus_realize(SYS_BUS_DEVICE(&s->gem), errp)) {
        return;
    }
    memory_region_add_subregion(&s->periph, RP1_ETH,
                                sysbus_mmio_get_region(SYS_BUS_DEVICE(&s->gem), 0));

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
