/*++

Module Name:

    halint.c

Abstract:

    The system interrupts of the RISC-V HAL: the three interrupts of a
    processor (software, timer, external), and the PLIC behind the last, with
    the lazy IRQL of this port.

    IRQL is held in the PCR by the kernel (ke\riscv64\irql.s); the processor
    and the interrupt controller are not told of it. The HAL's dispatcher,
    which the kernel calls for every interrupt through
    PCR->InterruptRoutine[IRQ_VECTOR], does one of two things with an
    interrupt. If its level is above the current IRQL, it raises IRQL to it
    and calls the routine with interrupts enabled. If not, it puts the
    interrupt off and requests it at its level, and the kernel calls
    HalpUnmaskInterrupts when IRQL drops below that level.

    How each is put off:

        A device's interrupt is claimed from the PLIC, which then does not
        give it again until it is completed. One that is put off stays
        claimed. When IRQL allows it, the processor interrupts itself (the
        software interrupt) and the dispatcher calls the routine. So nothing
        is masked, and an edge is not lost.

        The timer's stays pending until it is set again: it is disabled in
        sie, and enabled when IRQL allows it.

        An interprocessor interrupt is a flag and the software interrupt. The
        flag stays, and the software interrupt is raised again.

    N.B. The PLIC ignores the completion of a source that is not enabled, and
         the source would then never interrupt again. A source is completed
         before it is disabled, and one that was disabled while its routine
         ran is enabled for the time of the completion.

    On a multiprocessor every device interrupt goes to the first processor.

Environment:

    Kernel mode.

--*/

#include "halp.h"

//
// The registers of the PLIC: the priority of a source; for each context (a
// mode of a processor) the enables of the sources, the threshold, and the
// register that claims and completes.
//

static PUCHAR HalpPlic;

#define HAL_PLIC_PRIORITY(Source)   (HalpPlic + 4 * (Source))
#define HAL_PLIC_ENABLE(Context, n) (HalpPlic + 0x2000 + 0x80 * (Context) + 4 * (n))
#define HAL_PLIC_THRESHOLD(Context) (HalpPlic + 0x200000 + 0x1000 * (Context))
#define HAL_PLIC_CLAIM(Context)     (HalpPlic + 0x200004 + 0x1000 * (Context))

//
// (The priorities every PLIC has: three bits.)
//

#define HAL_PLIC_MAXIMUM_PRIORITY   7

//
// The vectors are DEVICE_VECTORS + the source, from 1 on.
//

#define HAL_MAXIMUM_SOURCE          HAL_MAXIMUM_GIC_VECTOR
#define HAL_SOURCE_BIT(Source)      (1UL << ((Source) & 31))

KSPIN_LOCK HalpSystemInterruptLock;
UCHAR HalpProcessorHart[MAXIMUM_PROCESSORS];

//
// The level of each source, those enabled, those claimed and put off, and
// those of them that the software interrupt is to dispatch.
//

static KIRQL HalpVectorIrql[HAL_VECTOR_BANKS * 32];
static ULONG HalpEnabled[HAL_VECTOR_BANKS];
static ULONG HalpHeld[HAL_VECTOR_BANKS];
static ULONG HalpReady[HAL_VECTOR_BANKS];

//
// Of each processor: an interprocessor interrupt was sent to it; its own
// interrupts that are put off.
//

static volatile LONG HalpIpiSent[MAXIMUM_PROCESSORS];
static ULONG HalpPutOff[MAXIMUM_PROCESSORS];

#define HAL_PUT_OFF_IPI     1
#define HAL_PUT_OFF_CLOCK   2

#define HalpPlicContext(Number) (HalpHarts[HalpProcessorHart[Number]].PlicContext)


static
VOID
HalpPlicEnable (
    IN ULONG Source,
    IN BOOLEAN Enable
    )

/*++

Routine Description:

    Enables or disables a source for the first processor. The caller has the
    lock.

--*/

{

    PUCHAR Register = HAL_PLIC_ENABLE(HalpPlicContext(0), Source / 32);

    if (Enable) {
        HAL_REG(Register) |= HAL_SOURCE_BIT(Source);

    } else {
        HAL_REG(Register) &= ~HAL_SOURCE_BIT(Source);
    }
}


static
VOID
HalpPlicComplete (
    IN ULONG Source
    )

/*++

Routine Description:

    Completes a source that was claimed, so that it can interrupt again.

--*/

{

    KiAcquireSpinLock(&HalpSystemInterruptLock);
    if ((HalpEnabled[Source / 32] & HAL_SOURCE_BIT(Source)) != 0) {
        HAL_REG(HAL_PLIC_CLAIM(HalpPlicContext(0))) = Source;

    } else {
        HalpPlicEnable(Source, TRUE);
        HAL_REG(HAL_PLIC_CLAIM(HalpPlicContext(0))) = Source;
        HalpPlicEnable(Source, FALSE);
    }

    KiReleaseSpinLock(&HalpSystemInterruptLock);
}


static
VOID
HalpDeviceInterrupt (
    IN ULONG Source,
    IN PKTRAP_FRAME TrapFrame
    )

/*++

Routine Description:

    Handles the interrupt of a source that was claimed: calls its routine, or
    puts it off.

--*/

{

    PHALP_INTERRUPT_ROUTINE Service;
    KIRQL OldIrql;
    KIRQL Irql;
    BOOLEAN Enabled;

    KiAcquireSpinLock(&HalpSystemInterruptLock);
    Irql = HalpVectorIrql[Source];
    Enabled = (BOOLEAN)((HalpEnabled[Source / 32] & HAL_SOURCE_BIT(Source)) != 0);
    if (Enabled && (Irql <= PCR->CurrentIrql)) {
        HalpHeld[Source / 32] |= HAL_SOURCE_BIT(Source);
        PCR->InterruptRequest |= 1 << Irql;
        KiReleaseSpinLock(&HalpSystemInterruptLock);
        return;
    }

    KiReleaseSpinLock(&HalpSystemInterruptLock);
    if (Enabled) {
        Service = (PHALP_INTERRUPT_ROUTINE)PCR->InterruptRoutine[DEVICE_VECTORS + Source];
        KeRaiseIrql(Irql, &OldIrql);
        _enable();
        Service((PVOID)Service, TrapFrame);
        _disable();
    }

    HalpPlicComplete(Source);
}


static
ULONG
HalpNextReady (
    VOID
    )

/*++

Routine Description:

    Takes the source of the highest level of those that were put off and can
    be dispatched now. If there are more, the software interrupt is raised
    again for them.

Return Value:

    The source, or zero if there is none.

--*/

{

    ULONG Source;
    ULONG Next = 0;
    ULONG Count = 0;

    KiAcquireSpinLock(&HalpSystemInterruptLock);
    for (Source = 1; Source <= HAL_MAXIMUM_SOURCE; Source += 1) {
        if (HalpReady[Source / 32] == 0) {
            Source |= 31;
            continue;
        }

        if ((HalpReady[Source / 32] & HAL_SOURCE_BIT(Source)) != 0) {
            Count += 1;
            if ((Next == 0) || (HalpVectorIrql[Source] > HalpVectorIrql[Next])) {
                Next = Source;
            }
        }
    }

    HalpReady[Next / 32] &= ~HAL_SOURCE_BIT(Next);
    KiReleaseSpinLock(&HalpSystemInterruptLock);
    if (Count > 1) {
        __riscv_set_csr(sip, HAL_SIE_SOFTWARE);
    }

    return Next;
}


static
VOID
HalpInterruptDispatch (
    IN PVOID Routine,
    IN PKTRAP_FRAME TrapFrame
    )

/*++

Routine Description:

    The interrupt dispatcher: called by the kernel for every interrupt, on
    the interrupt stack with interrupts disabled. It handles one interrupt.
    Another that is pending interrupts when this returns.

    (The kernel restores the IRQL of the interrupted code.)

Arguments:

    Routine - Supplies the address of this routine.

    TrapFrame - Supplies a pointer to the trap frame of the interrupt.

--*/

{

    ULONG64 Pending = __riscv_read_csr(sip) & __riscv_read_csr(sie);
    ULONG Number = PCR->Number;
    ULONG Source;
    KIRQL OldIrql;

    UNREFERENCED_PARAMETER(Routine);

    if ((Pending & HAL_SIE_SOFTWARE) != 0) {
        __riscv_clear_csr(sip, HAL_SIE_SOFTWARE);
        KeMemoryBarrier();

        if (InterlockedExchange((PLONG)&HalpIpiSent[Number], 0) != 0) {

            //
            // (The software interrupt may have been for a device's as well.)
            //

            if (Number == 0) {
                __riscv_set_csr(sip, HAL_SIE_SOFTWARE);
            }

            if (PCR->CurrentIrql >= IPI_LEVEL) {
                HalpPutOff[Number] |= HAL_PUT_OFF_IPI;
                PCR->InterruptRequest |= 1 << IPI_LEVEL;
                return;
            }

            KeRaiseIrql(IPI_LEVEL, &OldIrql);
            _enable();
            KeIpiInterrupt(TrapFrame);
            _disable();
            return;
        }

        if (Number == 0) {
            Source = HalpNextReady();
            if (Source != 0) {
                HalpDeviceInterrupt(Source, TrapFrame);
            }
        }

        return;
    }

    if ((Pending & HAL_SIE_TIMER) != 0) {
        if (PCR->CurrentIrql >= CLOCK2_LEVEL) {
            __riscv_clear_csr(sie, HAL_SIE_TIMER);
            HalpPutOff[Number] |= HAL_PUT_OFF_CLOCK;
            PCR->InterruptRequest |= 1 << CLOCK2_LEVEL;
            return;
        }

        KeRaiseIrql(CLOCK2_LEVEL, &OldIrql);
        HalpClockTick(TrapFrame);
        _disable();
        return;
    }

    if ((Pending & HAL_SIE_EXTERNAL) != 0) {
        Source = HAL_REG(HAL_PLIC_CLAIM(HalpPlicContext(Number)));
        if (Source == 0) {
            return;
        }

        if ((Source > HAL_MAXIMUM_SOURCE) || (Number != 0)) {
            HAL_REG(HAL_PLIC_CLAIM(HalpPlicContext(Number))) = Source;
            return;
        }

        HalpDeviceInterrupt(Source, TrapFrame);
    }
}


static
VOID
HalpUnmaskInterrupts (
    IN PVOID Routine,
    IN PKTRAP_FRAME TrapFrame
    )

/*++

Routine Description:

    Called by the kernel, with interrupts disabled, when IRQL drops below a
    level at which an interrupt was requested: the interrupts that were put
    off and whose level is now above the current IRQL interrupt again.

--*/

{

    KIRQL Irql = PCR->CurrentIrql;
    ULONG Number = PCR->Number;
    ULONG Source;
    BOOLEAN Ready = FALSE;

    UNREFERENCED_PARAMETER(Routine);
    UNREFERENCED_PARAMETER(TrapFrame);

    if (((HalpPutOff[Number] & HAL_PUT_OFF_IPI) != 0) && (Irql < IPI_LEVEL)) {
        HalpPutOff[Number] &= ~HAL_PUT_OFF_IPI;
        InterlockedExchange((PLONG)&HalpIpiSent[Number], 1);
        __riscv_set_csr(sip, HAL_SIE_SOFTWARE);
    }

    if (((HalpPutOff[Number] & HAL_PUT_OFF_CLOCK) != 0) && (Irql < CLOCK2_LEVEL)) {
        HalpPutOff[Number] &= ~HAL_PUT_OFF_CLOCK;
        __riscv_set_csr(sie, HAL_SIE_TIMER);
    }

    if (Number != 0) {
        return;
    }

    KiAcquireSpinLock(&HalpSystemInterruptLock);
    for (Source = 1; Source <= HAL_MAXIMUM_SOURCE; Source += 1) {
        if (HalpHeld[Source / 32] == 0) {
            Source |= 31;
            continue;
        }

        if (((HalpHeld[Source / 32] & HAL_SOURCE_BIT(Source)) != 0) &&
            (HalpVectorIrql[Source] > Irql)) {

            HalpHeld[Source / 32] &= ~HAL_SOURCE_BIT(Source);
            HalpReady[Source / 32] |= HAL_SOURCE_BIT(Source);
            Ready = TRUE;
        }
    }

    KiReleaseSpinLock(&HalpSystemInterruptLock);
    if (Ready) {
        __riscv_set_csr(sip, HAL_SIE_SOFTWARE);
    }
}


VOID
HalpInitializeProcessorInterrupts (
    VOID
    )

/*++

Routine Description:

    Initializes the interrupts of the current processor: the HAL's routines
    in its PCR, its context of the PLIC, its clock, and its enables.

--*/

{

    PKPCR Pcr = PCR;
    ULONG Number = Pcr->Number;
    ULONG Context = HalpPlicContext(Number);
    ULONG Bank;
    ULONG Irql;
    ULONG64 Enable;

    Enable = HalpDisableInterrupts();
    for (Bank = 0; Bank <= (HalpPlicSources / 32); Bank += 1) {
        HAL_REG(HAL_PLIC_ENABLE(Context, Bank)) = 0;
    }

    HAL_REG(HAL_PLIC_THRESHOLD(Context)) = 0;

    Pcr->InterruptRoutine[IRQ_VECTOR] = (PKINTERRUPT_ROUTINE)HalpInterruptDispatch;
    Pcr->ReservedVectors |= (1 << IRQ_VECTOR);
    for (Irql = DISPATCH_LEVEL + 1; Irql <= HIGH_LEVEL; Irql += 1) {
        Pcr->InterruptRoutine[Irql] = (PKINTERRUPT_ROUTINE)HalpUnmaskInterrupts;
        Pcr->ReservedVectors |= (1 << Irql);
    }

    HalpPutOff[Number] = 0;
    HalpIpiSent[Number] = 0;
    __riscv_clear_csr(sip, HAL_SIE_SOFTWARE);
    HalpStartProcessorClock();
    __riscv_write_csr(sie, HAL_SIE_SOFTWARE | HAL_SIE_TIMER | HAL_SIE_EXTERNAL);
    HalpRestoreInterrupts(Enable);
}


BOOLEAN
HalpInitializeInterrupts (
    VOID
    )

/*++

Routine Description:

    Maps and initializes the interrupt controller, and initializes the
    interrupts and the clock of the first processor.

Return Value:

    TRUE if the interrupt controller could be mapped.

--*/

{

    ULONG Context = HalpPlicContext(0);
    ULONG Length;
    ULONG Source;
    ULONG Index;

    //
    // The registers up to those of the last context of a processor: the
    // range the firmware gives may have more.
    //

    for (Index = 0; Index < HalpProcessorCount; Index += 1) {
        if (HalpHarts[Index].PlicContext > Context) {
            Context = HalpHarts[Index].PlicContext;
        }
    }

    Length = 0x200000 + 0x1000 * (Context + 1);
    if ((HalpPlicLength != 0) && (Length > HalpPlicLength)) {
        return FALSE;
    }

    HalpPlic = HalpMapEarly(HalpPlicPhysical, Length, TRUE);
    if (HalpPlic == NULL) {
        return FALSE;
    }

    KeInitializeSpinLock(&HalpSystemInterruptLock);
    for (Source = 1; Source <= HalpPlicSources; Source += 1) {
        HAL_REG(HAL_PLIC_PRIORITY(Source)) = 0;
    }

    HalpStartClock();
    HalpInitializeProcessorInterrupts();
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

    ULONG Source = Vector - DEVICE_VECTORS;
    ULONG64 Enable;
    ULONG Bit;

    UNREFERENCED_PARAMETER(Irql);

    if ((Vector <= DEVICE_VECTORS) || (Source > HAL_MAXIMUM_SOURCE)) {
        return;
    }

    Bit = HAL_SOURCE_BIT(Source);
    Enable = HalpDisableInterrupts();
    KiAcquireSpinLock(&HalpSystemInterruptLock);

    //
    // One that is put off is given back, while it is enabled.
    //

    if (((HalpHeld[Source / 32] | HalpReady[Source / 32]) & Bit) != 0) {
        HalpHeld[Source / 32] &= ~Bit;
        HalpReady[Source / 32] &= ~Bit;
        HAL_REG(HAL_PLIC_CLAIM(HalpPlicContext(0))) = Source;
    }

    HalpEnabled[Source / 32] &= ~Bit;
    HalpPlicEnable(Source, FALSE);
    HAL_REG(HAL_PLIC_PRIORITY(Source)) = 0;
    KiReleaseSpinLock(&HalpSystemInterruptLock);
    HalpRestoreInterrupts(Enable);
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
        Latched. How a source is wired is fixed in the PLIC, and is the same
        to software.

Return Value:

    TRUE if the system interrupt was enabled.

--*/

{

    ULONG Source = Vector - DEVICE_VECTORS;
    ULONG64 Enable;

    UNREFERENCED_PARAMETER(InterruptMode);

    if ((Vector <= DEVICE_VECTORS) || (Source > HAL_MAXIMUM_SOURCE) ||
        (Source > HalpPlicSources) ||
        (Irql <= DISPATCH_LEVEL) || (Irql > HIGH_LEVEL)) {

        return FALSE;
    }

    Enable = HalpDisableInterrupts();
    KiAcquireSpinLock(&HalpSystemInterruptLock);
    HalpVectorIrql[Source] = Irql;
    HalpEnabled[Source / 32] |= HAL_SOURCE_BIT(Source);

    //
    // (In this order: QEMU's PLIC looks for what is pending when a priority
    // is written, and not when a source is enabled.)
    //

    HalpPlicEnable(Source, TRUE);
    HAL_REG(HAL_PLIC_PRIORITY(Source)) =
        (Irql > HAL_PLIC_MAXIMUM_PRIORITY) ? HAL_PLIC_MAXIMUM_PRIORITY : Irql;

    KiReleaseSpinLock(&HalpSystemInterruptLock);
    HalpRestoreInterrupts(Enable);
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
    vector is the source of the PLIC, the level DEVICE_LEVEL unless the
    caller names one above it.

Return Value:

    The system interrupt vector, or zero if there is none.

--*/

{

    UNREFERENCED_PARAMETER(InterfaceType);
    UNREFERENCED_PARAMETER(BusNumber);

    if ((BusInterruptVector == 0) || (BusInterruptVector > HAL_MAXIMUM_SOURCE)) {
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
    IN KAFFINITY Mask
    )

/*++

Routine Description:

    Requests an interprocessor interrupt on a set of processors, by the
    firmware.

Arguments:

    Mask - Supplies the set of processors.

--*/

{

    ULONG64 Harts = 0;
    ULONG64 HartId;
    ULONG Number;

    for (Number = 0; (Number < MAXIMUM_PROCESSORS) && (Mask != 0); Number += 1, Mask >>= 1) {
        if ((Mask & 1) == 0) {
            continue;
        }

        InterlockedExchange((PLONG)&HalpIpiSent[Number], 1);
        HartId = HalpHarts[HalpProcessorHart[Number]].HartId;
        if (HartId < 64) {
            Harts |= (ULONG64)1 << HartId;

        } else {
            HalpSbiCall(SBI_IPI, SBI_IPI_SEND, 1, HartId, 0);
        }
    }

    if (Harts != 0) {
        HalpSbiCall(SBI_IPI, SBI_IPI_SEND, Harts, 0, 0);
    }
}
