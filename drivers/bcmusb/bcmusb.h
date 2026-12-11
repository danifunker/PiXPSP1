/*++

Module Name:

    bcmusb.h

Abstract:

    The interface of the USB host port driver (bcmusb.sys) to the drivers of
    the USB functions it leaves unconfigured, such as the Ethernet controller
    on the board: the functions, control transfers to them, which the port
    driver serializes with its own, and pipes, the bulk endpoints of a
    function on channels of their own that interrupt the function driver.

    The function, control and open and close routines are called at
    PASSIVE_LEVEL; the pipe routines at any level, a pipe by one caller at a
    time.

--*/

#ifndef _BCMUSB_
#define _BCMUSB_

#include "usbhost.h"

//
// A function: its device (the index the other routines take), its vendor
// and product, the class of its device descriptor and its speed.
//

typedef struct _USB_FUNCTION {
    ULONG Device;
    USHORT Vendor;
    USHORT Product;
    UCHAR Class;
    UCHAR Speed;
} USB_FUNCTION, *PUSB_FUNCTION;

BOOLEAN
UsbGetFunction(
    IN ULONG Index,
    OUT PUSB_FUNCTION Function
    );

LONG
UsbFunctionControl(
    IN ULONG Device,
    IN ULONG RequestType,
    IN ULONG Request,
    IN ULONG Value,
    IN ULONG Interface,
    IN OUT PVOID Data,
    IN ULONG Length
    );

LONG
UsbFunctionInterrupt(
    IN ULONG Device,
    IN ULONG Endpoint,
    IN ULONG Maximum,
    IN ULONG Interval,
    IN OUT PUCHAR Toggle,
    OUT PUCHAR Buffer,
    IN ULONG Length
    );

BOOLEAN
UsbFunctionOpenPipe(
    IN ULONG Device,
    IN ULONG Endpoint,
    IN BOOLEAN In,
    IN ULONG Maximum,
    OUT PUSB_PIPE Pipe
    );

VOID
UsbFunctionClosePipe(
    IN PUSB_PIPE Pipe
    );

VOID
UsbFunctionStartPipe(
    IN PUSB_PIPE Pipe,
    IN ULONG Address,
    IN ULONG Length
    );

VOID
UsbFunctionPipeInterrupt(
    IN PUSB_PIPE Pipe,
    IN BOOLEAN Enable
    );

VOID
UsbFunctionPipeMask(
    IN PUSB_PIPE Pipe
    );

BOOLEAN
UsbFunctionPipeHalted(
    IN PUSB_PIPE Pipe
    );

LONG
UsbFunctionPipeResult(
    IN PUSB_PIPE Pipe
    );

BOOLEAN
UsbFunctionOpenIsoPipe(
    IN ULONG Device,
    IN ULONG Endpoint,
    IN BOOLEAN In,
    IN ULONG Maximum,
    OUT PUSB_PIPE Pipe,
    OUT PULONG Split
    );

VOID
UsbFunctionCloseIsoPipe(
    IN PUSB_PIPE Pipe
    );

VOID
UsbFunctionStartIsoPipe(
    IN PUSB_PIPE Pipe,
    IN ULONG Address,
    IN ULONG Length,
    IN BOOLEAN OddFrame
    );

LONG
UsbFunctionIsoPipeResult(
    IN PUSB_PIPE Pipe
    );

VOID
UsbFunctionStartIsoSplit(
    IN PUSB_PIPE Pipe,
    IN ULONG Split,
    IN ULONG Address,
    IN ULONG Length,
    IN BOOLEAN OddFrame,
    IN ULONG Position,
    IN BOOLEAN Complete
    );

LONG
UsbFunctionIsoSplitResult(
    IN PUSB_PIPE Pipe,
    OUT PBOOLEAN More
    );

ULONG
UsbFunctionFrameNumber(
    VOID
    );

BOOLEAN
UsbFunctionFrameInterrupt(
    VOID
    );

BOOLEAN
UsbFunctionRootIsHighSpeed(
    VOID
    );

BOOLEAN
UsbFunctionIsXhci(
    VOID
    );

BOOLEAN
UsbFunctionXhciIsoOpen(
    IN ULONG Device,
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
UsbFunctionXhciIsoClose(
    IN ULONG Device,
    IN ULONG Endpoint,
    IN BOOLEAN In,
    IN BOOLEAN Remove
    );

LONG
UsbFunctionXhciIsoQueue(
    IN ULONG Device,
    IN ULONG Endpoint,
    IN BOOLEAN In,
    IN ULONG Address,
    IN ULONG Length,
    IN BOOLEAN Notify
    );

VOID
UsbFunctionXhciIsoPoll(
    VOID
    );

BOOLEAN
UsbFunctionXhciOpen(
    IN ULONG Device,
    IN ULONG Endpoint,
    IN BOOLEAN In,
    IN ULONG Maximum
    );

BOOLEAN
UsbFunctionXhciStart(
    IN ULONG Device,
    IN ULONG Endpoint,
    IN BOOLEAN In,
    IN ULONG Address,
    IN ULONG Length
    );

LONG
UsbFunctionXhciResult(
    IN ULONG Device,
    IN ULONG Endpoint,
    IN BOOLEAN In,
    IN ULONG Length,
    IN BOOLEAN GiveUp
    );

#endif // _BCMUSB_
