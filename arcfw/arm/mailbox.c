/*++

Module Name:

    mailbox.c

Abstract:

    This module implements the VideoCore mailbox property interface of the
    BCM2835 (channel 8), through which the ARM asks the VideoCore for the
    frame buffer, peripheral power, clock rates, its memory, the board
    revision and serial number and its firmware revision. A message is a 16
    byte aligned tag buffer whose address the ARM sends through the uncached
    VideoCore alias of memory; the VideoCore answers in place.

--*/

#include "fwp.h"

#ifdef _ARM64_
#define MAILBOX_BASE            (FwBcm2712 ? FW_PI5_MAILBOX : (PERIPHERAL_BASE + 0xB880))
#else
#define MAILBOX_BASE            (PERIPHERAL_BASE + 0xB880)
#endif
#define MAILBOX_READ            (*(volatile ULONG *)(MAILBOX_BASE + 0x00))
#define MAILBOX_STATUS          (*(volatile ULONG *)(MAILBOX_BASE + 0x18))
#define MAILBOX_WRITE           (*(volatile ULONG *)(MAILBOX_BASE + 0x20))

#define MAILBOX_FULL            0x80000000
#define MAILBOX_EMPTY           0x40000000
#define MAILBOX_PROPERTY        8
#define MAILBOX_CHANNEL_MASK    0xF
#define MAILBOX_SUCCESS         0x80000000

#define BUS_UNCACHED_ALIAS      0xC0000000

#define TAG_GET_FIRMWARE_REVISION 0x00000001
#define TAG_GET_BOARD_REVISION  0x00010002
#define TAG_GET_BOARD_MAC       0x00010003
#define TAG_GET_BOARD_SERIAL    0x00010004
#define TAG_GET_ARM_MEMORY      0x00010005
#define TAG_SET_POWER_STATE     0x00028001
#define TAG_GET_DOMAIN_STATE    0x00030030
#define TAG_SET_DOMAIN_STATE    0x00038030

//
// The 3D core of the VideoCore IV (BCM2835 to BCM2837): its power domain as the
// firmware numbers it (RPI_POWER_DOMAIN_V3D of Linux), its registers 0xC00000 into
// the peripherals, and the identification it must read as: "V3D" and a 2.
//

#define POWER_DOMAIN_V3D        10
#define V3D_BASE                (PERIPHERAL_BASE + 0xC00000)
#define V3D_IDENT0              0x000
#define V3D_IDENT1              0x004
#define V3D_IDENT2              0x008

//
// The 3D core of the BCM2711 (VideoCore VI, V3D 4.2): the same place in the
// peripherals, but a "hub" with its own identification, and the first core
// 0x4000 after it. Its clock is the firmware's clock 5.
//

#define V3D_HUB_IDENT0          0x008
#define V3D_HUB_IDENT1          0x00C
#define V3D_CORE0               0x4000
#define V3D_CTL_IDENT0          0x000
#define TAG_SET_CLOCK_RATE      0x00038002
#define CLOCK_V3D               5
#define CLOCK_ARM               3
#define TAG_GET_CLOCK_RATE      0x00030002
#define TAG_GET_MAX_CLOCK_RATE  0x00030004
#define TAG_NOTIFY_XHCI_RESET   0x00030058
#define TAG_GET_DMA_CHANNELS    0x00060001

#define POWER_STATE_ON          1
#define POWER_STATE_WAIT        2

ULONG
MailboxPhysicalToBus (
    IN ULONG PhysicalAddress
    )
{
    return BUS_UNCACHED_ALIAS | PhysicalAddress;
}

ULONG
MailboxBusToPhysical (
    IN ULONG BusAddress
    )
{
    return BusAddress & ~BUS_UNCACHED_ALIAS;
}

ULONG
MailboxPropertyCall (
    IN OUT volatile ULONG *Buffer
    )

/*++

Routine Description:

    This routine sends a property message to the VideoCore and waits for its
    answer. The message is in memory before the VideoCore is given it, and the
    answer is read after it is back: the processor may reorder the buffer, which
    is ordinary memory to it, with the mailbox registers.

Arguments:

    Buffer - Supplies the 16 byte aligned message.

Return Value:

    0 if the VideoCore processed the message successfully, 1 otherwise.

--*/

{
    ULONG Message = (MailboxPhysicalToBus((ULONG)Buffer & ~FW_KSEG0_BASE) &
                     ~MAILBOX_CHANNEL_MASK) | MAILBOX_PROPERTY;

#ifdef _ARM64_
    if (FwBcm2712) {
        // Mailbox 1 is the write FIFO, mailbox 0 the read FIFO. Keep a
        // single deadline even if other channels are continuously active.
        ULONG64 Start = _ReadStatusReg(ARM64_CNTVCT_EL0);
        ULONG64 Limit = 2 * (ULONG64)_ReadStatusReg(ARM64_CNTFRQ_EL0);
        volatile ULONG *WriteStatus = (volatile ULONG *)(FW_PI5_MAILBOX + 0x38);

        while ((*WriteStatus & MAILBOX_FULL) != 0) {
            if (_ReadStatusReg(ARM64_CNTVCT_EL0) - Start >= Limit) {
                return 1;
            }
        }
        __dsb(_ARM_BARRIER_SY);
        MAILBOX_WRITE = Message;
        do {
            if (((MAILBOX_STATUS & MAILBOX_EMPTY) == 0) && (MAILBOX_READ == Message)) {
                __dsb(_ARM_BARRIER_SY);
                return Buffer[1] == MAILBOX_SUCCESS ? 0 : 1;
            }
        } while (_ReadStatusReg(ARM64_CNTVCT_EL0) - Start < Limit);
        return 1;
    }
#endif

    while ((MAILBOX_STATUS & MAILBOX_FULL) != 0) {
    }

    __dsb(_ARM_BARRIER_SY);
    MAILBOX_WRITE = Message;
    do {
        while ((MAILBOX_STATUS & MAILBOX_EMPTY) != 0) {
        }
    } while ((MAILBOX_READ & MAILBOX_CHANNEL_MASK) != MAILBOX_PROPERTY);

    __dsb(_ARM_BARRIER_SY);
    return Buffer[1] == MAILBOX_SUCCESS ? 0 : 1;
}

static ULONG
MailboxTag (
    IN ULONG Tag,
    IN ULONG RequestLength,
    IN ULONG Value0,
    IN ULONG Value1,
    OUT PULONG Answer
    )
{
    static __declspec(align(16)) volatile ULONG Buffer[8];

    Buffer[0] = sizeof(Buffer);
    Buffer[1] = 0;
    Buffer[2] = Tag;
    Buffer[3] = 8;
    Buffer[4] = RequestLength;
    Buffer[5] = Value0;
    Buffer[6] = Value1;
    Buffer[7] = 0;
    if (MailboxPropertyCall(Buffer) != 0) {
        return 1;
    }

    Answer[0] = Buffer[5];
    Answer[1] = Buffer[6];
    return 0;
}

ULONG
MailboxSetPowerState (
    IN ULONG DeviceId,
    IN BOOLEAN On
    )

/*++

Routine Description:

    This routine sets the power of a peripheral and waits for it to settle.

Return Value:

    0 on success, 1 otherwise.

--*/

{
    ULONG Answer[2];

    return MailboxTag(TAG_SET_POWER_STATE, 8, DeviceId,
                      On ? POWER_STATE_ON | POWER_STATE_WAIT : POWER_STATE_WAIT,
                      Answer);
}

ULONG
MailboxNotifyXhciReset (
    IN ULONG DeviceAddress
    )

/*++

Routine Description:

    This routine tells the VideoCore that the USB 3 host on the PCI Express
    link was reset, so that it loads the host's firmware: the VL805 of a
    Raspberry Pi 4 Model B from revision 1.4, and of a Pi 400, has no
    EEPROM of its own.

Arguments:

    DeviceAddress - Supplies the PCI address of the host: its bus in bits 20
        to 27, its device in bits 15 to 19 and its function in bits 12 to 14.

Return Value:

    0 on success, 1 otherwise.

--*/

{
    ULONG Answer[2];

    return MailboxTag(TAG_NOTIFY_XHCI_RESET, 4, DeviceAddress, 0, Answer);
}

ULONG
MailboxGetClockRate (
    IN ULONG ClockId
    )

/*++

Routine Description:

    This routine returns the rate of a clock in hertz, or its maximum rate if
    the VideoCore reports none, or 0.

--*/

{
    ULONG Answer[2];

    if (MailboxTag(TAG_GET_CLOCK_RATE, 4, ClockId, 0, Answer) == 0 && Answer[1] != 0) {
        return Answer[1];
    }

    return MailboxTag(TAG_GET_MAX_CLOCK_RATE, 4, ClockId, 0, Answer) ? 0 : Answer[1];
}

ULONG
MailboxGetMaxClockRate (
    IN ULONG ClockId
    )

/*++

Routine Description:

    This routine returns the maximum rate of a clock in hertz, or its current
    rate if the VideoCore reports no maximum, or 0. The SD host controller
    is clocked from the core clock, which the VideoCore may raise with load;
    a divisor from the maximum rate keeps the card's clock in range.

--*/

{
    ULONG Answer[2];

    if (MailboxTag(TAG_GET_MAX_CLOCK_RATE, 4, ClockId, 0, Answer) == 0 && Answer[1] != 0) {
        return Answer[1];
    }

    return MailboxGetClockRate(ClockId);
}

ULONG
MailboxSetArmClockMaximum (
    OUT PULONG Before
    )

/*++

Routine Description:

    This routine sets the clock of the ARM cores to its highest rate. The
    VideoCore starts the cores at their lowest (600 MHz of 1500 on a Pi 4)
    and raises the rate only when the system asks, as Linux does with load;
    neither this firmware nor the HAL asked until 2026-12-15, and the system
    ran at the lowest rate throughout. The VideoCore raises the voltage with
    the rate (the request does not skip its turbo settings) and still lowers
    the rate itself when the chip is too hot or the supply too weak.
    arm_freq in config.txt limits the highest rate.

Arguments:

    Before - Receives the rate the cores had, in hertz, or 0.

Return Value:

    The rate the cores have now, in hertz, or 0 if the VideoCore told none.

--*/

{
    static __declspec(align(16)) volatile ULONG Clock[9];
    ULONG Rate = MailboxGetMaxClockRate(CLOCK_ARM);

    *Before = MailboxGetClockRate(CLOCK_ARM);
    if (Rate == 0 || Rate <= *Before) {
        return *Before;
    }

    Clock[0] = sizeof(Clock);
    Clock[1] = 0;
    Clock[2] = TAG_SET_CLOCK_RATE;
    Clock[3] = 12;
    Clock[4] = 12;
    Clock[5] = CLOCK_ARM;
    Clock[6] = Rate;
    Clock[7] = 0;
    Clock[8] = 0;
    MailboxPropertyCall(Clock);
    return MailboxGetClockRate(CLOCK_ARM);
}

ULONG
MailboxGetArmMemory (
    VOID
    )

/*++

Routine Description:

    This routine returns the size of the memory of the ARM, which starts at
    0, or 0.

--*/

{
    ULONG Answer[2];

    return MailboxTag(TAG_GET_ARM_MEMORY, 0, 0, 0, Answer) ? 0 : Answer[1];
}

ULONG
MailboxGetBoardSerial (
    OUT PULONG High
    )

/*++

Routine Description:

    This routine returns the board serial number, low part, and its high
    part in High; 0 if unknown.

--*/

{
    ULONG Answer[2];

    if (MailboxTag(TAG_GET_BOARD_SERIAL, 0, 0, 0, Answer) != 0) {
        Answer[0] = Answer[1] = 0;
    }

    *High = Answer[1];
    return Answer[0];
}

ULONG
MailboxGetBoardRevision (
    VOID
    )

/*++

Routine Description:

    This routine returns the board revision code (the model, its revision,
    memory size, processor and maker); 0 if unknown.

--*/

{
    ULONG Answer[2];

    return MailboxTag(TAG_GET_BOARD_REVISION, 0, 0, 0, Answer) ? 0 : Answer[0];
}

ULONG
MailboxGetDmaChannels (
    VOID
    )

/*++

Routine Description:

    This routine returns the mask of the DMA channels the VideoCore leaves to
    the ARM (bit n: channel n); 0 if unknown.

--*/

{
    ULONG Answer[2];

    return MailboxTag(TAG_GET_DMA_CHANNELS, 0, 0, 0, Answer) ? 0 : Answer[0];
}

ULONG
MailboxGetFirmwareRevision (
    VOID
    )

/*++

Routine Description:

    This routine returns the revision of the VideoCore firmware (the time it
    was built, in seconds since 1970); 0 if unknown.

--*/

{
    ULONG Answer[2];

    return MailboxTag(TAG_GET_FIRMWARE_REVISION, 0, 0, 0, Answer) ? 0 : Answer[0];
}

BOOLEAN
MailboxGetBoardMacAddress (
    OUT PUCHAR Address
    )

/*++

Routine Description:

    This routine returns the Ethernet address of the board.

Return Value:

    TRUE if the VideoCore knows one, else FALSE.

--*/

{
    ULONG Answer[2];
    ULONG Index;

    if (MailboxTag(TAG_GET_BOARD_MAC, 0, 0, 0, Answer) != 0) {
        return FALSE;
    }

    for (Index = 0; Index < 6; Index += 1) {
        Address[Index] = (UCHAR)(Answer[Index / 4] >> ((Index % 4) * 8));
    }

    return (Address[0] | Address[1] | Address[2] | Address[3] | Address[4] | Address[5]) != 0;
}

ULONG
MailboxProbeV3d (
    OUT PULONG Ident
    )

/*++

Routine Description:

    This routine turns the power domain of the 3D core on and reads its three
    identification registers: the first step of a driver for it (MESA-PORT.md).
    It runs only when config.txt asks for it (probe_v3d=1): the registers of a
    core without power are not to be read.

Arguments:

    Ident - Receives V3D_IDENT0, V3D_IDENT1 and V3D_IDENT2.

Return Value:

    0 when the registers were read; 1 when the firmware did not take the
    request; 3 when the firmware does not report the domain as on afterwards.
    On a BCM2711 the three values are the two identification registers of the
    hub and the first of core 0, read after the clock of the core is set to
    its highest rate.

--*/

{
    ULONG Answer[2];

    if (MailboxTag(TAG_SET_DOMAIN_STATE, 8, POWER_DOMAIN_V3D, 1, Answer) != 0) {
        return 1;
    }

    if (MailboxTag(TAG_GET_DOMAIN_STATE, 8, POWER_DOMAIN_V3D, 0, Answer) != 0) {
        return 1;
    }

    if ((Answer[1] & 1) == 0) {
        return 3;
    }

    if (FwBcm2711) {
        static __declspec(align(16)) volatile ULONG Clock[9];
        ULONG Rate;

        Rate = MailboxGetMaxClockRate(CLOCK_V3D);
        Clock[0] = sizeof(Clock);
        Clock[1] = 0;
        Clock[2] = TAG_SET_CLOCK_RATE;
        Clock[3] = 12;
        Clock[4] = 12;
        Clock[5] = CLOCK_V3D;
        Clock[6] = Rate;
        Clock[7] = 0;
        Clock[8] = 0;
        if (Rate == 0 || MailboxPropertyCall(Clock) != 0) {
            return 1;
        }

        Ident[0] = *(volatile ULONG *)(V3D_BASE + V3D_HUB_IDENT0);
        Ident[1] = *(volatile ULONG *)(V3D_BASE + V3D_HUB_IDENT1);
        Ident[2] = *(volatile ULONG *)(V3D_BASE + V3D_CORE0 + V3D_CTL_IDENT0);
        return 0;
    }

    Ident[0] = *(volatile ULONG *)(V3D_BASE + V3D_IDENT0);
    Ident[1] = *(volatile ULONG *)(V3D_BASE + V3D_IDENT1);
    Ident[2] = *(volatile ULONG *)(V3D_BASE + V3D_IDENT2);
    return 0;
}
