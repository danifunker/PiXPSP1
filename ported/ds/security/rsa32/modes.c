/*++

Module Name:

    modes.c

Abstract:

    The chaining modes of the block ciphers of rsa32.lib
    (public\internal\ds\inc\crypto\modes.h): CBC and CFB (of 8 bits) over a
    cipher of the library, which takes its output, its input, its key table
    and ENCRYPT or DECRYPT. Each call takes one block (CBC) or one byte (CFB)
    and keeps the chain in the feedback block of the caller, which starts as
    the initialization vector. The output may be the input. The tree has
    rsa32.lib only as a binary of x86; this is the port's own.

--*/

#include <windows.h>
#include <modes.h>

#define MODES_MAX_BLOCK 32

void
RSA32API
CBC (
    void RSA32API Cipher(UCHAR *, UCHAR *, void *, int),
    ULONG dwBlockLen,
    UCHAR *output,
    UCHAR *input,
    void *keyTable,
    int op,
    UCHAR *feedback
    )
{
    UCHAR Block[MODES_MAX_BLOCK];
    ULONG Index;

    if (dwBlockLen > MODES_MAX_BLOCK) {
        return;
    }

    if (op == ENCRYPT) {
        for (Index = 0; Index < dwBlockLen; Index += 1) {
            Block[Index] = (UCHAR)(input[Index] ^ feedback[Index]);
        }

        Cipher(output, Block, keyTable, ENCRYPT);
        for (Index = 0; Index < dwBlockLen; Index += 1) {
            feedback[Index] = output[Index];
        }

    } else {
        for (Index = 0; Index < dwBlockLen; Index += 1) {
            Block[Index] = input[Index];
        }

        Cipher(output, Block, keyTable, DECRYPT);
        for (Index = 0; Index < dwBlockLen; Index += 1) {
            output[Index] ^= feedback[Index];
            feedback[Index] = Block[Index];
        }
    }
}

void
RSA32API
CFB (
    void RSA32API Cipher(UCHAR *, UCHAR *, void *, int),
    ULONG dwBlockLen,
    UCHAR *output,
    UCHAR *input,
    void *keyTable,
    int op,
    UCHAR *feedback
    )
{
    UCHAR Block[MODES_MAX_BLOCK];
    UCHAR In;
    UCHAR Out;
    ULONG Index;

    if (dwBlockLen > MODES_MAX_BLOCK) {
        return;
    }

    //
    // The feedback register is encrypted, its first byte masks the byte of
    // text, and the byte of ciphertext is shifted into the register.
    //

    Cipher(Block, feedback, keyTable, ENCRYPT);
    In = input[0];
    Out = (UCHAR)(In ^ Block[0]);
    for (Index = 0; Index + 1 < dwBlockLen; Index += 1) {
        feedback[Index] = feedback[Index + 1];
    }

    feedback[dwBlockLen - 1] = (op == ENCRYPT) ? Out : In;
    output[0] = Out;
}
