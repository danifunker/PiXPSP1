/*++

Module Name:

    halclock.c

Abstract:

    The clock of the RISC-V HAL: the timer of each processor, which compares
    the time all processors share with a value; the stall, the performance
    counter, and the profile interrupt that is not there.

    The timer is set by the processor itself (stimecmp, the extension Sstc)
    or, where it has none, by the firmware.

    The clock ticks every ten milliseconds. The value is advanced by one tick
    at each interrupt, so the ticks do not drift with the time the interrupt
    takes; when the system fell more than a tick behind (it was stopped by a
    debugger, or interrupts were off for long), the ticks in between are
    dropped and the timer set from now.

Environment:

    Kernel mode.

--*/

#include "halp.h"

#define HAL_CLOCK_INCREMENT 100000              // ten milliseconds, in units of 100 ns
#define HAL_MINIMUM_INCREMENT 10000             // one

static ULONG64 HalpClockInterval;

//
// What the timer of each processor is set for, which the firmware's interface
// does not tell.
//

static ULONG64 HalpClockNext[MAXIMUM_PROCESSORS];

//
// The time a tick stands for, in units of 100 ns: of the interval that is
// running, of the one the timer was last set for, and one asked for
// (HalSetTimeIncrement) that the next interrupt of the first processor
// takes up, with its length in counts of the time.
//

static ULONG HalpCurrentIncrement = HAL_CLOCK_INCREMENT;
static ULONG HalpNextIncrement = HAL_CLOCK_INCREMENT;
static ULONG HalpNewIncrement;
static ULONG64 HalpNewInterval;


static
VOID
HalpSetTimer (
    IN ULONG64 Time
    )

/*++

Routine Description:

    Sets the timer of the current processor: it interrupts from that time on
    until it is set again.

--*/

{
    HalpClockNext[PCR->Number] = Time;
    if (HalpTimerCompare) {
        __asm__ __volatile__ ("csrw 0x14D, %0" : : "r" (Time));     // stimecmp

    } else {
        HalpSbiCall(SBI_TIME, SBI_TIME_SET_TIMER, Time, 0, 0);
    }
}


VOID
HalpClockTick (
    IN PKTRAP_FRAME TrapFrame
    )

/*++

Routine Description:

    The interrupt of the interval clock, at CLOCK2_LEVEL: sets the timer for
    the next tick, which ends this interrupt, and gives the kernel this one.
    Called with interrupts disabled, returns with them enabled.

--*/

{

    ULONG Number = PCR->Number;
    ULONG Increment;
    ULONG64 Next;
    ULONG64 Now;

    if ((Number == 0) && (HalpNewIncrement != 0)) {
        HalpClockInterval = HalpNewInterval;
        HalpNextIncrement = HalpNewIncrement;
        HalpNewIncrement = 0;
    }

    Next = HalpClockNext[Number] + HalpClockInterval;
    Now = HalpReadTime();
    if (Next <= Now) {
        Next = Now + HalpClockInterval;
    }

    HalpSetTimer(Next);
    _enable();

    //
    // The first processor keeps the time of the system; each keeps the run
    // time of its thread. (The tick that ended was as long as the timer was
    // set for one interrupt ago; the one that begins is as long as it was set
    // now.)
    //

    if (Number == 0) {
        Increment = HalpCurrentIncrement;
        HalpCurrentIncrement = HalpNextIncrement;
        KeUpdateSystemTime(TrapFrame, Increment);

    } else {
        KeUpdateRunTime(TrapFrame);
    }
}


VOID
HalpStartClock (
    VOID
    )

/*++

Routine Description:

    Computes the interval of the clock.

--*/

{
    HalpClockInterval = HalpTimebase / 100;
}


VOID
HalpStartProcessorClock (
    VOID
    )

/*++

Routine Description:

    Starts the interval clock of the current processor. (Its interrupt is
    enabled by the caller.)

--*/

{
    HalpSetTimer(HalpReadTime() + HalpClockInterval);
}


ULONG
HalSetTimeIncrement (
    IN ULONG DesiredIncrement
    )

/*++

Routine Description:

    This function is called to set the clock interrupt rate to the frequency
    required by the specified time increment value. The clock takes the new
    rate at its next interrupt.

Return Value:

    The time increment in force.

--*/

{
    KIRQL OldIrql;

    //
    // One to ten milliseconds, in whole milliseconds.
    //

    if (DesiredIncrement < HAL_MINIMUM_INCREMENT) {
        DesiredIncrement = HAL_MINIMUM_INCREMENT;
    }

    if (DesiredIncrement > HAL_CLOCK_INCREMENT) {
        DesiredIncrement = HAL_CLOCK_INCREMENT;
    }

    DesiredIncrement -= DesiredIncrement % HAL_MINIMUM_INCREMENT;
    KeRaiseIrql(HIGH_LEVEL, &OldIrql);
    HalpNewInterval = ((ULONG64)HalpTimebase * DesiredIncrement) / 10000000;
    KeMemoryBarrier();
    HalpNewIncrement = DesiredIncrement;
    KeLowerIrql(OldIrql);
    return DesiredIncrement;
}


VOID
KeStallExecutionProcessor (
    IN ULONG MicroSeconds
    )

/*++

Routine Description:

    This function stalls execution of the current processor for the specified
    number of microseconds, by the time.

--*/

{

    ULONG64 End;

    End = HalpReadTime() + (((ULONG64)HalpTimebase * MicroSeconds + 999999) / 1000000);
    while (HalpReadTime() < End) {
        KeYieldProcessor();
    }
}


LARGE_INTEGER
KeQueryPerformanceCounter (
    OUT PLARGE_INTEGER Frequency OPTIONAL
    )

/*++

Routine Description:

    This routine returns the current performance counter value and the
    performance counter frequency: the time.

--*/

{

    LARGE_INTEGER Counter;

    if (ARGUMENT_PRESENT(Frequency)) {
        Frequency->QuadPart = (LONGLONG)HalpTimebase;
    }

    Counter.QuadPart = (LONGLONG)HalpReadTime();
    return Counter;
}


VOID
HalCalibratePerformanceCounter (
    IN volatile PLONG Number,
    IN ULONGLONG NewCount
    )

/*++

Routine Description:

    This routine sets the performance counter of the current processor to a
    value. The counter of this machine is the processors' common one and is
    not set.

--*/

{
    UNREFERENCED_PARAMETER(Number);
    UNREFERENCED_PARAMETER(NewCount);
}


ULONG_PTR
HalSetProfileInterval (
    IN ULONG_PTR Interval
    )

/*++

Routine Description:

    This routine sets the profile interrupt interval. There is no profile
    interrupt yet.

--*/

{
    return Interval;
}


VOID
HalStartProfileInterrupt (
    IN KPROFILE_SOURCE ProfileSource
    )

{
    UNREFERENCED_PARAMETER(ProfileSource);
}


VOID
HalStopProfileInterrupt (
    IN KPROFILE_SOURCE ProfileSource
    )

{
    UNREFERENCED_PARAMETER(ProfileSource);
}
