/*
 * xuwtest.c: exceptions, unwinds and long jumps through functions that call themselves, over an odd and an even number
 * of functions, into each other; and a system service called on a stack that is not there. Found on ARM64 on 2027-01-01
 * (kernel/rtl/arm64): each of these ended the program, csrss or the machine before the fixes.
 *
 *   xuwtest            everything but "stack"; each line ends in "ok" or "WRONG", the exit code is the number WRONG
 *   xuwtest stack N    a system service that takes some of its arguments from the stack, with the stack pointer: 0 good,
 *                      1 reserved memory, 2 a kernel address, 3 zero, 4 above the user range, 5 the last address.
 *                      Expected: status 0 for 0, C0000005 for the others. BEFORE THE FIX 1 TO 5 STOPPED THE MACHINE.
 *
 *   cl -nologo -O2 xuwtest.c       (tools/apps64/a64.sh; A64_CPU=arm for the 32-bit port)
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#define NI __declspec(noinline)
#define A 0xE000000A
#define B 0xE000000B

static int bad;
static void say(const char *w, int n, int good) { printf("%s %d: %s\n", w, n, good ? "ok" : "WRONG"); if (!good) bad++; fflush(stdout); }
static jmp_buf *volatile where;
static volatile int fin, nB, good, once;

/* the same return address in neighbouring frames */
NI void rs(DWORD c) { RaiseException(c, 0, 0, 0); }
NI void jself(int n) { volatile char b[200]; b[0] = (char)n; if (n) jself(n - 1); else longjmp(*where, 1); b[1] = 1; }
NI void rself(int n) { volatile char b[64]; b[0] = (char)n; if (n) rself(n - 1); else rs(A); b[1] = 1; }
NI void fself(int n) { volatile char b[64]; b[0] = (char)n; __try { if (n) fself(n - 1); else rs(A); } __finally { fin++; } b[1] = 1; }

/* different functions, so that the number of frames is odd and even; the stack below is made dirty first, because the
   fault was a register taken from what lies there (x18, the TEB: what reads it then is GetLastError) */
NI void dirty(void) { volatile DWORD_PTR a[2400]; int i; for (i = 0; i < 2400; i++) a[i] = 0; }
NI void leaf(int lj) { if (lj) longjmp(*where, 1); rs(A); }
static void stop(int a, int b) { (void)a; (void)b; }
#define F(n, c) NI void f##n(int k, int lj) { volatile char b[32]; b[0] = 1; if (k) c(k - 1, lj); else leaf(lj); b[1] = 1; }
F(7, stop) F(6, f7) F(5, f6) F(4, f5) F(3, f4) F(2, f3) F(1, f2) F(0, f1)

/* an exception raised while the unwind of another is under way, and one raised by a filter */
NI int flt(DWORD c, int v, int want) { if (c == B) { nB++; if (v == want) good++; } return 0; }
NI void g1(void) { __try { rs(A); } __finally { fin++; rs(B); } }
NI void g2(void) { __try { g1(); } __except (GetExceptionCode() == A) { fin += 1000; } }
NI void g3(int k) { volatile int l = k * 7; __try { __try { __try { rs(A); } __finally { fin++; l++; rs(B); } } __except (flt(GetExceptionCode(), l, k * 7 + 1)) { fin += 1000; } } __finally { fin += 10; } }
NI void g4(int k) { volatile int m = k; __try { g3(k); } __except (GetExceptionCode() == A) { fin += 1000; } m++; }
NI void g5(void) { __try { rs(A); } __except (once++ ? 1 : (rs(B), 0)) { fin += 1; } }

static void Run(void)
{
    int i, e;
    for (i = 0; i < 6; i++) { jmp_buf l; where = &l; e = setjmp(l); if (e == 0) jself(i); say("long jump out of a function that called itself", i, e == 1); }
    for (i = 0; i < 6; i++) { e = 0; __try { rself(i); } __except (1) { e = GetExceptionCode() == A; } say("exception out of a function that called itself", i, e); }
    for (i = 0; i < 6; i++) { fin = 0; __try { fself(i); } __except (1) { } say("the same with termination handlers", i, fin == i + 1); }
    for (i = 0; i < 8; i++) { jmp_buf l; where = &l; dirty(); e = setjmp(l); if (e == 0) f0(i, 1); SetLastError(4711 + i); say("the TEB after a long jump over functions", i + 1, GetLastError() == (DWORD)(4711 + i)); }
    for (i = 0; i < 8; i++) { dirty(); __try { f0(i, 0); } __except (1) { } SetLastError(4711 + i); say("the TEB after an exception over functions", i + 1, GetLastError() == (DWORD)(4711 + i)); }
    fin = 0; __try { g2(); } __except (GetExceptionCode() == B) { fin += 100; } say("an exception raised in a termination handler", 1, fin == 101);
    fin = 0; __try { g4(6); } __except (GetExceptionCode() == B) { fin += 100; } say("each termination handler of its frame runs once", 1, fin == 111);
    say("the filter of its frame is asked once, with its locals", 1, nB == 1 && good == 1);
    fin = 0; __try { g5(); } __except (1) { fin += 100; } say("an exception raised in a filter", 1, fin == 1);
}

typedef struct { USHORT l, m; WCHAR *b; } US;
typedef struct { ULONG Length; HANDLE Root; US *Name; ULONG Attr; void *sd, *qos; } OA;
typedef long (*CALLON)(void *sp, DWORD_PTR *args, void *fn);

/* calls fn on the stack pointer sp with args in registers (and what sp points at for the rest); the real stack pointer is
   in a register that a service keeps */
#if defined(_M_ARM64)
#define REGS 8
static const DWORD Thunk[] = { 0xa9be7bfd, 0xa90153f3, 0x910003f3, 0xaa0003e9, 0xaa0103ea, 0xaa0203eb, 0xa9400540, 0xa9410d42,
    0xa9421544, 0xa9431d46, 0x9100013f, 0xd63f0160, 0x9100027f, 0xa94153f3, 0xa8c27bfd, 0xd65f03c0 };
#define ENTRY(p) (p)
#else
#define REGS 4
static const USHORT Thunk[] = { /* push {r4,r5,r11,lr}; mov r4,sp; mov r5,r0; mov r12,r2; ldm.w r1,{r0-r3}; mov sp,r5; blx r12;
                                   mov sp,r4; pop {r4,r5,r11,pc} */
    0xe92d, 0x4830, 0x466c, 0x4605, 0x4694, 0xe891, 0x000f, 0x46ad, 0x47e0, 0x46a5, 0xe8bd, 0x8830 };
#define ENTRY(p) ((void *)((DWORD_PTR)(p) | 1))
#endif

static int Stack(int k, int n)
{
    static WCHAR name[] = L"\\SystemRoot\\win.ini"; static US us; static OA oa; static DWORD_PTR iosb[2], room[512]; static HANDLE h;
    void *fn = (void *)GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtCreateFile"), *code = VirtualAlloc(NULL, 4096, MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    DWORD_PTR a[11], *sp = (DWORD_PTR *)(((DWORD_PTR)&room[256]) & ~(DWORD_PTR)15); long s = 0; int i;
    memcpy(code, Thunk, sizeof(Thunk)); FlushInstructionCache(GetCurrentProcess(), code, sizeof(Thunk));
    us.b = name; us.l = (USHORT)(wcslen(name) * 2); us.m = (USHORT)(us.l + 2); oa.Length = sizeof(oa); oa.Name = &us; oa.Attr = 0x40;
    a[0] = (DWORD_PTR)&h; a[1] = 0x80100080; a[2] = (DWORD_PTR)&oa; a[3] = (DWORD_PTR)iosb; a[4] = 0; a[5] = 0x80; a[6] = 7; a[7] = 1; a[8] = 0x60; a[9] = 0; a[10] = 0;
    for (i = REGS; i < 11; i++) sp[i - REGS] = a[i];
    switch (k) {
    case 1: sp = (DWORD_PTR *)((char *)VirtualAlloc(NULL, 0x10000, MEM_RESERVE, PAGE_NOACCESS) + 0x800); break;
    case 2: sp = (DWORD_PTR *)(LONG_PTR)(int)0x80801000; break;
    case 3: sp = NULL; break;
    case 4: sp = (DWORD_PTR *)((DWORD_PTR)-1 / 2 - 0xFFFF); break;
    case 5: sp = (DWORD_PTR *)(DWORD_PTR)-16; break;
    }
    printf("stack pointer %p: ", (void *)sp); fflush(stdout);
    for (i = 0; i < n; i++) { s = ((CALLON)ENTRY(code))(sp, a, fn); if (s == 0) CloseHandle(h); else if (k && s != (long)0xC0000005) break; }
    printf("status %08lx: %s\n", s, s == (k ? (long)0xC0000005 : 0) ? "ok" : "WRONG");
    return s != (k ? (long)0xC0000005 : 0);
}

int main(int argc, char **argv)
{
    if (argc > 2 && strcmp(argv[1], "stack") == 0) return Stack(atoi(argv[2]), argc > 3 ? atoi(argv[3]) : 1);
    Run();
    printf("xuwtest: %d wrong\n", bad);
    return bad;
}
