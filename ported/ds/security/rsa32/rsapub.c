/*++

Module Name:

    rsapub.c

Abstract:

    The public key operation of RSA with the interface of rsa32.lib
    (public\internal\ds\inc\crypto\rsa.h): BSafeEncPublic raises a number of
    the size of the key to the public exponent, modulo the modulus that
    follows the key header (BSAFE_PUB_KEY); numbers have their low byte
    first. The tree has rsa32.lib only as a binary of x86; this is the
    port's own: plain multiple precision arithmetic (the exponent of a
    public key is small, and the operation is not one that keeps a secret).

--*/

#include <windows.h>
#include <rsa.h>

#define MAX_WORDS 257                       // a modulus of 8192 bits, and a word of room

//
// A = (A + B) mod N or A = 2 A mod N: numbers of Words words below N, one more word for the carry.
//

static
void
AddMod (
    ULONG *A,
    const ULONG *B,
    const ULONG *N,
    ULONG Words
    )
{
    ULONGLONG Carry = 0;
    LONGLONG Borrow = 0;
    ULONG I;
    BOOL Above;

    for (I = 0; I < Words; I += 1) {
        Carry += (ULONGLONG)A[I] + B[I];
        A[I] = (ULONG)Carry;
        Carry >>= 32;
    }

    //
    // Subtract the modulus once when the sum is not below it.
    //

    Above = Carry != 0;
    if (!Above) {
        Above = TRUE;
        for (I = Words; I-- > 0; ) {
            if (A[I] != N[I]) {
                Above = A[I] > N[I];
                break;
            }
        }
    }

    if (Above) {
        for (I = 0; I < Words; I += 1) {
            Borrow += (LONGLONG)A[I] - N[I];
            A[I] = (ULONG)Borrow;
            Borrow >>= 32;
        }
    }
}

//
// R = A B mod N, by doubling and adding over the bits of B from the top.
//

static
void
MulMod (
    ULONG *R,
    const ULONG *A,
    const ULONG *B,
    const ULONG *N,
    ULONG Words
    )
{
    ULONG T[MAX_WORDS];
    ULONG I;
    LONG Bit;

    memset(T, 0, Words * sizeof(ULONG));
    for (I = Words; I-- > 0; ) {
        for (Bit = 31; Bit >= 0; Bit -= 1) {
            AddMod(T, T, N, Words);
            if ((B[I] >> Bit) & 1) {
                AddMod(T, A, N, Words);
            }
        }
    }

    memcpy(R, T, Words * sizeof(ULONG));
}

BOOL
RSA32API
BSafeEncPublic (
    const LPBSAFE_PUB_KEY Key,
    cLPBYTE PartIn,
    LPBYTE PartOut
    )
{
    ULONG N[MAX_WORDS], Base[MAX_WORDS], Result[MAX_WORDS];
    ULONG Words = (Key->keylen + 3) / 4;
    ULONG Exponent = Key->pubexp;
    ULONG I;

    if (Key->magic != RSA1 || Key->keylen == 0 || Words > MAX_WORDS) {
        return FALSE;
    }

    memset(N, 0, sizeof(N)); memset(Base, 0, sizeof(Base)); memset(Result, 0, sizeof(Result));
    memcpy(N, (const BYTE *)Key + sizeof(BSAFE_PUB_KEY), Key->keylen);
    memcpy(Base, PartIn, Key->keylen);

    //
    // The number must be below the modulus, which must not be zero.
    //

    for (I = Words; I-- > 0; ) {
        if (Base[I] != N[I]) {
            break;
        }
    }

    if (I == (ULONG)-1 || Base[I] > N[I]) {
        return FALSE;
    }

    Result[0] = 1;
    for (; Exponent != 0; Exponent >>= 1) {
        if (Exponent & 1) {
            MulMod(Result, Result, Base, N, Words);
        }

        if (Exponent > 1) {
            MulMod(Base, Base, Base, N, Words);
        }
    }

    memcpy(PartOut, Result, Key->keylen);
    return TRUE;
}
