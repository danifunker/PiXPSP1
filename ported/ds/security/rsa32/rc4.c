/*++

Module Name:

    rc4.c

Abstract:

    The RC4 stream cipher with the interface of rsa32.lib
    (public\internal\ds\inc\crypto\rc4.h): rc4_key makes the state table of a
    key in an RC4_KEYSTRUCT, and rc4 encrypts (or decrypts) a buffer in place
    with it, carrying the indices from call to call. The tree has rsa32.lib only
    as a binary of x86; this is the port's own, the published algorithm.

--*/

#include <windows.h>
#include <rc4.h>

void
RSA32API
rc4_key (
    struct RC4_KEYSTRUCT *pKS,
    unsigned int dwLen,
    unsigned char *pbKey
    )
{
    unsigned int i;
    unsigned char j = 0;
    unsigned char t;

    for (i = 0; i < 256; i += 1) {
        pKS->S[i] = (unsigned char)i;
    }

    for (i = 0; i < 256; i += 1) {
        j = (unsigned char)(j + pKS->S[i] + (dwLen ? pbKey[i % dwLen] : 0));
        t = pKS->S[i];
        pKS->S[i] = pKS->S[j];
        pKS->S[j] = t;
    }

    pKS->i = 0;
    pKS->j = 0;
}

void
RSA32API
rc4 (
    struct RC4_KEYSTRUCT *pKS,
    unsigned int dwLen,
    unsigned char *pbuf
    )
{
    unsigned char i = pKS->i;
    unsigned char j = pKS->j;
    unsigned char t;

    while (dwLen-- != 0) {
        i = (unsigned char)(i + 1);
        j = (unsigned char)(j + pKS->S[i]);
        t = pKS->S[i];
        pKS->S[i] = pKS->S[j];
        pKS->S[j] = t;
        *pbuf++ ^= pKS->S[(unsigned char)(pKS->S[i] + pKS->S[j])];
    }

    pKS->i = i;
    pKS->j = j;
}
