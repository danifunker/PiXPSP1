/*++

Module Name:

    usbbus.c

Abstract:

    The USB devices that are none of the port's own business (GAPS.md, "USB
    for other devices without replacing what works"). bcmusb.sys stays the
    owner of the host, of the hubs, keyboards and pointers, and leaves the
    Ethernet function to bcmeth.sys. Every other function the host finds gets
    a device object here, a child of a bus device the driver reports for
    itself, with the identifiers the hub driver of Windows would give it
    (USB\Vid_xxxx&Pid_xxxx, USB\Class_xx&SubClass_xx&Prot_xx), and the
    requests XP's client drivers send to such a device are answered with the
    transfers of the host: the descriptors, the configuration, control
    transfers, and bulk transfers through a buffer the core reaches. So
    usbstor.sys loads above it unchanged, with usbd.sys for its helper calls.
    No usbport, no miniport, no usbhub.

    What is not there yet: interrupt and isochronous transfers (a game
    controller, a camera, sound), the cancelling of a request, a device
    behind a transaction translator or on the xHCI of the Pi 4 (the host
    has bulk pipes on the DesignWare core alone), composite devices past
    their identifier (usbccgp.sys is not built), power management.

    The parent of the children is the keyboard controller of the hardware
    description (ARC\KeyboardController, which the HAL enumerates and
    raspikbd.inf gives to this driver): the port device of bcmusb.c answers
    the query of its bus relations with them. (A device reported for the
    purpose, IoReportDetectedDevice, was tried first: Windows asked for a
    driver for it, and without one never started it, so another was made at
    every start.)

    A child has a thread of its own that runs its requests one after the
    other; a bulk transfer is started on the channel of its pipe and the
    channel looked at until it halts.

Environment:

    kernel mode only

--*/

#include "ntddk.h"
#include "usbdi.h"
#include "usbioctl.h"
#include "bcmusb.h"
#include <initguid.h>

DEFINE_GUID(UsbBusTypeGuid, 0x9d7debbc, 0xc85d, 0x11d1, 0x9e, 0xb4, 0x00, 0x60, 0x08, 0xc3, 0xa1, 0x9a);   // GUID_BUS_TYPE_USB

int __cdecl swprintf(wchar_t *, const wchar_t *, ...);

//
// Of the usb.h of XP, where the build finds an older one.
//

#ifndef USBD_STATUS_DEVICE_GONE
#define USBD_STATUS_DEVICE_GONE             ((USBD_STATUS)0xC0007000L)
#endif
#ifndef USBD_STATUS_CANCELED
#define USBD_STATUS_CANCELED                ((USBD_STATUS)0xC0010000L)
#endif
#ifndef USBD_STATUS_NOT_SUPPORTED
#define USBD_STATUS_NOT_SUPPORTED           ((USBD_STATUS)0xC0000E00L)
#endif
#ifndef USBD_STATUS_INVALID_PIPE_HANDLE
#define USBD_STATUS_INVALID_PIPE_HANDLE     ((USBD_STATUS)0x80000600L)
#endif
#ifndef URB_FUNCTION_SYNC_RESET_PIPE
#define URB_FUNCTION_SYNC_RESET_PIPE        0x0030
#define URB_FUNCTION_SYNC_CLEAR_STALL       0x0031
#endif
#ifndef URB_FUNCTION_SYNC_RESET_PIPE_AND_CLEAR_STALL
#define URB_FUNCTION_SYNC_RESET_PIPE_AND_CLEAR_STALL 0x001E
#endif
#ifndef URB_FUNCTION_CLASS_OTHER
#define URB_FUNCTION_CLASS_OTHER            0x001F
#define URB_FUNCTION_VENDOR_OTHER           0x0020
#define URB_FUNCTION_GET_STATUS_FROM_OTHER  0x0021
#define URB_FUNCTION_CLEAR_FEATURE_TO_OTHER 0x0022
#define URB_FUNCTION_SET_FEATURE_TO_OTHER   0x0023
#endif

#define BUS_CHILD_SIGNATURE     0x43737542      // "BusC"
#define BUS_MAXIMUM_CHILDREN    USB_MAXIMUM_DEVICES
#define BUS_MAXIMUM_PIPES       16
#define BUS_CONFIGURATION_SIZE  1024
#define BUS_BOUNCE_SIZE         0x10000         // what one start of a bulk transfer moves
#define BUS_BOUNCE_ROOM         0x800           // an IN transfer is of whole packets
#define BUS_BOUNCE_ALLOCATION   (2 * BUS_BOUNCE_SIZE + BUS_BOUNCE_ROOM)
#define BUS_TRANSFER_TIMEOUT_MS 20000
#define BUS_REPORT_SIZE         1024            // the most an interrupt endpoint gives at once
#define BUS_POLL_MS             8               // how often the interrupt endpoints with a read waiting are read
#define BUS_READ_FAILURES       100             // reads that fail in a row before the waiting read is given the error

#define USB_VENDOR_SMSC         0x0424          // the Ethernet functions bcmeth.sys takes (chip.c)
#define USB_PRODUCT_LAN9500     0xEC00
#define USB_PRODUCT_LAN7800     0x7800
#define USB_CLASS_COMMUNICATION 0x02

typedef struct _BUS_PIPE {
    BOOLEAN Used;
    BOOLEAN Opened;
    UCHAR EndpointAddress;
    UCHAR Type;
    USHORT MaximumPacket;
    UCHAR Interval;
    UCHAR Toggle;                               // of an interrupt endpoint
    BOOLEAN Xhci;                               // opened on the xHCI: no channel of the core to close
    UCHAR Failures;
    BOOLEAN HeldValid;                          // a report read and not yet asked for
    ULONG HeldLength;
    PUCHAR Held;
    USB_PIPE Pipe;
} BUS_PIPE, *PBUS_PIPE;

typedef struct _BUS_CHILD {
    ULONG Signature;
    PDEVICE_OBJECT Self;
    ULONG Slot;                                 // the index of the table of children
    ULONG Device;                               // the device of the host
    BOOLEAN Gone;                               // unplugged: its requests fail, its object goes at the remove
    BOOLEAN Reported;                           // Plug and Play was given it
    BOOLEAN Stop;
    UCHAR Speed;
    UCHAR Configured;
    USB_DEVICE_DESCRIPTOR Descriptor;
    UCHAR Configuration[BUS_CONFIGURATION_SIZE];
    ULONG ConfigurationLength;
    WCHAR Serial[64];
    WCHAR Product[64];
    BUS_PIPE Pipes[BUS_MAXIMUM_PIPES];
    PUCHAR BounceBase;                          // the buffer as it was allocated
    PHYSICAL_ADDRESS BounceBaseLogical;
    PUCHAR Bounce;                              // the part of it transfers go through
    PHYSICAL_ADDRESS BounceLogical;
    KSPIN_LOCK QueueLock;
    LIST_ENTRY Queue;
    LIST_ENTRY Reads;                           // the reads of interrupt endpoints that wait for a report
    KSEMAPHORE QueueSemaphore;
    HANDLE Thread;
    PVOID ThreadObject;
} BUS_CHILD, *PBUS_CHILD;

static PDRIVER_OBJECT BusDriver;
static PADAPTER_OBJECT BusAdapter;
static PDEVICE_OBJECT BusParent;
static PDEVICE_OBJECT BusChildren[BUS_MAXIMUM_CHILDREN];
static FAST_MUTEX BusLock;
static BOOLEAN BusReady;

VOID
UsbBusInitialize (
    IN PDRIVER_OBJECT DriverObject,
    IN PADAPTER_OBJECT Adapter
    )
{
    BusDriver = DriverObject;
    BusAdapter = Adapter;
    ExInitializeFastMutex(&BusLock);
    BusReady = TRUE;
}

BOOLEAN
UsbBusOwns (
    IN PDEVICE_OBJECT DeviceObject
    )
{
    PULONG Signature = DeviceObject->DeviceExtension;

    return (BOOLEAN)(Signature != NULL && *Signature == BUS_CHILD_SIGNATURE);
}

static NTSTATUS
BusComplete (
    IN PIRP Irp,
    IN NTSTATUS Status
    )
{
    Irp->IoStatus.Status = Status;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return Status;
}

//
// The parent: the keyboard controller of the hardware description, whose function device is the port
// of bcmusb.c.
//

VOID
UsbBusSetParent (
    IN PDEVICE_OBJECT PhysicalDeviceObject
    )
{
    BusParent = PhysicalDeviceObject;
}

NTSTATUS
UsbBusRelations (
    IN OUT PIRP Irp
    )

/*++

Routine Description:

    The children that are there, for a query of the bus relations of the
    parent; one that went is left out, and Plug and Play removes it.

--*/

{
    PDEVICE_RELATIONS Relations;
    PBUS_CHILD Child;
    ULONG Count = 0;
    ULONG Index;

    if (!BusReady) {
        return STATUS_SUCCESS;
    }

    Relations = ExAllocatePoolWithTag(PagedPool, sizeof(DEVICE_RELATIONS) + BUS_MAXIMUM_CHILDREN * sizeof(PDEVICE_OBJECT),
                                      'BbsU');
    if (Relations == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    ExAcquireFastMutex(&BusLock);
    for (Index = 0; Index < BUS_MAXIMUM_CHILDREN; Index += 1) {
        if (BusChildren[Index] != NULL) {
            Child = BusChildren[Index]->DeviceExtension;
            if (!Child->Gone) {
                Child->Reported = TRUE;
                ObReferenceObject(BusChildren[Index]);
                Relations->Objects[Count] = BusChildren[Index];
                Count += 1;
            }
        }
    }

    ExReleaseFastMutex(&BusLock);
    Relations->Count = Count;
    if (Irp->IoStatus.Information != 0) {
        ExFreePool((PVOID)Irp->IoStatus.Information);
    }

    Irp->IoStatus.Information = (ULONG_PTR)Relations;
    return STATUS_SUCCESS;
}

//
// The transfers of a child.
//

static LONG
BusControl (
    IN PBUS_CHILD Child,
    IN ULONG RequestType,
    IN ULONG Request,
    IN ULONG Value,
    IN ULONG Index,
    IN OUT PVOID Data,
    IN ULONG Length
    )
{
    if (Child->Gone) {
        return XFER_ERROR;
    }

    if (Length > USB_BUFFER_SIZE) {
        Length = USB_BUFFER_SIZE;
    }

    return UsbFunctionControl(Child->Device, RequestType, Request, Value, Index, Data, Length);
}

static VOID
BusString (
    IN PBUS_CHILD Child,
    IN ULONG Index,
    OUT PWCHAR Text,
    IN ULONG Characters
    )

/*++

Routine Description:

    A string descriptor of the child as text, in the first language the
    device has; empty if it has none. Only what can stand in an identifier
    is kept as it is.

--*/

{
    UCHAR Data[256];
    USHORT Language = 0x0409;
    LONG Length;
    ULONG Count;
    ULONG At;

    Text[0] = 0;
    if (Index == 0) {
        return;
    }

    Length = BusControl(Child, 0x80, USB_REQUEST_GET_DESCRIPTOR, USB_STRING_DESCRIPTOR_TYPE << 8, 0, Data, 4);
    if (Length >= 4) {
        Language = (USHORT)(Data[2] | (Data[3] << 8));
    }

    Length = BusControl(Child, 0x80, USB_REQUEST_GET_DESCRIPTOR, (USB_STRING_DESCRIPTOR_TYPE << 8) | Index, Language, Data, 255);
    if (Length < 4 || Data[1] != USB_STRING_DESCRIPTOR_TYPE) {
        return;
    }

    if ((ULONG)Length > Data[0]) {
        Length = Data[0];
    }

    Count = ((ULONG)Length - 2) / 2;
    if (Count > Characters - 1) {
        Count = Characters - 1;
    }

    for (At = 0; At < Count; At += 1) {
        Text[At] = (WCHAR)(Data[2 + 2 * At] | (Data[3 + 2 * At] << 8));
        if (Text[At] < 0x20 || Text[At] > 0x7F || Text[At] == L',' || Text[At] == L'\\') {
            Text[At] = L'_';
        }
    }

    Text[Count] = 0;
}

static PUSB_INTERFACE_DESCRIPTOR
BusFindInterface (
    IN PBUS_CHILD Child,
    IN ULONG Number,
    IN ULONG Alternate
    )
{
    PUCHAR At = Child->Configuration;
    PUCHAR End = At + Child->ConfigurationLength;
    PUSB_INTERFACE_DESCRIPTOR Interface;

    while (At + 2 <= End && At[0] >= 2 && At + At[0] <= End) {
        Interface = (PUSB_INTERFACE_DESCRIPTOR)At;
        if (At[1] == USB_INTERFACE_DESCRIPTOR_TYPE && At[0] >= sizeof(USB_INTERFACE_DESCRIPTOR) &&
            Interface->bInterfaceNumber == Number && Interface->bAlternateSetting == Alternate) {

            return Interface;
        }

        At += At[0];
    }

    return NULL;
}

static VOID BusEndReads (IN struct _BUS_CHILD *Child, IN struct _BUS_PIPE *Pipe, IN NTSTATUS Status, IN ULONG UsbdStatus);

static VOID
BusClosePipes (
    IN PBUS_CHILD Child
    )
{
    ULONG Index;

    //
    // No read waits on a pipe that is no more.
    //

    BusEndReads(Child, NULL, STATUS_CANCELLED, USBD_STATUS_CANCELED);
    for (Index = 0; Index < BUS_MAXIMUM_PIPES; Index += 1) {
        if (Child->Pipes[Index].Opened && !Child->Pipes[Index].Xhci) {
            UsbFunctionClosePipe(&Child->Pipes[Index].Pipe);
        }

        if (Child->Pipes[Index].Held != NULL) {
            ExFreePool(Child->Pipes[Index].Held);
        }

        RtlZeroMemory(&Child->Pipes[Index], sizeof(BUS_PIPE));
    }
}

static BOOLEAN
BusOpenPipe (
    IN PBUS_CHILD Child,
    IN PBUS_PIPE Pipe
    )
{
    if (Pipe->Opened) {
        return TRUE;
    }

    if (Pipe->Type != UsbdPipeTypeBulk || Child->Gone) {
        return FALSE;
    }

    //
    // On the xHCI of a Pi 4 the endpoint joins the slot of the device; on the core it gets a channel.
    //

    if (UsbFunctionIsXhci()) {
        Pipe->Opened = UsbFunctionXhciOpen(Child->Device, Pipe->EndpointAddress & 0x0F,
                                           (BOOLEAN)((Pipe->EndpointAddress & 0x80) != 0), Pipe->MaximumPacket);

        Pipe->Xhci = Pipe->Opened;
        return Pipe->Opened;
    }

    if (!UsbFunctionOpenPipe(Child->Device, Pipe->EndpointAddress & 0x0F, (BOOLEAN)((Pipe->EndpointAddress & 0x80) != 0),
                             Pipe->MaximumPacket, &Pipe->Pipe)) {

        return FALSE;
    }

    //
    // The channel is looked at, not waited for by an interrupt: another driver's service routine on
    // the line of the host would not know it.
    //

    UsbFunctionPipeInterrupt(&Pipe->Pipe, TRUE);
    UsbFunctionPipeMask(&Pipe->Pipe);
    Pipe->Opened = TRUE;
    return TRUE;
}

static NTSTATUS
BusSelectInterface (
    IN PBUS_CHILD Child,
    IN OUT PUSBD_INTERFACE_INFORMATION Information,
    IN PUCHAR Limit
    )

/*++

Routine Description:

    An interface of the configuration taken into use: what the descriptors
    say of it and of its endpoints goes into the caller's structure, with a
    handle for each pipe.

--*/

{
    PUSB_INTERFACE_DESCRIPTOR Interface;
    PUSB_ENDPOINT_DESCRIPTOR Endpoint;
    PBUS_PIPE Pipe;
    PUCHAR At;
    PUCHAR End = Child->Configuration + Child->ConfigurationLength;
    ULONG Count = 0;
    ULONG Slot;

    Interface = BusFindInterface(Child, Information->InterfaceNumber, Information->AlternateSetting);
    if (Interface == NULL) {
        return STATUS_INVALID_PARAMETER;
    }

    if ((PUCHAR)&Information->Pipes[0] + Interface->bNumEndpoints * sizeof(USBD_PIPE_INFORMATION) > Limit ||
        (PUCHAR)&Information->Pipes[0] > Limit) {

        return STATUS_BUFFER_TOO_SMALL;
    }

    Information->Class = Interface->bInterfaceClass;
    Information->SubClass = Interface->bInterfaceSubClass;
    Information->Protocol = Interface->bInterfaceProtocol;
    Information->InterfaceHandle = (USBD_INTERFACE_HANDLE)Interface;
    At = (PUCHAR)Interface + Interface->bLength;
    while (At + 2 <= End && At[0] >= 2 && At + At[0] <= End && At[1] != USB_INTERFACE_DESCRIPTOR_TYPE &&
           Count < Interface->bNumEndpoints) {

        Endpoint = (PUSB_ENDPOINT_DESCRIPTOR)At;
        if (At[1] == USB_ENDPOINT_DESCRIPTOR_TYPE && At[0] >= sizeof(USB_ENDPOINT_DESCRIPTOR)) {
            Pipe = NULL;
            for (Slot = 0; Slot < BUS_MAXIMUM_PIPES; Slot += 1) {
                if (Child->Pipes[Slot].Used && Child->Pipes[Slot].EndpointAddress == Endpoint->bEndpointAddress) {
                    Pipe = &Child->Pipes[Slot];
                    break;
                }

                if (Pipe == NULL && !Child->Pipes[Slot].Used) {
                    Pipe = &Child->Pipes[Slot];
                }
            }

            if (Pipe == NULL) {
                return STATUS_INSUFFICIENT_RESOURCES;
            }

            if (!Pipe->Used) {
                Pipe->Used = TRUE;
                Pipe->EndpointAddress = Endpoint->bEndpointAddress;
                Pipe->Type = (UCHAR)(Endpoint->bmAttributes & 3);
                Pipe->MaximumPacket = (USHORT)(Endpoint->wMaxPacketSize & 0x7FF);
                Pipe->Interval = Endpoint->bInterval;
            }

            Information->Pipes[Count].MaximumPacketSize = Pipe->MaximumPacket;
            Information->Pipes[Count].EndpointAddress = Pipe->EndpointAddress;
            Information->Pipes[Count].Interval = Pipe->Interval;
            Information->Pipes[Count].PipeType = (USBD_PIPE_TYPE)Pipe->Type;
            Information->Pipes[Count].PipeHandle = (USBD_PIPE_HANDLE)Pipe;
            Count += 1;
        }

        At += At[0];
    }

    Information->NumberOfPipes = Count;
    if (Information->AlternateSetting != 0 &&
        BusControl(Child, 0x01, USB_REQUEST_SET_INTERFACE, Information->AlternateSetting, Information->InterfaceNumber, NULL,
                   0) < 0) {

        return STATUS_UNSUCCESSFUL;
    }

    return STATUS_SUCCESS;
}

static BOOLEAN
BusWaitPipe (
    IN PBUS_CHILD Child,
    IN PBUS_PIPE Pipe,
    IN ULONG Milliseconds
    )

/*++

Routine Description:

    The halt of the channel of a pipe waited for: looked at closely for the
    first milliseconds, in which a transfer of a disk is over, then at every
    tick of the clock.

--*/

{
    LARGE_INTEGER Delay;
    ULONG Looks;
    ULONG Waited = 0;

    for (Looks = 0; Looks < 400; Looks += 1) {
        if (UsbFunctionPipeHalted(&Pipe->Pipe)) {
            return TRUE;
        }

        KeStallExecutionProcessor(25);
    }

    Delay.QuadPart = -10 * 1000;
    while (Waited < Milliseconds && !Child->Gone) {
        if (UsbFunctionPipeHalted(&Pipe->Pipe)) {
            return TRUE;
        }

        KeDelayExecutionThread(KernelMode, FALSE, &Delay);
        Waited += 10;
    }

    return UsbFunctionPipeHalted(&Pipe->Pipe);
}

static NTSTATUS
BusXhciBulk (
    IN PBUS_CHILD Child,
    IN PBUS_PIPE Pipe,
    IN BOOLEAN In,
    IN ULONG Length,
    OUT PULONG Done,
    OUT PULONG UsbdStatus
    )

/*++

Routine Description:

    One part of a bulk transfer on the xHCI, through the buffer of the
    child: started, then asked after until it is over. The controller
    repeats what a device does not take at once, so there is no NAK to see.

--*/

{
    ULONG Endpoint = Pipe->EndpointAddress & 0x0F;
    LARGE_INTEGER Delay;
    ULONG Looks = 0;
    ULONG Waited = 0;
    LONG Result;

    *Done = 0;
    if (!UsbFunctionXhciStart(Child->Device, Endpoint, In, Child->BounceLogical.LowPart, Length)) {
        *UsbdStatus = USBD_STATUS_DEV_NOT_RESPONDING;
        return Child->Gone ? STATUS_DEVICE_NOT_CONNECTED : STATUS_DEVICE_DATA_ERROR;
    }

    Delay.QuadPart = -10 * 1000;
    for (;;) {
        Result = UsbFunctionXhciResult(Child->Device, Endpoint, In, Length,
                                       (BOOLEAN)(Waited >= BUS_TRANSFER_TIMEOUT_MS || Child->Gone));

        if (Result != XFER_NAK) {
            break;
        }

        if (Looks < 400) {
            Looks += 1;
            KeStallExecutionProcessor(25);

        } else {
            KeDelayExecutionThread(KernelMode, FALSE, &Delay);
            Waited += 10;
        }
    }

    if (Result == XFER_STALL) {
        *UsbdStatus = USBD_STATUS_STALL_PID;
        return STATUS_DEVICE_DATA_ERROR;
    }

    if (Result < 0) {
        *UsbdStatus = USBD_STATUS_DEV_NOT_RESPONDING;
        return Child->Gone ? STATUS_DEVICE_NOT_CONNECTED : Waited >= BUS_TRANSFER_TIMEOUT_MS ? STATUS_IO_TIMEOUT :
               STATUS_DEVICE_DATA_ERROR;
    }

    *Done = (ULONG)Result;
    return STATUS_SUCCESS;
}

static NTSTATUS
BusBulk (
    IN PBUS_CHILD Child,
    IN PBUS_PIPE Pipe,
    IN OUT PUCHAR Buffer,
    IN ULONG Length,
    OUT PULONG Moved,
    OUT PULONG UsbdStatus
    )
{
    BOOLEAN In = (BOOLEAN)((Pipe->EndpointAddress & 0x80) != 0);
    LARGE_INTEGER Delay;
    ULONG Chunk;
    ULONG Done;
    ULONG Naks;
    NTSTATUS Status;
    LONG Result;

    *Moved = 0;
    *UsbdStatus = USBD_STATUS_SUCCESS;
    if (!BusOpenPipe(Child, Pipe)) {
        *UsbdStatus = USBD_STATUS_NO_MEMORY;
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    do {
        Chunk = Length - *Moved;
        if (Chunk > BUS_BOUNCE_SIZE) {
            Chunk = BUS_BOUNCE_SIZE;
        }

        if (!In && Chunk != 0) {
            RtlCopyMemory(Child->Bounce, Buffer + *Moved, Chunk);
        }

        if (Pipe->Xhci) {
            Status = BusXhciBulk(Child, Pipe, In, Chunk, &Done, UsbdStatus);
            if (!NT_SUCCESS(Status)) {
                return Status;
            }

            goto Moved;
        }

        Done = 0;
        Naks = 0;
        for (;;) {
            UsbFunctionStartPipe(&Pipe->Pipe, Child->BounceLogical.LowPart + Done, Chunk - Done);
            if (!BusWaitPipe(Child, Pipe, BUS_TRANSFER_TIMEOUT_MS)) {

                //
                // Nothing came of it: the channel is taken back, and the pipe starts over.
                //

                UsbFunctionClosePipe(&Pipe->Pipe);
                Pipe->Opened = FALSE;
                *UsbdStatus = USBD_STATUS_DEV_NOT_RESPONDING;
                return Child->Gone ? STATUS_DEVICE_NOT_CONNECTED : STATUS_IO_TIMEOUT;
            }

            Result = UsbFunctionPipeResult(&Pipe->Pipe);
            if (Result == XFER_NAK) {

                //
                // The device is not ready: the rest again, at once a few times, then with a pause.
                //

                Done += Pipe->Pipe.Moved;
                if (Done > Chunk) {
                    Done = Chunk;
                }

                Naks += 1;
                if (Naks > BUS_TRANSFER_TIMEOUT_MS) {
                    *UsbdStatus = USBD_STATUS_DEV_NOT_RESPONDING;
                    return STATUS_IO_TIMEOUT;
                }

                if (Naks > 200) {
                    Delay.QuadPart = -10 * 1000;
                    KeDelayExecutionThread(KernelMode, FALSE, &Delay);

                } else {
                    KeStallExecutionProcessor(50);
                }

                if (Child->Gone) {
                    *UsbdStatus = USBD_STATUS_DEVICE_GONE;
                    return STATUS_DEVICE_NOT_CONNECTED;
                }

                continue;
            }

            if (Result == XFER_STALL) {
                *UsbdStatus = USBD_STATUS_STALL_PID;
                return STATUS_DEVICE_DATA_ERROR;
            }

            if (Result < 0) {
                *UsbdStatus = USBD_STATUS_DEV_NOT_RESPONDING;
                return STATUS_DEVICE_DATA_ERROR;
            }

            Done += (ULONG)Result;
            break;
        }

Moved:
        if (Done > Chunk) {
            Done = Chunk;
        }

        if (In && Done != 0) {
            RtlCopyMemory(Buffer + *Moved, Child->Bounce, Done);
        }

        *Moved += Done;
    } while (Done == Chunk && *Moved < Length);

    return STATUS_SUCCESS;
}

static PVOID
BusBuffer (
    IN PVOID Buffer,
    IN PMDL Mdl
    )
{
    if (Buffer != NULL) {
        return Buffer;
    }

    return Mdl != NULL ? MmGetSystemAddressForMdlSafe(Mdl, NormalPagePriority) : NULL;
}

static NTSTATUS
BusControlUrb (
    IN PBUS_CHILD Child,
    IN PURB Urb,
    IN ULONG RequestType,
    IN ULONG Request,
    IN ULONG Value,
    IN ULONG Index,
    IN PVOID Buffer,
    IN PMDL Mdl,
    IN OUT PULONG Length
    )
{
    PVOID Data = BusBuffer(Buffer, Mdl);
    LONG Result;

    if (*Length != 0 && Data == NULL) {
        Urb->UrbHeader.Status = USBD_STATUS_INVALID_PARAMETER;
        return STATUS_INVALID_PARAMETER;
    }

    Result = BusControl(Child, RequestType, Request, Value, Index, Data, *Length);
    if (Result < 0) {
        *Length = 0;
        Urb->UrbHeader.Status = Result == XFER_STALL ? USBD_STATUS_STALL_PID : USBD_STATUS_DEV_NOT_RESPONDING;
        return Child->Gone ? STATUS_DEVICE_NOT_CONNECTED : STATUS_DEVICE_DATA_ERROR;
    }

    *Length = (ULONG)Result;
    Urb->UrbHeader.Status = USBD_STATUS_SUCCESS;
    return STATUS_SUCCESS;
}

static NTSTATUS
BusUrb (
    IN PBUS_CHILD Child,
    IN OUT PURB Urb
    )

/*++

Routine Description:

    A request of a client driver to its device, run to its end. In the
    thread of the child.

--*/

{
    PUSB_CONFIGURATION_DESCRIPTOR Configuration;
    PUSBD_INTERFACE_INFORMATION Information;
    PBUS_PIPE Pipe;
    PUCHAR Limit = (PUCHAR)Urb + Urb->UrbHeader.Length;
    NTSTATUS Status = STATUS_SUCCESS;
    ULONG UsbdStatus;
    ULONG Recipient;
    ULONG Length;
    ULONG Moved;
    PUCHAR Data;

    Urb->UrbHeader.Status = USBD_STATUS_SUCCESS;
    if (Child->Gone) {
        Urb->UrbHeader.Status = USBD_STATUS_DEVICE_GONE;
        return STATUS_DEVICE_NOT_CONNECTED;
    }

    switch (Urb->UrbHeader.Function) {
    case URB_FUNCTION_GET_DESCRIPTOR_FROM_DEVICE:
    case URB_FUNCTION_GET_DESCRIPTOR_FROM_INTERFACE:
    case URB_FUNCTION_GET_DESCRIPTOR_FROM_ENDPOINT:
        Recipient = Urb->UrbHeader.Function == URB_FUNCTION_GET_DESCRIPTOR_FROM_DEVICE ? 0 :
                    Urb->UrbHeader.Function == URB_FUNCTION_GET_DESCRIPTOR_FROM_INTERFACE ? 1 : 2;

        Length = Urb->UrbControlDescriptorRequest.TransferBufferLength;
        Status = BusControlUrb(Child, Urb, 0x80 | Recipient, USB_REQUEST_GET_DESCRIPTOR,
                               (Urb->UrbControlDescriptorRequest.DescriptorType << 8) |
                               Urb->UrbControlDescriptorRequest.Index,
                               Urb->UrbControlDescriptorRequest.LanguageId,
                               Urb->UrbControlDescriptorRequest.TransferBuffer,
                               Urb->UrbControlDescriptorRequest.TransferBufferMDL, &Length);

        Urb->UrbControlDescriptorRequest.TransferBufferLength = Length;
        break;

    case URB_FUNCTION_SELECT_CONFIGURATION:
        Configuration = Urb->UrbSelectConfiguration.ConfigurationDescriptor;
        BusClosePipes(Child);
        if (Configuration == NULL) {
            BusControl(Child, 0x00, USB_REQUEST_SET_CONFIGURATION, 0, 0, NULL, 0);
            Child->Configured = 0;
            Urb->UrbSelectConfiguration.ConfigurationHandle = NULL;
            break;
        }

        if (BusControl(Child, 0x00, USB_REQUEST_SET_CONFIGURATION, Configuration->bConfigurationValue, 0, NULL, 0) < 0) {
            Urb->UrbHeader.Status = USBD_STATUS_DEV_NOT_RESPONDING;
            Status = STATUS_DEVICE_DATA_ERROR;
            break;
        }

        Child->Configured = Configuration->bConfigurationValue;
        Urb->UrbSelectConfiguration.ConfigurationHandle = (USBD_CONFIGURATION_HANDLE)Child;
        Information = &Urb->UrbSelectConfiguration.Interface;
        while ((PUCHAR)Information + FIELD_OFFSET(USBD_INTERFACE_INFORMATION, Pipes) <= Limit &&
               Information->Length >= FIELD_OFFSET(USBD_INTERFACE_INFORMATION, Pipes)) {

            Status = BusSelectInterface(Child, Information, Limit);
            if (!NT_SUCCESS(Status)) {
                Urb->UrbHeader.Status = USBD_STATUS_INVALID_PARAMETER;
                break;
            }

            Information = (PUSBD_INTERFACE_INFORMATION)((PUCHAR)Information + Information->Length);
        }

        break;

    case URB_FUNCTION_SELECT_INTERFACE:
        Status = BusSelectInterface(Child, &Urb->UrbSelectInterface.Interface, Limit);
        if (!NT_SUCCESS(Status)) {
            Urb->UrbHeader.Status = USBD_STATUS_INVALID_PARAMETER;
        }

        break;

    case URB_FUNCTION_BULK_OR_INTERRUPT_TRANSFER:
        Pipe = (PBUS_PIPE)Urb->UrbBulkOrInterruptTransfer.PipeHandle;
        if (Pipe < &Child->Pipes[0] || Pipe >= &Child->Pipes[BUS_MAXIMUM_PIPES] || !Pipe->Used) {
            Urb->UrbHeader.Status = USBD_STATUS_INVALID_PIPE_HANDLE;
            Status = STATUS_INVALID_PARAMETER;
            break;
        }

        if (Pipe->Type != UsbdPipeTypeBulk) {

            //
            // A read of an interrupt endpoint does not come here (BusQueueRead); writing to one, and
            // isochronous endpoints: not yet.
            //

            Urb->UrbBulkOrInterruptTransfer.TransferBufferLength = 0;
            Urb->UrbHeader.Status = USBD_STATUS_NOT_SUPPORTED;
            Status = STATUS_NOT_SUPPORTED;
            break;
        }

        Length = Urb->UrbBulkOrInterruptTransfer.TransferBufferLength;
        Data = BusBuffer(Urb->UrbBulkOrInterruptTransfer.TransferBuffer, Urb->UrbBulkOrInterruptTransfer.TransferBufferMDL);
        if (Length != 0 && Data == NULL) {
            Urb->UrbHeader.Status = USBD_STATUS_INVALID_PARAMETER;
            Status = STATUS_INVALID_PARAMETER;
            break;
        }

        Status = BusBulk(Child, Pipe, Data, Length, &Moved, &UsbdStatus);
        Urb->UrbBulkOrInterruptTransfer.TransferBufferLength = Moved;
        Urb->UrbHeader.Status = UsbdStatus;
        break;

    case URB_FUNCTION_CONTROL_TRANSFER:
        Data = Urb->UrbControlTransfer.SetupPacket;
        Length = Urb->UrbControlTransfer.TransferBufferLength;
        Status = BusControlUrb(Child, Urb, Data[0], Data[1], Data[2] | (Data[3] << 8), Data[4] | (Data[5] << 8),
                               Urb->UrbControlTransfer.TransferBuffer, Urb->UrbControlTransfer.TransferBufferMDL, &Length);

        Urb->UrbControlTransfer.TransferBufferLength = Length;
        break;

    case URB_FUNCTION_VENDOR_DEVICE:
    case URB_FUNCTION_VENDOR_INTERFACE:
    case URB_FUNCTION_VENDOR_ENDPOINT:
    case URB_FUNCTION_VENDOR_OTHER:
    case URB_FUNCTION_CLASS_DEVICE:
    case URB_FUNCTION_CLASS_INTERFACE:
    case URB_FUNCTION_CLASS_ENDPOINT:
    case URB_FUNCTION_CLASS_OTHER:
        switch (Urb->UrbHeader.Function) {
        case URB_FUNCTION_VENDOR_DEVICE:    Recipient = 0x40; break;
        case URB_FUNCTION_VENDOR_INTERFACE: Recipient = 0x41; break;
        case URB_FUNCTION_VENDOR_ENDPOINT:  Recipient = 0x42; break;
        case URB_FUNCTION_VENDOR_OTHER:     Recipient = 0x43; break;
        case URB_FUNCTION_CLASS_DEVICE:     Recipient = 0x20; break;
        case URB_FUNCTION_CLASS_INTERFACE:  Recipient = 0x21; break;
        case URB_FUNCTION_CLASS_ENDPOINT:   Recipient = 0x22; break;
        default:                            Recipient = 0x23; break;
        }

        if (Urb->UrbControlVendorClassRequest.TransferFlags & USBD_TRANSFER_DIRECTION_IN) {
            Recipient |= 0x80;
        }

        Length = Urb->UrbControlVendorClassRequest.TransferBufferLength;
        Status = BusControlUrb(Child, Urb, Recipient | (Urb->UrbControlVendorClassRequest.RequestTypeReservedBits & 0x1C),
                               Urb->UrbControlVendorClassRequest.Request, Urb->UrbControlVendorClassRequest.Value,
                               Urb->UrbControlVendorClassRequest.Index,
                               Urb->UrbControlVendorClassRequest.TransferBuffer,
                               Urb->UrbControlVendorClassRequest.TransferBufferMDL, &Length);

        Urb->UrbControlVendorClassRequest.TransferBufferLength = Length;
        break;

    case URB_FUNCTION_GET_STATUS_FROM_DEVICE:
    case URB_FUNCTION_GET_STATUS_FROM_INTERFACE:
    case URB_FUNCTION_GET_STATUS_FROM_ENDPOINT:
    case URB_FUNCTION_GET_STATUS_FROM_OTHER:
        Recipient = Urb->UrbHeader.Function == URB_FUNCTION_GET_STATUS_FROM_DEVICE ? 0 :
                    Urb->UrbHeader.Function == URB_FUNCTION_GET_STATUS_FROM_INTERFACE ? 1 :
                    Urb->UrbHeader.Function == URB_FUNCTION_GET_STATUS_FROM_ENDPOINT ? 2 : 3;

        Length = Urb->UrbControlGetStatusRequest.TransferBufferLength;
        Status = BusControlUrb(Child, Urb, 0x80 | Recipient, USB_REQUEST_GET_STATUS, 0,
                               Urb->UrbControlGetStatusRequest.Index, Urb->UrbControlGetStatusRequest.TransferBuffer,
                               Urb->UrbControlGetStatusRequest.TransferBufferMDL, &Length);

        Urb->UrbControlGetStatusRequest.TransferBufferLength = Length;
        break;

    case URB_FUNCTION_SET_FEATURE_TO_DEVICE:
    case URB_FUNCTION_SET_FEATURE_TO_INTERFACE:
    case URB_FUNCTION_SET_FEATURE_TO_ENDPOINT:
    case URB_FUNCTION_SET_FEATURE_TO_OTHER:
    case URB_FUNCTION_CLEAR_FEATURE_TO_DEVICE:
    case URB_FUNCTION_CLEAR_FEATURE_TO_INTERFACE:
    case URB_FUNCTION_CLEAR_FEATURE_TO_ENDPOINT:
    case URB_FUNCTION_CLEAR_FEATURE_TO_OTHER:
        switch (Urb->UrbHeader.Function) {
        case URB_FUNCTION_SET_FEATURE_TO_DEVICE:
        case URB_FUNCTION_CLEAR_FEATURE_TO_DEVICE:      Recipient = 0; break;
        case URB_FUNCTION_SET_FEATURE_TO_INTERFACE:
        case URB_FUNCTION_CLEAR_FEATURE_TO_INTERFACE:   Recipient = 1; break;
        case URB_FUNCTION_SET_FEATURE_TO_ENDPOINT:
        case URB_FUNCTION_CLEAR_FEATURE_TO_ENDPOINT:    Recipient = 2; break;
        default:                                        Recipient = 3; break;
        }

        Length = 0;
        Status = BusControlUrb(Child, Urb, Recipient,
                               Urb->UrbHeader.Function >= URB_FUNCTION_CLEAR_FEATURE_TO_DEVICE &&
                               Urb->UrbHeader.Function != URB_FUNCTION_SET_FEATURE_TO_OTHER ? USB_REQUEST_CLEAR_FEATURE :
                               USB_REQUEST_SET_FEATURE,
                               Urb->UrbControlFeatureRequest.FeatureSelector, Urb->UrbControlFeatureRequest.Index, NULL, NULL,
                               &Length);

        break;

    case URB_FUNCTION_GET_CONFIGURATION:
        Length = Urb->UrbControlGetConfigurationRequest.TransferBufferLength;
        Status = BusControlUrb(Child, Urb, 0x80, USB_REQUEST_GET_CONFIGURATION, 0, 0,
                               Urb->UrbControlGetConfigurationRequest.TransferBuffer,
                               Urb->UrbControlGetConfigurationRequest.TransferBufferMDL, &Length);

        Urb->UrbControlGetConfigurationRequest.TransferBufferLength = Length;
        break;

    case URB_FUNCTION_GET_INTERFACE:
        Length = Urb->UrbControlGetInterfaceRequest.TransferBufferLength;
        Status = BusControlUrb(Child, Urb, 0x81, USB_REQUEST_GET_INTERFACE, 0, Urb->UrbControlGetInterfaceRequest.Interface,
                               Urb->UrbControlGetInterfaceRequest.TransferBuffer,
                               Urb->UrbControlGetInterfaceRequest.TransferBufferMDL, &Length);

        Urb->UrbControlGetInterfaceRequest.TransferBufferLength = Length;
        break;

    case URB_FUNCTION_SYNC_RESET_PIPE_AND_CLEAR_STALL:
    case URB_FUNCTION_SYNC_RESET_PIPE:
    case URB_FUNCTION_SYNC_CLEAR_STALL:
        Pipe = (PBUS_PIPE)Urb->UrbPipeRequest.PipeHandle;
        if (Pipe < &Child->Pipes[0] || Pipe >= &Child->Pipes[BUS_MAXIMUM_PIPES] || !Pipe->Used) {
            Urb->UrbHeader.Status = USBD_STATUS_INVALID_PIPE_HANDLE;
            Status = STATUS_INVALID_PARAMETER;
            break;
        }

        //
        // The halt of the endpoint cleared, and the pipe opened again: its next packet is DATA0.
        //

        if (Urb->UrbHeader.Function != URB_FUNCTION_SYNC_RESET_PIPE) {
            BusControl(Child, 0x02, USB_REQUEST_CLEAR_FEATURE, 0, Pipe->EndpointAddress, NULL, 0);
        }

        if (Urb->UrbHeader.Function != URB_FUNCTION_SYNC_CLEAR_STALL && Pipe->Opened && !Pipe->Xhci) {
            UsbFunctionClosePipe(&Pipe->Pipe);
            Pipe->Opened = FALSE;
        }

        break;

    case URB_FUNCTION_ABORT_PIPE:

        //
        // The reads that wait on the pipe end; nothing else of it is under way while this runs, the
        // requests of a child run one at a time.
        //

        Pipe = (PBUS_PIPE)Urb->UrbPipeRequest.PipeHandle;
        if (Pipe >= &Child->Pipes[0] && Pipe < &Child->Pipes[BUS_MAXIMUM_PIPES]) {
            BusEndReads(Child, Pipe, STATUS_CANCELLED, USBD_STATUS_CANCELED);
        }

        break;

    case URB_FUNCTION_GET_CURRENT_FRAME_NUMBER:
        Urb->UrbGetCurrentFrameNumber.FrameNumber = 0;
        break;

    default:
        Urb->UrbHeader.Status = USBD_STATUS_NOT_SUPPORTED;
        Status = STATUS_NOT_SUPPORTED;
        break;
    }

    return Status;
}

//
// The reads of interrupt endpoints. A client driver leaves one waiting for as long as the device has
// nothing to say (hidusb's read of a game controller), so they do not go through the queue, where the
// next request would wait behind them: they wait in a list, and the thread of the child reads the
// endpoints that have one every few milliseconds, as bcmusb.c reads the keyboards. A report read
// when its read has just been cancelled is kept for the next.
//

static PBUS_PIPE
BusReadPipe (
    IN PBUS_CHILD Child,
    IN PIRP Irp
    )
{
    PURB Urb = IoGetCurrentIrpStackLocation(Irp)->Parameters.Others.Argument1;
    PBUS_PIPE Pipe;

    if (Urb == NULL || Urb->UrbHeader.Function != URB_FUNCTION_BULK_OR_INTERRUPT_TRANSFER) {
        return NULL;
    }

    Pipe = (PBUS_PIPE)Urb->UrbBulkOrInterruptTransfer.PipeHandle;
    if (Pipe < &Child->Pipes[0] || Pipe >= &Child->Pipes[BUS_MAXIMUM_PIPES] || !Pipe->Used ||
        Pipe->Type != UsbdPipeTypeInterrupt || (Pipe->EndpointAddress & 0x80) == 0) {

        return NULL;
    }

    return Pipe;
}

static VOID
BusCancelRead (
    IN PDEVICE_OBJECT DeviceObject,
    IN PIRP Irp
    )
{
    PBUS_CHILD Child = DeviceObject->DeviceExtension;
    PURB Urb = IoGetCurrentIrpStackLocation(Irp)->Parameters.Others.Argument1;
    KIRQL Irql;

    IoReleaseCancelSpinLock(Irp->CancelIrql);
    KeAcquireSpinLock(&Child->QueueLock, &Irql);
    RemoveEntryList(&Irp->Tail.Overlay.ListEntry);
    KeReleaseSpinLock(&Child->QueueLock, Irql);
    Urb->UrbBulkOrInterruptTransfer.TransferBufferLength = 0;
    Urb->UrbHeader.Status = USBD_STATUS_CANCELED;
    Irp->IoStatus.Information = 0;
    Irp->IoStatus.Status = STATUS_CANCELLED;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
}

static NTSTATUS
BusQueueRead (
    IN PBUS_CHILD Child,
    IN PIRP Irp
    )
{
    KIRQL Irql;

    IoMarkIrpPending(Irp);
    KeAcquireSpinLock(&Child->QueueLock, &Irql);
    IoSetCancelRoutine(Irp, BusCancelRead);
    if (Irp->Cancel && IoSetCancelRoutine(Irp, NULL) != NULL) {

        //
        // Cancelled before it was queued, and the routine will not be called: it ends here.
        //

        KeReleaseSpinLock(&Child->QueueLock, Irql);
        Irp->IoStatus.Information = 0;
        Irp->IoStatus.Status = STATUS_CANCELLED;
        IoCompleteRequest(Irp, IO_NO_INCREMENT);
        return STATUS_PENDING;
    }

    InsertTailList(&Child->Reads, &Irp->Tail.Overlay.ListEntry);
    KeReleaseSpinLock(&Child->QueueLock, Irql);
    KeReleaseSemaphore(&Child->QueueSemaphore, 0, 1, FALSE);
    return STATUS_PENDING;
}

static PIRP
BusTakeRead (
    IN PBUS_CHILD Child,
    IN PBUS_PIPE Pipe
    )

/*++

Routine Description:

    The first waiting read of a pipe (of any, if Pipe is NULL), taken out of
    the list for the caller to complete; NULL if there is none. One that is
    being cancelled is left to its cancel routine.

--*/

{
    PLIST_ENTRY Entry;
    KIRQL Irql;
    PIRP Irp;

    KeAcquireSpinLock(&Child->QueueLock, &Irql);
    for (Entry = Child->Reads.Flink; Entry != &Child->Reads; Entry = Entry->Flink) {
        Irp = CONTAINING_RECORD(Entry, IRP, Tail.Overlay.ListEntry);
        if ((Pipe == NULL || BusReadPipe(Child, Irp) == Pipe) && IoSetCancelRoutine(Irp, NULL) != NULL) {
            RemoveEntryList(Entry);
            KeReleaseSpinLock(&Child->QueueLock, Irql);
            return Irp;
        }
    }

    KeReleaseSpinLock(&Child->QueueLock, Irql);
    return NULL;
}

static VOID
BusEndRead (
    IN PIRP Irp,
    IN NTSTATUS Status,
    IN ULONG UsbdStatus,
    IN PUCHAR Data,
    IN ULONG Length
    )
{
    PURB Urb = IoGetCurrentIrpStackLocation(Irp)->Parameters.Others.Argument1;
    PUCHAR Buffer = BusBuffer(Urb->UrbBulkOrInterruptTransfer.TransferBuffer,
                              Urb->UrbBulkOrInterruptTransfer.TransferBufferMDL);

    if (Length > Urb->UrbBulkOrInterruptTransfer.TransferBufferLength) {
        Length = Urb->UrbBulkOrInterruptTransfer.TransferBufferLength;
    }

    if (Buffer == NULL) {
        Length = 0;
    }

    if (Length != 0) {
        RtlCopyMemory(Buffer, Data, Length);
    }

    Urb->UrbBulkOrInterruptTransfer.TransferBufferLength = Length;
    Urb->UrbHeader.Status = UsbdStatus;
    Irp->IoStatus.Information = 0;
    Irp->IoStatus.Status = Status;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
}

static VOID
BusEndReads (
    IN PBUS_CHILD Child,
    IN PBUS_PIPE Pipe,
    IN NTSTATUS Status,
    IN ULONG UsbdStatus
    )
{
    PIRP Irp;

    while ((Irp = BusTakeRead(Child, Pipe)) != NULL) {
        BusEndRead(Irp, Status, UsbdStatus, NULL, 0);
    }
}

static BOOLEAN
BusPollReads (
    IN PBUS_CHILD Child
    )

/*++

Routine Description:

    Each interrupt endpoint that has a read waiting is read once, and the
    read given what came. In the thread of the child.

Return Value:

    TRUE if reads are still waiting.

--*/

{
    PBUS_PIPE Pipe;
    PLIST_ENTRY Entry;
    BOOLEAN Wanted[BUS_MAXIMUM_PIPES];
    BOOLEAN Waiting;
    ULONG Index;
    KIRQL Irql;
    LONG Result;
    PIRP Irp;

    if (Child->Gone || Child->Stop) {
        BusEndReads(Child, NULL, STATUS_DEVICE_NOT_CONNECTED, USBD_STATUS_DEVICE_GONE);
        return FALSE;
    }

    RtlZeroMemory(Wanted, sizeof(Wanted));
    KeAcquireSpinLock(&Child->QueueLock, &Irql);
    for (Entry = Child->Reads.Flink; Entry != &Child->Reads; Entry = Entry->Flink) {
        Pipe = BusReadPipe(Child, CONTAINING_RECORD(Entry, IRP, Tail.Overlay.ListEntry));
        if (Pipe != NULL) {
            Wanted[Pipe - &Child->Pipes[0]] = TRUE;
        }
    }

    KeReleaseSpinLock(&Child->QueueLock, Irql);
    for (Index = 0; Index < BUS_MAXIMUM_PIPES; Index += 1) {
        Pipe = &Child->Pipes[Index];
        if (!Wanted[Index]) {
            continue;
        }

        if (Pipe->Held == NULL) {
            Pipe->Held = ExAllocatePoolWithTag(NonPagedPool, BUS_REPORT_SIZE, 'BbsU');
            if (Pipe->Held == NULL) {
                continue;
            }
        }

        if (!Pipe->HeldValid) {
            Result = UsbFunctionInterrupt(Child->Device, Pipe->EndpointAddress & 0x0F, Pipe->MaximumPacket, Pipe->Interval,
                                          &Pipe->Toggle, Pipe->Held, BUS_REPORT_SIZE);

            if (Result >= 0) {
                Pipe->HeldLength = (ULONG)Result;
                Pipe->HeldValid = TRUE;
                Pipe->Failures = 0;

            } else if (Result == XFER_STALL) {
                Irp = BusTakeRead(Child, Pipe);
                if (Irp != NULL) {
                    BusEndRead(Irp, STATUS_DEVICE_DATA_ERROR, USBD_STATUS_STALL_PID, NULL, 0);
                }

            } else if (Result == XFER_ERROR) {
                Pipe->Failures += 1;
                if (Pipe->Failures >= BUS_READ_FAILURES) {
                    Pipe->Failures = 0;
                    Irp = BusTakeRead(Child, Pipe);
                    if (Irp != NULL) {
                        BusEndRead(Irp, STATUS_DEVICE_DATA_ERROR, USBD_STATUS_DEV_NOT_RESPONDING, NULL, 0);
                    }
                }
            }
        }

        if (Pipe->HeldValid) {
            Irp = BusTakeRead(Child, Pipe);
            if (Irp != NULL) {
                Pipe->HeldValid = FALSE;
                BusEndRead(Irp, STATUS_SUCCESS, USBD_STATUS_SUCCESS, Pipe->Held, Pipe->HeldLength);
            }
        }
    }

    KeAcquireSpinLock(&Child->QueueLock, &Irql);
    Waiting = (BOOLEAN)!IsListEmpty(&Child->Reads);
    KeReleaseSpinLock(&Child->QueueLock, Irql);
    return Waiting;
}

static VOID
BusChildThread (
    IN PVOID Context
    )
{
    PBUS_CHILD Child = Context;
    PIO_STACK_LOCATION Stack;
    PLIST_ENTRY Entry;
    LARGE_INTEGER Poll;
    BOOLEAN Reading = FALSE;
    NTSTATUS Status;
    KIRQL Irql;
    PIRP Irp;

    Poll.QuadPart = -10 * 1000 * BUS_POLL_MS;
    for (;;) {

        //
        // A request, or the time to read the interrupt endpoints again while reads wait.
        //

        KeWaitForSingleObject(&Child->QueueSemaphore, Executive, KernelMode, FALSE, Reading ? &Poll : NULL);
        KeAcquireSpinLock(&Child->QueueLock, &Irql);
        Entry = IsListEmpty(&Child->Queue) ? NULL : RemoveHeadList(&Child->Queue);
        KeReleaseSpinLock(&Child->QueueLock, Irql);
        Reading = BusPollReads(Child);
        if (Entry == NULL) {
            if (Child->Stop) {
                break;
            }

            continue;
        }

        Irp = CONTAINING_RECORD(Entry, IRP, Tail.Overlay.ListEntry);
        Stack = IoGetCurrentIrpStackLocation(Irp);
        Status = BusUrb(Child, (PURB)Stack->Parameters.Others.Argument1);
        Irp->IoStatus.Information = 0;
        Irp->IoStatus.Status = Status;
        IoCompleteRequest(Irp, IO_NO_INCREMENT);
    }

    PsTerminateSystemThread(STATUS_SUCCESS);
}

//
// A child, as Plug and Play sees it.
//

static PWCHAR
BusText (
    IN ULONG Characters
    )
{
    PWCHAR Text = ExAllocatePoolWithTag(PagedPool, Characters * sizeof(WCHAR), 'BbsU');

    if (Text != NULL) {
        RtlZeroMemory(Text, Characters * sizeof(WCHAR));
    }

    return Text;
}

static NTSTATUS
BusChildQueryId (
    IN PBUS_CHILD Child,
    IN BUS_QUERY_ID_TYPE Type,
    OUT PULONG_PTR Information
    )
{
    PUSB_INTERFACE_DESCRIPTOR Interface = BusFindInterface(Child, 0, 0);
    PUSB_CONFIGURATION_DESCRIPTOR Configuration = (PUSB_CONFIGURATION_DESCRIPTOR)Child->Configuration;
    PWCHAR Text = BusText(256);
    PWCHAR At = Text;
    ULONG Class = Child->Descriptor.bDeviceClass;
    ULONG SubClass = Child->Descriptor.bDeviceSubClass;
    ULONG Protocol = Child->Descriptor.bDeviceProtocol;

    if (Text == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    switch (Type) {
    case BusQueryDeviceID:
        swprintf(Text, L"USB\\Vid_%04x&Pid_%04x", Child->Descriptor.idVendor, Child->Descriptor.idProduct);
        break;

    case BusQueryHardwareIDs:
        At += swprintf(At, L"USB\\Vid_%04x&Pid_%04x&Rev_%04x", Child->Descriptor.idVendor, Child->Descriptor.idProduct,
                       Child->Descriptor.bcdDevice) + 1;

        swprintf(At, L"USB\\Vid_%04x&Pid_%04x", Child->Descriptor.idVendor, Child->Descriptor.idProduct);
        break;

    case BusQueryCompatibleIDs:

        //
        // A device of several interfaces is a composite one; else the class is the device's, or that of
        // its one interface.
        //

        if (Class == 0 && Child->ConfigurationLength >= sizeof(USB_CONFIGURATION_DESCRIPTOR) &&
            Configuration->bNumInterfaces > 1) {

            swprintf(Text, L"USB\\COMPOSITE");
            break;
        }

        if (Class == 0 && Interface != NULL) {
            Class = Interface->bInterfaceClass;
            SubClass = Interface->bInterfaceSubClass;
            Protocol = Interface->bInterfaceProtocol;
        }

        At += swprintf(At, L"USB\\Class_%02x&SubClass_%02x&Prot_%02x", Class, SubClass, Protocol) + 1;
        At += swprintf(At, L"USB\\Class_%02x&SubClass_%02x", Class, SubClass) + 1;
        swprintf(At, L"USB\\Class_%02x", Class);
        break;

    case BusQueryInstanceID:
        if (Child->Serial[0] != 0) {
            swprintf(Text, L"%s", Child->Serial);

        } else {
            swprintf(Text, L"%u", Child->Slot + 1);
        }

        break;

    default:
        ExFreePool(Text);
        return STATUS_NOT_SUPPORTED;
    }

    *Information = (ULONG_PTR)Text;
    return STATUS_SUCCESS;
}

static VOID
BusDeleteChild (
    IN PDEVICE_OBJECT DeviceObject
    )
{
    PBUS_CHILD Child = DeviceObject->DeviceExtension;

    Child->Stop = TRUE;
    KeReleaseSemaphore(&Child->QueueSemaphore, 0, 1, FALSE);
    if (Child->ThreadObject != NULL) {
        KeWaitForSingleObject(Child->ThreadObject, Executive, KernelMode, FALSE, NULL);
        ObDereferenceObject(Child->ThreadObject);
    }

    BusClosePipes(Child);
    if (Child->Bounce != NULL) {
        HalFreeCommonBuffer(BusAdapter, BUS_BOUNCE_ALLOCATION, Child->BounceBaseLogical, Child->BounceBase, FALSE);
    }

    ExAcquireFastMutex(&BusLock);
    if (BusChildren[Child->Slot] == DeviceObject) {
        BusChildren[Child->Slot] = NULL;
    }

    ExReleaseFastMutex(&BusLock);
    IoDeleteDevice(DeviceObject);
}

static NTSTATUS
BusChildPnp (
    IN PDEVICE_OBJECT DeviceObject,
    IN PIRP Irp
    )
{
    PBUS_CHILD Child = DeviceObject->DeviceExtension;
    PIO_STACK_LOCATION Stack = IoGetCurrentIrpStackLocation(Irp);
    PDEVICE_CAPABILITIES Capabilities;
    PDEVICE_RELATIONS Relations;
    PPNP_BUS_INFORMATION BusInformation;
    NTSTATUS Status = Irp->IoStatus.Status;
    PWCHAR Text;
    ULONG Index;

    switch (Stack->MinorFunction) {
    case IRP_MN_START_DEVICE:
    case IRP_MN_QUERY_STOP_DEVICE:
    case IRP_MN_CANCEL_STOP_DEVICE:
    case IRP_MN_STOP_DEVICE:
    case IRP_MN_QUERY_REMOVE_DEVICE:
    case IRP_MN_CANCEL_REMOVE_DEVICE:
    case IRP_MN_SURPRISE_REMOVAL:
        Status = STATUS_SUCCESS;
        break;

    case IRP_MN_REMOVE_DEVICE:

        //
        // The object of a device that is still plugged in stays, for the next start of it.
        //

        Status = STATUS_SUCCESS;
        if (Child->Gone || !Child->Reported) {
            Irp->IoStatus.Status = Status;
            IoCompleteRequest(Irp, IO_NO_INCREMENT);
            BusDeleteChild(DeviceObject);
            return Status;
        }

        BusClosePipes(Child);
        break;

    case IRP_MN_QUERY_DEVICE_RELATIONS:
        if (Stack->Parameters.QueryDeviceRelations.Type != TargetDeviceRelation) {
            break;
        }

        Relations = ExAllocatePoolWithTag(PagedPool, sizeof(DEVICE_RELATIONS), 'BbsU');
        if (Relations == NULL) {
            Status = STATUS_INSUFFICIENT_RESOURCES;
            break;
        }

        Relations->Count = 1;
        Relations->Objects[0] = DeviceObject;
        ObReferenceObject(DeviceObject);
        Irp->IoStatus.Information = (ULONG_PTR)Relations;
        Status = STATUS_SUCCESS;
        break;

    case IRP_MN_QUERY_ID:
        Status = BusChildQueryId(Child, Stack->Parameters.QueryId.IdType, &Irp->IoStatus.Information);
        if (Status == STATUS_NOT_SUPPORTED) {
            Status = Irp->IoStatus.Status;
        }

        break;

    case IRP_MN_QUERY_CAPABILITIES:
        Capabilities = Stack->Parameters.DeviceCapabilities.Capabilities;
        Capabilities->Removable = TRUE;
        Capabilities->SurpriseRemovalOK = FALSE;
        Capabilities->UniqueID = (BOOLEAN)(Child->Serial[0] != 0);
        Capabilities->SilentInstall = FALSE;
        Capabilities->RawDeviceOK = FALSE;
        Capabilities->Address = Child->Slot + 1;
        Capabilities->UINumber = (ULONG)-1;
        Capabilities->DeviceState[PowerSystemWorking] = PowerDeviceD0;
        for (Index = PowerSystemSleeping1; Index < PowerSystemMaximum; Index += 1) {
            Capabilities->DeviceState[Index] = PowerDeviceD3;
        }

        Capabilities->SystemWake = PowerSystemUnspecified;
        Capabilities->DeviceWake = PowerDeviceUnspecified;
        Status = STATUS_SUCCESS;
        break;

    case IRP_MN_QUERY_DEVICE_TEXT:
        if (Stack->Parameters.QueryDeviceText.DeviceTextType != DeviceTextDescription &&
            Stack->Parameters.QueryDeviceText.DeviceTextType != DeviceTextLocationInformation) {

            break;
        }

        Text = BusText(96);
        if (Text == NULL) {
            Status = STATUS_INSUFFICIENT_RESOURCES;
            break;
        }

        if (Stack->Parameters.QueryDeviceText.DeviceTextType == DeviceTextLocationInformation) {
            swprintf(Text, L"USB device %u of the Raspberry Pi", Child->Device + 1);

        } else if (Child->Product[0] != 0) {
            swprintf(Text, L"%s", Child->Product);

        } else {
            swprintf(Text, L"USB Device");
        }

        Irp->IoStatus.Information = (ULONG_PTR)Text;
        Status = STATUS_SUCCESS;
        break;

    case IRP_MN_QUERY_BUS_INFORMATION:
        BusInformation = ExAllocatePoolWithTag(PagedPool, sizeof(PNP_BUS_INFORMATION), 'BbsU');
        if (BusInformation == NULL) {
            Status = STATUS_INSUFFICIENT_RESOURCES;
            break;
        }

        BusInformation->BusTypeGuid = UsbBusTypeGuid;
        BusInformation->LegacyBusType = PNPBus;
        BusInformation->BusNumber = 0;
        Irp->IoStatus.Information = (ULONG_PTR)BusInformation;
        Status = STATUS_SUCCESS;
        break;

    default:
        break;
    }

    return BusComplete(Irp, Status);
}

NTSTATUS
UsbBusDispatch (
    IN PDEVICE_OBJECT DeviceObject,
    IN PIRP Irp
    )

/*++

Routine Description:

    Every request to the bus device or to a child; bcmusb.c hands them over
    (UsbBusOwns).

--*/

{
    PIO_STACK_LOCATION Stack = IoGetCurrentIrpStackLocation(Irp);
    PBUS_CHILD Child = DeviceObject->DeviceExtension;
    NTSTATUS Status;
    KIRQL Irql;
    PURB Urb;

    switch (Stack->MajorFunction) {
    case IRP_MJ_PNP:
        return BusChildPnp(DeviceObject, Irp);

    case IRP_MJ_POWER:
        Status = Irp->IoStatus.Status;
        if (Stack->MinorFunction == IRP_MN_SET_POWER || Stack->MinorFunction == IRP_MN_QUERY_POWER) {
            Status = STATUS_SUCCESS;

        } else if (Stack->MinorFunction == IRP_MN_WAIT_WAKE) {
            Status = STATUS_NOT_SUPPORTED;
        }

        PoStartNextPowerIrp(Irp);
        return BusComplete(Irp, Status);

    case IRP_MJ_CREATE:
    case IRP_MJ_CLOSE:
    case IRP_MJ_CLEANUP:
        return BusComplete(Irp, STATUS_SUCCESS);

    case IRP_MJ_INTERNAL_DEVICE_CONTROL:
        switch (Stack->Parameters.DeviceIoControl.IoControlCode) {
        case IOCTL_INTERNAL_USB_SUBMIT_URB:
            Urb = Stack->Parameters.Others.Argument1;
            if (Urb == NULL) {
                return BusComplete(Irp, STATUS_INVALID_PARAMETER);
            }

            if (Child->Gone || Child->Stop) {
                Urb->UrbHeader.Status = USBD_STATUS_DEVICE_GONE;
                return BusComplete(Irp, STATUS_DEVICE_NOT_CONNECTED);
            }

            if (BusReadPipe(Child, Irp) != NULL) {
                return BusQueueRead(Child, Irp);
            }

            IoMarkIrpPending(Irp);
            KeAcquireSpinLock(&Child->QueueLock, &Irql);
            InsertTailList(&Child->Queue, &Irp->Tail.Overlay.ListEntry);
            KeReleaseSpinLock(&Child->QueueLock, Irql);
            KeReleaseSemaphore(&Child->QueueSemaphore, 0, 1, FALSE);
            return STATUS_PENDING;

        case IOCTL_INTERNAL_USB_GET_PORT_STATUS:
            if (Stack->Parameters.Others.Argument1 != NULL) {
                *(PULONG)Stack->Parameters.Others.Argument1 = Child->Gone ? 0 : (USBD_PORT_ENABLED | USBD_PORT_CONNECTED);
            }

            return BusComplete(Irp, STATUS_SUCCESS);

        case IOCTL_INTERNAL_USB_RESET_PORT:
        case IOCTL_INTERNAL_USB_ENABLE_PORT:
        case IOCTL_INTERNAL_USB_CYCLE_PORT:

            //
            // The port is the host's to reset; the device is there and enabled, or gone.
            //

            return BusComplete(Irp, Child->Gone ? STATUS_DEVICE_NOT_CONNECTED : STATUS_SUCCESS);

        default:
            return BusComplete(Irp, STATUS_NOT_SUPPORTED);
        }

    default:
        return BusComplete(Irp, Irp->IoStatus.Status);
    }
}

//
// The functions of the host, looked over by the thread of bcmusb.c.
//

static BOOLEAN
BusIsEthernet (
    IN PUSB_FUNCTION Function
    )
{
    return (BOOLEAN)((Function->Vendor == USB_VENDOR_SMSC &&
                      (Function->Product == USB_PRODUCT_LAN9500 || Function->Product == USB_PRODUCT_LAN7800)) ||
                     Function->Class == USB_CLASS_COMMUNICATION);
}

static VOID
BusCreateChild (
    IN PUSB_FUNCTION Function,
    IN ULONG Slot
    )
{
    PUSB_CONFIGURATION_DESCRIPTOR Configuration;
    PDEVICE_OBJECT DeviceObject;
    PBUS_CHILD Child;
    NTSTATUS Status;
    LONG Length;

    Status = IoCreateDevice(BusDriver, sizeof(BUS_CHILD), NULL, FILE_DEVICE_UNKNOWN, FILE_AUTOGENERATED_DEVICE_NAME, FALSE,
                            &DeviceObject);

    if (!NT_SUCCESS(Status)) {
        return;
    }

    Child = DeviceObject->DeviceExtension;
    RtlZeroMemory(Child, sizeof(BUS_CHILD));
    Child->Signature = BUS_CHILD_SIGNATURE;
    Child->Self = DeviceObject;
    Child->Slot = Slot;
    Child->Device = Function->Device;
    Child->Speed = Function->Speed;
    KeInitializeSpinLock(&Child->QueueLock);
    InitializeListHead(&Child->Queue);
    InitializeListHead(&Child->Reads);
    KeInitializeSemaphore(&Child->QueueSemaphore, 0, MAXLONG);

    //
    // Its descriptors: the device's, the whole of its first configuration, its texts.
    //

    Length = BusControl(Child, 0x80, USB_REQUEST_GET_DESCRIPTOR, USB_DEVICE_DESCRIPTOR_TYPE << 8, 0, &Child->Descriptor,
                        sizeof(USB_DEVICE_DESCRIPTOR));

    if (Length < (LONG)sizeof(USB_DEVICE_DESCRIPTOR)) {
        IoDeleteDevice(DeviceObject);
        return;
    }

    Length = BusControl(Child, 0x80, USB_REQUEST_GET_DESCRIPTOR, USB_CONFIGURATION_DESCRIPTOR_TYPE << 8, 0,
                        Child->Configuration, sizeof(USB_CONFIGURATION_DESCRIPTOR));

    Configuration = (PUSB_CONFIGURATION_DESCRIPTOR)Child->Configuration;
    if (Length >= (LONG)sizeof(USB_CONFIGURATION_DESCRIPTOR)) {
        Length = Configuration->wTotalLength;
        if (Length > BUS_CONFIGURATION_SIZE) {
            Length = BUS_CONFIGURATION_SIZE;
        }

        Length = BusControl(Child, 0x80, USB_REQUEST_GET_DESCRIPTOR, USB_CONFIGURATION_DESCRIPTOR_TYPE << 8, 0,
                            Child->Configuration, (ULONG)Length);
    }

    Child->ConfigurationLength = Length > 0 ? (ULONG)Length : 0;
    BusString(Child, Child->Descriptor.iSerialNumber, Child->Serial, sizeof(Child->Serial) / sizeof(WCHAR));
    BusString(Child, Child->Descriptor.iProduct, Child->Product, sizeof(Child->Product) / sizeof(WCHAR));
    Child->BounceBase = HalAllocateCommonBuffer(BusAdapter, BUS_BOUNCE_ALLOCATION, &Child->BounceBaseLogical, FALSE);
    if (Child->BounceBase != NULL) {

        //
        // The part used begins at a 64 KB boundary: a transfer of the xHCI must not cross one.
        //

        Length = (LONG)((0x10000 - (Child->BounceBaseLogical.LowPart & 0xFFFF)) & 0xFFFF);
        Child->Bounce = Child->BounceBase + Length;
        Child->BounceLogical = Child->BounceBaseLogical;
        Child->BounceLogical.LowPart += (ULONG)Length;
    }

    if (Child->Bounce == NULL ||
        !NT_SUCCESS(PsCreateSystemThread(&Child->Thread, THREAD_ALL_ACCESS, NULL, NULL, NULL, BusChildThread, Child))) {

        if (Child->Bounce != NULL) {
            HalFreeCommonBuffer(BusAdapter, BUS_BOUNCE_ALLOCATION, Child->BounceBaseLogical, Child->BounceBase, FALSE);
        }

        IoDeleteDevice(DeviceObject);
        return;
    }

    ObReferenceObjectByHandle(Child->Thread, THREAD_ALL_ACCESS, NULL, KernelMode, &Child->ThreadObject, NULL);
    ZwClose(Child->Thread);
    DeviceObject->StackSize = 2;
    DeviceObject->Flags |= DO_DIRECT_IO | DO_POWER_PAGABLE;
    DeviceObject->Flags &= ~DO_DEVICE_INITIALIZING;
    ExAcquireFastMutex(&BusLock);
    BusChildren[Slot] = DeviceObject;
    ExReleaseFastMutex(&BusLock);
}

VOID
UsbBusScan (
    VOID
    )

/*++

Routine Description:

    The functions of the host compared with the children: a child whose
    device went is marked gone, a function that has none gets one, and Plug
    and Play is told to ask again. Called by the thread of bcmusb.c from
    time to time, with no lock of the host held.

--*/

{
    USB_FUNCTION Function;
    PBUS_CHILD Child;
    BOOLEAN Seen[BUS_MAXIMUM_CHILDREN];
    BOOLEAN Changed = FALSE;
    ULONG Index;
    ULONG Slot;
    ULONG Free;

    if (!BusReady || BusAdapter == NULL) {
        return;
    }

    RtlZeroMemory(Seen, sizeof(Seen));
    for (Index = 0; UsbGetFunction(Index, &Function); Index += 1) {
        if (BusIsEthernet(&Function)) {
            continue;
        }

        Free = BUS_MAXIMUM_CHILDREN;
        for (Slot = 0; Slot < BUS_MAXIMUM_CHILDREN; Slot += 1) {
            if (BusChildren[Slot] == NULL) {
                if (Free == BUS_MAXIMUM_CHILDREN) {
                    Free = Slot;
                }

                continue;
            }

            Child = BusChildren[Slot]->DeviceExtension;
            if (!Child->Gone && Child->Device == Function.Device && Child->Descriptor.idVendor == Function.Vendor &&
                Child->Descriptor.idProduct == Function.Product) {

                Seen[Slot] = TRUE;
                break;
            }
        }

        if (Slot == BUS_MAXIMUM_CHILDREN && Free != BUS_MAXIMUM_CHILDREN) {
            BusCreateChild(&Function, Free);
            if (BusChildren[Free] != NULL) {
                Seen[Free] = TRUE;
                Changed = TRUE;
            }
        }
    }

    for (Slot = 0; Slot < BUS_MAXIMUM_CHILDREN; Slot += 1) {
        if (BusChildren[Slot] != NULL && !Seen[Slot]) {
            Child = BusChildren[Slot]->DeviceExtension;
            if (!Child->Gone) {
                Child->Gone = TRUE;
                Changed = TRUE;
                KeReleaseSemaphore(&Child->QueueSemaphore, 0, 1, FALSE);
                if (!Child->Reported) {
                    BusDeleteChild(BusChildren[Slot]);
                }
            }
        }
    }

    if (Changed && BusParent != NULL) {
        IoInvalidateDeviceRelations(BusParent, BusRelations);
    }
}
