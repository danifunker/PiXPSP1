// test.c: DispCallFunc of oleaut32 on RISC-V 64 (third_party/wine/dlls/oleaut32/typelib.c, cut out by run.sh) and the
// call_method behind it (tools/wine/asm/oleaut32/riscv64/thunks.s), against functions the compiler made.
typedef unsigned long long DWORD_PTR, ULONG_PTR; typedef long long LONG_PTR; typedef int HRESULT, CALLCONV; typedef unsigned short VARTYPE;
typedef unsigned int UINT; typedef DWORD_PTR (*FARPROC)(void); typedef unsigned long size_t;
typedef struct { unsigned short wReserved; unsigned char scale, sign; unsigned Hi32; unsigned long long Lo64; } DECIMAL;
typedef struct VARIANT { union { struct { VARTYPE vt, r1, r2, r3; union { signed char c; unsigned char uc; short s; unsigned short us; int i; unsigned u; long long ll; unsigned long long ull; float f; double d; void *p; } v; void *pad; }; DECIMAL dec; }; } VARIANT, VARIANTARG;
#define V_VT(a) ((a)->vt)
#define V_I1(a) ((a)->v.c)
#define V_UI1(a) ((a)->v.uc)
#define V_I2(a) ((a)->v.s)
#define V_UI2(a) ((a)->v.us)
#define V_I4(a) ((a)->v.i)
#define V_UI4(a) ((a)->v.u)
#define V_UI8(a) ((a)->v.ull)
#define V_R4(a) ((a)->v.f)
#define V_R8(a) ((a)->v.d)
enum { VT_I2 = 2, VT_I4, VT_R4, VT_R8, VT_CY, VT_DATE, VT_BSTR, VT_DISPATCH, VT_ERROR, VT_BOOL, VT_VARIANT, VT_UNKNOWN, VT_DECIMAL, VT_I1 = 16, VT_UI1, VT_UI2, VT_UI4, VT_I8, VT_UI8, VT_INT, VT_UINT, VT_VOID, VT_HRESULT };
enum { CC_CDECL = 1, CC_STDCALL = 4, S_OK = 0, E_INVALIDARG = (int)0x80070057, E_OUTOFMEMORY = (int)0x8007000e };
#define WINAPI
#define CDECL
#define TRACE(...)
#define FIXME(...)
static char heap[4096]; static unsigned long used;
static void *malloc(size_t n) { void *p = heap + used; used += (n + 15) & ~15ul; for (size_t i = 0; i < n; i++) ((char *)p)[i] = 0x55; return p; }
static void free(void *p) { used = 0; }
void *memset(void *d, int c, size_t n) { for (size_t i = 0; i < n; i++) ((volatile char *)d)[i] = c; return d; }
void *memcpy(void *d, const void *s, size_t n) { for (size_t i = 0; i < n; i++) ((volatile char *)d)[i] = ((const char *)s)[i]; return d; }

#include "dispcall.inc"

static int bad; static long sys(long n, long a, long b, long c) { register long a0 __asm__("a0") = a, a1 __asm__("a1") = b, a2 __asm__("a2") = c, a7 __asm__("a7") = n; __asm__ volatile("ecall" : "+r"(a0) : "r"(a1), "r"(a2), "r"(a7) : "memory"); return a0; }
static void check(int ok, const char *what) { if (ok) return; bad = 1; size_t n = 0; while (what[n]) n++; sys(64, 1, (long)"failed: ", 8); sys(64, 1, (long)what, n); sys(64, 1, (long)"\n", 1); }

static VARIANT v[24], *pv[24]; static VARTYPE t[24]; static int n;
// (what is above the value in the variant is rubbish, which must not reach the function)
static VARIANT *next(VARTYPE vt) { VARIANT *a = &v[n]; memset(a, 0xa5, sizeof(*a)); a->vt = vt; t[n] = vt; pv[n++] = a; return a; }
#define A(vt, f, x) (next(vt)->v.f = (x))
#define NI __attribute__((noinline))

// the compiler compares the whole registers
NI static int ints(int a, short b, signed char c, unsigned char d, unsigned short e, unsigned f, unsigned g, int h, short i, int j)
{ return a < 0 && b == -2 && c == -3 && d == 0xfe && e == 0xfffe && f > 0x7fffffffu && f == g && h < a && i < 0 && j == -9 ? -77 : 0; }
NI static double floats(float a, double b, float c, double d, float e, double f, float g, double h, float i, double j, int k, float l, float m, float o, float p, float q, float r, double s)
{ return a == 1 && b == 2 && c == 3 && d == 4 && e == 5 && f == 6 && g == 7 && h == 8 && i == 9 && j == 10 && k == -11 && l == 12 && m == 13 && o == 14 && p == 15 && q == 16 && r == 17 && s == 18 ? 0.5 : 0; }
NI static float single(void *self, float a) { return self ? a * 2 : 0; }
NI static int split(void *self, int a, int b, int c, int d, int e, int f, DECIMAL x, VARIANT *w, int z)
{ return a + b + c + d + e + f == 21 && x.Hi32 == 0x12345678 && x.scale == 7 && x.Lo64 == 0x1122334455667788ull && w->v.i == 99 && z == -1; }
NI static DECIMAL decimal(int a) { DECIMAL d = { 0, 1, 0x80, a, 0x99ull << 40 }; return d; }
NI static VARIANT variant(int a) { VARIANT r; memset(&r, 0, sizeof(r)); r.vt = VT_I4; r.v.i = a; r.pad = (void *)5; return r; }
// (a method of C++ on this platform: This, then the address of the result)
NI static VARIANT *method(void *self, VARIANT *r, int a) { r->vt = VT_I4; r->v.i = self ? a : 0; r->pad = 0; return r; }

int main(void)
{
    VARIANT r; void *table[4] = { 0, method, split, single }; void **object = table;
#define CALL(o, f, rt) (memset(&r, 0, sizeof(r)), DispCallFunc(o, (ULONG_PTR)(f), CC_STDCALL, rt, n, t, pv, &r))
    n = 0; A(VT_I4, i, -1); A(VT_I2, s, -2); A(VT_I1, c, -3); A(VT_UI1, uc, 0xfe); A(VT_UI2, us, 0xfffe); A(VT_UI4, u, 0x80000001u); A(VT_UINT, u, 0x80000001u); A(VT_INT, i, -5); A(VT_BOOL, s, -1); A(VT_ERROR, i, -9);
    check(CALL(0, ints, VT_I4) == S_OK && r.v.i == -77 && r.vt == VT_I4, "integers");
    n = 0; for (int i = 1; i <= 10; i++) { if (i & 1) A(VT_R4, f, i); else A(i == 4 ? VT_DATE : VT_R8, d, i); }
    A(VT_I4, i, -11); for (int i = 12; i <= 17; i++) A(VT_R4, f, i); A(VT_R8, d, 18);
    check(CALL(0, floats, VT_R8) == S_OK && r.v.d == 0.5, "floating arguments beyond fa7");
    n = 0; A(VT_R4, f, 1.25f); check(CALL(&object, 24, VT_R4) == S_OK && r.v.f == 2.5f, "a float as the result");
    n = 0; for (int i = 1; i <= 6; i++) A(VT_I4, i, i); { VARIANT *d = next(VT_DECIMAL); d->dec.Hi32 = 0x12345678; d->dec.scale = 7; d->dec.Lo64 = 0x1122334455667788ull; } A(VT_VARIANT, i, 99); A(VT_I4, i, -1);
    check(CALL(&object, 16, VT_I4) == S_OK && r.v.i == 1, "a DECIMAL parted between a7 and the stack");
    n = 0; A(VT_I4, i, 41); check(CALL(0, decimal, VT_DECIMAL) == S_OK && r.dec.Hi32 == 41 && r.dec.Lo64 == 0x99ull << 40, "a DECIMAL as the result of a function");
    n = 0; A(VT_I4, i, 42); check(CALL(0, variant, VT_VARIANT) == S_OK && r.vt == VT_I4 && r.v.i == 42 && r.pad == (void *)5, "a VARIANT as the result of a function");
    n = 0; A(VT_I4, i, 43); check(CALL(&object, 8, VT_VARIANT) == S_OK && r.vt == VT_I4 && r.v.i == 43, "a VARIANT as the result of a method");
    return bad;
}
