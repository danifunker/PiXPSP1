/*++

    test.c: a test of the trap handling of the riscv64 kernel, before there is a kernel that starts. A UEFI
    program linked with the kernel's own libraries (ke.lib, ntosrtl.lib, as the build made them): trap.s, irql.s,
    miscs.s, callout.s, trapc.c, exceptn.c, thredini.c, and the exception dispatch of the run-time library. What
    those call elsewhere is here: memory management, the debugger, and a scheduler of a few lines that changes
    the thread at every tick of the timer.

    All registers are given values (user.s), and something happens: an interrupt and a change of thread, a
    breakpoint, a system service, in kernel and in user mode. Then the user mode program goes through the rest:
    arguments in memory, a service number that is none, a stack that is none, the change to a large stack, a
    call back, exceptions and the continuation from them, a page fault that is resolved, an APC. The last is a
    trap without room on the stack. run.sh builds and runs it.

    N.B. The library is linked with this first, so what is defined here is taken in place of the kernel's.

--*/

#include "ntrtlp.h"
#include "ksriscv64.h"

#define F64(Base, Offset) (*(volatile ULONG64 *)((PUCHAR)(Base) + (Offset)))
#define F32(Base, Offset) (*(volatile ULONG *)((PUCHAR)(Base) + (Offset)))
#define F8(Base, Offset) (*(volatile UCHAR *)((PUCHAR)(Base) + (Offset)))
#define ThProcess (ThApcState + 32)
#define CLI() __asm__ volatile ("csrci sstatus, 2" : : : "memory")
#define STI() __asm__ volatile ("csrsi sstatus, 2" : : : "memory")
#define STATUS_BREAKPOINT_ ((NTSTATUS)0x80000003L)
#define STATUS_PRIVILEGED_ ((NTSTATUS)0xC0000096L)

#define STACK_SIZE KERNEL_STACK_SIZE
#define LARGE_STACK (61440)
#define THREADS 4                                       // the program itself, two of the kernel, one of user mode
#define USER_CODE 0x1000000000ull
#define USER_STACK 0x1000010000ull
#define USER_TEB 0x1000020000ull
#define USER_DEMAND 0x1000030000ull
#define NOWHERE 0x1800000010ull                         // (not 0: the first 4 GB are mapped, and what has no memory there is a bus error)
#define TICK 20000                                      // of 10 MHz: 2 ms

typedef __declspec(align(4096)) struct { UCHAR b[4096]; } PAGE;
typedef __declspec(align(4096)) struct { ULONG64 e[512]; } TABLE;
static TABLE Root, Directory, Table;
static PAGE Pcr_[4], Prcb_[8], Threads[THREADS], Process_[2], UserCode[4], UserStack[4], UserTeb[3], UserDemand;
static PAGE Stacks[THREADS + 2][STACK_SIZE / 4096], Large[LARGE_STACK / 4096];
#define Pcr ((PUCHAR)Pcr_)
#define Prcb ((PUCHAR)Prcb_)
#define Thread(i) ((PUCHAR)&Threads[i])
#define StackTop(i) ((ULONG64)&Stacks[(i) + 1])
#define INTERRUPT_STACK THREADS
#define PANIC_STACK (THREADS + 1)

extern UCHAR UserStart[], UserEnd[], UserMain[], UserCallback[], UserException[];
ULONG64 PatternDelay(ULONG64, ULONG64), PatternBreak(ULONG64, ULONG64), KernelService0(ULONG64, ...);
VOID OverflowStack(ULONG64), KiTrapEntry(VOID), KiRequestSoftwareInterrupt(KIRQL), KeLowerIrql(KIRQL), NtContinue(VOID), NtCallbackReturn(VOID);
KIRQL KfRaiseIrql(KIRQL), KeGetCurrentIrql(VOID);
PUCHAR KiSwapStacks(PUCHAR, PUCHAR);
NTSTATUS KiCallUserMode(PVOID *, PULONG);
PVOID KeSwitchKernelStack(PVOID, PVOID);
VOID KiInitializeContextThread(PVOID, PVOID, PVOID, PVOID, PCONTEXT);

static volatile int Ready[THREADS] = { 1 };
static volatile ULONG64 Ticks, Switches, Dispatched, Faults, Apcs, Grown, Breaks, UserCodes[4], UserCount, KernelBad[THREADS];
static ULONG Failures;
static int Current, Ending;
static ULONG64 EndSp;

static VOID PutChar(char c) { volatile UCHAR *u = (volatile UCHAR *)0x10000000; while (!(u[5] & 0x20)) { } u[0] = (UCHAR)c; }
static VOID Put(const char *s) { for (; *s; s++) { if (*s == '\n') PutChar('\r'); PutChar(*s); } }
static VOID PutHex(ULONG64 v) { int i; for (i = 60; i >= 0; i -= 4) PutChar("0123456789abcdef"[(v >> i) & 15]); }
static BOOLEAN Off(VOID) { ULONG64 v; __asm__ volatile ("csrrci %0, sstatus, 2" : "=r" (v) : : "memory"); return (v & 2) != 0; }
static VOID Check(int Ok, const char *What) { BOOLEAN e = Off(); Put(Ok ? "  ok    " : "  FAIL  "); Put(What); Put("\n"); if (!Ok) Failures += 1; if (e) STI(); }
static VOID CheckIs(ULONG64 Value, ULONG64 Expected, const char *What) { Check(Value == Expected, What); if (Value != Expected) { BOOLEAN e = Off(); Put("        "); PutHex(Value); Put(" and not "); PutHex(Expected); Put("\n"); if (e) STI(); } }
static VOID End(VOID) { CLI(); Put(Failures == 0 ? "RV64TRAP: PASSED\n" : "RV64TRAP: FAILED\n"); for (;;) ; }
static VOID Arm(VOID) { register ULONG64 a0 __asm__ ("a0"), a1 __asm__ ("a1"), a6 __asm__ ("a6") = 0, a7 __asm__ ("a7") = 0x54494D45; __asm__ volatile ("rdtime %0" : "=r" (a0)); a0 += TICK; __asm__ volatile ("ecall" : "+r" (a0), "=r" (a1) : "r" (a6), "r" (a7) : "memory"); }

void *memcpy(void *d, const void *s, size_t n) { volatile UCHAR *a = d; const UCHAR *b = s; while (n--) *a++ = *b++; return d; }
void *memmove(void *d, const void *s, size_t n) { volatile UCHAR *a = d; const UCHAR *b = s; if (a <= b) return memcpy(d, s, n); while (n--) a[n] = b[n]; return d; }
void *memset(void *d, int c, size_t n) { volatile UCHAR *a = d; while (n--) *a++ = (UCHAR)c; return d; }

//
// What the kernel's code asks of the rest of the kernel.
//

ULONG64 MmUserProbeAddress = 0x2000000000ull;
PVOID MmHighestUserAddress = (PVOID)0x1fffffffffull;
PVOID MmSystemRangeStart = (PVOID)0xffffffc000000000ull;
PVOID KeUserCallbackDispatcher, KeUserExceptionDispatcher;
ULONG NtGlobalFlag;
BOOLEAN PsWatchEnabled;

static VOID Flushed(VOID) { }
PVOID KeGdiFlushUserBatch = Flushed;

static BOOLEAN TestDebug(PVOID TrapFrame, PVOID ExceptionFrame, PEXCEPTION_RECORD Record, PCONTEXT Context, KPROCESSOR_MODE Mode, BOOLEAN Second)
{
    if (Record->ExceptionCode != STATUS_BREAKPOINT_) return FALSE;
    Breaks += 1;
    Context->Pc += (*(USHORT *)Context->Pc & 3) == 3 ? 4 : 2;
    return TRUE;
}
PVOID KiDebugRoutine = TestDebug;
BOOLEAN KdIsThisAKdTrap(PEXCEPTION_RECORD Record, PCONTEXT Context, KPROCESSOR_MODE Mode) { return TRUE; }
BOOLEAN DbgkForwardException(PEXCEPTION_RECORD Record, BOOLEAN Port, BOOLEAN Second) { return FALSE; }

VOID KeBugCheckEx(ULONG Code, ULONG64 P1, ULONG64 P2, ULONG64 P3, ULONG64 P4)
{
    CLI();
    if (Ending && Code == 0x2b) {
        ULONG64 Sp = (ULONG64)__builtin_frame_address(0);
        Check(Sp > StackTop(PANIC_STACK) - STACK_SIZE && Sp < StackTop(PANIC_STACK), "a trap without room on the stack: stopped, on the panic stack");
        CheckIs(P2, EndSp, "with the stack pointer of the trap");
        End();
    }
    Put("  FAIL  bug check "); PutHex(Code); Put(" "); PutHex(P1); Put(" "); PutHex(P2); Put(" "); PutHex(P3); Put(" "); PutHex(P4); Put("\n");
    Failures += 1;
    End();
}

// (Called without being here, each would be a jump to address 0 of the image.)
static VOID Missing(const char *Name, PVOID From) { CLI(); Put("  FAIL  "); Put(Name); Put(" called from "); PutHex((ULONG64)From); Put("\n"); Failures += 1; End(); }
VOID ExRaiseStatus(NTSTATUS Status) { Missing("ExRaiseStatus", _ReturnAddress()); }
VOID ExRaiseAccessViolation(VOID) { Missing("ExRaiseAccessViolation", _ReturnAddress()); }
VOID ExRaiseDatatypeMisalignment(VOID) { Missing("ExRaiseDatatypeMisalignment", _ReturnAddress()); }
VOID KeBugCheck(ULONG Code) { KeBugCheckEx(Code, 0, 0, 0, 0); }

NTSTATUS MmAccessFault(ULONG64 Status, PVOID Va, KPROCESSOR_MODE Mode, PVOID TrapFrame)
{
    Faults += 1;
    if (((ULONG64)Va & ~0xfffull) == USER_DEMAND) {
        Table.e[0x30] = (((ULONG64)&UserDemand >> 12) << 10) | 0xd7;
        __asm__ volatile ("sfence.vma");
        return 0;
    }
    return STATUS_ACCESS_VIOLATION;
}
NTSTATUS MmGrowKernelStack(PVOID Current) { Grown += 1; return 0; }
VOID ProbeForWrite(PVOID Address, size_t Length, ULONG Alignment) { if ((ULONG64)Address >= MmUserProbeAddress) *(volatile char *)NOWHERE = 0; }

VOID KiDeliverApc(KPROCESSOR_MODE Mode, PVOID ExceptionFrame, PVOID TrapFrame)
{
    ULONG64 s;
    __asm__ volatile ("csrr %0, sstatus" : "=r" (s));
    Apcs += (Mode == UserMode && KeGetCurrentIrql() == 1 && (s & 2) != 0 && (ULONG64)TrapFrame - (ULONG64)ExceptionFrame == ExceptionFrameLength) ? 1 : 0x100;
    F8(Thread(Current), ThApcState + AsUserApcPending) = 0;
}

static ULONG64 Tables[2][SdNumber / 8 + 1 + 4];
static ULONG64 GuiService(ULONG64 a) { return 0x4321 + a; }
static PVOID ServiceBase1[1] = { GuiService };
static UCHAR ServiceBytes1[1];
ULONG64 OldBase;
NTSTATUS PsConvertToGuiThread(VOID)
{
    OldBase = (ULONG64)KeSwitchKernelStack((PUCHAR)Large + LARGE_STACK, Large);
    F64(Thread(Current), ThServiceTable) = (ULONG64)Tables[1];
    return 0;
}

// The function table of this image (the kernel's lookup takes the list of loaded images).
extern UCHAR __ImageBase;
ULONG RtlpFunctionEnd(PRUNTIME_FUNCTION, ULONG64);
PRUNTIME_FUNCTION RtlLookupFunctionEntry(ULONG64 ControlPc, PULONG64 ImageBase, PUNWIND_HISTORY_TABLE History)
{
    ULONG64 Base = (ULONG64)&__ImageBase;
    PUCHAR Nt = (PUCHAR)Base + *(ULONG *)(Base + 0x3c);
    PRUNTIME_FUNCTION f = (PVOID)(Base + *(ULONG *)(Nt + 24 + 112 + 3 * 8));
    ULONG n = *(ULONG *)(Nt + 24 + 112 + 3 * 8 + 4) / sizeof(*f), i, Rva = (ULONG)(ControlPc - Base);
    *ImageBase = Base;
    if (ControlPc < Base || ControlPc - Base > 0x10000000) return NULL;
    for (i = 0; i < n; i++) if (f[i].BeginAddress <= Rva && (i + 1 == n || f[i + 1].BeginAddress > Rva)) return Rva < RtlpFunctionEnd(&f[i], Base) ? &f[i] : NULL;
    return NULL;
}

//
// The scheduler.
//

static VOID SwitchTo(int Next)
{
    PUCHAR Old = Thread(Current), New = Thread(Next);
    Current = Next;
    Switches += 1;
    F64(Pcr, PcInitialStack) = F64(New, ThInitialStack);
    F64(Pcr, PcStackLimit) = F64(New, ThStackLimit);
    F64(Pcr, PcCurrentThread) = (ULONG64)New;
    F64(Pcr, PcTeb) = F64(New, ThTeb);
    KiSwapStacks(Old, New);
}
VOID KiSwapContextComplete(PVOID Previous) { }

static VOID Dispatch(VOID)                              // InterruptRoutine[DISPATCH_LEVEL]
{
    int n = Current;
    Dispatched += 1;
    if (KeGetCurrentIrql() != DISPATCH_LEVEL) Failures += 1;
    CLI();
    do { n = (n + 1) % THREADS; } while (!Ready[n]);
    if (n != Current) SwitchTo(n);
    STI();
}

static VOID ThreadEnd(VOID) { KfRaiseIrql(DISPATCH_LEVEL); CLI(); Ready[Current] = 0; SwitchTo(0); KeBugCheck(0xdead); }

static VOID Interrupt(PVOID Self, PUCHAR TrapFrame)     // InterruptRoutine[IRQ_VECTOR], the HAL's
{
    ULONG64 Sp = (ULONG64)__builtin_frame_address(0);
    if (Self != (PVOID)Interrupt || F64(TrapFrame, TrCause) != (1ull << 63 | 5) || Sp > StackTop(INTERRUPT_STACK) || Sp < StackTop(INTERRUPT_STACK) - STACK_SIZE) { Put("  FAIL  interrupt\n"); Failures += 1; }
    F8(Pcr, PcCurrentIrql) = 5;
    Ticks += 1;
    Arm();
    F32(Pcr, PcInterruptRequest) |= 1 << DISPATCH_LEVEL;
}

static VOID Ignore(VOID) { }

//
// The services.
//

static ULONG64 Service0(ULONG64 a, ULONG64 b, ULONG64 c, ULONG64 d, ULONG64 e, ULONG64 f, ULONG64 g, ULONG64 h, ULONG64 i, ULONG64 j)
{
    return a + 2 * b + 3 * c + 4 * d + 5 * e + 6 * f + 7 * g + 8 * h + 9 * i + 10 * j + (F8(Thread(Current), ThPreviousMode) == KernelMode ? 0x10000 : 0);
}
static const char *const Names[16] = {
    "user mode: all registers, through interrupts and changes of thread", "user mode: all registers, through breakpoints", "user mode: a system service keeps what it has to and clears the rest",
    "ten arguments, two of them in memory", "tp is the TEB", "a service number that is none", "arguments on a stack that is none: the status of the fault", "a service of win32k: the thread becomes a GUI thread, on a large stack",
    "services on the large stack", "a call back to user mode, and its status", "the registers of the caller after it", "an access violation: the dispatcher of user mode, and NtContinue",
    "a page fault that is resolved", "a service with an APC pending", "a privileged instruction", "interrupts, again" };
static ULONG64 Service1(ULONG64 Id, ULONG64 Value, ULONG64 Expected) { CheckIs(Value, Expected, Names[Id & 15]); UserCount += 1; return 0; }
static ULONG64 Service2(VOID) { return 0x99; }
static ULONG64 Service3(VOID)
{
    PVOID Buffer = NULL; ULONG Length = 0; ULONG64 Sp = F64(F64(Thread(Current), ThTrapFrame), TrSp); NTSTATUS Status; PUCHAR t = Thread(Current);
    ULONG64 Base = F64(t, ThInitialStack);
    F64(F64(t, ThTrapFrame), TrSp) = Sp - 64;
    Status = KiCallUserMode(&Buffer, &Length);
    F64(F64(t, ThTrapFrame), TrSp) = Sp;
    Check(Buffer == (PVOID)0x1234 && Length == 56, "the buffer a callback returns");
    Check(F64(t, ThInitialStack) == Base && F64(Pcr, PcInitialStack) == Base && F64(t, ThCallbackStack) == 0, "the initial stack after the callback");
    return Status;
}
static ULONG64 Service6(VOID) { F8(Thread(Current), ThApcState + AsUserApcPending) = 1; return 0x66; }
static ULONG64 Service7(VOID) { ThreadEnd(); return 0; }
static ULONG64 Service8(ULONG64 Code) { if (UserCodes[0] < 3) UserCodes[++UserCodes[0]] = Code; return 0; }
static PVOID ServiceBase0[9] = { Service0, Service1, Service2, Service3, NtCallbackReturn, NtContinue, Service6, Service7, Service8 };
static UCHAR ServiceBytes0[9] = { 16 };

//
// The threads.
//

static VOID KernelThread(PVOID Context)
{
    KernelBad[(ULONG64)Context] = PatternDelay(0x1000000000001ull * (ULONG64)Context + 0x1234567, 20000);
}
static VOID SystemRoutine(VOID (*Start)(PVOID), PVOID Context) { if (KeGetCurrentIrql() != 1) Failures += 1; KeLowerIrql(0); Start(Context); ThreadEnd(); }
static VOID UserRoutine(PVOID Start, PVOID Context) { KeLowerIrql(0); }

static VOID MakeThread(int i)
{
    F64(Thread(i), ThInitialStack) = F64(Thread(i), ThStackBase) = StackTop(i);
    F64(Thread(i), ThStackLimit) = StackTop(i) - STACK_SIZE;
    F64(Thread(i), ThServiceTable) = (ULONG64)Tables[0];
    F64(Thread(i), ThProcess) = (ULONG64)Process_;
}

__declspec(noinline) static ULONG64 Deep(ULONG64 *p, ULONG n) { ULONG64 r; if (n == 0) return *(volatile ULONG64 *)p; r = Deep(p, n - 1); return r + 1; }

VOID Main(VOID)
{
    ULONG64 i, s, r;
    static CONTEXT Context;
    KIRQL Irql;

    CLI();
    Put("RV64TRAP: start\n");
    for (i = 0; i < 4; i++) Root.e[i] = ((i << 30) >> 12 << 10) | 0xcf;
    Root.e[USER_CODE >> 30] = (((ULONG64)&Directory >> 12) << 10) | 1;
    Directory.e[0] = (((ULONG64)&Table >> 12) << 10) | 1;
    memcpy(UserCode, UserStart, UserEnd - UserStart);
    for (i = 0; i < 4; i++) Table.e[i] = (((ULONG64)&UserCode[i] >> 12) << 10) | 0xdb;
    for (i = 0; i < 4; i++) Table.e[0x10 + i] = (((ULONG64)&UserStack[i] >> 12) << 10) | 0xd7;
    for (i = 0; i < 3; i++) Table.e[0x20 + i] = (((ULONG64)&UserTeb[i] >> 12) << 10) | 0xd7;
    F64(UserTeb, 48) = USER_TEB;
    KeUserCallbackDispatcher = (PVOID)(USER_CODE + (UserCallback - UserStart));
    KeUserExceptionDispatcher = (PVOID)(USER_CODE + (UserException - UserStart));

    for (i = 0; i < THREADS; i++) MakeThread((int)i);
    F64(Pcr, PcSelf) = (ULONG64)Pcr;
    F64(Pcr, PcPrcb) = (ULONG64)Prcb;
    F64(Pcr, PcCurrentThread) = (ULONG64)Thread(0);
    F64(Pcr, PcInitialStack) = StackTop(0);
    F64(Pcr, PcStackLimit) = StackTop(0) - STACK_SIZE;
    F64(Pcr, PcInterruptStack) = StackTop(INTERRUPT_STACK);
    F64(Pcr, PcPanicStack) = StackTop(PANIC_STACK);
    for (i = 0; i < 256; i++) F64(Pcr, PcInterruptRoutine + 8 * i) = (ULONG64)Ignore;
    F64(Pcr, PcInterruptRoutine + 8 * DISPATCH_LEVEL) = (ULONG64)Dispatch;
    F64(Pcr, PcInterruptRoutine + 8 * IRQ_VECTOR) = (ULONG64)Interrupt;
    F8(Pcr, PcCurrentIrql) = 8;
    for (i = 0; i < 2; i++) { F64(Tables[i], SdBase) = (ULONG64)ServiceBase0; F32(Tables[i], SdLimit) = 9; F64(Tables[i], SdNumber) = (ULONG64)ServiceBytes0; }
    F64(Tables[1], SERVICE_TABLE_TEST + SdBase) = (ULONG64)ServiceBase1; F32(Tables[1], SERVICE_TABLE_TEST + SdLimit) = 1; F64(Tables[1], SERVICE_TABLE_TEST + SdNumber) = (ULONG64)ServiceBytes1;

    __asm__ volatile ("csrw sie, zero\n sfence.vma\n csrw satp, %0\n sfence.vma\n csrw sscratch, zero\n mv tp, %1\n csrw stvec, %2\n csrs sstatus, %3"
                      : : "r" ((8ull << 60) | ((ULONG64)&Root >> 12)), "r" (Pcr), "r" (KiTrapEntry), "r" (0x46000ull) : "memory");

    Put("1. IRQL\n");
    KeLowerIrql(0);
    CheckIs(KeGetCurrentIrql(), 0, "lowered");
    STI();
    Irql = KfRaiseIrql(DISPATCH_LEVEL);
    KiRequestSoftwareInterrupt(DISPATCH_LEVEL);
    Check(Irql == 0 && KeGetCurrentIrql() == DISPATCH_LEVEL && Dispatched == 0, "a software interrupt waits at its level");
    KeLowerIrql(1);
    Check(Dispatched == 1 && KeGetCurrentIrql() == 1, "and comes when IRQL drops below it");
    KeLowerIrql(0);
    KiRequestSoftwareInterrupt(DISPATCH_LEVEL);
    Check(Dispatched == 2, "one above the current IRQL comes at once");
    CLI();
    KiRequestSoftwareInterrupt(DISPATCH_LEVEL);
    Check(Dispatched == 2, "but not with interrupts disabled");
    KfRaiseIrql(1);
    STI();
    KeLowerIrql(0);
    Check(Dispatched == 3, "but then");

    Put("2. kernel mode\n");
    CheckIs(PatternBreak(0x123456789ull, 20), 0, "all registers, through breakpoints");
    CheckIs(Breaks, 20, "the breakpoints");
    r = 0;
    __try { r = *(volatile ULONG64 *)NOWHERE; } __except (GetExceptionCode() == STATUS_ACCESS_VIOLATION) { r = 0x55; }
    CheckIs(r, 0x55, "an access violation and its handler");
    r = 0;
    __try { r = Deep((ULONG64 *)(NOWHERE + 8), 6); } __except (EXCEPTION_EXECUTE_HANDLER) { r = 0x56; }
    CheckIs(r, 0x56, "six functions away");
    CheckIs(KernelService0(1, 2, 3, 4, 5, 6, 7, 8, 9, 10), 385 + 0x10000, "a system service called by the kernel");
    Check(F8(Thread(0), ThPreviousMode) == 0 && F64(Thread(0), ThTrapFrame) == 0, "the thread after it");

    Put("3. interrupts and threads\n");
    for (i = 1; i < 3; i++) { KiInitializeContextThread(Thread(i), SystemRoutine, KernelThread, (PVOID)i, NULL); KernelBad[i] = 1; Ready[i] = 1; }
    Context.ContextFlags = CONTEXT_FULL;
    Context.Pc = USER_CODE + (UserMain - UserStart);
    Context.Sp = USER_STACK + 0x3ff0;
    F64(Thread(3), ThTeb) = USER_TEB;
    KiInitializeContextThread(Thread(3), UserRoutine, NULL, NULL, &Context);
    Ready[3] = 1;
    Arm();
    __asm__ volatile ("csrs sie, %0" : : "r" (1ull << 5));
    KernelBad[0] = PatternDelay(0x7654321012345ull, 20000);
    while ((Ready[1] || Ready[2] || Ready[3]) && Ticks < 10000) __asm__ volatile ("nop");
    CLI();
    __asm__ volatile ("csrw sie, zero");
    Check(!Ready[1] && !Ready[2] && !Ready[3], "all threads have ended");
    CheckIs(KernelBad[0] | KernelBad[1] | KernelBad[2], 0, "kernel mode: all registers, through interrupts and changes of thread");
    CheckIs(UserCount, 16, "the steps of the user mode program");
    Check(Ticks > 20 && Switches > 20, "there were enough interrupts");
    Put("        interrupts "); PutHex(Ticks); Put(" changes of thread "); PutHex(Switches); Put(" faults "); PutHex(Faults); Put("\n");
    CheckIs(F32(Prcb, PbInterruptCount), Ticks, "the count of interrupts");
    CheckIs(Apcs, 1, "the APC: at its level, interrupts enabled, for user mode");
    CheckIs(UserCodes[1], (ULONG)STATUS_ACCESS_VIOLATION, "the code of the first exception of user mode");
    CheckIs(UserCodes[2], (ULONG)STATUS_PRIVILEGED_, "and of the second");
    CheckIs(OldBase, StackTop(3), "the old stack of the GUI thread");
    Check(F64(Pcr, PcInitialStack) == StackTop(0) && F32(Pcr, PcOnInterruptStack) == 0, "the stack of the processor");
    __asm__ volatile ("csrr %0, sscratch" : "=r" (s));
    CheckIs(s, 0, "sscratch is zero in the kernel");

    Put("4. the end of the stack\n");
    Ending = 1;
    EndSp = StackTop(0) - STACK_SIZE + 64;
    OverflowStack(StackTop(0) - STACK_SIZE);
    Check(0, "came back");
    End();
}

__attribute__((naked)) ULONG64 EfiMain(PVOID Image, PVOID Efi) { __asm__ ("csrci sstatus, 2\n lla sp, %0\n li t0, %1\n add sp, sp, t0\n li s0, 0\n call Main" : : "i" (Stacks), "i" (STACK_SIZE)); }
