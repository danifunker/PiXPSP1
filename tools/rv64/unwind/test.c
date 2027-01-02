/*++

    test.c: a test of the exception handling of the RISC-V 64 run-time library (kernel/rtl/riscv64) and of
    the code and the unwind data clang makes for it (tools/a64unwind, for this processor). A UEFI program:

      1. captures its context in a chain of calls of different frame shapes (a frame over a page, a frame
         with a variable part, saved floating registers) and unwinds it with RtlLookupFunctionEntry and
         RtlVirtualUnwind, comparing each frame's return address with the one the frame recorded;
      2. raises exceptions through those frames into try/except and try/finally, and checks the order in
         which filters, termination handlers and the handler body run, and the registers afterwards.

      3. takes real page faults through the same path, and the interrupts of a timer set to random short
         times in a run of varied functions, unwinding each time from the interrupted instruction, in
         prologues and epilogues too, up to a caller whose registers are known.

    What the kernel gives the library is given here: the function table of the image, the stack limits of
    the thread, and the system services that end an unhandled exception. run.sh builds and runs it.

--*/

#include "ntrtlp.h"

static ULONG Failures;

//
// The serial port of QEMU's virt machine: the firmware's console turns interrupts on, which part 3 cannot have.
//

static void PutChar(char c)
{
    volatile UCHAR *Uart = (volatile UCHAR *)0x10000000;
    while (!(Uart[5] & 0x20)) ;
    Uart[0] = (UCHAR)c;
}

static void Put(const char *s)
{
    for (; *s; s++) { if (*s == '\n') PutChar('\r'); PutChar(*s); }
}

static void PutHex(const char *Name, ULONG64 v)
{
    char b[20];
    int i;
    Put(Name);
    for (i = 0; i < 16; i++) b[i] = "0123456789abcdef"[(v >> (60 - 4 * i)) & 15];
    b[16] = '\n'; b[17] = 0;
    Put(b);
}

static void Check(BOOLEAN Ok, const char *What)
{
    Put(Ok ? "  ok    " : "  FAIL  ");
    Put(What);
    Put("\n");
    if (!Ok) Failures += 1;
}

//
// What the kernel gives the run-time library.
//

ULONG NtGlobalFlag;
extern UCHAR __ImageBase;
static KTHREAD FakeThread;
static volatile ULONG64 Cause;
static volatile ULONG Faults;
int _fltused;
UNWIND_HISTORY_TABLE RtlpUnwindHistoryTable;
PKTHREAD KeGetCurrentThread(VOID) { return &FakeThread; }

static PRUNTIME_FUNCTION Table;
static ULONG TableSize, ImageSize;

static void InitFunctionTable(void)
{
    PUCHAR Nt = &__ImageBase + *(PULONG)(&__ImageBase + 0x3c);
    ImageSize = *(PULONG)(Nt + 24 + 56);
    Table = (PRUNTIME_FUNCTION)(&__ImageBase + *(PULONG)(Nt + 24 + 112 + 3 * 8));
    TableSize = *(PULONG)(Nt + 24 + 112 + 3 * 8 + 4);
}

PRUNTIME_FUNCTION RtlpLookupFunctionTable(PVOID ControlPc, PVOID *ImageBase, PULONG SizeOfTable)
{
    if ((PUCHAR)ControlPc < &__ImageBase || (PUCHAR)ControlPc >= &__ImageBase + ImageSize) return NULL;
    *ImageBase = &__ImageBase;
    *SizeOfTable = TableSize;
    return Table;
}

NTSTATUS ZwContinue(PCONTEXT Context, BOOLEAN TestAlert) { RtlRestoreContext(Context, NULL); return 0; }

NTSTATUS ZwRaiseException(IN PEXCEPTION_RECORD ExceptionRecord, IN PCONTEXT ContextRecord, IN BOOLEAN FirstChance)
{
    Put("  FAIL  an exception was not handled\n");
    PutHex("        code ", ExceptionRecord->ExceptionCode);
    PutHex("        pc - image ", ContextRecord->Pc - (ULONG64)&__ImageBase);
    PutHex("        sp   ", ContextRecord->Sp);
    PutHex("        cause ", Cause);
    PutHex("        faults ", Faults);
#ifdef CXX_TEST
    PutHex("        ra - image ", ContextRecord->Ra - (ULONG64)&__ImageBase); PutHex("        a0 - image ", ContextRecord->X[10] - (ULONG64)&__ImageBase); PutHex("        a1 - image ", ContextRecord->X[11] - (ULONG64)&__ImageBase);
    PutHex("        address ", ExceptionRecord->ExceptionInformation[0]); PutHex("        image ", (ULONG64)&__ImageBase);
#endif
    Put("RV64UNWIND: FAILED\n");
    for (;;) ;
}

ULONG RtlpLogExceptionHandler(IN PEXCEPTION_RECORD ExceptionRecord, IN PCONTEXT ContextRecord, IN ULONG_PTR ControlPc, IN PVOID HandlerData, IN ULONG Size) { return 0; }
VOID RtlpLogLastExceptionDisposition(IN ULONG LogIndex, IN EXCEPTION_DISPOSITION Disposition) { }
VOID KiDispatchException(VOID) { }
VOID KiExceptionDispatch(VOID) { }

__attribute__((no_builtin)) void *memcpy(void *d, const void *s, size_t n) { char *a = d; const char *b = s; while (n--) *a++ = *b++; return d; }
__attribute__((no_builtin)) void *memset(void *d, int c, size_t n) { char *a = d; while (n--) *a++ = (char)c; return d; }

//
// 1. The walk: Leaf <- Wide <- Variable <- Floating <- the test. Each records where it returns to.
//

#define DEPTH 4
static PVOID Returns[DEPTH];
static ULONG64 Walked[DEPTH + 1];
static ULONG WalkCount;
static volatile ULONG Sink;

__declspec(noinline) void Leaf(void)
{
    CONTEXT Context;
    ULONG64 ImageBase, Frame, ControlPc;
    PVOID Data;
    PRUNTIME_FUNCTION Entry;
    ULONG i;

    Returns[0] = __builtin_return_address(0);
    RtlCaptureContext(&Context);
    for (i = 0; i <= DEPTH; i++) {
        ControlPc = Context.Pc - ((Context.ContextFlags & CONTEXT_UNWOUND_TO_CALL) ? 2 : 0);
        Entry = RtlLookupFunctionEntry(ControlPc, &ImageBase, NULL);
        if (Entry == NULL) {
            Context.Pc = Context.Ra;
        } else {
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, ImageBase, ControlPc, Entry, &Context, &Data, &Frame, NULL);
        }
        Walked[i] = Context.Pc;
    }
    WalkCount = i;
}

__declspec(noinline) void Wide(ULONG n)
{
    volatile char Big[9000];                    // more than two pages: __chkstk and a large allocation
    Returns[1] = __builtin_return_address(0);
    Big[0] = (char)n; Big[8999] = (char)n;
    Leaf();
    Sink += Big[n % 9000];
}

__declspec(noinline) void Variable(ULONG n)
{
    volatile char *p = __builtin_alloca(64 + (n & 0xff0));   // a variable part: the frame pointer restores sp
    Returns[2] = __builtin_return_address(0);
    p[0] = 1;
    Wide(n);
    Sink += p[0];
}

__declspec(noinline) double Floating(double a, double b, ULONG n)
{
    double c = a * b, d = a + b, e = a - b, f = a / (b + 1.0);   // live across the call: d8 and up are saved
    Returns[3] = __builtin_return_address(0);
    Variable(n);
    return c + d + e + f;
}

//
// 2. Exceptions.
//

static char Order[32];
static ULONG OrderCount;
static void Mark(char c) { if (OrderCount < sizeof(Order) - 1) Order[OrderCount++] = c; }
static BOOLEAN OrderIs(const char *s) { ULONG i; for (i = 0; s[i]; i++) if (i >= OrderCount || Order[i] != s[i]) return FALSE; return i == OrderCount; }

__declspec(noinline) void Thrower(ULONG Code)
{
    volatile char Big[5000];
    Big[0] = 0;
    Mark('t');
    RtlRaiseStatus(Code);
    Mark('!');                                  // not continuable: never here
}

__declspec(noinline) void WithFinally(ULONG Code, ULONG n)
{
    volatile char *p = __builtin_alloca(32 + (n & 0xf0));
    p[0] = 0;
    __try {
        Mark('a');
        Thrower(Code);
        Mark('!');
    } __finally {
        Mark(AbnormalTermination() ? 'F' : 'f');
    }
}

static LONG Filter(PEXCEPTION_POINTERS Info, ULONG Want, char c)
{
    Mark(c);
    return Info->ExceptionRecord->ExceptionCode == Want ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH;
}

__declspec(noinline) ULONG64 Catcher(ULONG Code, ULONG64 Seed)
{
    // values kept in nonvolatile registers across the exception
    ULONG64 a = Seed * 3, b = Seed * 5, c = Seed * 7, d = Seed * 11, e = Seed * 13;
    double x = (double)Seed * 1.5, y = (double)Seed * 2.5;
    volatile ULONG Local = 0x1234;

    __try {
        __try {
            Mark('1');
            WithFinally(Code, (ULONG)Seed);
            Mark('!');
        } __except (Filter(GetExceptionInformation(), 0xdead0001, 'i')) {
            Mark('I');                          // the inner handler takes only its own code
        }
    } __except (Filter(GetExceptionInformation(), 0xdead0002, 'o')) {
        Mark('O');
    }
    Mark('z');
    Check(Local == 0x1234, "a local of the establisher after the exception");
    return a + b + c + d + e + (ULONG64)(x + y);
}

__declspec(noinline) ULONG Continued(void)
{
    // a continuable exception that the filter dismisses
    EXCEPTION_RECORD Record;
    volatile ULONG After = 0;
    __try {
        Record.ExceptionCode = 0xdead0003; Record.ExceptionFlags = 0; Record.ExceptionRecord = NULL;
        Record.NumberParameters = 0;
        RtlRaiseException(&Record);
        After = 1;
    } __except (Mark('c'), EXCEPTION_CONTINUE_EXECUTION) {
        Mark('!');
    }
    return After;
}

//
// Exceptions through a function that called itself (the same control PC in neighbouring frames), and an exception
// raised while another is being unwound: tools/tests/xuwtest.c has the same cases for a running system.
//

__declspec(noinline) void Raise(ULONG Code)
{
    EXCEPTION_RECORD Record;
    Record.ExceptionCode = Code; Record.ExceptionFlags = 0; Record.ExceptionRecord = NULL; Record.NumberParameters = 0;
    RtlRaiseException(&Record);
}

__declspec(noinline) void Itself(ULONG n)
{
    volatile char b[64];
    b[0] = (char)n;
    if (n) Itself(n - 1); else Raise(0xdead000a);
    b[1] = 1;
}

__declspec(noinline) void ItselfFinally(ULONG n)
{
    volatile char b[64];
    b[0] = (char)n;
    __try { if (n) ItselfFinally(n - 1); else Raise(0xdead000a); } __finally { Mark('F'); }
    b[1] = 1;
}

__declspec(noinline) void Collide(ULONG n)
{
    volatile ULONG Local = n * 7;
    __try {
        __try {
            __try { Raise(0xdead000a); } __finally { Mark('1'); Local += 1; Raise(0xdead000b); }
        } __except (Mark(GetExceptionCode() == 0xdead000a ? 'a' : Local == n * 7 + 1 ? 'b' : '?'), EXCEPTION_CONTINUE_SEARCH) {
            Mark('!');
        }
    } __finally {
        Mark('2');
    }
}

__declspec(noinline) void CollideOuter(ULONG n)
{
    volatile ULONG m = n;
    __try { Collide(n); } __except (GetExceptionCode() == 0xdead000a) { Mark('!'); }
    m++;
}

//
// 3. Interrupts and faults.
//

extern void Root(PVOID Routine, ULONG Argument);
extern UCHAR RootReturn;
extern ULONG64 RootSp, RootBad;
extern void TrapEntry(void);

static DECLSPEC_ALIGN(16) UCHAR TrapStack[0x8000];
static volatile ULONG Ticks, TicksWalked, BadWalks, InProlog;
static ULONG64 BadPc[16];
static ULONG BadKinds;
static volatile ULONG64 Random = 88172645463325252ull;
static volatile BOOLEAN Expect;
static EXCEPTION_RECORD FaultRecord;
static ULONG64 Next(void) { ULONG64 x = Random; x ^= x << 13; x ^= x >> 7; x ^= x << 17; return Random = x; }

// The timer of the Sstc extension: interrupt when time reaches it.
static void SetTimer(ULONG64 When) { __asm__ volatile ("csrw 0x14d, %0" : : "r" (When)); }

static BOOLEAN WalkToRoot(PCONTEXT Start)
{
    CONTEXT Context;
    ULONG64 ImageBase, Frame, ControlPc;
    PVOID Data;
    PRUNTIME_FUNCTION Entry;
    ULONG i, n;

    Context = *Start;
    for (i = 0; i < 40; i++) {
        if (Context.Pc == (ULONG64)&RootReturn && (Context.ContextFlags & CONTEXT_UNWOUND_TO_CALL)) {
            if (Context.Sp != RootSp) return FALSE;
            for (n = 0; n < 12; n++) {
                if (Context.X[n < 2 ? 8 + n : 16 + n] != 0x5a0000 + n) return FALSE;
#if defined(__riscv_float_abi_double)
                if (Context.F[n < 2 ? 8 + n : 16 + n] != 0xfa0000 + n) return FALSE;
#endif
            }
            return TRUE;
        }
        ControlPc = Context.Pc - ((Context.ContextFlags & CONTEXT_UNWOUND_TO_CALL) ? 2 : 0);
        Entry = RtlLookupFunctionEntry(ControlPc, &ImageBase, NULL);
        if (Entry == NULL) {
            Context.Pc = Context.Ra;
            Context.ContextFlags |= CONTEXT_UNWOUND_TO_CALL;
        } else {
            if (i == 0 && ControlPc - ImageBase - Entry->BeginAddress < 16) InProlog += 1;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, ImageBase, ControlPc, Entry, &Context, &Data, &Frame, NULL);
        }
        if (Context.Pc == 0) return FALSE;
    }
    return FALSE;
}

static void Interrupted(void);
static ULONG64 FakeTeb[4];          // what __chkstk reads in user mode: the lowest page of the stack

static BOOLEAN InRoot(ULONG64 Pc)   // (or after it: an interrupt before they are turned off)
{
    ULONG64 ImageBase;
    PRUNTIME_FUNCTION Entry = RtlLookupFunctionEntry(Pc, &ImageBase, NULL), Own = RtlLookupFunctionEntry((ULONG64)&RootReturn, &ImageBase, NULL);
    return Entry == Own || Entry == RtlLookupFunctionEntry((ULONG64)&Interrupted, &ImageBase, NULL);
}

// FaultContinue (testa.s) is where a fault goes on: on the stack of the faulting code, whose whole state is a
// context record at the top of it, which the unwind codes of the function name.
extern void FaultContinue(void);
void FaultDispatch(PCONTEXT Context)
{
    if (RtlDispatchException(&FaultRecord, Context) == FALSE) ZwRaiseException(&FaultRecord, Context, FALSE);
    RtlRestoreContext(Context, NULL);
}

void TrapHandler(PCONTEXT Context, ULONG64 Scause, ULONG64 Stval)
{
    if (Scause >> 63) {
        if ((Scause & 0xff) != 5) { Cause = Scause; for (;;) ; }
        Ticks += 1;
        if (!InRoot(Context->Pc)) {
            TicksWalked += 1;
            if (!WalkToRoot(Context)) { ULONG i; BadWalks += 1; for (i = 0; i < BadKinds && BadPc[i] != Context->Pc; i++) { } if (i == BadKinds && i < 16) BadPc[BadKinds++] = Context->Pc; }
        }
        SetTimer(__riscv_read_csr(time) + 1 + Next() % 23);
        return;
    }
    if (!Expect) {
        Put("  FAIL  a fault that is not the test's\n");
        PutHex("        cause ", Scause); PutHex("        pc - image ", Context->Pc - (ULONG64)&__ImageBase);
        PutHex("        address ", Stval); PutHex("        sp ", Context->Sp); PutHex("        ra - image ", Context->Ra - (ULONG64)&__ImageBase);
        Put("RV64UNWIND: FAILED\n");
        for (;;) ;
    }
    Faults += 1;
    Cause = Scause;
    if (Faults > 1) Expect = FALSE;
    FaultRecord.ExceptionCode = STATUS_ACCESS_VIOLATION; FaultRecord.ExceptionFlags = 0; FaultRecord.ExceptionRecord = NULL;
    FaultRecord.ExceptionAddress = (PVOID)Context->Pc; FaultRecord.NumberParameters = 1; FaultRecord.ExceptionInformation[0] = Stval;
    *(PCONTEXT)((Context->Sp - sizeof(CONTEXT)) & ~15ull) = *Context;
    Context->Pc = (ULONG64)&FaultContinue;
    Context->Sp = (Context->Sp - sizeof(CONTEXT)) & ~15ull;
}

__declspec(noinline) ULONG64 Fault(ULONG64 Seed, ULONG64 Address)
{
    ULONG64 a = Seed * 3, b = Seed * 5, c = Seed * 7;
    double x = (double)Seed * 0.5;
    volatile ULONG Where = 0;
    __try {
        __try {
            Where = 1;
            Sink = *(volatile ULONG *)Address;
            Where = 2;
        } __finally {
            Mark(AbnormalTermination() ? 'F' : 'f');
        }
    } __except (Filter(GetExceptionInformation(), (ULONG)STATUS_ACCESS_VIOLATION, 'v')) {
        Mark('V');
    }
    return a + b + c + (ULONG64)x + Where;
}

// Functions of varied frames: leaves with a frame, many registers, large frames, a variable part, homes.
__declspec(noinline) ULONG64 Vararg(ULONG n, ...)
{
    __builtin_va_list ap; ULONG64 t = 0; ULONG i;
    __builtin_va_start(ap, n);
    for (i = 0; i < n; i++) t += __builtin_va_arg(ap, ULONG64);
    __builtin_va_end(ap);
    return t;
}
__declspec(noinline) double Floats(double a, double b, double c, double d, ULONG n)
{
    double e = a + b, f = b + c, g = c + d, h = d + a;
    if (n) return Floats(b, c, d, a, n - 1) + e * f + g * h;
    return e + f + g + h;
}
__declspec(noinline) ULONG64 Small(ULONG64 a) { volatile ULONG64 x[2]; x[0] = a; return x[0] + 1; }
__declspec(noinline) ULONG64 Many(ULONG64 a, ULONG64 b, ULONG64 c, ULONG64 d, ULONG64 e, ULONG64 f, ULONG64 g, ULONG64 h)
{
    ULONG64 i = a ^ b, j = c ^ d, k = e ^ f, l = g ^ h;
    i += Small(j); j += Small(k); k += Small(l); l += Small(i);
    return a + b + c + d + e + f + g + h + i + j + k + l;
}
__declspec(noinline) ULONG64 Medium(ULONG64 a) { volatile UCHAR x[700]; x[a % 700] = 1; return Small(a) + x[a % 700]; }
__declspec(noinline) ULONG64 Middle(ULONG64 a) { volatile UCHAR x[3000]; x[a % 3000] = 1; return Small(a) + x[a % 3000]; }
__declspec(noinline) ULONG64 Large(ULONG64 a) { volatile UCHAR x[20000]; x[a % 20000] = 1; return Small(a) + x[a % 20000]; }
__declspec(noinline) ULONG64 LargeLeaf(ULONG64 a) { volatile UCHAR x[9000]; x[a % 9000] = 1; return a + x[a % 9000]; }
__declspec(noinline) ULONG64 Dynamic(ULONG64 a) { volatile UCHAR *p = __builtin_alloca(16 + a % 300); p[0] = (UCHAR)a; return Many(a, 1, 2, 3, 4, 5, 6, 7) + p[0]; }
__declspec(noinline) ULONG64 Aligned(ULONG64 a) { DECLSPEC_ALIGN(64) volatile ULONG64 x[8]; x[a & 7] = a; return Small(a) + x[a & 7] + ((ULONG64)x & 63); }
__declspec(noinline) ULONG64 Exits(ULONG64 a) { if (a & 1) return Small(a) + 1; if (a & 2) return Medium(a) + 2; if (a & 4) { Small(a); return 3; } return Many(a, a, a, a, a, a, a, a); }
__declspec(noinline) ULONG64 Tried(ULONG64 a)
{
    volatile ULONG64 r = a;
    __try { r += Small(a); } __finally { r += 1; }
    return r;
}

void Workload(ULONG n)
{
    ULONG i;
    for (i = 0; i < n; i++) {
        Sink += (ULONG)(Vararg(3, (ULONG64)i, 2ull, 3ull) + Many(i, 1, 2, 3, 4, 5, 6, 7) + Medium(i) + Middle(i) + Large(i) + LargeLeaf(i));
        Sink += (ULONG)(Dynamic(i) + Aligned(i) + Exits(i) + Exits(i + 1) + Exits(i + 2) + Exits(i + 4) + Tried(i) + (ULONG64)Floats(1, 2, 3, 4, 2));
    }
}

#ifdef CXX_TEST
// The test of C++ exceptions, tools/rv64/cxxeh, in the place of this one: with this trap handler, and a stack of its
// own depth.
extern ULONG CxxTest(void);
void CxxPut(const char *s) { Put(s); }
void CxxFaultNext(void) { Expect = TRUE; Faults = 0; }
#endif

__declspec(noinline) static void Interrupted(void)
{
    ULONG64 OldStvec, OldScratch, OldSie, OldStatus, OldTimer, v;

    OldStatus = __riscv_clear_csr(sstatus, 2);
    OldStvec = __riscv_read_csr(stvec); OldScratch = __riscv_read_csr(sscratch); OldSie = __riscv_read_csr(sie);
    __asm__ volatile ("csrr %0, 0x14d" : "=r" (OldTimer));
    __riscv_write_csr(sie, 0);              // (the firmware's console turns interrupts on again)
    __riscv_write_csr(stvec, TrapEntry);
    __riscv_write_csr(sscratch, &TrapStack[sizeof(TrapStack)]);

#ifdef CXX_TEST
    Failures += CxxTest();
    goto Done;
#endif

    Put("5. page faults\n");
    Expect = TRUE;
    OrderCount = 0;
    v = Fault(1000, 0x7fffff00000);
    Expect = FALSE;
    Order[OrderCount] = 0; Put("        order "); Put(Order); Put("\n");
    Check(Faults == 1 && OrderIs("vFV"), "the filter, the termination handler, the handler");
    Check(v == 1000 * 15 + 500 + 1, "nonvolatile registers and a local after the fault");

    Put("6. interrupts at random instructions\n");
    Root(Workload, 1);
    Check(RootBad == 0, "the registers of the caller without interrupts");
    __riscv_write_csr(sie, 1 << 5);
    SetTimer(__riscv_read_csr(time) + 50);
    __riscv_set_csr(sstatus, 2);
    Root(Workload, WORK);
    __riscv_clear_csr(sstatus, 2);
    SetTimer(OldTimer);
    PutHex("        interrupts      ", Ticks); PutHex("        walks           ", TicksWalked); PutHex("        in a prologue   ", InProlog);
    Check(RootBad == 0, "the registers of the caller with interrupts");
    Check(TicksWalked > 2000, "enough interrupts for the test to mean something");
    Check(BadWalks == 0, "every walk reached the caller, with its registers");
    if (BadWalks) { PutHex("        bad walks       ", BadWalks); while (BadKinds != 0) PutHex("        at image offset ", BadPc[--BadKinds] - (ULONG64)&__ImageBase); }

#ifdef CXX_TEST
Done:
#endif
    __riscv_write_csr(sie, OldSie); __riscv_write_csr(sscratch, OldScratch); __riscv_write_csr(stvec, OldStvec);
    __riscv_write_csr(sstatus, OldStatus);
}

__declspec(noinline) static void Test(void)
{
    ULONG64 Sp, v;
    ULONG i;
    double r;
    BOOLEAN Ok;

    Put("RV64UNWIND: start\n");

    // the stack limits of the "thread"
    Sp = (ULONG64)__builtin_frame_address(0);
    FakeThread.StackLimit = (PVOID)(Sp - 0x10000);
    FakeThread.StackBase = (PVOID)(Sp + 0x10000);

    InitFunctionTable();
#ifdef CXX_TEST
    goto Interrupts;
#endif
    Put("1. virtual unwind\n");
    r = Floating(3.0, 4.0, 0x123);
    Check(r == 12.0 + 7.0 - 1.0 + 0.6, "floating registers across the calls");
    Check(WalkCount == DEPTH + 1, "the walk ran");
    for (i = 0; i < DEPTH; i++) {
        Ok = (BOOLEAN)(Walked[i] == (ULONG64)Returns[i]);
        Check(Ok, i == 0 ? "out of the leaf" : i == 1 ? "out of the frame over a page" :
                  i == 2 ? "out of the frame with a variable part" : "out of the frame with floating registers");
        if (!Ok) { PutHex("        walked   ", Walked[i]); PutHex("        recorded ", (ULONG64)Returns[i]); }
    }

    Put("2. exception to the outer handler\n");
    OrderCount = 0;
    v = Catcher(0xdead0002, 1000);
    Order[OrderCount] = 0; Put("        order "); Put(Order); Put("\n");
    Check(OrderIs("1atioFOz"), "filters, then the termination handler, then the handler");
    Check(v == 1000 * (3 + 5 + 7 + 11 + 13) + 4000, "nonvolatile registers after the unwind");

    Put("3. exception to the inner handler\n");
    OrderCount = 0;
    v = Catcher(0xdead0001, 7);
    Order[OrderCount] = 0; Put("        order "); Put(Order); Put("\n");
    Check(OrderIs("1atiFIz"), "the inner filter takes it");
    Check(v == 7 * (3 + 5 + 7 + 11 + 13) + 28, "nonvolatile registers after the unwind");

    Put("4. exception dismissed by the filter\n");
    OrderCount = 0;
    i = Continued();
    Check(i == 1 && OrderIs("c"), "execution continued after the raise");

    Put("   exceptions out of a function that called itself\n");
    for (i = 0; i < 6; i++) {
        OrderCount = 0;
        __try { Itself(i); } __except (GetExceptionCode() == 0xdead000a) { Mark('O'); }
        Ok = OrderIs("O");
        OrderCount = 0;
        __try { ItselfFinally(i); } __except (GetExceptionCode() == 0xdead000a) { Mark('O'); }
        Check(Ok && OrderCount == i + 2 && Order[0] == 'F' && Order[i] == 'F' && Order[i + 1] == 'O', "without and with termination handlers");
    }

    Put("   an exception raised while another is unwound\n");
    OrderCount = 0;
    __try { CollideOuter(6); } __except (GetExceptionCode() == 0xdead000b) { Mark('O'); }
    Order[OrderCount] = 0; Put("        order "); Put(Order); Put("\n");
    Check(OrderIs("a1b2O"), "each handler once, with the locals of its frame");

#ifdef CXX_TEST
Interrupts:
#endif
    Interrupted();

    Put(Failures == 0 ? "RV64UNWIND: PASSED\n" : "RV64UNWIND: FAILED\n");
    for (;;) ;
}

// The firmware's interrupts are off and tp is a thread environment block all through the test.
ULONG64 EfiMain(void *Image, void *SystemTable)
{
    ULONG64 OldTp, OldStatus = __riscv_clear_csr(sstatus, 2);

    __asm__ volatile ("mv %0, tp" : "=r" (OldTp));
    FakeTeb[2] = ((ULONG64)__builtin_frame_address(0) & ~0xfffull) - 0x1000;
    __asm__ volatile ("mv tp, %0" : : "r" (FakeTeb));
    Test();
    __asm__ volatile ("mv tp, %0" : : "r" (OldTp));
    __riscv_write_csr(sstatus, OldStatus);
    return 0;
}
