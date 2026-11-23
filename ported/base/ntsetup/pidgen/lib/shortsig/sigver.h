/*
 * sigver.h: the internals of the verification of the short digital signatures of the product keys
 * (shortsig.lib, G:\nt\private\windows\setup\pidgen\ShortSig of the setup tree, which the trees have
 * only as binaries): an elliptic curve y^2 = x^3 + ax + b over the integers modulo a prime p of up to
 * 32 DWORDs (1024 bits), the numbers little-endian arrays of DWORDs, a point (x, y) two such arrays, the
 * point at infinity (p, p). Written for the port after the x86 shortsig.lib of the XP tree; the names of
 * the functions are those of its symbols, the names of the structure and its fields are the port's.
 */

#ifndef _SIGVER_H_
#define _SIGVER_H_

#define SS_MAXDWORDS    32      /* the largest modulus: 0x80 bytes, the size of a temporary in a buffer */

/* What PlausiblePubkey takes out of a public key (0x54 bytes on x86). The public key is DWORDs: its
 * size in bytes, 7 (the count of the DWORDs of its header), a field the code does not read, the
 * signature of a key whose checksum (the sum of its DWORDs) must be 0, cdwModulus, cbitHash, cbitExp,
 * then the modulus p, the coefficients a and b, the base point G and the public point K. */
typedef struct _SHORTSIGPUBKEY
{
    DWORD           cdwModulus;     /* +00 the DWORDs of p (and of a coordinate) */
    DWORD           cbitHash;       /* +04 the bits of the hash part e of a signature */
    DWORD           cdwHash;        /* +08 its DWORDs */
    DWORD           cbitExp;        /* +0c the bits of the exponent part s of a signature */
    DWORD           dwMagic;        /* +10 0x130dfae: the key has a checksum */
    const DWORD *   pdwModulus;     /* +14 p */
    const DWORD *   pdwCoef;        /* +18 a, b */
    const DWORD *   pdwBase;        /* +1c G */
    const DWORD *   pdwPublic;      /* +20 K */
    DWORD           adwReserved[12];/* +24 */
} SHORTSIGPUBKEY;

#define SHORTSIG_KEYMAGIC   0x130dfae

int ShortSigVerifySig(const DWORD *i_pdwKey, const BYTE *i_pbMsg, LONG i_cbMsg, const BYTE *i_pbSig);
int ShortSigKeySizes(LONG i_cbitSig, LONG *o_pcbPublic, LONG *o_pcbPrivate);
int ShortSigHash(const BYTE *i_pbMsg, LONG i_cbMsg, const DWORD *i_pdw, DWORD i_cdw, DWORD *o_pdwHash, DWORD i_cbitHash);
int PlausiblePubkey(const DWORD *i_pdwKey, SHORTSIGPUBKEY *o_pInfo);
DWORD KeyChecksum(const DWORD *i_pdwKey);

DWORD byte_getbit(const BYTE *i_pb, DWORD i_iBit);
DWORD dword_getbit(const DWORD *i_pdw, DWORD i_iBit);
void dword_setbit(DWORD *io_pdw, DWORD i_iBit, DWORD i_fSet);

int p_compare(const DWORD *i_a, const DWORD *i_b, DWORD i_cdw);
int p_compare_immediate(const DWORD *i_a, DWORD i_dw, DWORD i_cdw);
void p_copy(const DWORD *i_src, DWORD *o_dst, DWORD i_cdw);
void p_set_immediate(DWORD *o_a, DWORD i_dw, DWORD i_cdw);
DWORD p_add(const DWORD *i_a, const DWORD *i_b, DWORD *o_sum, DWORD i_cdw);
DWORD p_sub(const DWORD *i_a, const DWORD *i_b, DWORD *o_diff, DWORD i_cdw);
void p_addmod(const DWORD *i_a, const DWORD *i_b, DWORD *o_sum, const DWORD *i_mod, DWORD i_cdw);
void p_submod(const DWORD *i_a, const DWORD *i_b, DWORD *o_diff, const DWORD *i_mod, DWORD i_cdw);
void p_mulmod(const DWORD *i_a, const DWORD *i_b, DWORD *o_prod, const DWORD *i_mod, DWORD i_cdw);
void p_halfmod(DWORD *io_a, const DWORD *i_mod, DWORD i_cdw);
void p_divmod(const DWORD *i_num, const DWORD *i_den, DWORD *o_quot, const DWORD *i_mod, DWORD *i_temp, DWORD i_cdw);

int ecdw_is_infinite(const DWORD *i_pt, const DWORD *i_mod, DWORD i_cdw);
void ecdw_set_infinite(DWORD *o_pt, const DWORD *i_mod, DWORD i_cdw);
void ecdw_copy_point(const DWORD *i_src, DWORD *o_dst, DWORD i_cdw);
int ecdw_on_curve(const DWORD *i_pt, const DWORD *i_coef, const DWORD *i_mod, DWORD *i_temp, const char *i_szName, DWORD i_cdw);
void ecdw_addition(const DWORD *i_pt1, const DWORD *i_pt2, DWORD *o_sum, const DWORD *i_a, const DWORD *i_mod, DWORD *i_temp, DWORD i_cdw);
void ecdw_exponentiation(const DWORD *i_pt, const DWORD *i_exp, DWORD i_cbitExp, DWORD *o_pt, const DWORD *i_a,
                         const DWORD *i_mod, DWORD *i_temp, DWORD i_cdw);

#endif /* _SIGVER_H_ */
