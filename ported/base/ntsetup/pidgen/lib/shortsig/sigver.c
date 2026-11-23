/*
 * sigver.c: the verification of the short digital signatures of the product keys (shortsig.lib of
 * base\ntsetup\pidgen\lib, G:\nt\private\windows\setup\pidgen\ShortSig\sigver.c of the setup tree,
 * which the XP and 2003 trees have only as x86, ia64 and amd64 binaries): a signature (e, s) of a
 * message is good when the hash of the message and of the point sG + eK is e. Written for the port
 * after the x86 shortsig.lib of the XP tree (obj\i386\sigver.obj; each function is its own COMDAT
 * section there, named at its definition). See sigver.h for the numbers and points.
 */

#include <windows.h>
#include "sha.h"
#include "sigver.h"

/* ShortSigVerifySig: 0 good, 1 the hash differs, 3 a key that is not plausible or whose points are
 * not on its curve, 5 a hash larger than SHA-1's (ShortSigHash) */
int ShortSigVerifySig(const DWORD *i_pdwKey, const BYTE *i_pbMsg, LONG i_cbMsg, const BYTE *i_pbSig)
{
    SHORTSIGPUBKEY  info;
    DWORD           adwTemp[4 * SS_MAXDWORDS + 3 * SS_MAXDWORDS];   /* (0x380 bytes) */
    DWORD           aptSum[2 * SS_MAXDWORDS];
    DWORD           aptEK[2 * SS_MAXDWORDS];
    DWORD           aptSG[2 * SS_MAXDWORDS];
    DWORD           adwS[2];
    DWORD           adwEH[2];       /* e, then the hash (the binary compares them as one array) */
    DWORD           cdwModulus;
    DWORD           cbitHash;
    DWORD           cbitExp;
    DWORD           cdwHash;
    DWORD           i;
    int             iRet;

    iRet = PlausiblePubkey(i_pdwKey, &info);
    if (0 != iRet)
        return iRet;
    cdwHash = info.cdwHash;
    cdwModulus = info.cdwModulus;
    cbitHash = info.cbitHash;
    cbitExp = info.cbitExp;

    if (!ecdw_on_curve(info.pdwBase, info.pdwCoef, info.pdwModulus, adwTemp, "g", cdwModulus) ||
        !ecdw_on_curve(info.pdwPublic, info.pdwCoef, info.pdwModulus, adwTemp, "gpow", cdwModulus))
    {
        iRet = 3;
    }
    else
    {
    /* The signature: e (cbitHash bits), then s (cbitExp bits) */
        adwEH[0] = 0;
        adwS[0] = 0;
        adwS[1] = 0;
        for (i = 0; i < cbitHash; i++)
            dword_setbit(adwEH, i, byte_getbit(i_pbSig, i));
        for (i = 0; i < cbitExp; i++)
            dword_setbit(adwS, i, byte_getbit(i_pbSig, i + cbitHash));

    /* sG + eK, and its hash with the message */
        ecdw_exponentiation(info.pdwBase, adwS, cbitExp, aptSG, info.pdwCoef, info.pdwModulus, adwTemp, cdwModulus);
        ecdw_exponentiation(info.pdwPublic, adwEH, cbitHash, aptEK, info.pdwCoef, info.pdwModulus, adwTemp, cdwModulus);
        ecdw_addition(aptSG, aptEK, aptSum, info.pdwCoef, info.pdwModulus, adwTemp, cdwModulus);
        iRet = ShortSigHash(i_pbMsg, i_cbMsg, aptSum, 2 * cdwModulus, &adwEH[1], cbitHash);
    }

    if (0 != cdwHash)
    {
        for (i = 0; i < cdwHash && 0 == iRet; i++)
            if (adwEH[i + 1] != adwEH[i])
                iRet = 1;
    }
    return iRet;
}

/* ShortSigHash: the cbitHash low bits of the SHA-1 of the message and of the i_cdw DWORDs (little-
 * endian bytes, given to SHA in pieces of 20 bytes), as DWORDs */
int ShortSigHash(const BYTE *i_pbMsg, LONG i_cbMsg, const DWORD *i_pdw, DWORD i_cdw, DWORD *o_pdwHash, DWORD i_cbitHash)
{
    A_SHA_CTX   ctx;
    BYTE        abBuf[A_SHA_DIGEST_LEN];
    DWORD       cdwHash = (i_cbitHash + 31) >> 5;
    DWORD       cb;
    DWORD       i;
    DWORD       dw;

    A_SHAInit(&ctx);
    A_SHAUpdate(&ctx, (unsigned char *) i_pbMsg, i_cbMsg);
    for (i = 0, cb = 0; i < i_cdw; i++)
    {
        dw = i_pdw[i];
        abBuf[cb] = (BYTE) dw;
        abBuf[cb + 1] = (BYTE) (dw >> 8);
        abBuf[cb + 2] = (BYTE) (dw >> 16);
        abBuf[cb + 3] = (BYTE) (dw >> 24);
        cb += 4;
        if (cb > 0x10 || i == i_cdw - 1)
        {
            A_SHAUpdate(&ctx, abBuf, cb);
            cb = 0;
        }
    }
    A_SHAFinal(&ctx, abBuf);

    if (cdwHash * 4 > A_SHA_DIGEST_LEN)
        return 5;
    for (i = 0; i < cdwHash; i++)
        o_pdwHash[i] = ((DWORD) abBuf[4 * i + 3] << 24) | ((DWORD) abBuf[4 * i + 2] << 16) | ((DWORD) abBuf[4 * i + 1] << 8) | abBuf[4 * i];
    o_pdwHash[cdwHash - 1] >>= (cdwHash * 32 - i_cbitHash);
    return 0;
}

/* PlausiblePubkey: the sizes of the key and of its numbers, and its checksum (only for a key of
 * SHORTSIG_KEYMAGIC: the binary takes any other as it is, and then fills only the start of o_pInfo) */
int PlausiblePubkey(const DWORD *i_pdwKey, SHORTSIGPUBKEY *o_pInfo)
{
    BOOL        fOk = TRUE;
    DWORD       cbKey;
    DWORD       cdwHeader = 0;
    const DWORD *pdw;

    if (NULL == i_pdwKey)
        return 3;
    cbKey = i_pdwKey[0];
    if (cbKey < 0x1c)
        fOk = FALSE;
    if (fOk)
    {
        cdwHeader = i_pdwKey[1];
        if (7 != cdwHeader)
            fOk = FALSE;
    }
    if (fOk)
    {
        o_pInfo->dwMagic = i_pdwKey[3];
        o_pInfo->cbitHash = i_pdwKey[5];
        o_pInfo->cbitExp = i_pdwKey[6];
        o_pInfo->cdwModulus = i_pdwKey[4];
        o_pInfo->cdwHash = (o_pInfo->cbitHash + 31) >> 5;
        pdw = i_pdwKey + cdwHeader;
        o_pInfo->pdwModulus = pdw;
        pdw += o_pInfo->cdwModulus;
        o_pInfo->pdwCoef = pdw;
        pdw += 2 * o_pInfo->cdwModulus;
        o_pInfo->pdwBase = pdw;
        pdw += 2 * o_pInfo->cdwModulus;
        o_pInfo->pdwPublic = pdw;
        pdw += 2 * o_pInfo->cdwModulus;
        if (o_pInfo->cbitHash > 0x20 || o_pInfo->cbitExp > 0x40 || o_pInfo->cdwModulus > SS_MAXDWORDS ||
            cbKey != (DWORD) ((pdw - i_pdwKey) * sizeof(DWORD)))
            fOk = FALSE;
    }
    if (!fOk)
        return 3;
    if (SHORTSIG_KEYMAGIC != o_pInfo->dwMagic)
        return 0;
    if (0 != KeyChecksum(i_pdwKey))
        return 3;
    memset(o_pInfo->adwReserved, 0, sizeof(o_pInfo->adwReserved));
    return 0;
}

/* KeyChecksum: the sum of the DWORDs of the key */
DWORD KeyChecksum(const DWORD *i_pdwKey)
{
    DWORD dwSum = 0;
    DWORD c = i_pdwKey[0] >> 2;
    const DWORD *pdw = i_pdwKey;

    for (; 0 != c; c--)
        dwSum += *pdw++;
    return dwSum;
}

/* byte_getbit */
DWORD byte_getbit(const BYTE *i_pb, DWORD i_iBit)
{
    return (i_pb[i_iBit >> 3] >> (i_iBit & 7)) & 1;
}

/* dword_getbit */
DWORD dword_getbit(const DWORD *i_pdw, DWORD i_iBit)
{
    return (i_pdw[i_iBit >> 5] >> (i_iBit & 31)) & 1;
}

/* dword_setbit */
void dword_setbit(DWORD *io_pdw, DWORD i_iBit, DWORD i_fSet)
{
    DWORD dwMask = 1u << (i_iBit & 31);
    DWORD *pdw = io_pdw + (i_iBit >> 5);

    *pdw = i_fSet ? (*pdw | dwMask) : (*pdw & ~dwMask);
}

/* p_compare: the sign of a - b */
int p_compare(const DWORD *i_a, const DWORD *i_b, DWORD i_cdw)
{
    int iRet = 0;
    DWORD i;

    for (i = i_cdw - 1; i != (DWORD) -1 && 0 == iRet; i--)
        iRet = (i_b[i] < i_a[i]) - (i_a[i] < i_b[i]);
    return iRet;
}

/* p_compare_immediate: the sign of a - dw (1 when a has more than its low DWORD) */
int p_compare_immediate(const DWORD *i_a, DWORD i_dw, DWORD i_cdw)
{
    DWORD i;

    for (i = 1; i != i_cdw; i++)
        if (0 != i_a[i])
            return 1;
    return (i_dw < i_a[0]) - (i_a[0] < i_dw);
}

/* p_copy */
void p_copy(const DWORD *i_src, DWORD *o_dst, DWORD i_cdw)
{
    DWORD i;

    for (i = 0; i < i_cdw; i++)
        o_dst[i] = i_src[i];
}

/* p_set_immediate */
void p_set_immediate(DWORD *o_a, DWORD i_dw, DWORD i_cdw)
{
    DWORD i;

    o_a[0] = i_dw;
    for (i = 1; i != i_cdw; i++)
        o_a[i] = 0;
}

/* p_add: sum = a + b, the carry */
DWORD p_add(const DWORD *i_a, const DWORD *i_b, DWORD *o_sum, DWORD i_cdw)
{
    DWORD dwCarry = 0;
    DWORD t, s;
    DWORD i;

    for (i = 0; i < i_cdw; i++)
    {
        t = i_a[i] + dwCarry;
        s = t + i_b[i];
        dwCarry = (t < dwCarry) + (s < t);
        o_sum[i] = s;
    }
    return dwCarry;
}

/* p_sub: diff = a - b, the borrow */
DWORD p_sub(const DWORD *i_a, const DWORD *i_b, DWORD *o_diff, DWORD i_cdw)
{
    DWORD dwBorrow = 0;
    DWORD a, d;
    DWORD i;

    for (i = 0; i < i_cdw; i++)
    {
        a = i_a[i];
        d = a - i_b[i];
        o_diff[i] = d - dwBorrow;
        dwBorrow = (d < dwBorrow) + (a < i_b[i]);
    }
    return dwBorrow;
}

/* p_addmod: sum = a + b mod p (a, b < p) */
void p_addmod(const DWORD *i_a, const DWORD *i_b, DWORD *o_sum, const DWORD *i_mod, DWORD i_cdw)
{
    if (0 != p_add(i_a, i_b, o_sum, i_cdw) || p_compare(o_sum, i_mod, i_cdw) >= 0)
        p_sub(o_sum, i_mod, o_sum, i_cdw);
}

/* p_submod: diff = a - b mod p */
void p_submod(const DWORD *i_a, const DWORD *i_b, DWORD *o_diff, const DWORD *i_mod, DWORD i_cdw)
{
    if (0 != p_sub(i_a, i_b, o_diff, i_cdw))
        p_add(o_diff, i_mod, o_diff, i_cdw);
}

/* p_mulmod: prod = a * b mod p, bit by bit from the top of a (prod must be neither a nor b) */
void p_mulmod(const DWORD *i_a, const DWORD *i_b, DWORD *o_prod, const DWORD *i_mod, DWORD i_cdw)
{
    DWORD iBit;

    p_set_immediate(o_prod, 0, i_cdw);
    for (iBit = 32 * i_cdw - 1; iBit != (DWORD) -1; iBit--)
    {
        p_addmod(o_prod, o_prod, o_prod, i_mod, i_cdw);
        if (dword_getbit(i_a, iBit))
            p_addmod(o_prod, i_b, o_prod, i_mod, i_cdw);
    }
}

/* p_halfmod: a = a / 2 mod p (p odd) */
void p_halfmod(DWORD *io_a, const DWORD *i_mod, DWORD i_cdw)
{
    DWORD dwCarry = 0;
    DWORD dw;
    DWORD i;

    if (io_a[0] & 1)
        dwCarry = p_add(io_a, i_mod, io_a, i_cdw);
    for (i = i_cdw - 1; i != (DWORD) -1; i--)
    {
        dw = io_a[i];
        io_a[i] = (dwCarry << 31) | (dw >> 1);
        dwCarry = dw & 1;
    }
}

/* p_divmod: quot = num / den mod p, by the binary algorithm (temp: four numbers) */
void p_divmod(const DWORD *i_num, const DWORD *i_den, DWORD *o_quot, const DWORD *i_mod, DWORD *i_temp, DWORD i_cdw)
{
    DWORD *pA = i_temp;                     /* * den = C * num */
    DWORD *pB = i_temp + SS_MAXDWORDS;      /* * den = D * num */
    DWORD *pC = i_temp + 2 * SS_MAXDWORDS;
    DWORD *pD = i_temp + 3 * SS_MAXDWORDS;
    DWORD *apdw[4];
    int iCompare;
    int fDGreater;

    apdw[0] = pA;
    apdw[1] = pB;
    apdw[2] = pC;
    apdw[3] = pD;
    p_copy(i_num, pA, i_cdw);
    p_set_immediate(pB, 0, i_cdw);
    p_copy(i_den, pC, i_cdw);
    p_copy(i_mod, pD, i_cdw);
    for (;;)
    {
        if (!(pC[0] & 1))
        {
            p_halfmod(pC, i_mod, i_cdw);
            p_halfmod(pA, i_mod, i_cdw);
        }
        else if (!(pD[0] & 1))
        {
            p_halfmod(pD, i_mod, i_cdw);
            p_halfmod(pB, i_mod, i_cdw);
        }
        else
        {
            iCompare = p_compare(pD, pC, i_cdw);
            if (0 == iCompare)
                break;
            fDGreater = iCompare > 0;
        /* the larger of C and D less the other, and the same for its partner of A and B */
            p_sub(apdw[2 + fDGreater], apdw[2 + !fDGreater], apdw[2 + fDGreater], i_cdw);
            p_submod(apdw[fDGreater], apdw[!fDGreater], apdw[fDGreater], i_mod, i_cdw);
        }
    }
    p_copy(pA, o_quot, i_cdw);
}

/* ecdw_is_infinite: the point is (p, p) */
int ecdw_is_infinite(const DWORD *i_pt, const DWORD *i_mod, DWORD i_cdw)
{
    return 0 == p_compare(i_pt, i_mod, i_cdw) && 0 == p_compare(i_pt + i_cdw, i_mod, i_cdw);
}

/* ecdw_set_infinite */
void ecdw_set_infinite(DWORD *o_pt, const DWORD *i_mod, DWORD i_cdw)
{
    DWORD i;

    for (i = 0; i < i_cdw; i++)
    {
        o_pt[i_cdw + i] = i_mod[i];
        o_pt[i] = i_mod[i];
    }
}

/* ecdw_copy_point */
void ecdw_copy_point(const DWORD *i_src, DWORD *o_dst, DWORD i_cdw)
{
    DWORD i;

    for (i = 0; i < 2 * i_cdw; i++)
        o_dst[i] = i_src[i];
}

/* ecdw_on_curve: y^2 = (x^2 + a) x + b (temp: three numbers; the name of the point, "g" or "gpow", is not read) */
int ecdw_on_curve(const DWORD *i_pt, const DWORD *i_coef, const DWORD *i_mod, DWORD *i_temp, const char *i_szName, DWORD i_cdw)
{
    DWORD *pT0 = i_temp;
    DWORD *pT1 = i_temp + SS_MAXDWORDS;
    DWORD *pT2 = i_temp + 2 * SS_MAXDWORDS;
    const DWORD *pY = i_pt + i_cdw;
    const DWORD *pB = i_coef + i_cdw;

    if (ecdw_is_infinite(i_pt, i_mod, i_cdw))
        return 1;
    p_mulmod(i_pt, i_pt, pT0, i_mod, i_cdw);
    p_addmod(pT0, i_coef, pT0, i_mod, i_cdw);
    p_mulmod(pT0, i_pt, pT1, i_mod, i_cdw);
    p_addmod(pT1, pB, pT1, i_mod, i_cdw);
    p_mulmod(pY, pY, pT2, i_mod, i_cdw);
    return 0 == p_compare(pT1, pT2, i_cdw);
}

/* ecdw_addition: sum = pt1 + pt2 in affine coordinates (a: the curve's coefficient; temp: seven
 * numbers, p_divmod's four after the first three). sum may be pt1. */
void ecdw_addition(const DWORD *i_pt1, const DWORD *i_pt2, DWORD *o_sum, const DWORD *i_a, const DWORD *i_mod, DWORD *i_temp, DWORD i_cdw)
{
    const DWORD *pY1 = i_pt1 + i_cdw;
    const DWORD *pY2 = i_pt2 + i_cdw;
    DWORD *pT0 = i_temp;                        /* the slope */
    DWORD *pT1 = i_temp + SS_MAXDWORDS;         /* its denominator, then x of the sum */
    DWORD *pT2 = i_temp + 2 * SS_MAXDWORDS;     /* its numerator */
    DWORD *pT3 = i_temp + 3 * SS_MAXDWORDS;     /* p_divmod's */

    if (ecdw_is_infinite(i_pt1, i_mod, i_cdw))
    {
        ecdw_copy_point(i_pt2, o_sum, i_cdw);
        return;
    }
    if (ecdw_is_infinite(i_pt2, i_mod, i_cdw))
    {
        ecdw_copy_point(i_pt1, o_sum, i_cdw);
        return;
    }
    if (0 == p_compare(i_pt1, i_pt2, i_cdw))
    {
    /* The same x: the doubling (3x^2 + a) / 2y, or the point at infinity */
        p_addmod(pY1, pY2, pT1, i_mod, i_cdw);
        if (0 == p_compare_immediate(pT1, 0, i_cdw))
        {
            ecdw_set_infinite(o_sum, i_mod, i_cdw);
            return;
        }
        p_mulmod(i_pt1, i_pt1, pT0, i_mod, i_cdw);
        p_addmod(pT0, i_a, pT2, i_mod, i_cdw);
        p_addmod(pT0, pT2, pT2, i_mod, i_cdw);
        p_addmod(pT0, pT2, pT2, i_mod, i_cdw);
    }
    else
    {
    /* (y1 - y2) / (x1 - x2) */
        p_submod(pY1, pY2, pT2, i_mod, i_cdw);
        p_submod(i_pt1, i_pt2, pT1, i_mod, i_cdw);
    }
    p_divmod(pT2, pT1, pT0, i_mod, pT3, i_cdw);
    p_mulmod(pT0, pT0, pT1, i_mod, i_cdw);
    p_submod(pT1, i_pt1, pT1, i_mod, i_cdw);
    p_submod(pT1, i_pt2, pT1, i_mod, i_cdw);
    p_submod(i_pt1, pT1, pT2, i_mod, i_cdw);
    p_copy(pT1, o_sum, i_cdw);
    p_mulmod(pT0, pT2, pT1, i_mod, i_cdw);
    p_submod(pT1, pY1, o_sum + i_cdw, i_mod, i_cdw);
}

/* ecdw_exponentiation: pt_out = exp * pt, from the top bit of exp's i_cbitExp (pt_out must not be pt) */
void ecdw_exponentiation(const DWORD *i_pt, const DWORD *i_exp, DWORD i_cbitExp, DWORD *o_pt, const DWORD *i_a,
                         const DWORD *i_mod, DWORD *i_temp, DWORD i_cdw)
{
    DWORD iBit;

    ecdw_set_infinite(o_pt, i_mod, i_cdw);
    for (iBit = i_cbitExp - 1; iBit != (DWORD) -1; iBit--)
    {
        ecdw_addition(o_pt, o_pt, o_pt, i_a, i_mod, i_temp, i_cdw);
        if (dword_getbit(i_exp, iBit))
            ecdw_addition(o_pt, i_pt, o_pt, i_a, i_mod, i_temp, i_cdw);
    }
}
