/*++

Module Name:

    stand.c

Abstract:

    Stand-ins for hal.dll, kdcom.dll and bootvid.dll in the first test of
    the ARM64 kernel (run.sh): every function the kernel imports from the
    three, each of which does nothing but say on the serial port of QEMU's
    virt machine that it was called, or the least that lets the kernel go
    on. What the boot video driver is given to display goes to the serial
    port, so a bug check of the kernel is read there.

    This is a test's fixture, not a HAL: no interrupt is taken, no clock
    ticks. It is built three times, once for each image, with the exports
    of that image named to the linker.

--*/

//
// (No headers: the intrinsics of the compiler it uses.)
//

unsigned __int64 _ReadStatusReg(int);
void __dsb(unsigned int);
void __isb(unsigned int);
void _enable(void);

#pragma intrinsic(_ReadStatusReg)
#pragma intrinsic(__dsb)
#pragma intrinsic(__isb)
#pragma intrinsic(_enable)

#define _ARM64_BARRIER_SY 0xF

typedef unsigned char UCHAR, BOOLEAN, *PUCHAR;
typedef unsigned long ULONG;
typedef unsigned __int64 ULONG64;
typedef long NTSTATUS;

#define UART_PHYSICAL   0x09000000UI64          // the PL011 of QEMU's virt machine
#define UART_VIRTUAL    0xFFFFFFFFF8000000UI64  // HAL_VA_START: a page of the HAL's range
#define PTE_BASE        0xFFFFF68000000000UI64

#define ARM64_SYSREG(op0, op1, crn, crm, op2) \
    ((((op0) & 1) << 14) | (((op1) & 7) << 11) | (((crn) & 15) << 7) | (((crm) & 15) << 3) | ((op2) & 7))

#define REG_CNTFRQ_EL0  ARM64_SYSREG(3, 3, 14, 0, 0)
#define REG_CNTVCT_EL0  ARM64_SYSREG(3, 3, 14, 0, 2)

static void
Put (
    char c
    )
{
    volatile ULONG64 *Pte = (volatile ULONG64 *)(PTE_BASE + ((UART_VIRTUAL >> 12) & 0xfffffffffUI64) * 8);
    volatile ULONG *Uart = (volatile ULONG *)UART_VIRTUAL;

    //
    // The serial port is mapped at the first use: a page descriptor of
    // device memory (attribute 5), accessed, not executable.
    //

    if ((*Pte & 1) == 0) {
        *Pte = UART_PHYSICAL | 0x0060000000000403UI64 | (5 << 2);
        __dsb(_ARM64_BARRIER_SY);
        __isb(_ARM64_BARRIER_SY);
    }

    while (Uart[0x18 / 4] & 0x20) {
    }

    Uart[0] = (UCHAR)c;
}

static void
Puts (
    const char *s
    )
{
    while (*s) {
        if (*s == '\n') {
            Put('\r');
        }

        Put(*s++);
    }
}

static void
Trace (
    const char *Name
    )
{
    Puts("[");
    Puts(Name);
    Puts("]\n");
}

#define STUB(Name, Value) ULONG64 Name(void) { Trace(#Name); return (Value); }
#define QUIET(Name, Value) ULONG64 Name(void) { return (Value); }

//
// The HAL.
//

STUB(HalAllocateCrashDumpRegisters, 0)
STUB(HalAllProcessorsStarted, 1)
STUB(HalCalibratePerformanceCounter, 0)
STUB(HalChangeColorPage, 0)
STUB(HalDisableSystemInterrupt, 0)
STUB(HalEnableSystemInterrupt, 1)
QUIET(HalFlushIoBuffers, 0)
STUB(HalGetBusDataByOffset, 0)
STUB(HalGetDmaAlignmentRequirement, 1)
STUB(HalGetEnvironmentVariable, 2)
STUB(HalInitializeProcessor, 0)

STUB(HalReportResourceUsage, 0)
STUB(HalSetBusDataByOffset, 0)
STUB(HalSetEnvironmentVariable, 2)
STUB(HalSetProfileInterval, 0)
STUB(HalSetRealTimeClock, 0)
STUB(HalSetTimeIncrement, 100000)
STUB(HalStartProfileInterrupt, 0)
STUB(HalStopProfileInterrupt, 0)
QUIET(HalSweepDcache, 0)
QUIET(HalSweepIcache, 0)
QUIET(HalSweepIcacheRange, 0)
STUB(HalTranslateBusAddress, 0)
QUIET(KeFlushWriteBuffer, 0)
QUIET(KeStallExecutionProcessor, 0)

//
// The one thing of the HAL's initialization the kernel cannot go without:
// the time a clock tick adds (the cache manager divides by it). There is no
// clock: ten milliseconds are named. (Only the image of the HAL has this
// routine: it imports from the kernel.)
//

#if defined(STAND_HAL)

__declspec(dllimport) void KeSetTimeIncrement(ULONG MaximumIncrement, ULONG MinimumIncrement);

BOOLEAN
HalInitSystem (
    ULONG Phase,
    void *LoaderBlock
    )
{
    Trace("HalInitSystem");
    if (Phase == 0) {
        KeSetTimeIncrement(100000, 100000);
    }

    return 1;
}

#endif

void
HalProcessorIdle (
    void
    )
{
    //
    // (Called with interrupts disabled; returns with them enabled.)
    //

    _enable();
}

void
HalReturnToFirmware (
    ULONG Routine
    )
{
    Trace("HalReturnToFirmware");
    for (;;) {
    }
}

BOOLEAN
HalQueryRealTimeClock (
    short *TimeFields
    )
{
    //
    // TIME_FIELDS: year, month, day, hour, minute, second, milliseconds,
    // weekday.
    //

    Trace("HalQueryRealTimeClock");
    TimeFields[0] = 2026;
    TimeFields[1] = 12;
    TimeFields[2] = 4;
    TimeFields[3] = 12;
    TimeFields[4] = 0;
    TimeFields[5] = 0;
    TimeFields[6] = 0;
    TimeFields[7] = 5;
    return 1;
}

ULONG64
KeQueryPerformanceCounter (
    ULONG64 *Frequency
    )
{
    if (Frequency != 0) {
        *Frequency = _ReadStatusReg(REG_CNTFRQ_EL0);
    }

    return _ReadStatusReg(REG_CNTVCT_EL0);
}

//
// The transport of the kernel debugger: there is none.
//

STUB(KdD0Transition, 0)
STUB(KdD3Transition, 0)
STUB(KdDebuggerInitialize0, 0xC0000001)
STUB(KdDebuggerInitialize1, 0xC0000001)
STUB(KdReceivePacket, 1)
STUB(KdRestore, 0)
STUB(KdSave, 0)
STUB(KdSendPacket, 0)

//
// The boot video driver: what is displayed goes to the serial port.
//

STUB(VidBitBlt, 0)
STUB(VidBufferToScreenBlt, 0)
STUB(VidCleanUp, 0)
STUB(VidInitialize, 1)
STUB(VidResetDisplay, 0)
STUB(VidScreenToBufferBlt, 0)
STUB(VidSetScrollRegion, 0)
STUB(VidSetTextColor, 0)
STUB(VidSolidColorFill, 0)

void
VidDisplayString (
    PUCHAR String
    )
{
    Puts((const char *)String);
}

NTSTATUS
StandEntry (
    void *Handle,
    ULONG Reason,
    void *Context
    )
{
    return 0;
}
