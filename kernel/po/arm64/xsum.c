/*++

Module Name:

    xsum.c

Abstract:

    The checksum of TCP/IP, which the power manager sums the pages of a
    hibernation file with (the 32-bit port's po\arm\xsum.asm,
    TCPIP\TCP\MIPS\XSUM.S, in C): the buffer is summed in 16-bit words with
    the carries added back and the sum folded to 16 bits. A buffer that
    starts at an odd address is summed from the next byte with its first
    byte in the high lane, and the folded sum swapped.

--*/

#include "ntos.h"

ULONG
tcpxsum (
    IN ULONG Checksum,
    IN PUCHAR Source,
    IN ULONG Length
    )

/*++

Routine Description:

    This function computes the checksum of the specified buffer.

Arguments:

    Checksum - Supplies the initial checksum value.

    Source - Supplies a pointer to the checksum buffer.

    Length - Supplies the length of the buffer in bytes.

Return Value:

    The computed checksum is returned as the function value.

--*/

{

    ULONG64 Sum = 0;
    BOOLEAN Odd = FALSE;
    ULONG Result;

    if (Length != 0) {
        if (((ULONG_PTR)Source & 1) != 0) {
            Odd = TRUE;
            Sum = (ULONG64)*Source << 8;
            Source += 1;
            Length -= 1;
        }

        while (Length >= 4) {
            Sum += *(ULONG UNALIGNED *)Source;
            Source += 4;
            Length -= 4;
        }

        if (Length >= 2) {
            Sum += *(USHORT UNALIGNED *)Source;
            Source += 2;
            Length -= 2;
        }

        if (Length != 0) {
            Sum += *Source;
        }
    }

    //
    // Fold the computed checksum, swap its bytes if the buffer started at an
    // odd address, and combine it with the input checksum.
    //

    Sum = (Sum & 0xffffffff) + (Sum >> 32);
    Sum = (Sum & 0xffffffff) + (Sum >> 32);
    Sum = (Sum & 0xffff) + (Sum >> 16);
    Sum = (Sum & 0xffff) + (Sum >> 16);
    Sum = (Sum & 0xffff) + (Sum >> 16);
    Result = (ULONG)Sum;
    if (Odd != FALSE) {
        Result = ((Result & 0xff) << 8) | ((Result >> 8) & 0xff);
    }

    Sum = (ULONG64)Checksum + Result;
    Sum = (Sum & 0xffffffff) + (Sum >> 32);
    Sum = (Sum & 0xffff) + (Sum >> 16);
    Sum = (Sum & 0xffff) + (Sum >> 16);
    Sum = (Sum & 0xffff) + (Sum >> 16);
    return (ULONG)Sum;
}
