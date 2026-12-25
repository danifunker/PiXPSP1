/*++

Module Name:

    md5.c

Abstract:

    The MD5 message digest (RFC 1321) with the interface of rsa32.lib
    (public\internal\ds\inc\crypto\md5.h): MD5Init, MD5Update and MD5Final on
    an MD5_CTX, whose digest MD5Final leaves in the context. The tree has
    rsa32.lib only as a binary of x86; this is the port's own, written from
    the RFC.

--*/

#include <windows.h>
#include <md5.h>

#define ROTATE(x, n) (((x) << (n)) | ((x) >> (32 - (n))))

static const ULONG Sines[64] = {
    0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
    0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
    0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
    0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
    0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
    0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
    0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
    0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391
};

static const UCHAR Shifts[64] = {
    7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
    5,  9, 14, 20, 5,  9, 14, 20, 5,  9, 14, 20, 5,  9, 14, 20,
    4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
    6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21
};

static VOID
MD5Transform (
    IN OUT ULONG State[4],
    IN const UCHAR Block[64]
    )

/*++

Routine Description:

    This function digests one 64-byte block into the state.

--*/

{
    ULONG X[16];
    ULONG A = State[0], B = State[1], C = State[2], D = State[3];
    ULONG F, G, Next;
    ULONG Index;

    for (Index = 0; Index < 16; Index += 1) {
        X[Index] = (ULONG)Block[Index * 4] | ((ULONG)Block[Index * 4 + 1] << 8) |
                   ((ULONG)Block[Index * 4 + 2] << 16) | ((ULONG)Block[Index * 4 + 3] << 24);
    }

    for (Index = 0; Index < 64; Index += 1) {
        if (Index < 16) {
            F = (B & C) | (~B & D);
            G = Index;
        } else if (Index < 32) {
            F = (D & B) | (~D & C);
            G = (5 * Index + 1) & 15;
        } else if (Index < 48) {
            F = B ^ C ^ D;
            G = (3 * Index + 5) & 15;
        } else {
            F = C ^ (B | ~D);
            G = (7 * Index) & 15;
        }

        Next = D;
        D = C;
        C = B;
        B = B + ROTATE(A + F + Sines[Index] + X[G], Shifts[Index]);
        A = Next;
    }

    State[0] += A;
    State[1] += B;
    State[2] += C;
    State[3] += D;
}

VOID
TransformMD5 (
    IN OUT ULONG State[4],
    IN ULONG Block[16]
    )

/*++

Routine Description:

    The transformation of MD5 by itself: one block of sixteen 32-bit words folded into
    the state. Microsoft's rsa32k.lib has it under this name, and the IPv6 driver calls
    it for its initial sequence numbers (tpipv6\tcpip6\tcp\tcpconn.c). The words are in
    the order of the machine, which on these ports is the order of the bytes MD5 reads.

--*/

{
    MD5Transform(State, (const UCHAR *)Block);
}

void RSA32API
MD5Init (
    MD5_CTX *Context
    )
{
    Context->i[0] = 0;
    Context->i[1] = 0;
    Context->buf[0] = 0x67452301;
    Context->buf[1] = 0xefcdab89;
    Context->buf[2] = 0x98badcfe;
    Context->buf[3] = 0x10325476;
    Context->FinishFlag = FALSE;
}

void RSA32API
MD5Update (
    MD5_CTX *Context,
    const unsigned char *Input,
    unsigned int Length
    )

/*++

Routine Description:

    This function adds bytes to the message: whole blocks are digested, the
    rest is kept in the context's input buffer.

--*/

{
    ULONG Have = (Context->i[0] >> 3) & 63;
    ULONG Bits = Length << 3;

    Context->i[0] += Bits;
    if (Context->i[0] < Bits) {
        Context->i[1] += 1;
    }

    Context->i[1] += Length >> 29;
    while (Length != 0) {
        Context->in[Have] = *Input;
        Have += 1;
        Input += 1;
        Length -= 1;
        if (Have == 64) {
            MD5Transform(Context->buf, Context->in);
            Have = 0;
        }
    }
}

void RSA32API
MD5Final (
    MD5_CTX *Context
    )

/*++

Routine Description:

    This function ends the message (padded to 56 bytes of a block, then its
    length in bits) and leaves the digest in the context.

--*/

{
    static const UCHAR Padding[64] = { 0x80 };
    UCHAR Length[8];
    ULONG Have = (Context->i[0] >> 3) & 63;
    ULONG Index;

    for (Index = 0; Index < 8; Index += 1) {
        Length[Index] = (UCHAR)(Context->i[Index / 4] >> ((Index & 3) * 8));
    }

    MD5Update(Context, Padding, (Have < 56) ? (56 - Have) : (120 - Have));
    MD5Update(Context, Length, 8);
    for (Index = 0; Index < 16; Index += 1) {
        Context->digest[Index] = (UCHAR)(Context->buf[Index / 4] >> ((Index & 3) * 8));
    }

    Context->FinishFlag = TRUE;
}
