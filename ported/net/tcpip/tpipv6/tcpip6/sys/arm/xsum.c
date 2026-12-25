/*++

Module Name:

    xsum.c

Abstract:

    This module implements the checksum function of the IPv6 driver (the one of
    the IPv4 driver, net\tcpip\driver\tcp\nt\arm\xsum.c, the port's own) for
    ARM and ARM64, which every other processor has in assembly (i386\xsum.asm,
    ia64\xsum.s, alpha\xsum.s, amd64\xsum.asm).

Environment:

    kernel mode only

--*/

#include <ntddk.h>

ULONG
tcpxsum (
    IN ULONG Checksum,
    IN PUCHAR Source,
    IN ULONG Length
    )

/*++

Routine Description:

    This function computes the Internet checksum of a buffer: the sum, with
    end around carry, of its 16-bit words as the processor reads them (the
    callers put it in network order), a last odd byte being the low byte of
    a word.

Arguments:

    Checksum - Supplies the checksum so far.

    Source - Supplies the buffer, at any alignment.

    Length - Supplies the length of the buffer in bytes.

Return Value:

    The checksum of the buffer added to that so far, folded to 16 bits and
    not complemented.

--*/

{
    ULONGLONG Sum = Checksum;

    //
    // Four bytes at a time while there are that many: the sum of two words
    // is the sum of the 32-bit value they make, folded later.
    //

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

    //
    // Fold the carries back in, 64 bits to 32 and 32 to 16.
    //

    Sum = (Sum & 0xffffffff) + (Sum >> 32);
    Sum = (Sum & 0xffffffff) + (Sum >> 32);
    Sum = (Sum & 0xffff) + (Sum >> 16);
    Sum = (Sum & 0xffff) + (Sum >> 16);
    Sum = (Sum & 0xffff) + (Sum >> 16);
    return (ULONG)Sum;
}
