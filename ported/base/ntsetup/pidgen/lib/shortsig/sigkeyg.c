/*
 * sigkeyg.c: the sizes of the keys of the short digital signatures of the product keys (shortsig.lib
 * of base\ntsetup\pidgen\lib, G:\nt\private\windows\setup\pidgen\ShortSig\sigkeyg.c, which the trees
 * have only as binaries). Written for the port after the x86 shortsig.lib of the XP tree
 * (obj\i386\sigkeyg.obj). Only ShortSigKeySizes, which CryptGetKeyLens calls, is here: the rest of
 * sigkeyg.obj (the generation of a key pair) and of the library's signing side (shortsig.obj,
 * sigsigg.obj, sigbignm.obj) is what Microsoft used to make keys and sign product keys, which nothing
 * on the system calls (shortsig.h keeps it under !SIG_VERIFY_ONLY).
 */

#include <windows.h>
#include "sigver.h"

/* sigkeyg.obj ShortSigKeySizes (.text): the signatures of 83 bits are the only ones: a public key of
 * 364 bytes, a private key of 92 */
int ShortSigKeySizes(LONG i_cbitSig, LONG *o_pcbPublic, LONG *o_pcbPrivate)
{
    if (0x53 != i_cbitSig)
        return 2;
    *o_pcbPublic = 0x16c;
    *o_pcbPrivate = 0x5c;
    return 0;
}
