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
#include <stdio.h>

#define HAL_CLOCK_INCREMENT 100000              // ten milliseconds, in units of 100 ns

ULONG HalpClockVector;

static
VOID
HalpTraceWhere (
    IN PKTRAP_FRAME TrapFrame,
    IN ULONG Number
    )

/*++

Routine Description:

    Says in the log of a VMware machine where the processor was when the
    clock interrupted it: the program counter, the link register, the
    interrupt level, and the return addresses up the chain of frames, with
    the addresses of a routine of the kernel and one of the HAL to place
    them by (the images are where the loader put them). For a system that
    stands still with its clock running.

--*/

{
    CHAR Text[320];
    ULONG At;
    ULONG Depth;
    PULONG64 Frame = (PULONG64)TrapFrame->Fp;

    At = sprintf(Text, "HAL: cpu %lu at pc %I64X lr %I64X irql %u mode %u (KeUpdateSystemTime %I64X, HalpStartClock %I64X) frames",
                 Number, TrapFrame->Pc, TrapFrame->Lr, (ULONG)TrapFrame->OldIrql, (ULONG)TrapFrame->PreviousMode,
                 (ULONG64)(ULONG_PTR)KeUpdateSystemTime, (ULONG64)(ULONG_PTR)HalpStartClock);
    for (Depth = 0; Depth < 8; Depth += 1) {
        if (((ULONG64)(ULONG_PTR)Frame < 0xFFFF000000000000UI64) || (((ULONG_PTR)Frame & 7) != 0) ||
            !MmIsAddressValid(Frame) || !MmIsAddressValid(Frame + 1)) {

            break;
        }

        At += sprintf(Text + At, " %I64X", Frame[1]);
        Frame = (PULONG64)Frame[0];
    }

    Text[At] = '\n';
    Text[At + 1] = 0;
    HalpSerialOutput(Text);

    //
    // (The last exception the processor took, and how it runs: a fault
    // that comes again and again shows here.)
    //

    sprintf(Text, "HAL: cpu %lu last exception: syndrome %I64X address %I64X; SCTLR %I64X TCR %I64X MMFR1 %I64X\n",
            Number,
            (ULONG64)_ReadStatusReg(ARM64_SYSREG(3, 0, 5, 2, 0)),
            (ULONG64)_ReadStatusReg(ARM64_SYSREG(3, 0, 6, 0, 0)),
            (ULONG64)_ReadStatusReg(ARM64_SYSREG(3, 0, 1, 0, 0)),
            (ULONG64)_ReadStatusReg(ARM64_SYSREG(3, 0, 2, 0, 2)),
            (ULONG64)_ReadStatusReg(ARM64_SYSREG(3, 0, 0, 7, 1)));
    HalpSerialOutput(Text);
}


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

    __isb(_ARM64_BARRIER_SY);
    Next = _ReadStatusReg(HAL_CNTV_CVAL_EL0) + HalpClockInterval;
    Now = _ReadStatusReg(HAL_CNTVCT_EL0);
    if (Next <= Now) {
        Next = Now + HalpClockInterval;
    }

    _WriteStatusReg(HAL_CNTV_CVAL_EL0, Next);
    __isb(_ARM64_BARRIER_SY);

    //
    // The first processor keeps the time of the system; each keeps the run
    // time of its thread.
    //

    if (PCR->Number == 0) {
        if (HAL_TRACE && FirstTick) {
            FirstTick = FALSE;
            HalpSerialOutput("HAL: first timer IRQ\n");
        }

        //
        // (In the log of a VMware machine, which stamps its lines with the
        // time: how the clock of the system runs against the host's, every
        // 500 ticks for the first two minutes.)
        //

        if (HalpVmwareTrace) {
            static ULONG Ticks;

            Ticks += 1;
            if ((((Ticks % 500) == 0) && (Ticks <= 12000)) || (((Ticks % 50) == 0) && (Ticks <= 1000))) {
                CHAR Text[80];

                sprintf(Text, "HAL: %lu clock ticks (100 a second), counter %I64X\n", Ticks, Now);
                HalpSerialOutput(Text);
                HalpTraceWhere(TrapFrame, 0);
            }
        }
        KeUpdateSystemTime(TrapFrame, HAL_CLOCK_INCREMENT);

    } else {
        if (HalpVmwareTrace) {
            static ULONG Ticks;

            Ticks += 1;
            if ((((Ticks % 500) == 0) && (Ticks <= 12000)) || (((Ticks % 50) == 0) && (Ticks <= 1000))) {
                HalpTraceWhere(TrapFrame, PCR->Number);
            }
        }

        KeUpdateRunTime(TrapFrame);
    }
}


static
VOID
HalpTracePi5Timer (
    VOID
    )
{
    CHAR Text[160];
    ULONG64 Deadline, Now, Psr;
    ULONG Control, Poll, Priority;

    // Observe one expiry while boot IRQs are still masked. Bound the
    // wait even if the counter stops. HPPIR does not acknowledge the IRQ.
    __dsb(_ARM64_BARRIER_SY);
    __isb(_ARM64_BARRIER_SY);
    Psr = _ReadStatusReg(ARM64_SYSREG(3, 3, 4, 2, 1));
    Deadline = _ReadStatusReg(HAL_CNTV_CVAL_EL0);
    if (Psr & 0x80) {
        for (Poll = 0; Poll < 2000000; Poll++) {
            if ((ULONG64)_ReadStatusReg(HAL_CNTVCT_EL0) >= Deadline) {
                break;
            }
        }
    }

    __isb(_ARM64_BARRIER_SY);
    Now = _ReadStatusReg(HAL_CNTVCT_EL0);
    Control = (ULONG)_ReadStatusReg(HAL_CNTV_CTL_EL0);
    Priority = HAL_REG(HAL_GICD_IPRIORITYR(HalpClockVector & ~3));
    Priority = (Priority >> (8 * (HalpClockVector & 3))) & 0xff;
    sprintf(Text, "Pi 5 HAL: PPI=%lu prio=%02lx group0=%08lx en0=%08lx pend0=%08lx active0=%08lx HPPIR=%lu\n",
            HalpClockVector, Priority, HAL_REG(HAL_GICD_IGROUPR(0)),
            HAL_REG(HAL_GICD_ISENABLER(0)), HAL_REG(HAL_GICD_ISPENDR0),
            HAL_REG(HAL_GICD_ISACTIVER0), HAL_REG(HAL_GICC_HPPIR));
    HalpSerialOutput(Text);
    sprintf(Text, "Pi 5 HAL: CNTFRQ=%lu CVAL=%08lx%08lx CNTVCT=%08lx%08lx CTL=%lx DAIF=%lx IRQL=%lu GICD=%lx GICC=%lx PMR=%lx\n",
            (ULONG)HalpCounterFrequency, (ULONG)(Deadline >> 32), (ULONG)Deadline,
            (ULONG)(Now >> 32), (ULONG)Now, Control, (ULONG)Psr, (ULONG)PCR->CurrentIrql,
            HAL_REG(HAL_GICD_CTLR), HAL_REG(HAL_GICC_CTLR), HAL_REG(HAL_GICC_PMR));
    HalpSerialOutput(Text);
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
    if (!HalEnableSystemInterrupt(DEVICE_VECTORS + HalpClockVector,
                                  CLOCK2_LEVEL,
                                  HalpTimerLatched ? Latched : LevelSensitive)) {
        HalpSerialOutput("HAL: timer interrupt enable failed\n");
    } else if (HalpBcm2712) {
        HalpTracePi5Timer();
    }

    if (HalpVmware) {
        CHAR Text[120];

        sprintf(Text, "HAL: counter frequency %I64u, clock interval %I64u, timer interrupt %lu (%s)\n",
                (ULONG64)HalpCounterFrequency, (ULONG64)HalpClockInterval, HalpClockVector,
                HalpTimerLatched ? "edge" : "level");
        HalpSerialOutput(Text);
    }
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
    __isb(_ARM64_BARRIER_SY);
    _WriteStatusReg(HAL_CNTV_CVAL_EL0, _ReadStatusReg(HAL_CNTVCT_EL0) + HalpClockInterval);
    _WriteStatusReg(HAL_CNTV_CTL_EL0, 1);
    __isb(_ARM64_BARRIER_SY);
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
