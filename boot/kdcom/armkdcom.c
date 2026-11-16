/*++

Module Name:

    armkdcom.c

Abstract:

    The serial port of the kernel debugger on ARM: the com port package of
    kdcom (ixkdcom.c's, the 16550 of a PC) on the PL011 UART0 of the BCM283x
    and BCM2711, in the HAL's fixed device window (kdcom.h: COM1_PORT). The
    UART is clocked at 48 MHz (config.txt: init_uart_clock), as PINT's HAL
    drives it. A PL011 has no modem control the debugger uses, so the port
    is always present to the protocol (no carrier detect).

    The port address kdcom gives may be the UART's physical address (the
    ACPI debug port table, the configuration tree); it is taken through the
    device window, which maps the peripherals at their offset.

Environment:

    Kernel mode, at the highest IRQL while the debugger owns the port.

--*/

#include <nthal.h>
#include <hal.h>
#include "kdcomp.h"
#include "kdcom.h"

//
// The registers of the PL011.
//

#define UART_DR             0x00            // data
#define UART_RSR            0x04            // receive status, error clear
#define UART_FR             0x18            // flags
#define UART_IBRD           0x24            // integer baud divisor
#define UART_FBRD           0x28            // fractional baud divisor
#define UART_LCRH           0x2C            // line control
#define UART_CR             0x30            // control
#define UART_IMSC           0x38            // interrupt mask
#define UART_ICR            0x44            // interrupt clear

#define FR_BUSY             0x08
#define FR_RXFE             0x10
#define FR_TXFF             0x20
#define DR_ERROR            0xF00
#define LCRH_FEN            0x10
#define LCRH_WLEN8          0x60
#define CR_UARTEN           0x001
#define CR_TXE              0x100
#define CR_RXE              0x200

#define UART_CLOCK          48000000

//
// The size of the peripheral window: the 16 MB of the BCM283x peripherals.
//

#define PERIPHERAL_WINDOW_SIZE 0x1000000

//
// The number of polls of the receive FIFO before a byte that is waited for
// times out (about a second), and of a full transmit FIFO.
//

#define TIMEOUT_COUNT       (1024 * 200)

BOOLEAN KdCompDbgPortsPresent = TRUE;

#define REG(Port, Offset) (*(volatile ULONG *)((Port)->Address + (Offset)))

static PUCHAR
CpWindowAddress (
    PUCHAR Address
    )

/*++

Routine Description:

    This function returns the address of a UART register block in the device
    window: an address in it already, or a physical address of the
    peripherals at its offset there.

--*/

{
    ULONG_PTR Value = (ULONG_PTR)Address;

    if ((Value >= PERIPHERAL_VIRTUAL) &&
        (Value < PERIPHERAL_VIRTUAL + PERIPHERAL_WINDOW_SIZE)) {
        return Address;
    }

    return (PUCHAR)(PERIPHERAL_VIRTUAL + (Value & (PERIPHERAL_WINDOW_SIZE - 1)));
}

VOID
CpInitialize (
    PCPPORT Port,
    PUCHAR  Address,
    ULONG  Rate
    )

/*++

Routine Description:

    Fill in the com port object, set the initial baud rate, and turn the
    UART on: 8 data bits, no parity, one stop bit, FIFOs, no interrupts.

Arguments:

    Port - address of port object

    Address - the address of the UART

    Rate - baud rate

--*/

{
    Port->Address = CpWindowAddress(Address);
    Port->Baud = 0;
    REG(Port, UART_IMSC) = 0;
    REG(Port, UART_ICR) = 0x7FF;
    CpSetBaud(Port, Rate);
}

VOID
CpSetBaud (
    PCPPORT  Port,
    ULONG   Rate
    )

/*++

Routine Description:

    Set the baud rate of the UART and record it in the port object: the UART
    is disabled while its divisors and line control change.

Arguments:

    Port - address of port object

    Rate - baud rate

--*/

{
    ULONG Divisor;

    if (Rate == 0) {
        Rate = BD_19200;
    }

    //
    // The divisor in 64ths: UART_CLOCK / (16 * Rate), rounded.
    //

    Divisor = (UART_CLOCK * 4 + Rate / 2) / Rate;

    while ((REG(Port, UART_FR) & FR_BUSY) != 0) {
        NOTHING;
    }

    REG(Port, UART_CR) = 0;
    REG(Port, UART_IBRD) = Divisor >> 6;
    REG(Port, UART_FBRD) = Divisor & 0x3F;
    REG(Port, UART_LCRH) = LCRH_WLEN8 | LCRH_FEN;
    REG(Port, UART_CR) = CR_UARTEN | CR_TXE | CR_RXE;
    Port->Baud = Rate;
}

USHORT
CpQueryBaud (
    PCPPORT  Port
    )

/*++

Routine Description:

    Return the last value the baud rate was set to.

--*/

{
    return (USHORT)Port->Baud;
}

VOID
CpPutByte (
    PCPPORT  Port,
    UCHAR   Byte
    )

/*++

Routine Description:

    Write a byte to the UART when its transmit FIFO has room.

Arguments:

    Port - address of port object

    Byte - data to emit

--*/

{
    ULONG Count = TIMEOUT_COUNT;

    if ((Port->Flags & PORT_SAVED) != 0) {
        return;
    }

    while (((REG(Port, UART_FR) & FR_TXFF) != 0) && (--Count != 0)) {
        NOTHING;
    }

    REG(Port, UART_DR) = Byte;
}

USHORT
CpGetByte (
    PCPPORT  Port,
    PUCHAR  Byte,
    BOOLEAN WaitForByte
    )

/*++

Routine Description:

    Read a byte from the UART: wait for one (for about a second), or take
    one that is there.

Arguments:

    Port - address of port object

    Byte - receives the byte

    WaitForByte - whether to wait for a byte

Return Value:

    CP_GET_SUCCESS if a byte was read, CP_GET_ERROR if it was received with
    an error (framing, parity, break, overrun), CP_GET_NODATA otherwise.

--*/

{
    ULONG Count;
    ULONG Data;

    if ((Port->Address == NULL) || ((Port->Flags & PORT_SAVED) != 0)) {
        return CP_GET_NODATA;
    }

    Count = WaitForByte ? TIMEOUT_COUNT : 1;
    while (Count-- != 0) {
        if ((REG(Port, UART_FR) & FR_RXFE) == 0) {
            Data = REG(Port, UART_DR);
            if ((Data & DR_ERROR) != 0) {
                REG(Port, UART_RSR) = 0;
                return CP_GET_ERROR;
            }

            *Byte = (UCHAR)Data;
            return CP_GET_SUCCESS;
        }
    }

    return CP_GET_NODATA;
}

BOOLEAN
CpDoesPortExist(
    IN PUCHAR Address
    )

/*++

Routine Description:

    This routine determines whether a port is the UART kdcom drives: only
    UART0 (COM1_PORT); the other ports name the mini UART.

--*/

{
    return (BOOLEAN)(CpWindowAddress(Address) == (PUCHAR)COM1_PORT);
}

//
// The register access of kdcom (xxkdsup.c), port or memory mapped: both are
// memory references on ARM.
//

VOID
CpWritePortUchar(
    IN PUCHAR Address,
    IN UCHAR Value
    )
{
    *(volatile UCHAR *)Address = Value;
}

UCHAR
CpReadPortUchar(
    IN PUCHAR Address
    )
{
    return *(volatile UCHAR *)Address;
}

VOID
CpWriteRegisterUchar(
    IN PUCHAR Address,
    IN UCHAR Value
    )
{
    *(volatile UCHAR *)Address = Value;
}

UCHAR
CpReadRegisterUchar(
    IN PUCHAR Address
    )
{
    return *(volatile UCHAR *)Address;
}
