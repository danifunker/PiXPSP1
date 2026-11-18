/*++

Module Name:

    tripldes.c

Abstract:

    Triple DES with the interface of rsa32.lib
    (public\internal\ds\inc\crypto\tripldes.h), over the DES of the library
    (des.c): tripledes3key makes the three key tables of a key of 24 bytes,
    tripledes2key those of one of 16 (the third key is the first), and
    tripledes encrypts a block as E(K3, D(K2, E(K1, block))) or decrypts it
    in the inverse order. The tree has rsa32.lib only as a binary of x86;
    this is the port's own.

--*/

#include <windows.h>
#include <des.h>
#include <modes.h>
#include <tripldes.h>

void
RSA32API
tripledes3key (
    PDES3TABLE pDES3Table,
    BYTE *pbKey
    )
{
    deskey(&pDES3Table->keytab1, pbKey);
    deskey(&pDES3Table->keytab2, pbKey + DES_KEYSIZE);
    deskey(&pDES3Table->keytab3, pbKey + 2 * DES_KEYSIZE);
}

void
RSA32API
tripledes2key (
    PDES3TABLE pDES3Table,
    BYTE *pbKey
    )
{
    deskey(&pDES3Table->keytab1, pbKey);
    deskey(&pDES3Table->keytab2, pbKey + DES_KEYSIZE);
    deskey(&pDES3Table->keytab3, pbKey);
}

void
RSA32API
tripledes (
    BYTE *pbOut,
    BYTE *pbIn,
    void *pKey,
    int op
    )
{
    PDES3TABLE Table = (PDES3TABLE)pKey;
    BYTE First[DES_BLOCKLEN];
    BYTE Second[DES_BLOCKLEN];

    if (op == ENCRYPT) {
        des(First, pbIn, &Table->keytab1, ENCRYPT);
        des(Second, First, &Table->keytab2, DECRYPT);
        des(pbOut, Second, &Table->keytab3, ENCRYPT);

    } else {
        des(First, pbIn, &Table->keytab3, DECRYPT);
        des(Second, First, &Table->keytab2, ENCRYPT);
        des(pbOut, Second, &Table->keytab1, DECRYPT);
    }
}
