/* A host harness: the port's shortsig verification (compiled here for i386) against the x86 objects
 * of the XP tree's shortsig.lib (converted to ELF), function by function, on the public keys of
 * pidgen.dll and random data. Freestanding (no 32-bit libc on the host): Linux system calls. */
#include "inc/windows.h"
#include "inc/sha.h"
#include "keys.h"          /* (run.sh makes it of the .pub files) */
#define STD __attribute__((stdcall))
static long sys3(long n, long a, long b, long c) { long r; __asm__ volatile ("int $0x80" : "=a"(r) : "a"(n), "b"(a), "c"(b), "d"(c) : "memory"); return r; }
void *memset(void *p, int c, unsigned int n) { unsigned char *q = p; while (n--) *q++ = c; return p; }
void *memcpy(void *d, const void *s, unsigned int n) { unsigned char *q = d; const unsigned char *r = s; while (n--) *q++ = *r++; return d; }
static int memeq(const void *a, const void *b, unsigned n) { const unsigned char *p = a, *q = b; while (n--) if (*p++ != *q++) return 0; return 1; }
static void out(const char *s) { unsigned n = 0; while (s[n]) n++; sys3(4, 1, (long) s, n); }
static void outn(unsigned v) { char b[12]; int i = 11; b[i] = 0; do { b[--i] = '0' + v % 10; v /= 10; } while (v); out(b + i); }
static void outx(unsigned v) { char b[9]; int i; for (i = 7; i >= 0; i--) { b[i] = "0123456789abcdef"[v & 15]; v >>= 4; } b[8] = 0; out(b); }
/* SHA-1 */
static unsigned rol(unsigned x, int n) { return (x << n) | (x >> (32 - n)); }
static void sha_block(unsigned *h, const unsigned char *p) { unsigned w[80], a, b, c, d, e, t; int i;
  for (i = 0; i < 16; i++) w[i] = (p[4*i] << 24) | (p[4*i+1] << 16) | (p[4*i+2] << 8) | p[4*i+3];
  for (; i < 80; i++) w[i] = rol(w[i-3] ^ w[i-8] ^ w[i-14] ^ w[i-16], 1);
  a = h[0]; b = h[1]; c = h[2]; d = h[3]; e = h[4];
  for (i = 0; i < 80; i++) { unsigned f, k; if (i < 20) { f = (b & c) | (~b & d); k = 0x5a827999; } else if (i < 40) { f = b ^ c ^ d; k = 0x6ed9eba1; }
    else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8f1bbcdc; } else { f = b ^ c ^ d; k = 0xca62c1d6; }
    t = rol(a, 5) + f + e + k + w[i]; e = d; d = c; c = rol(b, 30); b = a; a = t; }
  h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; }
void A_SHAInit(A_SHA_CTX *c) { c->state[0] = 0x67452301; c->state[1] = 0xefcdab89; c->state[2] = 0x98badcfe; c->state[3] = 0x10325476; c->state[4] = 0xc3d2e1f0; c->count[0] = c->count[1] = 0; }
void A_SHAUpdate(A_SHA_CTX *c, unsigned char *p, unsigned n) { while (n--) { c->buffer[c->count[0] & 63] = *p++; if ((++c->count[0] & 63) == 0) sha_block(c->state, c->buffer); } }
void A_SHAFinal(A_SHA_CTX *c, unsigned char *d) { unsigned long long bits = (unsigned long long) c->count[0] * 8; unsigned char x = 0x80; int i;
  A_SHAUpdate(c, &x, 1); x = 0; while ((c->count[0] & 63) != 56) A_SHAUpdate(c, &x, 1);
  for (i = 7; i >= 0; i--) { x = (unsigned char) (bits >> (8 * i)); A_SHAUpdate(c, &x, 1); }
  for (i = 0; i < 20; i++) d[i] = (unsigned char) (c->state[i / 4] >> (24 - 8 * (i % 4))); }
void STD x_A_SHAInit(A_SHA_CTX *c) __asm__("x86_A_SHAInit");
void STD x_A_SHAInit(A_SHA_CTX *c) { A_SHAInit(c); }
void STD x_A_SHAUpdate(A_SHA_CTX *c, unsigned char *p, unsigned n) __asm__("x86_A_SHAUpdate");
void STD x_A_SHAUpdate(A_SHA_CTX *c, unsigned char *p, unsigned n) { A_SHAUpdate(c, p, n); }
void STD x_A_SHAFinal(A_SHA_CTX *c, unsigned char *d) __asm__("x86_A_SHAFinal");
void STD x_A_SHAFinal(A_SHA_CTX *c, unsigned char *d) { A_SHAFinal(c, d); }
/* the x86 code */
int STD x_ShortSigVerifySig(const DWORD *, const BYTE *, LONG, const BYTE *) __asm__("x86_ShortSigVerifySig");
int STD x_ShortSigHash(const BYTE *, LONG, const DWORD *, DWORD, DWORD *, DWORD) __asm__("x86_ShortSigHash");
int STD x_PlausiblePubkey(const DWORD *, void *) __asm__("x86_PlausiblePubkey");
int STD x_ecdw_on_curve(const DWORD *, const DWORD *, const DWORD *, DWORD *, const char *, DWORD) __asm__("x86_ecdw_on_curve");
void STD x_ecdw_addition(const DWORD *, const DWORD *, DWORD *, const DWORD *, const DWORD *, DWORD *, DWORD) __asm__("x86_ecdw_addition");
void STD x_ecdw_exponentiation(const DWORD *, const DWORD *, DWORD, DWORD *, const DWORD *, const DWORD *, DWORD *, DWORD) __asm__("x86_ecdw_exponentiation");
void STD x_p_mulmod(const DWORD *, const DWORD *, DWORD *, const DWORD *, DWORD) __asm__("x86_p_mulmod");
void STD x_p_divmod(const DWORD *, const DWORD *, DWORD *, const DWORD *, DWORD *, DWORD) __asm__("x86_p_divmod");
int STD x_CryptVerifySig(LONG, LPVOID, LONG, LPVOID, LONG, LPVOID) __asm__("x86_CryptVerifySig");
int STD x_CryptGetKeyLens(LONG, LONG *, LONG *) __asm__("x86_CryptGetKeyLens");
int STD x_ShortSigKeySizes(LONG, LONG *, LONG *) __asm__("x86_ShortSigKeySizes");
int STD x_ShortSigKeySizes(LONG b, LONG *p1, LONG *p2) { if (b != 0x53) return 2; *p1 = 0x16c; *p2 = 0x5c; return 0; }  /* (sigkeyg.obj's, as disassembled) */
/* the port's */
#include "sigver.h"
int CryptVerifySig(LONG, LPVOID, LONG, LPVOID, LONG, LPVOID); int CryptGetKeyLens(LONG, LONG *, LONG *);
static unsigned s_x = 2463534242u; static unsigned rnd(void) { s_x ^= s_x << 13; s_x ^= s_x >> 17; s_x ^= s_x << 5; return s_x; }
static unsigned fails, checks;
static void check(int ok, const char *what, unsigned i) { checks++; if (!ok) { fails++; if (fails < 20) { out("MISMATCH "); out(what); out(" #"); outn(i); out("\n"); } } }
static void test_key(const unsigned char *key, unsigned cb, const char *name)
{
  SHORTSIGPUBKEY m, x; DWORD tm[300], tx[300], rm[64], rx[64], r2m[64], r2x[64], e[2], s[2], h1[2], h2[2], a[32], b[32], q1[32], q2[32];
  BYTE sig[16], msg[64]; unsigned i, j, n, ok = 0, okx = 0; int rcm, rcx;
  const DWORD *k = (const DWORD *) (key + 4); cb -= 4;   /* (a BINKEY: its id, then the public key) */
  out(name); out(": cb "); outn(cb); out(" magic "); outx(k[3]); out(" n "); outn(k[4]); out(" hash bits "); outn(k[5]); out(" exp bits "); outn(k[6]); out(" checksum "); outx(KeyChecksum(k)); out("\n");
  memset(&m, 0, sizeof m); memset(&x, 0, sizeof x);
  rcm = PlausiblePubkey(k, &m); rcx = x_PlausiblePubkey(k, &x);
  check(rcm == rcx && memeq(&m, &x, sizeof m), "PlausiblePubkey", 0);
  if (rcm) { out("  not plausible: "); outn(rcm); out("\n"); return; }
  n = m.cdwModulus;
  check(ecdw_on_curve(m.pdwBase, m.pdwCoef, m.pdwModulus, tm, "g", n) == x_ecdw_on_curve(x.pdwBase, x.pdwCoef, x.pdwModulus, tx, "g", n), "on_curve G", 0);
  check(ecdw_on_curve(m.pdwPublic, m.pdwCoef, m.pdwModulus, tm, "gpow", n) == x_ecdw_on_curve(x.pdwPublic, x.pdwCoef, x.pdwModulus, tx, "gpow", n), "on_curve K", 0);
  out("  G on the curve: "); outn(ecdw_on_curve(m.pdwBase, m.pdwCoef, m.pdwModulus, tm, "g", n)); out(", K: "); outn(ecdw_on_curve(m.pdwPublic, m.pdwCoef, m.pdwModulus, tm, "gpow", n)); out("\n");
  for (i = 0; i < 40; i++) {
    for (j = 0; j < n; j++) { a[j] = rnd(); b[j] = rnd(); } a[n-1] &= 0x0fffffff; b[n-1] &= 0x0fffffff; if (b[0] == 0) b[0] = 1;
    x_p_mulmod(a, b, q2, m.pdwModulus, n); p_mulmod(a, b, q1, m.pdwModulus, n); check(memeq(q1, q2, 4 * n), "p_mulmod", i);
    x_p_divmod(a, b, q2, m.pdwModulus, tx, n); p_divmod(a, b, q1, m.pdwModulus, tm, n); check(memeq(q1, q2, 4 * n), "p_divmod", i);
    s[0] = rnd(); s[1] = rnd(); e[0] = rnd(); e[1] = 0;
    ecdw_exponentiation(m.pdwBase, s, m.cbitExp, rm, m.pdwCoef, m.pdwModulus, tm, n);
    x_ecdw_exponentiation(x.pdwBase, s, x.cbitExp, rx, x.pdwCoef, x.pdwModulus, tx, n); check(memeq(rm, rx, 8 * n), "exponentiation sG", i);
    check(ecdw_on_curve(rm, m.pdwCoef, m.pdwModulus, tm, "g", n), "sG on the curve", i);
    ecdw_exponentiation(m.pdwPublic, e, m.cbitHash, r2m, m.pdwCoef, m.pdwModulus, tm, n);
    x_ecdw_exponentiation(x.pdwPublic, e, x.cbitHash, r2x, x.pdwCoef, x.pdwModulus, tx, n); check(memeq(r2m, r2x, 8 * n), "exponentiation eK", i);
    ecdw_addition(rm, r2m, q1, m.pdwCoef, m.pdwModulus, tm, n); x_ecdw_addition(rx, r2x, q2, x.pdwCoef, x.pdwModulus, tx, n);
    check(memeq(q1, q2, 4 * n) && memeq(rm, rx, 4 * n), "addition", i);
    ecdw_addition(rm, rm, q1, m.pdwCoef, m.pdwModulus, tm, n); x_ecdw_addition(rx, rx, q2, x.pdwCoef, x.pdwModulus, tx, n); check(memeq(q1, q2, 4 * n), "doubling", i);
    for (j = 0; j < sizeof msg; j++) msg[j] = rnd(); for (j = 0; j < sizeof sig; j++) sig[j] = rnd();
    h1[0] = h2[0] = 0; check(ShortSigHash(msg, 1 + i, rm, 2 * n, h1, m.cbitHash) == x_ShortSigHash(msg, 1 + i, rx, 2 * n, h2, x.cbitHash) && h1[0] == h2[0], "ShortSigHash", i);
    rcm = ShortSigVerifySig(k, msg, 1 + i % 16, sig); rcx = x_ShortSigVerifySig(k, msg, 1 + i % 16, sig); check(rcm == rcx, "ShortSigVerifySig", i);
    ok += (rcm == 0); okx += (rcx == 0);
    rcm = CryptVerifySig(1 + i % 16, msg, cb, (LPVOID) k, 0x53, sig); rcx = x_CryptVerifySig(1 + i % 16, msg, cb, (LPVOID) k, 0x53, sig); check(rcm == rcx, "CryptVerifySig", i);
  }
  out("  random signatures verified: "); outn(ok); out(" / x86 "); outn(okx); out("\n");
}
void _start(void)
{
  LONG p1 = 0, p2 = 0, p3 = 0, p4 = 0;
  check(CryptGetKeyLens(0x53, &p1, &p2) == x_CryptGetKeyLens(0x53, &p3, &p4) && p1 == p3 && p2 == p4, "CryptGetKeyLens", 0);
  check(CryptGetKeyLens(0x50, &p1, &p2) == x_CryptGetKeyLens(0x50, &p3, &p4), "CryptGetKeyLens 80 bits", 0);
  check(CryptVerifySig(0, 0, 0, 0, 0, 0) == x_CryptVerifySig(0, 0, 0, 0, 0, 0), "CryptVerifySig null", 0);
  test_key(key00010, key00010_len, "00010.pub"); test_key(key00019, key00019_len, "00019.pub"); test_key(key00008, key00008_len, "00008.pub");
  test_key(key00009, key00009_len, "00009.pub"); test_key(key00044, key00044_len, "00044.pub"); test_key(key00045, key00045_len, "00045.pub");
  test_key(key00000, key00000_len, "00000.pub"); test_key(key00001, key00001_len, "00001.pub");
  out("checks "); outn(checks); out(", mismatches "); outn(fails); out("\n");
  sys3(1, fails != 0, 0, 0);
}
