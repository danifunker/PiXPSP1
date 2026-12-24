/*++

Module Name:

    pixpuvc.c

Abstract:

    A video capture driver for a USB video class camera (the virtual camera
    of VMware Fusion, "VMware Virtual USB Video Device"): a minidriver of the
    stream class (stream.sys) with one capture stream, which the kernel
    streaming proxy shows to DirectShow as a capture device.

    XP has no driver of the class (its usbvideo.sys came later), and the
    library for cameras it has, usbcamd, takes its pipes from the first
    interface of a device, where a camera of the class has none: its video
    control interface has no endpoint, and its video streaming interface has
    the endpoint in an alternate setting only.

    What is done here:

    - The configuration is read: the video streaming interface, its
      alternate setting with the largest isochronous IN endpoint, and the
      first uncompressed format of it that is NV12 or YUY2, with the first
      frame size of that format.
    - A stream is negotiated with the probe and commit controls of the
      interface, the alternate setting is selected and the endpoint read
      with a few isochronous requests that are sent again as they come back.
    - Each packet has a payload header (its length, then flags: the frame
      toggle and the end of a frame); the payloads between two changes of the
      toggle are one picture. A picture of the right size is given to the
      read request that waits, as YUY2 (XP has a decoder for it, msyuv.dll;
      NV12 it cannot show); a picture nobody waits for is dropped and counted.

    One size and one rate: those the camera has first.

    The picture can be adjusted: the strength of the colours (Saturation,
    percent: 100 leaves them as the camera gives them), the brightness (-100
    to 100, added to the brightness of each pixel) and the contrast
    (percent). They are the standard properties of a video capture device
    (the property set of the video processing amplifier), which a program
    sets while the camera runs, and are kept as values of the driver's
    Parameters key. (VMware Fusion shows the guest's screen on a wide-gamut
    display of a Mac without colour management, which makes skin and walls
    pinker than the Mac's own picture of the same camera.)

    What the driver did last is kept as values of its service key (the
    status of each step of the start of a stream, the pictures received and
    dropped at its stop), for a camera it does not get a picture from.

Environment:

    Kernel mode

--*/

#include <strmini.h>
#include <ksmedia.h>
#include <usbdi.h>
#include <usbdlib.h>

//
// Of ntddk.h, which the headers above do not include (they are on wdm.h).
//

NTSYSAPI
NTSTATUS
NTAPI
RtlCreateRegistryKey(
    IN ULONG RelativeTo,
    IN PWSTR Path
    );

#define UVC_TAG                 'cvuP'

#define UVC_CLASS_VIDEO         0x0E
#define UVC_SUBCLASS_STREAMING  0x02
#define UVC_CS_INTERFACE        0x24
#define UVC_VS_FORMAT_UNCOMPRESSED 0x04
#define UVC_VS_FRAME_UNCOMPRESSED  0x05

#define UVC_SET_CUR             0x01
#define UVC_GET_CUR             0x81
#define UVC_VS_PROBE_CONTROL    0x01
#define UVC_VS_COMMIT_CONTROL   0x02
#define UVC_CONTROL_SIZE        26

#define UVC_HEADER_FRAME        0x01            // the toggle of the frame
#define UVC_HEADER_END          0x02            // the last payload of a frame
#define UVC_HEADER_ERROR        0x40

#define UVC_SOURCE_NV12         1
#define UVC_SOURCE_YUY2         2

//
// The isochronous requests: so many under way, of so many packets each:
// 20 ms of the stream. (The camera of a VMware machine takes 32 ms and
// ends the stream at more.)
//

#define UVC_TRANSFERS           5
#define UVC_FAILURES            64              // requests that fail in a row before the stream is left alone
#define UVC_PACKETS             32

typedef struct _UVC_TRANSFER {
    struct _UVC_DEVICE *Device;
    PIRP Irp;
    PURB Urb;
    PUCHAR Buffer;
    BOOLEAN Pending;
} UVC_TRANSFER, *PUVC_TRANSFER;

typedef struct _UVC_DEVICE {
    PDEVICE_OBJECT Lower;
    USBD_CONFIGURATION_HANDLE Configuration;
    USBD_PIPE_HANDLE Pipe;

    //
    // Of the configuration: the streaming interface, its alternate setting
    // and endpoint, and the format.
    //

    UCHAR Interface;
    UCHAR Alternate;
    UCHAR Endpoint;
    UCHAR FormatIndex;
    UCHAR FrameIndex;
    UCHAR Source;
    ULONG MaximumPacket;
    ULONG Width;
    ULONG Height;
    ULONG Interval;
    ULONG SourceSize;
    ULONG ImageSize;
    KS_DATARANGE_VIDEO Range;
    PKSDATAFORMAT Formats[1];

    //
    // The stream.
    //

    KSPIN_LOCK Lock;
    LIST_ENTRY Reads;
    PHW_STREAM_OBJECT Stream;
    KSSTATE State;
    BOOLEAN Streaming;
    BOOLEAN Stopping;
    ULONG Failures;
    LONG Outstanding;
    KEVENT Idle;
    UVC_TRANSFER Transfers[UVC_TRANSFERS];

    //
    // The picture being received.
    //

    PUCHAR Frame;
    ULONG FrameLength;
    UCHAR Toggle;
    BOOLEAN FrameStarted;
    BOOLEAN FrameBad;
    ULONGLONG Pictures;
    ULONGLONG Dropped;
    ULONG Packets;
    LONG Saturation;
    LONG Brightness;
    LONG Contrast;
    UCHAR Chroma[256];
    UCHAR Luma[256];
    ULONG ReadsAsked;
    ULONG ReadsGiven;
    ULONG StateHighest;
} UVC_DEVICE, *PUVC_DEVICE;

typedef struct _UVC_REQUEST {
    LIST_ENTRY Entry;
    PHW_STREAM_REQUEST_BLOCK Srb;
} UVC_REQUEST, *PUVC_REQUEST;

static const GUID UvcGuidNv12 = { 0x3231564E, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71 } };
static const GUID UvcGuidYuy2 = { 0x32595559, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71 } };
static const GUID UvcVideoInfo = { STATIC_KSDATAFORMAT_SPECIFIER_VIDEOINFO };
static const GUID UvcTypeVideo = { STATIC_KSDATAFORMAT_TYPE_VIDEO };
static const GUID UvcPinCapture = { STATIC_PINNAME_VIDEO_CAPTURE };
static const GUID UvcSetConnection = { STATIC_KSPROPSETID_Connection };
static const GUID UvcSetDropped = { STATIC_PROPSETID_VIDCAP_DROPPEDFRAMES };
static const GUID UvcSetProcAmp = { STATIC_PROPSETID_VIDCAP_VIDEOPROCAMP };

//
// The categories the device is registered in (the stream class makes its
// device interfaces of them): a capture device, of video.
//

static const GUID UvcCategories[] = {
    { STATIC_KSCATEGORY_VIDEO },
    { STATIC_KSCATEGORY_CAPTURE }
};

static KSTOPOLOGY UvcTopology = {
    SIZEOF_ARRAY(UvcCategories),
    (GUID *)UvcCategories,
    0,
    NULL,
    0,
    NULL,
    NULL,
    0
};

//
// The properties of the stream: how its buffers are to be, and the count
// of the pictures dropped.
//

DEFINE_KSPROPERTY_TABLE(UvcConnectionProperties)
{
    DEFINE_KSPROPERTY_ITEM(KSPROPERTY_CONNECTION_ALLOCATORFRAMING, TRUE, sizeof(KSPROPERTY), sizeof(KSALLOCATOR_FRAMING),
                           FALSE, NULL, 0, NULL, NULL, 0)
};

DEFINE_KSPROPERTY_TABLE(UvcDroppedProperties)
{
    DEFINE_KSPROPERTY_ITEM(KSPROPERTY_DROPPEDFRAMES_CURRENT, TRUE, sizeof(KSPROPERTY_DROPPEDFRAMES_CURRENT_S),
                           sizeof(KSPROPERTY_DROPPEDFRAMES_CURRENT_S), FALSE, NULL, 0, NULL, NULL, 0)
};

//
// The properties of the device: the adjustments of its picture.
//

DEFINE_KSPROPERTY_TABLE(UvcProcAmpProperties)
{
    DEFINE_KSPROPERTY_ITEM(KSPROPERTY_VIDEOPROCAMP_BRIGHTNESS, TRUE, sizeof(KSPROPERTY_VIDEOPROCAMP_S),
                           sizeof(KSPROPERTY_VIDEOPROCAMP_S), TRUE, NULL, 0, NULL, NULL, 0),
    DEFINE_KSPROPERTY_ITEM(KSPROPERTY_VIDEOPROCAMP_CONTRAST, TRUE, sizeof(KSPROPERTY_VIDEOPROCAMP_S),
                           sizeof(KSPROPERTY_VIDEOPROCAMP_S), TRUE, NULL, 0, NULL, NULL, 0),
    DEFINE_KSPROPERTY_ITEM(KSPROPERTY_VIDEOPROCAMP_SATURATION, TRUE, sizeof(KSPROPERTY_VIDEOPROCAMP_S),
                           sizeof(KSPROPERTY_VIDEOPROCAMP_S), TRUE, NULL, 0, NULL, NULL, 0)
};

DEFINE_KSPROPERTY_SET_TABLE(UvcDeviceProperties)
{
    DEFINE_KSPROPERTY_SET(&UvcSetProcAmp, SIZEOF_ARRAY(UvcProcAmpProperties), UvcProcAmpProperties, 0, NULL)
};

DEFINE_KSPROPERTY_SET_TABLE(UvcStreamProperties)
{
    DEFINE_KSPROPERTY_SET(&UvcSetConnection, SIZEOF_ARRAY(UvcConnectionProperties), UvcConnectionProperties, 0, NULL),
    DEFINE_KSPROPERTY_SET(&UvcSetDropped, SIZEOF_ARRAY(UvcDroppedProperties), UvcDroppedProperties, 0, NULL)
};

static VOID
UvcNote(
    PWSTR Name,
    ULONG Value
    )
{
    if (KeGetCurrentIrql() == PASSIVE_LEVEL) {
        RtlWriteRegistryValue(RTL_REGISTRY_SERVICES, L"pixpuvc", Name, REG_DWORD, &Value, sizeof(ULONG));
    }
}

static VOID
UvcTables(
    PUVC_DEVICE Device
    )

/*++

Routine Description:

    Makes the tables the pictures are adjusted by, of the three settings:
    each colour value keeps so many percent of its distance from the middle
    (grey); each brightness value so many percent of its distance from the
    middle, and the brightness is added. A picture being converted while
    they change has some of each.

--*/

{
    ULONG Index;
    LONG Value;

    if (Device->Saturation < 0) {
        Device->Saturation = 0;

    } else if (Device->Saturation > 200) {
        Device->Saturation = 200;
    }

    if (Device->Contrast < 0) {
        Device->Contrast = 0;

    } else if (Device->Contrast > 200) {
        Device->Contrast = 200;
    }

    if (Device->Brightness < -100) {
        Device->Brightness = -100;

    } else if (Device->Brightness > 100) {
        Device->Brightness = 100;
    }

    for (Index = 0; Index < 256; Index += 1) {
        Value = 128 + ((LONG)Index - 128) * Device->Saturation / 100;
        Device->Chroma[Index] = (UCHAR)(Value < 0 ? 0 : Value > 255 ? 255 : Value);
        Value = 128 + ((LONG)Index - 128) * Device->Contrast / 100 + Device->Brightness;
        Device->Luma[Index] = (UCHAR)(Value < 0 ? 0 : Value > 255 ? 255 : Value);
    }
}

static VOID
UvcSettings(
    PUVC_DEVICE Device,
    BOOLEAN Write
    )

/*++

Routine Description:

    Reads the settings of the picture from the driver's Parameters key, or
    writes them there. At passive level.

--*/

{
    RTL_QUERY_REGISTRY_TABLE Query[4];
    ULONG Value;

    if (Write) {
        RtlCreateRegistryKey(RTL_REGISTRY_SERVICES, L"pixpuvc\\Parameters");
        Value = (ULONG)Device->Saturation;
        RtlWriteRegistryValue(RTL_REGISTRY_SERVICES, L"pixpuvc\\Parameters", L"Saturation", REG_DWORD, &Value, sizeof(ULONG));
        Value = (ULONG)Device->Brightness;
        RtlWriteRegistryValue(RTL_REGISTRY_SERVICES, L"pixpuvc\\Parameters", L"Brightness", REG_DWORD, &Value, sizeof(ULONG));
        Value = (ULONG)Device->Contrast;
        RtlWriteRegistryValue(RTL_REGISTRY_SERVICES, L"pixpuvc\\Parameters", L"Contrast", REG_DWORD, &Value, sizeof(ULONG));
        return;
    }

    Device->Saturation = 100;
    Device->Brightness = 0;
    Device->Contrast = 100;
    RtlZeroMemory(Query, sizeof(Query));
    Query[0].Flags = RTL_QUERY_REGISTRY_DIRECT;
    Query[0].Name = L"Saturation";
    Query[0].EntryContext = &Device->Saturation;
    Query[1].Flags = RTL_QUERY_REGISTRY_DIRECT;
    Query[1].Name = L"Brightness";
    Query[1].EntryContext = &Device->Brightness;
    Query[2].Flags = RTL_QUERY_REGISTRY_DIRECT;
    Query[2].Name = L"Contrast";
    Query[2].EntryContext = &Device->Contrast;
    RtlQueryRegistryValues(RTL_REGISTRY_SERVICES, L"pixpuvc\\Parameters", Query, NULL, NULL);
    UvcTables(Device);
}

//
// Requests to the USB device.
//

static NTSTATUS
UvcSubmit(
    PUVC_DEVICE Device,
    PURB Urb
    )

/*++

Routine Description:

    Sends a request to the device and waits for it. At passive level.

--*/

{
    KEVENT Event;
    IO_STATUS_BLOCK IoStatus;
    PIRP Irp;
    NTSTATUS Status;

    KeInitializeEvent(&Event, NotificationEvent, FALSE);
    Irp = IoBuildDeviceIoControlRequest(IOCTL_INTERNAL_USB_SUBMIT_URB, Device->Lower, NULL, 0, NULL, 0, TRUE, &Event,
                                        &IoStatus);

    if (Irp == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    IoGetNextIrpStackLocation(Irp)->Parameters.Others.Argument1 = Urb;
    Status = IoCallDriver(Device->Lower, Irp);
    if (Status == STATUS_PENDING) {
        KeWaitForSingleObject(&Event, Executive, KernelMode, FALSE, NULL);
        Status = IoStatus.Status;
    }

    return Status;
}

static NTSTATUS
UvcGetDescriptor(
    PUVC_DEVICE Device,
    UCHAR Type,
    PVOID Buffer,
    ULONG Length,
    PULONG Returned
    )
{
    URB Urb;
    NTSTATUS Status;

    RtlZeroMemory(&Urb, sizeof(Urb));
    UsbBuildGetDescriptorRequest(&Urb, sizeof(struct _URB_CONTROL_DESCRIPTOR_REQUEST), Type, 0, 0, Buffer, NULL, Length,
                                 NULL);

    Status = UvcSubmit(Device, &Urb);
    *Returned = NT_SUCCESS(Status) ? Urb.UrbControlDescriptorRequest.TransferBufferLength : 0;
    return Status;
}

static NTSTATUS
UvcControl(
    PUVC_DEVICE Device,
    UCHAR Request,
    UCHAR Selector,
    PUCHAR Block,
    BOOLEAN In
    )

/*++

Routine Description:

    A request of the class to the streaming interface: the probe or the
    commit control, set or read.

--*/

{
    URB Urb;

    RtlZeroMemory(&Urb, sizeof(Urb));
    Urb.UrbHeader.Length = sizeof(struct _URB_CONTROL_VENDOR_OR_CLASS_REQUEST);
    Urb.UrbHeader.Function = URB_FUNCTION_CLASS_INTERFACE;
    Urb.UrbControlVendorClassRequest.TransferFlags = In ? USBD_TRANSFER_DIRECTION_IN | USBD_SHORT_TRANSFER_OK : 0;
    Urb.UrbControlVendorClassRequest.TransferBuffer = Block;
    Urb.UrbControlVendorClassRequest.TransferBufferLength = UVC_CONTROL_SIZE;
    Urb.UrbControlVendorClassRequest.Request = Request;
    Urb.UrbControlVendorClassRequest.Value = (USHORT)(Selector << 8);
    Urb.UrbControlVendorClassRequest.Index = Device->Interface;
    return UvcSubmit(Device, &Urb);
}

static NTSTATUS
UvcSelectAlternate(
    PUVC_DEVICE Device,
    UCHAR Alternate
    )

/*++

Routine Description:

    Selects an alternate setting of the streaming interface: the one with
    the endpoint, whose pipe is kept, or the one without.

--*/

{
    UCHAR Memory[GET_SELECT_INTERFACE_REQUEST_SIZE(1)];
    PURB Urb = (PURB)Memory;
    ULONG Pipes = Alternate != 0 ? 1 : 0;
    NTSTATUS Status;

    RtlZeroMemory(Memory, sizeof(Memory));
    Urb->UrbHeader.Length = (USHORT)GET_SELECT_INTERFACE_REQUEST_SIZE(Pipes);
    Urb->UrbHeader.Function = URB_FUNCTION_SELECT_INTERFACE;
    Urb->UrbSelectInterface.ConfigurationHandle = Device->Configuration;
    Urb->UrbSelectInterface.Interface.Length = (USHORT)GET_USBD_INTERFACE_SIZE(Pipes);
    Urb->UrbSelectInterface.Interface.InterfaceNumber = Device->Interface;
    Urb->UrbSelectInterface.Interface.AlternateSetting = Alternate;
    if (Pipes != 0) {
        Urb->UrbSelectInterface.Interface.Pipes[0].MaximumTransferSize = Device->MaximumPacket * UVC_PACKETS;
    }

    Status = UvcSubmit(Device, Urb);
    Device->Pipe = NULL;
    if (NT_SUCCESS(Status) && Pipes != 0) {
        if (Urb->UrbSelectInterface.Interface.NumberOfPipes < 1) {
            return STATUS_DEVICE_CONFIGURATION_ERROR;
        }

        Device->Pipe = Urb->UrbSelectInterface.Interface.Pipes[0].PipeHandle;
    }

    return Status;
}

static BOOLEAN
UvcParse(
    PUVC_DEVICE Device,
    PUCHAR Configuration,
    ULONG Length
    )

/*++

Routine Description:

    Reads the configuration: the video streaming interface, the alternate
    setting of it with the largest isochronous IN endpoint, and the first
    uncompressed format of NV12 or YUY2 with its first frame size.

Return Value:

    TRUE if the device has all of that.

--*/

{
    ULONG Offset = 0;
    ULONG Size;
    ULONG Best = 0;
    UCHAR Interface = 0xFF;
    UCHAR Alternate = 0;
    UCHAR Format = 0;
    BOOLEAN Streaming = FALSE;
    PUCHAR Item;

    while (Offset + 2 <= Length && Configuration[Offset] >= 2 && Offset + Configuration[Offset] <= Length) {
        Item = Configuration + Offset;
        Offset += Item[0];
        if (Item[1] == USB_INTERFACE_DESCRIPTOR_TYPE && Item[0] >= 9) {
            Streaming = (BOOLEAN)(Item[5] == UVC_CLASS_VIDEO && Item[6] == UVC_SUBCLASS_STREAMING &&
                                  (Interface == 0xFF || Interface == Item[2]));

            if (Streaming) {
                Interface = Item[2];
                Alternate = Item[3];
            }

        } else if (!Streaming) {
            continue;

        } else if (Item[1] == USB_ENDPOINT_DESCRIPTOR_TYPE && Item[0] >= 7) {
            if ((Item[2] & 0x80) != 0 && (Item[3] & 3) == USB_ENDPOINT_TYPE_ISOCHRONOUS) {
                Size = (Item[4] | (Item[5] << 8));
                Size = (Size & 0x7FF) * (1 + ((Size >> 11) & 3));
                if (Size > Best) {
                    Best = Size;
                    Device->Alternate = Alternate;
                    Device->Endpoint = Item[2];
                    Device->MaximumPacket = Size;
                }
            }

        } else if (Item[1] == UVC_CS_INTERFACE && Item[2] == UVC_VS_FORMAT_UNCOMPRESSED && Item[0] >= 27) {

            //
            // A format: its index, and the GUID of its pixels.
            //

            Format = 0;
            if (Device->Source == 0) {
                if (RtlCompareMemory(Item + 5, &UvcGuidNv12, sizeof(GUID)) == sizeof(GUID)) {
                    Device->Source = UVC_SOURCE_NV12;
                    Device->FormatIndex = Format = Item[3];

                } else if (RtlCompareMemory(Item + 5, &UvcGuidYuy2, sizeof(GUID)) == sizeof(GUID)) {
                    Device->Source = UVC_SOURCE_YUY2;
                    Device->FormatIndex = Format = Item[3];
                }
            }

        } else if (Item[1] == UVC_CS_INTERFACE && Item[2] == UVC_VS_FRAME_UNCOMPRESSED && Item[0] >= 26 &&
                   Format != 0 && Device->Width == 0) {

            //
            // The first frame size of the format taken, with its default interval.
            //

            Device->FrameIndex = Item[3];
            Device->Width = Item[5] | (Item[6] << 8);
            Device->Height = Item[7] | (Item[8] << 8);
            Device->Interval = Item[21] | (Item[22] << 8) | (Item[23] << 16) | ((ULONG)Item[24] << 24);
        }
    }

    if (Interface == 0xFF || Best == 0 || Device->Source == 0 || Device->Width == 0 || Device->Height == 0 ||
        (Device->Width & 1) != 0 || (Device->Height & 1) != 0 || Device->Width > 4096 || Device->Height > 4096) {

        return FALSE;
    }

    if (Device->Interval == 0) {
        Device->Interval = 333333;
    }

    Device->Interface = Interface;
    Device->ImageSize = Device->Width * Device->Height * 2;
    Device->SourceSize = Device->Source == UVC_SOURCE_NV12 ? Device->Width * Device->Height * 3 / 2 : Device->ImageSize;
    return TRUE;
}

static VOID
UvcMakeRange(
    PUVC_DEVICE Device
    )

/*++

Routine Description:

    Describes the one format of the stream: YUY2 pictures of the camera's
    size at the camera's rate.

--*/

{
    PKS_DATARANGE_VIDEO Range = &Device->Range;
    PKS_VIDEO_STREAM_CONFIG_CAPS Caps = &Range->ConfigCaps;
    PKS_VIDEOINFOHEADER Video = &Range->VideoInfoHeader;

    RtlZeroMemory(Range, sizeof(KS_DATARANGE_VIDEO));
    Range->DataRange.FormatSize = sizeof(KS_DATARANGE_VIDEO);
    Range->DataRange.SampleSize = Device->ImageSize;
    Range->DataRange.MajorFormat = UvcTypeVideo;
    Range->DataRange.SubFormat = UvcGuidYuy2;
    Range->DataRange.Specifier = UvcVideoInfo;
    Range->bFixedSizeSamples = TRUE;
    Range->bTemporalCompression = FALSE;
    Caps->guid = UvcVideoInfo;
    Caps->InputSize.cx = Device->Width;
    Caps->InputSize.cy = Device->Height;
    Caps->MinCroppingSize = Caps->InputSize;
    Caps->MaxCroppingSize = Caps->InputSize;
    Caps->CropGranularityX = 1;
    Caps->CropGranularityY = 1;
    Caps->CropAlignX = 1;
    Caps->CropAlignY = 1;
    Caps->MinOutputSize = Caps->InputSize;
    Caps->MaxOutputSize = Caps->InputSize;
    Caps->OutputGranularityX = 1;
    Caps->OutputGranularityY = 1;
    Caps->MinFrameInterval = Device->Interval;
    Caps->MaxFrameInterval = Device->Interval;
    Caps->MinBitsPerSecond = (ULONG)((ULONGLONG)Device->ImageSize * 8 * 10000000 / Device->Interval);
    Caps->MaxBitsPerSecond = Caps->MinBitsPerSecond;
    Video->dwBitRate = Caps->MinBitsPerSecond;
    Video->AvgTimePerFrame = Device->Interval;
    Video->bmiHeader.biSize = sizeof(KS_BITMAPINFOHEADER);
    Video->bmiHeader.biWidth = Device->Width;
    Video->bmiHeader.biHeight = Device->Height;
    Video->bmiHeader.biPlanes = 1;
    Video->bmiHeader.biBitCount = 16;
    Video->bmiHeader.biCompression = 0x32595559;
    Video->bmiHeader.biSizeImage = Device->ImageSize;
    Device->Formats[0] = (PKSDATAFORMAT)Range;
}

static BOOLEAN
UvcFormatIsOurs(
    PUVC_DEVICE Device,
    PKSDATAFORMAT Format
    )
{
    PKS_DATAFORMAT_VIDEOINFOHEADER Video = (PKS_DATAFORMAT_VIDEOINFOHEADER)Format;

    if (Format->FormatSize < sizeof(KS_DATAFORMAT_VIDEOINFOHEADER) ||
        !IsEqualGUID(&Format->MajorFormat, &UvcTypeVideo) || !IsEqualGUID(&Format->SubFormat, &UvcGuidYuy2) ||
        !IsEqualGUID(&Format->Specifier, &UvcVideoInfo)) {

        return FALSE;
    }

    return (BOOLEAN)(Video->VideoInfoHeader.bmiHeader.biWidth == (LONG)Device->Width &&
                     Video->VideoInfoHeader.bmiHeader.biHeight == (LONG)Device->Height &&
                     Video->VideoInfoHeader.bmiHeader.biBitCount == 16 &&
                     Video->VideoInfoHeader.bmiHeader.biCompression == 0x32595559);
}

//
// Pictures.
//

static VOID
UvcConvert(
    PUVC_DEVICE Device,
    PUCHAR To
    )

/*++

Routine Description:

    Writes the picture received as YUY2: of NV12 (a plane of brightness,
    then a plane of half the lines with the two colour values of each two
    by two pixels side by side) each line takes its brightness and the
    colour line it shares with its neighbour.

--*/

{
    PUCHAR Y = Device->Frame;
    PUCHAR Colour;
    ULONG Row;
    ULONG Column;

    if (Device->Source == UVC_SOURCE_YUY2) {
        for (Row = 0; Row < Device->ImageSize; Row += 2) {
            To[Row] = Device->Luma[Y[Row]];
            To[Row + 1] = Device->Chroma[Y[Row + 1]];
        }

        return;
    }

    for (Row = 0; Row < Device->Height; Row += 1) {
        Colour = Device->Frame + Device->Width * Device->Height + (Row / 2) * Device->Width;
        for (Column = 0; Column < Device->Width; Column += 2) {
            To[0] = Device->Luma[Y[0]];
            To[1] = Device->Chroma[Colour[0]];
            To[2] = Device->Luma[Y[1]];
            To[3] = Device->Chroma[Colour[1]];
            To += 4;
            Y += 2;
            Colour += 2;
        }
    }
}

static VOID
UvcPictureDone(
    PUVC_DEVICE Device
    )

/*++

Routine Description:

    A whole picture is there: the read request that waits longest gets it;
    with none waiting it is dropped. With the lock of the device, which is
    given up for the completion.

--*/

{
    PHW_STREAM_REQUEST_BLOCK Srb;
    PKSSTREAM_HEADER Header;
    PUVC_REQUEST Request;
    KIRQL Irql;

    Device->Pictures += 1;
    if (IsListEmpty(&Device->Reads) || Device->State != KSSTATE_RUN) {
        Device->Dropped += 1;
        return;
    }

    Request = CONTAINING_RECORD(RemoveHeadList(&Device->Reads), UVC_REQUEST, Entry);
    Srb = Request->Srb;
    Header = Srb->CommandData.DataBufferArray;
    if (Header->FrameExtent < Device->ImageSize || Header->Data == NULL) {
        Srb->Status = STATUS_BUFFER_TOO_SMALL;
        Header->DataUsed = 0;

    } else {
        UvcConvert(Device, (PUCHAR)Header->Data);
        Header->DataUsed = Device->ImageSize;
        Header->OptionsFlags = KSSTREAM_HEADER_OPTIONSF_SPLICEPOINT;
        Header->PresentationTime.Time = 0;
        Header->Duration = 0;
        Srb->Status = STATUS_SUCCESS;
        Device->ReadsGiven += 1;
    }

    Irql = KeGetCurrentIrql();
    KeReleaseSpinLockFromDpcLevel(&Device->Lock);
    StreamClassStreamNotification(StreamRequestComplete, Srb->StreamObject, Srb);
    KeAcquireSpinLockAtDpcLevel(&Device->Lock);
}

static VOID
UvcPacket(
    PUVC_DEVICE Device,
    PUCHAR Data,
    ULONG Length
    )

/*++

Routine Description:

    A packet of the endpoint: its payload header, then a piece of the
    picture. A change of the toggle starts a picture; the end flag, or the
    change without it, ends one. With the lock of the device.

--*/

{
    ULONG Header;
    UCHAR Flags;

    if (Length < 2 || Data[0] < 2 || Data[0] > Length) {
        return;
    }

    Device->Packets += 1;
    Header = Data[0];
    Flags = Data[1];
    if (!Device->FrameStarted || (Flags & UVC_HEADER_FRAME) != Device->Toggle) {

        //
        // A new picture. One before it that had no end flag is whole if it has the size.
        //

        if (Device->FrameStarted && !Device->FrameBad && Device->FrameLength == Device->SourceSize) {
            UvcPictureDone(Device);
        }

        Device->FrameStarted = TRUE;
        Device->FrameBad = FALSE;
        Device->FrameLength = 0;
        Device->Toggle = Flags & UVC_HEADER_FRAME;
    }

    if (Flags & UVC_HEADER_ERROR) {
        Device->FrameBad = TRUE;
    }

    Length -= Header;
    if (Device->FrameLength + Length > Device->SourceSize) {
        Device->FrameBad = TRUE;
        Length = Device->SourceSize - Device->FrameLength;
    }

    RtlCopyMemory(Device->Frame + Device->FrameLength, Data + Header, Length);
    Device->FrameLength += Length;
    if (Flags & UVC_HEADER_END) {
        if (!Device->FrameBad && Device->FrameLength == Device->SourceSize) {
            UvcPictureDone(Device);

        } else {
            Device->Dropped += 1;
        }

        //
        // The next packet with data starts a picture whatever its toggle.
        //

        Device->FrameStarted = FALSE;
    }
}

static VOID
UvcSend(
    PUVC_TRANSFER Transfer
    );

static NTSTATUS
UvcTransferDone(
    PDEVICE_OBJECT DeviceObject,
    PIRP Irp,
    PVOID Context
    )

/*++

Routine Description:

    An isochronous request came back: its packets are taken, and it is sent
    again unless the stream is being stopped.

--*/

{
    PUVC_TRANSFER Transfer = Context;
    PUVC_DEVICE Device = Transfer->Device;
    PURB Urb = Transfer->Urb;
    BOOLEAN Again;
    ULONG Index;
    KIRQL Irql;

    KeAcquireSpinLock(&Device->Lock, &Irql);
    if (NT_SUCCESS(Irp->IoStatus.Status) && !Device->Stopping) {
        for (Index = 0; Index < Urb->UrbIsochronousTransfer.NumberOfPackets; Index += 1) {
            if (USBD_SUCCESS(Urb->UrbIsochronousTransfer.IsoPacket[Index].Status) &&
                Urb->UrbIsochronousTransfer.IsoPacket[Index].Length != 0) {

                UvcPacket(Device, Transfer->Buffer + Urb->UrbIsochronousTransfer.IsoPacket[Index].Offset,
                          Urb->UrbIsochronousTransfer.IsoPacket[Index].Length);
            }
        }
    }

    //
    // A request that was taken back is not sent again, nor one after many that failed in a row (the
    // device is gone); one that failed for its time is.
    //

    if (NT_SUCCESS(Irp->IoStatus.Status)) {
        Device->Failures = 0;

    } else {
        Device->Failures += 1;
    }

    Again = (BOOLEAN)(!Device->Stopping && Irp->IoStatus.Status != STATUS_CANCELLED &&
                      Device->Failures < UVC_FAILURES);
    if (!Again) {
        Transfer->Pending = FALSE;
    }

    KeReleaseSpinLock(&Device->Lock, Irql);
    if (Again) {
        UvcSend(Transfer);

    } else if (InterlockedDecrement(&Device->Outstanding) == 0) {
        KeSetEvent(&Device->Idle, IO_NO_INCREMENT, FALSE);
    }

    return STATUS_MORE_PROCESSING_REQUIRED;
}

static VOID
UvcSend(
    PUVC_TRANSFER Transfer
    )
{
    PUVC_DEVICE Device = Transfer->Device;
    PURB Urb = Transfer->Urb;
    PIO_STACK_LOCATION Stack;
    ULONG Index;

    RtlZeroMemory(Urb, GET_ISO_URB_SIZE(UVC_PACKETS));
    Urb->UrbHeader.Length = (USHORT)GET_ISO_URB_SIZE(UVC_PACKETS);
    Urb->UrbHeader.Function = URB_FUNCTION_ISOCH_TRANSFER;
    Urb->UrbIsochronousTransfer.PipeHandle = Device->Pipe;
    Urb->UrbIsochronousTransfer.TransferFlags = USBD_TRANSFER_DIRECTION_IN | USBD_START_ISO_TRANSFER_ASAP;
    Urb->UrbIsochronousTransfer.TransferBuffer = Transfer->Buffer;
    Urb->UrbIsochronousTransfer.TransferBufferLength = Device->MaximumPacket * UVC_PACKETS;
    Urb->UrbIsochronousTransfer.NumberOfPackets = UVC_PACKETS;
    for (Index = 0; Index < UVC_PACKETS; Index += 1) {
        Urb->UrbIsochronousTransfer.IsoPacket[Index].Offset = Index * Device->MaximumPacket;
    }

    IoReuseIrp(Transfer->Irp, STATUS_SUCCESS);
    Stack = IoGetNextIrpStackLocation(Transfer->Irp);
    Stack->MajorFunction = IRP_MJ_INTERNAL_DEVICE_CONTROL;
    Stack->Parameters.DeviceIoControl.IoControlCode = IOCTL_INTERNAL_USB_SUBMIT_URB;
    Stack->Parameters.Others.Argument1 = Urb;
    IoSetCompletionRoutine(Transfer->Irp, UvcTransferDone, Transfer, TRUE, TRUE, TRUE);
    IoCallDriver(Device->Lower, Transfer->Irp);
}

static VOID
UvcFreeTransfers(
    PUVC_DEVICE Device
    )
{
    ULONG Index;

    for (Index = 0; Index < UVC_TRANSFERS; Index += 1) {
        if (Device->Transfers[Index].Irp != NULL) {
            IoFreeIrp(Device->Transfers[Index].Irp);
        }

        if (Device->Transfers[Index].Urb != NULL) {
            ExFreePool(Device->Transfers[Index].Urb);
        }

        if (Device->Transfers[Index].Buffer != NULL) {
            ExFreePool(Device->Transfers[Index].Buffer);
        }

        RtlZeroMemory(&Device->Transfers[Index], sizeof(UVC_TRANSFER));
    }

    if (Device->Frame != NULL) {
        ExFreePool(Device->Frame);
        Device->Frame = NULL;
    }
}

static NTSTATUS
UvcStart(
    PUVC_DEVICE Device
    )

/*++

Routine Description:

    Starts the camera: the stream is negotiated (what is wanted is set as
    the probe, what the camera makes of it is read and committed), the
    alternate setting with the endpoint is selected and the isochronous
    requests are sent. At passive level.

--*/

{
    UCHAR Block[UVC_CONTROL_SIZE + 8];
    PUVC_TRANSFER Transfer;
    NTSTATUS Status;
    ULONG Index;

    if (Device->Streaming) {
        return STATUS_SUCCESS;
    }

    //
    // The settings of the picture as the registry has them now (a value put there by hand counts
    // from the next start of a stream).
    //

    UvcSettings(Device, FALSE);
    UvcNote(L"SaturationUsed", (ULONG)Device->Saturation);

    RtlZeroMemory(Block, sizeof(Block));
    Block[0] = 1;                               // the interval is what is to be kept
    Block[2] = Device->FormatIndex;
    Block[3] = Device->FrameIndex;
    Block[4] = (UCHAR)Device->Interval;
    Block[5] = (UCHAR)(Device->Interval >> 8);
    Block[6] = (UCHAR)(Device->Interval >> 16);
    Block[7] = (UCHAR)(Device->Interval >> 24);
    Status = UvcControl(Device, UVC_SET_CUR, UVC_VS_PROBE_CONTROL, Block, FALSE);
    UvcNote(L"ProbeSet", Status);
    if (NT_SUCCESS(Status)) {
        Status = UvcControl(Device, UVC_GET_CUR, UVC_VS_PROBE_CONTROL, Block, TRUE);
        UvcNote(L"ProbeGet", Status);
    }

    if (NT_SUCCESS(Status)) {

        //
        // A camera that gave the probe back as it was sent has not said how large a picture and a
        // payload are: that is said for it.
        //

        if ((Block[18] | Block[19] | Block[20] | Block[21]) == 0) {
            Block[18] = (UCHAR)Device->SourceSize;
            Block[19] = (UCHAR)(Device->SourceSize >> 8);
            Block[20] = (UCHAR)(Device->SourceSize >> 16);
            Block[21] = (UCHAR)(Device->SourceSize >> 24);
        }

        if ((Block[22] | Block[23] | Block[24] | Block[25]) == 0) {
            Block[22] = (UCHAR)Device->MaximumPacket;
            Block[23] = (UCHAR)(Device->MaximumPacket >> 8);
        }

        Status = UvcControl(Device, UVC_SET_CUR, UVC_VS_COMMIT_CONTROL, Block, FALSE);
        UvcNote(L"Commit", Status);
    }

    if (!NT_SUCCESS(Status)) {
        return Status;
    }

    Device->Frame = ExAllocatePoolWithTag(NonPagedPool, Device->SourceSize, UVC_TAG);
    if (Device->Frame == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    for (Index = 0; Index < UVC_TRANSFERS; Index += 1) {
        Transfer = &Device->Transfers[Index];
        Transfer->Device = Device;
        Transfer->Irp = IoAllocateIrp(Device->Lower->StackSize, FALSE);
        Transfer->Urb = ExAllocatePoolWithTag(NonPagedPool, GET_ISO_URB_SIZE(UVC_PACKETS), UVC_TAG);
        Transfer->Buffer = ExAllocatePoolWithTag(NonPagedPool, Device->MaximumPacket * UVC_PACKETS, UVC_TAG);
        if (Transfer->Irp == NULL || Transfer->Urb == NULL || Transfer->Buffer == NULL) {
            UvcFreeTransfers(Device);
            return STATUS_INSUFFICIENT_RESOURCES;
        }
    }

    Status = UvcSelectAlternate(Device, Device->Alternate);
    UvcNote(L"SelectAlternate", Status);
    if (!NT_SUCCESS(Status)) {
        UvcFreeTransfers(Device);
        return Status;
    }

    Device->FrameStarted = FALSE;
    Device->FrameLength = 0;
    Device->Stopping = FALSE;
    Device->Failures = 0;
    Device->Streaming = TRUE;
    Device->Outstanding = UVC_TRANSFERS;
    KeClearEvent(&Device->Idle);
    for (Index = 0; Index < UVC_TRANSFERS; Index += 1) {
        Device->Transfers[Index].Pending = TRUE;
        UvcSend(&Device->Transfers[Index]);
    }

    return STATUS_SUCCESS;
}

static VOID
UvcStop(
    PUVC_DEVICE Device
    )

/*++

Routine Description:

    Stops the camera: the requests under way are taken back and waited for,
    and the alternate setting without the endpoint is selected. At passive
    level.

--*/

{
    URB Urb;
    ULONG Index;
    KIRQL Irql;

    if (!Device->Streaming) {
        return;
    }

    KeAcquireSpinLock(&Device->Lock, &Irql);
    Device->Stopping = TRUE;
    KeReleaseSpinLock(&Device->Lock, Irql);
    if (Device->Pipe != NULL) {
        RtlZeroMemory(&Urb, sizeof(Urb));
        Urb.UrbHeader.Length = sizeof(struct _URB_PIPE_REQUEST);
        Urb.UrbHeader.Function = URB_FUNCTION_ABORT_PIPE;
        Urb.UrbPipeRequest.PipeHandle = Device->Pipe;
        UvcSubmit(Device, &Urb);
    }

    for (Index = 0; Index < UVC_TRANSFERS; Index += 1) {
        if (Device->Transfers[Index].Pending) {
            IoCancelIrp(Device->Transfers[Index].Irp);
        }
    }

    KeWaitForSingleObject(&Device->Idle, Executive, KernelMode, FALSE, NULL);
    UvcSelectAlternate(Device, 0);
    UvcFreeTransfers(Device);
    Device->Streaming = FALSE;
    UvcNote(L"Pictures", (ULONG)Device->Pictures);
    UvcNote(L"Dropped", (ULONG)Device->Dropped);
    UvcNote(L"Packets", Device->Packets);
    UvcNote(L"ReadsAsked", Device->ReadsAsked);
    UvcNote(L"ReadsGiven", Device->ReadsGiven);
    UvcNote(L"StateHighest", Device->StateHighest);
}

static VOID
UvcCancelReads(
    PUVC_DEVICE Device
    )
{
    PUVC_REQUEST Request;
    KIRQL Irql;

    for (;;) {
        KeAcquireSpinLock(&Device->Lock, &Irql);
        if (IsListEmpty(&Device->Reads)) {
            KeReleaseSpinLock(&Device->Lock, Irql);
            break;
        }

        Request = CONTAINING_RECORD(RemoveHeadList(&Device->Reads), UVC_REQUEST, Entry);
        KeReleaseSpinLock(&Device->Lock, Irql);
        Request->Srb->Status = STATUS_CANCELLED;
        Request->Srb->CommandData.DataBufferArray->DataUsed = 0;
        StreamClassStreamNotification(StreamRequestComplete, Request->Srb->StreamObject, Request->Srb);
    }
}

//
// The stream.
//

static VOID STREAMAPI
UvcReceiveData(
    PHW_STREAM_REQUEST_BLOCK Srb
    )
{
    PUVC_DEVICE Device = Srb->HwDeviceExtension;
    PUVC_REQUEST Request = Srb->SRBExtension;
    KIRQL Irql;

    Device->ReadsAsked += 1;
    if (Srb->Command != SRB_READ_DATA) {
        Srb->Status = STATUS_NOT_IMPLEMENTED;
        StreamClassStreamNotification(StreamRequestComplete, Srb->StreamObject, Srb);
        return;
    }

    //
    // A read waits for a picture, unless the stream is stopped.
    //

    KeAcquireSpinLock(&Device->Lock, &Irql);
    if (Device->State == KSSTATE_STOP) {
        KeReleaseSpinLock(&Device->Lock, Irql);
        Srb->Status = STATUS_CANCELLED;
        Srb->CommandData.DataBufferArray->DataUsed = 0;
        StreamClassStreamNotification(StreamRequestComplete, Srb->StreamObject, Srb);
        return;
    }

    Request->Srb = Srb;
    InsertTailList(&Device->Reads, &Request->Entry);
    KeReleaseSpinLock(&Device->Lock, Irql);
}

static VOID
UvcStreamProperty(
    PHW_STREAM_REQUEST_BLOCK Srb
    )
{
    PUVC_DEVICE Device = Srb->HwDeviceExtension;
    PSTREAM_PROPERTY_DESCRIPTOR Property = Srb->CommandData.PropertyInfo;
    PKSALLOCATOR_FRAMING Framing;
    PKSPROPERTY_DROPPEDFRAMES_CURRENT_S Dropped;

    Srb->Status = STATUS_NOT_IMPLEMENTED;
    if (IsEqualGUID(&UvcSetConnection, &Property->Property->Set)) {
        if (Property->Property->Id == KSPROPERTY_CONNECTION_ALLOCATORFRAMING) {
            Framing = Property->PropertyInfo;
            RtlZeroMemory(Framing, sizeof(KSALLOCATOR_FRAMING));
            Framing->RequirementsFlags = KSALLOCATOR_REQUIREMENTF_SYSTEM_MEMORY | KSALLOCATOR_REQUIREMENTF_INPLACE_MODIFIER |
                                         KSALLOCATOR_REQUIREMENTF_PREFERENCES_ONLY;

            Framing->PoolType = PagedPool;
            Framing->Frames = 2;
            Framing->FrameSize = Device->ImageSize;
            Framing->FileAlignment = 0;
            Srb->ActualBytesTransferred = sizeof(KSALLOCATOR_FRAMING);
            Srb->Status = STATUS_SUCCESS;
        }

    } else if (IsEqualGUID(&UvcSetDropped, &Property->Property->Set)) {
        if (Property->Property->Id == KSPROPERTY_DROPPEDFRAMES_CURRENT) {
            Dropped = Property->PropertyInfo;
            Dropped->PictureNumber = Device->Pictures;
            Dropped->DropCount = Device->Dropped;
            Dropped->AverageFrameSize = Device->ImageSize;
            Srb->ActualBytesTransferred = sizeof(KSPROPERTY_DROPPEDFRAMES_CURRENT_S);
            Srb->Status = STATUS_SUCCESS;
        }
    }
}

static VOID STREAMAPI
UvcReceiveControl(
    PHW_STREAM_REQUEST_BLOCK Srb
    )
{
    PUVC_DEVICE Device = Srb->HwDeviceExtension;
    KSSTATE State;
    KIRQL Irql;

    Srb->Status = STATUS_SUCCESS;
    switch (Srb->Command) {
    case SRB_SET_STREAM_STATE:
        State = Srb->CommandData.StreamState;
        UvcNote(L"StateAsked", State);
        if ((ULONG)State > Device->StateHighest) {
            Device->StateHighest = State;
        }
        if (State == KSSTATE_STOP) {
            KeAcquireSpinLock(&Device->Lock, &Irql);
            Device->State = State;
            KeReleaseSpinLock(&Device->Lock, Irql);
            UvcStop(Device);
            UvcCancelReads(Device);

        } else {

            //
            // The camera runs from the time the stream is acquired, so that
            // pictures are there when it is run.
            //

            if (State == KSSTATE_RUN || State == KSSTATE_PAUSE) {
                Srb->Status = UvcStart(Device);
            }

            UvcNote(L"StateStatus", Srb->Status);
            if (NT_SUCCESS(Srb->Status)) {
                KeAcquireSpinLock(&Device->Lock, &Irql);
                Device->State = State;
                KeReleaseSpinLock(&Device->Lock, Irql);
            }
        }

        break;

    case SRB_GET_STREAM_STATE:
        Srb->CommandData.StreamState = Device->State;
        Srb->ActualBytesTransferred = sizeof(KSSTATE);

        //
        // A capture stream that is paused has no data to show.
        //

        if (Device->State == KSSTATE_PAUSE) {
            Srb->Status = STATUS_NO_DATA_DETECTED;
        }

        break;

    case SRB_GET_STREAM_PROPERTY:
        UvcStreamProperty(Srb);
        break;

    case SRB_PROPOSE_DATA_FORMAT:
    case SRB_SET_DATA_FORMAT:
        if (!UvcFormatIsOurs(Device, Srb->CommandData.OpenFormat)) {
            Srb->Status = STATUS_NO_MATCH;
        }

        break;

    case SRB_INDICATE_MASTER_CLOCK:
        break;

    default:
        UvcNote(L"ControlRefused", Srb->Command);
        Srb->Status = STATUS_NOT_IMPLEMENTED;
        break;
    }

    StreamClassStreamNotification(StreamRequestComplete, Srb->StreamObject, Srb);
}

//
// The adapter.
//

static NTSTATUS
UvcInitialize(
    PHW_STREAM_REQUEST_BLOCK Srb
    )

/*++

Routine Description:

    The device is started: its configuration is read and selected, with
    every interface in the setting it starts in.

--*/

{
    PPORT_CONFIGURATION_INFORMATION Information = Srb->CommandData.ConfigInfo;
    PUVC_DEVICE Device = Information->HwDeviceExtension;
    USB_CONFIGURATION_DESCRIPTOR Short;
    PUSB_CONFIGURATION_DESCRIPTOR Configuration;
    PUSBD_INTERFACE_LIST_ENTRY List;
    NTSTATUS Status;
    ULONG Returned;
    ULONG Index;
    PURB Urb;

    RtlZeroMemory(Device, sizeof(UVC_DEVICE));
    Device->Lower = Information->PhysicalDeviceObject;
    Device->State = KSSTATE_STOP;
    KeInitializeSpinLock(&Device->Lock);
    InitializeListHead(&Device->Reads);
    KeInitializeEvent(&Device->Idle, NotificationEvent, TRUE);
    Status = UvcGetDescriptor(Device, USB_CONFIGURATION_DESCRIPTOR_TYPE, &Short, sizeof(Short), &Returned);
    if (!NT_SUCCESS(Status) || Returned < sizeof(Short) || Short.wTotalLength < sizeof(Short)) {
        return NT_SUCCESS(Status) ? STATUS_DEVICE_CONFIGURATION_ERROR : Status;
    }

    Configuration = ExAllocatePoolWithTag(PagedPool, Short.wTotalLength, UVC_TAG);
    if (Configuration == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    Status = UvcGetDescriptor(Device, USB_CONFIGURATION_DESCRIPTOR_TYPE, Configuration, Short.wTotalLength, &Returned);
    if (NT_SUCCESS(Status) && (Returned < Short.wTotalLength || !UvcParse(Device, (PUCHAR)Configuration, Returned))) {
        Status = STATUS_DEVICE_CONFIGURATION_ERROR;
    }

    if (NT_SUCCESS(Status)) {
        List = ExAllocatePoolWithTag(PagedPool, sizeof(USBD_INTERFACE_LIST_ENTRY) * (Configuration->bNumInterfaces + 1),
                                     UVC_TAG);

        if (List == NULL) {
            Status = STATUS_INSUFFICIENT_RESOURCES;

        } else {
            for (Index = 0; Index < Configuration->bNumInterfaces; Index += 1) {
                List[Index].InterfaceDescriptor = USBD_ParseConfigurationDescriptorEx(Configuration, Configuration, Index,
                                                                                      0, -1, -1, -1);

                List[Index].Interface = NULL;
                if (List[Index].InterfaceDescriptor == NULL) {
                    Status = STATUS_DEVICE_CONFIGURATION_ERROR;
                }
            }

            List[Configuration->bNumInterfaces].InterfaceDescriptor = NULL;
            Urb = NT_SUCCESS(Status) ? USBD_CreateConfigurationRequestEx(Configuration, List) : NULL;
            if (Urb != NULL) {
                Status = UvcSubmit(Device, Urb);
                if (NT_SUCCESS(Status)) {
                    Device->Configuration = Urb->UrbSelectConfiguration.ConfigurationHandle;
                }

                ExFreePool(Urb);

            } else if (NT_SUCCESS(Status)) {
                Status = STATUS_INSUFFICIENT_RESOURCES;
            }

            ExFreePool(List);
        }
    }

    ExFreePool(Configuration);
    if (NT_SUCCESS(Status)) {
        UvcSettings(Device, FALSE);
        UvcMakeRange(Device);
        Information->StreamDescriptorSize = sizeof(HW_STREAM_HEADER) + sizeof(HW_STREAM_INFORMATION);
    }

    return Status;
}

static VOID
UvcStreamInfo(
    PHW_STREAM_REQUEST_BLOCK Srb
    )
{
    PUVC_DEVICE Device = Srb->HwDeviceExtension;
    PHW_STREAM_HEADER Header = &Srb->CommandData.StreamBuffer->StreamHeader;
    PHW_STREAM_INFORMATION Information = &Srb->CommandData.StreamBuffer->StreamInfo;

    RtlZeroMemory(Header, sizeof(HW_STREAM_HEADER));
    Header->NumberOfStreams = 1;
    Header->SizeOfHwStreamInformation = sizeof(HW_STREAM_INFORMATION);
    Header->Topology = &UvcTopology;
    Header->NumDevPropArrayEntries = SIZEOF_ARRAY(UvcDeviceProperties);
    Header->DevicePropertiesArray = (PKSPROPERTY_SET)UvcDeviceProperties;
    RtlZeroMemory(Information, sizeof(HW_STREAM_INFORMATION));
    Information->NumberOfPossibleInstances = 1;
    Information->DataFlow = KSPIN_DATAFLOW_OUT;
    Information->DataAccessible = TRUE;
    Information->NumberOfFormatArrayEntries = 1;
    Information->StreamFormatsArray = Device->Formats;
    Information->NumStreamPropArrayEntries = SIZEOF_ARRAY(UvcStreamProperties);
    Information->StreamPropertiesArray = (PKSPROPERTY_SET)UvcStreamProperties;
    Information->Name = (GUID *)&UvcPinCapture;
    Information->Category = (GUID *)&UvcPinCapture;
}

static VOID
UvcIntersect(
    PHW_STREAM_REQUEST_BLOCK Srb
    )

/*++

Routine Description:

    Makes the format of a connection from a range a client offers, if it is
    the stream's own.

--*/

{
    PUVC_DEVICE Device = Srb->HwDeviceExtension;
    PSTREAM_DATA_INTERSECT_INFO Information = Srb->CommandData.IntersectInfo;
    PKS_DATARANGE_VIDEO Offered = (PKS_DATARANGE_VIDEO)Information->DataRange;
    PKS_DATAFORMAT_VIDEOINFOHEADER Out;
    ULONG Size = sizeof(KSDATAFORMAT) + KS_SIZE_VIDEOHEADER(&Device->Range.VideoInfoHeader);

    if (Information->StreamNumber != 0 || Offered->DataRange.FormatSize < sizeof(KS_DATARANGE_VIDEO) ||
        !IsEqualGUID(&Offered->DataRange.MajorFormat, &UvcTypeVideo) ||
        !IsEqualGUID(&Offered->DataRange.SubFormat, &UvcGuidYuy2) ||
        !IsEqualGUID(&Offered->DataRange.Specifier, &UvcVideoInfo) ||
        Offered->VideoInfoHeader.bmiHeader.biWidth != (LONG)Device->Width ||
        Offered->VideoInfoHeader.bmiHeader.biHeight != (LONG)Device->Height) {

        Srb->Status = STATUS_NO_MATCH;
        return;
    }

    if (Information->SizeOfDataFormatBuffer == sizeof(ULONG)) {
        *(PULONG)Information->DataFormatBuffer = Size;
        Srb->ActualBytesTransferred = sizeof(ULONG);
        return;
    }

    if (Information->SizeOfDataFormatBuffer < Size) {
        Srb->Status = STATUS_BUFFER_TOO_SMALL;
        return;
    }

    Out = (PKS_DATAFORMAT_VIDEOINFOHEADER)Information->DataFormatBuffer;
    RtlCopyMemory(&Out->DataFormat, &Device->Range.DataRange, sizeof(KSDATARANGE));
    Out->DataFormat.FormatSize = Size;
    RtlCopyMemory(&Out->VideoInfoHeader, &Device->Range.VideoInfoHeader, KS_SIZE_VIDEOHEADER(&Device->Range.VideoInfoHeader));
    Out->DataFormat.SampleSize = Device->ImageSize;
    Srb->ActualBytesTransferred = Size;
}

static VOID
UvcDeviceProperty(
    PHW_STREAM_REQUEST_BLOCK Srb,
    BOOLEAN Set
    )

/*++

Routine Description:

    A setting of the picture is read or set; one that is set counts at
    once, and is kept in the registry.

--*/

{
    PUVC_DEVICE Device = Srb->HwDeviceExtension;
    PSTREAM_PROPERTY_DESCRIPTOR Property = Srb->CommandData.PropertyInfo;
    PKSPROPERTY_VIDEOPROCAMP_S Value = Property->PropertyInfo;
    PLONG Setting;

    if (!IsEqualGUID(&UvcSetProcAmp, &Property->Property->Set)) {
        Srb->Status = STATUS_NOT_IMPLEMENTED;
        return;
    }

    switch (Property->Property->Id) {
    case KSPROPERTY_VIDEOPROCAMP_BRIGHTNESS: Setting = &Device->Brightness; break;
    case KSPROPERTY_VIDEOPROCAMP_CONTRAST: Setting = &Device->Contrast; break;
    case KSPROPERTY_VIDEOPROCAMP_SATURATION: Setting = &Device->Saturation; break;
    default:
        Srb->Status = STATUS_NOT_IMPLEMENTED;
        return;
    }

    if (Set) {
        *Setting = Value->Value;
        UvcTables(Device);
        UvcSettings(Device, TRUE);

    } else {
        Value->Value = *Setting;
        Value->Flags = KSPROPERTY_VIDEOPROCAMP_FLAGS_MANUAL;
        Value->Capabilities = KSPROPERTY_VIDEOPROCAMP_FLAGS_MANUAL;
        Srb->ActualBytesTransferred = sizeof(KSPROPERTY_VIDEOPROCAMP_S);
    }
}

static VOID STREAMAPI
UvcReceivePacket(
    PHW_STREAM_REQUEST_BLOCK Srb
    )
{
    PUVC_DEVICE Device = Srb->HwDeviceExtension;

    Srb->Status = STATUS_SUCCESS;
    switch (Srb->Command) {
    case SRB_INITIALIZE_DEVICE:
        Srb->Status = UvcInitialize(Srb);
        break;

    case SRB_UNINITIALIZE_DEVICE:
        UvcStop(Device);
        break;

    case SRB_GET_STREAM_INFO:
        UvcStreamInfo(Srb);
        break;

    case SRB_GET_DATA_INTERSECTION:
        UvcIntersect(Srb);
        break;

    case SRB_GET_DEVICE_PROPERTY:
        UvcDeviceProperty(Srb, FALSE);
        break;

    case SRB_SET_DEVICE_PROPERTY:
        UvcDeviceProperty(Srb, TRUE);
        break;

    case SRB_OPEN_STREAM:
        if (Srb->StreamObject->StreamNumber != 0 || !UvcFormatIsOurs(Device, Srb->CommandData.OpenFormat)) {
            Srb->Status = STATUS_INVALID_PARAMETER;
            break;
        }

        Device->Stream = Srb->StreamObject;
        Device->Pictures = 0;
        Device->Dropped = 0;
        Srb->StreamObject->ReceiveDataPacket = UvcReceiveData;
        Srb->StreamObject->ReceiveControlPacket = UvcReceiveControl;
        Srb->StreamObject->Dma = FALSE;
        Srb->StreamObject->Pio = TRUE;

        //
        // The plain header of a stream, without the frame information video capture drivers add to
        // it: the proxy learns of that addition from a handler of the video format (kswdmcap.ax),
        // which this system does not have, and without the handler its reads were refused for their
        // size: no read reached the driver.
        //

        Srb->StreamObject->StreamHeaderMediaSpecific = 0;
        Srb->StreamObject->StreamHeaderWorkspace = 0;
        Srb->StreamObject->Allocator = FALSE;
        Srb->StreamObject->HwClockObject.HwClockFunction = NULL;
        Srb->StreamObject->HwClockObject.ClockSupportFlags = 0;
        break;

    case SRB_CLOSE_STREAM:
        Device->State = KSSTATE_STOP;
        UvcStop(Device);
        UvcCancelReads(Device);
        Device->Stream = NULL;
        break;

    case SRB_OPEN_DEVICE_INSTANCE:
    case SRB_CLOSE_DEVICE_INSTANCE:
    case SRB_INITIALIZATION_COMPLETE:
    case SRB_PAGING_OUT_DRIVER:
    case SRB_CHANGE_POWER_STATE:
        break;

    case SRB_SURPRISE_REMOVAL:
        UvcStop(Device);
        UvcCancelReads(Device);
        break;

    default:
        Srb->Status = STATUS_NOT_IMPLEMENTED;
        break;
    }

    StreamClassDeviceNotification(DeviceRequestComplete, Srb->HwDeviceExtension, Srb);
}

static VOID STREAMAPI
UvcCancelPacket(
    PHW_STREAM_REQUEST_BLOCK Srb
    )

/*++

Routine Description:

    A request is taken back: a read that waits for a picture is ended.

--*/

{
    PUVC_DEVICE Device = Srb->HwDeviceExtension;
    PUVC_REQUEST Request;
    PLIST_ENTRY Entry;
    BOOLEAN Found = FALSE;
    KIRQL Irql;

    KeAcquireSpinLock(&Device->Lock, &Irql);
    for (Entry = Device->Reads.Flink; Entry != &Device->Reads; Entry = Entry->Flink) {
        Request = CONTAINING_RECORD(Entry, UVC_REQUEST, Entry);
        if (Request->Srb == Srb) {
            RemoveEntryList(Entry);
            Found = TRUE;
            break;
        }
    }

    KeReleaseSpinLock(&Device->Lock, Irql);
    if (Found) {
        Srb->Status = STATUS_CANCELLED;
        Srb->CommandData.DataBufferArray->DataUsed = 0;
        StreamClassStreamNotification(StreamRequestComplete, Srb->StreamObject, Srb);
    }
}

static VOID STREAMAPI
UvcTimeoutPacket(
    PHW_STREAM_REQUEST_BLOCK Srb
    )
{
    //
    // A read waits as long as no picture comes: its time is given again.
    //

    Srb->TimeoutCounter = Srb->TimeoutOriginal;
}

ULONG
DriverEntry(
    PDRIVER_OBJECT DriverObject,
    PUNICODE_STRING RegistryPath
    )
{
    HW_INITIALIZATION_DATA Data;

    RtlZeroMemory(&Data, sizeof(Data));
    Data.HwInitializationDataSize = sizeof(Data);
    Data.HwReceivePacket = UvcReceivePacket;
    Data.HwCancelPacket = UvcCancelPacket;
    Data.HwRequestTimeoutHandler = UvcTimeoutPacket;
    Data.DeviceExtensionSize = sizeof(UVC_DEVICE);
    Data.PerRequestExtensionSize = sizeof(UVC_REQUEST);
    Data.BufferAlignment = 3;
    Data.TurnOffSynchronization = TRUE;
    return StreamClassRegisterAdapter(DriverObject, RegistryPath, &Data);
}
