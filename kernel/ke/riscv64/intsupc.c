/*++

Module Name:

    intsupc.c

Abstract:

    Interrupt object support of the RISC-V 64 kernel: the synchronization of a
    routine with an interrupt, and the dispatchers of an interrupt object
    (the 32-bit port's ke\arm\intsup.asm, KE\MIPS\XXINTSUP.S, in C).

    A routine in PCR->InterruptRoutine[] is called by the HAL's interrupt
    dispatcher with the trap frame as its second argument. For a connected
    interrupt object the routine is the object's dispatch code, a copy of
    KiInterruptTemplate (miscs.s), which goes on in the object's
    dispatcher, one of the routines here, with the interrupt object and the
    trap frame. (The kernel declares the dispatchers without arguments, as
    the routines of assembly they are elsewhere: the names it declares are
    branches to these in miscs.s.)

    A trap saves every floating register of the interrupted code in its
    trap frame, so an interrupt object that asks for the floating state to
    be saved needs nothing more: the floating dispatch is the plain one.

Environment:

    Kernel mode only.

--*/

#include "ki.h"


BOOLEAN
KeSynchronizeExecution (
    IN PKINTERRUPT Interrupt,
    IN PKSYNCHRONIZE_ROUTINE SynchronizeRoutine,
    IN PVOID SynchronizeContext
    )

/*++

Routine Description:

    This function synchronizes the execution of the specified routine with
    the execution of the service routine associated with the specified
    interrupt object: IRQL is raised to the synchronization level of the
    object and, on a multiprocessor, its spin lock acquired, the routine is
    called with the context, the lock released and IRQL lowered to its
    previous value.

Arguments:

    Interrupt - Supplies a pointer to a control object of type interrupt.

    SynchronizeRoutine - Supplies a pointer to a function whose execution
       is to be synchronized with the execution of the service routine
       associated with the specified interrupt object.

    SynchronizeContext - Supplies a pointer to an arbitrary data structure
       which is to be passed to the function specified by the
       SynchronizeRoutine parameter.

Return Value:

    The value returned by the SynchronizeRoutine function.

--*/

{

    KIRQL OldIrql;
    BOOLEAN Result;

    KeRaiseIrql(Interrupt->SynchronizeIrql, &OldIrql);
    KiAcquireSpinLock(Interrupt->ActualLock);
    Result = (SynchronizeRoutine)(SynchronizeContext);
    KiReleaseSpinLock(Interrupt->ActualLock);
    KeLowerIrql(OldIrql);
    return Result;
}


VOID
KiRiscv64InterruptDispatchSame (
    IN PKINTERRUPT Interrupt,
    IN PKTRAP_FRAME TrapFrame
    )

/*++

Routine Description:

    An interrupt on a vector connected to an interrupt object whose
    synchronization level is the interrupt source level (and of an object
    that asks for the floating state to be saved): the service routine is
    called, on a multiprocessor with the spin lock of the object acquired.

Arguments:

    Interrupt - Supplies a pointer to the interrupt object.

    TrapFrame - Supplies a pointer to the trap frame of the interrupt.

--*/

{

    UNREFERENCED_PARAMETER(TrapFrame);

    KiAcquireSpinLock(Interrupt->ActualLock);
    (Interrupt->ServiceRoutine)(Interrupt, Interrupt->ServiceContext);
    KiReleaseSpinLock(Interrupt->ActualLock);
}


VOID
KiRiscv64InterruptDispatchRaise (
    IN PKINTERRUPT Interrupt,
    IN PKTRAP_FRAME TrapFrame
    )

/*++

Routine Description:

    An interrupt on a vector connected to an interrupt object whose
    synchronization level is above the interrupt source level: the service
    routine is called at the synchronization level.

Arguments:

    Interrupt - Supplies a pointer to the interrupt object.

    TrapFrame - Supplies a pointer to the trap frame of the interrupt.

--*/

{

    KIRQL OldIrql;

    UNREFERENCED_PARAMETER(TrapFrame);

    KeRaiseIrql(Interrupt->SynchronizeIrql, &OldIrql);
    KiAcquireSpinLock(Interrupt->ActualLock);
    (Interrupt->ServiceRoutine)(Interrupt, Interrupt->ServiceContext);
    KiReleaseSpinLock(Interrupt->ActualLock);
    KeLowerIrql(OldIrql);
}


VOID
KiRiscv64ChainedDispatch (
    IN PKINTERRUPT Interrupt,
    IN PKTRAP_FRAME TrapFrame
    )

/*++

Routine Description:

    An interrupt on a vector connected to more than one interrupt object:
    the list of connected objects is walked and each service routine called
    at the object's synchronization level. A level sensitive interrupt stops
    at the first routine that handles it; a latched one traverses the whole
    chain.

Arguments:

    Interrupt - Supplies a pointer to the first interrupt object of the
        vector.

    TrapFrame - Supplies a pointer to the trap frame of the interrupt.

--*/

{

    PLIST_ENTRY ListHead = &Interrupt->InterruptListEntry;
    PLIST_ENTRY Entry = ListHead;
    PKINTERRUPT Object;
    KIRQL SourceIrql = Interrupt->Irql;
    KINTERRUPT_MODE Mode = Interrupt->Mode;
    KIRQL OldIrql;
    BOOLEAN Handled;

    UNREFERENCED_PARAMETER(TrapFrame);

    do {
        Object = CONTAINING_RECORD(Entry, KINTERRUPT, InterruptListEntry);
        if (Object->SynchronizeIrql != SourceIrql) {
            KeRaiseIrql(Object->SynchronizeIrql, &OldIrql);
        }

        KiAcquireSpinLock(Object->ActualLock);
        Handled = (Object->ServiceRoutine)(Object, Object->ServiceContext);
        KiReleaseSpinLock(Object->ActualLock);
        if (Object->SynchronizeIrql != SourceIrql) {
            KeLowerIrql(SourceIrql);
        }

        Entry = Entry->Flink;
        if ((Handled != FALSE) && (Mode == LevelSensitive)) {
            break;
        }

    } while (Entry != ListHead);
}
