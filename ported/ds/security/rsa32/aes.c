/*++

Module Name:

    aes.c

Abstract:

    The Advanced Encryption Standard (FIPS 197) as rsa32.lib has it (aes.h):
    aeskey makes the round keys of a key of 128, 192 or 256 bits, aes, aes128
    and aes256 encrypt or decrypt one block of 16 bytes. Written for the port
    from the standard: the XP tree has the library only as a binary of x86.
    The file system's encryption (EFS, linked into ntfs.sys) takes aeskey and
    aes256.

    The substitution box and its inverse are computed once, from their
    definition (the inverse in GF(2^8), then the affine transformation), not
    typed in as tables. A round key is kept as the standard writes the state:
    four columns of four bytes. keytabdec holds the same round keys in the
    order decryption uses them.

    Checked against the example vectors of FIPS 197 (appendix C) for the
    three key sizes.

--*/

#include <windows.h>
#include <aes.h>
#include <modes.h>

static UCHAR AesSbox[256];
static UCHAR AesInverseSbox[256];
static LONG AesTablesMade = 0;

//
// The tables are published by the flag: the stores into them reach the other
// processors before the store of the flag does, and a processor that has
// seen the flag reads the tables after it, only with a barrier on each side.
// An ARM processor keeps neither order by itself: the first encryptions after
// start-up, on two processors at once, could use a table half filled.
//

#if defined(_M_RISCV64)
#define AesBarrier() __asm__ volatile ("fence rw, rw" : : : "memory")
#elif defined(_M_ARM) || defined(_M_ARM64)
void __dmb(unsigned int);
#pragma intrinsic(__dmb)
#define AesBarrier() __dmb(0xF)
#else
#define AesBarrier()
#endif

static
UCHAR
AesMultiply(
    UCHAR a,
    UCHAR b
    )
{
    UCHAR Product = 0;

    while (b != 0) {
        if (b & 1) {
            Product ^= a;
        }

        a = (UCHAR)((a << 1) ^ ((a & 0x80) ? 0x1b : 0));
        b >>= 1;
    }

    return Product;
}

static
VOID
AesMakeTables(
    VOID
    )

/*++

Routine Description:

    Fills the substitution box and its inverse. Two callers at once write the
    same values, so no lock is taken.

--*/

{
    ULONG Value;
    ULONG Other;
    UCHAR Inverse;
    UCHAR Result;
    ULONG Shift;

    if (AesTablesMade) {
        AesBarrier();
        return;
    }

    for (Value = 0; Value < 256; Value += 1) {
        Inverse = 0;
        if (Value != 0) {
            for (Other = 1; Other < 256; Other += 1) {
                if (AesMultiply((UCHAR)Value, (UCHAR)Other) == 1) {
                    Inverse = (UCHAR)Other;
                    break;
                }
            }
        }

        Result = Inverse;
        for (Shift = 1; Shift <= 4; Shift += 1) {
            Result ^= (UCHAR)((Inverse << Shift) | (Inverse >> (8 - Shift)));
        }

        Result ^= 0x63;
        AesSbox[Value] = Result;
        AesInverseSbox[Result] = (UCHAR)Value;
    }

    AesBarrier();
    AesTablesMade = 1;
}

void
RSA32API
aeskey(
    AESTable    *KeyTable,
    BYTE        *Key,
    int         rounds
    )

/*++

Routine Description:

    This function makes the round keys of a key: 16 bytes for 10 rounds, 24
    for 12, 32 for 14.

--*/

{
    ULONG KeyWords = (ULONG)rounds - 6;
    ULONG Words = 4 * ((ULONG)rounds + 1);
    UCHAR Schedule[4 * (AES_MAXROUNDS + 1)][4];
    UCHAR Temp[4];
    UCHAR Rcon = 1;
    UCHAR Carry;
    ULONG Index;
    ULONG Byte;
    int Round;

    AesMakeTables();
    KeyTable->rounds = rounds;

    for (Index = 0; Index < KeyWords; Index += 1) {
        for (Byte = 0; Byte < 4; Byte += 1) {
            Schedule[Index][Byte] = Key[4 * Index + Byte];
        }
    }

    for (Index = KeyWords; Index < Words; Index += 1) {
        for (Byte = 0; Byte < 4; Byte += 1) {
            Temp[Byte] = Schedule[Index - 1][Byte];
        }

        if (Index % KeyWords == 0) {
            Carry = Temp[0];
            Temp[0] = (UCHAR)(AesSbox[Temp[1]] ^ Rcon);
            Temp[1] = AesSbox[Temp[2]];
            Temp[2] = AesSbox[Temp[3]];
            Temp[3] = AesSbox[Carry];
            Rcon = AesMultiply(Rcon, 2);

        } else if (KeyWords > 6 && Index % KeyWords == 4) {
            for (Byte = 0; Byte < 4; Byte += 1) {
                Temp[Byte] = AesSbox[Temp[Byte]];
            }
        }

        for (Byte = 0; Byte < 4; Byte += 1) {
            Schedule[Index][Byte] = (UCHAR)(Schedule[Index - KeyWords][Byte] ^ Temp[Byte]);
        }
    }

    for (Round = 0; Round <= rounds; Round += 1) {
        for (Index = 0; Index < 4; Index += 1) {
            for (Byte = 0; Byte < 4; Byte += 1) {
                KeyTable->keytabenc[Round][Index][Byte] = Schedule[4 * Round + Index][Byte];
                KeyTable->keytabdec[rounds - Round][Index][Byte] = Schedule[4 * Round + Index][Byte];
            }
        }
    }

    RtlZeroMemory(Schedule, sizeof(Schedule));
}

static
VOID
AesAddRoundKey(
    UCHAR State[4][4],
    UCHAR RoundKey[4][4]
    )
{
    ULONG Column;
    ULONG Row;

    for (Column = 0; Column < 4; Column += 1) {
        for (Row = 0; Row < 4; Row += 1) {
            State[Column][Row] ^= RoundKey[Column][Row];
        }
    }
}

void
RSA32API
aes(
    BYTE    *pbOut,
    BYTE    *pbIn,
    void    *keyin,
    int     op
    )

/*++

Routine Description:

    This function encrypts (op ENCRYPT) or decrypts (DECRYPT) a block of 16
    bytes with the round keys aeskey made, whatever the size of the key. The
    blocks may be the same.

--*/

{
    AESTable *Table = (AESTable *)keyin;
    UCHAR State[4][4];
    UCHAR Shifted[4][4];
    UCHAR a0, a1, a2, a3;
    ULONG Column;
    ULONG Row;
    int Round;

    AesMakeTables();

    for (Column = 0; Column < 4; Column += 1) {
        for (Row = 0; Row < 4; Row += 1) {
            State[Column][Row] = pbIn[4 * Column + Row];
        }
    }

    if (op == ENCRYPT) {
        AesAddRoundKey(State, Table->keytabenc[0]);
        for (Round = 1; Round <= Table->rounds; Round += 1) {

            //
            // The bytes substituted, the rows shifted (row r by r columns
            // to the left).
            //

            for (Column = 0; Column < 4; Column += 1) {
                for (Row = 0; Row < 4; Row += 1) {
                    Shifted[Column][Row] = AesSbox[State[(Column + Row) & 3][Row]];
                }
            }

            //
            // The columns mixed, in every round but the last.
            //

            for (Column = 0; Column < 4; Column += 1) {
                a0 = Shifted[Column][0];
                a1 = Shifted[Column][1];
                a2 = Shifted[Column][2];
                a3 = Shifted[Column][3];
                if (Round != Table->rounds) {
                    State[Column][0] = (UCHAR)(AesMultiply(a0, 2) ^ AesMultiply(a1, 3) ^ a2 ^ a3);
                    State[Column][1] = (UCHAR)(a0 ^ AesMultiply(a1, 2) ^ AesMultiply(a2, 3) ^ a3);
                    State[Column][2] = (UCHAR)(a0 ^ a1 ^ AesMultiply(a2, 2) ^ AesMultiply(a3, 3));
                    State[Column][3] = (UCHAR)(AesMultiply(a0, 3) ^ a1 ^ a2 ^ AesMultiply(a3, 2));

                } else {
                    State[Column][0] = a0;
                    State[Column][1] = a1;
                    State[Column][2] = a2;
                    State[Column][3] = a3;
                }
            }

            AesAddRoundKey(State, Table->keytabenc[Round]);
        }

    } else {
        AesAddRoundKey(State, Table->keytabdec[0]);
        for (Round = 1; Round <= Table->rounds; Round += 1) {

            //
            // The rows shifted back, the bytes substituted back.
            //

            for (Column = 0; Column < 4; Column += 1) {
                for (Row = 0; Row < 4; Row += 1) {
                    Shifted[(Column + Row) & 3][Row] = AesInverseSbox[State[Column][Row]];
                }
            }

            AesAddRoundKey(Shifted, Table->keytabdec[Round]);

            //
            // The columns unmixed, in every round but the last.
            //

            for (Column = 0; Column < 4; Column += 1) {
                a0 = Shifted[Column][0];
                a1 = Shifted[Column][1];
                a2 = Shifted[Column][2];
                a3 = Shifted[Column][3];
                if (Round != Table->rounds) {
                    State[Column][0] = (UCHAR)(AesMultiply(a0, 14) ^ AesMultiply(a1, 11) ^ AesMultiply(a2, 13) ^ AesMultiply(a3, 9));
                    State[Column][1] = (UCHAR)(AesMultiply(a0, 9) ^ AesMultiply(a1, 14) ^ AesMultiply(a2, 11) ^ AesMultiply(a3, 13));
                    State[Column][2] = (UCHAR)(AesMultiply(a0, 13) ^ AesMultiply(a1, 9) ^ AesMultiply(a2, 14) ^ AesMultiply(a3, 11));
                    State[Column][3] = (UCHAR)(AesMultiply(a0, 11) ^ AesMultiply(a1, 13) ^ AesMultiply(a2, 9) ^ AesMultiply(a3, 14));

                } else {
                    State[Column][0] = a0;
                    State[Column][1] = a1;
                    State[Column][2] = a2;
                    State[Column][3] = a3;
                }
            }
        }
    }

    for (Column = 0; Column < 4; Column += 1) {
        for (Row = 0; Row < 4; Row += 1) {
            pbOut[4 * Column + Row] = State[Column][Row];
        }
    }

    RtlZeroMemory(State, sizeof(State));
    RtlZeroMemory(Shifted, sizeof(Shifted));
}

void
RSA32API
aes128(
    BYTE    *pbOut,
    BYTE    *pbIn,
    void    *keyin,
    int     op
    )
{
    aes(pbOut, pbIn, keyin, op);
}

void
RSA32API
aes256(
    BYTE    *pbOut,
    BYTE    *pbIn,
    void    *keyin,
    int     op
    )
{
    aes(pbOut, pbIn, keyin, op);
}
