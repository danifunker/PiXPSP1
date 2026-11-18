/*++

Module Name:

    sha.c

Abstract:

    The SHA-1 message digest (FIPS 180-1) with the interface of rsa32.lib
    (public\internal\ds\inc\crypto\sha.h): A_SHAInit, A_SHAUpdate and
    A_SHAFinal on an A_SHA_CTX, and the two the random number generator of
    the system takes, A_SHAUpdateNS and A_SHAFinalNS ("no swap": the words
    of a block and of the digest as the machine has them, with no change of
    byte order). The tree has rsa32.lib only as a binary of x86; this is
    the port's own, written from the standard.

--*/

#include <windows.h>
#include <sha.h>

#define ROTATE(x, n) (((x) << (n)) | ((x) >> (32 - (n))))
#define SWAP(x) (((x) << 24) | (((x) & 0xff00) << 8) | (((x) >> 8) & 0xff00) | ((x) >> 24))

static
void
ShaTransform (
    ULONG State[5],
    const unsigned char *Block,
    BOOL Swap
    )
{
    ULONG W[80];
    ULONG A, B, C, D, E, T;
    ULONG I;

    for (I = 0; I < 16; I += 1) {
        T = *(ULONG UNALIGNED *)(Block + 4 * I);
        W[I] = Swap ? SWAP(T) : T;
    }

    for (; I < 80; I += 1) {
        T = W[I - 3] ^ W[I - 8] ^ W[I - 14] ^ W[I - 16];
        W[I] = ROTATE(T, 1);
    }

    A = State[0]; B = State[1]; C = State[2]; D = State[3]; E = State[4];
    for (I = 0; I < 80; I += 1) {
        if (I < 20) {
            T = ((B & C) | (~B & D)) + 0x5a827999;
        } else if (I < 40) {
            T = (B ^ C ^ D) + 0x6ed9eba1;
        } else if (I < 60) {
            T = ((B & C) | (B & D) | (C & D)) + 0x8f1bbcdc;
        } else {
            T = (B ^ C ^ D) + 0xca62c1d6;
        }

        T += ROTATE(A, 5) + E + W[I];
        E = D; D = C; C = ROTATE(B, 30); B = A; A = T;
    }

    State[0] += A; State[1] += B; State[2] += C; State[3] += D; State[4] += E;
}

void
RSA32API
A_SHAInit (
    A_SHA_CTX *Context
    )
{
    Context->FinishFlag = 0;
    Context->state[0] = 0x67452301;
    Context->state[1] = 0xefcdab89;
    Context->state[2] = 0x98badcfe;
    Context->state[3] = 0x10325476;
    Context->state[4] = 0xc3d2e1f0;
    Context->count[0] = Context->count[1] = 0;      // the number of bytes, high word first
}

static
void
ShaUpdate (
    A_SHA_CTX *Context,
    const unsigned char *Buffer,
    unsigned int Length,
    BOOL Swap
    )
{
    ULONG Used = Context->count[1] & 63;
    ULONG Part;

    Context->count[1] += Length;
    if (Context->count[1] < Length) {
        Context->count[0] += 1;
    }

    while (Length != 0) {
        Part = 64 - Used;
        if (Part > Length) {
            Part = Length;
        }

        memcpy(Context->buffer + Used, Buffer, Part);
        Used += Part; Buffer += Part; Length -= Part;
        if (Used == 64) {
            ShaTransform(Context->state, Context->buffer, Swap);
            Used = 0;
        }
    }
}

static
void
ShaFinal (
    A_SHA_CTX *Context,
    unsigned char Digest[A_SHA_DIGEST_LEN],
    BOOL Swap
    )
{
    static const unsigned char Padding[64] = { 0x80 };
    ULONG Bits[2];
    ULONG Used = Context->count[1] & 63;
    ULONG I;

    //
    // The length in bits, high word first, in the last 8 bytes of the last block.
    //

    Bits[0] = (Context->count[0] << 3) | (Context->count[1] >> 29);
    Bits[1] = Context->count[1] << 3;
    if (Swap) {
        Bits[0] = SWAP(Bits[0]); Bits[1] = SWAP(Bits[1]);
    }

    ShaUpdate(Context, Padding, Used < 56 ? 56 - Used : 120 - Used, Swap);
    ShaUpdate(Context, (const unsigned char *)Bits, 8, Swap);
    for (I = 0; I < 5; I += 1) {
        *(ULONG UNALIGNED *)(Context->HashVal + 4 * I) = Swap ? SWAP(Context->state[I]) : Context->state[I];
    }

    memcpy(Digest, Context->HashVal, A_SHA_DIGEST_LEN);
    Context->FinishFlag = 1;
}

void RSA32API A_SHAUpdate (A_SHA_CTX *Context, unsigned char *Buffer, unsigned int Length)
{
    ShaUpdate(Context, Buffer, Length, TRUE);
}

void RSA32API A_SHAFinal (A_SHA_CTX *Context, unsigned char Digest[A_SHA_DIGEST_LEN])
{
    ShaFinal(Context, Digest, TRUE);
}

void RSA32API A_SHAUpdateNS (A_SHA_CTX *Context, unsigned char *Buffer, unsigned int Length)
{
    ShaUpdate(Context, Buffer, Length, FALSE);
}

void RSA32API A_SHAFinalNS (A_SHA_CTX *Context, unsigned char Digest[A_SHA_DIGEST_LEN])
{
    ShaFinal(Context, Digest, FALSE);
}
