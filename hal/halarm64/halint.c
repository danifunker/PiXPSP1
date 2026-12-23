/*++

Module Name:

    halint.c

Abstract:

    The system interrupts of the ARM64 HAL: a GIC of version 2 or 3, with
    the lazy IRQL of this port (the 32-bit HAL's sysint.c, its GIC-400
    part).

    Version 3 (what a virtual machine under a hypervisor has, and QEMU's
    virt machine with gic-version=3) differs in three places, and the rest
    is the same code: a processor's own interrupts are in its redistributor
    (HalpGicPrivate, halp.h), which has to be found among the others by the
    processor's affinity and woken; the interface is system registers
    (HalpGicAcknowledge and its neighbours here); and a shared interrupt is
    routed, and a software interrupt sent, by affinity, not by a set of
    processor bits. Interrupts are of group 1 throughout, as the interface
    of group 1 is the one a guest has. No LPIs, no ITS: no message
    signalled interrupts.

    IRQL is held in the PCR by the kernel (ke\arm64\irql.asm); the interrupt
    controller is not told of it. The HAL's dispatcher, which the kernel
    calls for every interrupt through PCR->InterruptRoutine[IRQ_VECTOR],
    takes the interrupt from the controller: if its level is above the
    current IRQL it raises IRQL to it and calls the routine connected to the
    vector, with interrupts enabled; otherwise it masks the source and
    records the interrupt as requested at its level, and the kernel calls
    HalpUnmaskInterrupts when IRQL drops below that level, which unmasks the
    source so that it interrupts again.

    On a multiprocessor every device interrupt (a shared interrupt of the
    GIC) is routed to the first processor. The interrupts below 32 are each
    processor's own (the timer; the software interrupts, of which the first
    is the interprocessor interrupt), with their enable bits in each
    processor's view of the distributor: what is masked and requested of
    them is kept for each processor. A software interrupt cannot be
    disabled: one that comes at or above its level is recorded, and sent
    again to the processor itself when IRQL drops.

Environment:

    Kernel mode.

--*/

#include "halp.h"
#include "stdio.h"

PUCHAR HalpGicDistributor;
PUCHAR HalpGicInterface;
PUCHAR HalpGicPrivate[MAXIMUM_PROCESSORS];

static PUCHAR HalpGicRedistributors;
static ULONG64 HalpGicAffinity[MAXIMUM_PROCESSORS];

#define HAL_GIC_V3 (HalpGicVersion == 3)

KSPIN_LOCK HalpSystemInterruptLock;

//
// The IRQL each system interrupt vector was enabled at; by bank, the enabled
// sources, those masked for IRQL and those of them that are requested; and,
// for each IRQL, the enabled sources at or below it.
//

// Index by hardware ID until crossing the NT interrupt routine boundary.
static KIRQL HalpVectorIrql[HAL_PI5_BANKS * 32];
static ULONG HalpBankCount = HAL_VECTOR_BANKS;
static ULONG HalpEnabled[HAL_PI5_BANKS];
static ULONG HalpMasked[HAL_PI5_BANKS];
static ULONG HalpRequested[HAL_PI5_BANKS];
static ULONG HalpMaskedPrivate[MAXIMUM_PROCESSORS];
static ULONG HalpRequestedPrivate[MAXIMUM_PROCESSORS];

//
// The bit of each processor in the GIC's sets of processors (a shared
// interrupt's targets, the targets of a software interrupt).
//

static UCHAR HalpGicProcessor[MAXIMUM_PROCESSORS];

#define HAL_GIC_SOFTWARE_VECTORS 0x0000FFFF     // of the first bank
#define HAL_IPI_VECTOR 0                        // the software interrupt of the IPI
static ULONG HalpLevelSources[HIGH_LEVEL + 1][HAL_PI5_BANKS];

//
// The GIC's priority of an IRQL (a lower value is a higher priority; the
// non-secure view of a GIC may hold only sixteen levels).
//

#define HalpGicPriority(Irql) ((UCHAR)(0xF0 - ((Irql) << 4)))


static
VOID
HalpSetGicPriority (
    ULONG Vector,
    KIRQL Irql
    )
{
    ULONG Shift;
    ULONG Value;

    if (!HalpBcm2712) {
        HAL_REG8(HAL_GICD_IPRIORITYR(Vector)) = HalpGicPriority(Irql);
        return;
    }

    // Use aligned distributor accesses. Shared priorities are updated
    // under HalpSystemInterruptLock. The first 32 IDs are per CPU.
    Shift = (Vector & 3) * 8;
    Value = HAL_REG(HAL_GICD_IPRIORITYR(Vector & ~3));
    Value = (Value & ~(0xffUL << Shift)) | ((ULONG)HalpGicPriority(Irql) << Shift);
    HAL_REG(HAL_GICD_IPRIORITYR(Vector & ~3)) = Value;
}


static
VOID
HalpComputeLevelSources (
    VOID
    )

{

    ULONG Vector;
    ULONG Irql;

    RtlZeroMemory(HalpLevelSources, sizeof(HalpLevelSources));
    for (Vector = 0; Vector < HalpBankCount * 32; Vector += 1) {
        if ((HalpEnabled[Vector / 32] & (1 << HAL_VECTOR_BIT(Vector))) == 0) {
            continue;
        }

        for (Irql = HalpVectorIrql[Vector]; Irql <= HIGH_LEVEL; Irql += 1) {
            HalpLevelSources[Irql][Vector / 32] |= 1 << HAL_VECTOR_BIT(Vector);
        }
    }
}


static
UCHAR
HalpGicCurrentProcessor (
    VOID
    )

/*++

Routine Description:

    Returns the bit of the current processor in the GIC's sets of
    processors: what the target fields of the processor's own interrupts
    read as. (Not every implementation gives it in each of them: QEMU's in
    the last three only.)

--*/

{

    ULONG Vector;
    UCHAR Targets;

    for (Vector = 0; Vector < HAL_GIC_FIRST_SPI; Vector += 1) {
        Targets = HAL_REG8(HAL_GICD_ITARGETSR(Vector));
        if (Targets != 0) {
            return Targets;
        }
    }

    return 0;
}


static
VOID
HalpGicInterfaceInitialize (
    VOID
    )

/*++

Routine Description:

    Initializes the interface of the GIC of the current processor: every
    priority the HAL uses passes, no priority is grouped, interrupts are
    signalled.

--*/

{

    if (HAL_GIC_V3) {
        _WriteStatusReg(HAL_ICC_SRE_EL1, _ReadStatusReg(HAL_ICC_SRE_EL1) | 1);
        _WriteStatusReg(HAL_ICC_PMR_EL1, 0xF0);
        _WriteStatusReg(HAL_ICC_BPR1_EL1, 0);
        _WriteStatusReg(HAL_ICC_IGRPEN1_EL1, 1);
        return;
    }

    HAL_REG(HAL_GICC_PMR) = 0xF0;
    HAL_REG(HAL_GICC_BPR) = 0;
    HAL_REG(HAL_GICC_CTLR) = 1;
    if (HalpBcm2712) {
        __dsb(_ARM64_BARRIER_SY);
        __isb(_ARM64_BARRIER_SY);
    }
}

#define HalpGicAcknowledge() \
    (HAL_GIC_V3 ? (ULONG)_ReadStatusReg(HAL_ICC_IAR1_EL1) : HAL_REG(HAL_GICC_IAR))

#define HalpGicEndOfInterrupt(Acknowledge) \
    { if (HAL_GIC_V3) { _WriteStatusReg(HAL_ICC_EOIR1_EL1, (Acknowledge)); } \
      else { HAL_REG(HAL_GICC_EOIR) = (Acknowledge); } }

static
VOID
HalpGicSoftwareInterrupt (
    IN ULONG Vector,
    IN ULONG64 Affinity
    )

/*++

Routine Description:

    Sends a software interrupt to the processor of an affinity, on a GIC of
    version 3.

--*/

{

    _WriteStatusReg(HAL_ICC_SGI1R_EL1,
                    (((Affinity >> 32) & 0xFF) << 48) |
                    (((Affinity >> 16) & 0xFF) << 32) |
                    (((Affinity >> 8) & 0xFF) << 16) |
                    ((ULONG64)Vector << 24) |
                    ((ULONG64)1 << (Affinity & 0xF)));
}

static
BOOLEAN
HalpGicPrivateInitialize (
    VOID
    )

/*++

Routine Description:

    Finds where the own interrupts of the current processor are (see
    halp.h), and on a GIC of version 3 wakes the processor's redistributor
    and puts its interrupts in group 1.

Return Value:

    FALSE if the processor has no redistributor among those mapped.

--*/

{

    ULONG Number = PCR->Number;
    ULONG64 Affinity = _ReadStatusReg(HAL_GIC_MPIDR_EL1) & 0xFF00FFFFFFUI64;
    ULONG Packed = (ULONG)(((Affinity >> 32) & 0xFF) << 24) | (ULONG)(Affinity & 0xFFFFFF);
    PUCHAR Frame;
    ULONG Offset;
    ULONG Step;
    ULONG TypeLow;
    ULONG Count;

    HalpGicAffinity[Number] = Affinity;
    if (!HAL_GIC_V3) {
        HalpGicPrivate[Number] = HalpGicDistributor;
        return TRUE;
    }

    for (Offset = 0; Offset + 2 * HAL_GICR_FRAME <= HalpGicRedistributorLength; Offset += Step) {
        Frame = HalpGicRedistributors + Offset;
        TypeLow = HAL_REG(Frame + HAL_GICR_TYPER);

        //
        // (A redistributor with virtual LPIs has two frames more.)
        //

        Step = ((TypeLow & 2) != 0) ? 4 * HAL_GICR_FRAME : 2 * HAL_GICR_FRAME;
        if (HAL_REG(Frame + HAL_GICR_TYPER + 4) == Packed) {
            HAL_REG(Frame + HAL_GICR_WAKER) = HAL_REG(Frame + HAL_GICR_WAKER) & ~2;
            for (Count = 0; Count < 100000; Count += 1) {
                if ((HAL_REG(Frame + HAL_GICR_WAKER) & 4) == 0) {
                    break;
                }
            }

            HalpGicPrivate[Number] = Frame + HAL_GICR_FRAME;
            if (HalpVmware) {
                CHAR Text[120];

                sprintf(Text, "HAL: processor %lu (affinity %I64X): redistributor at offset %lX, type %lX\n",
                        Number, Affinity, Offset, TypeLow);
                HalpSerialOutput(Text);
            }

            HAL_REG(HAL_GICD_IGROUPR(0)) = 0xFFFFFFFF;
            
            //
            // (The software interrupts have enable bits here, which a GIC
            // of version 2 does not give them: they stay enabled, as the
            // rest of this module has them.)
            //

            HAL_REG(HAL_GICD_ICENABLER(0)) = ~(ULONG)HAL_GIC_SOFTWARE_VECTORS;
            HAL_REG(HAL_GICD_ISENABLER(0)) = HAL_GIC_SOFTWARE_VECTORS;
            return TRUE;
        }

        if ((TypeLow & 0x10) != 0) {
            break;
        }
    }

    if (HalpVmware) {
        CHAR Text[120];

        sprintf(Text, "HAL: processor %lu (affinity %I64X): no redistributor in %lX bytes, the first one is of %lX:%lX\n",
                Number, Affinity, HalpGicRedistributorLength,
                HAL_REG(HalpGicRedistributors + HAL_GICR_TYPER + 4), HAL_REG(HalpGicRedistributors + HAL_GICR_TYPER));
        HalpSerialOutput(Text);
    }

    return FALSE;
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
    //
    // (What a GIC of version 2 acknowledges has the sending processor of a
    // software interrupt above the interrupt's number.)
    //

    ULONG Acknowledge = HalpGicAcknowledge();
    ULONG Vector = Acknowledge & (HAL_GIC_V3 ? 0xFFFFFF : 0x3FF);
    ULONG Bit;
    KIRQL OldIrql;
    KIRQL Irql;

    UNREFERENCED_PARAMETER(Routine);

    if (HAL_TRACE && PCR->Number == 0) {
        static BOOLEAN FirstAck = TRUE;
        if (FirstAck) {
            CHAR Text[80];

            FirstAck = FALSE;
            sprintf(Text, "HAL: first GIC ack ID=%lu IRQL=%lu\n",
                    Vector, (ULONG)PCR->CurrentIrql);
            HalpSerialOutput(Text);
        }
    }

    if (Vector >= HAL_GIC_SPURIOUS) {
        return;
    }

    Bit = 1 << HAL_VECTOR_BIT(Vector);
    if ((HalpGicSlot(Vector) > HAL_MAXIMUM_GIC_VECTOR) ||
        (Vector >= HalpBankCount * 32) || ((HalpEnabled[Vector / 32] & Bit) == 0)) {
        HalpGicEndOfInterrupt(Acknowledge);
        return;
    }

    Irql = HalpVectorIrql[Vector];
    if (Irql <= PCR->CurrentIrql) {

        //
        // The interrupt is at or below the current IRQL: mask its source
        // and request it at its level.
        //

        KiAcquireSpinLock(&HalpSystemInterruptLock);
        if (Vector < HAL_GIC_FIRST_SPI) {
            HalpMaskedPrivate[PCR->Number] |= Bit;
            HalpRequestedPrivate[PCR->Number] |= Bit;

        } else {
            HalpMasked[Vector / 32] |= Bit;
            HalpRequested[Vector / 32] |= Bit;
        }

        if (Vector >= 16) {
            HAL_REG(HAL_GICD_ICENABLER(Vector / 32)) = Bit;
        }

        PCR->InterruptRequest |= 1 << Irql;
        KiReleaseSpinLock(&HalpSystemInterruptLock);
        HalpGicEndOfInterrupt(Acknowledge);
        return;
    }

    Service = (PHALP_INTERRUPT_ROUTINE)PCR->InterruptRoutine[DEVICE_VECTORS + HalpGicSlot(Vector)];
    KeRaiseIrql(Irql, &OldIrql);
    _enable();
    Service((PVOID)Service, TrapFrame);
    _disable();
    HalpGicEndOfInterrupt(Acknowledge);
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
    ULONG Number = PCR->Number;
    ULONG Unmask;
    ULONG Bank;
    ULONG Vector;

    UNREFERENCED_PARAMETER(Routine);
    UNREFERENCED_PARAMETER(TrapFrame);

    KiAcquireSpinLock(&HalpSystemInterruptLock);

    //
    // The processor's own interrupts: a software interrupt is sent again
    // to the processor itself.
    //

    Unmask = HalpRequestedPrivate[Number] & ~HalpLevelSources[Irql][0];
    HalpRequestedPrivate[Number] &= ~Unmask;
    HalpMaskedPrivate[Number] &= ~Unmask;
    Unmask &= HalpEnabled[0];
    if ((Unmask & ~HAL_GIC_SOFTWARE_VECTORS) != 0) {
        HAL_REG(HAL_GICD_ISENABLER(0)) = Unmask & ~HAL_GIC_SOFTWARE_VECTORS;
    }

    for (Vector = 0; Vector < 16; Vector += 1) {
        if ((Unmask & (1 << Vector)) != 0) {
            if (HAL_GIC_V3) {
                HalpGicSoftwareInterrupt(Vector, HalpGicAffinity[Number]);
            } else {
                HAL_REG(HAL_GICD_SGIR) = (2 << 24) | Vector;
            }
        }
    }

    //
    // The shared interrupts, which all go to the first processor.
    //

    for (Bank = 1; (Number == 0) && (Bank < HalpBankCount); Bank += 1) {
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

    if (HalpBcmInterrupts) {
        return HalpBcmInitializeInterrupts();
    }

    if (HAL_GIC_V3) {

        //
        // The distributor with its routing registers, and the
        // redistributors of the processors the firmware names.
        //

        Bank = ((HalpProcessorCount != 0) ? HalpProcessorCount : 1) * 4 * HAL_GICR_FRAME;
        if (HalpGicRedistributorLength > Bank) {
            HalpGicRedistributorLength = Bank;
        }

        HalpGicDistributor = HalpMapEarly(HalpGicDistributorPhysical, 0x10000, TRUE);
        HalpGicRedistributors = HalpMapEarly(HalpGicRedistributorPhysical, HalpGicRedistributorLength, TRUE);
        if ((HalpGicDistributor == NULL) || (HalpGicRedistributors == NULL)) {
            return FALSE;
        }

        //
        // Affinity routing first; group 1 is enabled below, with every
        // shared interrupt in it.
        //

        HAL_REG(HAL_GICD_CTLR) = 0;
        HAL_REG(HAL_GICD_CTLR) = 0x10;
        if (HalpGicPrivateInitialize() == FALSE) {
            return FALSE;
        }

    } else {
        HalpGicDistributor = HalpMapEarly(HalpGicDistributorPhysical, PAGE_SIZE, TRUE);
        HalpGicInterface = HalpMapEarly(HalpGicInterfacePhysical, PAGE_SIZE, TRUE);
        if ((HalpGicDistributor == NULL) || (HalpGicInterface == NULL)) {
            return FALSE;
        }

        HalpGicPrivateInitialize();
    }

    if (HalpBcm2712) {
        ULONG Banks = (HAL_REG(HAL_GICD_TYPER) & 31) + 1;
        CHAR Text[64];

        sprintf(Text, "Pi 5 HAL: GICD has %lu banks, need %lu for SD\n", Banks, (ULONG)HAL_PI5_BANKS);
        HalpSerialOutput(Text);
        if (Banks < HAL_PI5_BANKS) {
            return FALSE;
        }
        HalpBankCount = HAL_PI5_BANKS;
    }
    KeInitializeSpinLock(&HalpSystemInterruptLock);
    for (Bank = 0; Bank < HalpBankCount; Bank += 1) {
        HAL_REG(HAL_GICD_ICENABLER(Bank)) =
            (HAL_GIC_V3 && (Bank == 0)) ? ~(ULONG)HAL_GIC_SOFTWARE_VECTORS : 0xFFFFFFFF;
        if (HAL_GIC_V3 && (Bank != 0)) {
            HAL_REG(HAL_GICD_IGROUPR(Bank)) = 0xFFFFFFFF;
        }
    }

    HAL_REG(HAL_GICD_CTLR) = HAL_GIC_V3 ? 0x12 : 1;
    HalpGicInterfaceInitialize();

    Pcr->InterruptRoutine[IRQ_VECTOR] = (PKINTERRUPT_ROUTINE)HalpGicInterruptDispatch;
    Pcr->ReservedVectors |= (1 << IRQ_VECTOR);
    for (Irql = DISPATCH_LEVEL + 1; Irql <= HIGH_LEVEL; Irql += 1) {
        Pcr->InterruptRoutine[Irql] = (PKINTERRUPT_ROUTINE)HalpUnmaskInterrupts;
        Pcr->ReservedVectors |= (1 << Irql);
    }

    if (!HAL_GIC_V3) {
        HalpGicProcessor[0] = HalpGicCurrentProcessor();
    }

    if (HalpGicProcessor[0] == 0) {
        HalpGicProcessor[0] = 1;
    }

#if !defined(NT_UP)

    //
    // The interprocessor interrupt: a software interrupt of the GIC.
    //

    HalpVectorIrql[HAL_IPI_VECTOR] = IPI_LEVEL;
    HalpEnabled[0] |= 1 << HAL_IPI_VECTOR;
    HalpSetGicPriority(HAL_IPI_VECTOR, IPI_LEVEL);
    HalpComputeLevelSources();
    Pcr->InterruptRoutine[DEVICE_VECTORS + HAL_IPI_VECTOR] = (PKINTERRUPT_ROUTINE)HalpIpiInterrupt;

#endif

    HalpStartClock();
    return TRUE;
}


#if !defined(NT_UP)


VOID
HalpIpiInterrupt (
    IN PVOID Routine,
    IN PKTRAP_FRAME TrapFrame
    )

/*++

Routine Description:

    The interprocessor interrupt, at IPI_LEVEL: the kernel's.

--*/

{
    UNREFERENCED_PARAMETER(Routine);

    KeIpiInterrupt(TrapFrame);
}


VOID
HalpInitializeProcessorInterrupts (
    VOID
    )

/*++

Routine Description:

    Initializes the interrupts of a processor other than the first, on that
    processor: its interface of the GIC, the HAL's interrupt routines in its
    PCR, its own interrupts as they are enabled on the first processor (the
    interprocessor interrupt, the timer), and its clock.

--*/

{

    PKPCR Pcr = PCR;
    ULONG Number = Pcr->Number;
    ULONG Vector;
    ULONG Irql;
    ULONG64 Psr;

    if (HalpBcmInterrupts) {
        HalpBcmInitializeProcessorInterrupts();
        return;
    }

    Psr = HalpDisableInterrupts();
    KiAcquireSpinLock(&HalpSystemInterruptLock);
    HalpGicPrivateInitialize();
    HAL_REG(HAL_GICD_ICENABLER(0)) = HAL_GIC_V3 ? ~(ULONG)HAL_GIC_SOFTWARE_VECTORS : 0xFFFFFFFF;
    if (!HAL_GIC_V3) {
        HalpGicProcessor[Number] = HalpGicCurrentProcessor();
    }

    if (HalpGicProcessor[Number] == 0) {
        HalpGicProcessor[Number] = (UCHAR)(1 << Number);
    }
    HalpMaskedPrivate[Number] = 0;
    HalpRequestedPrivate[Number] = 0;
    for (Vector = 0; Vector < HAL_GIC_FIRST_SPI; Vector += 1) {
        if ((HalpEnabled[0] & (1 << Vector)) != 0) {
            HalpSetGicPriority(Vector, HalpVectorIrql[Vector]);
        }
    }

    HalpGicInterfaceInitialize();
    Pcr->InterruptRoutine[IRQ_VECTOR] = (PKINTERRUPT_ROUTINE)HalpGicInterruptDispatch;
    Pcr->ReservedVectors |= (1 << IRQ_VECTOR);
    for (Irql = DISPATCH_LEVEL + 1; Irql <= HIGH_LEVEL; Irql += 1) {
        Pcr->InterruptRoutine[Irql] = (PKINTERRUPT_ROUTINE)HalpUnmaskInterrupts;
        Pcr->ReservedVectors |= (1 << Irql);
    }

    Pcr->InterruptRoutine[DEVICE_VECTORS + HAL_IPI_VECTOR] = (PKINTERRUPT_ROUTINE)HalpIpiInterrupt;
    HalpStartProcessorClock();
    if ((HalpEnabled[0] & ~HAL_GIC_SOFTWARE_VECTORS) != 0) {
        HAL_REG(HAL_GICD_ISENABLER(0)) = HalpEnabled[0] & ~HAL_GIC_SOFTWARE_VECTORS;
    }

    KiReleaseSpinLock(&HalpSystemInterruptLock);
    HalpRestoreInterrupts(Psr);
}

#endif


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

    if (HalpBcmInterrupts) {
        HalpBcmDisableSystemInterrupt(Irq);
        return;
    }

    Irq = HalpGicId(Irq);
    Bit = 1 << HAL_VECTOR_BIT(Irq);
    Psr = HalpDisableInterrupts();
    KiAcquireSpinLock(&HalpSystemInterruptLock);
    HalpEnabled[Irq / 32] &= ~Bit;
    if (Irq < HAL_GIC_FIRST_SPI) {
        HalpMaskedPrivate[PCR->Number] &= ~Bit;
        HalpRequestedPrivate[PCR->Number] &= ~Bit;

    } else {
        HalpMasked[Irq / 32] &= ~Bit;
        HalpRequested[Irq / 32] &= ~Bit;
    }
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

    if (HalpBcmInterrupts) {
        return HalpBcmEnableSystemInterrupt(Irq, Irql);
    }

    Irq = HalpGicId(Irq);
    Bit = 1 << HAL_VECTOR_BIT(Irq);
    Psr = HalpDisableInterrupts();
    KiAcquireSpinLock(&HalpSystemInterruptLock);
    HalpVectorIrql[Irq] = Irql;
    HalpEnabled[Irq / 32] |= Bit;
    HalpSetGicPriority(Irq, Irql);
    if (Irq >= HAL_GIC_FIRST_SPI) {
        if (HAL_GIC_V3) {
            *(volatile ULONG64 *)HAL_GICD_IROUTER(Irq) = HalpGicAffinity[0];
        } else {
            HAL_REG8(HAL_GICD_ITARGETSR(Irq)) = HalpGicProcessor[0];
        }
        Configuration = HAL_REG(HAL_GICD_ICFGR(Irq / 16)) & ~(2 << ((Irq % 16) * 2));
        if (InterruptMode == Latched) {
            Configuration |= 2 << ((Irq % 16) * 2);
        }

        HAL_REG(HAL_GICD_ICFGR(Irq / 16)) = Configuration;
    }

    if (((Irq < HAL_GIC_FIRST_SPI) ?
            (HalpMaskedPrivate[PCR->Number] & Bit) : (HalpMasked[Irq / 32] & Bit)) == 0) {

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

    if ((HalpBcm2712 && BusInterruptVector == HAL_PI5_SD_SLOT) ||
        (HalpGicSlot(BusInterruptVector) > HAL_MAXIMUM_GIC_VECTOR)) {
        *Affinity = 0;
        *Irql = 0;
        return 0;
    }

    *Affinity = 1;
    *Irql = ((BusInterruptLevel > DISPATCH_LEVEL) && (BusInterruptLevel < CLOCK_LEVEL)) ?
                (KIRQL)BusInterruptLevel : DEVICE_LEVEL;

    return DEVICE_VECTORS + HalpGicSlot(BusInterruptVector);
}


VOID
HalRequestIpi (
    IN ULONG Mask
    )

/*++

Routine Description:

    Requests an interprocessor interrupt on a set of processors: a software
    interrupt of the GIC.

Arguments:

    Mask - Supplies the set of processors.

--*/

{

    ULONG Targets = 0;
    ULONG Number;

#if !defined(NT_UP)

    if (HalpBcmInterrupts) {
        HalpBcmRequestIpi(Mask);
        return;
    }

#endif

    for (Number = 0; (Number < MAXIMUM_PROCESSORS) && (Mask != 0); Number += 1, Mask >>= 1) {
        if ((Mask & 1) != 0) {
            if (HAL_GIC_V3) {
                HalpGicSoftwareInterrupt(HAL_IPI_VECTOR, HalpGicAffinity[Number]);
            } else {
                Targets |= HalpGicProcessor[Number];
            }
        }
    }

    if (Targets != 0) {
        HAL_REG(HAL_GICD_SGIR) = (Targets << 16) | HAL_IPI_VECTOR;
    }
}
