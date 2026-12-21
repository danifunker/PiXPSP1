/*++

Module Name:

    halclock.c

Abstract:

    The clock of the ARM64 HAL: the virtual timer of the processor's generic
    timer, which interrupts through the GIC; the stall, the performance
    counter and the profile interrupt that is not there.

    The clock ticks every ten milliseconds. The timer's compare value is
    advanced by one tick at each interrupt, so the ticks do not drift with
    the time the interrupt takes; when the system fell more than a tick
    behind (it was stopped by a debugger, or interrupts were off for long),
    the ticks in between are dropped and the timer set from now.

Environment:

    Kernel mode.

--*/

#include "halp.h"

#define HAL_CLOCK_INCREMENT 100000              // ten milliseconds, in units of 100 ns

ULONG HalpClockVector;

static ULONG64 HalpCounterFrequency;
static ULONG64 HalpClockInterval;


VOID
HalpClockInterrupt (
    IN PVOID Routine,
    IN PKTRAP_FRAME TrapFrame
    )

/*++

Routine Description:

    The interrupt of the interval clock, at CLOCK2_LEVEL: sets the timer for
    the next tick and gives the kernel this one.

--*/

{

    static BOOLEAN FirstTick = TRUE;
    ULONG64 Next;
    ULONG64 Now;

    UNREFERENCED_PARAMETER(Routine);

    Next = _ReadStatusReg(HAL_CNTV_CVAL_EL0) + HalpClockInterval;
    Now = _ReadStatusReg(HAL_CNTVCT_EL0);
    if (Next <= Now) {
        Next = Now + HalpClockInterval;
    }

    _WriteStatusReg(HAL_CNTV_CVAL_EL0, Next);

    //
    // The first processor keeps the time of the system; each keeps the run
    // time of its thread.
    //

    if (PCR->Number == 0) {
        if (HalpBcm2712 && FirstTick) {
            FirstTick = FALSE;
            HalpSerialOutput("Pi 5 HAL: first timer IRQ\n");
        }
        KeUpdateSystemTime(TrapFrame, HAL_CLOCK_INCREMENT);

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

    Connects and starts the interval clock.

--*/

{

    HalpCounterFrequency = _ReadStatusReg(HAL_CNTFRQ_EL0);
    HalpClockInterval = HalpCounterFrequency / 100;
    HalpClockVector = HalpTimerVector;
    HalpStartProcessorClock();
    HalEnableSystemInterrupt(DEVICE_VECTORS + HalpClockVector,
                             CLOCK2_LEVEL,
                             (HalpTimerLatched != FALSE) ? Latched : LevelSensitive);
}


VOID
HalpStartProcessorClock (
    VOID
    )

/*++

Routine Description:

    Starts the interval clock of the current processor: its routine in the
    processor's PCR, and the processor's timer. (Its interrupt is enabled
    by the caller.)

--*/

{
    PCR->InterruptRoutine[DEVICE_VECTORS + HalpClockVector] = (PKINTERRUPT_ROUTINE)HalpClockInterrupt;
    _WriteStatusReg(HAL_CNTV_CVAL_EL0, _ReadStatusReg(HAL_CNTVCT_EL0) + HalpClockInterval);
    _WriteStatusReg(HAL_CNTV_CTL_EL0, 1);
}


ULONG
HalSetTimeIncrement (
    IN ULONG DesiredIncrement
    )

/*++

Routine Description:

    This function is called to set the clock interrupt rate to the frequency
    required by the specified time increment value. The clock of this HAL
    has one rate.

Return Value:

    The time increment in force.

--*/

{
    UNREFERENCED_PARAMETER(DesiredIncrement);

    return HAL_CLOCK_INCREMENT;
}


VOID
KeStallExecutionProcessor (
    IN ULONG MicroSeconds
    )

/*++

Routine Description:

    This function stalls execution of the current processor for the specified
    number of microseconds, by the processor's counter.

--*/

{

    ULONG64 Frequency = _ReadStatusReg(HAL_CNTFRQ_EL0);
    ULONG64 End;

    End = _ReadStatusReg(HAL_CNTVCT_EL0) + ((Frequency * MicroSeconds + 999999) / 1000000);
    while (_ReadStatusReg(HAL_CNTVCT_EL0) < End) {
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
    performance counter frequency: the processor's counter.

--*/

{

    LARGE_INTEGER Counter;

    if (ARGUMENT_PRESENT(Frequency)) {
        Frequency->QuadPart = (LONGLONG)_ReadStatusReg(HAL_CNTFRQ_EL0);
    }

    Counter.QuadPart = (LONGLONG)_ReadStatusReg(HAL_CNTVCT_EL0);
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
