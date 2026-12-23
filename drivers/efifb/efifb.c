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
    nothing here to set another by (the protocol is gone when the system
    runs). A direct colour frame buffer; no palette and no hardware
    pointer. The display driver is XP's framebuf.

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
// Define device extension structure.
//

typedef struct _HW_DEVICE_EXTENSION {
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
    // The mode the system starts in is the only one. Where the registry does
    // not name a whole mode (a size without a depth, or none: the window
    // manager then takes any mode of 640 by 480, which this one need not
    // be), the mode of the firmware is written as the default.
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

Arguments:

    HwDeviceExtension - Supplies a pointer to the miniport's device extension.

Return Value:

    Always returns TRUE since this routine can never fail.

--*/

{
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
    PVIDEO_MODE_INFORMATION modeInformation
    )

/*++

Routine Description:

    Describes the mode to the display driver.

--*/

{

    modeInformation->Length = sizeof(VIDEO_MODE_INFORMATION);
    modeInformation->ModeIndex = 0;
    modeInformation->VisScreenWidth = hwDeviceExtension->Width;
    modeInformation->VisScreenHeight = hwDeviceExtension->Height;
    modeInformation->ScreenStride = hwDeviceExtension->ScreenStride;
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
    ULONG inIoSpace;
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
    case IOCTL_VIDEO_QUERY_CURRENT_MODE:

        if (RequestPacket->OutputBufferLength <
            (RequestPacket->StatusBlock->Information =
                                    sizeof(VIDEO_MODE_INFORMATION))) {

            status = ERROR_INSUFFICIENT_BUFFER;
            break;
        }

        EfiModeInformation(hwDeviceExtension, RequestPacket->OutputBuffer);
        status = NO_ERROR;
        break;

    case IOCTL_VIDEO_QUERY_NUM_AVAIL_MODES:

        if (RequestPacket->OutputBufferLength <
            (RequestPacket->StatusBlock->Information = sizeof(VIDEO_NUM_MODES))) {

            status = ERROR_INSUFFICIENT_BUFFER;
            break;
        }

        ((PVIDEO_NUM_MODES)RequestPacket->OutputBuffer)->NumModes = 1;
        ((PVIDEO_NUM_MODES)RequestPacket->OutputBuffer)->ModeInformationLength =
            sizeof(VIDEO_MODE_INFORMATION);

        status = NO_ERROR;
        break;

    case IOCTL_VIDEO_SET_CURRENT_MODE:

        if (RequestPacket->InputBufferLength < sizeof(VIDEO_MODE)) {
            status = ERROR_INSUFFICIENT_BUFFER;
            break;
        }

        if ((((PVIDEO_MODE)RequestPacket->InputBuffer)->RequestedMode &
             ~(VIDEO_MODE_NO_ZERO_MEMORY | VIDEO_MODE_MAP_MEM_LINEAR)) != 0) {

            status = ERROR_INVALID_PARAMETER;
            break;
        }

        if (!(((PVIDEO_MODE)RequestPacket->InputBuffer)->RequestedMode &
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
