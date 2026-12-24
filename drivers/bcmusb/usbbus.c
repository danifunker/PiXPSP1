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

    Isochronous endpoints (sound): on the DesignWare core, a packet a frame
    from the interrupt of the host, which this file connects for them alone
    (the section "Isochronous transfers" below); a composite device gets
    usbccgp.sys of XP as its driver, which sends its requests here as any
    client does; and the bus interface a client asks for the time of the bus
    (USB_BUS_INTERFACE_USBDI, the frame number).

    On the xHCI of a Pi 4 the packets of an isochronous request are queued
    on the ring of the endpoint and the thread of the child looks after them
    ("Isochronous transfers on the xHCI"): written without a board to run it
    on.

    A full speed device behind a high speed hub on the DesignWare core (any
    sound device on a Pi 2 or 3, whose hub is on the board) has its packets
    go through the transaction translator of the hub as split transactions,
    from the same interrupt: written without a board to run it on, its
    order of things tried in the emulator with the core told to split.

    What is not there yet: writing to an interrupt endpoint, power
    management.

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
#include "..\bcmsound\piarm64.h"
#include "usbdi.h"
#include "usbioctl.h"
#include "bcmusb.h"
#include "xhci.h"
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
#define BUS_ISO_PIPES           4               // isochronous pipes open at once, of all the children
#define BUS_ISO_RING            4               // requests of a pipe the interrupt has at once
#define BUS_ISO_BUFFER          2048            // a packet: 1023 bytes at most at full speed; the parts of one that
                                                // comes through a transaction translator, each at a word
#define BUS_SPLIT_DATA          USB_SPLIT_DATA  // a part of a packet in a split transaction
#define BUS_SPLIT_ROOM          192             // the room of a part that comes
#define BUS_SPLIT_PARTS         8
#define BUS_SPLIT_FIRST_COMPLETE 2              // microframes from the start split to the first complete split
#define BUS_SPLIT_WINDOW        7               // and to the last
#define BUS_STAGE_NONE          0               // of a pipe through a translator: between packets,
#define BUS_STAGE_OUT           1               // sending the parts of one,
#define BUS_STAGE_IN_START      2               // the start split of one that comes is out,
#define BUS_STAGE_IN_COMPLETE   3               // fetching its parts
#define BUS_XISO_TRBS           64              // the ring of an isochronous endpoint on the xHCI
#define BUS_XISO_SLOTS          48              // its packets under way at once, each with a buffer
#define BUS_XISO_REQUESTS       8               // and the requests they are of
#define BUS_XISO_DATA           (BUS_XISO_TRBS * 16)
#define BUS_XISO_SLOT_MAXIMUM   4096

//
// An endpoint of more than 1024 bytes an interval (a high-speed one of two or three packets a
// microframe: a camera) has the longest ring, more packets under way and a page for each, so that
// none lies across a 64 KB boundary, in a larger piece of memory.
//

#define BUS_XISO_LARGE_TRBS     255
#define BUS_XISO_LARGE_SLOTS    224
#define BUS_XISO_LARGE_DATA     0x1000
#define BUS_XISO_LARGE_SLOT     0x1000
#define BUS_XISO_ALLOCATION     0x20000         // twice 64 KB: the part used lies within one such block
#define BUS_XISO_OVERDUE_MS     3000            // a request with no event this long after its time is given up
#define BUS_XISO_POLL_MS        4               // how often the thread of a child looks at such a pipe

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
    UCHAR Interface;                            // the interface the endpoint is of
    struct _BUS_ISO *Iso;                       // an isochronous endpoint that is open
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

//
// An isochronous pipe that is open. Its requests wait in a list, from which a deferred routine hands
// up to BUS_ISO_RING of them to the interrupt service routine (the ring: Reap <= Head <= Limit <= Tail,
// counted on and on): the routine sends or takes the packets of the request at Head, one a frame, and
// moves Head on; the deferred routine completes what is behind Head.
//

typedef struct _BUS_ISO_REQUEST {
    PIRP Irp;
    PURB Urb;
    PUCHAR Data;
    ULONG Packet;                               // the packet that goes next
    ULONG Errors;
    BOOLEAN Cancelled;
} BUS_ISO_REQUEST, *PBUS_ISO_REQUEST;

typedef struct _BUS_XISO_REQUEST {
    PIRP Irp;
    PURB Urb;
    PUCHAR Data;
    ULONG Packets;
    ULONG FirstTrb;                             // the place of its first packet on the ring
    ULONG FirstSlot;                            // and the buffer of it
    ULONG Deadline;
} BUS_XISO_REQUEST, *PBUS_XISO_REQUEST;

typedef struct _BUS_ISO {
    BOOLEAN Used;
    BOOLEAN Closing;                            // under Lock: the deferred routine leaves the ring alone
    BOOLEAN Running;                            // of the interrupt: packets may be started
    BOOLEAN Busy;                               // of the interrupt: a packet is on the channel
    struct _BUS_CHILD *Child;
    PBUS_PIPE Pipe;
    ULONG Period;                               // frames of the core from one packet to the next
    ULONG LastFrame;                            // the frame the last packet was started for
    ULONG PacketLength;                         // of the packet on the channel

    //
    // Through a transaction translator (of the interrupt): the stage of the packet, the microframe
    // it began in, what of it went or came, and the parts that came.
    //

    ULONG Split;                                // the hub and port of the translator, or 0
    UCHAR Stage;
    UCHAR Parts;
    ULONG PacketFrame;
    ULONG PartDone;
    ULONG PartLength;
    USHORT PartLengths[BUS_SPLIT_PARTS];
    ULONG Head;                                 // of the interrupt
    ULONG Limit;                                // of the interrupt: the ring is filled up to here
    ULONG Tail;                                 // under Lock
    ULONG Reap;                                 // under Lock
    BUS_ISO_REQUEST Ring[BUS_ISO_RING];
    KSPIN_LOCK Lock;
    LIST_ENTRY Pending;                         // under Lock: the requests that wait, which can be cancelled
    KDPC Dpc;
    PUCHAR Buffer;
    PHYSICAL_ADDRESS BufferLogical;

    //
    // On the xHCI of a Pi 4 (the section "Isochronous transfers on the xHCI"): the ring and the
    // buffers of the packets, the results of the TRBs, and the requests the controller has, in
    // their order. Of the thread of the child, with BusXisoLock.
    //

    BOOLEAN Xhci;
    PUCHAR XBase;
    PHYSICAL_ADDRESS XBaseLogical;
    PUCHAR XMemory;
    ULONG XAddress;
    PULONG XResults;
    ULONG XSlotSize;
    ULONG XTrbs;
    ULONG XSlots;
    ULONG XData;
    ULONG XAllocation;
    ULONG XNextSlot;
    ULONG XOutstanding;
    ULONG XHead;
    ULONG XCount;
    BUS_XISO_REQUEST XActive[BUS_XISO_REQUESTS];
} BUS_ISO, *PBUS_ISO;

static BUS_ISO BusIso[BUS_ISO_PIPES];
static PKINTERRUPT BusInterrupt;
static BOOLEAN BusInterruptTried;
static FAST_MUTEX BusXisoLock;
static KSPIN_LOCK BusInterruptLock;
static ULONG BusFrame;                          // the frames of the core, counted on past its 14 bits
static ULONG BusFrameRaw;
static ULONG BusFrameShift;                     // 3 on a high speed root port: the core counts microframes

BOOLEAN UsbFunctionHostInterrupt (OUT PINTERFACE_TYPE Interface, OUT PULONG BusNumber, OUT PULONG Level, OUT PULONG Vector);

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
    ExInitializeFastMutex(&BusXisoLock);
    KeInitializeSpinLock(&BusInterruptLock);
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
static VOID BusCloseIso (IN struct _BUS_CHILD *Child, IN struct _BUS_PIPE *Pipe);
static VOID BusOpenIso (IN struct _BUS_CHILD *Child, IN struct _BUS_PIPE *Pipe);
static VOID BusFlushIso (IN struct _BUS_PIPE *Pipe);
static NTSTATUS BusQueueIso (IN struct _BUS_CHILD *Child, IN PIRP Irp);
static ULONG BusCurrentFrame (VOID);
static BOOLEAN BusXisoPoll (IN struct _BUS_CHILD *Child);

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
        BusCloseIso(Child, &Child->Pipes[Index]);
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

    //
    // The isochronous endpoints of the setting the interface had are closed, and their slots free:
    // the setting without endpoints is how a client stops a stream, and another setting may have
    // the same endpoint with another packet size.
    //

    for (Slot = 0; Slot < BUS_MAXIMUM_PIPES; Slot += 1) {
        Pipe = &Child->Pipes[Slot];
        if (Pipe->Used && Pipe->Type == UsbdPipeTypeIsochronous && Pipe->Interface == Information->InterfaceNumber) {
            BusCloseIso(Child, Pipe);
            RtlZeroMemory(Pipe, sizeof(BUS_PIPE));
        }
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

                //
                // (An isochronous endpoint at high speed may have two or three packets a
                // microframe: the size is that of them all.)
                //

                if (Pipe->Type == UsbdPipeTypeIsochronous && Child->Speed == SPEED_HIGH) {
                    Pipe->MaximumPacket = (USHORT)(Pipe->MaximumPacket * (1 + ((Endpoint->wMaxPacketSize >> 11) & 3)));
                }
                Pipe->Interval = Endpoint->bInterval;
                Pipe->Interface = Information->InterfaceNumber;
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

    //
    // The setting is told to the device when it is not the first one, or when the interface has
    // others (back to the setting without endpoints, which ends a stream).
    //

    Information->NumberOfPipes = Count;
    if ((Information->AlternateSetting != 0 || BusFindInterface(Child, Information->InterfaceNumber, 1) != NULL) &&
        BusControl(Child, 0x01, USB_REQUEST_SET_INTERFACE, Information->AlternateSetting, Information->InterfaceNumber, NULL,
                   0) < 0) {

        return STATUS_UNSUCCESSFUL;
    }

    //
    // Its isochronous endpoints get their channels now, in the thread of the child: their requests
    // come at any level.
    //

    for (Slot = 0; Slot < BUS_MAXIMUM_PIPES; Slot += 1) {
        Pipe = &Child->Pipes[Slot];
        if (Pipe->Used && Pipe->Type == UsbdPipeTypeIsochronous && Pipe->Interface == Information->InterfaceNumber) {
            BusOpenIso(Child, Pipe);
        }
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

        if (Pipe->Type == UsbdPipeTypeIsochronous) {
            BusFlushIso(Pipe);
            break;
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
            BusFlushIso(Pipe);
        }

        break;

    case URB_FUNCTION_GET_CURRENT_FRAME_NUMBER:
        Urb->UrbGetCurrentFrameNumber.FrameNumber = BusCurrentFrame();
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
    LARGE_INTEGER Stream;
    BOOLEAN Reading = FALSE;
    BOOLEAN Streaming = FALSE;
    NTSTATUS Status;
    KIRQL Irql;
    PIRP Irp;

    Poll.QuadPart = -10 * 1000 * BUS_POLL_MS;
    Stream.QuadPart = -10 * 1000 * BUS_XISO_POLL_MS;
    for (;;) {

        //
        // A request, or the time to read the interrupt endpoints again while reads wait.
        //

        KeWaitForSingleObject(&Child->QueueSemaphore, Executive, KernelMode, FALSE,
                              Streaming ? &Stream : Reading ? &Poll : NULL);

        KeAcquireSpinLock(&Child->QueueLock, &Irql);
        Entry = IsListEmpty(&Child->Queue) ? NULL : RemoveHeadList(&Child->Queue);
        KeReleaseSpinLock(&Child->QueueLock, Irql);
        Reading = BusPollReads(Child);
        Streaming = BusXisoPoll(Child);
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
// Isochronous transfers.
//
// A client (usbaudio.sys) sends requests of some packets each, a packet for a frame, ahead of the time
// they go out, at any level up to that of deferred routines, and expects them back one after the other
// as their frames pass. The core moves one packet when its channel is started for a frame; so the
// packets are started from the interrupt of the host, which this driver has no other use for: the halt
// of the channel, at which the next packet is started for the next frame, and the start of every frame
// while a pipe is open, for the packet that could not be started at a halt (no request was there, or
// the frame of the last packet is not over: the core of QEMU moves a packet the moment its channel is
// started, whatever the frame). The frame a packet goes in is not chosen by the client: its requests go
// out in their order, as soon as possible, which is all XP's audio driver asks for
// (USBD_START_ISO_TRANSFER_ASAP), and the frame of the first packet is written back to the request.
//

#ifndef USBD_STATUS_ISOCH_REQUEST_FAILED
#define USBD_STATUS_ISOCH_REQUEST_FAILED    ((USBD_STATUS)0xC0000B00L)
#endif
#ifndef USBD_STATUS_NOT_ACCESSED
#define USBD_STATUS_NOT_ACCESSED            ((USBD_STATUS)0xC000000FL)
#endif

static VOID
BusFrameUpdate (
    VOID
    )

/*++

Routine Description:

    The frames of the core counted on: it has 14 bits of them. At the level
    of the interrupt, or with its lock.

--*/

{
    ULONG Raw = UsbFunctionFrameNumber();

    BusFrame += (Raw - BusFrameRaw) & 0x3FFF;
    BusFrameRaw = Raw;
}

static BOOLEAN
BusFrameSynchronized (
    IN PVOID Context
    )
{
    BusFrameUpdate();
    *(PULONG)Context = BusFrame >> BusFrameShift;
    return TRUE;
}

static ULONG
BusCurrentFrame (
    VOID
    )

/*++

Routine Description:

    The frame of the bus as a client counts it: a millisecond each, 32 bits.

--*/

{
    ULONG Frame = 0;
    KIRQL Irql;

    if (BusInterrupt != NULL) {
        KeSynchronizeExecution(BusInterrupt, BusFrameSynchronized, &Frame);

    } else {
        KeAcquireSpinLock(&BusInterruptLock, &Irql);
        BusFrameShift = UsbFunctionRootIsHighSpeed() ? 3 : 0;       // an xHCI counts microframes too
        BusFrameSynchronized(&Frame);
        KeReleaseSpinLock(&BusInterruptLock, Irql);
    }

    return Frame;
}

static ULONG
BusIsoPacketLength (
    IN PURB Urb,
    IN ULONG Packet
    )
{
    ULONG Offset = Urb->UrbIsochronousTransfer.IsoPacket[Packet].Offset;
    ULONG End = Packet + 1 < Urb->UrbIsochronousTransfer.NumberOfPackets ?
                Urb->UrbIsochronousTransfer.IsoPacket[Packet + 1].Offset :
                Urb->UrbIsochronousTransfer.TransferBufferLength;

    if (End > Urb->UrbIsochronousTransfer.TransferBufferLength) {
        End = Urb->UrbIsochronousTransfer.TransferBufferLength;
    }

    return End > Offset ? End - Offset : 0;
}

static VOID
BusIsoFinishPacket (
    IN PBUS_ISO Iso,
    IN BOOLEAN Success,
    IN ULONG Length
    )

/*++

Routine Description:

    A packet of the request at the head of a pipe is over: its result goes
    into the request, and a request whose last packet it was is left to the
    deferred routine. At the level of the interrupt.

--*/

{
    PBUS_ISO_REQUEST Request = &Iso->Ring[Iso->Head % BUS_ISO_RING];
    PURB Urb = Request->Urb;
    PUSBD_ISO_PACKET_DESCRIPTOR Packet = &Urb->UrbIsochronousTransfer.IsoPacket[Request->Packet];

    if (!Success) {
        Packet->Status = USBD_STATUS_DEV_NOT_RESPONDING;
        Packet->Length = 0;
        Request->Errors += 1;

    } else {
        Packet->Status = USBD_STATUS_SUCCESS;
        if (Iso->Pipe->EndpointAddress & 0x80) {
            Packet->Length = Length;
        }
    }

    Request->Packet += 1;
    if (Request->Packet >= Urb->UrbIsochronousTransfer.NumberOfPackets) {
        Urb->UrbIsochronousTransfer.ErrorCount = Request->Errors;
        Urb->UrbHeader.Status = Request->Errors >= Urb->UrbIsochronousTransfer.NumberOfPackets ?
                                USBD_STATUS_ISOCH_REQUEST_FAILED : USBD_STATUS_SUCCESS;

        Iso->Head += 1;
        KeInsertQueueDpc(&Iso->Dpc, NULL, NULL);
    }
}

static VOID
BusSplitFinishIn (
    IN PBUS_ISO Iso,
    IN BOOLEAN Success
    )

/*++

Routine Description:

    A packet that came through a transaction translator is over: its parts,
    each of which came to a place of its own in the buffer, go to the request
    one behind the other.

--*/

{
    PBUS_ISO_REQUEST Request = &Iso->Ring[Iso->Head % BUS_ISO_RING];
    PUCHAR To = Request->Data + Request->Urb->UrbIsochronousTransfer.IsoPacket[Request->Packet].Offset;
    ULONG Total = 0;
    ULONG Length;
    ULONG Part;

    for (Part = 0; Success && Part < Iso->Parts; Part += 1) {
        Length = Iso->PartLengths[Part];
        if (Total + Length > Iso->PacketLength) {
            Length = Iso->PacketLength - Total;
        }

        if (Length != 0) {
            RtlCopyMemory(To + Total, Iso->Buffer + Part * BUS_SPLIT_ROOM, Length);
        }

        Total += Length;
    }

    Iso->Stage = BUS_STAGE_NONE;
    BusIsoFinishPacket(Iso, Success, Total);
}

static VOID
BusSplitNext (
    IN PBUS_ISO Iso
    )

/*++

Routine Description:

    The next split transaction of a pipe through a transaction translator
    started, if its microframe has come. A packet begins in the first
    microframe of a frame, one frame after the packet before it: going out,
    start splits with its parts, one in each microframe from there; coming
    in, a start split, and from the second microframe after it complete
    splits, one a microframe, until its last part is here or the time the
    hub keeps it is over. At the level of the interrupt.

--*/

{
    PBUS_ISO_REQUEST Request;
    BOOLEAN In = (BOOLEAN)((Iso->Pipe->EndpointAddress & 0x80) != 0);
    ULONG Target = BusFrame + 1;
    ULONG Units = 1 << BusFrameShift;
    ULONG Position;
    ULONG Length;
    PURB Urb;

    if (Iso->Stage == BUS_STAGE_NONE) {
        if (Iso->Head == Iso->Limit || (LONG)(Target - (Iso->PacketFrame + Units)) < 0 || (Target & (Units - 1)) != 0) {
            return;
        }

        Request = &Iso->Ring[Iso->Head % BUS_ISO_RING];
        Urb = Request->Urb;
        if (Request->Packet == 0) {
            Urb->UrbIsochronousTransfer.StartFrame = Target >> BusFrameShift;
        }

        Length = BusIsoPacketLength(Urb, Request->Packet);
        if (Length > Iso->Pipe->MaximumPacket) {
            Length = Iso->Pipe->MaximumPacket;
        }

        if (Length > BUS_SPLIT_PARTS * BUS_SPLIT_DATA) {
            Length = BUS_SPLIT_PARTS * BUS_SPLIT_DATA;
        }

        Iso->PacketLength = Length;
        Iso->PacketFrame = Target;
        Iso->PartDone = 0;
        Iso->Parts = 0;
        if (In) {
            Iso->Stage = BUS_STAGE_IN_START;
            Iso->PartLength = BUS_SPLIT_DATA;
            Iso->LastFrame = Target;
            Iso->Busy = TRUE;
            UsbFunctionStartIsoSplit(&Iso->Pipe->Pipe, Iso->Split, Iso->BufferLogical.LowPart, BUS_SPLIT_DATA,
                                     (BOOLEAN)((Target & 1) != 0), USB_SPLIT_ALL, FALSE);

            return;
        }

        if (Length != 0) {
            RtlCopyMemory(Iso->Buffer, Request->Data + Urb->UrbIsochronousTransfer.IsoPacket[Request->Packet].Offset, Length);
        }

        Iso->Stage = BUS_STAGE_OUT;

    } else if ((LONG)(Target - (Iso->LastFrame + 1)) < 0) {

        //
        // One transaction a microframe.
        //

        return;
    }

    if (Iso->Stage == BUS_STAGE_OUT) {
        Length = Iso->PacketLength - Iso->PartDone;
        if (Length > BUS_SPLIT_DATA) {
            Length = BUS_SPLIT_DATA;
        }

        Position = Iso->PartDone == 0 ? (Length == Iso->PacketLength ? USB_SPLIT_ALL : USB_SPLIT_BEGIN) :
                   Iso->PartDone + Length == Iso->PacketLength ? USB_SPLIT_END : USB_SPLIT_MIDDLE;

        Iso->PartLength = Length;
        Iso->LastFrame = Target;
        Iso->Busy = TRUE;
        UsbFunctionStartIsoSplit(&Iso->Pipe->Pipe, Iso->Split, Iso->BufferLogical.LowPart + Iso->PartDone, Length,
                                 (BOOLEAN)((Target & 1) != 0), Position, FALSE);

        return;
    }

    if (Iso->Stage == BUS_STAGE_IN_COMPLETE) {
        if (Target - Iso->PacketFrame < BUS_SPLIT_FIRST_COMPLETE) {
            return;
        }

        if (Target - Iso->PacketFrame > BUS_SPLIT_WINDOW || Iso->Parts >= BUS_SPLIT_PARTS) {

            //
            // The hub has it no longer: what came of it is the packet, nothing is none.
            //

            BusSplitFinishIn(Iso, (BOOLEAN)(Iso->Parts != 0));
            return;
        }

        Iso->PartLength = BUS_SPLIT_DATA;
        Iso->LastFrame = Target;
        Iso->Busy = TRUE;
        UsbFunctionStartIsoSplit(&Iso->Pipe->Pipe, Iso->Split, Iso->BufferLogical.LowPart + Iso->Parts * BUS_SPLIT_ROOM, BUS_SPLIT_DATA,
                                 (BOOLEAN)((Target & 1) != 0), USB_SPLIT_ALL, TRUE);
    }
}

static VOID
BusSplitDone (
    IN PBUS_ISO Iso
    )

/*++

Routine Description:

    The split transaction on the channel of a pipe is over. At the level of
    the interrupt.

--*/

{
    BOOLEAN More;
    LONG Result = UsbFunctionIsoSplitResult(&Iso->Pipe->Pipe, &More);
    ULONG Units = 1 << BusFrameShift;

    Iso->Busy = FALSE;
    switch (Iso->Stage) {
    case BUS_STAGE_OUT:
        if (Result == XFER_NAK && BusFrame + 2 - Iso->PacketFrame < Units) {

            //
            // It missed its microframe, and the frame has more: the part again.
            //

            return;
        }

        if (Result < 0) {
            Iso->Stage = BUS_STAGE_NONE;
            BusIsoFinishPacket(Iso, FALSE, 0);
            return;
        }

        Iso->PartDone += Iso->PartLength;
        if (Iso->PartDone >= Iso->PacketLength) {
            Iso->Stage = BUS_STAGE_NONE;
            BusIsoFinishPacket(Iso, TRUE, 0);
        }

        return;

    case BUS_STAGE_IN_START:
        if (Result < 0) {
            Iso->Stage = BUS_STAGE_NONE;
            BusIsoFinishPacket(Iso, FALSE, 0);
            return;
        }

        Iso->Stage = BUS_STAGE_IN_COMPLETE;
        return;

    case BUS_STAGE_IN_COMPLETE:
        if (Result == XFER_NAK) {

            //
            // Nothing yet: again in the next microframe, while the hub keeps the packet (BusSplitNext).
            //

            return;
        }

        if (Result < 0) {
            BusSplitFinishIn(Iso, FALSE);
            return;
        }

        Iso->PartLengths[Iso->Parts] = (USHORT)Result;
        Iso->Parts += 1;
        if (!More || Result == 0) {
            BusSplitFinishIn(Iso, TRUE);
        }

        return;
    }
}

static VOID
BusIsoNext (
    IN PBUS_ISO Iso
    )

/*++

Routine Description:

    The next packet of a pipe started, if a request has one and the frame of
    the last packet is over. At the level of the interrupt.

--*/

{
    PBUS_ISO_REQUEST Request;
    ULONG Target;
    ULONG Length;
    PURB Urb;

    if (!Iso->Running || Iso->Busy) {
        return;
    }

    if (Iso->Split) {
        BusSplitNext(Iso);
        return;
    }

    if (Iso->Head == Iso->Limit) {
        return;
    }

    Target = BusFrame + 1;
    if ((LONG)(Target - (Iso->LastFrame + Iso->Period)) < 0) {
        return;
    }

    Request = &Iso->Ring[Iso->Head % BUS_ISO_RING];
    Urb = Request->Urb;
    if (Request->Packet == 0) {
        Urb->UrbIsochronousTransfer.StartFrame = Target >> BusFrameShift;
    }

    Length = BusIsoPacketLength(Urb, Request->Packet);
    if (Length > Iso->Pipe->MaximumPacket) {
        Length = Iso->Pipe->MaximumPacket;
    }

    if (Length > BUS_ISO_BUFFER) {
        Length = BUS_ISO_BUFFER;
    }

    if ((Iso->Pipe->EndpointAddress & 0x80) == 0 && Length != 0) {
        RtlCopyMemory(Iso->Buffer, Request->Data + Urb->UrbIsochronousTransfer.IsoPacket[Request->Packet].Offset, Length);
    }

    Iso->PacketLength = Length;
    Iso->LastFrame = Target;
    Iso->Busy = TRUE;
    UsbFunctionStartIsoPipe(&Iso->Pipe->Pipe, Iso->BufferLogical.LowPart, Length, (BOOLEAN)((Target & 1) != 0));
}

static VOID
BusIsoPacketDone (
    IN PBUS_ISO Iso
    )

/*++

Routine Description:

    What was on the channel of a pipe is over: a packet, or a split
    transaction of one. At the level of the interrupt.

--*/

{
    PBUS_ISO_REQUEST Request = &Iso->Ring[Iso->Head % BUS_ISO_RING];
    PURB Urb = Request->Urb;
    LONG Result;
    ULONG Length = 0;

    if (Iso->Split) {
        BusSplitDone(Iso);
        return;
    }

    Result = UsbFunctionIsoPipeResult(&Iso->Pipe->Pipe);
    Iso->Busy = FALSE;
    if (Result >= 0 && (Iso->Pipe->EndpointAddress & 0x80)) {
        Length = (ULONG)Result;
        if (Length > Iso->PacketLength) {
            Length = Iso->PacketLength;
        }

        if (Length != 0) {
            RtlCopyMemory(Request->Data + Urb->UrbIsochronousTransfer.IsoPacket[Request->Packet].Offset, Iso->Buffer, Length);
        }
    }

    BusIsoFinishPacket(Iso, (BOOLEAN)(Result >= 0), Length);
}

static BOOLEAN
BusIsr (
    IN PKINTERRUPT Interrupt,
    IN PVOID Context
    )

/*++

Routine Description:

    The interrupt of the host, for the isochronous pipes: the start of a
    frame and the halts of their channels. Another driver has the same line
    for channels of its own (bcmeth.sys), and looks at those alone, as this
    one at its.

--*/

{
    BOOLEAN Mine = FALSE;
    PBUS_ISO Iso;
    ULONG Index;

    UNREFERENCED_PARAMETER(Interrupt);
    UNREFERENCED_PARAMETER(Context);

    if (UsbFunctionFrameInterrupt()) {
        Mine = TRUE;
    }

    BusFrameUpdate();
    for (Index = 0; Index < BUS_ISO_PIPES; Index += 1) {
        Iso = &BusIso[Index];
        if (!Iso->Used || Iso->Xhci) {
            continue;
        }

        //
        // The halt of a pipe that was stopped meanwhile is taken as well: left alone it would
        // interrupt for ever.
        //

        if (Iso->Busy && UsbFunctionPipeHalted(&Iso->Pipe->Pipe)) {
            Mine = TRUE;
            BusIsoPacketDone(Iso);
        }

        BusIsoNext(Iso);
    }

    return Mine;
}

static BOOLEAN
BusIsoPublish (
    IN PVOID Context
    )

/*++

Routine Description:

    The requests put into the ring are given to the interrupt, and a pipe
    that waited for one starts. Synchronized with the interrupt.

--*/

{
    PBUS_ISO Iso = Context;

    Iso->Limit = Iso->Tail;
    BusFrameUpdate();
    BusIsoNext(Iso);
    return TRUE;
}

static VOID
BusCompleteIso (
    IN PIRP Irp,
    IN PURB Urb,
    IN BOOLEAN Cancelled
    )
{
    ULONG Index;

    if (Cancelled) {
        for (Index = 0; Index < Urb->UrbIsochronousTransfer.NumberOfPackets; Index += 1) {
            Urb->UrbIsochronousTransfer.IsoPacket[Index].Status = USBD_STATUS_NOT_ACCESSED;
            Urb->UrbIsochronousTransfer.IsoPacket[Index].Length = 0;
        }

        Urb->UrbIsochronousTransfer.ErrorCount = Urb->UrbIsochronousTransfer.NumberOfPackets;
        Urb->UrbHeader.Status = USBD_STATUS_CANCELED;
    }

    Irp->IoStatus.Information = 0;
    Irp->IoStatus.Status = Cancelled ? STATUS_CANCELLED : STATUS_SUCCESS;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
}

static VOID
BusCancelIso (
    IN PDEVICE_OBJECT DeviceObject,
    IN PIRP Irp
    )

/*++

Routine Description:

    A request that waits in the list of its pipe is cancelled. One the
    interrupt has is not: its frames pass in some milliseconds.

--*/

{
    PBUS_ISO Iso = Irp->Tail.Overlay.DriverContext[0];
    PURB Urb = IoGetCurrentIrpStackLocation(Irp)->Parameters.Others.Argument1;
    KIRQL Irql;

    UNREFERENCED_PARAMETER(DeviceObject);

    IoReleaseCancelSpinLock(Irp->CancelIrql);
    KeAcquireSpinLock(&Iso->Lock, &Irql);
    RemoveEntryList(&Irp->Tail.Overlay.ListEntry);
    KeReleaseSpinLock(&Iso->Lock, Irql);
    BusCompleteIso(Irp, Urb, TRUE);
}

static VOID
BusIsoDpc (
    IN PKDPC Dpc,
    IN PVOID Context,
    IN PVOID Argument1,
    IN PVOID Argument2
    )

/*++

Routine Description:

    The deferred routine of a pipe: the requests the interrupt is through
    with are completed, and requests that wait are put into the ring in
    their place. A completed request brings the next of its client, so this
    goes round until nothing moved.

--*/

{
    PBUS_ISO Iso = Context;
    PBUS_ISO_REQUEST Request;
    BUS_ISO_REQUEST Done[BUS_ISO_RING];
    PLIST_ENTRY Entry;
    PLIST_ENTRY Next;
    BOOLEAN Added;
    ULONG Count;
    ULONG Head;
    ULONG Index;
    PIRP Irp;
    PURB Urb;

    UNREFERENCED_PARAMETER(Dpc);
    UNREFERENCED_PARAMETER(Argument1);
    UNREFERENCED_PARAMETER(Argument2);

    for (;;) {
        KeAcquireSpinLockAtDpcLevel(&Iso->Lock);
        if (!Iso->Used || Iso->Closing) {
            KeReleaseSpinLockFromDpcLevel(&Iso->Lock);
            return;
        }

        Count = 0;
        Head = Iso->Head;
        while (Iso->Reap != Head && Count < BUS_ISO_RING) {
            Done[Count] = Iso->Ring[Iso->Reap % BUS_ISO_RING];
            Count += 1;
            Iso->Reap += 1;
        }

        Added = FALSE;
        for (Entry = Iso->Pending.Flink; Entry != &Iso->Pending && Iso->Tail - Iso->Reap < BUS_ISO_RING; Entry = Next) {
            Next = Entry->Flink;
            Irp = CONTAINING_RECORD(Entry, IRP, Tail.Overlay.ListEntry);
            if (IoSetCancelRoutine(Irp, NULL) == NULL) {

                //
                // Being cancelled: its cancel routine takes it out of the list.
                //

                continue;
            }

            RemoveEntryList(Entry);
            Urb = IoGetCurrentIrpStackLocation(Irp)->Parameters.Others.Argument1;
            Request = &Iso->Ring[Iso->Tail % BUS_ISO_RING];
            Request->Irp = Irp;
            Request->Urb = Urb;
            Request->Data = BusBuffer(Urb->UrbIsochronousTransfer.TransferBuffer,
                                      Urb->UrbIsochronousTransfer.TransferBufferMDL);

            Request->Packet = 0;
            Request->Errors = 0;
            Request->Cancelled = FALSE;
            Iso->Tail += 1;
            Added = TRUE;
        }

        if (Added) {
            KeSynchronizeExecution(BusInterrupt, BusIsoPublish, Iso);
        }

        KeReleaseSpinLockFromDpcLevel(&Iso->Lock);
        for (Index = 0; Index < Count; Index += 1) {
            BusCompleteIso(Done[Index].Irp, Done[Index].Urb, FALSE);
        }

        if (Count == 0 && !Added) {
            return;
        }
    }
}

static NTSTATUS
BusQueueIso (
    IN PBUS_CHILD Child,
    IN PIRP Irp
    )

/*++

Routine Description:

    An isochronous request of a client: into the list of its pipe, for the
    deferred routine. At any level up to that of deferred routines.

--*/

{
    PURB Urb = IoGetCurrentIrpStackLocation(Irp)->Parameters.Others.Argument1;
    PBUS_PIPE Pipe = (PBUS_PIPE)Urb->UrbIsochronousTransfer.PipeHandle;
    PBUS_ISO Iso;
    ULONG Packets = Urb->UrbIsochronousTransfer.NumberOfPackets;
    KIRQL Irql;

    if (Pipe < &Child->Pipes[0] || Pipe >= &Child->Pipes[BUS_MAXIMUM_PIPES] || !Pipe->Used ||
        Pipe->Type != UsbdPipeTypeIsochronous) {

        Urb->UrbHeader.Status = USBD_STATUS_INVALID_PIPE_HANDLE;
        return BusComplete(Irp, STATUS_INVALID_PARAMETER);
    }

    Iso = Pipe->Iso;
    if (Iso == NULL) {

        //
        // The endpoint got no channel: a device behind a transaction translator or an xHCI, or all
        // the channels and pipes are taken.
        //

        Urb->UrbHeader.Status = USBD_STATUS_NOT_SUPPORTED;
        return BusComplete(Irp, STATUS_NOT_SUPPORTED);
    }

    if (Packets == 0 || Packets > 255 || (Iso->Xhci && Packets > Iso->XSlots) ||
        Urb->UrbHeader.Length < FIELD_OFFSET(URB, UrbIsochronousTransfer.IsoPacket) +
                                Packets * sizeof(USBD_ISO_PACKET_DESCRIPTOR) ||
        BusBuffer(Urb->UrbIsochronousTransfer.TransferBuffer, Urb->UrbIsochronousTransfer.TransferBufferMDL) == NULL) {

        Urb->UrbHeader.Status = USBD_STATUS_INVALID_PARAMETER;
        return BusComplete(Irp, STATUS_INVALID_PARAMETER);
    }

    IoMarkIrpPending(Irp);
    Irp->Tail.Overlay.DriverContext[0] = Iso;
    KeAcquireSpinLock(&Iso->Lock, &Irql);
    if (Iso->Closing || !Iso->Used || Iso->Pipe != Pipe) {
        KeReleaseSpinLock(&Iso->Lock, Irql);
        BusCompleteIso(Irp, Urb, TRUE);
        return STATUS_PENDING;
    }

    IoSetCancelRoutine(Irp, BusCancelIso);
    if (Irp->Cancel && IoSetCancelRoutine(Irp, NULL) != NULL) {
        KeReleaseSpinLock(&Iso->Lock, Irql);
        BusCompleteIso(Irp, Urb, TRUE);
        return STATUS_PENDING;
    }

    InsertTailList(&Iso->Pending, &Irp->Tail.Overlay.ListEntry);
    if (Iso->Xhci) {

        //
        // On the xHCI the thread of the child queues it.
        //

        KeReleaseSpinLock(&Iso->Lock, Irql);
        KeReleaseSemaphore(&Child->QueueSemaphore, 0, 1, FALSE);
        return STATUS_PENDING;
    }

    KeReleaseSpinLock(&Iso->Lock, Irql);
    KeInsertQueueDpc(&Iso->Dpc, NULL, NULL);
    return STATUS_PENDING;
}

//
// Isochronous transfers on the xHCI of a Pi 4. Nothing of bcmusb.sys is interrupted by that controller:
// its events are read by whoever waits for one. So the packets of a request are queued on the ring of
// the endpoint all at once, each from a buffer of its own, and the controller sends or takes them a
// packet an interval by itself; the thread of the child looks at the results every few milliseconds
// while such a pipe is open, completes the requests whose last packet is over and queues the next ones.
// A stream holds as long as its client keeps more than the time between two looks queued ahead, which
// XP's audio driver does with the buffers of the mixer.
//

static ULONG
BusMilliseconds (
    VOID
    )
{
    LARGE_INTEGER Time;

    KeQuerySystemTime(&Time);
    return (ULONG)(Time.QuadPart / 10000);
}

static VOID
BusXisoComplete (
    IN PBUS_ISO Iso,
    IN PBUS_XISO_REQUEST Request,
    IN BOOLEAN Cancelled
    )

/*++

Routine Description:

    A request the controller is through with (or that is taken back from it)
    completed: the result of each of its packets from the event of its TRB.
    A packet that went out leaves an event only when it failed, but for the
    last one of a request.

--*/

{
    PURB Urb = Request->Urb;
    PUSBD_ISO_PACKET_DESCRIPTOR Packet;
    BOOLEAN In = (BOOLEAN)((Iso->Pipe->EndpointAddress & 0x80) != 0);
    ULONG Errors = 0;
    ULONG Result;
    ULONG Length;
    ULONG Index;
    ULONG Slot;

    if (!Cancelled) {
        for (Index = 0; Index < Request->Packets; Index += 1) {
            Packet = &Urb->UrbIsochronousTransfer.IsoPacket[Index];
            Result = Iso->XResults[(Request->FirstTrb + Index) % (Iso->XTrbs - 1)];
            Slot = (Request->FirstSlot + Index) % Iso->XSlots;
            if (Result != 0 ? !XHCI_ISO_SUCCESS(Result) : In) {
                Packet->Status = USBD_STATUS_DEV_NOT_RESPONDING;
                Packet->Length = 0;
                Errors += 1;
                continue;
            }

            Packet->Status = USBD_STATUS_SUCCESS;
            if (In) {
                Length = BusIsoPacketLength(Urb, Index);
                if (Length > Iso->XSlotSize) {
                    Length = Iso->XSlotSize;
                }

                Length = XHCI_ISO_RESIDUAL(Result) < Length ? Length - XHCI_ISO_RESIDUAL(Result) : 0;
                if (Length != 0) {
                    RtlCopyMemory(Request->Data + Packet->Offset, Iso->XMemory + Iso->XData + Slot * Iso->XSlotSize, Length);
                }

                Packet->Length = Length;
            }
        }

        Urb->UrbIsochronousTransfer.ErrorCount = Errors;
        Urb->UrbHeader.Status = Errors >= Request->Packets ? USBD_STATUS_ISOCH_REQUEST_FAILED : USBD_STATUS_SUCCESS;
    }

    BusCompleteIso(Request->Irp, Urb, Cancelled);
}

static VOID
BusXisoService (
    IN PBUS_ISO Iso
    )

/*++

Routine Description:

    The requests of an isochronous pipe on the xHCI looked after: those the
    controller is through with are completed, in their order, and those that
    wait are queued while there is room for their packets. In the thread of
    the child, with the lock of these pipes.

--*/

{
    PBUS_XISO_REQUEST Request;
    PBUS_CHILD Child = Iso->Child;
    PBUS_PIPE Pipe = Iso->Pipe;
    BOOLEAN In = (BOOLEAN)((Pipe->EndpointAddress & 0x80) != 0);
    PLIST_ENTRY Entry;
    ULONG Length;
    ULONG Index;
    ULONG Slot;
    ULONG Now;
    KIRQL Irql;
    LONG Trb;
    PIRP Irp;
    PURB Urb;

    UsbFunctionXhciIsoPoll();
    Now = BusMilliseconds();
    while (Iso->XCount != 0) {
        Request = &Iso->XActive[Iso->XHead];
        if (Iso->XResults[(Request->FirstTrb + Request->Packets - 1) % (Iso->XTrbs - 1)] == 0 &&
            (LONG)(Now - Request->Deadline) < 0) {

            break;
        }

        //
        // Over, or long overdue: no event came for its last packet, and the stream must not stand
        // for that.
        //

        if (Iso->XResults[(Request->FirstTrb + Request->Packets - 1) % (Iso->XTrbs - 1)] == 0) {

            //
            // Overdue: the controller still has the packets of this request and of those after
            // it. They are taken back from it before anything is queued again: counted as free
            // while the controller held them, new packets came on top of them, and the camera of
            // a VMware machine, which takes 32 requests of a millisecond and no more, ended its
            // stream for good (Fusion, 2026-12-23).
            //

            UsbFunctionXhciIsoClose(Child->Device, Pipe->EndpointAddress & 0x0F, In, FALSE);
            while (Iso->XCount != 0) {
                Request = &Iso->XActive[Iso->XHead];
                BusXisoComplete(Iso, Request, FALSE);
                Iso->XHead = (Iso->XHead + 1) % BUS_XISO_REQUESTS;
                Iso->XCount -= 1;
            }

            Iso->XOutstanding = 0;
            Iso->XHead = 0;
            Iso->XNextSlot = 0;
            break;
        }

        BusXisoComplete(Iso, Request, FALSE);
        Iso->XOutstanding -= Request->Packets;
        Iso->XHead = (Iso->XHead + 1) % BUS_XISO_REQUESTS;
        Iso->XCount -= 1;
    }

    for (;;) {
        KeAcquireSpinLock(&Iso->Lock, &Irql);
        Irp = NULL;
        if (!Iso->Closing && Iso->XCount < BUS_XISO_REQUESTS) {
            for (Entry = Iso->Pending.Flink; Entry != &Iso->Pending; Entry = Entry->Flink) {
                Irp = CONTAINING_RECORD(Entry, IRP, Tail.Overlay.ListEntry);
                Urb = IoGetCurrentIrpStackLocation(Irp)->Parameters.Others.Argument1;
                if (Iso->XOutstanding + Urb->UrbIsochronousTransfer.NumberOfPackets > Iso->XSlots) {
                    Irp = NULL;
                    break;
                }

                if (IoSetCancelRoutine(Irp, NULL) != NULL) {
                    RemoveEntryList(Entry);
                    break;
                }

                //
                // Being cancelled: its cancel routine takes it out of the list.
                //

                Irp = NULL;
            }
        }

        KeReleaseSpinLock(&Iso->Lock, Irql);
        if (Irp == NULL) {
            break;
        }

        Urb = IoGetCurrentIrpStackLocation(Irp)->Parameters.Others.Argument1;
        Request = &Iso->XActive[(Iso->XHead + Iso->XCount) % BUS_XISO_REQUESTS];
        Request->Irp = Irp;
        Request->Urb = Urb;
        Request->Data = BusBuffer(Urb->UrbIsochronousTransfer.TransferBuffer, Urb->UrbIsochronousTransfer.TransferBufferMDL);
        Request->Packets = Urb->UrbIsochronousTransfer.NumberOfPackets;
        Request->FirstSlot = Iso->XNextSlot;
        Request->FirstTrb = 0;
        Request->Deadline = Now + (Iso->XOutstanding + Request->Packets) * Iso->Period / 8 + BUS_XISO_OVERDUE_MS;
        Urb->UrbIsochronousTransfer.StartFrame = BusCurrentFrame() + 1 + Iso->XOutstanding * Iso->Period / 8;
        for (Index = 0; Index < Request->Packets; Index += 1) {
            Slot = (Request->FirstSlot + Index) % Iso->XSlots;
            Length = BusIsoPacketLength(Urb, Index);
            if (Length > Pipe->MaximumPacket) {
                Length = Pipe->MaximumPacket;
            }

            if (Length > Iso->XSlotSize) {
                Length = Iso->XSlotSize;
            }

            if (!In && Length != 0) {
                RtlCopyMemory(Iso->XMemory + Iso->XData + Slot * Iso->XSlotSize,
                              Request->Data + Urb->UrbIsochronousTransfer.IsoPacket[Index].Offset, Length);
            }

            Trb = UsbFunctionXhciIsoQueue(Child->Device, Pipe->EndpointAddress & 0x0F, In,
                                          Iso->XAddress + Iso->XData + Slot * Iso->XSlotSize, Length,
                                          (BOOLEAN)(In || Index + 1 == Request->Packets));

            if (Trb < 0) {
                break;
            }

            if (Index == 0) {
                Request->FirstTrb = (ULONG)Trb;
            }
        }

        if (Index == 0) {

            //
            // The endpoint is not there (the device went): nothing of the request is on the ring.
            //

            BusCompleteIso(Irp, Urb, TRUE);
            continue;
        }

        //
        // (An endpoint that went in the middle of a request leaves it short; its deadline ends it.)
        //

        Iso->XNextSlot = (Request->FirstSlot + Request->Packets) % Iso->XSlots;
        Iso->XOutstanding += Request->Packets;
        Iso->XCount += 1;
    }
}

static BOOLEAN
BusXisoPoll (
    IN PBUS_CHILD Child
    )

/*++

Routine Description:

    The isochronous pipes a child has on the xHCI looked after. In the
    thread of the child.

Return Value:

    TRUE if it has such a pipe, and is to look again soon.

--*/

{
    BOOLEAN Any = FALSE;
    ULONG Index;

    for (Index = 0; Index < BUS_ISO_PIPES; Index += 1) {
        if (BusIso[Index].Used && BusIso[Index].Xhci && BusIso[Index].Child == Child) {
            ExAcquireFastMutex(&BusXisoLock);
            if (BusIso[Index].Used && BusIso[Index].Xhci && BusIso[Index].Child == Child && !BusIso[Index].Closing) {
                BusXisoService(&BusIso[Index]);
                Any = TRUE;
            }

            ExReleaseFastMutex(&BusXisoLock);
        }
    }

    return Any;
}

static VOID
BusXisoStop (
    IN PBUS_ISO Iso
    )

/*++

Routine Description:

    An isochronous pipe on the xHCI stopped: the endpoint is stopped and its
    ring set past what is on it, and every request the pipe has is
    completed, those the controller was not through with as cancelled. The
    pipe is left closing.

--*/

{
    PBUS_XISO_REQUEST Request;
    LIST_ENTRY Cancelled;
    PLIST_ENTRY Entry;
    PLIST_ENTRY Next;
    KIRQL Irql;
    PIRP Irp;

    ExAcquireFastMutex(&BusXisoLock);
    InitializeListHead(&Cancelled);
    KeAcquireSpinLock(&Iso->Lock, &Irql);
    Iso->Closing = TRUE;
    for (Entry = Iso->Pending.Flink; Entry != &Iso->Pending; Entry = Next) {
        Next = Entry->Flink;
        Irp = CONTAINING_RECORD(Entry, IRP, Tail.Overlay.ListEntry);
        if (IoSetCancelRoutine(Irp, NULL) != NULL) {
            RemoveEntryList(Entry);
            InsertTailList(&Cancelled, Entry);
        }
    }

    KeReleaseSpinLock(&Iso->Lock, Irql);
    UsbFunctionXhciIsoClose(Iso->Child->Device, Iso->Pipe->EndpointAddress & 0x0F,
                            (BOOLEAN)((Iso->Pipe->EndpointAddress & 0x80) != 0), FALSE);

    while (Iso->XCount != 0) {
        Request = &Iso->XActive[Iso->XHead];
        BusXisoComplete(Iso, Request,
                        (BOOLEAN)(Iso->XResults[(Request->FirstTrb + Request->Packets - 1) % (Iso->XTrbs - 1)] == 0));

        Iso->XHead = (Iso->XHead + 1) % BUS_XISO_REQUESTS;
        Iso->XCount -= 1;
    }

    Iso->XOutstanding = 0;
    Iso->XHead = 0;
    Iso->XNextSlot = 0;
    ExReleaseFastMutex(&BusXisoLock);
    while (!IsListEmpty(&Cancelled)) {
        Entry = RemoveHeadList(&Cancelled);
        Irp = CONTAINING_RECORD(Entry, IRP, Tail.Overlay.ListEntry);
        BusCompleteIso(Irp, IoGetCurrentIrpStackLocation(Irp)->Parameters.Others.Argument1, TRUE);
    }
}

static VOID
BusXisoOpen (
    IN PBUS_CHILD Child,
    IN PBUS_PIPE Pipe
    )

/*++

Routine Description:

    An isochronous endpoint on the xHCI opened: a ring and the buffers of
    its packets, in one block of 64 KB the controller reaches, a result for
    each TRB, and the endpoint in the slot of its device. In the thread of
    the child, which looks after the pipe from now on.

--*/

{
    PBUS_ISO Iso = NULL;
    ULONG Index;
    ULONG Skip;
    KIRQL Irql;

    ExAcquireFastMutex(&BusLock);
    for (Index = 0; Index < BUS_ISO_PIPES; Index += 1) {
        if (!BusIso[Index].Used && BusIso[Index].Child == NULL) {
            Iso = &BusIso[Index];
            Iso->Child = Child;
            break;
        }
    }

    ExReleaseFastMutex(&BusLock);
    if (Iso == NULL) {
        return;
    }

    Iso->XTrbs = BUS_XISO_TRBS;
    Iso->XSlots = BUS_XISO_SLOTS;
    Iso->XData = BUS_XISO_DATA;
    Iso->XSlotSize = (Pipe->MaximumPacket + 3) & ~3;
    Iso->XAllocation = BUS_XISO_ALLOCATION;
    if (Pipe->MaximumPacket > 1024) {
        Iso->XTrbs = BUS_XISO_LARGE_TRBS;
        Iso->XSlots = BUS_XISO_LARGE_SLOTS;
        Iso->XData = BUS_XISO_LARGE_DATA;
        Iso->XSlotSize = BUS_XISO_LARGE_SLOT;
        Iso->XAllocation = BUS_XISO_LARGE_DATA + BUS_XISO_LARGE_SLOTS * BUS_XISO_LARGE_SLOT + 0x10000;
    }

    Iso->XBase = HalAllocateCommonBuffer(BusAdapter, Iso->XAllocation, &Iso->XBaseLogical, FALSE);
    Iso->XResults = ExAllocatePoolWithTag(NonPagedPool, Iso->XTrbs * sizeof(ULONG), 'BbsU');
    if (Iso->XBase != NULL && Iso->XResults != NULL) {
        Skip = (0x10000 - (Iso->XBaseLogical.LowPart & 0xFFFF)) & 0xFFFF;
        Iso->XMemory = Iso->XBase + Skip;
        Iso->XAddress = Iso->XBaseLogical.LowPart + Skip;
        RtlZeroMemory(Iso->XMemory, Iso->XData);
        KeInitializeSpinLock(&Iso->Lock);
        InitializeListHead(&Iso->Pending);
        Iso->XHead = 0;
        Iso->XCount = 0;
        Iso->XOutstanding = 0;
        Iso->XNextSlot = 0;

        //
        // The time from one packet to the next, in microframes: a frame at full speed.
        //

        Iso->Period = 8;
        if (Child->Speed == SPEED_HIGH && Pipe->Interval >= 1 && Pipe->Interval <= 16) {
            Iso->Period = 1 << (Pipe->Interval - 1);
        }

        if (Iso->XSlotSize != 0 && Iso->XSlotSize <= BUS_XISO_SLOT_MAXIMUM &&
            UsbFunctionXhciIsoOpen(Child->Device, Pipe->EndpointAddress & 0x0F, (BOOLEAN)((Pipe->EndpointAddress & 0x80) != 0),
                                   Pipe->MaximumPacket, Pipe->Interval, Iso->XMemory, Iso->XAddress, Iso->XTrbs,
                                   Iso->XResults)) {

            Iso->Pipe = Pipe;
            Iso->Xhci = TRUE;
            Iso->Closing = FALSE;
            Pipe->Opened = TRUE;
            Pipe->Xhci = TRUE;
            KeAcquireSpinLock(&Iso->Lock, &Irql);
            Iso->Used = TRUE;
            Pipe->Iso = Iso;
            KeReleaseSpinLock(&Iso->Lock, Irql);

            //
            // The thread is on time for its looks from here on.
            //

            KeSetPriorityThread(KeGetCurrentThread(), LOW_REALTIME_PRIORITY);
            return;
        }
    }

    if (Iso->XBase != NULL) {
        HalFreeCommonBuffer(BusAdapter, Iso->XAllocation, Iso->XBaseLogical, Iso->XBase, FALSE);
        Iso->XBase = NULL;
    }

    if (Iso->XResults != NULL) {
        ExFreePool(Iso->XResults);
        Iso->XResults = NULL;
    }

    Iso->Child = NULL;
}

static VOID
BusXisoClose (
    IN PBUS_PIPE Pipe
    )
{
    PBUS_ISO Iso = Pipe->Iso;
    KIRQL Irql;

    BusXisoStop(Iso);
    ExAcquireFastMutex(&BusXisoLock);
    UsbFunctionXhciIsoClose(Iso->Child->Device, Pipe->EndpointAddress & 0x0F, (BOOLEAN)((Pipe->EndpointAddress & 0x80) != 0),
                            TRUE);

    KeAcquireSpinLock(&Iso->Lock, &Irql);
    Pipe->Iso = NULL;
    Pipe->Opened = FALSE;
    Pipe->Xhci = FALSE;
    Iso->Pipe = NULL;
    Iso->Used = FALSE;
    Iso->Xhci = FALSE;
    KeReleaseSpinLock(&Iso->Lock, Irql);
    ExReleaseFastMutex(&BusXisoLock);
    HalFreeCommonBuffer(BusAdapter, Iso->XAllocation, Iso->XBaseLogical, Iso->XBase, FALSE);
    ExFreePool(Iso->XResults);
    Iso->XBase = NULL;
    Iso->XResults = NULL;
    Iso->Child = NULL;
}

static BOOLEAN
BusIsoHalt (
    IN PVOID Context
    )
{
    PBUS_ISO Iso = Context;

    Iso->Running = FALSE;
    return TRUE;
}

static BOOLEAN
BusIsoLook (
    IN PVOID Context
    )
{
    PBUS_ISO Iso = Context;

    if (Iso->Busy && UsbFunctionPipeHalted(&Iso->Pipe->Pipe)) {
        BusIsoPacketDone(Iso);
    }

    return Iso->Busy;
}

static BOOLEAN
BusIsoRun (
    IN PVOID Context
    )
{
    PBUS_ISO Iso = Context;

    Iso->Head = 0;
    Iso->Limit = 0;
    Iso->Busy = FALSE;
    Iso->Stage = BUS_STAGE_NONE;
    Iso->Running = TRUE;
    return TRUE;
}

static VOID
BusStopIso (
    IN PBUS_ISO Iso
    )

/*++

Routine Description:

    A pipe stopped: the interrupt starts no more packets on it, the one on
    its channel is waited for, and every request it has is completed, those
    whose packets did not all go as cancelled. At the passive level; the
    pipe is left closing, for the caller to close or to run again.

--*/

{
    BUS_ISO_REQUEST Request;
    LIST_ENTRY Cancelled;
    PLIST_ENTRY Entry;
    PLIST_ENTRY Next;
    ULONG Looks;
    KIRQL Irql;
    PIRP Irp;

    KeSynchronizeExecution(BusInterrupt, BusIsoHalt, Iso);
    for (Looks = 0; Looks < 100 && KeSynchronizeExecution(BusInterrupt, BusIsoLook, Iso); Looks += 1) {
        KeStallExecutionProcessor(100);
    }

    InitializeListHead(&Cancelled);
    KeAcquireSpinLock(&Iso->Lock, &Irql);
    Iso->Closing = TRUE;
    for (Entry = Iso->Pending.Flink; Entry != &Iso->Pending; Entry = Next) {
        Next = Entry->Flink;
        Irp = CONTAINING_RECORD(Entry, IRP, Tail.Overlay.ListEntry);
        if (IoSetCancelRoutine(Irp, NULL) != NULL) {
            RemoveEntryList(Entry);
            InsertTailList(&Cancelled, Entry);
        }
    }

    KeReleaseSpinLock(&Iso->Lock, Irql);

    //
    // The ring is this routine's now: the interrupt is off the pipe, the deferred routine sees it
    // closing.
    //

    while (Iso->Reap != Iso->Tail) {
        Request = Iso->Ring[Iso->Reap % BUS_ISO_RING];
        BusCompleteIso(Request.Irp, Request.Urb, (BOOLEAN)(Iso->Reap - Iso->Head < 0x80000000));
        Iso->Reap += 1;
    }

    while (!IsListEmpty(&Cancelled)) {
        Entry = RemoveHeadList(&Cancelled);
        Irp = CONTAINING_RECORD(Entry, IRP, Tail.Overlay.ListEntry);
        BusCompleteIso(Irp, IoGetCurrentIrpStackLocation(Irp)->Parameters.Others.Argument1, TRUE);
    }
}

static VOID
BusFlushIso (
    IN PBUS_PIPE Pipe
    )

/*++

Routine Description:

    The requests of an isochronous pipe aborted; the pipe stays open for the
    next ones.

--*/

{
    PBUS_ISO Iso = Pipe->Iso;
    KIRQL Irql;

    if (Iso == NULL) {
        return;
    }

    if (Iso->Xhci) {
        BusXisoStop(Iso);
        KeAcquireSpinLock(&Iso->Lock, &Irql);
        Iso->Closing = FALSE;
        KeReleaseSpinLock(&Iso->Lock, Irql);
        return;
    }

    BusStopIso(Iso);
    KeAcquireSpinLock(&Iso->Lock, &Irql);
    Iso->Tail = 0;
    Iso->Reap = 0;
    KeSynchronizeExecution(BusInterrupt, BusIsoRun, Iso);
    Iso->Closing = FALSE;
    KeReleaseSpinLock(&Iso->Lock, Irql);
    KeInsertQueueDpc(&Iso->Dpc, NULL, NULL);
}

static VOID
BusCloseIso (
    IN PBUS_CHILD Child,
    IN PBUS_PIPE Pipe
    )
{
    PBUS_ISO Iso = Pipe->Iso;
    KIRQL Irql;

    UNREFERENCED_PARAMETER(Child);

    if (Iso == NULL) {
        return;
    }

    if (Iso->Xhci) {
        BusXisoClose(Pipe);
        return;
    }

    BusStopIso(Iso);
    UsbFunctionCloseIsoPipe(&Pipe->Pipe);
    KeRemoveQueueDpc(&Iso->Dpc);
    KeAcquireSpinLock(&Iso->Lock, &Irql);
    Pipe->Iso = NULL;
    Pipe->Opened = FALSE;
    Iso->Pipe = NULL;
    Iso->Used = FALSE;
    KeReleaseSpinLock(&Iso->Lock, Irql);
    if (Iso->Buffer != NULL) {
        HalFreeCommonBuffer(BusAdapter, BUS_ISO_BUFFER, Iso->BufferLogical, Iso->Buffer, FALSE);
        Iso->Buffer = NULL;
    }

    Iso->Child = NULL;
}

static BOOLEAN
BusConnectInterrupt (
    VOID
    )

/*++

Routine Description:

    The interrupt of the host connected, for the isochronous pipes: the line
    of the hardware description, level sensitive and shared, as bcmeth.sys
    has it. At the first look over the functions (UsbBusScan), in the one
    thread of bcmusb.c and at the passive level; until a pipe is open the
    host has nothing to interrupt this driver with.

--*/

{
    INTERFACE_TYPE Interface;
    KAFFINITY Affinity;
    ULONG BusNumber;
    ULONG Vector;
    ULONG Level;
    KIRQL Irql;

    if (BusInterrupt != NULL) {
        return TRUE;
    }

    if (!UsbFunctionHostInterrupt(&Interface, &BusNumber, &Level, &Vector)) {
        return FALSE;
    }

    BusFrameShift = UsbFunctionRootIsHighSpeed() ? 3 : 0;
    Vector = HalGetInterruptVector(Interface, BusNumber, Level, Vector, &Irql, &Affinity);
    return (BOOLEAN)NT_SUCCESS(IoConnectInterrupt(&BusInterrupt, BusIsr, NULL, NULL, Vector, Irql, Irql, LevelSensitive, TRUE,
                                                  Affinity, FALSE));
}

static VOID
BusOpenIso (
    IN PBUS_CHILD Child,
    IN PBUS_PIPE Pipe
    )

/*++

Routine Description:

    An isochronous endpoint of an interface taken into use gets a channel of
    the core, a buffer the core reaches, and a place among the pipes the
    interrupt serves. In the thread of the child. Without them its requests
    are refused (BusQueueIso).

--*/

{
    PBUS_ISO Iso = NULL;
    ULONG Index;
    KIRQL Irql;

    if (Pipe->Iso != NULL || Child->Gone) {
        return;
    }

    if (UsbFunctionIsXhci()) {
        BusXisoOpen(Child, Pipe);
        return;
    }

    ExAcquireFastMutex(&BusLock);
    if (BusInterrupt != NULL) {
        for (Index = 0; Index < BUS_ISO_PIPES; Index += 1) {
            if (!BusIso[Index].Used && BusIso[Index].Child == NULL) {
                Iso = &BusIso[Index];
                Iso->Child = Child;
                break;
            }
        }
    }

    ExReleaseFastMutex(&BusLock);
    if (Iso == NULL) {
        return;
    }

    Iso->Buffer = HalAllocateCommonBuffer(BusAdapter, BUS_ISO_BUFFER, &Iso->BufferLogical, FALSE);
    if (Iso->Buffer == NULL ||
        !UsbFunctionOpenIsoPipe(Child->Device, Pipe->EndpointAddress & 0x0F, (BOOLEAN)((Pipe->EndpointAddress & 0x80) != 0),
                                Pipe->MaximumPacket, &Pipe->Pipe, &Iso->Split)) {

        if (Iso->Buffer != NULL) {
            HalFreeCommonBuffer(BusAdapter, BUS_ISO_BUFFER, Iso->BufferLogical, Iso->Buffer, FALSE);
            Iso->Buffer = NULL;
        }

        Iso->Child = NULL;
        return;
    }

    //
    // A packet a frame at full speed; at high speed every so many microframes as the endpoint says.
    //

    Iso->Period = 1;
    if (Child->Speed == SPEED_HIGH && Pipe->Interval >= 1 && Pipe->Interval <= 16) {
        Iso->Period = 1 << (Pipe->Interval - 1);
    }

    KeInitializeSpinLock(&Iso->Lock);
    InitializeListHead(&Iso->Pending);
    KeInitializeDpc(&Iso->Dpc, BusIsoDpc, Iso);
    Iso->PacketFrame = 0;
    Iso->Pipe = Pipe;
    Iso->Closing = FALSE;
    Iso->Tail = 0;
    Iso->Reap = 0;
    Iso->LastFrame = 0;
    Pipe->Opened = TRUE;
    KeAcquireSpinLock(&Iso->Lock, &Irql);
    Iso->Used = TRUE;
    Pipe->Iso = Iso;
    KeSynchronizeExecution(BusInterrupt, BusIsoRun, Iso);
    KeReleaseSpinLock(&Iso->Lock, Irql);
}

//
// The bus interface of a USB device (usbbusif.h of XP, which the build of this driver does not
// have): XP's audio driver does not start without it, and asks it for the frame of the bus.
//

DEFINE_GUID(UsbBusInterfaceUsbdiGuid, 0xb1a96a13, 0x3de0, 0x4574, 0x9b, 0x01, 0xc0, 0x8f, 0xea, 0xb3, 0x18, 0xd6);

typedef struct _BUS_USBDI_VERSION {
    ULONG USBDI_Version;
    ULONG Supported_USB_Version;
} BUS_USBDI_VERSION, *PBUS_USBDI_VERSION;

typedef struct _BUS_USBDI_INTERFACE {
    USHORT Size;
    USHORT Version;
    PVOID BusContext;
    VOID (*InterfaceReference) (PVOID);
    VOID (*InterfaceDereference) (PVOID);
    VOID (*GetUSBDIVersion) (PVOID, PBUS_USBDI_VERSION, PULONG);
    NTSTATUS (*QueryBusTime) (PVOID, PULONG);
    NTSTATUS (*SubmitIsoOutUrb) (PVOID, PURB);
    NTSTATUS (*QueryBusInformation) (PVOID, ULONG, PVOID, PULONG, PULONG);
    BOOLEAN (*IsDeviceHighSpeed) (PVOID);                               // version 1
} BUS_USBDI_INTERFACE, *PBUS_USBDI_INTERFACE;

#define BUS_USBDI_SIZE_V0   FIELD_OFFSET(BUS_USBDI_INTERFACE, IsDeviceHighSpeed)

static VOID
BusUsbdiReference (
    IN PVOID Context
    )
{
    UNREFERENCED_PARAMETER(Context);
}

static VOID
BusUsbdiVersion (
    IN PVOID Context,
    OUT PBUS_USBDI_VERSION Version,
    OUT PULONG Capabilities
    )
{
    UNREFERENCED_PARAMETER(Context);

    if (Version != NULL) {
        Version->USBDI_Version = 0x00000500;
        Version->Supported_USB_Version = 0x0200;
    }

    if (Capabilities != NULL) {
        *Capabilities = 0;
    }
}

static NTSTATUS
BusUsbdiBusTime (
    IN PVOID Context,
    OUT PULONG CurrentFrame
    )
{
    UNREFERENCED_PARAMETER(Context);

    if (CurrentFrame == NULL) {
        return STATUS_INVALID_PARAMETER;
    }

    *CurrentFrame = BusCurrentFrame();
    return STATUS_SUCCESS;
}

static NTSTATUS
BusUsbdiSubmitIsoOut (
    IN PVOID Context,
    IN PURB Urb
    )
{
    UNREFERENCED_PARAMETER(Context);
    UNREFERENCED_PARAMETER(Urb);
    return STATUS_NOT_SUPPORTED;
}

static NTSTATUS
BusUsbdiBusInformation (
    IN PVOID Context,
    IN ULONG Level,
    IN OUT PVOID Buffer,
    IN OUT PULONG Length,
    OUT PULONG Actual
    )
{
    UNREFERENCED_PARAMETER(Context);
    UNREFERENCED_PARAMETER(Level);
    UNREFERENCED_PARAMETER(Buffer);
    UNREFERENCED_PARAMETER(Length);
    UNREFERENCED_PARAMETER(Actual);
    return STATUS_NOT_SUPPORTED;
}

static BOOLEAN
BusUsbdiHighSpeed (
    IN PVOID Context
    )
{
    PBUS_CHILD Child = Context;

    return (BOOLEAN)(Child->Speed == SPEED_HIGH);
}

static NTSTATUS
BusQueryInterface (
    IN PBUS_CHILD Child,
    IN PIO_STACK_LOCATION Stack,
    IN NTSTATUS Status
    )
{
    PBUS_USBDI_INTERFACE Interface = (PBUS_USBDI_INTERFACE)Stack->Parameters.QueryInterface.Interface;
    USHORT Size = Stack->Parameters.QueryInterface.Size;

    if (Stack->Parameters.QueryInterface.InterfaceType == NULL || Interface == NULL || Size < BUS_USBDI_SIZE_V0 ||
        RtlCompareMemory(Stack->Parameters.QueryInterface.InterfaceType, &UsbBusInterfaceUsbdiGuid, sizeof(GUID)) !=
        sizeof(GUID)) {

        return Status;
    }

    Interface->Size = (USHORT)BUS_USBDI_SIZE_V0;
    Interface->Version = 0;
    Interface->BusContext = Child;
    Interface->InterfaceReference = BusUsbdiReference;
    Interface->InterfaceDereference = BusUsbdiReference;
    Interface->GetUSBDIVersion = BusUsbdiVersion;
    Interface->QueryBusTime = BusUsbdiBusTime;
    Interface->SubmitIsoOutUrb = BusUsbdiSubmitIsoOut;
    Interface->QueryBusInformation = BusUsbdiBusInformation;
    if (Stack->Parameters.QueryInterface.Version >= 1 && Size >= sizeof(BUS_USBDI_INTERFACE)) {
        Interface->Size = sizeof(BUS_USBDI_INTERFACE);
        Interface->Version = 1;
        Interface->IsDeviceHighSpeed = BusUsbdiHighSpeed;
    }

    return STATUS_SUCCESS;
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

    case IRP_MN_QUERY_INTERFACE:
        Status = BusQueryInterface(Child, Stack, Status);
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

            if (Urb->UrbHeader.Function == URB_FUNCTION_ISOCH_TRANSFER) {
                return BusQueueIso(Child, Irp);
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

    if (!BusInterruptTried) {
        BusInterruptTried = TRUE;
        BusConnectInterrupt();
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
