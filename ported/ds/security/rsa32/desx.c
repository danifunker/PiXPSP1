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
#include <md5.h>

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

void
RSA32API
desexpand128to192(
    UCHAR *pbKey,
    UCHAR *pbExpandedKey
    )

/*++

Routine Description:

    This function makes the 24 bytes of a DESX key (desxkey) of a key of 16
    bytes, as the file system's encryption stores one. No tree has its source;
    the derivation is that of the rsa32k.lib of x86 (Windows Server 2003),
    read from its code, so that a file encrypted by another Windows is read
    with the same key: two MD5 digests of the key, each with a constant of
    twelve bytes after it; the first folded to eight bytes (each half's two
    words exclusive-ored) is the DES key, the second the two whitening blocks.

Arguments:

    pbKey - Supplies the 16 bytes.

    pbExpandedKey - Receives the 24 bytes. May be the buffer of pbKey, which
        then must hold 24.

--*/

{
    static const UCHAR First[12] = { 'D', 'a', 'n', ' ', 'S', 'i', 'm', 'o', 'n', ' ', ' ', 0 };
    static const UCHAR Second[12] = { 'S', 'c', 'o', 't', 't', ' ', 'F', 'i', 'e', 'l', 'd', 0 };
    MD5_CTX One;
    MD5_CTX Two;
    ULONG Index;

    MD5Init(&One);
    MD5Update(&One, pbKey, 16);
    Two = One;

    MD5Update(&One, First, sizeof(First));
    MD5Final(&One);
    MD5Update(&Two, Second, sizeof(Second));
    MD5Final(&Two);

    for (Index = 0; Index < 4; Index += 1) {
        pbExpandedKey[Index] = (UCHAR)(One.digest[Index] ^ One.digest[4 + Index]);
        pbExpandedKey[4 + Index] = (UCHAR)(One.digest[8 + Index] ^ One.digest[12 + Index]);
    }

    for (Index = 0; Index < 16; Index += 1) {
        pbExpandedKey[8 + Index] = Two.digest[Index];
    }

    RtlZeroMemory(&One, sizeof(One));
    RtlZeroMemory(&Two, sizeof(Two));
}
