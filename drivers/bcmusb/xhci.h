/*++

Module Name:

    xhci.h

Abstract:

    The routines of the xHCI (xhci.c) the USB host (usbhost.c) runs its
    transfers and root ports with when its host is one.

--*/

#ifndef _XHCI_
#define _XHCI_

//
// The features, status and changes of a hub port, which those of a root
// port of an xHCI have the form of, with a status bit of its own for a
// super speed device.
//

#define PORT_ENABLE             1
#define PORT_RESET              4
#define PORT_POWER              8
#define C_PORT_CONNECTION       16
#define PORT_STATUS_CONNECTION  0x0001
#define PORT_STATUS_ENABLE      0x0002
#define PORT_STATUS_RESET       0x0010
#define PORT_STATUS_POWER       0x0100
#define PORT_STATUS_LOW_SPEED   0x0200
#define PORT_STATUS_HIGH_SPEED  0x0400
#define PORT_STATUS_SUPER_SPEED 0x8000
#define PORT_CHANGE_CONNECTION  0x0001
#define PORT_CHANGE_ENABLE      0x0002
#define PORT_CHANGE_OVER_CURRENT 0x0008
#define PORT_CHANGE_RESET       0x0010

BOOLEAN
XhciHalt(IN PUSB_HOST Host);

BOOLEAN
XhciInitialize(
    IN PUSB_HOST Host
    );

BOOLEAN
XhciPortStatus(
    IN PUSB_HOST Host,
    IN ULONG Port,
    OUT PULONG Status,
    OUT PULONG Change
    );

VOID
XhciPortFeature(
    IN PUSB_HOST Host,
    IN ULONG Port,
    IN BOOLEAN Set,
    IN ULONG Feature
    );

BOOLEAN
XhciAddressDevice(
    IN PUSB_HOST Host,
    IN ULONG Index
    );

BOOLEAN
XhciSetControlMaximum(
    IN PUSB_HOST Host,
    IN PUSB_DEVICE Device
    );

BOOLEAN
XhciConfigureEndpoint(
    IN PUSB_HOST Host,
    IN PUSB_DEVICE Device,
    IN ULONG Endpoint,
    IN ULONG Maximum,
    IN ULONG Interval
    );

BOOLEAN
XhciConfigureHub(
    IN PUSB_HOST Host,
    IN PUSB_DEVICE Hub,
    IN ULONG ThinkTime
    );

VOID
XhciRemoveDevice(
    IN PUSB_HOST Host,
    IN PUSB_DEVICE Device
    );

LONG
XhciControl(
    IN PUSB_HOST Host,
    IN PUSB_DEVICE Device,
    IN PUCHAR Setup,
    IN OUT PVOID Data,
    IN ULONG Length
    );

LONG
XhciInterrupt(
    IN PUSB_HOST Host,
    IN PUSB_DEVICE Device,
    IN ULONG Endpoint,
    OUT PUCHAR Buffer,
    IN ULONG Length
    );

BOOLEAN
XhciConfigureBulk(
    IN PUSB_HOST Host,
    IN PUSB_DEVICE Device,
    IN ULONG Endpoint,
    IN BOOLEAN In,
    IN ULONG Maximum
    );

BOOLEAN
XhciBulkStart(
    IN PUSB_HOST Host,
    IN PUSB_DEVICE Device,
    IN ULONG Endpoint,
    IN BOOLEAN In,
    IN ULONG Address,
    IN ULONG Length
    );

LONG
XhciBulkResult(
    IN PUSB_HOST Host,
    IN PUSB_DEVICE Device,
    IN ULONG Endpoint,
    IN BOOLEAN In,
    IN ULONG Length,
    IN BOOLEAN GiveUp
    );

//
// Isochronous endpoints (usbbus.c): the ring and the results are the
// caller's memory; packets are queued one transfer each, to go as soon as
// the endpoint's schedule has room, and their events are kept by the index
// of their place on the ring (XhciIsoResult; 0 while there is none).
//

#define XHCI_ISO_RESULT(Code, Residual) (((ULONG)(Code) << 24) | ((Residual) & 0xFFFFFF))
#define XHCI_ISO_CODE(Result)           ((UCHAR)((Result) >> 24))
#define XHCI_ISO_RESIDUAL(Result)       ((Result) & 0xFFFFFF)
#define XHCI_ISO_SUCCESS(Result)        (XHCI_ISO_CODE(Result) == 1 || XHCI_ISO_CODE(Result) == 13)

BOOLEAN
XhciIsoConfigure(
    IN PUSB_HOST Host,
    IN PUSB_DEVICE Device,
    IN ULONG Endpoint,
    IN BOOLEAN In,
    IN ULONG Maximum,
    IN ULONG Interval,
    IN PUCHAR RingMemory,
    IN ULONG RingAddress,
    IN ULONG Trbs,
    IN PULONG Results
    );

VOID
XhciIsoRemove(
    IN PUSB_HOST Host,
    IN PUSB_DEVICE Device,
    IN ULONG Endpoint,
    IN BOOLEAN In
    );

VOID
XhciIsoStop(
    IN PUSB_HOST Host,
    IN PUSB_DEVICE Device,
    IN ULONG Endpoint,
    IN BOOLEAN In
    );

LONG
XhciIsoQueue(
    IN PUSB_HOST Host,
    IN PUSB_DEVICE Device,
    IN ULONG Endpoint,
    IN BOOLEAN In,
    IN ULONG Address,
    IN ULONG Length,
    IN BOOLEAN Notify
    );

VOID
XhciIsoPoll(
    IN PUSB_HOST Host
    );

ULONG
XhciMicroframe(
    IN PUSB_HOST Host
    );

BOOLEAN
XhciHasEndpoint(
    IN PUSB_HOST Host,
    IN PUSB_DEVICE Device,
    IN ULONG Index
    );

#endif // _XHCI_
