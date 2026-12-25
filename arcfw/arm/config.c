//
// arcfw/arm/config.c - the ARC firmware configuration tree.
//
// The firmware builds the configuration component tree at initialization, as a
// Jazz firmware loads it from NVRAM (FW/MIPS/JXCONFIG.C), and serves it through the
// GetChild/GetPeer/GetParent/GetData/GetComponent and AddChild/DeleteComponent/
// SaveConfiguration vector entries. The OS Loader copies it into the loader block
// (BlConfigurationInitialize), where KeFindConfigurationEntry walks it.
//
// As on Jazz (FW/MIPS/JZCONFIG.C), the on-board devices sit on an internal bus
// adapter, and the disk controller is a ScsiAdapter child of the root whose
// configuration data describes it to the SCSI port driver:
//   System(arc) -> CentralProcessor(cpu) -> FloatingPointProcessor, caches
//   System(arc) -> MultiFunctionAdapter("BCM283x-Internal Bus") -> DisplayController(video)
//                  -> MonitorPeripheral(monitor)
//   MultiFunctionAdapter -> KeyboardController(key, the USB host) -> KeyboardPeripheral(keyboard)
//   MultiFunctionAdapter -> PointerController(point, the USB host) -> PointerPeripheral(pointer)
//   MultiFunctionAdapter -> NetworkController(net, the GENET of a BCM2711, else a function of the
//                  USB host), if one is found
//   System(arc) -> MultiFunctionAdapter("PCI"), one for each PCI bus (0 and 1), on a BCM2711
//                  whose PCI Express link is up
//   System(arc) -> ScsiAdapter(scsi) -> DiskController(disk) -> DiskPeripheral(rdisk)
// BlGetPathnameFromComponent renders the SD card as "scsi(0)disk(0)rdisk(0)".
//
#include "fwp.h"
#include "fwstring.h"
#include "../../drivers/bcmusb/usbhost.h"
#include "bcmvdeo.h"
#include "bcmethhw.h"
#include "bcmwlanhw.h"
#include "bcmsoundhw.h"
#include <stdio.h>
#include <string.h>
#include <ctype.h>

static CONFIGURATION_COMPONENT_DATA ArcSystemNode;
static CONFIGURATION_COMPONENT_DATA ArcBusNode;
static CONFIGURATION_COMPONENT_DATA ArcScsiNode;
static CONFIGURATION_COMPONENT_DATA ArcControllerNode;
static CONFIGURATION_COMPONENT_DATA ArcDiskNode;
static CONFIGURATION_COMPONENT_DATA ArcVideoNode;
static CONFIGURATION_COMPONENT_DATA ArcMonitorNode;
#ifdef _ARM64_
BOOLEAN FwRp1Ready;
#endif
static CONFIGURATION_COMPONENT_DATA ArcKeyboardControllerNode;
static CONFIGURATION_COMPONENT_DATA ArcKeyboardNode;
static CONFIGURATION_COMPONENT_DATA ArcPointerControllerNode;
static CONFIGURATION_COMPONENT_DATA ArcPointerNode;
static CONFIGURATION_COMPONENT_DATA ArcNetworkNode;
static CONFIGURATION_COMPONENT_DATA ArcWlanNode;
static CONFIGURATION_COMPONENT_DATA ArcAudioNode;

//
// The BCM2836 has four Cortex-A7 cores, the BCM2837 four Cortex-A53 and the
// BCM2711 four Cortex-A72, each
// with split L1 caches and a VFPv4 unit, sharing one L2. As on every ARC machine,
// each processor component carries its floating point and cache components; its
// identifier names the core (the MIDR part number), and a cache's Key encodes its
// geometry (lines per block << 24 | log2 line size << 16 | log2 pages).
//

static CONFIGURATION_COMPONENT_DATA ArcCpuNode[ARC_PROCESSORS];
static CONFIGURATION_COMPONENT_DATA ArcFpuNode[ARC_PROCESSORS];
static CONFIGURATION_COMPONENT_DATA ArcIcacheNode[ARC_PROCESSORS];
static CONFIGURATION_COMPONENT_DATA ArcDcacheNode[ARC_PROCESSORS];
static CONFIGURATION_COMPONENT_DATA ArcL2cacheNode[ARC_PROCESSORS];

static CHAR ArcSystemId[64] = "Raspberry Pi";
static PCHAR ArcCpuId;
static CHAR ArcFpuId[] = "ARM-VFPv4";
static CHAR ArcBusId[24] = "BCM2836-Internal Bus";
static PCHAR ArcScsiId = "BCM2835-EMMC";
static CHAR ArcVideoId[] = BCM_VIDEO_IDENTIFIER;
static CHAR ArcMonitorId[24];
static CHAR ArcUsbId[] = "BCM2835-USB";
static CHAR ArcKeyboardId[] = "USB KEYBOARD";
static CHAR ArcPointerId[] = "USB MOUSE";

//
// The system component describes the board as the VideoCore reports it: its model
// is the identifier, and the configuration data holds the dates and versions of
// this firmware and of the VideoCore's (ARM_SYSTEM_FIRMWARE_DATA). A board
// revision code with bit 23 set holds the model (bits 11:4), its revision (3:0),
// the processor (15:12), the maker (19:16) and the memory size (22:20).
//

static PCHAR BoardNames[] = {
    "Raspberry Pi Model A", "Raspberry Pi Model B", "Raspberry Pi Model A+",
    "Raspberry Pi Model B+", "Raspberry Pi 2 Model B", "Raspberry Pi Alpha",
    "Raspberry Pi Compute Module", NULL, "Raspberry Pi 3 Model B", "Raspberry Pi Zero",
    "Raspberry Pi Compute Module 3", NULL, "Raspberry Pi Zero W", "Raspberry Pi 3 Model B+",
    "Raspberry Pi 3 Model A+", NULL, "Raspberry Pi Compute Module 3+", "Raspberry Pi 4 Model B",
    "Raspberry Pi Zero 2 W", "Raspberry Pi 400", "Raspberry Pi Compute Module 4",
    NULL, NULL, "Raspberry Pi 5 Model B"
};
static PCHAR Processors[] = {"BCM2835", "BCM2836", "BCM2837", "BCM2711", "BCM2712"};
static PCHAR Makers[] = {"Sony UK", "Egoman", "Embest", "Sony Japan", "Embest", "Stadium"};

#define LEAP(y) ((y) % 4 == 0 && ((y) % 100 != 0 || (y) % 400 == 0))
#define FIRMWARE_TIME_2012 1325376000

static struct {
    CM_PARTIAL_RESOURCE_LIST List;
    ARM_SYSTEM_FIRMWARE_DATA Firmware;
} ArcSystemData;

//
// The configuration data of the SD card controller: its registers, the
// VideoCore mailbox through which its clock is asked, its interrupt at
// DEVICE_LEVEL, and the SCSI host identifier, as Jazz describes its SCSI
// controller. The tree is built with the EMMC (the Arasan SDHCI, 0x300000) of
// a BCM2836 or BCM2837, or the EMMC2 of a BCM2711; the boot driver then gives
// the controller it found the card on (FwSetScsiAdapter): the SDHOST
// (0x202000) of a BCM2836 or BCM2837, where the VideoCore boots from, so that
// the EMMC is left to the wireless chip. An interrupt vector is an IRQ number
// of the BCM2835 interrupt controller, or on the BCM2711 an interrupt ID of
// the GIC-400 (VideoCore interrupt n is ID 96 + n).
//

#define EMMC_PHYSICAL_BASE      (PERIPHERAL_BASE + 0x300000)
#define EMMC2_PHYSICAL_BASE     (PERIPHERAL_BASE + 0x340000)
#define EMMC_REGISTERS_SIZE     0x100
#define MAILBOX_PHYSICAL_BASE   (PERIPHERAL_BASE + 0xB880)
#define MAILBOX_SIZE            0x40
#define EMMC_LEVEL              3
#define EMMC_VECTOR             (FwBcm2711 ? 158 : 62)
#define SDHOST_VECTOR           56
#define SCSI_HOST_ID            7

static struct {
    CM_PARTIAL_RESOURCE_LIST List;
    CM_PARTIAL_RESOURCE_DESCRIPTOR More[3];
    CM_SCSI_DEVICE_DATA ScsiData;
} ArcScsiData;

//
// The configuration data of the keyboard and pointer controllers, the USB host
// (the DWC2 OTG core) of the keyboard and the mouse: its registers, its interrupt
// at DEVICE_LEVEL and the VideoCore mailbox through which it is powered, as Jazz
// describes its i8742 to both.
//

#define USB_PHYSICAL_BASE       (PERIPHERAL_BASE + 0x980000)
#define USB_REGISTERS_SIZE      0x10000
#define USB_LEVEL               3
#define USB_VECTOR              (FwBcm2711 ? 105 : 9)

static struct {
    CM_PARTIAL_RESOURCE_LIST List;
    CM_PARTIAL_RESOURCE_DESCRIPTOR More[2];
} ArcUsbData;

//
// The frame buffer the VideoCore allocated (jxdisp.c), described as the display
// controller and its monitor, as Jazz describes its video board.
//

extern BCM_VIDEO_CONFIGURATION_DATA VideoData;
extern MONITOR_CONFIGURATION_DATA MonitorData;

static BCM_VIDEO_CONFIGURATION_DATA ArcVideoData;
static MONITOR_CONFIGURATION_DATA ArcMonitorData;

static PCONFIGURATION_COMPONENT_DATA ArcConfigTree;

static VOID
SetComponent(
    PCONFIGURATION_COMPONENT_DATA Node,
    CONFIGURATION_CLASS Class,
    CONFIGURATION_TYPE Type,
    ULONG Key
    )
{
    Node->Parent = NULL;
    Node->Child = NULL;
    Node->Sibling = NULL;
    Node->ConfigurationData = NULL;
    Node->ComponentEntry.Class = Class;
    Node->ComponentEntry.Type = Type;
    Node->ComponentEntry.Version = 0;
    Node->ComponentEntry.Revision = 0;
    Node->ComponentEntry.Key = Key;
    Node->ComponentEntry.AffinityMask = 0;
    Node->ComponentEntry.ConfigurationDataLength = 0;
    Node->ComponentEntry.IdentifierLength = 0;
    Node->ComponentEntry.Identifier = NULL;
}

static VOID
SetIdentifier(
    PCONFIGURATION_COMPONENT_DATA Node,
    PCHAR Identifier
    )
{
    Node->ComponentEntry.Identifier = Identifier;
    Node->ComponentEntry.IdentifierLength = strlen(Identifier) + 1;
}

static VOID
Link(
    PCONFIGURATION_COMPONENT_DATA Parent,
    PCONFIGURATION_COMPONENT_DATA Child
    )
{
    PCONFIGURATION_COMPONENT_DATA *Last = &Parent->Child;

    while (*Last != NULL) {
        Last = &(*Last)->Sibling;
    }
    *Last = Child;
    Child->Parent = Parent;
}

static VOID
Unlink(
    PCONFIGURATION_COMPONENT_DATA Child
    )
{
    PCONFIGURATION_COMPONENT_DATA *Next = &Child->Parent->Child;

    while (*Next != Child) {
        Next = &(*Next)->Sibling;
    }
    *Next = Child->Sibling;
    Child->Sibling = NULL;
    Child->Parent = NULL;
}

static VOID
SetDescriptor(
    PCM_PARTIAL_RESOURCE_DESCRIPTOR Partial,
    UCHAR Type,
    USHORT Flags
    )
{
    memset(Partial, 0, sizeof(*Partial));
    Partial->Type = Type;
    Partial->ShareDisposition = CmResourceShareDeviceExclusive;
    Partial->Flags = Flags;
}

//
// A date as a PC BIOS keeps it, mm/dd/yy: of a time in seconds since 1970 (the
// VideoCore firmware revision), or of the __DATE__ this firmware was built on.
//

static VOID
FormatTime(
    PCHAR Buffer,
    ULONG Time
    )
{
    static UCHAR MonthDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    ULONG Days = Time / 86400, Year = 1970, Month = 1, Length;

    while (Days >= (Length = 365 + LEAP(Year))) {
        Days -= Length;
        Year += 1;
    }
    while (Days >= (Length = MonthDays[Month - 1] + (Month == 2 ? LEAP(Year) : 0))) {
        Days -= Length;
        Month += 1;
    }
    sprintf(Buffer, "%02lu/%02lu/%02lu", Month, Days + 1, Year % 100);
}

static VOID
FormatBuildDate(
    PCHAR Buffer
    )
{
    static CHAR Date[] = __DATE__, Months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    ULONG Month = 0, Day;

    while (Month < 11 && strncmp(&Months[Month * 3], Date, 3) != 0) {
        Month += 1;
    }
    Day = (Date[4] == ' ' ? 0 : Date[4] - '0') * 10 + Date[5] - '0';
    sprintf(Buffer, "%02lu/%02lu/%c%c", Month + 1, Day, Date[9], Date[10]);
}

//
// Build the system component's identifier and configuration data and return
// the length of the data.
//

static ULONG
MakeSystemData(
    VOID
    )
{
    PARM_SYSTEM_FIRMWARE_DATA Data = &ArcSystemData.Firmware;
    PCHAR Version = Data->SystemFirmwareVersion;
    ULONG Revision = MailboxGetBoardRevision();
    ULONG Firmware = MailboxGetFirmwareRevision();
    ULONG Type = (Revision >> 4) & 0xff, Processor = (Revision >> 12) & 0xf;
    ULONG Maker = (Revision >> 16) & 0xf, Memory = 256 << ((Revision >> 20) & 7);

    memset(&ArcSystemData, 0, sizeof(ArcSystemData));
    ArcSystemData.List.Version = ARC_VERSION;
    ArcSystemData.List.Revision = ARC_REVISION;
    ArcSystemData.List.Count = 1;
    SetDescriptor(&ArcSystemData.List.PartialDescriptors[0], CmResourceTypeDeviceSpecific, 0);
    ArcSystemData.List.PartialDescriptors[0].u.DeviceSpecificData.DataSize = sizeof(*Data);

    if ((Revision & (1 << 23)) != 0 && Processor < sizeof(Processors) / sizeof(Processors[0])) {
        sprintf(ArcBusId, "%s-Internal Bus", Processors[Processor]);
    }

    if ((Revision & (1 << 23)) != 0 && Type < sizeof(BoardNames) / sizeof(BoardNames[0]) &&
        BoardNames[Type] != NULL) {
        sprintf(ArcSystemId, "%s v1.%lu", BoardNames[Type], Revision & 0xf);
        Version += sprintf(Version, "%s", ArcSystemId) + 1;
        Version += sprintf(Version, "%s, %lu %s, %s",
                           Processor < sizeof(Processors) / sizeof(Processors[0]) ? Processors[Processor] : "BCM",
                           Memory >= 1024 ? Memory / 1024 : Memory, Memory >= 1024 ? "GB" : "MB",
                           Maker < 6 ? Makers[Maker] : "") + 1;
    } else {
        Version += sprintf(Version, "%s", ArcSystemId) + 1;
    }
    sprintf(Version, "%s", FW_TITLE_MSG);
    FormatBuildDate(Data->SystemFirmwareDate);

    sprintf(Data->VideoFirmwareVersion, "%s firmware %08lX",
            Processor == 3 ? "VideoCore VI" : "VideoCore IV", Firmware);
    if (Firmware >= FIRMWARE_TIME_2012) {
        FormatTime(Data->VideoFirmwareDate, Firmware);
    }

    return sizeof(ArcSystemData);
}

//
// Build the SD card controller's configuration data and return its length.
//

static ULONG
MakeScsiData(
    VOID
    )
{
    PCM_PARTIAL_RESOURCE_DESCRIPTOR Partial = ArcScsiData.List.PartialDescriptors;

    ArcScsiData.List.Version = ARC_VERSION;
    ArcScsiData.List.Revision = ARC_REVISION;
    ArcScsiData.List.Count = 4;

    SetDescriptor(&Partial[0], CmResourceTypeInterrupt, CM_RESOURCE_INTERRUPT_LEVEL_SENSITIVE);
    Partial[0].u.Interrupt.Level = EMMC_LEVEL;
    Partial[0].u.Interrupt.Vector = EMMC_VECTOR;

    //
    // The EMMC and the EMMC2 of a BCM2711 interrupt on one line of the GIC (SPI 126):
    // the card on the EMMC2 and the wireless chip on the EMMC share it, so it is
    // shared, or NT's arbiter gives it to one of the two devices and leaves
    // the other unstarted (the card's adapter, STOP 7B on a Pi 4 with wireless).
    //

    if (FwBcm2711) {
        Partial[0].ShareDisposition = CmResourceShareShared;
    }

    SetDescriptor(&Partial[1], CmResourceTypeMemory, CM_RESOURCE_MEMORY_READ_WRITE);
    Partial[1].u.Memory.Start.LowPart = FwBcm2711 ? EMMC2_PHYSICAL_BASE : EMMC_PHYSICAL_BASE;
    Partial[1].u.Memory.Length = EMMC_REGISTERS_SIZE;

    SetDescriptor(&Partial[2], CmResourceTypeMemory, CM_RESOURCE_MEMORY_READ_WRITE);
    Partial[2].u.Memory.Start.LowPart = MAILBOX_PHYSICAL_BASE;
    Partial[2].u.Memory.Length = MAILBOX_SIZE;

#ifdef _ARM64_
    if (FwBcm2712) {
        Partial[0].u.Interrupt.Vector = FW_PI5_SD_IRQ;
        Partial[1].u.Memory.Start.QuadPart = FW_PI5_SD;
        Partial[1].u.Memory.Length = 0x600; // host and cfg
        Partial[2].u.Memory.Start.QuadPart = FW_PI5_MAILBOX;
    }
#endif
    SetDescriptor(&Partial[3], CmResourceTypeDeviceSpecific, 0);
    Partial[3].u.DeviceSpecificData.DataSize = sizeof(CM_SCSI_DEVICE_DATA);
    ArcScsiData.ScsiData.Version = ARC_VERSION;
    ArcScsiData.ScsiData.Revision = ARC_REVISION;
    ArcScsiData.ScsiData.HostIdentifier = SCSI_HOST_ID;

    return sizeof(CM_PARTIAL_RESOURCE_LIST) + 3 * sizeof(CM_PARTIAL_RESOURCE_DESCRIPTOR) +
           sizeof(CM_SCSI_DEVICE_DATA);
}

//
// Give the SCSI adapter the controller the boot driver found the card on
// (sdcard.c): its registers, its interrupt and its identifier, by which the
// miniport (bcmemmc) tells the controllers apart.
//

VOID
FwSetScsiAdapter(
    IN ULONG_PTR PhysicalBase,
    IN SD_CONTROLLER Controller
    )
{
    ArcScsiData.List.PartialDescriptors[1].u.Memory.Start.QuadPart = PhysicalBase;
    if (FwBcm2712) {
        return;
    }
    ArcScsiData.List.PartialDescriptors[0].u.Interrupt.Vector =
        Controller == SdControllerSdhost ? SDHOST_VECTOR : EMMC_VECTOR;
    ArcScsiId = Controller == SdControllerEmmc2 ? "BCM2711-EMMC2" :
                Controller == SdControllerSdhost ? "BCM2835-SDHOST" : "BCM2835-EMMC";
    SetIdentifier(&ArcScsiNode, ArcScsiId);
}

//
// Build the keyboard and pointer controllers and the keyboard and mouse
// components.
//

static VOID
MakeInputNodes(
    VOID
    )
{
    PCM_PARTIAL_RESOURCE_DESCRIPTOR Partial = ArcUsbData.List.PartialDescriptors;

    ArcUsbData.List.Version = ARC_VERSION;
    ArcUsbData.List.Revision = ARC_REVISION;
#ifdef _ARM64_
    if (FwBcm2712) {
        ArcUsbData.List.Count = 2;
        SetDescriptor(&Partial[0], CmResourceTypeMemory, CM_RESOURCE_MEMORY_READ_WRITE);
        Partial[0].u.Memory.Start.QuadPart = RP1_USB0;
        Partial[0].u.Memory.Length = RP1_USB_SIZE;
        Partial[1] = Partial[0];
        Partial[1].u.Memory.Start.QuadPart = RP1_USB1;
    } else
#endif
    {
        ArcUsbData.List.Count = 3;

        SetDescriptor(&Partial[0], CmResourceTypeInterrupt, CM_RESOURCE_INTERRUPT_LEVEL_SENSITIVE);
        Partial[0].u.Interrupt.Level = USB_LEVEL;
        Partial[0].u.Interrupt.Vector = USB_VECTOR;

        SetDescriptor(&Partial[1], CmResourceTypeMemory, CM_RESOURCE_MEMORY_READ_WRITE);
        Partial[1].u.Memory.Start.LowPart = USB_PHYSICAL_BASE;
        Partial[1].u.Memory.Length = USB_REGISTERS_SIZE;

        SetDescriptor(&Partial[2], CmResourceTypeMemory, CM_RESOURCE_MEMORY_READ_WRITE);
        Partial[2].u.Memory.Start.LowPart = MAILBOX_PHYSICAL_BASE;
        Partial[2].u.Memory.Length = MAILBOX_SIZE;
    }

    SetComponent(&ArcKeyboardControllerNode, ControllerClass, KeyboardController, 0);
    SetIdentifier(&ArcKeyboardControllerNode, ArcUsbId);
    ArcKeyboardControllerNode.ComponentEntry.Flags.ConsoleIn = 1;
    ArcKeyboardControllerNode.ComponentEntry.Flags.Input = 1;
    ArcKeyboardControllerNode.ConfigurationData = &ArcUsbData;
    ArcKeyboardControllerNode.ComponentEntry.ConfigurationDataLength =
        sizeof(CM_PARTIAL_RESOURCE_LIST) + (ArcUsbData.List.Count - 1) * sizeof(CM_PARTIAL_RESOURCE_DESCRIPTOR);

    SetComponent(&ArcKeyboardNode, PeripheralClass, KeyboardPeripheral, 0);
    SetIdentifier(&ArcKeyboardNode, ArcKeyboardId);
    ArcKeyboardNode.ComponentEntry.Flags.ConsoleIn = 1;
    ArcKeyboardNode.ComponentEntry.Flags.Input = 1;

    SetComponent(&ArcPointerControllerNode, ControllerClass, PointerController, 0);
    SetIdentifier(&ArcPointerControllerNode, ArcUsbId);
    ArcPointerControllerNode.ComponentEntry.Flags.Input = 1;
    ArcPointerControllerNode.ConfigurationData = &ArcUsbData;
    ArcPointerControllerNode.ComponentEntry.ConfigurationDataLength =
        ArcKeyboardControllerNode.ComponentEntry.ConfigurationDataLength;

    SetComponent(&ArcPointerNode, PeripheralClass, PointerPeripheral, 0);
    SetIdentifier(&ArcPointerNode, ArcPointerId);
    ArcPointerNode.ComponentEntry.Flags.Input = 1;
}

//
// The Ethernet controller: the GENET of a BCM2711 board, else a function of
// the USB host the firmware found (usb.c). It is the network controller of the
// internal bus, with its interrupt and registers (those of the USB host for a
// function), the DMA channel of the bus through which its buffers are reached
// (the HAL's: the system bus of the BCM2711 for the GENET, the VideoCore bus
// for the USB host) and the station address of the board, as Jazz describes
// its SONIC. A GENET version 5 has major revision 6 in its SYS_REV_CTRL.
//

#define GENET_PHYSICAL_BASE     0xFD580000
#define GENET_REGISTERS_SIZE    0x10000
#define GENET_LEVEL             3
#define GENET_VECTOR            189
#define GENET_SYS_REV_CTRL      0x00
#define GENET_MAJOR_REVISION    6
#define VIDEOCORE_BUS_CHANNEL   0
#define SYSTEM_BUS_CHANNEL      1

static CHAR ArcNetworkId[16];

static struct {
    CM_PARTIAL_RESOURCE_LIST List;
    CM_PARTIAL_RESOURCE_DESCRIPTOR More[3];
    CM_BCMETH_DEVICE_DATA EthernetData;
} ArcNetworkData;

static VOID
MakeNetworkNode (
    IN PCHAR Identifier,
    IN ULONG Level,
    IN ULONG Vector,
    IN ULONG Base,
    IN ULONG Length,
    IN ULONG Channel
    )
{
    PCM_PARTIAL_RESOURCE_DESCRIPTOR Partial = ArcNetworkData.List.PartialDescriptors;

    if (ArcNetworkNode.Parent != NULL) {
        return;
    }

    ArcNetworkData.List.Version = ARC_VERSION;
    ArcNetworkData.List.Revision = ARC_REVISION;
    ArcNetworkData.List.Count = 4;

    SetDescriptor(&Partial[0], CmResourceTypeInterrupt, CM_RESOURCE_INTERRUPT_LEVEL_SENSITIVE);
    Partial[0].u.Interrupt.Level = Level;
    Partial[0].u.Interrupt.Vector = Vector;

    SetDescriptor(&Partial[1], CmResourceTypeMemory, CM_RESOURCE_MEMORY_READ_WRITE);
    Partial[1].u.Memory.Start.LowPart = Base;
    Partial[1].u.Memory.Length = Length;

    SetDescriptor(&Partial[2], CmResourceTypeDma, 0);
    Partial[2].u.Dma.Channel = Channel;

    SetDescriptor(&Partial[3], CmResourceTypeDeviceSpecific, 0);
    Partial[3].u.DeviceSpecificData.DataSize = sizeof(CM_BCMETH_DEVICE_DATA);
    ArcNetworkData.EthernetData.Version = ARC_VERSION;
    ArcNetworkData.EthernetData.Revision = ARC_REVISION;
    MailboxGetBoardMacAddress(ArcNetworkData.EthernetData.EthernetAddress);

    strncpy(ArcNetworkId, Identifier, sizeof(ArcNetworkId) - 1);
    SetComponent(&ArcNetworkNode, ControllerClass, NetworkController, 0);
    SetIdentifier(&ArcNetworkNode, ArcNetworkId);
    ArcNetworkNode.ComponentEntry.Flags.Input = 1;
    ArcNetworkNode.ComponentEntry.Flags.Output = 1;
    ArcNetworkNode.ConfigurationData = &ArcNetworkData;
    ArcNetworkNode.ComponentEntry.ConfigurationDataLength =
        sizeof(CM_PARTIAL_RESOURCE_LIST) + 3 * sizeof(CM_PARTIAL_RESOURCE_DESCRIPTOR) +
        sizeof(CM_BCMETH_DEVICE_DATA);
    Link(&ArcBusNode, &ArcNetworkNode);

    //
    // NT numbers the network controllers in the order of the tree, and the
    // Ethernet miniport takes the first: the wireless controller follows it.
    //

    if (ArcWlanNode.Parent != NULL) {
        Unlink(&ArcWlanNode);
        Link(&ArcBusNode, &ArcWlanNode);
    }
}

VOID
FwAddNetworkController (
    IN PCHAR Identifier
    )
{
    MakeNetworkNode(Identifier, USB_LEVEL, USB_VECTOR, USB_PHYSICAL_BASE, USB_REGISTERS_SIZE,
                    VIDEOCORE_BUS_CHANNEL);
}

//
// The wireless chip, which the boot driver of the SD card found on the EMMC
// (sdcard.c): a network controller of the internal bus after the Ethernet
// controller, with the interrupt and registers of the EMMC, the board's
// revision code and the base clock of the EMMC (bcmwlanhw.h).
//

static struct {
    CM_PARTIAL_RESOURCE_LIST List;
    CM_PARTIAL_RESOURCE_DESCRIPTOR More[2];
    CM_BCMWLAN_DEVICE_DATA WlanData;
    CHAR WlanSettings[BCMWLAN_SETTINGS_SIZE];
} ArcWlanData;

VOID
FwAddWlan (
    IN ULONG BaseClock
    )
{
    PCM_PARTIAL_RESOURCE_DESCRIPTOR Partial = ArcWlanData.List.PartialDescriptors;

    if (ArcWlanNode.Parent != NULL) {
        return;
    }

    ArcWlanData.List.Version = ARC_VERSION;
    ArcWlanData.List.Revision = ARC_REVISION;
    ArcWlanData.List.Count = 3;

    SetDescriptor(&Partial[0], CmResourceTypeInterrupt, CM_RESOURCE_INTERRUPT_LEVEL_SENSITIVE);
    Partial[0].u.Interrupt.Level = EMMC_LEVEL;
    Partial[0].u.Interrupt.Vector = EMMC_VECTOR;

    //
    // The EMMC and the EMMC2 of a BCM2711 interrupt on one line of the GIC (SPI 126):
    // the card on the EMMC2 and the wireless chip on the EMMC share it, so it is
    // shared, or NT's arbiter gives it to one of the two devices and leaves
    // the other unstarted (the card's adapter, STOP 7B on a Pi 4 with wireless).
    //

    if (FwBcm2711) {
        Partial[0].ShareDisposition = CmResourceShareShared;
    }

    SetDescriptor(&Partial[1], CmResourceTypeMemory, CM_RESOURCE_MEMORY_READ_WRITE);
    Partial[1].u.Memory.Start.LowPart = EMMC_PHYSICAL_BASE;
    Partial[1].u.Memory.Length = EMMC_REGISTERS_SIZE;

    SetDescriptor(&Partial[2], CmResourceTypeDeviceSpecific, 0);
    Partial[2].u.DeviceSpecificData.DataSize = sizeof(CM_BCMWLAN_DEVICE_DATA) + BCMWLAN_SETTINGS_SIZE;
    ArcWlanData.WlanData.Version = ARC_VERSION;
    ArcWlanData.WlanData.Revision = ARC_REVISION;
    ArcWlanData.WlanData.BoardRevision = MailboxGetBoardRevision();
    ArcWlanData.WlanData.BaseClock = BaseClock;

    SetComponent(&ArcWlanNode, ControllerClass, NetworkController, 1);
    SetIdentifier(&ArcWlanNode, BCMWLAN_ID);
    ArcWlanNode.ComponentEntry.Flags.Input = 1;
    ArcWlanNode.ComponentEntry.Flags.Output = 1;
    ArcWlanNode.ConfigurationData = &ArcWlanData;
    ArcWlanNode.ComponentEntry.ConfigurationDataLength =
        sizeof(CM_PARTIAL_RESOURCE_LIST) + 2 * sizeof(CM_PARTIAL_RESOURCE_DESCRIPTOR) +
        sizeof(CM_BCMWLAN_DEVICE_DATA) + BCMWLAN_SETTINGS_SIZE;
    Link(&ArcBusNode, &ArcWlanNode);
}

#ifdef _ARM64_

//
// The wireless chip of a Raspberry Pi 5: the same CYW43455, on the second
// SDHCI controller of the BCM2712 (SDIO2, 0x10_01100000, with its
// configuration block 0x400 after it), base clock 200 MHz. The boot firmware
// does not use it, so what Linux takes from the board's device tree is done
// here: GPIO 28 (WL_ON) made an output and driven high, which powers the
// chip, and GPIO 30 to 35 given to the controller (function "sd2"), the
// command and data lines pulled up. The pin controller is at 0x10_7D504100
// and its layout is the stepping's (Linux, pinctrl-bcm2712.c): a pin has a
// nibble of a function register and two bits of a pull register. The GPIO
// block is at 0x10_7D508500 (ODEN, DATA, IODIR of bank 0).
//
// The controller interrupts on shared peripheral interrupt 274, which the HAL
// has no vector for: the miniport polls the chip, as it does without an
// interrupt on any board. It is described on every Pi 5 (the Model B has the
// chip); a board without it fails the miniport's start, which says so.
//

#define PI5_PINCTRL             (FW_PI5_IO + 0x1504100)
#define PI5_GIO                 (FW_PI5_IO + 0x1508500)
#define PI5_GIO_DATA            0x04
#define PI5_GIO_IODIR           0x08
#define PI5_WL_ON               28
#define PI5_SDIO2               0x1001100000ui64
#define PI5_SDIO2_SIZE          0x600
#define PI5_SDIO2_VECTOR        (32 + 274)
#define PI5_SDIO2_CLOCK         200000000
#define PI5_PULL_UP             2

static VOID
FwPi5Pin (
    IN ULONG MuxRegister,
    IN ULONG MuxNibble,
    IN ULONG Function,
    IN ULONG PullRegister,
    IN ULONG PullField,
    IN ULONG Pull
    )
{
    volatile ULONG *Mux = (volatile ULONG *)(PI5_PINCTRL + MuxRegister * 4);
    volatile ULONG *Pad = (volatile ULONG *)(PI5_PINCTRL + PullRegister * 4);

    *Pad = (*Pad & ~(3UL << (PullField * 2))) | (Pull << (PullField * 2));
    *Mux = (*Mux & ~(0xFUL << (MuxNibble * 4))) | (Function << (MuxNibble * 4));
}

static VOID
FwAddWlanPi5 (
    VOID
    )
{
    ULONG Stepping = *(volatile ULONG *)0x1001504004ui64;
    BOOLEAN D0 = (BOOLEAN)((Stepping >> 16) == 0x2712 && (Stepping & 0xFF) >= 0x30);
    volatile ULONG *Gio = (volatile ULONG *)PI5_GIO;
    ULONG Pin;

    if (D0) {
        FwPi5Pin(2, 4, 0, 5, 10, 0);                // GPIO 28: a GPIO
        FwPi5Pin(2, 6, 1, 5, 12, 0);                // GPIO 30: the clock
        FwPi5Pin(2, 7, 1, 5, 13, PI5_PULL_UP);      // GPIO 31: the command line
        FwPi5Pin(3, 0, 1, 5, 14, PI5_PULL_UP);      // GPIO 32 to 35: the data lines
        for (Pin = 33; Pin <= 35; Pin += 1) {
            FwPi5Pin(3, Pin - 32, 1, 6, Pin - 33, PI5_PULL_UP);
        }
    } else {
        FwPi5Pin(3, 4, 0, 9, 5, 0);
        FwPi5Pin(3, 6, 4, 9, 7, 0);
        FwPi5Pin(3, 7, 4, 9, 8, PI5_PULL_UP);
        for (Pin = 32; Pin <= 35; Pin += 1) {

            //
            // (The function is the fourth choice of pins 32 and 34 and the
            // third of pins 33 and 35 on this stepping.)
            //

            FwPi5Pin(4, Pin - 32, (Pin & 1) ? 3 : 4, 9, Pin - 23, PI5_PULL_UP);
        }
    }

    Gio[PI5_GIO_DATA / 4] |= 1UL << PI5_WL_ON;
    Gio[PI5_GIO_IODIR / 4] &= ~(1UL << PI5_WL_ON);
    Gio[PI5_GIO_DATA / 4] |= 1UL << PI5_WL_ON;

    FwAddWlan(PI5_SDIO2_CLOCK);
    ArcWlanData.List.PartialDescriptors[0].u.Interrupt.Vector = PI5_SDIO2_VECTOR;
    ArcWlanData.List.PartialDescriptors[1].u.Memory.Start.QuadPart = PI5_SDIO2;
    ArcWlanData.List.PartialDescriptors[1].u.Memory.Length = PI5_SDIO2_SIZE;
    FwPrint("Pi 5: wireless chip powered (GPIO %08lx, direction %08lx), SDIO2 pins set for stepping %s\r\n",
            Gio[PI5_GIO_DATA / 4], Gio[PI5_GIO_IODIR / 4], D0 ? "D0" : "C1");
}

#endif

//
// The sound hardware, an audio controller of the internal bus (bcmsoundhw.h):
// the DMA channel that feeds the 3.5 mm jack (the PWM) or HDMI, its interrupt
// at DEVICE_LEVEL, the board's revision code and the peripherals' address.
// The channel is a full one (0-6, not a lite one) the VideoCore leaves to the
// ARM, 5 if it may (as on every board so far). The interrupt of DMA channel n
// (0-10) is VideoCore interrupt 16 + n.
//

#define AUDIO_LEVEL             3
#define AUDIO_DMA_CHANNEL       5
#define AUDIO_DMA_MASK          (FwBcm2711 ? 0x07F5 : 0x7F35)
#define AUDIO_VECTOR(Channel)   ((FwBcm2711 ? 96 : 0) + 16 + (Channel))

//
// The firmware's revision is its build time (seconds since 1970); QEMU
// answers a small constant, and its DMA controller ignores the DREQs, so the
// driver plays nowhere there.
//

#define AUDIO_REAL_FIRMWARE     0x40000000

static struct {
    CM_PARTIAL_RESOURCE_LIST List;
    CM_PARTIAL_RESOURCE_DESCRIPTOR More[1];
    CM_BCMSOUND_DEVICE_DATA AudioData;
} ArcAudioData;

VOID
FwAddAudio (
    VOID
    )
{
    PCM_PARTIAL_RESOURCE_DESCRIPTOR Partial = ArcAudioData.List.PartialDescriptors;
    ULONG Channel, Mask;

    if (ArcAudioNode.Parent != NULL) {
        return;
    }

    Mask = MailboxGetDmaChannels();
#ifdef _ARM64_
    if (FwBcm2712) {

        //
        // A Raspberry Pi 5: HDMI audio is fed by one of the 40-bit DMA
        // channels, 6 to 11 (11 is the VideoCore's, Linux leaves 6 to 10 to
        // the ARM): 10, or the highest of them the VideoCore says is free.
        // Channel n interrupts on shared peripheral interrupt 80 + n.
        //

        Channel = 10;
        if ((Mask & 0x07C0) != 0 && (Mask & (1 << Channel)) == 0) {
            for (Channel = 9; (Mask & (1 << Channel)) == 0; Channel -= 1) {
            }
        }
    } else
#endif
    {
    if (Mask == 0) {
        Mask = AUDIO_DMA_MASK;
    }

    Channel = AUDIO_DMA_CHANNEL;
    if ((Mask & (1 << Channel)) == 0) {
        for (Channel = 6; Channel > 0 && (Mask & (1 << Channel)) == 0; Channel -= 1) {
        }

        if (Channel == 0) {
            return;
        }
    }
    }

    ArcAudioData.List.Version = ARC_VERSION;
    ArcAudioData.List.Revision = ARC_REVISION;
    ArcAudioData.List.Count = 2;

    SetDescriptor(&Partial[0], CmResourceTypeInterrupt, CM_RESOURCE_INTERRUPT_LEVEL_SENSITIVE);
    Partial[0].u.Interrupt.Level = AUDIO_LEVEL;
    Partial[0].u.Interrupt.Vector = AUDIO_VECTOR(Channel);

    SetDescriptor(&Partial[1], CmResourceTypeDeviceSpecific, 0);
    Partial[1].u.DeviceSpecificData.DataSize = sizeof(CM_BCMSOUND_DEVICE_DATA);
    ArcAudioData.AudioData.Version = ARC_VERSION;
    ArcAudioData.AudioData.Revision = ARC_REVISION;
    ArcAudioData.AudioData.BoardRevision = MailboxGetBoardRevision();
    ArcAudioData.AudioData.PeripheralBase = PERIPHERAL_BASE;
    ArcAudioData.AudioData.DmaChannel = Channel;
    ArcAudioData.AudioData.DmaChannelMask = Mask;
    ArcAudioData.AudioData.Flags = (FwBcm2711 ? BCMSOUND_BCM2711 : 0) |
                                   (MailboxGetFirmwareRevision() < AUDIO_REAL_FIRMWARE ?
                                    BCMSOUND_EMULATED : 0);
#ifdef _ARM64_
    if (FwBcm2712) {

        //
        // The stepping of the chip (0x2712 in the high half of the word,
        // 0x21 for C1 and 0x30 for D0 in its low byte), which moved the
        // request lines and the FIFO thresholds of HDMI audio.
        //

        ULONG Stepping = *(volatile ULONG *)0x1001504004ui64;

        Partial[0].u.Interrupt.Vector = 32 + 80 + Channel;
        ArcAudioData.AudioData.PeripheralBase = 0x7C000000;
        ArcAudioData.AudioData.Flags |= BCMSOUND_BCM2712;
        if ((Stepping >> 16) == 0x2712 && (Stepping & 0xFF) >= 0x30) {
            ArcAudioData.AudioData.Flags |= BCMSOUND_BCM2712_D0;
        }
        FwPrint("Pi 5: audio on DMA channel %lu (mask %04lx), stepping %08lx\r\n", Channel, Mask, Stepping);
    }
#endif

    SetComponent(&ArcAudioNode, ControllerClass, AudioController, 0);
    SetIdentifier(&ArcAudioNode, BCMSOUND_ID);
    ArcAudioNode.ComponentEntry.Flags.Output = 1;
    ArcAudioNode.ConfigurationData = &ArcAudioData;
    ArcAudioNode.ComponentEntry.ConfigurationDataLength =
        sizeof(CM_PARTIAL_RESOURCE_LIST) + sizeof(CM_PARTIAL_RESOURCE_DESCRIPTOR) +
        sizeof(CM_BCMSOUND_DEVICE_DATA);
    Link(&ArcBusNode, &ArcAudioNode);
}

//
// The GENET, if the BCM2711 has one that answers: it is described before the
// USB host is scanned, so a function found there does not take its place.
//

static VOID
FwAddGenet (
    VOID
    )
{
    ULONG Revision;

    if (FwBcm2711 && FwProbeRead(GENET_PHYSICAL_BASE + GENET_SYS_REV_CTRL, &Revision) &&
        ((Revision >> 24) & 0xF) == GENET_MAJOR_REVISION) {
        MakeNetworkNode(BCMETH_ID_GENET, GENET_LEVEL, GENET_VECTOR, GENET_PHYSICAL_BASE,
                        GENET_REGISTERS_SIZE, SYSTEM_BUS_CHANNEL);
    }
}

#ifdef _ARM64_

//
// The Ethernet controller of a Raspberry Pi 5: the Cadence GEM of the RP1, at
// 0x100000 of its peripherals, with a BCM54213PE on its MDIO bus whose reset
// is GPIO 32 of the RP1 (pin 4 of bank 1), active low. The PHY is taken out
// of reset here, as Linux does from the tree (phy-reset-gpios, 5 ms) and
// Circle in its driver; the miniport resets it again through its registers.
// The interrupt of the node is the one pcie.c routed (the RP1's MSI-X vector
// through the MIP to the GIC), an edge; vector 0 says there is none, and the
// miniport then only polls.
//
// The station address is the VideoCore's; where it gives none, the
// local-mac-address the boot firmware wrote into the Ethernet node of the
// device tree (the wireless node has one of its own).
//

extern ULONG PcieRp1EthernetVector;

#define RP1_GEM                 0x100000
#define RP1_GEM_SIZE            0x9000      // with the page of the MSI-X vectors, 0x8000 after it
#define RP1_GEM_MID             0x00FC
#define RP1_IO_BANK1            0x0D4000
#define RP1_RIO1                0x0E4000
#define RP1_PADS1               0x0F4000
#define RP1_RIO_OUT             0x0
#define RP1_RIO_OE              0x4
#define RP1_RIO_SET             0x2000
#define RP1_RIO_CLEAR           0x3000
#define RP1_PHY_RESET_PIN       4
#define RP1_FUNCSEL_MASK        0x1F
#define RP1_FUNCSEL_RIO         5
#define RP1_PADS_OD             0x80
#define RP1_PADS_IE             0x40
#define RP1_REGISTER(Offset)    (*(volatile ULONG *)(FW_PI5_RP1 + (Offset)))

static BOOLEAN
FwTreeMacAddress (
    OUT PUCHAR Address
    )
{
    PUCHAR Tree = (PUCHAR)FwDeviceTree;
    PUCHAR Structure, Strings, End;
    PCHAR Node = "";
    ULONG Total, Token, Length;

#define TREE_LONG(p) (((ULONG)(p)[0] << 24) | ((ULONG)(p)[1] << 16) | ((ULONG)(p)[2] << 8) | (p)[3])

    if (FwDeviceTree == 0 || FwDeviceTree >= 0x100000000ui64 || TREE_LONG(Tree) != 0xD00DFEED) {
        return FALSE;
    }
    Total = TREE_LONG(Tree + 4);
    if (Total > 0x200000 || TREE_LONG(Tree + 8) >= Total || TREE_LONG(Tree + 12) >= Total) {
        return FALSE;
    }
    Structure = Tree + TREE_LONG(Tree + 8);
    Strings = Tree + TREE_LONG(Tree + 12);
    End = Tree + Total;
    while (Structure + 4 <= End) {
        Token = TREE_LONG(Structure);
        Structure += 4;
        if (Token == 1) {
            Node = (PCHAR)Structure;
            while (Structure < End && *Structure != 0) {
                Structure += 1;
            }
            Structure = Tree + (((ULONG)(Structure + 1 - Tree) + 3) & ~3);
        } else if (Token == 3) {
            if (Structure + 8 > End) {
                break;
            }
            Length = TREE_LONG(Structure);
            if (Length > Total || Structure + 8 + Length > End || TREE_LONG(Structure + 4) >= Total) {
                break;
            }
            if (Length == 6 && strncmp(Node, "ethernet", 8) == 0 &&
                strcmp((PCHAR)Strings + TREE_LONG(Structure + 4), "local-mac-address") == 0 &&
                (Structure[8] | Structure[9] | Structure[10] | Structure[11] | Structure[12] | Structure[13]) != 0) {
                memcpy(Address, Structure + 8, 6);
                return TRUE;
            }
            Structure = Tree + (((ULONG)(Structure + 8 + Length - Tree) + 3) & ~3);
        } else if (Token != 2 && Token != 4) {
            break;
        }
    }
    return FALSE;

#undef TREE_LONG
}

//
// The fan of a Raspberry Pi 5, whose control is GPIO 45 of the RP1 (pin 11 of
// bank 2). Linux runs it from the second PWM of the RP1, with the polarity
// inverted, by the temperature of the chip (off below 50 degrees, full speed
// from 75: the board's device tree and pwm-rp1.c); the boot firmware leaves
// it alone, and nothing in Windows drives it yet. So that the board is not
// left without cooling the fan is turned full on here: the pin an output
// driven low, which is the active level of that inverted PWM. It stays so
// until something better takes the pin (GAPS.md).
//

#define RP1_IO_BANK2            0x0D8000
#define RP1_RIO2                0x0E8000
#define RP1_PADS2               0x0F8000
#define RP1_FAN_PIN             11

static VOID
FwPi5FanOn (
    VOID
    )
{
    if (!FwRp1Ready) {
        return;
    }

    RP1_REGISTER(RP1_RIO2 + RP1_RIO_CLEAR + RP1_RIO_OUT) = 1 << RP1_FAN_PIN;
    RP1_REGISTER(RP1_RIO2 + RP1_RIO_SET + RP1_RIO_OE) = 1 << RP1_FAN_PIN;
    RP1_REGISTER(RP1_PADS2 + 4 + RP1_FAN_PIN * 4) =
        (RP1_REGISTER(RP1_PADS2 + 4 + RP1_FAN_PIN * 4) & ~RP1_PADS_OD) | RP1_PADS_IE;
    RP1_REGISTER(RP1_IO_BANK2 + RP1_FAN_PIN * 8 + 4) =
        (RP1_REGISTER(RP1_IO_BANK2 + RP1_FAN_PIN * 8 + 4) & ~RP1_FUNCSEL_MASK) | RP1_FUNCSEL_RIO;
    FwPrint("Pi 5: fan on (RP1 GPIO 45 low, control %08lx)\r\n", RP1_REGISTER(RP1_IO_BANK2 + RP1_FAN_PIN * 8 + 4));
}

static VOID
FwAddGem (
    VOID
    )
{
    PUCHAR Address = ArcNetworkData.EthernetData.EthernetAddress;
    ULONG Identification;
    ULONG Serial, High;

    if (!FwRp1Ready) {
        return;
    }
    Identification = RP1_REGISTER(RP1_GEM + RP1_GEM_MID);
    if (((Identification >> 16) & 0xFFF) < 2) {
        FwPrint("RP1: no Ethernet controller (%08lx)\r\n", Identification);
        return;
    }

    RP1_REGISTER(RP1_RIO1 + RP1_RIO_SET + RP1_RIO_OUT) = 1 << RP1_PHY_RESET_PIN;
    RP1_REGISTER(RP1_RIO1 + RP1_RIO_SET + RP1_RIO_OE) = 1 << RP1_PHY_RESET_PIN;
    RP1_REGISTER(RP1_PADS1 + 4 + RP1_PHY_RESET_PIN * 4) =
        (RP1_REGISTER(RP1_PADS1 + 4 + RP1_PHY_RESET_PIN * 4) & ~RP1_PADS_OD) | RP1_PADS_IE;
    RP1_REGISTER(RP1_IO_BANK1 + RP1_PHY_RESET_PIN * 8 + 4) =
        (RP1_REGISTER(RP1_IO_BANK1 + RP1_PHY_RESET_PIN * 8 + 4) & ~RP1_FUNCSEL_MASK) | RP1_FUNCSEL_RIO;
    RP1_REGISTER(RP1_RIO1 + RP1_RIO_CLEAR + RP1_RIO_OUT) = 1 << RP1_PHY_RESET_PIN;
    FwStallExecution(10000);
    RP1_REGISTER(RP1_RIO1 + RP1_RIO_SET + RP1_RIO_OUT) = 1 << RP1_PHY_RESET_PIN;
    FwStallExecution(10000);

    MakeNetworkNode(BCMETH_ID_GEM, GENET_LEVEL, PcieRp1EthernetVector, RP1_GEM, RP1_GEM_SIZE, SYSTEM_BUS_CHANNEL);
    ArcNetworkData.List.PartialDescriptors[1].u.Memory.Start.QuadPart = FW_PI5_RP1 + RP1_GEM;

    //
    // The MIP gives the GIC a pulse for a message: the interrupt is latched
    // (the wrapper of the miniport takes the mode from this descriptor, not
    // from what the miniport asks for; as a level the pulse was not seen).
    //

    ArcNetworkData.List.PartialDescriptors[0].Flags = CM_RESOURCE_INTERRUPT_LATCHED;
    if ((Address[0] | Address[1] | Address[2] | Address[3] | Address[4] | Address[5]) == 0 &&
        !FwTreeMacAddress(Address)) {

        //
        // None from either: one made of the serial number of the board, of
        // the locally administered kind, so that the adapter starts.
        //

        Serial = MailboxGetBoardSerial(&High);
        Address[0] = 0x02;
        Address[1] = 0x50;
        Address[2] = 0x49;
        Address[3] = (UCHAR)(Serial >> 16);
        Address[4] = (UCHAR)(Serial >> 8);
        Address[5] = (UCHAR)Serial;
    }
    FwPrint("RP1: Ethernet %02x:%02x:%02x:%02x:%02x:%02x\r\n", Address[0], Address[1], Address[2], Address[3],
            Address[4], Address[5]);
}

#endif

//
// The PCI buses behind the PCI Express root complex of a BCM2711, once the
// link is up and the devices have their memory and interrupt lines (pcie.c):
// the multifunction adapters "PCI" of the system after the internal bus, one
// for each bus in bus order, as on the Alpha machines: bus 0 holds the root
// complex, bus 1 is the link of its root port. They have no configuration
// data: the HAL numbers the buses in the order of their keys and finds the
// devices in their configuration space.
//

#define PCI_BUSES 2

static CONFIGURATION_COMPONENT_DATA ArcPciNode[PCI_BUSES];

VOID
FwAddPciBus (
    VOID
    )
{
    ULONG Bus;

    if (ArcPciNode[0].Parent != NULL) {
        return;
    }

    for (Bus = 0; Bus < PCI_BUSES; Bus += 1) {
        SetComponent(&ArcPciNode[Bus], AdapterClass, MultiFunctionAdapter, 1 + Bus);
        SetIdentifier(&ArcPciNode[Bus], "PCI");
        Link(&ArcSystemNode, &ArcPciNode[Bus]);
    }
}

//
// Build the display controller and monitor components.
//

static VOID
MakeVideoNodes(
    VOID
    )
{
    SetComponent(&ArcVideoNode, ControllerClass, DisplayController, 0);
    SetIdentifier(&ArcVideoNode, ArcVideoId);
    ArcVideoNode.ComponentEntry.Flags.ConsoleOut = 1;
    ArcVideoNode.ComponentEntry.Flags.Output = 1;
    ArcVideoNode.ConfigurationData = &ArcVideoData;
    ArcVideoNode.ComponentEntry.ConfigurationDataLength = sizeof(ArcVideoData);
    ArcVideoData = VideoData;
    ArcVideoData.ControlBase = MAILBOX_PHYSICAL_BASE;
    ArcVideoData.ControlSize = MAILBOX_SIZE;

#if defined(_ARM64_)
    //
    // The mailbox of a Pi 5 is above 4 GB (FW_PI5_MAILBOX) and the display driver takes a
    // 32-bit address: PERIPHERAL_BASE is not set for the board, and the driver would poll
    // and write ordinary memory at the mailbox's place of a Pi 2. No mailbox for it there:
    // it then offers the mode of the firmware alone.
    //

    if (FwBcm2712) {
        ArcVideoData.ControlBase = 0;
        ArcVideoData.ControlSize = 0;
    }
#endif

    SetComponent(&ArcMonitorNode, PeripheralClass, MonitorPeripheral, 0);
    sprintf(ArcMonitorId, "%dx%d", MonitorData.HorizontalResolution, MonitorData.VerticalResolution);
    SetIdentifier(&ArcMonitorNode, ArcMonitorId);
    ArcMonitorNode.ComponentEntry.Flags.ConsoleOut = 1;
    ArcMonitorNode.ComponentEntry.Flags.Output = 1;
    ArcMonitorNode.ConfigurationData = &ArcMonitorData;
    ArcMonitorNode.ComponentEntry.ConfigurationDataLength = sizeof(ArcMonitorData);
    ArcMonitorData = MonitorData;
}

static VOID
FwAddDisplay(VOID)
{
    MakeVideoNodes();
    Link(&ArcBusNode, &ArcVideoNode);
    Link(&ArcVideoNode, &ArcMonitorNode);
}

//
// Read the geometry of one cache (CSSELR level/type select, CCSIDR) and encode
// it as an ARC cache component Key.
//

static ULONG
CacheKey(
    ULONG Select
    )
{
    ULONG Ccsidr, LineLog2, Ways, Sets, Size, SizeLog2;

    FwSelectCache(Select);
    __isb(_ARM_BARRIER_SY);
    Ccsidr = FwReadCcsidr();
    LineLog2 = (Ccsidr & 7) + 4;
    Ways = ((Ccsidr >> 3) & 0x3FF) + 1;
    Sets = ((Ccsidr >> 13) & 0x7FFF) + 1;
    Size = (Sets * Ways) << LineLog2;
    for (SizeLog2 = 0; (PAGE_SIZE << SizeLog2) < Size; SizeLog2 += 1) {
    }
    return (1 << 24) | (LineLog2 << 16) | SizeLog2;
}

static PCHAR
CpuIdentifier(
    VOID
    )
{
    switch ((FwReadMidr() >> 4) & 0xFFF) {
    case 0xC07:
        return "ARM-CortexA7";
    case 0xD03:
        return "ARM-CortexA53";
    case 0xD0B:
        return "ARM-CortexA76";
    case 0xD08:
        return "ARM-CortexA72";
    default:
        return "ARM";
    }
}

static VOID
FwBuildConfigurationTree(
    VOID
    )
{
    ULONG Clidr, Index;
    ULONG IcacheKey, DcacheKey, L2Key;

    ArcCpuId = CpuIdentifier();
    if (FwBcm2712) {
        ArcScsiId = "BCM2712-SDHCI";
    } else if (FwBcm2711) {
        ArcScsiId = "BCM2711-EMMC2";
    }

    SetComponent(&ArcSystemNode,     SystemClass,     ArcSystem,            0);
    SetComponent(&ArcBusNode,        AdapterClass,    MultiFunctionAdapter, 0);
    SetComponent(&ArcScsiNode,       AdapterClass,    ScsiAdapter,          0);
    SetComponent(&ArcControllerNode, ControllerClass, DiskController,       0);
    SetComponent(&ArcDiskNode,       PeripheralClass, DiskPeripheral,       0);
    ArcSystemNode.ConfigurationData = &ArcSystemData;
    ArcSystemNode.ComponentEntry.ConfigurationDataLength = MakeSystemData();
    SetIdentifier(&ArcSystemNode, ArcSystemId);
    SetIdentifier(&ArcBusNode, ArcBusId);
    SetIdentifier(&ArcScsiNode, ArcScsiId);
    ArcScsiNode.ConfigurationData = &ArcScsiData;
    ArcScsiNode.ComponentEntry.ConfigurationDataLength = MakeScsiData();

    Clidr = FwReadClidr();
    IcacheKey = CacheKey(1);
    DcacheKey = CacheKey(0);
    L2Key = (((Clidr >> 3) & 7) != 0) ? CacheKey(2) : 0;

    for (Index = 0; Index < ARC_PROCESSORS; Index += 1) {
        SetComponent(&ArcCpuNode[Index], ProcessorClass, CentralProcessor, Index);
        SetIdentifier(&ArcCpuNode[Index], ArcCpuId);
        SetComponent(&ArcFpuNode[Index], ProcessorClass, FloatingPointProcessor, Index);
        SetIdentifier(&ArcFpuNode[Index], ArcFpuId);
        SetComponent(&ArcIcacheNode[Index], CacheClass, PrimaryIcache, IcacheKey);
        SetComponent(&ArcDcacheNode[Index], CacheClass, PrimaryDcache, DcacheKey);
        Link(&ArcSystemNode, &ArcCpuNode[Index]);
        Link(&ArcCpuNode[Index], &ArcFpuNode[Index]);
        Link(&ArcCpuNode[Index], &ArcIcacheNode[Index]);
        Link(&ArcCpuNode[Index], &ArcDcacheNode[Index]);
        if (L2Key != 0) {
            SetComponent(&ArcL2cacheNode[Index], CacheClass, SecondaryCache, L2Key);
            Link(&ArcCpuNode[Index], &ArcL2cacheNode[Index]);
        }
    }

    Link(&ArcSystemNode, &ArcBusNode);
    if (DisplayOutput && !FwBcm2712) {
        FwAddDisplay();
    }
#ifdef _ARM64_
    if (!FwBcm2712 || PcieInitializeRp1()) {
        FwRp1Ready = FwBcm2712;
#else
    {
#endif
        MakeInputNodes();
        Link(&ArcBusNode, &ArcKeyboardControllerNode);
        Link(&ArcKeyboardControllerNode, &ArcKeyboardNode);
        Link(&ArcBusNode, &ArcPointerControllerNode);
        Link(&ArcPointerControllerNode, &ArcPointerNode);
    }
    if (!FwBcm2712) {
        FwAddGenet();
    }
    FwAddAudio();
#ifdef _ARM64_
    if (FwBcm2712) {
        FwPi5FanOn();
        FwAddGem();

        //
        // (the PCI Express connector: a bus of the configuration tree when a
        // device is on it, for the HAL: pcie.c)
        //

        if (PcieInitializeExternal()) {
            FwAddPciBus();
        }
        FwAddWlanPi5();
    }
#endif

    Link(&ArcSystemNode, &ArcScsiNode);
    Link(&ArcScsiNode, &ArcControllerNode);
    Link(&ArcControllerNode, &ArcDiskNode);

    ArcConfigTree = &ArcSystemNode;
}

PCONFIGURATION_COMPONENT
FwGetChild(
    IN PCONFIGURATION_COMPONENT Current
    )
{
    PCONFIGURATION_COMPONENT_DATA CurrentEntry;

    if (Current) {
        CurrentEntry = CONTAINING_RECORD(Current,
                                         CONFIGURATION_COMPONENT_DATA,
                                         ComponentEntry);
        if (CurrentEntry->Child) {
            return &CurrentEntry->Child->ComponentEntry;
        }
        return NULL;
    }

    if (ArcConfigTree) {
        return &ArcConfigTree->ComponentEntry;
    }
    return NULL;
}

PCONFIGURATION_COMPONENT
FwGetPeer(
    IN PCONFIGURATION_COMPONENT Current
    )
{
    PCONFIGURATION_COMPONENT_DATA CurrentEntry;

    if (Current) {
        CurrentEntry = CONTAINING_RECORD(Current,
                                         CONFIGURATION_COMPONENT_DATA,
                                         ComponentEntry);
        if (CurrentEntry->Sibling) {
            return &CurrentEntry->Sibling->ComponentEntry;
        }
    }
    return NULL;
}

PCONFIGURATION_COMPONENT
FwGetParent(
    IN PCONFIGURATION_COMPONENT Current
    )
{
    PCONFIGURATION_COMPONENT_DATA CurrentEntry;

    if (Current) {
        CurrentEntry = CONTAINING_RECORD(Current,
                                         CONFIGURATION_COMPONENT_DATA,
                                         ComponentEntry);
        if (CurrentEntry->Parent) {
            return &CurrentEntry->Parent->ComponentEntry;
        }
    }
    return NULL;
}

ARC_STATUS
FwGetConfigurationData(
    IN PVOID ConfigurationData,
    IN PCONFIGURATION_COMPONENT Current
    )
{
    PCONFIGURATION_COMPONENT_DATA CurrentEntry;

    if (Current) {
        CurrentEntry = CONTAINING_RECORD(Current,
                                         CONFIGURATION_COMPONENT_DATA,
                                         ComponentEntry);
        RtlMoveMemory(ConfigurationData,
                      CurrentEntry->ConfigurationData,
                      Current->ConfigurationDataLength);
        return ESUCCESS;
    }
    return EINVAL;
}

//
// The mnemonics of the component types in ARC pathnames.
//

static PCHAR MnemonicTable[] = {
    "arc", "cpu", "fpu", "pic", "pdc", "sic", "sdc", "sc", "eisa", "tc", "scsi",
    "dti", "multi", "disk", "tape", "cdrom", "worm", "serial", "net", "video",
    "par", "point", "key", "audio", "other", "rdisk", "fdisk", "tape", "modem",
    "monitor", "print", "pointer", "keyboard", "term", "other", "line",
    "netper", "memory"
};

PCONFIGURATION_COMPONENT
FwGetComponent (
    IN PCHAR Pathname
    )

/*++

Routine Description:

    This routine searches the configuration tree for the component that best
    matches the Pathname string: each component of the path is matched in
    turn among the children of the last match, and when the string is
    exhausted or no child matches, the last match is returned.

--*/

{
    PCONFIGURATION_COMPONENT Component;
    PCONFIGURATION_COMPONENT MatchComponent;
    PCHAR PathString = Pathname;
    PCHAR MatchString;
    PCHAR Token;
    ULONG Key;

    MatchComponent = FwGetChild(NULL);
    do {
        for (Component = FwGetChild(MatchComponent);
             Component != NULL;
             Component = FwGetPeer(Component)) {

            Token = PathString;
            for (MatchString = MnemonicTable[Component->Type];
                 *MatchString != 0 && *MatchString == (CHAR)tolower(*Token);
                 MatchString += 1, Token += 1) {
            }

            if (*MatchString != 0 || *Token != '(') {
                continue;
            }

            for (Key = 0, Token += 1; *Token != ')' && *Token != 0; Token += 1) {
                Key = Key * 10 + *Token - '0';
            }

            if (Component->Key == Key) {
                PathString = Token + 1;
                MatchComponent = Component;
                break;
            }
        }
    } while (Component != NULL && *PathString != 0);

    return MatchComponent;
}

//
// Components added by programs, held in the firmware's memory.
//

#define ARC_ADDED_COMPONENTS 16

static CONFIGURATION_COMPONENT_DATA ArcAddedNode[ARC_ADDED_COMPONENTS];
static UCHAR ArcAddedData[ARC_ADDED_COMPONENTS][256];
static CHAR ArcAddedIdentifier[ARC_ADDED_COMPONENTS][64];
static BOOLEAN ArcAddedInUse[ARC_ADDED_COMPONENTS];

PCONFIGURATION_COMPONENT
FwAddChild (
    IN PCONFIGURATION_COMPONENT Current,
    IN PCONFIGURATION_COMPONENT Template,
    IN PVOID ConfigurationData OPTIONAL
    )

/*++

Routine Description:

    This routine adds a new component as a child of the specified component,
    or as the root if there is none, copying its template, identifier and
    configuration data.

Return Value:

    The new component, or NULL if there is no room for it.

--*/

{
    PCONFIGURATION_COMPONENT_DATA Node;
    ULONG Index;

    if (Template->ConfigurationDataLength > sizeof(ArcAddedData[0]) ||
        Template->IdentifierLength > sizeof(ArcAddedIdentifier[0])) {
        return NULL;
    }

    for (Index = 0; Index < ARC_ADDED_COMPONENTS && ArcAddedInUse[Index]; Index += 1) {
    }

    if (Index == ARC_ADDED_COMPONENTS) {
        return NULL;
    }

    ArcAddedInUse[Index] = TRUE;
    Node = &ArcAddedNode[Index];
    memset(Node, 0, sizeof(*Node));
    Node->ComponentEntry = *Template;
    if (Template->IdentifierLength != 0) {
        memcpy(ArcAddedIdentifier[Index], Template->Identifier, Template->IdentifierLength);
        Node->ComponentEntry.Identifier = ArcAddedIdentifier[Index];
    }

    if (ARGUMENT_PRESENT(ConfigurationData) && Template->ConfigurationDataLength != 0) {
        memcpy(ArcAddedData[Index], ConfigurationData, Template->ConfigurationDataLength);
        Node->ConfigurationData = ArcAddedData[Index];
    }

    if (Current == NULL) {
        ArcConfigTree = Node;
    } else {
        Link(CONTAINING_RECORD(Current, CONFIGURATION_COMPONENT_DATA, ComponentEntry), Node);
    }

    return &Node->ComponentEntry;
}

ARC_STATUS
FwDeleteComponent (
    IN PCONFIGURATION_COMPONENT ComponentToDelete
    )

/*++

Routine Description:

    This routine deletes a component that has no children.

Return Value:

    ESUCCESS, EACCES if the component has children, or EINVAL.

--*/

{
    PCONFIGURATION_COMPONENT_DATA Node;
    PCONFIGURATION_COMPONENT_DATA *Link;

    if (ComponentToDelete == NULL) {
        return EINVAL;
    }

    Node = CONTAINING_RECORD(ComponentToDelete, CONFIGURATION_COMPONENT_DATA, ComponentEntry);
    if (Node->Child != NULL) {
        return EACCES;
    }

    if (Node->Parent == NULL) {
        ArcConfigTree = NULL;
    } else {
        for (Link = &Node->Parent->Child; *Link != Node; Link = &(*Link)->Sibling) {
        }

        *Link = Node->Sibling;
    }

    if (Node >= &ArcAddedNode[0] && Node < &ArcAddedNode[ARC_ADDED_COMPONENTS]) {
        ArcAddedInUse[Node - &ArcAddedNode[0]] = FALSE;
    }

    Node->Parent = Node->Sibling = NULL;
    return ESUCCESS;
}

ARC_STATUS
FwSaveConfiguration (
    VOID
    )

/*++

Routine Description:

    This routine stores the configuration in nonvolatile storage. The Pi has
    none, so there is never space for it.

--*/

{
    return ENOSPC;
}

VOID
FwConfigurationInitialize (
    VOID
    )

/*++

Routine Description:

    This routine builds the configuration tree and initializes the
    configuration entries of the firmware vector.

--*/

{
    FwBuildConfigurationTree();
    SYSTEM_BLOCK->FirmwareVector[GetChildRoutine] = (PVOID)FwGetChild;
    SYSTEM_BLOCK->FirmwareVector[GetPeerRoutine] = (PVOID)FwGetPeer;
    SYSTEM_BLOCK->FirmwareVector[GetParentRoutine] = (PVOID)FwGetParent;
    SYSTEM_BLOCK->FirmwareVector[GetDataRoutine] = (PVOID)FwGetConfigurationData;
    SYSTEM_BLOCK->FirmwareVector[AddChildRoutine] = (PVOID)FwAddChild;
    SYSTEM_BLOCK->FirmwareVector[DeleteComponentRoutine] = (PVOID)FwDeleteComponent;
    SYSTEM_BLOCK->FirmwareVector[GetComponentRoutine] = (PVOID)FwGetComponent;
    SYSTEM_BLOCK->FirmwareVector[SaveConfigurationRoutine] = (PVOID)FwSaveConfiguration;
}

//
// crash_dump of config.txt, the Pi firmware's configuration on the card's FAT
// partition, which the firmware passes over (keys it does not know). With
// crash_dump=1 (or yes, true, on) and a memory limit, total_mem= (the Pi
// firmware's, in MB), the boot selection gets the CRASHDUMP load option: the
// SD card driver (bcmemmc) then sets NT's crash dumps up, whose file
// (MEMORY.DMP) and pagefile each take as much of C: as the memory. Without
// the limit, crash_dump is ignored: all the memory of a large board would
// not fit. Both are off by default.
//

#define CONFIG_TXT_PATH         "scsi(0)disk(0)rdisk(0)partition(1)\\config.txt"
#define CONFIG_TXT_SIZE         8192

static CHAR FwConfigText[CONFIG_TXT_SIZE + 1];

//
// The value of a "key=value" line (not case sensitive), or NULL.
//

static PCHAR
FwConfigValue (
    IN PCHAR Line,
    IN PCHAR Key
    )
{
    ULONG Index;

    while (*Line == ' ' || *Line == '\t') {
        Line += 1;
    }
    for (Index = 0; Key[Index] != 0 && tolower(Line[Index]) == Key[Index]; Index += 1) {
    }
    if (Key[Index] != 0) {
        return NULL;
    }
    for (Line += Index; *Line == ' ' || *Line == '\t'; Line += 1) {
    }
    if (*Line != '=') {
        return NULL;
    }
    for (Line += 1; *Line == ' ' || *Line == '\t'; Line += 1) {
    }
    return Line;
}

#ifdef _ARM64_
static ULONG FwConfigWidth, FwConfigHeight;
static ULONG FwInitialWidth, FwInitialHeight;

static ULONG
FwDisplayDimension(PCHAR Value)
{
    ULONG Size = 0;

    while (*Value >= '0' && *Value <= '9') {
        Size = Size * 10 + (*Value++ - '0');
        if (Size > 4096) {
            return 0;
        }
    }
    while (*Value == ' ' || *Value == '\t') {
        Value++;
    }
    return (*Value == 0 || *Value == '\r' || *Value == '#') ? Size : 0;
}

VOID
FwPi5DisplaySize(PULONG Width, PULONG Height)
{
    if (FwInitialWidth && FwInitialHeight) {
        // A second GET_PHYSICAL_SIZE can echo the failed request.
        *Width = FwInitialWidth;
        *Height = FwInitialHeight;
        return;
    }
    FwInitialWidth = *Width;
    FwInitialHeight = *Height;
    FwPrint("Pi 5: firmware %lux%lu, config.txt framebuffer %lux%lu\r\n",
            *Width, *Height, FwConfigWidth, FwConfigHeight);
    if (FwConfigWidth >= 640 && FwConfigHeight >= 480) {
        *Width = FwConfigWidth;
        *Height = FwConfigHeight;
    }
}

BOOLEAN
FwPi5RetainedFrame(ULONG Width, ULONG Height, ULONG Pitch, ULONG Size)
{
    // A padded scanline alone is valid. Check the entire original layout.
    return Width < FwInitialWidth && Height <= FwInitialHeight &&
           Pitch == FwInitialWidth * 4 && Pitch != 0 &&
           Size / Pitch == FwInitialHeight && Size % Pitch == 0;
}

VOID
FwInitializePi5Display(VOID)
{
    FwInitialWidth = FwInitialHeight = 0;
    FwCrashDumpRequested();
    DisplayOutput = DisplayBootInitialize() == ESUCCESS;
    if (!DisplayOutput && FwConfigWidth && FwConfigHeight) {
        FwPrint("Pi 5: retrying firmware display size\r\n");
        FwConfigWidth = FwConfigHeight = 0;
        DisplayOutput = DisplayBootInitialize() == ESUCCESS;
    }
    if (DisplayOutput) {
        FwAddDisplay();
        // Include the granted framebuffer in the allocator's exclusions.
        FwInitializeMemory();
    } else {
        FwPrint("Pi 5: display initialization failed\r\n");
    }
}
#endif

static UCHAR FwStatusLights = 0;
static BOOLEAN FwSdTrace = FALSE;
static BOOLEAN FwGrowVolume = FALSE;
static BOOLEAN FwCopyToNvme = FALSE;
static BOOLEAN FwProbeV3d = FALSE;
LONG FwBootCountdown = -1;

BOOLEAN
FwCrashDumpRequested (
    VOID
    )
{
    static BOOLEAN Read = FALSE, Requested = FALSE;
    ULONG FileId, Count, Length = 0, TotalMemory = 0;
    BOOLEAN CrashDump = FALSE;
#ifdef _ARM64_
    BOOLEAN DisplaySection = TRUE;
#endif
    PCHAR Line, End, Value;

    if (Read) {
        return Requested;
    }

    Read = TRUE;
    if (FwOpen(CONFIG_TXT_PATH, ArcOpenReadOnly, &FileId) != ESUCCESS) {
        return FALSE;
    }

    while (Length < CONFIG_TXT_SIZE &&
           FwRead(FileId, FwConfigText + Length, CONFIG_TXT_SIZE - Length, &Count) == ESUCCESS &&
           Count != 0) {
        Length += Count;
    }

    FwClose(FileId);
    FwConfigText[Length] = 0;
    ArcWlanData.WlanSettings[0] = 0;

    //
    // The last line of a key counts, as the Pi firmware takes its keys.
    //

    for (Line = FwConfigText; *Line != 0; Line = End) {
        for (End = Line; *End != 0 && *End != '\n'; End += 1) {
        }
        if (*End == '\n') {
            *End++ = 0;
        }

        //
        // The lines of the wireless adapter go to its driver with the
        // description of the controller (bcmwlanhw.h): it cannot always read
        // config.txt itself when it starts.
        //

        {
            PCHAR Key = Line;
            ULONG Used = strlen(ArcWlanData.WlanSettings), Size = strlen(Line);

            while (*Key == ' ' || *Key == '\t') {
                Key += 1;
            }

            if ((_strnicmp(Key, "wifi_", 5) == 0 || _strnicmp(Key, "debug_wifi", 10) == 0) &&
                Used + Size + 2 <= BCMWLAN_SETTINGS_SIZE) {
                memcpy(ArcWlanData.WlanSettings + Used, Line, Size);
                ArcWlanData.WlanSettings[Used + Size] = '\n';
                ArcWlanData.WlanSettings[Used + Size + 1] = 0;
            }
        }

#ifdef _ARM64_
        if (FwBcm2712) {
            PCHAR Key = Line;

            while (*Key == ' ' || *Key == '\t') {
                Key++;
            }
            if (*Key == '[') {
                DisplaySection = (_strnicmp(Key, "[all]", 5) == 0 ||
                                  _strnicmp(Key, "[pi5]", 5) == 0);
            } else if (DisplaySection && (Value = FwConfigValue(Key, "framebuffer_width")) != NULL) {
                FwConfigWidth = FwDisplayDimension(Value);
            } else if (DisplaySection && (Value = FwConfigValue(Key, "framebuffer_height")) != NULL) {
                FwConfigHeight = FwDisplayDimension(Value);
            }
        }
#endif
        if ((Value = FwConfigValue(Line, "crash_dump")) != NULL) {
            CrashDump = (BOOLEAN)(*Value == '1' || *Value == 'y' || *Value == 'Y' || *Value == 't' ||
                                  *Value == 'T' ||
                                  ((*Value == 'o' || *Value == 'O') &&
                                   (Value[1] == 'n' || Value[1] == 'N')));
        } else if ((Value = FwConfigValue(Line, "debug_lights")) != NULL) {
            FwStatusLights = (UCHAR)(*Value == '2' ? 2 : *Value == '1' ? 1 : 0);
        } else if ((Value = FwConfigValue(Line, "sd_trace")) != NULL) {
            FwSdTrace = (BOOLEAN)(*Value == '1');
        } else if ((Value = FwConfigValue(Line, "grow_volume")) != NULL) {
            FwGrowVolume = (BOOLEAN)(*Value == '1');
        } else if ((Value = FwConfigValue(Line, "copy_to_nvme")) != NULL) {
            FwCopyToNvme = (BOOLEAN)(*Value == '1');
        } else if ((Value = FwConfigValue(Line, "probe_v3d")) != NULL) {
            FwProbeV3d = (BOOLEAN)(*Value == '1');
        } else if ((Value = FwConfigValue(Line, "boot_countdown")) != NULL) {

            //
            // boot_countdown=N: the seconds the boot menu waits before it
            // starts the first selection (5 when the line is not there,
            // 0 at once, up to 999), over COUNTDOWN of the ARC environment.
            //

            if (*Value >= '0' && *Value <= '9') {
                for (FwBootCountdown = 0; *Value >= '0' && *Value <= '9' && FwBootCountdown < 100; Value += 1) {
                    FwBootCountdown = FwBootCountdown * 10 + (*Value - '0');
                }
            }
        } else if ((Value = FwConfigValue(Line, "total_mem")) != NULL) {
            for (TotalMemory = 0; *Value >= '0' && *Value <= '9'; Value += 1) {
                TotalMemory = TotalMemory * 10 + (*Value - '0');
            }
        }
    }

    Requested = (BOOLEAN)(CrashDump && TotalMemory != 0);
    return Requested;
}

BOOLEAN
FwGrowVolumeRequested (
    VOID
    )

/*++

Routine Description:

    This routine tells whether config.txt has grow_volume=1: the volume of the
    card is then given the size of the card, up to what its file allocation
    tables have entries for (32 GB as the card is made), before a system is
    started from it (FwSdGrowVolume, sdcard.c). Without it the volume stays as
    it was written, and the rest of the card is free for a second partition.

--*/

{
    FwCrashDumpRequested();
    return FwGrowVolume;
}

BOOLEAN
FwCopyToNvmeRequested (
    VOID
    )

/*++

Routine Description:

    This routine tells whether config.txt has copy_to_nvme=1: on a Raspberry
    Pi 5 with an NVMe drive on its connector the firmware then offers, before
    it starts a system, to copy the card onto the drive (FwCopyCardToDrive,
    sdcard.c), from which the board starts once the card is taken out.

--*/

{
    FwCrashDumpRequested();
    return FwCopyToNvme;
}

BOOLEAN
FwSdTraceRequested (
    VOID
    )

/*++

Routine Description:

    This routine tells whether config.txt has sd_trace=1: the load options SOS
    and SDTRACE, the trace of the SD card driver (bcmemmc) on the boot screen
    and the serial port, for a board on which it finds no disk.

--*/

{
    FwCrashDumpRequested();
    return FwSdTrace;
}

UCHAR
FwStatusLightsRequested (
    VOID
    )

/*++

Routine Description:

    This routine tells whether config.txt has debug_lights=1, the load option
    LIGHTS, the status lights of the HAL (hal\halarm\lights.c), or 2, LIGHTS=STOP:
    the lights, and a processor that is held stops the system.

--*/

{
    FwCrashDumpRequested();
    return FwStatusLights;
}

BOOLEAN
FwProbeV3dRequested (
    VOID
    )

/*++

Routine Description:

    This routine tells whether config.txt has probe_v3d=1: the 3D core of the
    board is given power and its identification shown under the boot menu
    (MailboxProbeV3d).

--*/

{
    FwCrashDumpRequested();
    return FwProbeV3d;
}
