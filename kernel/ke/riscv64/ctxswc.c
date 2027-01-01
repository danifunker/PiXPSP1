/*++

Module Name:

    ctxswc.c

Abstract:

    The context switch of the RISC-V 64 kernel: unlock dispatcher database, swap
    context, the dispatch interrupt, the retirement of the DPC list and the
    idle loop, as KE\AMD64\CTXSWAP.ASM of XP and the 32-bit port's
    ke\arm\ctxsw.asm and armstart.asm have them (the selection of the next
    thread is KiSwapThread of KE\THREDSUP.C).

    The 32-bit port wrote these in assembly, as MIPS did. Here they are C
    around one assembly routine, KiSwapStacks (miscs.s), which saves the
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

    On a multiprocessor (the 32-bit port's ctxsw.asm and armstart.asm say
    why, with what was seen on boards): the context swap lock is taken
    before the dispatcher database lock is released and is held until the
    stack of the previous thread is left; a thread that is readied before
    its processor has the context swap lock is not swapped to from idle
    until then (IdleSwapBlock); the idle loop takes a thread under the
    context swap lock, only once it sees it in the standby state, and sets
    its current thread before it clears its next thread, with a barrier
    between the two stores. A thread that is switched from may run again on
    another processor: after KiSwapStacks nothing of the processor that was
    read before it is used, and KiSwapStacks returns the thread that this
    processor ran before, whose stack is free from then on
    (KiSwapContextComplete; a new thread calls it from KiThreadStartup).

Environment:

    Kernel mode only.

--*/

#include "ki.h"

#if !defined(NT_UP)

extern ULONG KiBarrierWait;

ULONG
KiPixpCheckIdleNext (
    IN PKTHREAD Thread,
    IN ULONG StateRead
    );

#endif

PKTHREAD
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


BOOLEAN
KiSwapAddressSpace (
    IN PKPROCESS NewProcess
    )

/*++

Routine Description:

    This function makes the address space of a process the one in force.
    There are no address space identifiers yet: the translation buffer is
    flushed of the address space left. That it is flushed whole also makes
    this processor see every kernel address mapped until now.

    The directory table base is the table satp names, which is not the top
    level page table of memory management (docs\riscv-paging.md).

Arguments:

    NewProcess - Supplies a pointer to the process.

Return Value:

    FALSE: no address space identifier rolled over.

--*/

{
    PCR->KernelTbStale = 0;

    //
    // A processor that changes a page table entry of the process looks at its
    // active processors after that, and this one reads the page tables after
    // it became one of them.
    //

    MemoryBarrier();
    __riscv_write_csr(satp,
                      RISCV64_SATP_SV39 | (NewProcess->DirectoryTableBase[0] >> PAGE_SHIFT));

    KiRiscv64FlushTb();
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

#if !defined(NT_UP)

    //
    // The processor moves from the active processor set of the old process
    // to that of the new one, under the context swap lock as in a context
    // switch.
    //

    PKPRCB Prcb = KeGetCurrentPrcb();
    KAFFINITY SetMember = Prcb->SetMember;

    KeAcquireQueuedSpinLockAtDpcLevel(&Prcb->LockQueue[LockQueueContextSwapLock]);
    OldProcess->ActiveProcessors &= ~SetMember;
    NewProcess->ActiveProcessors |= SetMember;
    KeReleaseQueuedSpinLockFromDpcLevel(&Prcb->LockQueue[LockQueueContextSwapLock]);

#else

    UNREFERENCED_PARAMETER(OldProcess);

#endif

    Enable = KiDisableInterrupts();
    KiSwapAddressSpace(NewProcess);
    KiRestoreInterrupts(Enable);
    return FALSE;
}


VOID
KiSwapContextComplete (
    IN PKTHREAD PreviousThread
    )

/*++

Routine Description:

    This function ends a context switch on the stack of the next thread,
    with interrupts disabled: the stack of the previous thread of this
    processor is left, so the thread may be swapped to from idle, and the
    context swap lock this processor took for the switch is released. On a
    uniprocessor there is nothing to do.

Arguments:

    PreviousThread - Supplies a pointer to the thread this processor ran
        before (what KiSwapStacks returns).

--*/

{

#if !defined(NT_UP)

    PKPRCB Prcb = KeGetCurrentPrcb();

    PreviousThread->IdleSwapBlock = FALSE;
    KeReleaseQueuedSpinLockFromDpcLevel(&Prcb->LockQueue[LockQueueContextSwapLock]);

#else

    UNREFERENCED_PARAMETER(PreviousThread);

#endif

}


static
VOID
KiSwapContextInternal (
    IN PKPRCB Prcb,
    IN PKTHREAD OldThread,
    IN PKTHREAD NewThread,
    IN BOOLEAN FromIdle
    )

/*++

Routine Description:

    This function swaps context from the previous thread to the next, which
    becomes this processor's current thread (in the PCR). It is entered
    at SYNCH_LEVEL with the dispatcher database locked, and returns when the
    previous thread, the caller, runs again, at SYNCH_LEVEL with the
    dispatcher database unlocked.

    On a multiprocessor the context swap lock is acquired and then the
    dispatcher database lock released; the context swap lock is released
    when the stack of the previous thread is left. The idle loop enters with
    the context swap lock held and the dispatcher database not locked.
    The previous thread may run again on another processor.

    If the next thread has a kernel mode APC pending, an APC interrupt is
    requested for it. A context switch from a DPC routine is a bug check.

Arguments:

    Prcb - Supplies a pointer to the processor block.

    OldThread - Supplies a pointer to the previous thread, the caller.

    NewThread - Supplies a pointer to the next thread, already the current
        thread of the processor block.

    FromIdle - Supplies whether the idle loop switches (see above).

--*/

{

    BOOLEAN Enable;
    PKPROCESS NewProcess;
    PKPROCESS OldProcess;
    PKPCR Pcr;
    PKTHREAD PreviousThread;

    NewThread->State = Running;

#if !defined(NT_UP)

    if (FromIdle == FALSE) {
        KeAcquireQueuedSpinLockAtDpcLevel(&Prcb->LockQueue[LockQueueContextSwapLock]);
        KeReleaseQueuedSpinLockFromDpcLevel(&Prcb->LockQueue[LockQueueDispatcherLock]);
    }

#endif

    if ((FromIdle == FALSE) && (Prcb->DpcRoutineActive != 0)) {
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

    NewProcess = NewThread->ApcState.Process;
    OldProcess = OldThread->ApcState.Process;
    if (NewProcess != OldProcess) {

#if !defined(NT_UP)

        //
        // This processor runs the new process and no longer the old one
        // (under the context swap lock).
        //

        NewProcess->ActiveProcessors |= Prcb->SetMember;
        OldProcess->ActiveProcessors &= ~Prcb->SetMember;

#endif

        KiSwapAddressSpace(NewProcess);

    } else if (Pcr->KernelTbStale != 0) {

        //
        // A kernel address was mapped since this processor last flushed its
        // translation buffer, and it may remember that the address was not
        // valid. Elsewhere the fault that follows is resolved; the stack of
        // the next thread is where a fault cannot be taken.
        //

        Pcr->KernelTbStale = 0;
        MemoryBarrier();
        KiRiscv64FlushTb();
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

    PreviousThread = KiSwapStacks(OldThread, NewThread);

    //
    // The caller's thread runs again, maybe on another processor. (The
    // arguments and Pcr are what they were when it was switched from: they
    // are not used.) The switch that led here is ended.
    //

    KiSwapContextComplete(PreviousThread);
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
    KiSwapContextInternal(Prcb, OldThread, Thread, FALSE);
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

#if !defined(NT_UP)

            //
            // Block a swap to the thread from idle until this processor has
            // left its stack: seen by an idle processor before the thread
            // is.
            //

            OldThread->IdleSwapBlock = TRUE;
            KeMemoryBarrier();

#endif

            KiReadyThread(OldThread);
            KiSwapContextInternal(Prcb, OldThread, NewThread, FALSE);
            OldIrql = OldThread->WaitIrql;
            if ((OldThread->ApcState.KernelApcPending != FALSE) &&
                (OldIrql == PASSIVE_LEVEL)) {

                KiCancelApcInterrupt();
                KeLowerIrql(APC_LEVEL);
                KiDeliverApc(KernelMode, NULL, NULL);
            }

            //
            // (The context switch released the dispatcher database lock.)
            //

            KeLowerIrql(OldIrql);
            return;

        } else if (Prcb->DpcRoutineActive == 0) {
            KiRequestSoftwareInterrupt(DISPATCH_LEVEL);
        }
    }

#if !defined(NT_UP)

    KeReleaseQueuedSpinLock(LockQueueDispatcherLock, OldIrql);

#else

    KeLowerIrql(OldIrql);

#endif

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

#if !defined(NT_UP)

            //
            // Another processor may queue a DPC here: the list is changed
            // under its lock.
            //

            KiAcquireSpinLock(&Prcb->DpcLock);
            if (ListHead->Flink == ListHead) {
                KiReleaseSpinLock(&Prcb->DpcLock);
                break;
            }

#endif

            Entry = ListHead->Flink;
            RemoveEntryList(Entry);
            Dpc = CONTAINING_RECORD(Entry, KDPC, DpcListEntry);
            DeferredRoutine = Dpc->DeferredRoutine;
            DeferredContext = Dpc->DeferredContext;
            SystemArgument1 = Dpc->SystemArgument1;
            SystemArgument2 = Dpc->SystemArgument2;
            Dpc->Lock = NULL;
            Prcb->DpcQueueDepth -= 1;

#if !defined(NT_UP)

            KiReleaseSpinLock(&Prcb->DpcLock);

#endif

            if (Enable != 0) {
                _enable();
            }

            (DeferredRoutine)(Dpc, DeferredContext, SystemArgument1, SystemArgument2);
            _disable();
        }

        Prcb->DpcRoutineActive = 0;
        Pcr->DpcRoutineActive = 0;
        Prcb->DpcInterruptRequested = 0;
        KeMemoryBarrier();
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

    for (;;) {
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
        // Process a quantum end: KiQuantumEnd returns the thread selected
        // to run with the dispatcher database locked, or NULL with it
        // unlocked.
        //

        if (Prcb->QuantumEnd != 0) {
            Prcb->QuantumEnd = 0;
            NewThread = KiQuantumEnd();
            if (NewThread == NULL) {
                return;
            }

            break;
        }

        //
        // Switch to the thread selected to run: lock the dispatcher
        // database, with interrupts disabled, and raise IRQL to
        // SYNCH_LEVEL. On a multiprocessor, if the database is owned the
        // DPC list is processed again rather than spinning on it.
        //

        if (Prcb->NextThread == NULL) {
            return;
        }

        Enable = KiDisableInterrupts();

#if !defined(NT_UP)

        if (KeTryToAcquireQueuedSpinLockAtRaisedIrql(&Prcb->LockQueue[LockQueueDispatcherLock]) == FALSE) {
            KiRestoreInterrupts(Enable);
            continue;
        }

#endif

        Pcr->CurrentIrql = SYNCH_LEVEL;
        KiRestoreInterrupts(Enable);
        break;
    }

    OldThread = Prcb->CurrentThread;
    NewThread = Prcb->NextThread;

#if !defined(NT_UP)

    if (NewThread == NULL) {
        KeReleaseQueuedSpinLock(LockQueueDispatcherLock, DISPATCH_LEVEL);
        return;
    }

#endif

    Prcb->NextThread = NULL;
    Prcb->CurrentThread = NewThread;

#if !defined(NT_UP)

    //
    // Block a swap to the thread from idle until this processor has left
    // its stack.
    //

    OldThread->IdleSwapBlock = TRUE;
    KeMemoryBarrier();

#endif

    KiReadyThread(OldThread);
    KiSwapContextInternal(Prcb, OldThread, NewThread, FALSE);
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

#if !defined(NT_UP)

    //
    // A processor that starts does not enter the idle loop until all have
    // been started; then each but the boot processor performs the platform
    // specific operations of a started processor.
    //

    KeLowerIrql(DISPATCH_LEVEL);
    _enable();
    while (*(volatile ULONG *)&KiBarrierWait != 0) {
        KeYieldProcessor();
    }

    KeMemoryBarrier();
    if ((Prcb->Number != 0) && (HalAllProcessorsStarted() == FALSE)) {
        KeBugCheck(HAL1_INITIALIZATION_FAILED);
    }

#endif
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
            // (A pending interrupt is taken right after the write that enables
            // interrupts.)
            //

            _enable();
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
        // Switch to the thread selected to run on this processor.
        //

#if !defined(NT_UP)

        //
        // The context swap lock is acquired and the thread read again, as
        // it may have changed; while the thread is still leaving another
        // processor (its swap from idle is blocked) the loop goes on.
        //

        _enable();
        KeAcquireQueuedSpinLockRaiseToSynch(LockQueueContextSwapLock);
        NewThread = Prcb->NextThread;
        if ((NewThread == NULL) || (NewThread->IdleSwapBlock != FALSE)) {
            KeReleaseQueuedSpinLock(LockQueueContextSwapLock, DISPATCH_LEVEL);
            continue;
        }

        if (NewThread == IdleThread) {

            //
            // The idle thread was selected again (a thread scheduled here
            // was made unable to run here by a change of its affinity): the
            // next thread is cleared under the dispatcher database lock,
            // unless another thread was selected meanwhile.
            //

            KeReleaseQueuedSpinLockFromDpcLevel(&Prcb->LockQueue[LockQueueContextSwapLock]);
            KeAcquireQueuedSpinLockAtDpcLevel(&Prcb->LockQueue[LockQueueDispatcherLock]);
            if (Prcb->NextThread == NewThread) {
                Prcb->NextThread = NULL;
            }

            KeReleaseQueuedSpinLock(LockQueueDispatcherLock, DISPATCH_LEVEL);
            continue;
        }

        //
        // The thread is taken only once it is seen in the standby state:
        // the processor that selected it stored that state and then the
        // next thread, under the dispatcher database lock, which is not
        // held here, and the two stores can reach this processor in the
        // other order (the 32-bit port's armstart.asm tells what that did
        // on a board). Until it is seen the loop goes on.
        //

        if (KiPixpCheckIdleNext(NewThread, NewThread->State) == FALSE) {
            KeReleaseQueuedSpinLock(LockQueueContextSwapLock, DISPATCH_LEVEL);
            continue;
        }

        //
        // The current thread is set before the next thread is cleared, as
        // KiIdleLoop of x86 does it, with a barrier between the two: other
        // processors look at these two fields of this processor under the
        // dispatcher database lock, the next thread first.
        //

        Prcb->CurrentThread = NewThread;
        NewThread->State = Running;
        KeMemoryBarrier();
        Prcb->NextThread = NULL;
        KiSwapContextInternal(Prcb, IdleThread, NewThread, TRUE);

#else

        //
        // The current thread is set before the next thread is cleared, as
        // KiIdleLoop of x86 does it.
        //

        Pcr->CurrentIrql = SYNCH_LEVEL;
        _enable();
        Prcb->CurrentThread = NewThread;
        Prcb->NextThread = NULL;
        KiSwapContextInternal(Prcb, IdleThread, NewThread, TRUE);

#endif

    }
}
