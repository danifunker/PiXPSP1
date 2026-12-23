/*++

Module Name:

    halvmw.c

Abstract:

    What the HAL says, in the log of a VMware virtual machine.

    A VMware machine for ARM has no serial port the firmware's tables name
    in the way this HAL reads them, so that nothing the HAL writes there
    is seen. The hypervisor takes messages from its guest, though: a "log"
    message of its guest call interface is written to the machine's log
    file (vmware.log) as a line that starts with "Guest: ". The interface
    is the one VMware documents with its guest tools: the registers of an
    x86 port instruction in x0 to x5, what kind of instruction in x7 with
    0x86 in its upper half, and a read of MDCCSR_EL0, which the hypervisor
    intercepts and which does nothing anywhere else.

    A message goes over a channel: opened for the protocol "RPCI", the
    length sent, then the text four bytes at a time, the answer read and
    the channel closed.

--*/

#include "halp.h"
#include "stdio.h"

#define VMW_MAGIC               0x564D5868
#define VMW_PORT                0x5658
#define VMW_COMMAND_VERSION     10
#define VMW_COMMAND_MESSAGE     30

#define VMW_MESSAGE_OPEN        0
#define VMW_MESSAGE_SEND_SIZE   1
#define VMW_MESSAGE_SEND_DATA   2
#define VMW_MESSAGE_RECEIVE_SIZE 3
#define VMW_MESSAGE_RECEIVE_DATA 4
#define VMW_MESSAGE_RECEIVE_END 5
#define VMW_MESSAGE_CLOSE       6

#define VMW_PROTOCOL_RPCI       0x49435052
#define VMW_OPEN_COOKIE         0x80000000

#define VMW_STATUS_SUCCESS      0x0001
#define VMW_STATUS_RECEIVE      0x0002

//
// (halasm.asm)
//

VOID
HalpVmwareCall (
    IN OUT PULONG64 Registers
    );

BOOLEAN HalpVmware;
BOOLEAN HalpVmwareTrace;


static
BOOLEAN
HalpVmwareMessage (
    IN ULONG Kind,
    IN ULONG Value,
    IN ULONG Channel,
    IN OUT PULONG64 Registers
    )

/*++

Routine Description:

    One call of the message command. The cookies of the channel (x4, x5)
    stay in the registers from the call that opened it.

Return Value:

    TRUE if the hypervisor reports success.

--*/

{
    Registers[0] = VMW_MAGIC;
    Registers[1] = Value;
    Registers[2] = VMW_COMMAND_MESSAGE | (Kind << 16);
    Registers[3] = VMW_PORT | (Channel << 16);
    HalpVmwareCall(Registers);
    return (BOOLEAN)((((ULONG)Registers[2] >> 16) & VMW_STATUS_SUCCESS) != 0);
}


VOID
HalpVmwareProbe (
    VOID
    )

/*++

Routine Description:

    Finds out whether the machine is a VMware one: its hypervisor answers
    the version command with its magic number in x1. On any other machine
    the registers come back as they went.

--*/

{
    ULONG64 Registers[6];

    Registers[0] = VMW_MAGIC;
    Registers[1] = 0xFFFFFFFF;
    Registers[2] = VMW_COMMAND_VERSION;
    Registers[3] = VMW_PORT;
    Registers[4] = 0;
    Registers[5] = 0;
    HalpVmwareCall(Registers);
    HalpVmware = (BOOLEAN)((ULONG)Registers[1] == VMW_MAGIC);
    HalpVmwareTrace = (BOOLEAN)(HalpVmware || (RtlCompareMemory(HalpOemId, "VMWARE", 6) == 6));
}


static
VOID
HalpVmwareLine (
    IN PCHAR Text,
    IN ULONG Length
    )

/*++

Routine Description:

    Sends one line to the log of the virtual machine.

--*/

{
    static const CHAR Verb[4] = { 'l', 'o', 'g', ' ' };
    ULONG64 Registers[6];
    ULONG Channel;
    ULONG Offset;
    ULONG Word;
    ULONG Count;
    ULONG Answer;

    Registers[4] = 0;
    Registers[5] = 0;
    if (!HalpVmwareMessage(VMW_MESSAGE_OPEN, VMW_PROTOCOL_RPCI | VMW_OPEN_COOKIE, 0, Registers)) {
        Registers[4] = 0;
        Registers[5] = 0;
        if (!HalpVmwareMessage(VMW_MESSAGE_OPEN, VMW_PROTOCOL_RPCI, 0, Registers)) {
            return;
        }
    }

    Channel = (ULONG)Registers[3] >> 16;
    if (HalpVmwareMessage(VMW_MESSAGE_SEND_SIZE, Length + sizeof(Verb), Channel, Registers)) {
        for (Offset = 0; Offset < Length + sizeof(Verb); Offset += 4) {
            Word = 0;
            for (Count = 0; (Count < 4) && (Offset + Count < Length + sizeof(Verb)); Count += 1) {
                UCHAR Character = (Offset + Count < sizeof(Verb)) ?
                                      (UCHAR)Verb[Offset + Count] :
                                      (UCHAR)Text[Offset + Count - sizeof(Verb)];

                Word |= (ULONG)Character << (8 * Count);
            }

            if (!HalpVmwareMessage(VMW_MESSAGE_SEND_DATA, Word, Channel, Registers)) {
                break;
            }
        }

        //
        // The answer, read and thrown away.
        //

        if (HalpVmwareMessage(VMW_MESSAGE_RECEIVE_SIZE, 0, Channel, Registers) &&
            ((((ULONG)Registers[2] >> 16) & VMW_STATUS_RECEIVE) != 0)) {

            Answer = (ULONG)Registers[1];
            for (Offset = 0; (Offset < Answer) && (Offset < 64); Offset += 4) {
                if (!HalpVmwareMessage(VMW_MESSAGE_RECEIVE_DATA, VMW_STATUS_SUCCESS, Channel, Registers)) {
                    break;
                }
            }

            HalpVmwareMessage(VMW_MESSAGE_RECEIVE_END, VMW_STATUS_SUCCESS, Channel, Registers);
        }
    }

    HalpVmwareMessage(VMW_MESSAGE_CLOSE, 0, Channel, Registers);
}


VOID
HalpVmwareOutput (
    IN PCHAR String
    )

/*++

Routine Description:

    Writes a string to the log of the virtual machine, a line at a time.

--*/

{
    ULONG Length;

    while (*String != 0) {
        Length = 0;
        while ((String[Length] != 0) && (String[Length] != '\n') && (String[Length] != '\r') &&
               (Length < 240)) {

            Length += 1;
        }

        if (Length != 0) {
            HalpVmwareLine(String, Length);
        }

        String += Length;
        while ((*String == '\n') || (*String == '\r')) {
            String += 1;
        }
    }
}


VOID
HalpVmwareDump (
    IN PCHAR Name,
    IN PUCHAR Data,
    IN ULONG Length
    )

/*++

Routine Description:

    Writes a table of the firmware to the log in hexadecimal, 32 bytes to
    a line (at most 1024 bytes of it).

--*/

{
    CHAR Text[100];
    ULONG Offset;
    ULONG Index;
    ULONG At;

    if (Length > 1024) {
        Length = 1024;
    }

    for (Offset = 0; Offset < Length; Offset += 32) {
        At = sprintf(Text, "HAL: %.4s %03X:", Name, Offset);
        for (Index = 0; (Index < 32) && (Offset + Index < Length); Index += 1) {
            At += sprintf(Text + At, "%02X", Data[Offset + Index]);
        }

        HalpVmwareLine(Text, At);
    }
}
