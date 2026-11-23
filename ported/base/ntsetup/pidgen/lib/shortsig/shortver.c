/*
 * shortver.c: the verifying half of the API of the short digital signatures of the product keys
 * (shortsig.lib of base\ntsetup\pidgen\lib, the "ShortSig" of the setup tree, G:\nt\private\windows\
 * setup\pidgen\ShortSig\shortver.c, which the XP and 2003 trees have only as x86, ia64 and amd64
 * binaries): CryptGetKeyLens and CryptVerifySig of shortsig.h, which pidgen.dll calls. Written for the
 * port after the x86 shortsig.lib of the XP tree (obj\i386\shortver.obj; the offset of each function in
 * its own .text section of the object is at its definition).
 */

#include <windows.h>
#include "shortsig.h"
#include "sigver.h"

/* shortver.obj +0 (.text 1): the codes of ShortSigVerifySig and ShortSigKeySizes as those of the API:
 * 0 SS_OK, 2 (a signature that does not verify) SS_INVALID_SIGNATURE, 3 and 4 (a key or a size that
 * is not right) SS_BAD_KEYLENGTH, anything else (1: the hash of the signature differs) SS_OTHER_ERROR */
SSRETCODE SSRetcodeFromShortSigRetcode(int i_iShortSigRetcode)
{
    switch (i_iShortSigRetcode)
    {
        case 0:
            return SS_OK;
        case 2:
            return SS_INVALID_SIGNATURE;
        case 3:
        case 4:
            return SS_BAD_KEYLENGTH;
        default:
            return SS_OTHER_ERROR;
    }
}

/* shortver.obj +0 (.text 4): the sizes of the keys of signatures of cbitSig bits (only the private
 * key's pointer is checked) */
SSRETCODE CryptGetKeyLens(LONG cbitSig, LONG *pcbPrivate, LONG *pcbPublic)
{
    if (NULL == pcbPrivate)
        return SS_OTHER_ERROR;
    return SSRetcodeFromShortSigRetcode(ShortSigKeySizes(cbitSig, pcbPublic, pcbPrivate));
}

/* shortver.obj +0 (.text 7): the signature pvSig of the message (the public key's size and the
 * signature's are checked for being positive only: the key says its sizes) */
SSRETCODE CryptVerifySig(LONG cbMsg, LPVOID pvMsg, LONG cbKeyPublic, LPVOID pvKeyPublic, LONG cbitsSig, LPVOID pvSig)
{
    if (cbMsg <= 0 || NULL == pvMsg || cbKeyPublic <= 0 || NULL == pvKeyPublic || cbitsSig <= 0 || NULL == pvSig)
        return SS_OTHER_ERROR;
    return SSRetcodeFromShortSigRetcode(ShortSigVerifySig((const DWORD *) pvKeyPublic, (const BYTE *) pvMsg, cbMsg, (const BYTE *) pvSig));
}
