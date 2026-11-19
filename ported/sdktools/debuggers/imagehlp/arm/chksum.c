/*++

Module Name:

    chksum.c

Abstract:

    The checksum of an image file for ARM, in C (i386\chksum.asm): the 16-bit
    sum with end-around carry of the words of a buffer.

--*/

#include <windows.h>

//
// (imagehlp compiles its C sources as C++; the routine has the name the
// assembly of the other machines gives it.)
//

#ifdef __cplusplus
extern "C"
#endif
USHORT
ChkSum (
    ULONG PartialSum,
    PUSHORT Source,
    ULONG Length
    );

USHORT
ChkSum (
    ULONG PartialSum,
    PUSHORT Source,
    ULONG Length
    )

/*++

Routine Description:

    This function computes a partial checksum on a portion of an image file.

Arguments:

    PartialSum - Supplies the initial checksum value.

    Source - Supplies a pointer to the array of words for which the checksum
        is computed.

    Length - Supplies the length of the array in words.

Return Value:

    The computed checksum value is returned as the function value.

--*/

{

    //
    // Compute the word wise checksum allowing carries to occur into the
    // high order half of the checksum longword.
    //

    while (Length--) {
        PartialSum += *(USHORT UNALIGNED *)Source++;
        PartialSum = (PartialSum >> 16) + (PartialSum & 0xffff);
    }

    //
    // Fold final carry into a single word result and return the resultant
    // value.
    //

    return (USHORT)(((PartialSum >> 16) + PartialSum) & 0xffff);
}
