/*++

    test.c: a test of the HAL of the riscv64 kernel, before there is a kernel that starts. A UEFI program that
    does what the loader will do: it leaves the firmware, makes page tables laid out as the kernel's (the image
    and the HAL at the kernel's addresses, the map of all memory, the HAL's own range with its entries in the
    window of the page tables), loads hal.dll as the build made it, and calls it as the kernel does.

    The traps are the kernel's (ke.lib: trap.s, irql.s). What the HAL imports that matters here is in the
    table Imports; the rest stops the test when it is called.

    Tested: the firmware's tables, the clock, a device's interrupt (the serial port's), the interprocessor
    interrupt, each also put off by IRQL; the disable of an interrupt that is put off and by its own service;
    the real time clock, the PCI bus, the start of a second processor, the idle wait, and the power off, which
    ends the test.

--*/

#include "nthal.h"
#include "arc.h"
#include "hal.h"
#include "ksriscv64.h"

#define KSEG0_ 0xFFFFFFF000000000ull
#define RAM 0x80000000ull
#define HAL_RANGE 0xFFFFFFFFF8000000ull
#define HIGH_ALIAS (KSEG0_ - RAM)
#define CPUS 2
#define STACK_ 32768
#define CLI() __asm__ volatile ("csrci sstatus, 2" : : : "memory")
#define STI() __asm__ volatile ("csrsi sstatus, 2" : : : "memory")
#define U64(p) (*(ULONG64 UNALIGNED *)(p))
#define U32(p) (*(ULONG UNALIGNED *)(p))
#define U16(p) (*(USHORT UNALIGNED *)(p))

typedef __declspec(align(4096)) struct { ULONG64 e[512]; } TABLE;
typedef __declspec(align(4096)) struct { UCHAR b[4096]; } PAGE;
static TABLE Root, HalDirectory, WindowDirectory, Window, HalTables[64];
static PAGE Pcrs[CPUS][4], Prcbs[CPUS][8], Threads[CPUS][2], Process_, Stacks[CPUS][3][STACK_ / 4096], HalImage[64], Pool[256], MemoryMap[8];
static ULONG PoolUsed;
static LOADER_PARAMETER_BLOCK Block;

extern UCHAR HalFile[], __ImageBase;
VOID KiTrapEntry(VOID);
KIRQL KfRaiseIrql(KIRQL);
KIRQL KeGetCurrentIrql(VOID);

static volatile ULONG Ticks[CPUS], Ipis[CPUS], Devices, BadTicks, Handlers, SecondUp, SecondGo, SecondDone;
static volatile ULONG64 TimeSum;
static ULONG TimeIncrement, Failures;
static BOOLEAN DisableInService;
static ULONG DeviceVector;
static ULONG64 Entry;

static VOID PutChar(char c) { volatile UCHAR *u = (volatile UCHAR *)0x10000000; while (!(u[5] & 0x20)) { } u[0] = (UCHAR)c; }
static VOID Put(const char *s) { for (; *s; s++) { if (*s == '\n') PutChar('\r'); PutChar(*s); } }
static VOID PutHex(ULONG64 v) { int i; for (i = 60; i >= 0; i -= 4) if (i < 32 || v >> 32) PutChar("0123456789abcdef"[(v >> i) & 15]); }
static VOID PutNumber(ULONG v) { char t[12]; int i = 11; t[11] = 0; do { t[--i] = '0' + v % 10; v /= 10; } while (v); Put(t + i); }
static VOID Check(int Ok, const char *What) { Put(Ok ? "  ok    " : "  FAIL  "); Put(What); Put("\n"); if (!Ok) Failures += 1; }
static VOID CheckRange(ULONG Value, ULONG Low, ULONG High, const char *What) { Check(Value >= Low && Value <= High, What); if (Value < Low || Value > High || Low != High) { Put("        "); PutNumber(Value); Put("\n"); } }
static VOID Stop(VOID) { CLI(); Put("RV64HAL: FAILED\n"); for (;;) ; }
static ULONG64 Now(VOID) { ULONG64 t; __asm__ volatile ("rdtime %0" : "=r" (t)); return t; }
static VOID Wait(ULONG Milliseconds) { ULONG64 e = Now() + Milliseconds * 10000ull; while (Now() < e) { } }

void *memcpy(void *d, const void *s, size_t n) { volatile UCHAR *a = d; const UCHAR *b = s; while (n--) *a++ = *b++; return d; }
void *memmove(void *d, const void *s, size_t n) { volatile UCHAR *a = d; const UCHAR *b = s; if (a <= b) return memcpy(d, s, n); while (n--) a[n] = b[n]; return d; }
void *memset(void *d, int c, size_t n) { volatile UCHAR *a = d; while (n--) *a++ = (UCHAR)c; return d; }
static int Same(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return *a == *b; }
static int Compare(const void *a, const void *b, size_t n) { const UCHAR *x = a, *y = b; for (; n; n--, x++, y++) if (*x != *y) return *x - *y; return 0; }

//
// What the trap handling calls when something goes wrong.
//

VOID KiDispatchException(PEXCEPTION_RECORD Record, PVOID ExceptionFrame, PKTRAP_FRAME TrapFrame, KPROCESSOR_MODE Mode, BOOLEAN First)
{
    CLI(); Put("  FAIL  exception "); PutHex((ULONG)Record->ExceptionCode); Put(" at "); PutHex((ULONG64)Record->ExceptionAddress); Put(" HAL+"); PutHex((ULONG64)Record->ExceptionAddress - (ULONG64)HalImage); Put("\n"); Stop();
}
NTSTATUS MmAccessFault(ULONG64 Status, PVOID Va, KPROCESSOR_MODE Mode, PVOID TrapFrame)
{
    CLI(); Put("  FAIL  page fault at "); PutHex((ULONG64)Va); Put(" pc HAL+"); PutHex(*(ULONG64 *)((PUCHAR)TrapFrame + TrPc) - (ULONG64)HalImage); Put("\n"); Stop(); return 0;
}
VOID KeBugCheckEx(ULONG Code, ULONG64 P1, ULONG64 P2, ULONG64 P3, ULONG64 P4)
{
    CLI(); Put("  FAIL  bug check "); PutHex(Code); Put(" "); PutHex(P1); Put(" "); PutHex(P2); Put("\n"); Stop();
}
VOID KeBugCheck(ULONG Code) { KeBugCheckEx(Code, 0, 0, 0, 0); }

//
// What the HAL imports.
//

static VOID TestUpdateSystemTime(PKTRAP_FRAME TrapFrame, ULONG Increment)
{
    ULONG64 s;
    __asm__ volatile ("csrr %0, sstatus" : "=r" (s));
    Ticks[PCR->Number] += 1;
    TimeSum += Increment;
    if (PCR->Number != 0 || KeGetCurrentIrql() != 6 || !(s & 2)) BadTicks += 1;
}
static VOID TestUpdateRunTime(PKTRAP_FRAME TrapFrame) { Ticks[PCR->Number] += 1; if (PCR->Number == 0 || KeGetCurrentIrql() != 6) BadTicks += 1; }
static VOID TestIpiInterrupt(PKTRAP_FRAME TrapFrame) { Ipis[PCR->Number] += 1; if (KeGetCurrentIrql() != 7) BadTicks += 1; }
static VOID TestSetTimeIncrement(ULONG Maximum, ULONG Minimum) { TimeIncrement = Maximum; if (Minimum != 10000) Failures += 1; }
static PVOID TestAllocate(ULONG Type, SIZE_T Length) { PVOID p = (PUCHAR)Pool + PoolUsed; PoolUsed += (ULONG)(Length + 4095) & ~4095; return PoolUsed > sizeof(Pool) ? NULL : p; }
static VOID TestFree(PVOID p) { }
static PHYSICAL_ADDRESS TestPhysical(PVOID Va)
{
    PHYSICAL_ADDRESS p; ULONG64 v = (ULONG64)Va;
    p.QuadPart = v >= KSEG0_ ? v - HIGH_ALIAS : v >= MM_DIRECT_MAP_BASE ? v - MM_DIRECT_MAP_BASE : v;
    return p;
}
static PVOID TestMapIo(PHYSICAL_ADDRESS p, SIZE_T Length, ULONG Caching) { return (PVOID)p.QuadPart; }
static VOID TestUnmapIo(PVOID Va, SIZE_T Length) { }
static BOOLEAN TestRegisterBugCheck(PVOID a, PVOID b, PVOID c, ULONG d, PUCHAR e) { Handlers |= 4; return TRUE; }
static NTSTATUS TestPower(ULONG Level, PVOID In, ULONG InLength, PVOID Out, ULONG OutLength) { Handlers |= Level == ProcessorStateHandler2 ? 1 : Level == SystemPowerStateHandler ? 2 : 8; return 0; }
static VOID TestAcquire(PKSPIN_LOCK Lock) { while (__sync_lock_test_and_set(Lock, 1)) { } }
static VOID TestRelease(PKSPIN_LOCK Lock) { __sync_lock_release(Lock); }
static VOID TestInitializeLock(PKSPIN_LOCK Lock) { *Lock = 0; }
static VOID TestCopy(PVOID d, const VOID *s, SIZE_T n) { memmove(d, s, n); }
static VOID TestZero(PVOID d, SIZE_T n) { memset(d, 0, n); }
static SIZE_T TestCompare(const VOID *a, const VOID *b, SIZE_T n) { SIZE_T i; for (i = 0; i < n && ((UCHAR *)a)[i] == ((UCHAR *)b)[i]; i++) { } return i; }
static VOID Missing(VOID) { CLI(); Put("  FAIL  a function of the kernel that is not here was called from HAL+"); PutHex((ULONG64)_ReturnAddress() - (ULONG64)HalImage); Put("\n"); Stop(); }

static ULONG64 DispatchTable[64], PrivateTable[64], BugCheckData[5];
static CCHAR NumberProcessors = 1;
static ULONG Extensions;
int sprintf(char *, const char *, ...);

static struct { const char *Name; PVOID Address; } Imports[] = {
    { "KeUpdateSystemTime", TestUpdateSystemTime }, { "KeUpdateRunTime", TestUpdateRunTime }, { "KeIpiInterrupt", TestIpiInterrupt },
    { "KeSetTimeIncrement", TestSetTimeIncrement }, { "ExAllocatePoolWithTag", TestAllocate }, { "ExAllocatePool", TestAllocate },
    { "ExFreePoolWithTag", TestFree }, { "MmGetPhysicalAddress", TestPhysical }, { "MmMapIoSpace", TestMapIo }, { "MmUnmapIoSpace", TestUnmapIo },
    { "KeRegisterBugCheckCallback", TestRegisterBugCheck }, { "ZwPowerInformation", TestPower }, { "KeAcquireSpinLockAtDpcLevel", TestAcquire },
    { "KeReleaseSpinLockFromDpcLevel", TestRelease }, { "KeInitializeSpinLock", TestInitializeLock }, { "RtlCopyMemory", TestCopy }, { "RtlMoveMemory", TestCopy },
    { "RtlZeroMemory", TestZero }, { "RtlCompareMemory", TestCompare }, { "memcmp", Compare }, { "sprintf", sprintf }, { "KeRaiseIrql", KeRaiseIrql },
    { "KeLowerIrql", KeLowerIrql }, { "HalDispatchTable", DispatchTable }, { "HalPrivateDispatchTable", PrivateTable }, { "KiBugCheckData", BugCheckData },
    { "KeNumberProcessors", &NumberProcessors }, { "KeProcessorExtensions", &Extensions } };

static PUCHAR NtHeader(PUCHAR Base) { return Base + U32(Base + 0x3c); }

static PVOID Export(const char *Name)
{
    PUCHAR b = (PUCHAR)HalImage, e = b + U32(NtHeader(b) + 24 + 112);
    ULONG i;
    for (i = 0; i < U32(e + 24); i++)
        if (Same((char *)b + U32(b + U32(e + 32) + 4 * i), Name)) return b + U32(b + U32(e + 28) + 4 * U16(b + U32(e + 36) + 2 * i));
    Put("  FAIL  no export "); Put(Name); Put("\n"); Stop(); return NULL;
}

static VOID Relocate(PUCHAR b, ULONG64 Delta)
{
    PUCHAR nt = NtHeader(b), r = b + U32(nt + 24 + 112 + 5 * 8), end = r + U32(nt + 24 + 112 + 5 * 8 + 4);
    ULONG i;
    while (r < end && U32(r + 4)) {
        for (i = 8; i < U32(r + 4); i += 2) {
            USHORT w = U16(r + i);
            if (w >> 12 == 10) U64(b + U32(r) + (w & 0xfff)) += Delta;
            else if (w >> 12 != 0) Failures += 1;
        }
        r += U32(r + 4);
    }
}

static VOID LoadHal(VOID)
{
    PUCHAR f = HalFile, b = (PUCHAR)HalImage, nt = NtHeader(f), s = nt + 24 + U16(nt + 20), d;
    ULONG i, j;
    Check(U32(nt + 24 + 56) <= sizeof(HalImage), "the HAL has room");
    memcpy(b, f, U32(nt + 24 + 60));
    for (i = 0; i < U16(nt + 6); i++, s += 40) memcpy(b + U32(s + 12), f + U32(s + 20), U32(s + 16));
    i = Failures;
    Relocate(b, (ULONG64)b - U64(nt + 24 + 24));
    Check(i == Failures, "its relocations are all of 64 bits");
    for (d = b + U32(nt + 24 + 112 + 8); U32(d + 12); d += 20) {
        for (i = 0; U64(b + U32(d + 16) + 8 * i); i++) {
            char *n = (char *)b + (ULONG)U64(b + U32(d + 16) + 8 * i) + 2;
            for (j = 0; j < sizeof(Imports) / sizeof(*Imports) && !Same(Imports[j].Name, n); j++) { }
            U64(b + U32(d + 16) + 8 * i) = (ULONG64)(j < sizeof(Imports) / sizeof(*Imports) ? Imports[j].Address : (PVOID)Missing);
        }
    }
    __asm__ volatile ("fence.i");
}

//
// The processors.
//

static VOID Ignore(VOID) { }

static VOID SetupProcessor(ULONG n)
{
    PKPCR p = (PKPCR)Pcrs[n];
    ULONG i;
    *(ULONG64 *)((PUCHAR)p + PcSelf) = (ULONG64)p;
    *(ULONG64 *)((PUCHAR)p + PcPrcb) = (ULONG64)Prcbs[n];
    *(ULONG64 *)((PUCHAR)p + PcCurrentThread) = (ULONG64)Threads[n];
    *(ULONG64 *)((PUCHAR)p + PcInitialStack) = (ULONG64)Stacks[n][1];
    *(ULONG64 *)((PUCHAR)p + PcStackLimit) = (ULONG64)Stacks[n][0];
    *(ULONG64 *)((PUCHAR)p + PcInterruptStack) = (ULONG64)Stacks[n][2];
    *(ULONG64 *)((PUCHAR)p + PcPanicStack) = (ULONG64)Stacks[n + 1];
    for (i = 0; i < 256; i++) *(ULONG64 *)((PUCHAR)p + PcInterruptRoutine + 8 * i) = (ULONG64)Ignore;
    *((PUCHAR)p + PcCurrentIrql) = 8;
    p->Number = n;
    ((PKPRCB)Prcbs[n])->Number = (CCHAR)n;
}

static VOID EnterProcessor(ULONG n)
{
    __asm__ volatile ("csrw sie, zero\n csrw sscratch, zero\n mv tp, %0\n csrw stvec, %1\n csrs sstatus, %2" : : "r" (Pcrs[n]), "r" (KiTrapEntry), "r" (0x46000ull) : "memory");
}

static VOID (*pInitializeProcessor)(ULONG, PVOID), (*pRequestIpi)(KAFFINITY), (*pDisable)(ULONG, KIRQL), (*pIdle)(VOID), (*pReturn)(ULONG), (*pStall)(ULONG), (*pSweepRange)(PVOID, SIZE_T), (*pReport)(VOID);
static BOOLEAN (*pInitSystem)(ULONG, PVOID), (*pEnable)(ULONG, KIRQL, ULONG), (*pStartNext)(PVOID, PVOID), (*pQueryClock)(PTIME_FIELDS), (*pSetClock)(PTIME_FIELDS);
static ULONG (*pSetIncrement)(ULONG), (*pGetVector)(ULONG, ULONG, ULONG, ULONG, PKIRQL, PKAFFINITY), (*pBusData)(ULONG, ULONG, ULONG, PVOID, ULONG, ULONG);
static LARGE_INTEGER (*pCounter)(PLARGE_INTEGER);

static VOID SecondMain(PVOID LoaderBlock)
{
    ULONG64 i;
    if (LoaderBlock != &Block) for (;;) ;
    EnterProcessor(1);
    pInitializeProcessor(1, LoaderBlock);
    pInitSystem(0, LoaderBlock);
    KeLowerIrql(0);
    STI();
    SecondUp = 1;
    while (!SecondGo) { }
    pRequestIpi(1);
    for (i = Now() + 1000000; Now() < i; ) { }
    SecondDone = 1;
    for (;;) { CLI(); pIdle(); }
}
__attribute__((naked)) static VOID SecondStart(VOID) { __asm__ ("lla sp, %0\n li s0, 0\n j %1" : : "i" (Stacks[1][1]), "i" (SecondMain)); }

//
// The serial port's interrupt: that it is empty.
//

#define SERIAL ((volatile UCHAR *)0x10000000)
static VOID Device(PVOID Self, PKTRAP_FRAME TrapFrame)
{
    ULONG64 s;
    __asm__ volatile ("csrr %0, sstatus" : "=r" (s));
    if (Self != (PVOID)Device || KeGetCurrentIrql() != 3 || !(s & 2)) BadTicks += 1;
    SERIAL[1] = 0;
    (VOID)SERIAL[2];
    Devices += 1;
    if (DisableInService) pDisable(DeviceVector, 3);
}
static VOID Trigger(VOID) { while (!(SERIAL[5] & 0x40)) { } SERIAL[1] = 2; }

static VOID High(VOID)
{
    KPROCESSOR_STATE State;
    LARGE_INTEGER Frequency;
    TIME_FIELDS Time, Later;
    KIRQL Irql, Old;
    KAFFINITY Affinity;
    ULONG64 s, e;
    ULONG n, i;
    UCHAR Bytes[8];
    PVOID (*pTable)(PVOID, ULONG);

    Root.e[2] = Root.e[3] = 0;                          // (as in the kernel: no memory at its physical address)
    __asm__ volatile ("sfence.vma");
    Put("1. the HAL is loaded\n");
    LoadHal();
    pInitializeProcessor = Export("HalInitializeProcessor"); pInitSystem = Export("HalInitSystem"); pRequestIpi = Export("HalRequestIpi"); pDisable = Export("HalDisableSystemInterrupt");
    pEnable = Export("HalEnableSystemInterrupt"); pIdle = Export("HalProcessorIdle"); pReturn = Export("HalReturnToFirmware"); pStall = Export("KeStallExecutionProcessor");
    pStartNext = Export("HalStartNextProcessor"); pQueryClock = Export("HalQueryRealTimeClock"); pSetClock = Export("HalSetRealTimeClock"); pSetIncrement = Export("HalSetTimeIncrement");
    pGetVector = Export("HalGetInterruptVector"); pBusData = Export("HalGetBusDataByOffset"); pCounter = Export("KeQueryPerformanceCounter"); pSweepRange = Export("HalSweepIcacheRange");
    pReport = Export("HalReportResourceUsage");
    SetupProcessor(0);
    SetupProcessor(1);
    EnterProcessor(0);

    Put("2. its initialization\n");
    pInitializeProcessor(0, &Block);
    for (i = n = 0; i < 64; i++) if (PrivateTable[i] != 0) n += 1;
    Check(n == 2, "it gives the debugger two routines");
    Check(pInitSystem(0, &Block), "phase 0");
    CheckRange(TimeIncrement, 100000, 100000, "the increment of the time");
    KeLowerIrql(0);
    STI();

    Put("3. the clock\n");
    pCounter(&Frequency);
    CheckRange((ULONG)Frequency.QuadPart, 10000000, 10000000, "the frequency of the counter");
    s = Now(); pStall(20000); e = Now();
    CheckRange((ULONG)(e - s) / 10, 20000, 30000, "a stall of 20000 microseconds");
    n = Ticks[0]; Wait(200);
    CheckRange(Ticks[0] - n, 15, 22, "ticks in 200 ms, one each 10 ms");
    Old = KfRaiseIrql(6);
    n = Ticks[0]; Wait(50);
    Check(Ticks[0] == n, "none at its own level");
    KeLowerIrql(Old); Wait(1);
    Check(Ticks[0] != n, "and one when IRQL drops");
    Check(pSetIncrement(12345) == 10000, "one millisecond is asked for");
    Wait(20); n = Ticks[0]; TimeSum = 0; Wait(200);
    CheckRange(Ticks[0] - n, 120, 220, "ticks in 200 ms, one each millisecond");
    CheckRange((ULONG)TimeSum / (Ticks[0] - n ? Ticks[0] - n : 1), 9900, 10100, "the increment of each");
    pSetIncrement(100000); Wait(20);

    Put("4. a device\n");
    DeviceVector = pGetVector(Internal, 0, 10, 10, &Irql, &Affinity);
    PCR->InterruptRoutine[DeviceVector & 255] = (PKINTERRUPT_ROUTINE)Device;
    Irql = 3;
    SERIAL[4] |= 8;
    Check(DeviceVector == 26 && Affinity == 1 && pEnable(DeviceVector, Irql, LevelSensitive), "its vector, enabled");
    for (i = 0; i < 20; i++) { Trigger(); Wait(1); }
    CheckRange(Devices, 20, 20, "twenty interrupts");
    // (nothing is written while the interrupt of the port that is written to waits: each character makes another)
    Devices = 0; Old = KfRaiseIrql(3); Trigger(); n = Ticks[0]; Wait(40); i = Devices; n = Ticks[0] - n;
    KeLowerIrql(2); Wait(1);
    CheckRange((ULONG)i, 0, 0, "put off at its level");
    Check(n != 0, "the clock runs on");
    CheckRange(Devices, 1, 1, "and comes when IRQL drops below it");
    KeLowerIrql(Old); Trigger(); Wait(1);
    CheckRange(Devices, 2, 2, "and the next");
    Devices = 0; KfRaiseIrql(3); Trigger(); Wait(1); pDisable(DeviceVector, 3); KeLowerIrql(0); Wait(2);
    CheckRange(Devices, 0, 0, "disabled while it was put off: it does not come");
    pEnable(DeviceVector, 3, LevelSensitive); Wait(2);
    CheckRange(Devices, 1, 1, "but when it is enabled again");
    DisableInService = TRUE; Trigger(); Wait(2); DisableInService = FALSE; Trigger(); Wait(2);
    CheckRange(Devices, 2, 2, "its service disables it");
    pEnable(DeviceVector, 3, LevelSensitive); Wait(2);
    CheckRange(Devices, 3, 3, "and it comes when it is enabled again");
    Trigger(); Wait(1);
    CheckRange(Devices, 4, 4, "and the next");

    Put("5. the interprocessor interrupt, to itself\n");
    pRequestIpi(1); Wait(1);
    CheckRange(Ipis[0], 1, 1, "sent");
    KfRaiseIrql(7); pRequestIpi(1); Wait(1);
    CheckRange(Ipis[0], 1, 1, "put off at its level");
    KeLowerIrql(6); Wait(1);
    CheckRange(Ipis[0], 2, 2, "and comes when IRQL drops below it");
    KeLowerIrql(0);
    KfRaiseIrql(8); n = Ticks[0]; Devices = 0; Trigger(); pRequestIpi(1); Wait(15); i = Ticks[0] == n && Devices == 0 && Ipis[0] == 2;
    KeLowerIrql(0); Wait(2);
    Check((int)i, "all three put off at the highest level");
    Check(Ticks[0] != n && Devices == 1 && Ipis[0] == 3, "and all three come");

    Put("6. phase 1\n");
    Check(pInitSystem(1, &Block), "phase 1");
    memset(Bytes, 0, 8);
    n = pBusData(PCIConfiguration, 0, 0, Bytes, 0, 4);
    Check(n == 4 && U32(Bytes) == 0x00081b36, "the PCI bus: the host bridge of QEMU");
    pReport();
    Check(Handlers == 7, "the handlers of the power manager and of a bug check");
    Check(pQueryClock(&Time), "the real time clock");
    Put("        "); PutNumber(Time.Year); Put("-"); PutNumber(Time.Month); Put("-"); PutNumber(Time.Day); Put(" "); PutNumber(Time.Hour); Put(":"); PutNumber(Time.Minute); Put(":"); PutNumber(Time.Second); Put("\n");
    Check(Time.Year >= 2024 && Time.Year < 2100 && Time.Month >= 1 && Time.Month <= 12, "has a date (this firmware has no clock behind it: its own)");
    Later = Time; Later.Year += 1; Later.Day = 1;
    Check(pSetClock(&Later) && pQueryClock(&Time) && Time.Year == Later.Year && Time.Day == 1, "and is set");
    n = Ticks[0]; Wait(50);
    Check(Ticks[0] != n, "the clock runs after the firmware's calls");

    Put("7. a second processor\n");
    memset(&State, 0, sizeof(State));
    State.ContextFrame.Pc = (ULONG64)SecondStart;
    State.ContextFrame.A0 = (ULONG64)&Block;
    Block.Prcb = (ULONG_PTR)Prcbs[1];
    Check(pStartNext(&Block, &State), "started");
    for (e = Now() + 20000000; !SecondUp && Now() < e; ) { }
    Check(SecondUp, "it runs");
    NumberProcessors = 2;
    Check(((PKPRCB)Prcbs[1])->RestartBlock != NULL && ((PKPRCB)Prcbs[1])->Number == 1, "its processor block");
    n = Ticks[1]; Wait(200);
    CheckRange(Ticks[1] - n, 12, 22, "its clock, ticks in 200 ms");
    pRequestIpi(2); Wait(5);
    CheckRange(Ipis[1], 1, 1, "an interrupt to it");
    SecondGo = 1;
    for (e = Now() + 20000000; !SecondDone && Now() < e; ) { }
    CheckRange(Ipis[0], 4, 4, "and one from it");
    pSweepRange(Pool, 4096);
    pRequestIpi(3); Wait(5);
    Check(Ipis[0] == 5 && Ipis[1] == 2, "one to both, the second of them idle");
    for (i = 0; i < 5; i++) { CLI(); pIdle(); }
    Check(1, "the idle wait ends");
    Check(BadTicks == 0, "each service at its level, interrupts enabled");

    Put("8. the power off ends this\n");
    if (Failures != 0) Stop();
    Put("RV64HAL: PASSED\n");
    Wait(5);
    pReturn(HalPowerDownRoutine);
}

//
// The way there from the firmware.
//

static VOID Main(ULONG64 Image, PUCHAR System)
{
    static const UCHAR Acpi[16] = { 0x71, 0xe8, 0x68, 0x88, 0xf1, 0xe4, 0xd3, 0x11, 0xbc, 0x22, 0, 0x80, 0xc7, 0x3c, 0x88, 0x81 };
    static const UCHAR Boot[16] = { 0xec, 0x5f, 0xd1, 0xcc, 0x73, 0x6f, 0xec, 0x4e, 0x83, 0x95, 0x3e, 0x69, 0xe4, 0xb9, 0x40, 0xbf };
    PUCHAR Services = (PUCHAR)U64(System + 96), Tables = (PUCHAR)U64(System + 112), Protocol = NULL;
    ULONG64 Size = sizeof(MemoryMap), Key = 0, i, Hart = 0;

    for (i = 0; i < U64(System + 104); i++) if (Compare(Tables + 24 * i, Acpi, 16) == 0) Block.u.RiscV64.AcpiRsdp = U64(Tables + 24 * i + 16);
    ((ULONG64 (*)(const VOID *, PVOID, PVOID))U64(Services + 320))(Boot, NULL, &Protocol);
    if (Protocol == NULL || ((ULONG64 (*)(PVOID, PULONG64))U64(Protocol + 8))(Protocol, &Hart) != 0) Hart = 0;
    ((ULONG64 (*)(PVOID, PVOID, PVOID, PVOID, PVOID))U64(Services + 56))(&Size, MemoryMap, &Key, &Block.u.RiscV64.EfiDescriptorSize, &Block.u.RiscV64.EfiDescriptorVersion);
    ((ULONG64 (*)(ULONG64, ULONG64))U64(Services + 232))(Image, Key);
    CLI();
    Put("RV64HAL: start\n");
    Block.u.RiscV64.HartId = Hart;
    Block.u.RiscV64.EfiSystemTable = (ULONG64)System;
    Block.u.RiscV64.EfiMemoryMap = (ULONG64)MemoryMap + HIGH_ALIAS;
    Block.u.RiscV64.EfiMemoryMapSize = Size;

    for (i = 0; i < 4; i++) Root.e[i] = (i << 28) | 0xcf;
    for (i = 0; i < 64; i++) Root.e[((MM_DIRECT_MAP_BASE >> 30) & 511) + i] = (i << 28) | 0xe7;
    Root.e[(KSEG0_ >> 30) & 511] = (RAM >> 2) | 0xef;
    Root.e[511] = ((ULONG64)&HalDirectory >> 2) | 1;
    Root.e[(PTE_BASE >> 30) & 511] = ((ULONG64)&WindowDirectory >> 2) | 1;
    WindowDirectory.e[511] = ((ULONG64)&Window >> 2) | 1;
    for (i = 0; i < 64; i++) {
        HalDirectory.e[448 + i] = ((ULONG64)&HalTables[i] >> 2) | 1;
        Window.e[448 + i] = ((ULONG64)&HalTables[i] >> 2) | 0xe7;
    }

    Relocate(&__ImageBase, HIGH_ALIAS);
    __asm__ volatile ("fence.i\n sfence.vma\n csrw satp, %0\n sfence.vma\n add sp, sp, %1\n li s0, 0\n jr %2"
                      : : "r" ((8ull << 60) | ((ULONG64)&Root >> 12)), "r" (HIGH_ALIAS), "r" ((ULONG64)High + HIGH_ALIAS) : "memory");
}

__attribute__((naked)) ULONG64 EfiMain(PVOID Image, PVOID Efi) { __asm__ ("csrci sstatus, 2\n lla sp, %0\n li s0, 0\n call %1" : : "i" (Stacks[0][1]), "i" (Main)); }
