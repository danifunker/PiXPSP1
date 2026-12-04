/*++

Module Name:

    halint.c

Abstract:

    The system interrupts of the ARM64 HAL: a GIC of version 2, with the
    lazy IRQL of this port (the 32-bit HAL's sysint.c, its GIC-400 part).

    IRQL is held in the PCR by the kernel (ke\arm64\irql.asm); the interrupt
    controller is not told of it. The HAL's dispatcher, which the kernel
    calls for every interrupt through PCR->InterruptRoutine[IRQ_VECTOR],
    takes the interrupt from the controller: if its level is above the
    current IRQL it raises IRQL to it and calls the routine connected to the
    vector, with interrupts enabled; otherwise it masks the source and
    records the interrupt as requested at its level, and the kernel calls
    HalpUnmaskInterrupts when IRQL drops below that level, which unmasks the
    source so that it interrupts again.

    One processor only so far: every interrupt is routed to the first.

Environment:

    Kernel mode.

--*/

#include "halp.h"

PUCHAR HalpGicDistributor;
PUCHAR HalpGicInterface;

KSPIN_LOCK HalpSystemInterruptLock;

//
// The IRQL each system interrupt vector was enabled at; by bank, the enabled
// sources, those masked for IRQL and those of them that are requested; and,
// for each IRQL, the enabled sources at or below it.
//

static KIRQL HalpVectorIrql[HAL_MAXIMUM_GIC_VECTOR + 1];
static ULONG HalpEnabled[HAL_VECTOR_BANKS];
static ULONG HalpMasked[HAL_VECTOR_BANKS];
static ULONG HalpRequested[HAL_VECTOR_BANKS];
static ULONG HalpLevelSources[HIGH_LEVEL + 1][HAL_VECTOR_BANKS];

//
// The GIC's priority of an IRQL (a lower value is a higher priority; the
// non-secure view of a GIC may hold only sixteen levels).
//

#define HalpGicPriority(Irql) ((UCHAR)(0xF0 - ((Irql) << 4)))


static
VOID
HalpComputeLevelSources (
    VOID
    )

{

    ULONG Vector;
    ULONG Irql;

    RtlZeroMemory(HalpLevelSources, sizeof(HalpLevelSources));
    for (Vector = 0; Vector <= HAL_MAXIMUM_GIC_VECTOR; Vector += 1) {
        if ((HalpEnabled[Vector / 32] & (1 << HAL_VECTOR_BIT(Vector))) == 0) {
            continue;
        }

        for (Irql = HalpVectorIrql[Vector]; Irql <= HIGH_LEVEL; Irql += 1) {
            HalpLevelSources[Irql][Vector / 32] |= 1 << HAL_VECTOR_BIT(Vector);
        }
    }
}


VOID
HalpGicInterruptDispatch (
    IN PVOID Routine,
    IN PKTRAP_FRAME TrapFrame
    )

/*++

Routine Description:

    The interrupt dispatcher: called by the kernel for every interrupt, on
    the interrupt stack with interrupts disabled.

Arguments:

    Routine - Supplies the address of this routine.

    TrapFrame - Supplies a pointer to the trap frame of the interrupt.

--*/

{

    PHALP_INTERRUPT_ROUTINE Service;
    ULONG Acknowledge = HAL_REG(HAL_GICC_IAR);
    ULONG Vector = Acknowledge & 0x3FF;
    ULONG Bit;
    KIRQL OldIrql;
    KIRQL Irql;

    UNREFERENCED_PARAMETER(Routine);

    if (Vector >= HAL_GIC_SPURIOUS) {
        return;
    }

    Bit = 1 << HAL_VECTOR_BIT(Vector);
    if ((Vector > HAL_MAXIMUM_GIC_VECTOR) || ((HalpEnabled[Vector / 32] & Bit) == 0)) {
        HAL_REG(HAL_GICC_EOIR) = Acknowledge;
        return;
    }

    Irql = HalpVectorIrql[Vector];
    if (Irql <= PCR->CurrentIrql) {

        //
        // The interrupt is at or below the current IRQL: mask its source
        // and request it at its level.
        //

        KiAcquireSpinLock(&HalpSystemInterruptLock);
        HalpMasked[Vector / 32] |= Bit;
        HalpRequested[Vector / 32] |= Bit;
        HAL_REG(HAL_GICD_ICENABLER(Vector / 32)) = Bit;
        PCR->InterruptRequest |= 1 << Irql;
        KiReleaseSpinLock(&HalpSystemInterruptLock);
        HAL_REG(HAL_GICC_EOIR) = Acknowledge;
        return;
    }

    Service = (PHALP_INTERRUPT_ROUTINE)PCR->InterruptRoutine[DEVICE_VECTORS + Vector];
    KeRaiseIrql(Irql, &OldIrql);
    _enable();
    Service((PVOID)Service, TrapFrame);
    _disable();
    HAL_REG(HAL_GICC_EOIR) = Acknowledge;
}


VOID
HalpUnmaskInterrupts (
    IN PVOID Routine,
    IN PKTRAP_FRAME TrapFrame
    )

/*++

Routine Description:

    Called by the kernel, with interrupts disabled, when IRQL drops below a
    level at which an interrupt was requested: the sources that were masked
    for IRQL and whose level is now above the current IRQL are unmasked, and
    interrupt again.

--*/

{

    KIRQL Irql = PCR->CurrentIrql;
    ULONG Unmask;
    ULONG Bank;

    UNREFERENCED_PARAMETER(Routine);
    UNREFERENCED_PARAMETER(TrapFrame);

    KiAcquireSpinLock(&HalpSystemInterruptLock);
    for (Bank = 0; Bank < HAL_VECTOR_BANKS; Bank += 1) {
        Unmask = HalpRequested[Bank] & ~HalpLevelSources[Irql][Bank];
        HalpRequested[Bank] &= ~Unmask;
        HalpMasked[Bank] &= ~Unmask;
        Unmask &= HalpEnabled[Bank];
        if (Unmask != 0) {
            HAL_REG(HAL_GICD_ISENABLER(Bank)) = Unmask;
        }
    }

    KiReleaseSpinLock(&HalpSystemInterruptLock);
}


BOOLEAN
HalpInitializeInterrupts (
    VOID
    )

/*++

Routine Description:

    Maps and initializes the interrupt controller, gives the kernel the
    HAL's interrupt routines, and starts the clock.

Return Value:

    TRUE if the interrupt controller could be mapped.

--*/

{

    PKPCR Pcr = PCR;
    ULONG Bank;
    ULONG Irql;

    HalpGicDistributor = HalpMapEarly(HalpGicDistributorPhysical, PAGE_SIZE, TRUE);
    HalpGicInterface = HalpMapEarly(HalpGicInterfacePhysical, PAGE_SIZE, TRUE);
    if ((HalpGicDistributor == NULL) || (HalpGicInterface == NULL)) {
        return FALSE;
    }

    KeInitializeSpinLock(&HalpSystemInterruptLock);

    //
    // Every source disabled; the distributor and the processor's interface
    // on, every priority let through (IRQL is not the controller's).
    //

    for (Bank = 0; Bank < HAL_VECTOR_BANKS; Bank += 1) {
        HAL_REG(HAL_GICD_ICENABLER(Bank)) = 0xFFFFFFFF;
    }

    HAL_REG(HAL_GICD_CTLR) = 1;
    HAL_REG(HAL_GICC_PMR) = 0xF0;
    HAL_REG(HAL_GICC_BPR) = 0;
    HAL_REG(HAL_GICC_CTLR) = 1;

    Pcr->InterruptRoutine[IRQ_VECTOR] = (PKINTERRUPT_ROUTINE)HalpGicInterruptDispatch;
    Pcr->ReservedVectors |= (1 << IRQ_VECTOR);
    for (Irql = DISPATCH_LEVEL + 1; Irql <= HIGH_LEVEL; Irql += 1) {
        Pcr->InterruptRoutine[Irql] = (PKINTERRUPT_ROUTINE)HalpUnmaskInterrupts;
        Pcr->ReservedVectors |= (1 << Irql);
    }

    HalpStartClock();
    return TRUE;
}


VOID
HalDisableSystemInterrupt (
    IN ULONG Vector,
    IN KIRQL Irql
    )

/*++

Routine Description:

    This routine disables the specified system interrupt.

Arguments:

    Vector - Supplies the vector of the system interrupt that is disabled.

    Irql - Supplies the IRQL of the interrupting source.

--*/

{

    ULONG Irq = Vector - DEVICE_VECTORS;
    ULONG64 Psr;
    ULONG Bit;

    UNREFERENCED_PARAMETER(Irql);

    if ((Vector < DEVICE_VECTORS) || (Irq > HAL_MAXIMUM_GIC_VECTOR)) {
        return;
    }

    Bit = 1 << HAL_VECTOR_BIT(Irq);
    Psr = HalpDisableInterrupts();
    KiAcquireSpinLock(&HalpSystemInterruptLock);
    HalpEnabled[Irq / 32] &= ~Bit;
    HalpMasked[Irq / 32] &= ~Bit;
    HalpRequested[Irq / 32] &= ~Bit;
    HAL_REG(HAL_GICD_ICENABLER(Irq / 32)) = Bit;
    HalpComputeLevelSources();
    KiReleaseSpinLock(&HalpSystemInterruptLock);
    HalpRestoreInterrupts(Psr);
}


BOOLEAN
HalEnableSystemInterrupt (
    IN ULONG Vector,
    IN KIRQL Irql,
    IN KINTERRUPT_MODE InterruptMode
    )

/*++

Routine Description:

    This routine enables the specified system interrupt.

Arguments:

    Vector - Supplies the vector of the system interrupt that is enabled.

    Irql - Supplies the IRQL of the interrupting source.

    InterruptMode - Supplies the mode of the interrupt; LevelSensitive or
        Latched.

Return Value:

    TRUE if the system interrupt was enabled.

--*/

{

    ULONG Irq = Vector - DEVICE_VECTORS;
    ULONG Configuration;
    ULONG64 Psr;
    ULONG Bit;

    if ((Vector < DEVICE_VECTORS) || (Irq > HAL_MAXIMUM_GIC_VECTOR) ||
        (Irql <= DISPATCH_LEVEL) || (Irql > HIGH_LEVEL)) {
        return FALSE;
    }

    Bit = 1 << HAL_VECTOR_BIT(Irq);
    Psr = HalpDisableInterrupts();
    KiAcquireSpinLock(&HalpSystemInterruptLock);
    HalpVectorIrql[Irq] = Irql;
    HalpEnabled[Irq / 32] |= Bit;
    HAL_REG8(HAL_GICD_IPRIORITYR(Irq)) = HalpGicPriority(Irql);
    if (Irq >= HAL_GIC_FIRST_SPI) {
        HAL_REG8(HAL_GICD_ITARGETSR(Irq)) = 1;
        Configuration = HAL_REG(HAL_GICD_ICFGR(Irq / 16)) & ~(2 << ((Irq % 16) * 2));
        if (InterruptMode == Latched) {
            Configuration |= 2 << ((Irq % 16) * 2);
        }

        HAL_REG(HAL_GICD_ICFGR(Irq / 16)) = Configuration;
    }

    if ((HalpMasked[Irq / 32] & Bit) == 0) {
        HAL_REG(HAL_GICD_ISENABLER(Irq / 32)) = Bit;
    }

    HalpComputeLevelSources();
    KiReleaseSpinLock(&HalpSystemInterruptLock);
    HalpRestoreInterrupts(Psr);
    return TRUE;
}


ULONG
HalGetInterruptVector (
    IN INTERFACE_TYPE InterfaceType,
    IN ULONG BusNumber,
    IN ULONG BusInterruptLevel,
    IN ULONG BusInterruptVector,
    OUT PKIRQL Irql,
    OUT PKAFFINITY Affinity
    )

/*++

Routine Description:

    This function returns the system interrupt vector and IRQL level
    corresponding to the specified bus interrupt level and/or vector: the
    vector is the interrupt ID of the GIC, the level DEVICE_LEVEL unless the
    caller names one above it.

Return Value:

    The system interrupt vector, or zero if there is none.

--*/

{

    UNREFERENCED_PARAMETER(InterfaceType);
    UNREFERENCED_PARAMETER(BusNumber);

    if (BusInterruptVector > HAL_MAXIMUM_GIC_VECTOR) {
        *Affinity = 0;
        *Irql = 0;
        return 0;
    }

    *Affinity = 1;
    *Irql = ((BusInterruptLevel > DISPATCH_LEVEL) && (BusInterruptLevel < CLOCK_LEVEL)) ?
                (KIRQL)BusInterruptLevel : DEVICE_LEVEL;

    return DEVICE_VECTORS + BusInterruptVector;
}


VOID
HalRequestIpi (
    IN ULONG Mask
    )

/*++

Routine Description:

    Requests an interprocessor interrupt: there is one processor.

--*/

{
    UNREFERENCED_PARAMETER(Mask);
}
