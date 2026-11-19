/*++

Module Name:

    desx.c

Abstract:

    DESX (Rivest's DES with whitening) with the interface of rsa32.lib
    (public\internal\ds\inc\crypto\des.h): desxkey makes a DESXTable of a key
    of 24 bytes (DESX_KEYSIZE), desx encrypts or decrypts a block with it. The
    LSA keeps the secrets it holds in memory under it (lsa\server\credmgr.cxx,
    lsa\security\driver\encmem.cxx), each with a key of its own making.

    A block is encrypted as  out = W2 xor DES(K, in xor W1).

    The key is taken as K, W1, W2, eight bytes each, in that order. The tree
    has rsa32.lib only as a binary of x86 and nothing in its sources says how
    that library cuts the 24 bytes; the order here is the port's choice, which
    matters only where data crosses to a system built with Microsoft's library
    (see GAPS.md).

--*/

#include <windows.h>
#include <des.h>
#include <modes.h>

void
RSA32API
desxkey (
    DESXTable *k,
    UCHAR *key
    )

/*++

Routine Description:

    This function makes the DESX key table of a key of 24 bytes: the round
    keys of its first eight bytes and the two whitening blocks.

--*/

{
    deskey(&k->desTable, key);
    RtlCopyMemory(k->inWhitening, key + DES_BLOCKLEN, DES_BLOCKLEN);
    RtlCopyMemory(k->outWhitening, key + 2 * DES_BLOCKLEN, DES_BLOCKLEN);
}

void
RSA32API
desx (
    UCHAR *pbOut,
    UCHAR *pbIn,
    void *keyin,
    int op
    )

/*++

Routine Description:

    This function encrypts (op ENCRYPT) or decrypts (DECRYPT) a block of 8
    bytes with a DESXTable. The blocks may be the same.

--*/

{
    DESXTable *Table = (DESXTable *)keyin;
    const UCHAR *Before = op ? Table->inWhitening : Table->outWhitening;
    const UCHAR *After = op ? Table->outWhitening : Table->inWhitening;
    UCHAR Block[DES_BLOCKLEN];
    ULONG Index;

    for (Index = 0; Index < DES_BLOCKLEN; Index += 1) {
        Block[Index] = (UCHAR)(pbIn[Index] ^ Before[Index]);
    }

    des(Block, Block, &Table->desTable, op);

    for (Index = 0; Index < DES_BLOCKLEN; Index += 1) {
        pbOut[Index] = (UCHAR)(Block[Index] ^ After[Index]);
    }
}
