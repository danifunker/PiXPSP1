/*++

Module Name:

    des.c

Abstract:

    The DES block cipher (FIPS 46-3) with the interface of rsa32.lib
    (public\internal\ds\inc\crypto\des.h, descrypt.h): deskey makes the sixteen
    round keys of a key in a DESTable, des encrypts or decrypts a block with
    them, and DES_ECB_LM, the cipher of the LAN Manager password hashes (the
    boot security support and the LSA), takes a key of 7 bytes, spreads its 56
    bits over the 8 bytes of a DES key and encrypts (ENCR_KEY) or decrypts
    (DECR_KEY) one block. The tree has rsa32.lib only as a binary of x86; this
    is the port's own, from the standard's tables.

--*/

#include <windows.h>
#include <des.h>
#include <modes.h>
#include <descrypt.h>

static const UCHAR InitialPermutation[64] = {
    58, 50, 42, 34, 26, 18, 10, 2, 60, 52, 44, 36, 28, 20, 12, 4,
    62, 54, 46, 38, 30, 22, 14, 6, 64, 56, 48, 40, 32, 24, 16, 8,
    57, 49, 41, 33, 25, 17,  9, 1, 59, 51, 43, 35, 27, 19, 11, 3,
    61, 53, 45, 37, 29, 21, 13, 5, 63, 55, 47, 39, 31, 23, 15, 7
};

static const UCHAR FinalPermutation[64] = {
    40, 8, 48, 16, 56, 24, 64, 32, 39, 7, 47, 15, 55, 23, 63, 31,
    38, 6, 46, 14, 54, 22, 62, 30, 37, 5, 45, 13, 53, 21, 61, 29,
    36, 4, 44, 12, 52, 20, 60, 28, 35, 3, 43, 11, 51, 19, 59, 27,
    34, 2, 42, 10, 50, 18, 58, 26, 33, 1, 41,  9, 49, 17, 57, 25
};

static const UCHAR Expansion[48] = {
    32,  1,  2,  3,  4,  5,  4,  5,  6,  7,  8,  9,
     8,  9, 10, 11, 12, 13, 12, 13, 14, 15, 16, 17,
    16, 17, 18, 19, 20, 21, 20, 21, 22, 23, 24, 25,
    24, 25, 26, 27, 28, 29, 28, 29, 30, 31, 32,  1
};

static const UCHAR Permutation[32] = {
    16,  7, 20, 21, 29, 12, 28, 17,  1, 15, 23, 26,  5, 18, 31, 10,
     2,  8, 24, 14, 32, 27,  3,  9, 19, 13, 30,  6, 22, 11,  4, 25
};

static const UCHAR PermutedChoice1[56] = {
    57, 49, 41, 33, 25, 17,  9,  1, 58, 50, 42, 34, 26, 18,
    10,  2, 59, 51, 43, 35, 27, 19, 11,  3, 60, 52, 44, 36,
    63, 55, 47, 39, 31, 23, 15,  7, 62, 54, 46, 38, 30, 22,
    14,  6, 61, 53, 45, 37, 29, 21, 13,  5, 28, 20, 12,  4
};

static const UCHAR PermutedChoice2[48] = {
    14, 17, 11, 24,  1,  5,  3, 28, 15,  6, 21, 10,
    23, 19, 12,  4, 26,  8, 16,  7, 27, 20, 13,  2,
    41, 52, 31, 37, 47, 55, 30, 40, 51, 45, 33, 48,
    44, 49, 39, 56, 34, 53, 46, 42, 50, 36, 29, 32
};

static const UCHAR Rotations[16] = {
    1, 1, 2, 2, 2, 2, 2, 2, 1, 2, 2, 2, 2, 2, 2, 1
};

static const UCHAR SBoxes[8][64] = {
    { 14,  4, 13,  1,  2, 15, 11,  8,  3, 10,  6, 12,  5,  9,  0,  7,
       0, 15,  7,  4, 14,  2, 13,  1, 10,  6, 12, 11,  9,  5,  3,  8,
       4,  1, 14,  8, 13,  6,  2, 11, 15, 12,  9,  7,  3, 10,  5,  0,
      15, 12,  8,  2,  4,  9,  1,  7,  5, 11,  3, 14, 10,  0,  6, 13 },
    { 15,  1,  8, 14,  6, 11,  3,  4,  9,  7,  2, 13, 12,  0,  5, 10,
       3, 13,  4,  7, 15,  2,  8, 14, 12,  0,  1, 10,  6,  9, 11,  5,
       0, 14,  7, 11, 10,  4, 13,  1,  5,  8, 12,  6,  9,  3,  2, 15,
      13,  8, 10,  1,  3, 15,  4,  2, 11,  6,  7, 12,  0,  5, 14,  9 },
    { 10,  0,  9, 14,  6,  3, 15,  5,  1, 13, 12,  7, 11,  4,  2,  8,
      13,  7,  0,  9,  3,  4,  6, 10,  2,  8,  5, 14, 12, 11, 15,  1,
      13,  6,  4,  9,  8, 15,  3,  0, 11,  1,  2, 12,  5, 10, 14,  7,
       1, 10, 13,  0,  6,  9,  8,  7,  4, 15, 14,  3, 11,  5,  2, 12 },
    {  7, 13, 14,  3,  0,  6,  9, 10,  1,  2,  8,  5, 11, 12,  4, 15,
      13,  8, 11,  5,  6, 15,  0,  3,  4,  7,  2, 12,  1, 10, 14,  9,
      10,  6,  9,  0, 12, 11,  7, 13, 15,  1,  3, 14,  5,  2,  8,  4,
       3, 15,  0,  6, 10,  1, 13,  8,  9,  4,  5, 11, 12,  7,  2, 14 },
    {  2, 12,  4,  1,  7, 10, 11,  6,  8,  5,  3, 15, 13,  0, 14,  9,
      14, 11,  2, 12,  4,  7, 13,  1,  5,  0, 15, 10,  3,  9,  8,  6,
       4,  2,  1, 11, 10, 13,  7,  8, 15,  9, 12,  5,  6,  3,  0, 14,
      11,  8, 12,  7,  1, 14,  2, 13,  6, 15,  0,  9, 10,  4,  5,  3 },
    { 12,  1, 10, 15,  9,  2,  6,  8,  0, 13,  3,  4, 14,  7,  5, 11,
      10, 15,  4,  2,  7, 12,  9,  5,  6,  1, 13, 14,  0, 11,  3,  8,
       9, 14, 15,  5,  2,  8, 12,  3,  7,  0,  4, 10,  1, 13, 11,  6,
       4,  3,  2, 12,  9,  5, 15, 10, 11, 14,  1,  7,  6,  0,  8, 13 },
    {  4, 11,  2, 14, 15,  0,  8, 13,  3, 12,  9,  7,  5, 10,  6,  1,
      13,  0, 11,  7,  4,  9,  1, 10, 14,  3,  5, 12,  2, 15,  8,  6,
       1,  4, 11, 13, 12,  3,  7, 14, 10, 15,  6,  8,  0,  5,  9,  2,
       6, 11, 13,  8,  1,  4, 10,  7,  9,  5,  0, 15, 14,  2,  3, 12 },
    { 13,  2,  8,  4,  6, 15, 11,  1, 10,  9,  3, 14,  5,  0, 12,  7,
       1, 15, 13,  8, 10,  3,  7,  4, 12,  5,  6, 11,  0, 14,  9,  2,
       7, 11,  4,  1,  9, 12, 14,  2,  0,  6, 10, 13, 15,  3,  5,  8,
       2,  1, 14,  7,  4, 10,  8, 13, 15, 12,  9,  0,  3,  5,  6, 11 }
};

//
// Permute: the bits of Input (InputBits wide, bit 1 the most significant)
// that Table names, in order, as a value Count bits wide.
//

static ULONGLONG
DespPermute (
    ULONGLONG Input,
    ULONG InputBits,
    const UCHAR *Table,
    ULONG Count
    )
{
    ULONGLONG Output = 0;
    ULONG Index;

    for (Index = 0; Index < Count; Index += 1) {
        Output = (Output << 1) | ((Input >> (InputBits - Table[Index])) & 1);
    }

    return Output;
}

static ULONGLONG
DespLoad (
    const UCHAR *Bytes
    )
{
    ULONGLONG Value = 0;
    ULONG Index;

    for (Index = 0; Index < 8; Index += 1) {
        Value = (Value << 8) | Bytes[Index];
    }

    return Value;
}

static VOID
DespStore (
    UCHAR *Bytes,
    ULONGLONG Value
    )
{
    LONG Index;

    for (Index = 7; Index >= 0; Index -= 1) {
        Bytes[Index] = (UCHAR)Value;
        Value >>= 8;
    }
}

//
// The round keys of a key: 48 bits each, kept as two 24-bit halves.
//

void
RSA32API
deskey (
    DESTable *KeyTable,
    unsigned char *Key
    )
{
    ULONGLONG Choice = DespPermute(DespLoad(Key), 64, PermutedChoice1, 56);
    ULONG C = (ULONG)(Choice >> 28) & 0x0FFFFFFF;
    ULONG D = (ULONG)Choice & 0x0FFFFFFF;
    ULONGLONG RoundKey;
    ULONG Round;
    ULONG Shift;

    for (Round = 0; Round < 16; Round += 1) {
        for (Shift = 0; Shift < Rotations[Round]; Shift += 1) {
            C = ((C << 1) | (C >> 27)) & 0x0FFFFFFF;
            D = ((D << 1) | (D >> 27)) & 0x0FFFFFFF;
        }

        RoundKey = DespPermute(((ULONGLONG)C << 28) | D, 56, PermutedChoice2, 48);
        KeyTable->keytab[Round][0] = (ULONG)(RoundKey >> 24) & 0xFFFFFF;
        KeyTable->keytab[Round][1] = (ULONG)RoundKey & 0xFFFFFF;
    }
}

static ULONG
DespFeistel (
    ULONG Right,
    ULONG KeyHigh,
    ULONG KeyLow
    )
{
    ULONGLONG Expanded;
    ULONG Output = 0;
    ULONG Box;
    ULONG Six;

    Expanded = DespPermute(Right, 32, Expansion, 48) ^
               (((ULONGLONG)KeyHigh << 24) | KeyLow);

    for (Box = 0; Box < 8; Box += 1) {
        Six = (ULONG)(Expanded >> (42 - 6 * Box)) & 0x3F;
        Output = (Output << 4) |
                 SBoxes[Box][((Six & 0x20) | ((Six & 1) << 4)) | ((Six >> 1) & 0xF)];
    }

    return (ULONG)DespPermute(Output, 32, Permutation, 32);
}

void
RSA32API
des (
    UCHAR *pbOut,
    UCHAR *pbIn,
    void *key,
    int op
    )

/*++

Routine Description:

    This function encrypts (op ENCRYPT) or decrypts (DECRYPT) a block of 8
    bytes with the round keys of a DESTable.

--*/

{
    DESTable *KeyTable = (DESTable *)key;
    ULONGLONG Block = DespPermute(DespLoad(pbIn), 64, InitialPermutation, 64);
    ULONG Left = (ULONG)(Block >> 32);
    ULONG Right = (ULONG)Block;
    ULONG Temp;
    ULONG Round;

    for (Round = 0; Round < 16; Round += 1) {
        Temp = Right;
        Right = Left ^ DespFeistel(Right, KeyTable->keytab[op ? Round : 15 - Round][0],
                                   KeyTable->keytab[op ? Round : 15 - Round][1]);
        Left = Temp;
    }

    DespStore(pbOut, DespPermute(((ULONGLONG)Right << 32) | Left, 64, FinalPermutation, 64));
}

unsigned
FAR __cdecl
DES_ECB_LM (
    unsigned Option,
    const char FAR *Key,
    unsigned char FAR *Src,
    unsigned char FAR *Dst
    )

/*++

Routine Description:

    This function encrypts (ENCR_KEY) or decrypts one block with a key of 7
    bytes, its 56 bits spread over the 8 bytes of a DES key, 7 to a byte above
    the parity bit.

--*/

{
    const UCHAR *K = (const UCHAR *)Key;
    UCHAR Expanded[8];
    DESTable KeyTable;

    Expanded[0] = K[0] & 0xFE;
    Expanded[1] = (UCHAR)(((K[0] << 7) | (K[1] >> 1)) & 0xFE);
    Expanded[2] = (UCHAR)(((K[1] << 6) | (K[2] >> 2)) & 0xFE);
    Expanded[3] = (UCHAR)(((K[2] << 5) | (K[3] >> 3)) & 0xFE);
    Expanded[4] = (UCHAR)(((K[3] << 4) | (K[4] >> 4)) & 0xFE);
    Expanded[5] = (UCHAR)(((K[4] << 3) | (K[5] >> 5)) & 0xFE);
    Expanded[6] = (UCHAR)(((K[5] << 2) | (K[6] >> 6)) & 0xFE);
    Expanded[7] = (UCHAR)((K[6] << 1) & 0xFE);

    deskey(&KeyTable, Expanded);
    des(Dst, Src, &KeyTable, (Option & ENCR_KEY) ? ENCRYPT : DECRYPT);
    return CRYPT_OK;
}
