/*++

Module Name:

    ctxswc.c

Abstract:

    The context switch of the ARM64 kernel: unlock dispatcher database, swap
    context, the dispatch interrupt, the retirement of the DPC list and the
    idle loop, as KE\AMD64\CTXSWAP.ASM of XP and the 32-bit port's
    ke\arm\ctxsw.asm and armstart.asm have them (the selection of the next
    thread is KiSwapThread of KE\THREDSUP.C).

    The 32-bit port wrote these in assembly, as MIPS did. Here they are C
    around one assembly routine, KiSwapStacks (miscs.asm), which saves the
    nonvolatile state of the calling thread in an exception frame on its
    kernel stack and returns on the stack of the next thread: to that
    thread's own call of KiSwapStacks, or for a new thread to
    KiThreadStartup. So a context switch is a call, and what a routine here
    knows after the call is what it knew when its thread was switched from:
    its own local variables, not those of the thread that just ran. Whatever
    the next thread needs is therefore done before the stacks are swapped,
    with interrupts disabled: the processor's current thread, stack bounds
    and TEB, the address space, the request of an APC interrupt for a kernel
    APC pending. After the call a thread only puts interrupts back and
    looks at its own state.

    The idle thread needs no frame of its own for this: it calls and is
    returned to like any other thread.

    The dispatcher database is locked at SYNCH_LEVEL, which is
    DISPATCH_LEVEL here, and a context switch runs at that level.

    A trap saves every floating register of the code it interrupts in its
    trap frame, and a thread that switches of its own accord keeps what the
    procedure call standard keeps (KiSwapStacks), so the dispatch interrupt
    saves no floating state itself.

    This is the uniprocessor kernel's context switch. What a multiprocessor
    needs beside it (the context swap lock taken before the dispatcher lock
    is released, the block of a swap from idle while a thread leaves another
    processor, the order of the stores the idle loop reads) is in the 32-bit
    port's ctxsw.asm and armstart.asm and is not written here yet.

Environment:

    Kernel mode only.

--*/

#include "ki.h"

#if !defined(NT_UP)
#error "the ARM64 context switch is written for the uniprocessor kernel only"
#endif

VOID
KiSwapStacks (
    IN PKTHREAD OldThread,
    IN PKTHREAD NewThread
    );

VOID
KiCallOnStack (
    IN PVOID Routine,
    IN ULONG_PTR Argument,
    IN PVOID Stack
    );

VOID
KiArm64SetTranslationBase (
    IN ULONG64 DirectoryTableBase
    );


BOOLEAN
KiSwapAddressSpace (
    IN PKPROCESS NewProcess
    )

/*++

Routine Description:

    This function makes the address space of a process the one in force.
    There are no address space identifiers yet: the translation buffer is
    flushed of the address space left.

Arguments:

    NewProcess - Supplies a pointer to the process.

Return Value:

    FALSE: no address space identifier rolled over.

--*/

{
    KiArm64SetTranslationBase(NewProcess->DirectoryTableBase[0]);
    PCR->CurrentPdr = NewProcess->DirectoryTableBase[0];
    return FALSE;
}


BOOLEAN
KiSwapProcess (
    IN PKPROCESS NewProcess,
    IN PKPROCESS OldProcess
    )

/*++

Routine Description:

    This function swaps the address space to another process (a thread
    attaches to it or detaches from it). Called at SYNCH_LEVEL with the
    dispatcher database locked.

Arguments:

    NewProcess - Supplies a pointer to the new process.

    OldProcess - Supplies a pointer to the old process.

Return Value:

    FALSE.

--*/

{

    BOOLEAN Enable;

    UNREFERENCED_PARAMETER(OldProcess);

    Enable = KiDisableInterrupts();
    KiSwapAddressSpace(NewProcess);
    KiRestoreInterrupts(Enable);
    return FALSE;
}


static
VOID
KiSwapContextInternal (
    IN PKPRCB Prcb,
    IN PKTHREAD OldThread,
    IN PKTHREAD NewThread
    )

/*++

Routine Description:

    This function swaps context from the previous thread to the next, which
    becomes this processor's current thread (in the PCR and in the user read
    only thread register; its TEB in the user read/write one). It is entered
    at SYNCH_LEVEL with the dispatcher database locked, and returns when the
    previous thread, the caller, runs again, at SYNCH_LEVEL with the
    dispatcher database unlocked.

    If the next thread has a kernel mode APC pending, an APC interrupt is
    requested for it. A context switch from a DPC routine is a bug check.

Arguments:

    Prcb - Supplies a pointer to the processor block.

    OldThread - Supplies a pointer to the previous thread, the caller.

    NewThread - Supplies a pointer to the next thread, already the current
        thread of the processor block.

--*/

{

    BOOLEAN Enable;
    PKPROCESS NewProcess;
    PKPCR Pcr;

    NewThread->State = Running;
    if (Prcb->DpcRoutineActive != 0) {
        KeBugCheck(ATTEMPTED_SWITCH_FROM_DPC);
    }

    //
    // Everything of the switch that is the next thread's is done here,
    // before the stacks are swapped, with interrupts disabled: the next
    // thread may be a new one, which does not come back to this routine.
    //

    Enable = KiDisableInterrupts();
    Pcr = PCR;
    Pcr->InitialStack = NewThread->InitialStack;
    Pcr->StackLimit = NewThread->StackLimit;
    Pcr->CurrentThread = NewThread;
    Pcr->Teb = NewThread->Teb;
    KiSetCurrentThread(NewThread);
    KiSetCurrentTeb(NewThread->Teb);

    NewProcess = NewThread->ApcState.Process;
    if (NewProcess != OldThread->ApcState.Process) {
        KiSwapAddressSpace(NewProcess);
    }

    Prcb->KeContextSwitches += 1;
    NewThread->ContextSwitches += 1;

    //
    // If the next thread has a kernel mode APC pending, request an APC
    // interrupt (it is only recorded, interrupts being disabled).
    //

    if (NewThread->ApcState.KernelApcPending != FALSE) {
        KiRequestSoftwareInterrupt(APC_LEVEL);
    }

    KiSwapStacks(OldThread, NewThread);

    //
    // The caller's thread runs again. (The arguments and Pcr are what they
    // were when it was switched from.)
    //

    KiRestoreInterrupts(Enable);
}


static
VOID
KiCancelApcInterrupt (
    VOID
    )

/*++

Routine Description:

    This function cancels the APC interrupt a context switch requested for a
    kernel APC that the current thread delivers itself.

--*/

{

    BOOLEAN Enable;
    PKPCR Pcr;

    Enable = KiDisableInterrupts();
    Pcr = PCR;
    Pcr->InterruptRequest &= ~(1 << APC_LEVEL);
    Pcr->Prcb->ApcBypassCount += 1;
    KiRestoreInterrupts(Enable);
}


BOOLEAN
FASTCALL
KiSwapContext (
    IN PKTHREAD Thread
    )

/*++

Routine Description:

    This routine swaps context to the thread KiSwapThread selected, at
    SYNCH_LEVEL with the dispatcher database locked; it becomes the current
    thread of the processor.

Arguments:

    Thread - Supplies a pointer to the thread to run.

Return Value:

    When the current thread runs again: TRUE if a kernel APC is pending and
    its wait IRQL is PASSIVE_LEVEL, its APC interrupt then not requested (the
    caller delivers it), FALSE otherwise.

--*/

{

    PKPRCB Prcb = KeGetCurrentPrcb();
    PKTHREAD OldThread = Prcb->CurrentThread;

    Prcb->CurrentThread = Thread;
    KiSwapContextInternal(Prcb, OldThread, Thread);

    if ((OldThread->ApcState.KernelApcPending != FALSE) &&
        (OldThread->WaitIrql == PASSIVE_LEVEL)) {
        KiCancelApcInterrupt();
        return TRUE;
    }

    return FALSE;
}


VOID
FASTCALL
KiUnlockDispatcherDatabase (
    IN KIRQL OldIrql
    )

/*++

Routine Description:

    This routine is entered at SYNCH_LEVEL with the dispatcher database
    locked. Its function is to either unlock the dispatcher database and
    return or initiate a context switch if another thread has been selected
    for execution. A context switch cannot be initiated if the previous IRQL
    is DISPATCH_LEVEL or above; then, unless a DPC routine is active, a
    dispatch interrupt is requested.

Arguments:

    OldIrql - Supplies the IRQL when the dispatcher database was locked.

--*/

{

    PKPRCB Prcb = KeGetCurrentPrcb();
    PKTHREAD OldThread;
    PKTHREAD NewThread;

    NewThread = Prcb->NextThread;
    if (NewThread != NULL) {
        if (OldIrql < DISPATCH_LEVEL) {

            //
            // A thread has been selected to run and the previous IRQL is
            // below DISPATCH_LEVEL: the current thread waits at that IRQL,
            // readied, and the selected thread runs. When the current thread
            // runs again a kernel APC pending at a wait IRQL of
            // PASSIVE_LEVEL is delivered, and IRQL is lowered to the wait
            // IRQL.
            //

            OldThread = Prcb->CurrentThread;
            OldThread->WaitIrql = OldIrql;
            Prcb->NextThread = NULL;
            Prcb->CurrentThread = NewThread;
            KiReadyThread(OldThread);
            KiSwapContextInternal(Prcb, OldThread, NewThread);
            OldIrql = OldThread->WaitIrql;
            if ((OldThread->ApcState.KernelApcPending != FALSE) &&
                (OldIrql == PASSIVE_LEVEL)) {
                KiCancelApcInterrupt();
                KeLowerIrql(APC_LEVEL);
                KiDeliverApc(KernelMode, NULL, NULL);
            }

        } else if (Prcb->DpcRoutineActive == 0) {
            KiRequestSoftwareInterrupt(DISPATCH_LEVEL);
        }
    }

    KeLowerIrql(OldIrql);
}


static
VOID
KiRetireDpcList (
    IN ULONG_PTR Enable
    )

/*++

Routine Description:

    This routine retires the DPC list of the processor on the current stack
    (from the dispatch interrupt the interrupt stack, from the idle loop the
    idle thread's): each entry is removed and its DPC routine called with
    interrupts enabled as they were at entry to the dispatch interrupt (from
    the idle loop enabled), the DPC routine active flags of the PRCB and the
    PCR set. When the list is empty the flags and the DPC interrupt
    requested flag are cleared, and the list is looked at once more: a DPC
    queued while the flags were set requested no interrupt. It is entered
    and left with interrupts disabled.

Arguments:

    Enable - Supplies whether the DPC routines are called with interrupts
        enabled.

--*/

{

    PKPCR Pcr = PCR;
    PKPRCB Prcb = Pcr->Prcb;
    PLIST_ENTRY ListHead = &Prcb->DpcListHead;
    PLIST_ENTRY Entry;
    PKDPC Dpc;
    PKDEFERRED_ROUTINE DeferredRoutine;
    PVOID DeferredContext;
    PVOID SystemArgument1;
    PVOID SystemArgument2;

    do {
        Prcb->DpcRoutineActive = 1;
        Pcr->DpcRoutineActive = 1;
        while (ListHead->Flink != ListHead) {
            Entry = ListHead->Flink;
            RemoveEntryList(Entry);
            Dpc = CONTAINING_RECORD(Entry, KDPC, DpcListEntry);
            DeferredRoutine = Dpc->DeferredRoutine;
            DeferredContext = Dpc->DeferredContext;
            SystemArgument1 = Dpc->SystemArgument1;
            SystemArgument2 = Dpc->SystemArgument2;
            Dpc->Lock = NULL;
            Prcb->DpcQueueDepth -= 1;
            if (Enable != 0) {
                _enable();
            }

            (DeferredRoutine)(Dpc, DeferredContext, SystemArgument1, SystemArgument2);
            _disable();
        }

        Prcb->DpcRoutineActive = 0;
        Pcr->DpcRoutineActive = 0;
        Prcb->DpcInterruptRequested = 0;
    } while (ListHead->Flink != ListHead);
}


VOID
KiDispatchInterrupt (
    VOID
    )

/*++

Routine Description:

    The DISPATCH_LEVEL software interrupt: retire the DPC list on the
    interrupt stack, then process a quantum end or switch to the thread
    selected to run on this processor. Entered at DISPATCH_LEVEL with the
    dispatcher database unlocked: it is locked, at SYNCH_LEVEL, to switch (a
    quantum end that selects a thread returns it locked).

--*/

{

    PKPCR Pcr = PCR;
    PKPRCB Prcb = Pcr->Prcb;
    PKTHREAD OldThread;
    PKTHREAD NewThread;
    BOOLEAN Enable;

    //
    // Retire the DPC list with interrupts disabled, on the interrupt stack,
    // whose bounds become those of the processor meanwhile.
    //

    Enable = KiDisableInterrupts();
    Pcr->InterruptRequest &= ~(1 << DISPATCH_LEVEL);
    Prcb->DpcInterruptRequested = 0;
    if (Prcb->DpcListHead.Flink != &Prcb->DpcListHead) {
        if (Pcr->OnInterruptStack == 0) {
            Pcr->InitialStack = Pcr->InterruptStack;
            Pcr->StackLimit = (PVOID)((ULONG_PTR)Pcr->InterruptStack - KERNEL_STACK_SIZE);
            Pcr->OnInterruptStack = 1;
            KiCallOnStack((PVOID)(ULONG_PTR)KiRetireDpcList,
                          Enable,
                          Pcr->InterruptStack);

            Pcr->InitialStack = Pcr->CurrentThread->InitialStack;
            Pcr->StackLimit = Pcr->CurrentThread->StackLimit;
            Pcr->OnInterruptStack = 0;

        } else {
            KiRetireDpcList(Enable);
        }
    }

    KiRestoreInterrupts(Enable);

    //
    // Process a quantum end: KiQuantumEnd returns the thread selected to
    // run with the dispatcher database locked, or NULL with it unlocked.
    //

    if (Prcb->QuantumEnd != 0) {
        Prcb->QuantumEnd = 0;
        NewThread = KiQuantumEnd();
        if (NewThread == NULL) {
            return;
        }

    } else {

        //
        // Switch to the thread selected to run: lock the dispatcher
        // database and raise IRQL to SYNCH_LEVEL.
        //

        if (Prcb->NextThread == NULL) {
            return;
        }

        Enable = KiDisableInterrupts();
        Pcr->CurrentIrql = SYNCH_LEVEL;
        KiRestoreInterrupts(Enable);
    }

    OldThread = Prcb->CurrentThread;
    NewThread = Prcb->NextThread;
    Prcb->NextThread = NULL;
    Prcb->CurrentThread = NewThread;
    KiReadyThread(OldThread);
    KiSwapContextInternal(Prcb, OldThread, NewThread);
}


VOID
KiIdleLoop (
    VOID
    )

/*++

Routine Description:

    The idle thread of a processor, entered from KiSystemStartup when the
    kernel is initialized, at HIGH_LEVEL with interrupts disabled. It runs at
    DISPATCH_LEVEL and polls for work: DPCs to retire and a thread selected
    to run on this processor. With neither, the idle function of the
    processor's power state is called, with interrupts disabled; it returns
    with them enabled.

Return Value:

    None: it does not return.

--*/

{

    PKPCR Pcr = PCR;
    PKPRCB Prcb = Pcr->Prcb;
    PKTHREAD IdleThread = Prcb->CurrentThread;
    PKTHREAD NewThread;

    IdleThread->WaitIrql = DISPATCH_LEVEL;
    for (;;) {

        //
        // (A context switch to the idle thread continues here, at
        // SYNCH_LEVEL.)
        //

        KeLowerIrql(DISPATCH_LEVEL);

        for (;;) {

            //
            // Enable interrupts to let a pending interrupt occur, then
            // disable them to look at the DPC list and at the thread
            // selected to run. The DPC list is retired on the stack of the
            // idle thread, its DPC routines called with interrupts enabled.
            //

            _enable();
            __isb(_ARM64_BARRIER_SY);
            _disable();
            if (Prcb->DpcListHead.Flink != &Prcb->DpcListHead) {
                Pcr->InterruptRequest &= ~(1 << DISPATCH_LEVEL);
                KiRetireDpcList(TRUE);
            }

            NewThread = Prcb->NextThread;
            if (NewThread != NULL) {
                break;
            }

            //
            // No DPC and no thread selected: the idle function of the
            // processor's power state.
            //

            (Prcb->PowerState.IdleFunction)(&Prcb->PowerState);
        }

        //
        // Switch to the thread selected to run on this processor. The
        // current thread is set before the next thread is cleared, as
        // KiIdleLoop of x86 does it.
        //

        Pcr->CurrentIrql = SYNCH_LEVEL;
        _enable();
        Prcb->CurrentThread = NewThread;
        Prcb->NextThread = NULL;
        KiSwapContextInternal(Prcb, IdleThread, NewThread);
    }
}
