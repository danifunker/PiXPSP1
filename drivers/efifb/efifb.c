/*++

Module Name:

    efifb.c

Abstract:

    The video miniport driver of the frame buffer of UEFI firmware (ARM64):
    the 32-bit port's bcmvideo.c without the VideoCore.

    The firmware's graphics output protocol left a frame buffer of 32 bits a
    pixel in the mode it chose; the loader handed it to the kernel, which
    describes it as the display controller of the system: its identifier
    and configuration data (efivdeo.h). That is the one mode: there is
    protocol is gone when the system runs, so the frame buffer alone gives
    that one mode. A direct colour frame buffer; no palette and no hardware
    pointer. The display driver is XP's framebuf.

    One more mode has the size that the values CustomWidth and CustomHeight
    of the driver's Parameters key name, read each time the modes are
    counted: a program that makes the screen fit a window of any size (the
    guest service for a VMware machine, pixpvmt) writes it there, has the
    modes listed again and sets it.

    Where the frame buffer is the memory of a display device this driver
    knows the registers of, it offers the usual sizes of screen as well and
    sets them by those registers, 32 bits a pixel: the SVGA device of a
    VMware machine for ARM (15AD:0406: registers of 32 bits by their number
    in the memory of its first base address; believed when they give the
    size the firmware handed over) and the frame buffer in the memory of the
    guest that QEMU and UTM show at the start (ramfb: the configuration
    device of the machine takes where the picture is and its size; the
    driver keeps memory of its own for the larger pictures). The devices are
    looked for on PCI bus 0, QEMU's machine by its host bridge. A bug check
    and the end of the system get the firmware's mode back, which the HAL
    draws in.

Environment:

    Kernel mode

--*/

#include "dderror.h"
#include "devioctl.h"
#include "miniport.h"

#include "ntddvdeo.h"
#include "video.h"
#include "efivdeo.h"

//
// The identifier of the display controller component.
//

#define EFI_VIDEO_NAME          L"UEFI Frame Buffer"
#define EFI_VIDEO_NAME_LENGTH   (sizeof(EFI_VIDEO_NAME) - sizeof(WCHAR))

//
// The configuration data of a component follows the header of the full
// resource descriptor the registry keeps it in.
//

#define CONFIGURATION_DATA_OFFSET 8

//
// The display devices whose registers set a mode.
//

#define EFI_DEVICE_NONE         0
#define EFI_DEVICE_SVGA         1
#define EFI_DEVICE_RAMFB        2

#define SVGA_REGISTER_ENABLE            1
#define SVGA_REGISTER_WIDTH             2
#define SVGA_REGISTER_HEIGHT            3
#define SVGA_REGISTER_MAXIMUM_WIDTH     4
#define SVGA_REGISTER_MAXIMUM_HEIGHT    5
#define SVGA_REGISTER_BITS_PER_PIXEL    7
#define SVGA_REGISTER_RED_MASK          9
#define SVGA_REGISTER_GREEN_MASK        10
#define SVGA_REGISTER_BLUE_MASK         11
#define SVGA_REGISTER_BYTES_PER_LINE    12
#define SVGA_REGISTER_FRAME_OFFSET      14
#define SVGA_REGISTER_VIDEO_MEMORY      15
#define SVGA_REGISTER_FRAME_SIZE        16
#define SVGA_REGISTER_TRACES            45

//
// The configuration device of QEMU's virt machine (fw_cfg): where it is,
// its registers (big endian), the items of its directory, and what its file
// "etc/ramfb" takes.
//

#define QEMU_HOST_BRIDGE                0x00081B36
#if defined(_RISCV64_)
#define QEMU_CONFIGURATION_BASE         0x10100000
#else
#define QEMU_CONFIGURATION_BASE         0x09020000
#endif
#define QEMU_CONFIGURATION_DATA         0x00    // a byte at a time
#define QEMU_CONFIGURATION_SELECT       0x08    // 16 bits
#define QEMU_CONFIGURATION_DMA          0x10    // 64 bits, the upper half first
#define QEMU_ITEM_SIGNATURE             0x0000
#define QEMU_ITEM_FEATURES              0x0001
#define QEMU_ITEM_DIRECTORY             0x0019
#define QEMU_FEATURE_DMA                0x02
#define QEMU_DMA_ERROR                  0x01
#define QEMU_DMA_SELECT                 0x08
#define QEMU_DMA_WRITE                  0x10
#define QEMU_FORMAT_XRGB8888            0x34325258

#define EFI_SWAP32(Value)               ((((Value) & 0xFF) << 24) | (((Value) & 0xFF00) << 8) | \
                                         (((Value) >> 8) & 0xFF00) | (((Value) >> 24) & 0xFF))

typedef struct _QEMU_DMA_ACCESS {
    ULONG Control;
    ULONG Length;
    ULONG AddressHigh;
    ULONG AddressLow;
} QEMU_DMA_ACCESS, *PQEMU_DMA_ACCESS;

typedef struct _QEMU_RAMFB {
    ULONG AddressHigh;
    ULONG AddressLow;
    ULONG Format;
    ULONG Flags;
    ULONG Width;
    ULONG Height;
    ULONG Stride;
} QEMU_RAMFB, *PQEMU_RAMFB;

//
// Of the kernel, for the memory the configuration device reads and the
// frame buffer of the larger pictures.
//

PVOID
MmAllocateContiguousMemorySpecifyCache(
    SIZE_T NumberOfBytes,
    PHYSICAL_ADDRESS LowestAcceptableAddress,
    PHYSICAL_ADDRESS HighestAcceptableAddress,
    PHYSICAL_ADDRESS BoundaryAddressMultiple,
    ULONG CacheType
    );

PHYSICAL_ADDRESS
MmGetPhysicalAddress(
    PVOID BaseAddress
    );

#define EFI_MEMORY_NOT_CACHED           0

//
// Of the kernel, for the settings of the display the window manager reads.
//

typedef struct _EFI_QUERY_TABLE {
    PVOID QueryRoutine;
    ULONG Flags;
    PWSTR Name;
    PVOID EntryContext;
    ULONG DefaultType;
    PVOID DefaultData;
    ULONG DefaultLength;
} EFI_QUERY_TABLE, *PEFI_QUERY_TABLE;

typedef struct _EFI_STRING {
    USHORT Length;
    USHORT MaximumLength;
    PWSTR Buffer;
} EFI_STRING, *PEFI_STRING;

#define EFI_REGISTRY_ABSOLUTE           0
#define EFI_QUERY_REQUIRED              0x04
#define EFI_QUERY_DIRECT                0x20
#define EFI_REG_DWORD                   4

LONG
RtlQueryRegistryValues(
    ULONG RelativeTo,
    PWSTR Path,
    PEFI_QUERY_TABLE QueryTable,
    PVOID Context,
    PVOID Environment
    );

LONG
RtlCreateRegistryKey(
    ULONG RelativeTo,
    PWSTR Path
    );

LONG
RtlWriteRegistryValue(
    ULONG RelativeTo,
    PWSTR Path,
    PWSTR ValueName,
    ULONG ValueType,
    PVOID ValueData,
    ULONG ValueLength
    );

#define EFI_DEVICE_MAP          L"\\Registry\\Machine\\HARDWARE\\DEVICEMAP\\VIDEO"
#define EFI_CONTROL_SET         L"\\Registry\\Machine\\System\\CurrentControlSet\\"
#define EFI_PROFILE             L"\\Registry\\Machine\\System\\CurrentControlSet\\Hardware Profiles\\Current\\System\\CurrentControlSet\\"
#define EFI_MARK                L"PixpDisplayModes"
#define EFI_PARAMETERS          L"\\Registry\\Machine\\System\\CurrentControlSet\\Services\\efifb\\Parameters"

//
// Of the HAL: the configuration of the functions on PCI bus 0 (the port
// driver reads none for a driver whose adapter is not on that bus).
//

ULONG
HalGetBusDataByOffset(
    BUS_DATA_TYPE BusDataType,
    ULONG BusNumber,
    ULONG SlotNumber,
    PVOID Buffer,
    ULONG Offset,
    ULONG Length
    );

#define EFI_REGISTERS_LENGTH            0x1000
#define EFI_MAXIMUM_MODES               24

typedef struct _EFI_MODE {
    ULONG Width;
    ULONG Height;
    ULONG Stride;
} EFI_MODE, *PEFI_MODE;

//
// Define device extension structure.
//

typedef struct _HW_DEVICE_EXTENSION {
    ULONG Device;
    PUCHAR Registers;
    PHYSICAL_ADDRESS PhysicalFrameBase;
    PHYSICAL_ADDRESS FirmwarePhysicalFrame;
    PVOID FirmwareFrameAddress;
    PVOID OwnFrameAddress;
    PVOID RamFrameAddress;
    PUCHAR DmaAddress;
    PHYSICAL_ADDRESS DmaPhysical;
    ULONG RamfbItem;
    ULONG VideoMemory;
    ULONG MaximumWidth;
    ULONG MaximumHeight;
    ULONG ListedModes;
    ULONG ModeCount;
    ULONG CurrentMode;
    ULONG FirmwareMode;
    EFI_MODE Modes[EFI_MAXIMUM_MODES];
    PHYSICAL_ADDRESS PhysicalFrameAddress;
    ULONG FrameLength;
    PVOID FrameAddress;
    ULONG ScreenStride;
    ULONG Width;
    ULONG Height;
    ULONG RedMask;
    ULONG GreenMask;
    ULONG BlueMask;
} HW_DEVICE_EXTENSION, *PHW_DEVICE_EXTENSION;

//
// Function Prototypes
//
// Functions that start with 'Efi' are entry points for the OS port driver.
//

VP_STATUS
EfiFindAdapter(
    PVOID HwDeviceExtension,
    PVOID HwContext,
    PWSTR ArgumentString,
    PVIDEO_PORT_CONFIG_INFO ConfigInfo,
    PUCHAR Again
    );

BOOLEAN
EfiInitialize(
    PVOID HwDeviceExtension
    );

BOOLEAN
EfiStartIO(
    PVOID HwDeviceExtension,
    PVIDEO_REQUEST_PACKET RequestPacket
    );

VP_STATUS
EfiGetDeviceDataCallback(
    PVOID HwDeviceExtension,
    PVOID Context,
    VIDEO_DEVICE_DATA_TYPE DeviceDataType,
    PVOID Identifier,
    ULONG IdentifierLength,
    PVOID ConfigurationData,
    ULONG ConfigurationDataLength,
    PVOID ComponentInformation,
    ULONG ComponentInformationLength
    );

VP_STATUS
EfiRegistryCallback(
    PVOID HwDeviceExtension,
    PVOID Context,
    PWSTR ValueName,
    PVOID ValueData,
    ULONG ValueLength
    );

BOOLEAN
EfiResetHw(
    PVOID HwDeviceExtension,
    ULONG Columns,
    ULONG Rows
    );

ULONG
DriverEntry(
    PVOID Context1,
    PVOID Context2
    );

#if defined(ALLOC_PRAGMA)
#pragma alloc_text(PAGE,DriverEntry)
#pragma alloc_text(PAGE,EfiFindAdapter)
#pragma alloc_text(PAGE,EfiGetDeviceDataCallback)
#pragma alloc_text(PAGE,EfiRegistryCallback)
#pragma alloc_text(PAGE,EfiInitialize)
#pragma alloc_text(PAGE,EfiStartIO)
#endif


ULONG
DriverEntry (
    PVOID Context1,
    PVOID Context2
    )

/*++

Routine Description:

    Installable driver initialization entry point.
    This entry point is called directly by the I/O system.

Arguments:

    Context1 - First context value passed by the operating system. This is
        the value with which the miniport driver calls VideoPortInitialize().

    Context2 - Second context value passed by the operating system. This is
        the value with which the miniport driver calls VideoPortInitialize().

Return Value:

    Status from VideoPortInitialize()

--*/

{

    VIDEO_HW_INITIALIZATION_DATA hwInitData;

    VideoPortZeroMemory(&hwInitData, sizeof(VIDEO_HW_INITIALIZATION_DATA));

    hwInitData.HwInitDataSize = sizeof(VIDEO_HW_INITIALIZATION_DATA);
    hwInitData.HwFindAdapter = EfiFindAdapter;
    hwInitData.HwInitialize = EfiInitialize;
    hwInitData.HwStartIO = EfiStartIO;
    hwInitData.HwResetHw = EfiResetHw;
    hwInitData.HwDeviceExtensionSize = sizeof(HW_DEVICE_EXTENSION);

    //
    // The frame buffer is on the bus the kernel describes it under.
    //

    hwInitData.AdapterInterfaceType = Internal;

    return VideoPortInitialize(Context1,
                               Context2,
                               &hwInitData,
                               NULL);

} // end DriverEntry()


static
ULONG
EfiSvgaRead(
    PHW_DEVICE_EXTENSION hwDeviceExtension,
    ULONG Register
    )

{
    return VideoPortReadRegisterUlong((PULONG)(hwDeviceExtension->Registers + Register * sizeof(ULONG)));
}


static
VOID
EfiSvgaWrite(
    PHW_DEVICE_EXTENSION hwDeviceExtension,
    ULONG Register,
    ULONG Value
    )

{
    VideoPortWriteRegisterUlong((PULONG)(hwDeviceExtension->Registers + Register * sizeof(ULONG)), Value);
}


static
VOID
EfiQemuRead(
    PHW_DEVICE_EXTENSION hwDeviceExtension,
    ULONG Item,
    PUCHAR Buffer,
    ULONG Length
    )

/*++

Routine Description:

    Reads the start of an item of the configuration device.

--*/

{
    VideoPortWriteRegisterUshort((PUSHORT)(hwDeviceExtension->Registers + QEMU_CONFIGURATION_SELECT),
                                 (USHORT)(((Item & 0xFF) << 8) | ((Item >> 8) & 0xFF)));

    while (Length != 0) {
        *Buffer = VideoPortReadRegisterUchar(hwDeviceExtension->Registers + QEMU_CONFIGURATION_DATA);
        Buffer += 1;
        Length -= 1;
    }
}


static
BOOLEAN
EfiQemuSetFrame(
    PHW_DEVICE_EXTENSION hwDeviceExtension,
    PHYSICAL_ADDRESS Frame,
    PEFI_MODE mode
    )

/*++

Routine Description:

    Tells QEMU where the picture is and what its size is: writes the file
    "etc/ramfb" of the configuration device, which reads what it is given
    from memory by itself.

Return Value:

    FALSE if the device reports an error.

--*/

{
    PQEMU_DMA_ACCESS access = (PQEMU_DMA_ACCESS)hwDeviceExtension->DmaAddress;
    PQEMU_RAMFB ramfb = (PQEMU_RAMFB)(hwDeviceExtension->DmaAddress + 0x40);
    ULONG Wait;

    ramfb->AddressHigh = EFI_SWAP32((ULONG)Frame.HighPart);
    ramfb->AddressLow = EFI_SWAP32(Frame.LowPart);
    ramfb->Format = EFI_SWAP32(QEMU_FORMAT_XRGB8888);
    ramfb->Flags = 0;
    ramfb->Width = EFI_SWAP32(mode->Width);
    ramfb->Height = EFI_SWAP32(mode->Height);
    ramfb->Stride = EFI_SWAP32(mode->Stride);
    access->Length = EFI_SWAP32(sizeof(QEMU_RAMFB));
    access->AddressHigh = EFI_SWAP32((ULONG)hwDeviceExtension->DmaPhysical.HighPart);
    access->AddressLow = EFI_SWAP32(hwDeviceExtension->DmaPhysical.LowPart + 0x40);
    access->Control = EFI_SWAP32((hwDeviceExtension->RamfbItem << 16) | QEMU_DMA_SELECT | QEMU_DMA_WRITE);
    VideoPortWriteRegisterUlong((PULONG)(hwDeviceExtension->Registers + QEMU_CONFIGURATION_DMA),
                                EFI_SWAP32((ULONG)hwDeviceExtension->DmaPhysical.HighPart));

    VideoPortWriteRegisterUlong((PULONG)(hwDeviceExtension->Registers + QEMU_CONFIGURATION_DMA + 4),
                                EFI_SWAP32(hwDeviceExtension->DmaPhysical.LowPart));

    for (Wait = 0; Wait < 10000; Wait += 1) {
        if ((*(volatile ULONG *)&access->Control & ~EFI_SWAP32(QEMU_DMA_ERROR)) == 0) {
            break;
        }

        VideoPortStallExecution(10);
    }

    return (BOOLEAN)(access->Control == 0);
}


static
BOOLEAN
EfiSetDeviceMode(
    PHW_DEVICE_EXTENSION hwDeviceExtension,
    ULONG Mode
    )

/*++

Routine Description:

    Sets a mode by the registers of the display device and takes what the
    device says of it: the length of a line and where in its memory the
    picture starts. Nothing but the registers is touched (the routine also
    runs at a bug check).

Arguments:

    hwDeviceExtension - Supplies the device extension.

    Mode - Supplies the index of the mode.

Return Value:

    FALSE if the device did not take the mode as the list of modes describes
    it; the mode before it is set again then.

--*/

{
    PEFI_MODE mode = &hwDeviceExtension->Modes[Mode];
    PEFI_MODE old = &hwDeviceExtension->Modes[hwDeviceExtension->CurrentMode];
    ULONG Stride;

    switch (hwDeviceExtension->Device) {
    case EFI_DEVICE_SVGA:
        EfiSvgaWrite(hwDeviceExtension, SVGA_REGISTER_WIDTH, mode->Width);
        EfiSvgaWrite(hwDeviceExtension, SVGA_REGISTER_HEIGHT, mode->Height);
        EfiSvgaWrite(hwDeviceExtension, SVGA_REGISTER_BITS_PER_PIXEL, 32);
        EfiSvgaWrite(hwDeviceExtension, SVGA_REGISTER_ENABLE, 1);
        Stride = EfiSvgaRead(hwDeviceExtension, SVGA_REGISTER_BYTES_PER_LINE);
        if ((Stride != mode->Stride) ||
            (EfiSvgaRead(hwDeviceExtension, SVGA_REGISTER_WIDTH) != mode->Width) ||
            (EfiSvgaRead(hwDeviceExtension, SVGA_REGISTER_HEIGHT) != mode->Height)) {

            EfiSvgaWrite(hwDeviceExtension, SVGA_REGISTER_WIDTH, old->Width);
            EfiSvgaWrite(hwDeviceExtension, SVGA_REGISTER_HEIGHT, old->Height);
            EfiSvgaWrite(hwDeviceExtension, SVGA_REGISTER_BITS_PER_PIXEL, 32);
            EfiSvgaWrite(hwDeviceExtension, SVGA_REGISTER_ENABLE, 1);
            EfiSvgaWrite(hwDeviceExtension, SVGA_REGISTER_TRACES, 1);
            return FALSE;
        }

        //
        // The device follows the writes to its frame buffer by itself: no
        // command tells it of them.
        //

        EfiSvgaWrite(hwDeviceExtension, SVGA_REGISTER_TRACES, 1);
        hwDeviceExtension->PhysicalFrameAddress.QuadPart =
            hwDeviceExtension->PhysicalFrameBase.QuadPart +
            EfiSvgaRead(hwDeviceExtension, SVGA_REGISTER_FRAME_OFFSET);

        hwDeviceExtension->RedMask = EfiSvgaRead(hwDeviceExtension, SVGA_REGISTER_RED_MASK);
        hwDeviceExtension->GreenMask = EfiSvgaRead(hwDeviceExtension, SVGA_REGISTER_GREEN_MASK);
        hwDeviceExtension->BlueMask = EfiSvgaRead(hwDeviceExtension, SVGA_REGISTER_BLUE_MASK);
        break;

    case EFI_DEVICE_RAMFB:

        //
        // The firmware's mode in the firmware's frame buffer, the others in
        // the driver's memory.
        //

        if (!EfiQemuSetFrame(hwDeviceExtension,
                             Mode == hwDeviceExtension->FirmwareMode ?
                                 hwDeviceExtension->FirmwarePhysicalFrame : hwDeviceExtension->PhysicalFrameBase,
                             mode)) {

            return FALSE;
        }

        hwDeviceExtension->PhysicalFrameAddress = Mode == hwDeviceExtension->FirmwareMode ?
            hwDeviceExtension->FirmwarePhysicalFrame : hwDeviceExtension->PhysicalFrameBase;

        break;

    default:
        break;
    }

    hwDeviceExtension->CurrentMode = Mode;
    hwDeviceExtension->Width = mode->Width;
    hwDeviceExtension->Height = mode->Height;
    hwDeviceExtension->ScreenStride = mode->Stride;
    hwDeviceExtension->FrameLength = mode->Stride * mode->Height;
    return TRUE;
}


static
VOID
EfiFindDevice(
    PHW_DEVICE_EXTENSION hwDeviceExtension
    )

/*++

Routine Description:

    Looks on PCI bus 0 for a display device this driver sets modes of and
    that shows the frame buffer of the firmware (its registers give the
    width and the height handed over), and makes the list of modes: with
    such a device the usual sizes it has the memory for, the firmware's
    among them; without one the firmware's alone.

Arguments:

    hwDeviceExtension - Supplies the device extension, with the frame buffer
        of the firmware in it.

--*/

{
    static const USHORT Sizes[][2] = {
        { 800, 600 }, { 1024, 768 }, { 1152, 864 }, { 1280, 720 }, { 1280, 768 }, { 1280, 800 },
        { 1280, 960 }, { 1280, 1024 }, { 1360, 768 }, { 1400, 1050 }, { 1440, 900 }, { 1600, 900 },
        { 1600, 1200 }, { 1680, 1050 }, { 1920, 1080 }, { 1920, 1200 }, { 2048, 1536 }, { 2560, 1440 },
        { 2560, 1600 }
    };

    UCHAR Config[64];
    PHYSICAL_ADDRESS Base[6];
    PHYSICAL_ADDRESS Frame = hwDeviceExtension->PhysicalFrameAddress;
    PUCHAR Registers;
    ULONG Slot;
    ULONG Function;
    ULONG Index;
    ULONG Low;
    ULONG Vendor;
    ULONG MaximumWidth = 0;
    ULONG MaximumHeight = 0;
    ULONG Offset;
    ULONG Count;
    ULONG Item;
    UCHAR Entry[64];
    PHYSICAL_ADDRESS Lowest;
    PHYSICAL_ADDRESS Highest;
    static const ULONG Memories[] = { 2560 * 1600 * 4, 1920 * 1200 * 4, 1680 * 1050 * 4, 1280 * 1024 * 4 };
    PEFI_MODE mode;
    ULONG Found[4] = { 0, 0, 0, 0 };

    hwDeviceExtension->FirmwarePhysicalFrame = Frame;
    hwDeviceExtension->FirmwareFrameAddress = hwDeviceExtension->FrameAddress;
    for (Slot = 0; Slot < 32 && hwDeviceExtension->Device == EFI_DEVICE_NONE; Slot += 1) {
        for (Function = 0; Function < 8 && hwDeviceExtension->Device == EFI_DEVICE_NONE; Function += 1) {
            if (HalGetBusDataByOffset(PCIConfiguration, 0, Slot | (Function << 5), Config, 0, sizeof(Config)) !=
                sizeof(Config)) {

                continue;
            }

            Found[0] += 1;
            Vendor = Config[0] | (Config[1] << 8) | (Config[2] << 16) | ((ULONG)Config[3] << 24);
            if ((Vendor != 0x040615AD) && (Vendor != QEMU_HOST_BRIDGE)) {
                continue;
            }

            Found[1] = Vendor;

            //
            // The base addresses that are memory, those of 64 bits with
            // their upper halves.
            //

            for (Index = 0; Index < 6; Index += 1) {
                Low = Config[0x10 + Index * 4] | (Config[0x11 + Index * 4] << 8) | (Config[0x12 + Index * 4] << 16) |
                      ((ULONG)Config[0x13 + Index * 4] << 24);

                Base[Index].QuadPart = 0;
                if ((Low & 1) == 0) {
                    Base[Index].LowPart = Low & ~0xFUL;
                    if (((Low & 6) == 4) && (Index < 5)) {
                        Base[Index].HighPart = Config[0x14 + Index * 4] | (Config[0x15 + Index * 4] << 8) |
                                               (Config[0x16 + Index * 4] << 16) |
                                               ((LONG)Config[0x17 + Index * 4] << 24);

                        Base[Index + 1].QuadPart = 0;
                        Index += 1;
                    }
                }
            }

            if (Vendor == 0x040615AD) {
                if (Base[0].QuadPart == 0) {
                    continue;
                }

                Registers = VideoPortGetDeviceBase(hwDeviceExtension, Base[0], EFI_REGISTERS_LENGTH, 0);
                if (Registers == NULL) {
                    continue;
                }

                hwDeviceExtension->Registers = Registers;
                Offset = EfiSvgaRead(hwDeviceExtension, SVGA_REGISTER_FRAME_OFFSET);
                Found[2] = (EfiSvgaRead(hwDeviceExtension, SVGA_REGISTER_WIDTH) << 16) |
                           EfiSvgaRead(hwDeviceExtension, SVGA_REGISTER_HEIGHT);

                Found[3] = (EfiSvgaRead(hwDeviceExtension, SVGA_REGISTER_BITS_PER_PIXEL) << 24) | (Offset & 0xFFFFFF);
                if ((EfiSvgaRead(hwDeviceExtension, SVGA_REGISTER_WIDTH) != hwDeviceExtension->Width) ||
                    (EfiSvgaRead(hwDeviceExtension, SVGA_REGISTER_HEIGHT) != hwDeviceExtension->Height) ||
                    (EfiSvgaRead(hwDeviceExtension, SVGA_REGISTER_BITS_PER_PIXEL) != 32) ||
                    ((ULONGLONG)Frame.QuadPart < Offset)) {

                    hwDeviceExtension->Registers = NULL;
                    VideoPortFreeDeviceBase(hwDeviceExtension, Registers);
                    continue;
                }

                hwDeviceExtension->Device = EFI_DEVICE_SVGA;
                hwDeviceExtension->PhysicalFrameBase.QuadPart = Frame.QuadPart - Offset;

                //
                // The memory for a picture is the video memory of the
                // device: its register of the frame buffer's size gives
                // that of the present picture (1024 by 768 was all a VMware
                // machine then offered: Fusion, 2026-12-23).
                //

                hwDeviceExtension->VideoMemory = EfiSvgaRead(hwDeviceExtension, SVGA_REGISTER_VIDEO_MEMORY);
                MaximumWidth = EfiSvgaRead(hwDeviceExtension, SVGA_REGISTER_MAXIMUM_WIDTH);
                MaximumHeight = EfiSvgaRead(hwDeviceExtension, SVGA_REGISTER_MAXIMUM_HEIGHT);

            } else {

                //
                // QEMU's machine: its configuration device, if it has the
                // file of the frame buffer and reads memory by itself. The
                // frame buffer of the firmware is memory of the guest then.
                //

                Base[0].QuadPart = QEMU_CONFIGURATION_BASE;
                Registers = VideoPortGetDeviceBase(hwDeviceExtension, Base[0], EFI_REGISTERS_LENGTH, 0);
                if (Registers == NULL) {
                    continue;
                }

                hwDeviceExtension->Registers = Registers;
                EfiQemuRead(hwDeviceExtension, QEMU_ITEM_SIGNATURE, Entry, 4);
                Item = 0;
                if ((Entry[0] == 'Q') && (Entry[1] == 'E') && (Entry[2] == 'M') && (Entry[3] == 'U')) {
                    EfiQemuRead(hwDeviceExtension, QEMU_ITEM_FEATURES, Entry, 4);
                    if (Entry[0] & QEMU_FEATURE_DMA) {

                        //
                        // The directory is read in one run: the count, then
                        // entries of 64 bytes (size, item, a name of 56).
                        //

                        EfiQemuRead(hwDeviceExtension, QEMU_ITEM_DIRECTORY, Entry, 4);
                        Count = ((ULONG)Entry[0] << 24) | (Entry[1] << 16) | (Entry[2] << 8) | Entry[3];
                        for (Index = 0; Index < Count && Index < 256 && Item == 0; Index += 1) {
                            for (Offset = 0; Offset < 64; Offset += 1) {
                                Entry[Offset] = VideoPortReadRegisterUchar(Registers + QEMU_CONFIGURATION_DATA);
                            }

                            if (VideoPortCompareMemory(&Entry[8], "etc/ramfb", 10) == 10) {
                                Item = (Entry[4] << 8) | Entry[5];
                            }
                        }
                    }
                }

                //
                // A page the device reads the request from, and the frame
                // buffer of the larger pictures: as much as there is in one
                // piece, not cached (as the display driver has it mapped).
                //

                Lowest.QuadPart = 0;
                Highest.QuadPart = -1;
                if (Item != 0) {
                    hwDeviceExtension->DmaAddress = MmAllocateContiguousMemorySpecifyCache(0x1000, Lowest, Highest,
                                                                                           Lowest,
                                                                                           EFI_MEMORY_NOT_CACHED);
                }

                if (hwDeviceExtension->DmaAddress != NULL) {
                    for (Index = 0; Index < sizeof(Memories) / sizeof(Memories[0]); Index += 1) {
                        hwDeviceExtension->RamFrameAddress =
                            MmAllocateContiguousMemorySpecifyCache(Memories[Index], Lowest, Highest, Lowest,
                                                                   EFI_MEMORY_NOT_CACHED);

                        if (hwDeviceExtension->RamFrameAddress != NULL) {
                            hwDeviceExtension->VideoMemory = Memories[Index];
                            break;
                        }
                    }
                }

                Found[2] = Item;
                Found[3] = (Entry[0] << 8) | (hwDeviceExtension->DmaAddress != NULL);
                if (hwDeviceExtension->RamFrameAddress == NULL) {
                    hwDeviceExtension->Registers = NULL;
                    VideoPortFreeDeviceBase(hwDeviceExtension, Registers);
                    continue;
                }

                hwDeviceExtension->Device = EFI_DEVICE_RAMFB;
                hwDeviceExtension->RamfbItem = Item;
                hwDeviceExtension->DmaPhysical = MmGetPhysicalAddress(hwDeviceExtension->DmaAddress);
                hwDeviceExtension->PhysicalFrameBase = MmGetPhysicalAddress(hwDeviceExtension->RamFrameAddress);
                MaximumWidth = 2560;
                MaximumHeight = 1600;
            }
        }
    }

    //
    // The modes: the firmware's first, as the firmware gave it, then the
    // others with lines of four bytes a pixel.
    //

    mode = &hwDeviceExtension->Modes[0];
    mode->Width = hwDeviceExtension->Width;
    mode->Height = hwDeviceExtension->Height;
    mode->Stride = hwDeviceExtension->ScreenStride;
    hwDeviceExtension->FirmwareMode = 0;
    hwDeviceExtension->ModeCount = 1;
    if (hwDeviceExtension->Device != EFI_DEVICE_NONE) {
        for (Index = 0; Index < sizeof(Sizes) / sizeof(Sizes[0]); Index += 1) {
            if ((Sizes[Index][0] > MaximumWidth) || (Sizes[Index][1] > MaximumHeight) ||
                ((ULONG)Sizes[Index][0] * Sizes[Index][1] * sizeof(ULONG) > hwDeviceExtension->VideoMemory) ||
                ((Sizes[Index][0] == hwDeviceExtension->Width) && (Sizes[Index][1] == hwDeviceExtension->Height)) ||
                (hwDeviceExtension->ModeCount >= EFI_MAXIMUM_MODES - 1)) {

                continue;
            }

            mode = &hwDeviceExtension->Modes[hwDeviceExtension->ModeCount];
            mode->Width = Sizes[Index][0];
            mode->Height = Sizes[Index][1];
            mode->Stride = mode->Width * sizeof(ULONG);
            hwDeviceExtension->ModeCount += 1;
        }
    }

    hwDeviceExtension->CurrentMode = hwDeviceExtension->FirmwareMode;
    hwDeviceExtension->ListedModes = hwDeviceExtension->ModeCount;
    hwDeviceExtension->MaximumWidth = MaximumWidth;
    hwDeviceExtension->MaximumHeight = MaximumHeight;

    //
    // What was found, for whoever asks why a machine has the one mode:
    // the functions read on the bus, the device taken for a known one, and
    // two values of it (SVGA: the size, and the depth with the offset of
    // the picture; QEMU: the item of the file, and the features).
    //

    VideoPortSetRegistryParameters(hwDeviceExtension, L"PixpDisplayFound", Found, sizeof(Found));
    Found[0] = hwDeviceExtension->Device;
    Found[1] = hwDeviceExtension->ModeCount;
    Found[2] = hwDeviceExtension->VideoMemory;
    VideoPortSetRegistryParameters(hwDeviceExtension, L"PixpDisplayModes", Found, 3 * sizeof(ULONG));
}


static
VOID
EfiCustomMode(
    PHW_DEVICE_EXTENSION hwDeviceExtension
    )

/*++

Routine Description:

    Puts the mode of free size after the listed ones, if the registry names
    a size the display device can show that is not listed already.

--*/

{
    EFI_QUERY_TABLE Query[3];
    ULONG Width = 0;
    ULONG Height = 0;
    ULONG Index;
    PEFI_MODE mode;

    if ((hwDeviceExtension->Device == EFI_DEVICE_NONE) || (hwDeviceExtension->ListedModes >= EFI_MAXIMUM_MODES)) {
        return;
    }

    hwDeviceExtension->ModeCount = hwDeviceExtension->ListedModes;
    VideoPortZeroMemory(Query, sizeof(Query));
    Query[0].Flags = EFI_QUERY_DIRECT | EFI_QUERY_REQUIRED;
    Query[0].Name = L"CustomWidth";
    Query[0].EntryContext = &Width;
    Query[1].Flags = EFI_QUERY_DIRECT | EFI_QUERY_REQUIRED;
    Query[1].Name = L"CustomHeight";
    Query[1].EntryContext = &Height;
    if ((RtlQueryRegistryValues(EFI_REGISTRY_ABSOLUTE, EFI_PARAMETERS, Query, NULL, NULL) < 0) ||
        (Width < 640) || (Height < 480) ||
        (Width > hwDeviceExtension->MaximumWidth) || (Height > hwDeviceExtension->MaximumHeight) ||
        ((ULONGLONG)Width * Height * sizeof(ULONG) > hwDeviceExtension->VideoMemory)) {

        return;
    }

    //
    // Whole groups of eight pixels: with a width of 973 the picture of a
    // VMware machine was skewed and the system stopped soon after (0xEA;
    // Fusion, 2026-12-23).
    //

    Width &= ~7UL;
    for (Index = 0; Index < hwDeviceExtension->ListedModes; Index += 1) {
        if ((hwDeviceExtension->Modes[Index].Width == Width) && (hwDeviceExtension->Modes[Index].Height == Height)) {
            return;
        }
    }

    mode = &hwDeviceExtension->Modes[hwDeviceExtension->ListedModes];
    mode->Width = Width;
    mode->Height = Height;
    mode->Stride = Width * sizeof(ULONG);
    hwDeviceExtension->ModeCount = hwDeviceExtension->ListedModes + 1;
}


BOOLEAN
EfiResetHw(
    PVOID HwDeviceExtension,
    ULONG Columns,
    ULONG Rows
    )

/*++

Routine Description:

    Called when the system stops or ends (at any IRQL): the mode of the
    firmware is set again, in which the HAL draws.

Return Value:

    TRUE: there is nothing more for the caller to do.

--*/

{
    PHW_DEVICE_EXTENSION hwDeviceExtension = HwDeviceExtension;

    if ((hwDeviceExtension->Device != EFI_DEVICE_NONE) &&
        (hwDeviceExtension->CurrentMode != hwDeviceExtension->FirmwareMode)) {

        EfiSetDeviceMode(hwDeviceExtension, hwDeviceExtension->FirmwareMode);
    }

    return TRUE;
}


VP_STATUS
EfiFindAdapter(
    PVOID HwDeviceExtension,
    PVOID HwContext,
    PWSTR ArgumentString,
    PVIDEO_PORT_CONFIG_INFO ConfigInfo,
    PUCHAR Again
    )

/*++

Routine Description:

    This routine is called to determine if the adapter for this driver
    is present in the system. It is when the kernel described the firmware's
    frame buffer as the display controller.

Arguments:

    HwDeviceExtension - Supplies the miniport driver's adapter storage. This
        storage is initialized to zero before this call.

    HwContext - Supplies the context value which was passed to
        VideoPortInitialize().

    ArgumentString - Supplies a NULL terminated ASCII string. This string
        originates from the user.

    ConfigInfo - Returns the configuration information structure which is
        filled by the miniport driver.

    Again - Indicates if the miniport driver wants the port driver to call
        its VIDEO_HW_FIND_ADAPTER function again with a new device extension
        and the same config info.

Return Value:

    NO_ERROR if the adapter was found, ERROR_INVALID_PARAMETER otherwise.

--*/

{

    PHW_DEVICE_EXTENSION hwDeviceExtension = HwDeviceExtension;
    ULONG Value;

    if (ConfigInfo->Length < sizeof(VIDEO_PORT_CONFIG_INFO)) {
        return ERROR_INVALID_PARAMETER;
    }

    if (VideoPortGetDeviceData(HwDeviceExtension,
                               VpControllerData,
                               &EfiGetDeviceDataCallback,
                               ConfigInfo)) {

        VideoDebugPrint((2, "EfiFb: VideoPort get controller info failed\n"));
        return ERROR_INVALID_PARAMETER;
    }

    //
    // The mode the system starts in, and those of a display device whose
    // registers set more.
    //

    EfiFindDevice(hwDeviceExtension);

    //
    // Where the registry does
    // not name a whole mode (a size without a depth, or none: the window
    // manager then takes any mode of 640 by 480, which the firmware's need
    // not be), the mode of the firmware is written as the default.
    //

    if (VideoPortGetRegistryParameters(HwDeviceExtension,
                                       L"DefaultSettings.BitsPerPel",
                                       FALSE,
                                       EfiRegistryCallback,
                                       NULL) != NO_ERROR) {

        Value = hwDeviceExtension->Width;
        VideoPortSetRegistryParameters(HwDeviceExtension, L"DefaultSettings.XResolution", &Value, sizeof(ULONG));
        Value = hwDeviceExtension->Height;
        VideoPortSetRegistryParameters(HwDeviceExtension, L"DefaultSettings.YResolution", &Value, sizeof(ULONG));
        Value = 32;
        VideoPortSetRegistryParameters(HwDeviceExtension, L"DefaultSettings.BitsPerPel", &Value, sizeof(ULONG));
        Value = 1;
        VideoPortSetRegistryParameters(HwDeviceExtension, L"DefaultSettings.VRefresh", &Value, sizeof(ULONG));
        Value = 0;
        VideoPortSetRegistryParameters(HwDeviceExtension, L"DefaultSettings.Flags", &Value, sizeof(ULONG));
    }

    //
    // Clear out the Emulator entries and the state size since this driver
    // does not support them.
    //

    ConfigInfo->NumEmulatorAccessEntries = 0;
    ConfigInfo->EmulatorAccessEntries = NULL;
    ConfigInfo->EmulatorAccessEntriesContext = 0;

    ConfigInfo->VdmPhysicalVideoMemoryAddress.LowPart = 0x00000000;
    ConfigInfo->VdmPhysicalVideoMemoryAddress.HighPart = 0x00000000;
    ConfigInfo->VdmPhysicalVideoMemoryLength = 0x00000000;

    ConfigInfo->HardwareStateSize = 0;

    *Again = 0;
    return NO_ERROR;

} // end EfiFindAdapter()


VP_STATUS
EfiGetDeviceDataCallback(
    PVOID HwDeviceExtension,
    PVOID Context,
    VIDEO_DEVICE_DATA_TYPE DeviceDataType,
    PVOID Identifier,
    ULONG IdentifierLength,
    PVOID ConfigurationData,
    ULONG ConfigurationDataLength,
    PVOID ComponentInformation,
    ULONG ComponentInformationLength
    )

/*++

Routine Description:

    Callback routine for the VideoPortGetDeviceData function: the frame
    buffer of the display controller.

Arguments:

    HwDeviceExtension - Pointer to the miniport drivers device extension.

    Context - Context value passed to the VideoPortGetDeviceData function.

    DeviceDataType - The type of data that was requested in
        VideoPortGetDeviceData.

    Identifier - Pointer to a string that contains the name of the device.

    IdentifierLength - Length of the Identifier string.

    ConfigurationData - Pointer to the configuration data for the device or
        BUS.

    ConfigurationDataLength - Length of the data in the configurationData
        field.

    ComponentInformation - Undefined.

    ComponentInformationLength - Undefined.

Return Value:

    Returns NO_ERROR if the function completed properly.
    Returns ERROR_DEV_NOT_EXIST if we did not find the device.
    Returns ERROR_INVALID_PARAMETER otherwise.

--*/

{

    PHW_DEVICE_EXTENSION hwDeviceExtension = HwDeviceExtension;
    PEFI_VIDEO_CONFIGURATION_DATA videoData;
    VIDEO_ACCESS_RANGE accessRange;
    VP_STATUS status;

    if (DeviceDataType != VpControllerData) {
        return ERROR_INVALID_PARAMETER;
    }

    if (EFI_VIDEO_NAME_LENGTH !=
        VideoPortCompareMemory(Identifier,
                               EFI_VIDEO_NAME,
                               EFI_VIDEO_NAME_LENGTH)) {

        return ERROR_DEV_NOT_EXIST;
    }

    if (ConfigurationDataLength <
        CONFIGURATION_DATA_OFFSET + sizeof(EFI_VIDEO_CONFIGURATION_DATA)) {

        return ERROR_INVALID_PARAMETER;
    }

    videoData = (PEFI_VIDEO_CONFIGURATION_DATA)
                ((PUCHAR)ConfigurationData + CONFIGURATION_DATA_OFFSET);

    if ((videoData->Version != 1) ||
        (videoData->Width == 0) || (videoData->Height == 0) ||
        (videoData->PixelsPerScanLine < videoData->Width) ||
        (((ULONGLONG)videoData->PixelsPerScanLine * videoData->Height * sizeof(ULONG)) >
            videoData->FrameSize) ||
        (videoData->FrameSize > 0x7FFFFFFF)) {

        return ERROR_INVALID_PARAMETER;
    }

    //
    // The frame buffer is the one memory range of the adapter.
    //

    accessRange.RangeStart.QuadPart = (LONGLONG)videoData->FrameBase;
    accessRange.RangeLength = (ULONG)videoData->FrameSize;
    accessRange.RangeInIoSpace = 0;
    accessRange.RangeVisible = 0;
    accessRange.RangeShareable = 0;

    status = VideoPortVerifyAccessRanges(HwDeviceExtension,
                                         1,
                                         &accessRange);

    //
    // A frame buffer that is in the memory of a PCI function cannot be
    // claimed: the PCI driver holds the range for the function, which has
    // no driver of its own (the SVGA device of a VMware machine, whose
    // third base address is the frame buffer; text setup ended there with
    // "an error while initializing your computer's video", 0xC0000034:
    // Fusion, 2026-12-23). The range is the firmware's word for where the
    // picture is, and it is used unclaimed then.
    //

    if (status != NO_ERROR) {
        accessRange.RangeStart.QuadPart = (LONGLONG)videoData->FrameBase;
        accessRange.RangeLength = (ULONG)videoData->FrameSize;
    }

    hwDeviceExtension->PhysicalFrameAddress = accessRange.RangeStart;
    hwDeviceExtension->FrameLength = accessRange.RangeLength;
    hwDeviceExtension->ScreenStride = videoData->PixelsPerScanLine * sizeof(ULONG);
    hwDeviceExtension->Width = videoData->Width;
    hwDeviceExtension->Height = videoData->Height;
    hwDeviceExtension->RedMask = videoData->RedMask;
    hwDeviceExtension->GreenMask = videoData->GreenMask;
    hwDeviceExtension->BlueMask = videoData->BlueMask;

    //
    // Map the frame buffer into the system virtual address space so we
    // can clear it out.
    //
    // The frame buffer is memory, not registers: it is mapped write
    // combined. On ARM64 that is normal memory that is not cached, and the
    // other choice is device memory, where a store that is not aligned
    // (the display driver makes them) is an alignment fault.
    //

    if ((hwDeviceExtension->FrameAddress =
         VideoPortGetDeviceBase(hwDeviceExtension,
                                accessRange.RangeStart,
                                accessRange.RangeLength,
                                VIDEO_MEMORY_SPACE_P6CACHE)) == NULL) {

        return ERROR_INVALID_PARAMETER;
    }

    return NO_ERROR;

} // end EfiGetDeviceDataCallback()


VP_STATUS
EfiRegistryCallback(
    PVOID HwDeviceExtension,
    PVOID Context,
    PWSTR ValueName,
    PVOID ValueData,
    ULONG ValueLength
    )

/*++

Routine Description:

    Called for a value of the driver's registry key that is there
    (EfiFindAdapter asks for the default mode's): nothing to take from it.

--*/

{
    return NO_ERROR;
}


BOOLEAN
EfiInitialize(
    PVOID HwDeviceExtension
    )

/*++

Routine Description:

    This routine does one time initialization of the device. The firmware
    left the display showing the frame buffer, so there is nothing to set.

    With more modes than the firmware's, the firmware's is made the setting
    of the display where there is none: with no setting the window manager
    takes the mode nearest 640 by 480, and the screen would start smaller
    than the firmware left it. The settings are in the key of the hardware
    profile that goes with the key of this adapter, which is found in the
    device map by the mark EfiFindDevice left in it.

Arguments:

    HwDeviceExtension - Supplies a pointer to the miniport's device extension.

Return Value:

    Always returns TRUE since this routine can never fail.

--*/

{
    static WCHAR ValueNames[5][32] = {
        L"DefaultSettings.XResolution", L"DefaultSettings.YResolution", L"DefaultSettings.BitsPerPel",
        L"DefaultSettings.VRefresh", L"DefaultSettings.Flags"
    };

    PHW_DEVICE_EXTENSION hwDeviceExtension = HwDeviceExtension;
    EFI_QUERY_TABLE Query[2];
    EFI_STRING String;
    WCHAR Device[] = L"\\Device\\Video0";
    WCHAR Key[300];
    WCHAR Profile[420];
    LONG Binary[5];
    ULONG Values[5];
    ULONG Number;
    ULONG Index;
    ULONG Length;
    ULONG Prefix = sizeof(EFI_CONTROL_SET) / sizeof(WCHAR) - 1;
    ULONG Base = sizeof(EFI_PROFILE) / sizeof(WCHAR) - 1;

    if (hwDeviceExtension->ModeCount < 2) {
        return TRUE;
    }

    for (Number = 0; Number < 8; Number += 1) {
        Device[sizeof(Device) / sizeof(WCHAR) - 2] = (WCHAR)(L'0' + Number);
        VideoPortZeroMemory(Query, sizeof(Query));
        VideoPortZeroMemory(Key, sizeof(Key));
        String.Length = 0;
        String.MaximumLength = sizeof(Key) - sizeof(WCHAR);
        String.Buffer = Key;
        Query[0].Flags = EFI_QUERY_DIRECT | EFI_QUERY_REQUIRED;
        Query[0].Name = Device;
        Query[0].EntryContext = &String;
        if (RtlQueryRegistryValues(EFI_REGISTRY_ABSOLUTE, EFI_DEVICE_MAP, Query, NULL, NULL) < 0) {
            continue;
        }

        Length = String.Length / sizeof(WCHAR);
        Key[Length] = 0;

        //
        // This adapter's key has the mark, and is of the control set.
        //

        Binary[0] = -(LONG)sizeof(Binary);
        Query[0].Name = EFI_MARK;
        Query[0].EntryContext = Binary;
        if (RtlQueryRegistryValues(EFI_REGISTRY_ABSOLUTE, Key, Query, NULL, NULL) < 0) {
            continue;
        }

        if (Length <= Prefix || Base + Length - Prefix >= sizeof(Profile) / sizeof(WCHAR)) {
            break;
        }

        for (Index = 0; Index < Prefix; Index += 1) {
            if ((Key[Index] | 0x20) != (EFI_CONTROL_SET[Index] | 0x20)) {
                break;
            }
        }

        if (Index != Prefix) {
            break;
        }

        VideoPortMoveMemory(Profile, EFI_PROFILE, Base * sizeof(WCHAR));
        VideoPortMoveMemory(&Profile[Base], &Key[Prefix], (Length - Prefix + 1) * sizeof(WCHAR));
        Query[0].Name = ValueNames[0];
        Query[0].EntryContext = &Values[0];
        if (RtlQueryRegistryValues(EFI_REGISTRY_ABSOLUTE, Profile, Query, NULL, NULL) >= 0) {
            break;
        }

        //
        // No setting: the keys below the profile's control set are made,
        // one after the other, and the firmware's mode written.
        //

        Length = Base + Length - Prefix;
        for (Index = Base; Index <= Length; Index += 1) {
            if ((Profile[Index] == L'\\') || (Index == Length)) {
                Profile[Index] = 0;
                RtlCreateRegistryKey(EFI_REGISTRY_ABSOLUTE, Profile);
                if (Index != Length) {
                    Profile[Index] = L'\\';
                }
            }
        }

        Values[0] = hwDeviceExtension->Modes[hwDeviceExtension->FirmwareMode].Width;
        Values[1] = hwDeviceExtension->Modes[hwDeviceExtension->FirmwareMode].Height;
        Values[2] = 32;
        Values[3] = 1;
        Values[4] = 0;
        for (Index = 0; Index < 5; Index += 1) {
            RtlWriteRegistryValue(EFI_REGISTRY_ABSOLUTE, Profile, ValueNames[Index], EFI_REG_DWORD, &Values[Index],
                                  sizeof(ULONG));
        }

        break;
    }

    return TRUE;

} // end EfiInitialize()


static
ULONG
EfiMaskBits(
    ULONG Mask
    )

{
    ULONG Bits = 0;

    while (Mask != 0) {
        Bits += Mask & 1;
        Mask >>= 1;
    }

    return Bits;
}


static
VOID
EfiModeInformation(
    PHW_DEVICE_EXTENSION hwDeviceExtension,
    ULONG Mode,
    PVIDEO_MODE_INFORMATION modeInformation
    )

/*++

Routine Description:

    Describes a mode to the display driver.

--*/

{

    modeInformation->Length = sizeof(VIDEO_MODE_INFORMATION);
    modeInformation->ModeIndex = Mode;
    modeInformation->VisScreenWidth = hwDeviceExtension->Modes[Mode].Width;
    modeInformation->VisScreenHeight = hwDeviceExtension->Modes[Mode].Height;
    modeInformation->ScreenStride = hwDeviceExtension->Modes[Mode].Stride;
    modeInformation->NumberOfPlanes = 1;
    modeInformation->BitsPerPlane = 32;
    modeInformation->Frequency = 1;
    modeInformation->XMillimeter = 320;
    modeInformation->YMillimeter = 240;
    modeInformation->NumberRedBits = EfiMaskBits(hwDeviceExtension->RedMask);
    modeInformation->NumberGreenBits = EfiMaskBits(hwDeviceExtension->GreenMask);
    modeInformation->NumberBlueBits = EfiMaskBits(hwDeviceExtension->BlueMask);
    modeInformation->RedMask = hwDeviceExtension->RedMask;
    modeInformation->GreenMask = hwDeviceExtension->GreenMask;
    modeInformation->BlueMask = hwDeviceExtension->BlueMask;
    modeInformation->AttributeFlags = VIDEO_MODE_COLOR | VIDEO_MODE_GRAPHICS;
}


BOOLEAN
EfiStartIO(
    PVOID HwDeviceExtension,
    PVIDEO_REQUEST_PACKET RequestPacket
    )

/*++

Routine Description:

    This routine is the main execution routine for the miniport driver. It
    accepts a Video Request Packet, performs the request, and then returns
    with the appropriate status.

Arguments:

    HwDeviceExtension - Supplies a pointer to the miniport's device extension.

    RequestPacket - Pointer to the video request packet. This structure
        contains all the parameters passed to the VideoIoControl function.

Return Value:

    TRUE.

--*/

{

    PHW_DEVICE_EXTENSION hwDeviceExtension = HwDeviceExtension;
    PVIDEO_MEMORY_INFORMATION memoryInformation;
    PVIDEO_POINTER_CAPABILITIES pointerCapabilities;
    PVIDEO_MODE_INFORMATION modeInformation;
    PVOID frameAddress;
    ULONG inIoSpace;
    ULONG mode;
    VP_STATUS status;

    switch (RequestPacket->IoControlCode) {

    case IOCTL_VIDEO_MAP_VIDEO_MEMORY:

        if ((RequestPacket->OutputBufferLength <
             (RequestPacket->StatusBlock->Information =
                                    sizeof(VIDEO_MEMORY_INFORMATION))) ||
            (RequestPacket->InputBufferLength < sizeof(VIDEO_MEMORY))) {

            status = ERROR_INSUFFICIENT_BUFFER;
            break;
        }

        memoryInformation = RequestPacket->OutputBuffer;
        memoryInformation->VideoRamBase = ((PVIDEO_MEMORY)
                (RequestPacket->InputBuffer))->RequestedVirtualAddress;

        memoryInformation->VideoRamLength = hwDeviceExtension->FrameLength;
        inIoSpace = VIDEO_MEMORY_SPACE_P6CACHE;
        status = VideoPortMapMemory(hwDeviceExtension,
                                    hwDeviceExtension->PhysicalFrameAddress,
                                    &(memoryInformation->VideoRamLength),
                                    &inIoSpace,
                                    &(memoryInformation->VideoRamBase));

        memoryInformation->FrameBufferBase = memoryInformation->VideoRamBase;
        memoryInformation->FrameBufferLength = memoryInformation->VideoRamLength;
        break;

    case IOCTL_VIDEO_UNMAP_VIDEO_MEMORY:

        if (RequestPacket->InputBufferLength < sizeof(VIDEO_MEMORY)) {
            status = ERROR_INSUFFICIENT_BUFFER;
            break;
        }

        status = VideoPortUnmapMemory(hwDeviceExtension,
                                      ((PVIDEO_MEMORY)
                                       (RequestPacket->InputBuffer))->
                                           RequestedVirtualAddress,
                                      0);

        break;

    case IOCTL_VIDEO_QUERY_AVAIL_MODES:

        if (RequestPacket->OutputBufferLength <
            (RequestPacket->StatusBlock->Information =
                 hwDeviceExtension->ModeCount * sizeof(VIDEO_MODE_INFORMATION))) {

            status = ERROR_INSUFFICIENT_BUFFER;
            break;
        }

        modeInformation = RequestPacket->OutputBuffer;
        for (mode = 0; mode < hwDeviceExtension->ModeCount; mode += 1) {
            EfiModeInformation(hwDeviceExtension, mode, &modeInformation[mode]);
        }

        status = NO_ERROR;
        break;

    case IOCTL_VIDEO_QUERY_CURRENT_MODE:

        if (RequestPacket->OutputBufferLength <
            (RequestPacket->StatusBlock->Information =
                                    sizeof(VIDEO_MODE_INFORMATION))) {

            status = ERROR_INSUFFICIENT_BUFFER;
            break;
        }

        EfiModeInformation(hwDeviceExtension, hwDeviceExtension->CurrentMode, RequestPacket->OutputBuffer);
        status = NO_ERROR;
        break;

    case IOCTL_VIDEO_QUERY_NUM_AVAIL_MODES:

        if (RequestPacket->OutputBufferLength <
            (RequestPacket->StatusBlock->Information = sizeof(VIDEO_NUM_MODES))) {

            status = ERROR_INSUFFICIENT_BUFFER;
            break;
        }

        EfiCustomMode(hwDeviceExtension);
        ((PVIDEO_NUM_MODES)RequestPacket->OutputBuffer)->NumModes = hwDeviceExtension->ModeCount;
        ((PVIDEO_NUM_MODES)RequestPacket->OutputBuffer)->ModeInformationLength =
            sizeof(VIDEO_MODE_INFORMATION);

        status = NO_ERROR;
        break;

    case IOCTL_VIDEO_SET_CURRENT_MODE:

        if (RequestPacket->InputBufferLength < sizeof(VIDEO_MODE)) {
            status = ERROR_INSUFFICIENT_BUFFER;
            break;
        }

        mode = ((PVIDEO_MODE)RequestPacket->InputBuffer)->RequestedMode &
               ~(VIDEO_MODE_NO_ZERO_MEMORY | VIDEO_MODE_MAP_MEM_LINEAR);

        if (mode >= hwDeviceExtension->ModeCount) {
            status = ERROR_INVALID_PARAMETER;
            break;
        }

        //
        // Another mode than the present one is set by the registers of the
        // display device, and its frame buffer mapped in the place of the
        // present one's.
        //

        if ((mode != hwDeviceExtension->CurrentMode) ||
            (hwDeviceExtension->Modes[mode].Width != hwDeviceExtension->Width) ||
            (hwDeviceExtension->Modes[mode].Height != hwDeviceExtension->Height)) {

            if (!EfiSetDeviceMode(hwDeviceExtension, mode)) {
                status = ERROR_INVALID_PARAMETER;
                break;
            }

            if (hwDeviceExtension->OwnFrameAddress != NULL) {
                VideoPortFreeDeviceBase(hwDeviceExtension, hwDeviceExtension->OwnFrameAddress);
                hwDeviceExtension->OwnFrameAddress = NULL;
            }

            if (mode == hwDeviceExtension->FirmwareMode) {
                frameAddress = hwDeviceExtension->FirmwareFrameAddress;

            } else if (hwDeviceExtension->Device == EFI_DEVICE_RAMFB) {
                frameAddress = hwDeviceExtension->RamFrameAddress;

            } else {
                frameAddress = VideoPortGetDeviceBase(hwDeviceExtension,
                                                      hwDeviceExtension->PhysicalFrameAddress,
                                                      hwDeviceExtension->FrameLength,
                                                      VIDEO_MEMORY_SPACE_P6CACHE);

                hwDeviceExtension->OwnFrameAddress = frameAddress;
            }

            hwDeviceExtension->FrameAddress = frameAddress;
            if (frameAddress == NULL) {

                //
                // Not mapped here, the frame buffer is not cleared here.
                //

                status = NO_ERROR;
                break;
            }
        }

        if ((hwDeviceExtension->FrameAddress != NULL) &&
            !(((PVIDEO_MODE)RequestPacket->InputBuffer)->RequestedMode &
              VIDEO_MODE_NO_ZERO_MEMORY)) {

            VideoPortZeroDeviceMemory(hwDeviceExtension->FrameAddress,
                                      hwDeviceExtension->FrameLength);
        }

        status = NO_ERROR;
        break;

    case IOCTL_VIDEO_RESET_DEVICE:

        status = NO_ERROR;
        break;

    case IOCTL_VIDEO_QUERY_POINTER_CAPABILITIES:

        if (RequestPacket->OutputBufferLength <
            (RequestPacket->StatusBlock->Information =
                                    sizeof(VIDEO_POINTER_CAPABILITIES))) {

            status = ERROR_INSUFFICIENT_BUFFER;
            break;
        }

        pointerCapabilities = RequestPacket->OutputBuffer;
        pointerCapabilities->Flags = 0;
        pointerCapabilities->MaxWidth = 0;
        pointerCapabilities->MaxHeight = 0;
        pointerCapabilities->HWPtrBitmapStart = (ULONG)-1;
        pointerCapabilities->HWPtrBitmapEnd = (ULONG)-1;
        status = NO_ERROR;
        break;

    default:

        VideoDebugPrint((1, "EfiStartIO - invalid IOCTL %x\n",
                         RequestPacket->IoControlCode));

        status = ERROR_INVALID_FUNCTION;
        break;
    }

    RequestPacket->StatusBlock->Status = status;
    return TRUE;

} // end EfiStartIO()
