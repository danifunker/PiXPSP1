/*++

Module Name:

    md4.c

Abstract:

    The MD4 message digest (RFC 1320) with the interface of rsa32.lib
    (public\internal\ds\inc\crypto\md4.h): MD4Init, MD4Update and MD4Final on an
    MD4_CTX, whose digest MD4Final leaves in the context (the hash of the NT
    password: the boot security support and the LSA). The tree has rsa32.lib
    only as a binary of x86; this is the port's own, written from the RFC.

--*/

#include <windows.h>
#include <uint4.h>
#include <md4.h>

#define ROTATE(x, n) (((x) << (n)) | ((x) >> (32 - (n))))

static const UCHAR Order[48] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15,
    0, 4, 8, 12, 1, 5, 9, 13, 2, 6, 10, 14, 3, 7, 11, 15,
    0, 8, 4, 12, 2, 10, 6, 14, 1, 9, 5, 13, 3, 11, 7, 15
};

static const UCHAR Shifts[48] = {
    3, 7, 11, 19, 3, 7, 11, 19, 3, 7, 11, 19, 3, 7, 11, 19,
    3, 5,  9, 13, 3, 5,  9, 13, 3, 5,  9, 13, 3, 5,  9, 13,
    3, 9, 11, 15, 3, 9, 11, 15, 3, 9, 11, 15, 3, 9, 11, 15
};

static VOID
MD4Transform (
    IN OUT UINT4 State[4],
    IN const UCHAR Block[64]
    )

/*++

Routine Description:

    This function digests one 64-byte block into the state: three rounds of
    sixteen steps.

--*/

{
    ULONG X[16];
    ULONG A = State[0], B = State[1], C = State[2], D = State[3];
    ULONG F, Next;
    ULONG Index;

    for (Index = 0; Index < 16; Index += 1) {
        X[Index] = (ULONG)Block[Index * 4] | ((ULONG)Block[Index * 4 + 1] << 8) |
                   ((ULONG)Block[Index * 4 + 2] << 16) | ((ULONG)Block[Index * 4 + 3] << 24);
    }

    for (Index = 0; Index < 48; Index += 1) {
        if (Index < 16) {
            F = (B & C) | (~B & D);
        } else if (Index < 32) {
            F = ((B & C) | (B & D) | (C & D)) + 0x5a827999;
        } else {
            F = (B ^ C ^ D) + 0x6ed9eba1;
        }

        Next = ROTATE(A + F + X[Order[Index]], Shifts[Index]);
        A = D;
        D = C;
        C = B;
        B = Next;
    }

    State[0] += A;
    State[1] += B;
    State[2] += C;
    State[3] += D;
}

void RSA32API
MD4Init (
    MD4_CTX *Context
    )
{
    Context->count[0] = 0;
    Context->count[1] = 0;
    Context->state[0] = 0x67452301;
    Context->state[1] = 0xefcdab89;
    Context->state[2] = 0x98badcfe;
    Context->state[3] = 0x10325476;
}

void RSA32API
MD4Update (
    MD4_CTX *Context,
    unsigned char *Input,
    unsigned int Length
    )

/*++

Routine Description:

    This function adds bytes to the message: whole blocks are digested, the
    rest is kept in the context's input buffer.

--*/

{
    ULONG Have = (Context->count[0] >> 3) & 63;
    ULONG Bits = Length << 3;

    Context->count[0] += Bits;
    if (Context->count[0] < Bits) {
        Context->count[1] += 1;
    }

    Context->count[1] += Length >> 29;
    while (Length != 0) {
        Context->buffer[Have] = *Input;
        Have += 1;
        Input += 1;
        Length -= 1;
        if (Have == 64) {
            MD4Transform(Context->state, Context->buffer);
            Have = 0;
        }
    }
}

void RSA32API
MD4Final (
    MD4_CTX *Context
    )

/*++

Routine Description:

    This function ends the message (padded to 56 bytes of a block, then its
    length in bits) and leaves the digest in the context.

--*/

{
    static UCHAR Padding[64] = { 0x80 };
    UCHAR Length[8];
    ULONG Have = (Context->count[0] >> 3) & 63;
    ULONG Index;

    for (Index = 0; Index < 8; Index += 1) {
        Length[Index] = (UCHAR)(Context->count[Index / 4] >> ((Index & 3) * 8));
    }

    MD4Update(Context, Padding, (Have < 56) ? (56 - Have) : (120 - Have));
    MD4Update(Context, Length, 8);
    for (Index = 0; Index < 16; Index += 1) {
        Context->digest[Index] = (UCHAR)(Context->state[Index / 4] >> ((Index & 3) * 8));
    }
}
