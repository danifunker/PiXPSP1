/*++

    test.c: a test of the assembler routines of the RISC-V 64 run-time library, as the build made them (the
    objects in ntosrtl.lib): memory (movemem.s) against the plainest C there is, for all alignments of both
    blocks and overlapping ones, and the sequenced lists (slist.s) from one processor and from four that
    pop and push on one list at once. A UEFI program; run.sh builds and runs it.

--*/

typedef unsigned char UCHAR;
typedef unsigned int ULONG;
typedef unsigned long long ULONG64;
typedef struct _ENTRY { struct _ENTRY *Next; ULONG64 Owner; } __declspec(align(16)) ENTRY;
typedef struct __declspec(align(16)) { volatile ULONG64 Header, Region; } SLIST;

void RtlMoveMemory(void *, const void *, ULONG64);
void RtlFillMemory(void *, ULONG64, UCHAR);
void RtlZeroMemory(void *, ULONG64);
void RtlFillMemoryUlong(void *, ULONG64, ULONG);
void RtlFillMemoryUlonglong(void *, ULONG64, ULONG64);
ULONG64 RtlCompareMemory(const void *, const void *, ULONG64);
ENTRY *ExpInterlockedPopEntrySList(SLIST *);
ENTRY *ExpInterlockedPushEntrySList(SLIST *, ENTRY *);
ENTRY *ExpInterlockedFlushSList(SLIST *);
ENTRY *InterlockedPushListSList(SLIST *, ENTRY *, ENTRY *, ULONG);
ENTRY *FirstEntrySList(SLIST *);

static ULONG Failures;
static void PutChar(char c) { volatile UCHAR *u = (volatile UCHAR *)0x10000000; while (!(u[5] & 0x20)) ; u[0] = (UCHAR)c; }
static void Put(const char *s) { for (; *s; s++) { if (*s == '\n') PutChar('\r'); PutChar(*s); } }
static void PutNumber(ULONG64 v) { char b[21]; int i = 20; b[20] = 0; do b[--i] = '0' + v % 10; while (v /= 10); Put(b + i); }
static void Check(int Ok, const char *What) { Put(Ok ? "  ok    " : "  FAIL  "); Put(What); Put("\n"); if (!Ok) Failures++; }

#define SPACE 512
static UCHAR Mine[SPACE], Theirs[SPACE], Other[SPACE];
static ULONG64 Seed = 1;
static ULONG Random(void) { Seed = Seed * 6364136223846793005ull + 1442695040888963407ull; return (ULONG)(Seed >> 33); }
static void Same(void) { volatile UCHAR *m = Mine, *t = Theirs; int i; for (i = 0; i < SPACE; i++) m[i] = t[i] = (UCHAR)Random(); }
static int Equal(void) { volatile UCHAR *m = Mine, *t = Theirs; int i; for (i = 0; i < SPACE; i++) if (m[i] != t[i]) return 0; return 1; }

static void Memory(void)
{
    static const ULONG Length[] = { 0,1,2,3,7,8,9,15,16,17,23,24,31,32,33,40,47,48,63,64,65,71,95,127,128,130 };
    ULONG n, d, s, i, l, Bad = 0, BadDown = 0, BadFill = 0, BadCompare = 0, Runs = 0;
    for (n = 0; n < sizeof(Length) / sizeof(Length[0]); n++) for (d = 0; d < 8; d++) for (s = 0; s < 48; s++) {
        volatile UCHAR *t = Theirs;
        l = Length[n]; Runs++;
        // blocks apart
        Same(); for (i = 0; i < SPACE; i++) ((volatile UCHAR *)Other)[i] = (UCHAR)Random();
        RtlMoveMemory(Mine + 64 + d, Other + 64 + s, l); for (i = 0; i < l; i++) t[64 + d + i] = Other[64 + s + i];
        if (!Equal()) Bad++;
        // the same one, the destination s bytes above the source, and below it
        Same(); RtlMoveMemory(Mine + 64 + d + s, Mine + 64 + d, l); for (i = l; i-- > 0;) t[64 + d + s + i] = t[64 + d + i];
        if (!Equal()) BadDown++;
        Same(); RtlMoveMemory(Mine + 64 + d, Mine + 64 + d + s, l); for (i = 0; i < l; i++) t[64 + d + i] = t[64 + d + s + i];
        if (!Equal()) Bad++;
        if (s < 8) {
            Same(); RtlFillMemory(Mine + 64 + d, l, (UCHAR)(0xa5 + s)); for (i = 0; i < l; i++) t[64 + d + i] = (UCHAR)(0xa5 + s);
            if (!Equal()) BadFill++;
            Same(); RtlZeroMemory(Mine + 64 + d, l); for (i = 0; i < l; i++) t[64 + d + i] = 0;
            if (!Equal()) BadFill++;
            // equal blocks, then one byte different
            for (i = 0; i < l; i++) ((volatile UCHAR *)Mine)[64 + d + i] = ((volatile UCHAR *)Other)[64 + s + i];
            if (RtlCompareMemory(Mine + 64 + d, Other + 64 + s, l) != l) BadCompare++;
            if (l) { i = Random() % l; ((volatile UCHAR *)Mine)[64 + d + i] ^= 0x80; if (RtlCompareMemory(Mine + 64 + d, Other + 64 + s, l) != i) BadCompare++; }
        }
    }
    PutNumber(Runs); Put(" cases of each\n");
    Check(Bad == 0, "RtlMoveMemory, apart and downwards"); Check(BadDown == 0, "RtlMoveMemory, upwards over itself");
    Check(BadFill == 0, "RtlFillMemory and RtlZeroMemory"); Check(BadCompare == 0, "RtlCompareMemory");
    Same(); RtlFillMemoryUlong(Mine + 64, 27, 0x12345678); for (i = 0; i < 6; i++) ((volatile ULONG *)(Theirs + 64))[i] = 0x12345678; Check(Equal(), "RtlFillMemoryUlong");
    Same(); RtlFillMemoryUlonglong(Mine + 64, 31, 0x123456789abcdef0ull); for (i = 0; i < 3; i++) ((volatile ULONG64 *)(Theirs + 64))[i] = 0x123456789abcdef0ull; Check(Equal(), "RtlFillMemoryUlonglong");
}

//
// The lists. Four processors take entries of one list, put their number in them, look whether it is still there,
// and put them back. An entry two of them have at once is seen by its number.
//

#define ENTRIES 6
#define TURNS 200000
static SLIST List;
static ENTRY Entry[ENTRIES];
static volatile ULONG64 Started, Finished, Wrong, Empty;
static UCHAR Stack[4][8192];

void Turns(ULONG64 Me)
{
    ULONG i, k; ENTRY *e, *f;
    _InterlockedIncrement64((volatile long long *)&Started);
    for (i = 0; i < 2000000 && Started < 4; i++) __asm__ volatile ("nop");
    for (i = 0; i < TURNS; i++) {
        e = ExpInterlockedPopEntrySList(&List);
        if (!e) { _InterlockedIncrement64((volatile long long *)&Empty); continue; }
        if (_InterlockedExchange64((volatile long long *)&e->Owner, Me + 1)) _InterlockedIncrement64((volatile long long *)&Wrong);
        f = (i & 3) ? 0 : ExpInterlockedPopEntrySList(&List);
        for (k = 0; k < (i & 7); k++) __asm__ volatile ("nop");
        if (f) { if (_InterlockedExchange64((volatile long long *)&f->Owner, 0)) _InterlockedIncrement64((volatile long long *)&Wrong); }
        if (_InterlockedExchange64((volatile long long *)&e->Owner, 0) != (long long)Me + 1) _InterlockedIncrement64((volatile long long *)&Wrong);
        if (f) { e->Next = f; InterlockedPushListSList(&List, e, f, 2); } else ExpInterlockedPushEntrySList(&List, e);
    }
    _InterlockedIncrement64((volatile long long *)&Finished);
}

static long Sbi(ULONG64 Extension, ULONG64 Function, ULONG64 A, ULONG64 B, ULONG64 C)
{
    register ULONG64 a0 __asm__("a0") = A, a1 __asm__("a1") = B, a2 __asm__("a2") = C, a6 __asm__("a6") = Function, a7 __asm__("a7") = Extension;
    __asm__ volatile ("ecall" : "+r"(a0), "+r"(a1) : "r"(a2), "r"(a6), "r"(a7) : "memory"); return (int)a0;
}
// (a processor starts without page tables, where the firmware's addresses are the physical ones, with the argument in a1)
void Second(void);
__asm__(".text\n.p2align 2\n.globl Second\nSecond:\n  ld sp, 0(a1)\n  li t0, 0x6000\n  csrs sstatus, t0\n  ld a0, 8(a1)\n  call Turns\n1: wfi\n  j 1b\n");

static void Lists(void)
{
    ULONG64 i, n, Hart, Running = 0; ENTRY *e; static ULONG64 Argument[4][2];
    ExpInterlockedPushEntrySList(&List, &Entry[0]);
    Check(FirstEntrySList(&List) == &Entry[0] && (List.Header & 0xffff) == 1, "push on an empty list");
    Check(ExpInterlockedPushEntrySList(&List, &Entry[1]) == &Entry[0] && Entry[1].Next == &Entry[0], "push returns the old first");
    Check(ExpInterlockedPopEntrySList(&List) == &Entry[1] && (List.Header & 0xffff) == 1, "pop"); ExpInterlockedPopEntrySList(&List);
    Check(ExpInterlockedPopEntrySList(&List) == 0 && (List.Header & 0xffff) == 0 && !FirstEntrySList(&List), "pop on an empty list");
    Entry[2].Next = &Entry[3]; InterlockedPushListSList(&List, &Entry[2], &Entry[3], 2);
    Check((List.Header & 0xffff) == 2 && ExpInterlockedFlushSList(&List) == &Entry[2] && Entry[2].Next == &Entry[3] && Entry[3].Next == 0 && (List.Header & 0xffff) == 0, "push of a list, and flush");
    // (an address of kernel mode: only the header is used)
    List.Header = (0xffffffd612345670ull << 21) | 1; Check((ULONG64)FirstEntrySList(&List) == 0xffffffd612345670ull, "an address of the system half");
    List.Header = 0x1ffffff; List.Header &= ~0xffffull; for (i = 0; i < ENTRIES; i++) ExpInterlockedPushEntrySList(&List, &Entry[i]);
    Check((List.Header & 0xffff) == ENTRIES && ((List.Header >> 16) & 0x1ff) == (0x1ff + ENTRIES) % 512, "the sequence number wraps");
    for (Hart = 0; Hart < 4 && Running < 3; Hart++) {
        Argument[Running][0] = (ULONG64)Stack[Running] + 8192; Argument[Running][1] = Running + 1;
        if (Sbi(0x48534d, 0, Hart, (ULONG64)Second, (ULONG64)Argument[Running]) == 0) Running++;       // (the one that runs says no)
    }
    Check(Running == 3, "three more processors start"); Turns(0);
    for (i = 0; i < 20000000000ull && Finished < Running + 1; i++) __asm__ volatile ("nop");
    for (n = 0; (e = ExpInterlockedPopEntrySList(&List)) != 0 && n < 100; n++) ;
    PutNumber((Running + 1) * TURNS); Put(" turns, "); PutNumber(Empty); Put(" on an empty list, entries afterwards: "); PutNumber(n); Put("\n");
    Check(Finished == Running + 1 && Wrong == 0 && n == ENTRIES, "four processors on one list");
}

ULONG64 EfiMain(void *Image, void *System)
{
    __asm__ volatile ("csrci sstatus, 2");
    Put("RV64RTL: start\n"); Memory(); Lists();
    Put(Failures ? "RV64RTL: FAILED\n" : "RV64RTL: PASSED\n"); for (;;) __asm__ volatile ("wfi");
}
