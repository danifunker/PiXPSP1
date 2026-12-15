/*++

Module Name:

    halbcm.c

Abstract:

    The system interrupts of the ARM64 HAL on a BCM2837 (Raspberry Pi 3A+,
    3B, 3B+ and Zero 2 W), which has no GIC: the BCM2835 interrupt
    controller for the devices and the BCM2836 block of each core for the
    core's own interrupts (the 32-bit HAL's sysint.c, its part for these
    chips).

    The BCM2835 controller has no priority logic and no end of interrupt:
    IRQL is held in the PCR and enforced here as interrupts are dispatched.
    The dispatcher takes the pending source of the highest IRQL. If that is
    above the current IRQL, the sources at or below its level are masked,
    IRQL is raised and the routine connected to the vector is called with
    interrupts enabled; otherwise the pending sources at or below the
    current IRQL are masked and their levels requested in the PCR, and the
    kernel calls HalpBcmUnmaskInterrupts when IRQL drops below such a level.

    A system interrupt vector is DEVICE_VECTORS + the number of the source:
    0 to 63 are the sources of the controller's two banks (the numbers the
    firmware gives the devices in the configuration tree, as on the 32-bit
    port), which all reach the first processor. Two more are each
    processor's own, from its block: HAL_BCM_IPI_VECTOR, its mailbox 0,
    which another processor sets to interrupt it, and HAL_BCM_CLOCK_VECTOR,
    its virtual timer, the interval clock of every processor on ARM64.

Environment:

    Kernel mode.

--*/

#include "halp.h"

#define BCM2837_PERIPHERALS     0x3F000000UI64
#define BCM2837_CONTROLLER      (BCM2837_PERIPHERALS + 0xB000)
#define BCM2836_LOCAL           0x40000000UI64

static PUCHAR HalpBcmController;        // the page of the controller
static PUCHAR HalpBcmLocal;             // the blocks of the cores

#define BCM_IRQ_PEND1           (HalpBcmController + 0x204)
#define BCM_IRQ_PEND2           (HalpBcmController + 0x208)
#define BCM_FIQ_CONTROL         (HalpBcmController + 0x20C)
#define BCM_IRQ_ENABLE(Bank)    (HalpBcmController + 0x210 + 4 * (Bank))
#define BCM_IRQ_ENABLE_BASIC    (HalpBcmController + 0x218)
#define BCM_IRQ_DISABLE(Bank)   (HalpBcmController + 0x21C + 4 * (Bank))
#define BCM_IRQ_DISABLE_BASIC   (HalpBcmController + 0x224)

#define BCM_GPU_INT_ROUTING     (HalpBcmLocal + 0x0C)
#define BCM_CORE_TIMER_CTL(c)   (HalpBcmLocal + 0x40 + 4 * (c))
#define BCM_CORE_MBOX_CTL(c)    (HalpBcmLocal + 0x50 + 4 * (c))
#define BCM_CORE_IRQ_SRC(c)     (HalpBcmLocal + 0x60 + 4 * (c))
#define BCM_CORE_MBOX_SET(c)    (HalpBcmLocal + 0x80 + 0x10 * (c))
#define BCM_CORE_MBOX_CLR(c)    (HalpBcmLocal + 0xC0 + 0x10 * (c))

#define BCM_IRQ_SRC_CNTV        0x008
#define BCM_IRQ_SRC_MAILBOX0    0x010
#define BCM_IRQ_SRC_GPU         0x100
#define BCM_TIMER_CTL_CNTV_IRQ  0x008
#define BCM_MBOX_CTL_MAILBOX0   0x001

#define BCM_BANKS               2
#define BCM_LOCAL_IPI           1
#define BCM_LOCAL_CLOCK         2

//
// The sources of the controller: the IRQL each was enabled at, the enabled
// ones, those masked for IRQL and those of them that are requested, and for
// each IRQL the enabled sources at or below it. Then each processor's own:
// which are enabled (on every processor alike) and which are masked for
// IRQL on each.
//

static KIRQL HalpBcmIrql[HAL_BCM_SOURCES];
static ULONG HalpBcmEnabled[BCM_BANKS];
static ULONG HalpBcmMasked[BCM_BANKS];
static ULONG HalpBcmRequested[BCM_BANKS];
static ULONG HalpBcmLevelSources[HIGH_LEVEL + 1][BCM_BANKS];
static ULONG HalpBcmLocalEnabled;
static ULONG HalpBcmLocalMasked[MAXIMUM_PROCESSORS];

#define BCM_LOWEST(Bits) (31 - _CountLeadingZeros((Bits) & (0 - (Bits))))


static
VOID
HalpBcmComputeLevelSources (
    VOID
    )

{

    ULONG Vector;
    ULONG Irql;

    RtlZeroMemory(HalpBcmLevelSources, sizeof(HalpBcmLevelSources));
    for (Vector = 0; Vector < HAL_BCM_SOURCES; Vector += 1) {
        if ((HalpBcmEnabled[Vector / 32] & (1 << (Vector & 31))) == 0) {
            continue;
        }

        for (Irql = HalpBcmIrql[Vector]; Irql <= HIGH_LEVEL; Irql += 1) {
            HalpBcmLevelSources[Irql][Vector / 32] |= 1 << (Vector & 31);
        }
    }
}


static
VOID
HalpBcmMaskSources (
    IN PULONG Sources
    )

{

    ULONG Bank;

    for (Bank = 0; Bank < BCM_BANKS; Bank += 1) {
        if (Sources[Bank] != 0) {
            HalpBcmMasked[Bank] |= Sources[Bank];
            HAL_REG(BCM_IRQ_DISABLE(Bank)) = Sources[Bank];
        }
    }
}


static
VOID
HalpBcmUnmaskSources (
    IN PULONG Sources
    )

{

    ULONG Bank;
    ULONG Bits;

    for (Bank = 0; Bank < BCM_BANKS; Bank += 1) {
        HalpBcmMasked[Bank] &= ~Sources[Bank];
        Bits = Sources[Bank] & HalpBcmEnabled[Bank];
        if (Bits != 0) {
            HAL_REG(BCM_IRQ_ENABLE(Bank)) = Bits;
        }
    }
}


static
VOID
HalpBcmLocalSet (
    IN ULONG Local,
    IN BOOLEAN Enable
    )

/*++

Routine Description:

    Lets the current processor's own interrupts through, or holds them, in
    its block.

--*/

{

    ULONG Number = PCR->Number;

    if ((Local & BCM_LOCAL_IPI) != 0) {
        HAL_REG(BCM_CORE_MBOX_CTL(Number)) = Enable ? BCM_MBOX_CTL_MAILBOX0 : 0;
    }

    if ((Local & BCM_LOCAL_CLOCK) != 0) {
        HAL_REG(BCM_CORE_TIMER_CTL(Number)) = Enable ? BCM_TIMER_CTL_CNTV_IRQ : 0;
    }
}


static
BOOLEAN
HalpBcmLocalDispatch (
    IN PKTRAP_FRAME TrapFrame
    )

/*++

Routine Description:

    Dispatches an interrupt of the current processor itself, if one is
    pending, the interprocessor interrupt first. Above the current IRQL its
    routine is called at its level with interrupts enabled, the source held
    meanwhile (the timer stays asserted until its routine has set it
    again); otherwise the source is held and its level requested.

Return Value:

    TRUE if an interrupt of the processor itself was pending.

--*/

{

    ULONG Number = PCR->Number;
    ULONG Source = HAL_REG(BCM_CORE_IRQ_SRC(Number));
    PHALP_INTERRUPT_ROUTINE Service;
    KIRQL OldIrql;
    KIRQL Irql;
    ULONG Local;
    ULONG Vector;

    if (((Source & BCM_IRQ_SRC_MAILBOX0) != 0) && ((HalpBcmLocalMasked[Number] & BCM_LOCAL_IPI) == 0)) {
        Local = BCM_LOCAL_IPI;
        Vector = HAL_BCM_IPI_VECTOR;

    } else if (((Source & BCM_IRQ_SRC_CNTV) != 0) && ((HalpBcmLocalMasked[Number] & BCM_LOCAL_CLOCK) == 0)) {
        Local = BCM_LOCAL_CLOCK;
        Vector = HAL_BCM_CLOCK_VECTOR;

    } else {
        return FALSE;
    }

    Irql = HalpBcmIrql[Vector];
    HalpBcmLocalSet(Local, FALSE);
    if (((HalpBcmLocalEnabled & Local) == 0) || (Irql <= PCR->CurrentIrql)) {
        HalpBcmLocalMasked[Number] |= Local;
        if ((HalpBcmLocalEnabled & Local) != 0) {
            PCR->InterruptRequest |= 1 << Irql;
        }

        return TRUE;
    }

    //
    // The interprocessor interrupt is acknowledged before the kernel looks
    // at its requests: one made after this interrupts again.
    //

    if (Local == BCM_LOCAL_IPI) {
        HAL_REG(BCM_CORE_MBOX_CLR(Number)) = 0xFFFFFFFF;
        __dsb(_ARM64_BARRIER_SY);
    }

    Service = (PHALP_INTERRUPT_ROUTINE)PCR->InterruptRoutine[DEVICE_VECTORS + Vector];
    KeRaiseIrql(Irql, &OldIrql);
    _enable();
    Service((PVOID)Service, TrapFrame);
    _disable();
    HalpBcmLocalSet(Local, TRUE);
    return TRUE;
}


VOID
HalpBcmInterruptDispatch (
    IN PVOID Routine,
    IN PKTRAP_FRAME TrapFrame
    )

/*++

Routine Description:

    The interrupt dispatcher: called by the kernel for every interrupt, on
    the interrupt stack with interrupts disabled. It returns with
    interrupts disabled, and the kernel restores the previous IRQL.

--*/

{

    PHALP_INTERRUPT_ROUTINE Service;
    ULONG Pending[BCM_BANKS];
    ULONG Masked[BCM_BANKS];
    ULONG Best = (ULONG)-1;
    ULONG Vector;
    KIRQL OldIrql;
    KIRQL Irql;
    ULONG Bank;
    ULONG Bits;

    UNREFERENCED_PARAMETER(Routine);

    if (HalpBcmLocalDispatch(TrapFrame) ||
        ((HAL_REG(BCM_CORE_IRQ_SRC(PCR->Number)) & BCM_IRQ_SRC_GPU) == 0)) {
        return;
    }

    KiAcquireSpinLock(&HalpSystemInterruptLock);
    for (Bank = 0; Bank < BCM_BANKS; Bank += 1) {
        Pending[Bank] = HAL_REG(Bank == 0 ? BCM_IRQ_PEND1 : BCM_IRQ_PEND2) &
                        HalpBcmEnabled[Bank] & ~HalpBcmMasked[Bank];

        for (Bits = Pending[Bank]; Bits != 0; Bits &= Bits - 1) {
            Vector = Bank * 32 + BCM_LOWEST(Bits);
            if ((Best == (ULONG)-1) || (HalpBcmIrql[Vector] > HalpBcmIrql[Best])) {
                Best = Vector;
            }
        }
    }

    if (Best == (ULONG)-1) {
        KiReleaseSpinLock(&HalpSystemInterruptLock);
        return;
    }

    OldIrql = PCR->CurrentIrql;
    Irql = HalpBcmIrql[Best];
    if (Irql <= OldIrql) {

        //
        // Nothing pending is above the current IRQL: what is pending at or
        // below it is masked and requested.
        //

        for (Bank = 0; Bank < BCM_BANKS; Bank += 1) {
            Masked[Bank] = Pending[Bank] & HalpBcmLevelSources[OldIrql][Bank];
            HalpBcmRequested[Bank] |= Masked[Bank];
            for (Bits = Masked[Bank]; Bits != 0; Bits &= Bits - 1) {
                PCR->InterruptRequest |= 1 << HalpBcmIrql[Bank * 32 + BCM_LOWEST(Bits)];
            }
        }

        HalpBcmMaskSources(Masked);
        KiReleaseSpinLock(&HalpSystemInterruptLock);
        return;
    }

    Service = (PHALP_INTERRUPT_ROUTINE)PCR->InterruptRoutine[DEVICE_VECTORS + Best];
    KeRaiseIrql(Irql, &OldIrql);
    for (Bank = 0; Bank < BCM_BANKS; Bank += 1) {
        Masked[Bank] = HalpBcmLevelSources[Irql][Bank] & ~HalpBcmMasked[Bank];
    }

    HalpBcmMaskSources(Masked);
    KiReleaseSpinLock(&HalpSystemInterruptLock);
    _enable();
    Service((PVOID)Service, TrapFrame);
    _disable();
    KiAcquireSpinLock(&HalpSystemInterruptLock);
    HalpBcmUnmaskSources(Masked);
    KiReleaseSpinLock(&HalpSystemInterruptLock);
}


VOID
HalpBcmUnmaskInterrupts (
    IN PVOID Routine,
    IN PKTRAP_FRAME TrapFrame
    )

/*++

Routine Description:

    Called by the kernel, with interrupts disabled, when IRQL drops below a
    level at which an interrupt was requested: the sources that were masked
    for IRQL and whose level is now above the current IRQL are unmasked,
    and interrupt again.

--*/

{

    KIRQL Irql = PCR->CurrentIrql;
    ULONG Number = PCR->Number;
    ULONG Unmask[BCM_BANKS];
    ULONG Local = 0;
    ULONG Bank;

    UNREFERENCED_PARAMETER(Routine);
    UNREFERENCED_PARAMETER(TrapFrame);

    if (((HalpBcmLocalMasked[Number] & BCM_LOCAL_IPI) != 0) && (Irql < HalpBcmIrql[HAL_BCM_IPI_VECTOR])) {
        Local |= BCM_LOCAL_IPI;
    }

    if (((HalpBcmLocalMasked[Number] & BCM_LOCAL_CLOCK) != 0) && (Irql < HalpBcmIrql[HAL_BCM_CLOCK_VECTOR])) {
        Local |= BCM_LOCAL_CLOCK;
    }

    if (Local != 0) {
        HalpBcmLocalMasked[Number] &= ~Local;
        HalpBcmLocalSet(Local & HalpBcmLocalEnabled, TRUE);
    }

    if (Number != 0) {
        return;
    }

    KiAcquireSpinLock(&HalpSystemInterruptLock);
    for (Bank = 0; Bank < BCM_BANKS; Bank += 1) {
        Unmask[Bank] = HalpBcmRequested[Bank] & ~HalpBcmLevelSources[Irql][Bank];
        HalpBcmRequested[Bank] &= ~Unmask[Bank];
    }

    HalpBcmUnmaskSources(Unmask);
    KiReleaseSpinLock(&HalpSystemInterruptLock);
}


static
VOID
HalpBcmConnectProcessor (
    VOID
    )

/*++

Routine Description:

    The part of the initialization every processor does for itself: its
    block holds everything, its mailbox 0 is empty, the HAL's routines are
    in its PCR.

--*/

{

    PKPCR Pcr = PCR;
    ULONG Number = Pcr->Number;
    ULONG Irql;

    HAL_REG(BCM_CORE_TIMER_CTL(Number)) = 0;
    HAL_REG(BCM_CORE_MBOX_CTL(Number)) = 0;
    HAL_REG(BCM_CORE_MBOX_CLR(Number)) = 0xFFFFFFFF;
    HalpBcmLocalMasked[Number] = 0;

    Pcr->InterruptRoutine[IRQ_VECTOR] = (PKINTERRUPT_ROUTINE)HalpBcmInterruptDispatch;
    Pcr->ReservedVectors |= (1 << IRQ_VECTOR);
    for (Irql = DISPATCH_LEVEL + 1; Irql <= HIGH_LEVEL; Irql += 1) {
        Pcr->InterruptRoutine[Irql] = (PKINTERRUPT_ROUTINE)HalpBcmUnmaskInterrupts;
        Pcr->ReservedVectors |= (1 << Irql);
    }

#if !defined(NT_UP)

    Pcr->InterruptRoutine[DEVICE_VECTORS + HAL_BCM_IPI_VECTOR] = (PKINTERRUPT_ROUTINE)HalpIpiInterrupt;

#endif
}


BOOLEAN
HalpBcmInitializeInterrupts (
    VOID
    )

/*++

Routine Description:

    Maps the controller and the blocks of the cores, holds every source,
    gives the kernel the HAL's interrupt routines and starts the clock: on
    the first processor.

Return Value:

    TRUE if the registers could be mapped.

--*/

{

    PHYSICAL_ADDRESS Physical;

    Physical.QuadPart = BCM2837_CONTROLLER;
    HalpBcmController = HalpMapEarly(Physical, PAGE_SIZE, TRUE);
    Physical.QuadPart = BCM2836_LOCAL;
    HalpBcmLocal = HalpMapEarly(Physical, PAGE_SIZE, TRUE);
    if ((HalpBcmController == NULL) || (HalpBcmLocal == NULL)) {
        return FALSE;
    }

    KeInitializeSpinLock(&HalpSystemInterruptLock);
    HAL_REG(BCM_FIQ_CONTROL) = 0;
    HAL_REG(BCM_IRQ_DISABLE(0)) = 0xFFFFFFFF;
    HAL_REG(BCM_IRQ_DISABLE(1)) = 0xFFFFFFFF;
    HAL_REG(BCM_IRQ_DISABLE_BASIC) = 0xFFFFFFFF;
    HAL_REG(BCM_GPU_INT_ROUTING) = 0;

    HalpBcmIrql[HAL_BCM_IPI_VECTOR] = IPI_LEVEL;
    HalpBcmIrql[HAL_BCM_CLOCK_VECTOR] = CLOCK2_LEVEL;
    HalpBcmConnectProcessor();

#if !defined(NT_UP)

    HalpBcmLocalEnabled |= BCM_LOCAL_IPI;
    HalpBcmLocalSet(BCM_LOCAL_IPI, TRUE);

#endif

    HalpStartClock();
    return TRUE;
}


#if !defined(NT_UP)

VOID
HalpBcmInitializeProcessorInterrupts (
    VOID
    )

/*++

Routine Description:

    Initializes the interrupts of a processor other than the first, on that
    processor: its own, as they are enabled on the first, and its clock.

--*/

{

    ULONG64 Psr;

    Psr = HalpDisableInterrupts();
    HalpBcmConnectProcessor();
    HalpStartProcessorClock();
    HalpBcmLocalSet(HalpBcmLocalEnabled, TRUE);
    HalpRestoreInterrupts(Psr);
}


VOID
HalpBcmRequestIpi (
    IN ULONG Mask
    )

/*++

Routine Description:

    Requests an interprocessor interrupt on a set of processors: mailbox 0
    of each.

--*/

{

    ULONG Number;

    for (Number = 0; (Number < MAXIMUM_PROCESSORS) && (Mask != 0); Number += 1, Mask >>= 1) {
        if ((Mask & 1) != 0) {
            HAL_REG(BCM_CORE_MBOX_SET(Number)) = 1;
        }
    }
}

#endif


VOID
HalpBcmDisableSystemInterrupt (
    IN ULONG Irq
    )

{

    ULONG64 Psr;
    ULONG Local;
    ULONG Bit;

    if (Irq >= HAL_BCM_SOURCES + 2) {
        return;
    }

    Psr = HalpDisableInterrupts();
    KiAcquireSpinLock(&HalpSystemInterruptLock);
    if (Irq >= HAL_BCM_SOURCES) {
        Local = (Irq == HAL_BCM_IPI_VECTOR) ? BCM_LOCAL_IPI : BCM_LOCAL_CLOCK;
        HalpBcmLocalEnabled &= ~Local;
        HalpBcmLocalSet(Local, FALSE);

    } else {
        Bit = 1 << (Irq & 31);
        HalpBcmEnabled[Irq / 32] &= ~Bit;
        HalpBcmMasked[Irq / 32] &= ~Bit;
        HalpBcmRequested[Irq / 32] &= ~Bit;
        HAL_REG(BCM_IRQ_DISABLE(Irq / 32)) = Bit;
        HalpBcmComputeLevelSources();
    }

    KiReleaseSpinLock(&HalpSystemInterruptLock);
    HalpRestoreInterrupts(Psr);
}


BOOLEAN
HalpBcmEnableSystemInterrupt (
    IN ULONG Irq,
    IN KIRQL Irql
    )

/*++

Routine Description:

    Enables a source. The controller has no edge or level configuration.
    One of the processor's own is enabled on the processor this runs on
    (the first; the others take theirs as they start).

--*/

{

    ULONG64 Psr;
    ULONG Local;
    ULONG Bit;

    if (Irq >= HAL_BCM_SOURCES + 2) {
        return FALSE;
    }

    Psr = HalpDisableInterrupts();
    KiAcquireSpinLock(&HalpSystemInterruptLock);
    if (Irq >= HAL_BCM_SOURCES) {
        Local = (Irq == HAL_BCM_IPI_VECTOR) ? BCM_LOCAL_IPI : BCM_LOCAL_CLOCK;
        HalpBcmLocalEnabled |= Local;
        if ((HalpBcmLocalMasked[PCR->Number] & Local) == 0) {
            HalpBcmLocalSet(Local, TRUE);
        }

    } else {
        Bit = 1 << (Irq & 31);
        HalpBcmIrql[Irq] = Irql;
        HalpBcmEnabled[Irq / 32] |= Bit;
        if ((HalpBcmMasked[Irq / 32] & Bit) == 0) {
            HAL_REG(BCM_IRQ_ENABLE(Irq / 32)) = Bit;
        }

        HalpBcmComputeLevelSources();
    }

    KiReleaseSpinLock(&HalpSystemInterruptLock);
    HalpRestoreInterrupts(Psr);
    return TRUE;
}
