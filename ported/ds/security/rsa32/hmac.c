/*++

Module Name:

    hmac.c

Abstract:

    HMAC (RFC 2104) over MD5 with the interface of rsa32.lib
    (public\internal\ds\inc\crypto\hmac.h): the keyed digest of NTLM version 2
    (msv1_0) and of the secure channel. HMACMD5Init starts the inner and the
    outer digest with the key, HMACMD5Update adds text to the inner one, and
    HMACMD5Final gives  MD5(K xor opad, MD5(K xor ipad, text)).

    A key longer than a block of MD5 (64 bytes) is replaced by its digest, as
    the RFC says. Checked against the test cases of RFC 2202.

--*/

#include <windows.h>
#include <md5.h>
#include <hmac.h>

#define HMAC_BLOCK_LENGTH 64

void
RSA32API
HMACMD5Init (
    HMACMD5_CTX *pCtx,
    unsigned char *pKey,
    unsigned int cKey
    )
{
    MD5_CTX KeyDigest;
    UCHAR Inner[HMAC_BLOCK_LENGTH];
    UCHAR Outer[HMAC_BLOCK_LENGTH];
    ULONG Index;

    if (cKey > HMAC_BLOCK_LENGTH) {
        MD5Init(&KeyDigest);
        MD5Update(&KeyDigest, pKey, cKey);
        MD5Final(&KeyDigest);
        pKey = KeyDigest.digest;
        cKey = MD5DIGESTLEN;
    }

    RtlFillMemory(Inner, sizeof(Inner), 0x36);
    RtlFillMemory(Outer, sizeof(Outer), 0x5c);
    for (Index = 0; Index < cKey; Index += 1) {
        Inner[Index] ^= pKey[Index];
        Outer[Index] ^= pKey[Index];
    }

    MD5Init(&pCtx->context_ipad);
    MD5Update(&pCtx->context_ipad, Inner, sizeof(Inner));
    MD5Init(&pCtx->context_opad);
    MD5Update(&pCtx->context_opad, Outer, sizeof(Outer));

    RtlZeroMemory(Inner, sizeof(Inner));
    RtlZeroMemory(Outer, sizeof(Outer));
    RtlZeroMemory(&KeyDigest, sizeof(KeyDigest));
}

void
RSA32API
HMACMD5Update (
    HMACMD5_CTX *pCtx,
    unsigned char *pMsg,
    unsigned int cMsg
    )
{
    MD5Update(&pCtx->context_ipad, pMsg, cMsg);
}

void
RSA32API
HMACMD5Final (
    HMACMD5_CTX *pCtx,
    unsigned char Hash[MD5DIGESTLEN]
    )
{
    MD5Final(&pCtx->context_ipad);
    MD5Update(&pCtx->context_opad, pCtx->context_ipad.digest, MD5DIGESTLEN);
    MD5Final(&pCtx->context_opad);
    RtlCopyMemory(Hash, pCtx->context_opad.digest, MD5DIGESTLEN);
}
