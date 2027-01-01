/*++

Module Name:

    rvkdcom.c

Abstract:

    The serial port of the kernel debugger on RISC-V: the com port package of
    kdcom (ixkdcom.c's) on a 16550 whose registers are memory.

    The port is the one the firmware's tables name, which the HAL hands kdcom
    as its debug port table and maps. The registers of a 16550 in a RISC-V
    machine are bytes one after the other (QEMU's virt machine) or are four
    bytes apart and accessed as words (the DesignWare UART of most boards):
    the access size in the table says which. (Not the width of a register beside
    it: QEMU gives that as 32 bits for bytes.)

    The rate of the line depends on a clock that no table names. The firmware
    set it, and it is left as it is.

Environment:

    Kernel mode, at the highest IRQL while the debugger owns the port.

--*/

#include <nthal.h>
#include <hal.h>
#include "kdcomp.h"
#include "kdcom.h"

//
// The registers of a 16550, by number.
//

#define UART_DATA           0               // receive buffer, transmit holding
#define UART_IER            1               // interrupt enable
#define UART_FCR            2               // FIFO control
#define UART_MCR            4               // modem control
#define UART_LSR            5               // line status

//
// The access size of an address in the tables of ACPI, which the structure of
// this age names a reserved byte.
//

#define ACPI_ACCESS_WORD32  3

#define FCR_ENABLE          0x01
#define MCR_DTR_RTS         0x03
#define LSR_DATA            0x01            // a byte was received
#define LSR_ERROR           0x1E            // overrun, parity, framing, break
#define LSR_EMPTY           0x20            // the transmit register has room

//
// The time a byte is waited for, and room for one to send.
//

#define TIMEOUT_COUNT       (1024 * 200)

BOOLEAN KdCompDbgPortsPresent = TRUE;

extern PDEBUG_PORT_TABLE HalpDebugPortTable;

static
ULONG
CpReadRegister (
    IN PCPPORT Port,
    IN ULONG Register
    )
{
    if ((HalpDebugPortTable != NULL) &&
        (HalpDebugPortTable->BaseAddress.Reserved == ACPI_ACCESS_WORD32)) {

        return *(volatile ULONG *)(Port->Address + Register * sizeof(ULONG)) & 0xFF;
    }

    return *(volatile UCHAR *)(Port->Address + Register);
}

static
VOID
CpWriteRegister (
    IN PCPPORT Port,
    IN ULONG Register,
    IN UCHAR Value
    )
{
    if ((HalpDebugPortTable != NULL) &&
        (HalpDebugPortTable->BaseAddress.Reserved == ACPI_ACCESS_WORD32)) {

        *(volatile ULONG *)(Port->Address + Register * sizeof(ULONG)) = Value;

    } else {
        *(volatile UCHAR *)(Port->Address + Register) = Value;
    }
}

VOID
CpInitialize (
    PCPPORT Port,
    PUCHAR  Address,
    ULONG  Rate
    )

/*++

Routine Description:

    Fill in the com port object and turn the UART on: FIFOs, no interrupts.

Arguments:

    Port - address of port object

    Address - the address of the UART

    Rate - baud rate

--*/

{
    Port->Address = Address;
    Port->Baud = 0;
    if (Address == NULL) {
        return;
    }

    CpWriteRegister(Port, UART_IER, 0);
    CpWriteRegister(Port, UART_FCR, FCR_ENABLE);
    CpWriteRegister(Port, UART_MCR, MCR_DTR_RTS);
    CpSetBaud(Port, Rate);
}

VOID
CpSetBaud (
    PCPPORT  Port,
    ULONG   Rate
    )

/*++

Routine Description:

    Record the baud rate in the port object. The line keeps the firmware's.

--*/

{
    Port->Baud = (Rate == 0) ? BD_19200 : Rate;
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

    Write a byte to the UART when it has room.

--*/

{
    ULONG Count = TIMEOUT_COUNT;

    if (Port->Address == NULL) {
        return;
    }

    while (((CpReadRegister(Port, UART_LSR) & LSR_EMPTY) == 0) && (--Count != 0)) {
        NOTHING;
    }

    CpWriteRegister(Port, UART_DATA, Byte);
}

USHORT
CpGetByte (
    PCPPORT  Port,
    PUCHAR  Byte,
    BOOLEAN WaitForByte
    )

/*++

Routine Description:

    Read a byte from the UART: wait for one, or take one that is there.

Return Value:

    CP_GET_SUCCESS if a byte was read, CP_GET_ERROR if it was received with
    an error (framing, parity, break, overrun), CP_GET_NODATA otherwise.

--*/

{
    ULONG Count;
    ULONG Status;
    UCHAR Data;

    if (Port->Address == NULL) {
        return CP_GET_NODATA;
    }

    Count = WaitForByte ? TIMEOUT_COUNT : 1;
    while (Count-- != 0) {
        Status = CpReadRegister(Port, UART_LSR);
        if ((Status & LSR_DATA) != 0) {
            Data = (UCHAR)CpReadRegister(Port, UART_DATA);
            if ((Status & LSR_ERROR) != 0) {
                return CP_GET_ERROR;
            }

            *Byte = Data;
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

    This routine determines whether a port is one the HAL mapped: there are
    no others, the numbers of the ports of a PC mean nothing here.

--*/

{
    return (BOOLEAN)((ULONG_PTR)Address >= HAL_VA_START);
}

//
// The register access of kdcom (xxkdsup.c): memory in both cases.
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
