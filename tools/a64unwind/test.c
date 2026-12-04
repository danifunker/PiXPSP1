/*++

    test.c: a test of the ARM64 run-time library's exception handling (kernel/rtl/arm64) before there is
    a kernel to run it in. A UEFI program that links the kernel's ntosrtl.lib as it is built and, in QEMU:

      1. captures its context in a chain of calls of different frame shapes (a frame over a page, a frame
         with a variable part, saved floating registers) and unwinds it with RtlLookupFunctionEntry and
         RtlVirtualUnwind, comparing each frame's return address with the one the frame recorded;
      2. raises exceptions through those frames into try/except and try/finally, and checks the order in
         which filters, termination handlers and the handler body run, and the registers afterwards.

    What the kernel gives the library is given here: the function table of the image, the stack limits of
    the thread, and the system services that end an unhandled exception. run.sh builds and runs it.

--*/

#include "ntrtlp.h"

typedef struct _EFI_OUT { void *Reset; ULONG64 (*OutputString)(struct _EFI_OUT *, const WCHAR *); } EFI_OUT;
typedef struct _EFI_ST { ULONG64 Sig; ULONG Rev, HdrSize, Crc, Res; WCHAR *Vendor; ULONG FwRev; void *ConInH; void *ConIn; void *ConOutH; EFI_OUT *ConOut; } EFI_ST;

static EFI_ST *St;
static ULONG Failures;

static void Put(const char *s)
{
    WCHAR b[2];
    b[1] = 0;
    for (; *s; s++) {
        if (*s == '\n') { b[0] = L'\r'; St->ConOut->OutputString(St->ConOut, b); }
        b[0] = (WCHAR)*s;
        St->ConOut->OutputString(St->ConOut, b);
    }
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
extern IMAGE_DOS_HEADER __ImageBase;
static KTHREAD FakeThread;

//
// The function table of the image, where the kernel keeps those of its loaded modules: the lookup of
// the library (lookup.c) is the kernel's own.
//

INVERTED_FUNCTION_TABLE PsInvertedFunctionTable;
LIST_ENTRY PsLoadedModuleList = { &PsLoadedModuleList, &PsLoadedModuleList };
KSPIN_LOCK PsLoadedModuleSpinLock;
PVOID MmHighestUserAddress = (PVOID)0x7ffffff0000;
ULONG64 MmUserProbeAddress = 0x7ffffff0000;
int _fltused;

KIRQL KeGetCurrentIrql(VOID) { return DISPATCH_LEVEL; }
KIRQL KeRaiseIrqlToDpcLevel(VOID) { return DISPATCH_LEVEL; }
VOID KeLowerIrql(IN KIRQL NewIrql) { }
VOID ExRaiseDatatypeMisalignment(VOID) { for (;;) ; }

static void InitFunctionTable(void)
{
    PIMAGE_NT_HEADERS Nt = (PIMAGE_NT_HEADERS)((PUCHAR)&__ImageBase + __ImageBase.e_lfanew);
    PIMAGE_DATA_DIRECTORY Dir = &Nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
    PsInvertedFunctionTable.CurrentSize = 1;
    PsInvertedFunctionTable.MaximumSize = MAXIMUM_INVERTED_FUNCTION_TABLE_SIZE;
    PsInvertedFunctionTable.TableEntry[0].FunctionTable = (PRUNTIME_FUNCTION)((PUCHAR)&__ImageBase + Dir->VirtualAddress);
    PsInvertedFunctionTable.TableEntry[0].ImageBase = &__ImageBase;
    PsInvertedFunctionTable.TableEntry[0].SizeOfImage = Nt->OptionalHeader.SizeOfImage;
    PsInvertedFunctionTable.TableEntry[0].SizeOfTable = Dir->Size;
}

NTSTATUS ZwRaiseException(IN PEXCEPTION_RECORD ExceptionRecord, IN PCONTEXT ContextRecord, IN BOOLEAN FirstChance)
{
    Put("  FAIL  an exception was not handled\n");
    PutHex("        code ", ExceptionRecord->ExceptionCode);
    PutHex("        pc   ", ContextRecord->Pc);
    Put("A64UNWIND: FAILED\n");
    for (;;) ;
}

ULONG RtlpLogExceptionHandler(IN PEXCEPTION_RECORD ExceptionRecord, IN PCONTEXT ContextRecord, IN ULONG_PTR ControlPc, IN PVOID HandlerData, IN ULONG Size) { return 0; }
VOID RtlpLogLastExceptionDisposition(IN ULONG LogIndex, IN EXCEPTION_DISPOSITION Disposition) { }
VOID KiDispatchException(VOID) { }
VOID KiExceptionDispatch(VOID) { }

#pragma function(memcpy, memset)
#pragma optimize("", off)
void *memcpy(void *d, const void *s, size_t n) { char *a = d; const char *b = s; while (n--) *a++ = *b++; return d; }
void *memset(void *d, int c, size_t n) { char *a = d; while (n--) *a++ = (char)c; return d; }
#pragma optimize("", on)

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

    Returns[0] = _ReturnAddress();
    RtlCaptureContext(&Context);
    for (i = 0; i <= DEPTH; i++) {
        ControlPc = Context.Pc - ((Context.ContextFlags & CONTEXT_UNWOUND_TO_CALL) ? 4 : 0);
        Entry = RtlLookupFunctionEntry(ControlPc, &ImageBase, NULL);
        if (Entry == NULL) {
            Context.Pc = Context.Lr;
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
    Returns[1] = _ReturnAddress();
    Big[0] = (char)n; Big[8999] = (char)n;
    Leaf();
    Sink += Big[n % 9000];
}

__declspec(noinline) void Variable(ULONG n)
{
    volatile char *p = _alloca(64 + (n & 0xff0));   // a variable part: the frame pointer restores sp
    Returns[2] = _ReturnAddress();
    p[0] = 1;
    Wide(n);
    Sink += p[0];
}

__declspec(noinline) double Floating(double a, double b, ULONG n)
{
    double c = a * b, d = a + b, e = a - b, f = a / (b + 1.0);   // live across the call: d8 and up are saved
    Returns[3] = _ReturnAddress();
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
    volatile char *p = _alloca(32 + (n & 0xf0));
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

ULONG64 EfiMain(void *Image, EFI_ST *SystemTable)
{
    ULONG64 Sp, v, Saved;
    ULONG i;
    double r;
    BOOLEAN Ok;

    St = SystemTable;
    Put("A64UNWIND: start\n");

    // the stack limits of the "thread": the library reads the current thread in TPIDRRO_EL0
    Sp = (ULONG64)_AddressOfReturnAddress();
    FakeThread.StackLimit = (PVOID)(Sp - 0x10000);
    FakeThread.StackBase = (PVOID)(Sp + 0x10000);
    Saved = _ReadStatusReg(ARM64_TPIDRRO_EL0);
    _WriteStatusReg(ARM64_TPIDRRO_EL0, (__int64)&FakeThread);

    InitFunctionTable();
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

    _WriteStatusReg(ARM64_TPIDRRO_EL0, (__int64)Saved);
    Put(Failures == 0 ? "A64UNWIND: PASSED\n" : "A64UNWIND: FAILED\n");
    for (;;) ;
}
