/*++

Module Name:

    rsapub.c

Abstract:

    The public and the private key operations of RSA with the interface of rsa32.lib
    (public\internal\ds\inc\crypto\rsa.h): BSafeEncPublic raises a number of
    the size of the key to the public exponent, modulo the modulus that
    follows the key header (BSAFE_PUB_KEY); BSafeDecPrivate raises it to the
    private exponent (BSAFE_PRV_KEY, below). Numbers have their low byte
    first. The tree has rsa32.lib only as a binary of x86; this is the
    port's own: plain multiple precision arithmetic, without the Chinese
    remainder theorem: slow for a long key, a squaring and a multiplication
    for each bit of the private exponent.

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

//
// A and B exchanged when Swap is 1, left when it is 0, by a mask rather than a branch on the bit.
//

static
void
SwapIf (
    ULONG *A,
    ULONG *B,
    ULONG Swap,
    ULONG Words
    )
{
    ULONG Mask = 0 - Swap;
    ULONG I, T;

    for (I = 0; I < Words; I += 1) {
        T = (A[I] ^ B[I]) & Mask;
        A[I] ^= T;
        B[I] ^= T;
    }
}

BOOL
RSA32API
BSafeDecPrivate (
    const LPBSAFE_PRV_KEY Key,
    cLPBYTE PartIn,
    LPBYTE PartOut
    )

/*++

Routine Description:

    The private key operation of RSA: a number of the size of the key raised
    to the private exponent, modulo the modulus. The key (BSAFE_PRV_KEY) is
    its header and then its parts, each half the size of the modulus buffer
    rounded up (rsaenh's swnt_pk.c reads them so): the modulus (two halves),
    the two primes, the two exponents of the primes, the coefficient, and the
    private exponent (two halves). The exponent is taken whole, by a
    Montgomery ladder: a squaring and a multiplication for every one of its
    bits, whatever the bit, so that the time does not tell them.

--*/

{
    ULONG N[MAX_WORDS], R0[MAX_WORDS], R1[MAX_WORDS], D[MAX_WORDS];
    ULONG Words = (Key->keylen + 3) / 4;
    ULONG Half = (Key->keylen + 1) / 2;
    ULONG I, Bit;
    LONG W;

    if (Key->magic != RSA2 || Key->keylen == 0 || Words > MAX_WORDS) {
        return FALSE;
    }

    memset(N, 0, sizeof(N)); memset(R0, 0, sizeof(R0)); memset(R1, 0, sizeof(R1)); memset(D, 0, sizeof(D));
    memcpy(N, (const BYTE *)Key + sizeof(BSAFE_PRV_KEY), Key->keylen);
    memcpy(D, (const BYTE *)Key + sizeof(BSAFE_PRV_KEY) + Half * 7, Half * 2 < Key->keylen ? Half * 2 : Key->keylen);
    memcpy(R1, PartIn, Key->keylen);

    //
    // The number must be below the modulus, which must not be zero.
    //

    for (I = Words; I-- > 0; ) {
        if (R1[I] != N[I]) {
            break;
        }
    }

    if (I == (ULONG)-1 || R1[I] > N[I]) {
        return FALSE;
    }

    //
    // R0 = 1, R1 = the number; for each bit of the exponent from the top, R0 = R0 R1 and R1 = R1 R1
    // where it is 1, R1 = R0 R1 and R0 = R0 R0 where it is 0.
    //

    R0[0] = 1;
    for (W = Words - 1; W >= 0; W -= 1) {
        for (Bit = 32; Bit-- > 0; ) {
            ULONG B = (D[W] >> Bit) & 1;

            SwapIf(R0, R1, B, Words);
            MulMod(R1, R0, R1, N, Words);
            MulMod(R0, R0, R0, N, Words);
            SwapIf(R0, R1, B, Words);
        }
    }

    memcpy(PartOut, R0, Key->keylen);
    memset(D, 0, sizeof(D)); memset(R1, 0, sizeof(R1));
    return TRUE;
}

//
// The making of a key pair, BSafeComputeKeySizes and BSafeMakeKeyPair. Numbers are arrays of words,
// the low word first; the random bits are those of randlib (NewGenRandom), which the images that make
// keys link with rsa32.lib (mstlsapi.dll).
//

#include <randlib.h>

#define RSA_PUBEXP 65537                    // the public exponent of BSafeMakeKeyPair: a prime

static const USHORT SmallPrimes[] = {
       3,    5,    7,   11,   13,   17,   19,   23,   29,   31,   37,   41,   43,   47,   53,   59,
      61,   67,   71,   73,   79,   83,   89,   97,  101,  103,  107,  109,  113,  127,  131,  137,
     139,  149,  151,  157,  163,  167,  173,  179,  181,  191,  193,  197,  199,  211,  223,  227,
     229,  233,  239,  241,  251,  257,  263,  269,  271,  277,  281,  283,  293,  307,  311,  313,
     317,  331,  337,  347,  349,  353,  359,  367,  373,  379,  383,  389,  397,  401,  409,  419,
     421,  431,  433,  439,  443,  449,  457,  461,  463,  467,  479,  487,  491,  499,  503,  509,
     521,  523,  541,  547,  557,  563,  569,  571,  577,  587,  593,  599,  601,  607,  613,  617,
     619,  631,  641,  643,  647,  653,  659,  661,  673,  677,  683,  691,  701,  709,  719,  727
};

#define SMALL_PRIMES (sizeof(SmallPrimes) / sizeof(SmallPrimes[0]))

//
// A mod M and A / M (A replaced) for a word M.
//

static
ULONG
ModWord (
    const ULONG *A,
    ULONG Words,
    ULONG M
    )
{
    ULONGLONG R = 0;
    ULONG I;

    for (I = Words; I-- > 0; ) {
        R = ((R << 32) | A[I]) % M;
    }

    return (ULONG)R;
}

static
void
DivWord (
    ULONG *A,
    ULONG Words,
    ULONG M
    )
{
    ULONGLONG R = 0;
    ULONG I;

    for (I = Words; I-- > 0; ) {
        R = (R << 32) | A[I];
        A[I] = (ULONG)(R / M);
        R %= M;
    }
}

//
// A = A M + C, for words M and C (the carry out of the top word dropped: the caller leaves room).
//

static
void
MulAddWord (
    ULONG *A,
    ULONG Words,
    ULONG M,
    ULONG C
    )
{
    ULONGLONG Carry = C;
    ULONG I;

    for (I = 0; I < Words; I += 1) {
        Carry += (ULONGLONG)A[I] * M;
        A[I] = (ULONG)Carry;
        Carry >>= 32;
    }
}

//
// R = A B, of AWords and BWords words; R has AWords + BWords words.
//

static
void
Multiply (
    ULONG *R,
    const ULONG *A,
    ULONG AWords,
    const ULONG *B,
    ULONG BWords
    )
{
    ULONG I, J;

    memset(R, 0, (AWords + BWords) * sizeof(ULONG));
    for (I = 0; I < AWords; I += 1) {
        ULONGLONG Carry = 0;

        for (J = 0; J < BWords; J += 1) {
            Carry += (ULONGLONG)A[I] * B[J] + R[I + J];
            R[I + J] = (ULONG)Carry;
            Carry >>= 32;
        }

        R[I + BWords] = (ULONG)Carry;
    }
}

//
// R = X mod N, X of XWords words, N of Words words (not zero): the bits of X from the top, doubled and
// added in, as MulMod does.
//

static
void
Reduce (
    ULONG *R,
    const ULONG *X,
    ULONG XWords,
    const ULONG *N,
    ULONG Words
    )
{
    ULONG T[MAX_WORDS], One[MAX_WORDS];
    ULONG I;
    LONG Bit;

    memset(T, 0, Words * sizeof(ULONG));
    memset(One, 0, Words * sizeof(ULONG));
    One[0] = 1;
    if (Words == 1 && N[0] == 1) {
        memset(R, 0, sizeof(ULONG));
        return;
    }

    for (I = XWords; I-- > 0; ) {
        for (Bit = 31; Bit >= 0; Bit -= 1) {
            AddMod(T, T, N, Words);
            if ((X[I] >> Bit) & 1) {
                AddMod(T, One, N, Words);
            }
        }
    }

    memcpy(R, T, Words * sizeof(ULONG));
}

//
// R = B^E mod N, B below N, E of EWords words, by the ladder of BSafeDecPrivate (E may be secret).
//

static
void
PowerMod (
    ULONG *R,
    const ULONG *B,
    const ULONG *E,
    ULONG EWords,
    const ULONG *N,
    ULONG Words
    )
{
    ULONG R0[MAX_WORDS], R1[MAX_WORDS];
    ULONG Bit;
    LONG W;

    memset(R0, 0, Words * sizeof(ULONG));
    R0[0] = 1;
    memcpy(R1, B, Words * sizeof(ULONG));
    for (W = EWords - 1; W >= 0; W -= 1) {
        for (Bit = 32; Bit-- > 0; ) {
            ULONG S = (E[W] >> Bit) & 1;

            SwapIf(R0, R1, S, Words);
            MulMod(R1, R0, R1, N, Words);
            MulMod(R0, R0, R0, N, Words);
            SwapIf(R0, R1, S, Words);
        }
    }

    memcpy(R, R0, Words * sizeof(ULONG));
    memset(R1, 0, Words * sizeof(ULONG));
}

static
BOOL
IsOne (
    const ULONG *A,
    ULONG Words
    )
{
    ULONG I;

    if (A[0] != 1) {
        return FALSE;
    }

    for (I = 1; I < Words; I += 1) {
        if (A[I] != 0) {
            return FALSE;
        }
    }

    return TRUE;
}

static
BOOL
Random (
    void *Buffer,
    ULONG Length
    )
{
    return NewGenRandom(NULL, NULL, (unsigned char *)Buffer, Length) != 0;
}

//
// Whether N, odd and above the small primes, of Words words, is a probable prime: Miller and
// Rabin's test with Rounds random bases.
//

static
BOOL
ProbablePrime (
    const ULONG *N,
    ULONG Words,
    ULONG Rounds
    )
{
    ULONG M[MAX_WORDS], A[MAX_WORDS], X[MAX_WORDS], NM1[MAX_WORDS];
    ULONG S = 0, I, J, K;

    //
    // N - 1 = 2^S M, M odd.
    //

    memcpy(NM1, N, Words * sizeof(ULONG));
    NM1[0] -= 1;                            // N is odd: no borrow
    memcpy(M, NM1, Words * sizeof(ULONG));
    while ((M[0] & 1) == 0) {
        for (I = 0; I < Words; I += 1) {
            M[I] = (M[I] >> 1) | (I + 1 < Words ? M[I + 1] << 31 : 0);
        }

        S += 1;
    }

    for (K = 0; K < Rounds; K += 1) {

        //
        // A base in [2, N - 2]: a random number of the words of N, reduced, and 2 where that leaves 0 or 1.
        //

        if (!Random(A, Words * sizeof(ULONG))) {
            return FALSE;
        }

        Reduce(A, A, Words, N, Words);
        if (IsOne(A, Words) || (A[0] == 0 && Words == 1) || memcmp(A, NM1, Words * sizeof(ULONG)) == 0) {
            memset(A, 0, Words * sizeof(ULONG));
        }

        for (I = 0; I < Words && A[I] == 0; I += 1) {
        }

        if (I == Words) {
            A[0] = 2;
        }

        PowerMod(X, A, M, Words, N, Words);
        if (IsOne(X, Words) || memcmp(X, NM1, Words * sizeof(ULONG)) == 0) {
            continue;
        }

        for (J = 1; J < S; J += 1) {
            MulMod(X, X, X, N, Words);
            if (memcmp(X, NM1, Words * sizeof(ULONG)) == 0) {
                break;
            }
        }

        if (J >= S) {
            return FALSE;
        }
    }

    return TRUE;
}

//
// A random prime P of Bits bits (its top two bits set, so that the product of two has twice as many),
// with P - 1 prime to the public exponent; Words words, the words above its bits zero.
//

static
BOOL
MakePrime (
    ULONG *P,
    ULONG Bits,
    ULONG Words
    )
{
    ULONG Rest[SMALL_PRIMES];
    ULONG I, Step;
    ULONG Top = (Bits - 1) % 32;

    for (;;) {
        memset(P, 0, Words * sizeof(ULONG));
        if (!Random(P, ((Bits + 31) / 32) * sizeof(ULONG))) {
            return FALSE;
        }

        P[(Bits - 1) / 32] &= (Top == 31) ? 0xFFFFFFFF : ((1UL << (Top + 1)) - 1);
        P[(Bits - 1) / 32] |= 1UL << Top;
        P[(Bits - 2) / 32] |= 1UL << ((Bits - 2) % 32);
        P[0] |= 1;

        //
        // From there by steps of two, the remainders by the small primes kept as it moves, until it
        // leaves its bits.
        //

        for (I = 0; I < SMALL_PRIMES; I += 1) {
            Rest[I] = ModWord(P, Words, SmallPrimes[I]);
        }

        for (Step = 0; Step < 4096; Step += 2) {
            for (I = 0; I < SMALL_PRIMES; I += 1) {
                if ((Rest[I] + Step) % SmallPrimes[I] == 0) {
                    break;
                }
            }

            if (I == SMALL_PRIMES) {
                ULONG C[MAX_WORDS];
                ULONGLONG Carry = Step;

                memcpy(C, P, Words * sizeof(ULONG));
                for (I = 0; I < Words && Carry != 0; I += 1) {
                    Carry += C[I];
                    C[I] = (ULONG)Carry;
                    Carry >>= 32;
                }

                for (I = (Bits - 1) / 32 + 1; I < Words && C[I] == 0; I += 1) {
                }

                if (I < Words || (Top < 31 && (C[(Bits - 1) / 32] >> (Top + 1)) != 0)) {
                    break;                  // past its bits: another start
                }

                if (ModWord(C, Words, RSA_PUBEXP) != 1 && ProbablePrime(C, Words, 1) && ProbablePrime(C, Words, 24)) {
                    memcpy(P, C, Words * sizeof(ULONG));
                    return TRUE;
                }
            }
        }
    }
}

BOOL
RSA32API
BSafeComputeKeySizes (
    LPDWORD PublicKeySize,
    LPDWORD PrivateKeySize,
    LPDWORD Bits
    )

/*++

Routine Description:

    The sizes of the keys of a modulus of *Bits bits: a modulus buffer of
    Bits / 8 + 8 bytes (two halves of Bits / 16 + 4, 72 bytes for 512 bits,
    as the keys of Terminal Services licensing have it), the public key its
    header and the modulus, the private key its header and nine halves. A
    modulus of 64 to 4096 bits, a multiple of 16.

--*/

{
    DWORD KeyLen;

    if (*Bits < 64 || *Bits % 16 != 0 || *Bits > 4096) {
        return FALSE;
    }

    KeyLen = (*Bits / 16 + 4) * 2;
    *PublicKeySize = sizeof(BSAFE_PUB_KEY) + KeyLen;
    *PrivateKeySize = sizeof(BSAFE_PRV_KEY) + (KeyLen / 2) * 9;
    return TRUE;
}

BOOL
RSA32API
BSafeMakeKeyPair (
    LPBSAFE_PUB_KEY PublicKey,
    LPBSAFE_PRV_KEY PrivateKey,
    DWORD Bits
    )

/*++

Routine Description:

    A new RSA key pair of a modulus of Bits bits and the public exponent
    65537, in the BSAFE formats of BSafeDecPrivate: two random primes P > Q
    of Bits / 2 bits, the modulus P Q, the private exponent D, the inverse
    of 65537 modulo (P - 1)(Q - 1), D modulo P - 1 and Q - 1, and the
    inverse of Q modulo P.

--*/

{
    ULONG P[MAX_WORDS], Q[MAX_WORDS], N[MAX_WORDS], Phi[MAX_WORDS], D[MAX_WORDS], T[MAX_WORDS];
    ULONG P1[MAX_WORDS], Q1[MAX_WORDS], E1[MAX_WORDS], E2[MAX_WORDS], C[MAX_WORDS];
    DWORD PubSize, PrvSize, Bits2 = Bits;
    ULONG KeyLen, Half, HW, Words, Rest, K;
    BYTE *Parts;
    LONG I;

    if (!BSafeComputeKeySizes(&PubSize, &PrvSize, &Bits2)) {
        return FALSE;
    }

    KeyLen = (Bits / 16 + 4) * 2;
    Half = KeyLen / 2;
    HW = (Bits / 2 + 31) / 32 + 1;          // the words of a prime, and one of room
    Words = 2 * HW;

    do {
        if (!MakePrime(P, Bits / 2, HW) || !MakePrime(Q, Bits / 2, HW)) {
            return FALSE;
        }

        for (I = HW - 1; I >= 0 && P[I] == Q[I]; I -= 1) {
        }
    } while (I < 0);

    if (P[I] < Q[I]) {
        memcpy(T, P, HW * sizeof(ULONG)); memcpy(P, Q, HW * sizeof(ULONG)); memcpy(Q, T, HW * sizeof(ULONG));
    }

    //
    // N = P Q; Phi = (P - 1)(Q - 1) (P and Q odd: no borrow).
    //

    Multiply(N, P, HW, Q, HW);
    memcpy(P1, P, HW * sizeof(ULONG)); P1[0] -= 1;
    memcpy(Q1, Q, HW * sizeof(ULONG)); Q1[0] -= 1;
    Multiply(Phi, P1, HW, Q1, HW);

    //
    // D = (K Phi + 1) / 65537, K the one below 65537 that makes it whole.
    //

    Rest = ModWord(Phi, Words, RSA_PUBEXP);
    for (K = 1; K < RSA_PUBEXP; K += 1) {
        if (((ULONGLONG)K * Rest + 1) % RSA_PUBEXP == 0) {
            break;
        }
    }

    memcpy(D, Phi, Words * sizeof(ULONG)); D[Words] = 0;
    MulAddWord(D, Words + 1, K, 1);
    DivWord(D, Words + 1, RSA_PUBEXP);

    //
    // D mod (P - 1), D mod (Q - 1), Q^(P - 2) mod P (P prime, Q below it).
    //

    Reduce(E1, D, Words, P1, HW);
    Reduce(E2, D, Words, Q1, HW);
    memcpy(T, P, HW * sizeof(ULONG)); T[0] -= 2;
    PowerMod(C, Q, T, HW, P, HW);

    //
    // The keys: each number in its place, low byte first, the rest of its place zero.
    //

    memset(PublicKey, 0, PubSize);
    PublicKey->magic = RSA1;
    PublicKey->keylen = KeyLen;
    PublicKey->bitlen = Bits;
    PublicKey->datalen = Bits / 8 - 1;
    PublicKey->pubexp = RSA_PUBEXP;
    memcpy((BYTE *)PublicKey + sizeof(BSAFE_PUB_KEY), N, Bits / 8);

    memset(PrivateKey, 0, PrvSize);
    PrivateKey->magic = RSA2;
    PrivateKey->keylen = KeyLen;
    PrivateKey->bitlen = Bits;
    PrivateKey->datalen = Bits / 8 - 1;
    PrivateKey->pubexp = RSA_PUBEXP;
    Parts = (BYTE *)PrivateKey + sizeof(BSAFE_PRV_KEY);
    memcpy(Parts, N, Bits / 8);
    memcpy(Parts + Half * 2, P, Bits / 16);
    memcpy(Parts + Half * 3, Q, Bits / 16);
    memcpy(Parts + Half * 4, E1, Bits / 16);
    memcpy(Parts + Half * 5, E2, Bits / 16);
    memcpy(Parts + Half * 6, C, Bits / 16);
    memcpy(Parts + Half * 7, D, Bits / 8);

    memset(P, 0, sizeof(P)); memset(Q, 0, sizeof(Q)); memset(D, 0, sizeof(D)); memset(Phi, 0, sizeof(Phi));
    memset(P1, 0, sizeof(P1)); memset(Q1, 0, sizeof(Q1)); memset(E1, 0, sizeof(E1)); memset(E2, 0, sizeof(E2));
    memset(C, 0, sizeof(C)); memset(T, 0, sizeof(T));
    return TRUE;
}
