;++
;
; Module Name:
;
;    ctxsw.asm
;
; Abstract:
;
;    The context switch of NT 5 on ARM: unlock dispatcher database, swap
;    context, dispatch interrupt and swap context, as KE\AMD64\CTXSWAP.ASM
;    of XP has them (the selection of the next thread is KiSwapThread of
;    KE\THREDSUP.C), on the frame, registers and DPC list retirement of the
;    ARM port of KE\MIPS\X4CTXSW.S.
;
;    A context switch keeps the nonvolatile state (r4-r11, d8-d15, fpscr) of
;    a thread in an exception frame on its kernel stack, at which the thread's
;    KernelStack points. Each caller of SwapContext builds the frame with its
;    prologue, whose unwind data describes it; SwapContext saves the status
;    and continuation in it and loads the nonvolatile state of the next thread
;    from the frame of that thread, which for a new thread is the start up
;    frame KiInitializeContextThread built, and for the idle thread the frame
;    its idle loop keeps (ke\armstart.asm). Across SwapContext r4 holds the
;    PRCB, r5 the previous thread and r6 the next thread.
;
;    The dispatcher database is locked at SYNCH_LEVEL, which is DISPATCH_LEVEL
;    on ARM, and a context switch runs at that level. The dispatcher database
;    and context swap locks are the queued spin locks of the PRCB. On a
;    multiprocessor SwapContext takes the context swap lock and then releases
;    the dispatcher database lock, once the next thread is marked running: the
;    previous thread, readied before, may then be selected by another
;    processor, which waits for the context swap lock until this one has left
;    the previous thread's stack and address space (the idle loop of another
;    processor sees the thread's IdleSwapBlock until then). The DPC list of a
;    processor is changed under its DPC lock.
;
;    A thread that resumes with a kernel APC pending has an APC interrupt
;    requested; one that waited at PASSIVE_LEVEL (KiSwapContext, from the
;    wait functions) has it cancelled, and the APC is delivered by its caller.
;
;--

#include "ksarm.h"
#include "kxarm.h"
#include "kxspin.h"

        IMPORT  KeLowerIrql
        IMPORT  KeBugCheck
        IMPORT  KiDeliverApc
        IMPORT  KiReadyThread
        IMPORT  KiQuantumEnd
        IMPORT  KiSwapAddressSpace
        IMPORT  KiRequestSoftwareInterrupt
        IMPORT  KiDisableInterrupts
        IMPORT  KiRestoreInterrupts

#if !defined(NT_UP)

        IMPORT  KeAcquireQueuedSpinLockAtDpcLevel
        IMPORT  KeReleaseQueuedSpinLockFromDpcLevel
        IMPORT  KeReleaseQueuedSpinLock
        IMPORT  KeTryToAcquireQueuedSpinLockAtRaisedIrql
        IMPORT  KiProcessIdWrapLock
        IMPORT  KiSynchronizeProcessIds

#endif

#define KernelMode 0
#define ATTEMPTED_SWITCH_FROM_DPC 0xb8

;
; The lock queue entries of the PRCB for the dispatcher database and context
; swap locks.
;

#define PbDispatcherLockQueue (PbLockQueue + LockQueueDispatcherLock * KSPIN_LOCK_QUEUE_LENGTH)
#define PbContextSwapLockQueue (PbLockQueue + LockQueueContextSwapLock * KSPIN_LOCK_QUEUE_LENGTH)

;
; Build and remove an exception frame: the link register, the continuation,
; status and floating status of a context switch, and the nonvolatile state.
;

        MACRO
        PROLOG_EXCEPTION_FRAME
        PROLOG_PUSH {lr}
        PROLOG_STACK_ALLOC 12                   ; SwapReturn, Psr, Fpscr
        PROLOG_PUSH {r4-r11}
        PROLOG_VPUSH {d8-d15}
        MEND

        MACRO
        EPILOG_EXCEPTION_FRAME
        EPILOG_VPOP {d8-d15}
        EPILOG_POP {r4-r11}
        EPILOG_STACK_FREE 12
        EPILOG_POP {pc}
        MEND

;
; $Reg = the address of a lock queue entry of the PRCB in r4.
;

        MACRO
        LOCK_QUEUE $Reg, $Entry
        movw    $Reg, #$Entry
        add     $Reg, r4, $Reg
        MEND

        TEXTAREA

;++
;
; VOID
; KiUnlockDispatcherDatabase (
;    IN KIRQL OldIrql
;    )
;
; Routine Description:
;
;    This routine is entered at SYNCH_LEVEL with the dispatcher database
;    locked. Its function is to either unlock the dispatcher database and
;    return or initiate a context switch if another thread has been selected
;    for execution. A context switch cannot be initiated if the previous IRQL
;    is DISPATCH_LEVEL or above; then, unless a DPC routine is active, a
;    dispatch interrupt is requested.
;
;--

        LEAF_ENTRY KiUnlockDispatcherDatabase
        CP_READ r1, 15, 0, 13, 0, 4             ; PCR
        ldr     r2, [r1, #PcPrcb]
        ldr     r3, [r2, #PbNextThread]
        cbz     r3, %F10                        ; no new thread: unlock
        cmp     r0, #DISPATCH_LEVEL
        blo     KxUnlockDispatcherDatabase      ; a context switch can be initiated
        ldr     r12, [r2, #PbDpcRoutineActive]
        cmp     r12, #0
        beq     KxRequestDispatchInterrupt      ; no DPC routine is active
10

#if !defined(NT_UP)

        mov     r1, r0                          ; previous IRQL
        movs    r0, #LockQueueDispatcherLock
        b       KeReleaseQueuedSpinLock         ; unlock, lower IRQL

#else

        b       KeLowerIrql

#endif

        LEAF_END KiUnlockDispatcherDatabase

        NESTED_ENTRY KxRequestDispatchInterrupt
        PROLOG_PUSH {r0, lr}
        movs    r0, #DISPATCH_LEVEL
        bl      KiRequestSoftwareInterrupt      ; request a dispatch interrupt

#if !defined(NT_UP)

        ldr     r1, [sp]                        ; previous IRQL
        movs    r0, #LockQueueDispatcherLock
        EPILOG_POP {r2, lr}
        EPILOG_BRANCH KeReleaseQueuedSpinLock   ; unlock, lower IRQL

#else

        EPILOG_POP {r0, lr}
        EPILOG_BRANCH KeLowerIrql

#endif

        NESTED_END KxRequestDispatchInterrupt

;
; A thread has been selected to run and the previous IRQL is below
; DISPATCH_LEVEL: the current thread waits at that IRQL, readied, and the
; selected thread runs. When the current thread runs again a kernel APC
; pending at a wait IRQL of PASSIVE_LEVEL is delivered, and IRQL is lowered
; to the wait IRQL.
;

        NESTED_ENTRY KxUnlockDispatcherDatabase
        PROLOG_EXCEPTION_FRAME
        CP_READ r1, 15, 0, 13, 0, 4             ; PCR
        ldr     r4, [r1, #PcPrcb]
        ldr     r5, [r4, #PbCurrentThread]      ; previous thread
        ldr     r6, [r4, #PbNextThread]         ; next thread
        strb    r0, [r5, #ThWaitIrql]           ; save previous IRQL
        movs    r0, #0
        str     r0, [r4, #PbNextThread]
        str     r6, [r4, #PbCurrentThread]

#if !defined(NT_UP)

        movs    r0, #1
        strb    r0, [r5, #ThIdleSwapBlock]      ; block swap from idle
        dmb                                     ; seen by an idle processor before the thread is (review A3)

#endif

        mov     r0, r5
        bl      KiReadyThread                   ; reready the previous thread
        bl      SwapContext                     ; releases the dispatcher database lock
        ldrb    r4, [r0, #ThWaitIrql]           ; wait IRQL
        cbz     r1, %F10                        ; no kernel APC pending
        cbnz    r4, %F10                        ; its APC interrupt is requested
        bl      KiCancelApcInterrupt
        movs    r0, #APC_LEVEL
        bl      KeLowerIrql                     ; lower IRQL to APC_LEVEL
        movs    r0, #KernelMode
        movs    r1, #0                          ; no exception frame
        movs    r2, #0                          ; no trap frame
        bl      KiDeliverApc                    ; deliver the kernel mode APCs
10      mov     r0, r4
        bl      KeLowerIrql                     ; lower IRQL to the wait IRQL
        EPILOG_EXCEPTION_FRAME
        NESTED_END KxUnlockDispatcherDatabase

;++
;
; BOOLEAN
; KiSwapContext (
;    IN PKTHREAD Thread
;    )
;
; Routine Description:
;
;    This routine swaps context to the thread KiSwapThread selected, at
;    SYNCH_LEVEL with the dispatcher database locked; it becomes the current
;    thread of the processor.
;
; Return Value:
;
;    When the current thread runs again: TRUE if a kernel APC is pending and
;    its wait IRQL is PASSIVE_LEVEL, its APC interrupt then not requested (the
;    caller delivers it), FALSE otherwise.
;
;--

        NESTED_ENTRY KiSwapContext
        PROLOG_EXCEPTION_FRAME
        CP_READ r1, 15, 0, 13, 0, 4             ; PCR
        ldr     r4, [r1, #PcPrcb]
        ldr     r5, [r4, #PbCurrentThread]      ; previous thread
        mov     r6, r0                          ; next thread
        str     r6, [r4, #PbCurrentThread]
        bl      SwapContext                     ; releases the dispatcher database lock
        cbz     r1, %F10                        ; no kernel APC pending
        ldrb    r2, [r0, #ThWaitIrql]
        cbnz    r2, %F10                        ; its APC interrupt is requested
        bl      KiCancelApcInterrupt
        movs    r0, #1
        b       %F20
10      movs    r0, #0
20      EPILOG_EXCEPTION_FRAME
        NESTED_END KiSwapContext

;
; Cancel the APC interrupt SwapContext requested for a kernel APC the
; current thread delivers itself.
;

        LEAF_ENTRY KiCancelApcInterrupt
        mrs     r12, cpsr
        cpsid   i
        CP_READ r2, 15, 0, 13, 0, 4             ; PCR
        ldr     r3, [r2, #PcInterruptRequest]
        bic     r3, r3, #1 << APC_LEVEL
        str     r3, [r2, #PcInterruptRequest]   ; clear the APC interrupt request
        ldr     r2, [r2, #PcPrcb]
        ldr     r3, [r2, #PbApcBypassCount]
        adds    r3, r3, #1
        str     r3, [r2, #PbApcBypassCount]
        msr     cpsr_c, r12
        bx      lr
        LEAF_END KiCancelApcInterrupt

        LTORG

;++
;
; VOID
; KiDispatchInterrupt (
;    VOID
;    )
;
; Routine Description:
;
;    The DISPATCH_LEVEL software interrupt: retire the DPC list on the
;    interrupt stack, then process a quantum end or switch to the thread
;    selected to run on this processor. The volatile floating state of an
;    interrupted thread is preserved across the switch. Entered at
;    DISPATCH_LEVEL with the dispatcher database unlocked: it is locked, at
;    SYNCH_LEVEL, to switch (a quantum end that selects a thread returns it
;    locked), and on a multiprocessor if it is owned the DPC list is
;    processed again rather than spinning on it.
;
;--

        NESTED_ENTRY KiDispatchInterrupt
        PROLOG_VPUSH {d16-d31}                  ; save the volatile floating state
        PROLOG_VPUSH {d0-d7}
        PROLOG_EXCEPTION_FRAME
        CP_READ r7, 15, 0, 13, 0, 4             ; PCR
        ldr     r4, [r7, #PcPrcb]

;
; Retire the DPC list with interrupts disabled.
;

10      bl      KiDisableInterrupts
        mov     r9, r0                          ; previous interrupt enable
        ldr     r1, [r7, #PcInterruptRequest]
        bic     r1, r1, #1 << DISPATCH_LEVEL
        str     r1, [r7, #PcInterruptRequest]   ; clear dispatch interrupt pending
        movs    r0, #0
        str     r0, [r4, #PbDpcInterruptRequested] ; and requested: left set with an empty list, no DPC queued
                                        ; later asked for the interrupt (review A4; AMD64 clears it here)
        add     r1, r4, #PbDpcListHead
        ldr     r0, [r1, #LsFlink]
        cmp     r0, r1
        beq     %F20                            ; the DPC list is empty
        mov     r0, r9
        bl      KiProcessDpcList
20      mov     r0, r9
        bl      KiRestoreInterrupts

;
; Process a quantum end: KiQuantumEnd returns the thread selected to run with
; the dispatcher database locked, or NULL with it unlocked.
;

        ldr     r0, [r4, #PbQuantumEnd]
        cbz     r0, %F30
        movs    r0, #0
        str     r0, [r4, #PbQuantumEnd]
        bl      KiQuantumEnd                    ; process quantum end
        cbnz    r0, %F40                        ; a thread was selected, the database locked
        b       %F50

;
; Switch to the thread selected to run: lock the dispatcher database, with
; interrupts disabled, and raise IRQL to SYNCH_LEVEL.
;

30      ldr     r0, [r4, #PbNextThread]
        cbz     r0, %F50                        ; no thread was selected
        bl      KiDisableInterrupts
        mov     r9, r0

#if !defined(NT_UP)

        LOCK_QUEUE r0, PbDispatcherLockQueue
        bl      KeTryToAcquireQueuedSpinLockAtRaisedIrql
        cbnz    r0, %F35
        mov     r0, r9                          ; the dispatcher database is locked
        bl      KiRestoreInterrupts
        b       %B10
35

#endif

        movs    r0, #SYNCH_LEVEL
        strb    r0, [r7, #PcCurrentIrql]        ; raise IRQL to SYNCH_LEVEL
        mov     r0, r9
        bl      KiRestoreInterrupts
40      ldr     r5, [r7, #PcCurrentThread]      ; previous thread
        ldr     r6, [r4, #PbNextThread]         ; next thread
        movs    r0, #0
        str     r0, [r4, #PbNextThread]
        str     r6, [r4, #PbCurrentThread]

#if !defined(NT_UP)

        movs    r0, #1
        strb    r0, [r5, #ThIdleSwapBlock]      ; block swap from idle
        dmb                                     ; seen by an idle processor before the thread is (review A3)

#endif

        mov     r0, r5
        bl      KiReadyThread                   ; reready the previous thread
        bl      SwapContext                     ; releases the dispatcher database lock
50      EPILOG_VPOP {d8-d15}
        EPILOG_POP {r4-r11}
        EPILOG_STACK_FREE 12
        EPILOG_POP {lr}
        EPILOG_VPOP {d0-d7}
        EPILOG_VPOP {d16-d31}                   ; restore the volatile floating state
        EPILOG_RETURN
        NESTED_END KiDispatchInterrupt

;++
;
; SwapContext
;
; Routine Description:
;
;    This routine swaps context from the previous thread to the next, which
;    becomes this processor's current thread (in the PCR and in the user read
;    only thread id register; its TEB in the user read/write one). It is
;    entered at SYNCH_LEVEL with the dispatcher database locked, which on a
;    multiprocessor it releases once it holds the context swap lock; that is
;    released after the previous thread's stack and, if the next thread is in
;    another process, address space are left, the processor moved from the
;    active processor set of the old process to that of the new one, and the
;    previous thread may be swapped to from idle. A process id rollover is
;    then synchronized with the other processors, with interrupts enabled. If
;    the next thread has a kernel mode APC pending, an APC interrupt is
;    requested. A context switch from a DPC routine is a bug check.
;
;    SwapFromIdle is the entry of the idle loop, which has done the work of
;    SwapContext up to it, the context swap lock held: the idle thread saves
;    no state in its frame.
;
; Arguments:
;
;    r4 - PRCB
;    r5 - previous thread
;    r6 - next thread
;    sp - the exception frame of the previous thread, built by the caller
;
; Return Value:
;
;    r0 - the current thread, r1 - its kernel APC pending, with the nonvolatile
;    state of the thread loaded from its exception frame.
;
;--

        LEAF_ENTRY_NO_PDATA SwapContext
        str     lr, [sp, #ExSwapReturn]
        movs    r0, #Running
        strb    r0, [r6, #ThState]              ; the next thread is running

#if !defined(NT_UP)

        LOCK_QUEUE r0, PbContextSwapLockQueue
        bl      KeAcquireQueuedSpinLockAtDpcLevel ; acquire the context swap lock
        LOCK_QUEUE r0, PbDispatcherLockQueue
        bl      KeReleaseQueuedSpinLockFromDpcLevel ; release the dispatcher database lock

#endif

        ldr     r0, [r4, #PbDpcRoutineActive]
        cmp     r0, #0
        bne     KiSwapFromDpc                   ; a DPC routine waits
        vmrs    r0, fpscr
        str     r0, [sp, #ExFpscr]
        mrs     r0, cpsr
        str     r0, [sp, #ExPsr]

        ALTERNATE_ENTRY SwapFromIdle

;
; Swap kernel stacks with interrupts disabled, set the stack bounds and the
; current thread and TEB of the processor, and if the next thread is in
; another process, swap the address space. The PSR is kept in the exception
; frame.
;

        cpsid   i
        clrex                                   ; no exclusive access continues
        CP_READ r7, 15, 0, 13, 0, 4             ; PCR
        ldr     r0, [r6, #ThInitialStack]
        ldr     r1, [r6, #ThStackLimit]
        str     sp, [r5, #ThKernelStack]        ; save old kernel stack pointer
        ldr     sp, [r6, #ThKernelStack]        ; get new kernel stack pointer
        str     r0, [r7, #PcInitialStack]
        str     r1, [r7, #PcStackLimit]
        str     r6, [r7, #PcCurrentThread]
        CP_WRITE r6, 15, 0, 13, 0, 3            ; user read only thread id = thread
        ldr     r1, [r6, #ThTeb]
        str     r1, [r7, #PcTeb]
        CP_WRITE r1, 15, 0, 13, 0, 2            ; user read/write thread id = TEB
        ldr     r8, [r6, #ThApcState + AsProcess] ; new process
        ldr     r9, [r5, #ThApcState + AsProcess] ; old process
        movs    r10, #0                         ; no process id rollover
        cmp     r8, r9
        beq     %F20

#if !defined(NT_UP)

        ldr     r0, [r7, #PcSetMember]
        ldr     r1, [r8, #PrActiveProcessors]
        orr     r1, r1, r0
        str     r1, [r8, #PrActiveProcessors]   ; this processor runs the new process
        ldr     r1, [r9, #PrActiveProcessors]
        bic     r1, r1, r0
        str     r1, [r9, #PrActiveProcessors]   ; and no longer the old one

#endif

        mov     r0, r8
        bl      KiSwapAddressSpace
        mov     r10, r0                         ; process id rollover
20      movs    r0, #0
        strb    r0, [r5, #ThIdleSwapBlock]      ; the previous thread may be swapped to from idle

#if !defined(NT_UP)

        LOCK_QUEUE r0, PbContextSwapLockQueue
        bl      KeReleaseQueuedSpinLockFromDpcLevel ; release the context swap lock

#endif

;
; If the new thread has a kernel mode APC pending, request an APC interrupt
; (it is only recorded, interrupts being disabled), and restore the PSR of the
; new thread.
;

        ldrb    r11, [r6, #ThApcState + AsKernelApcPending]
        cmp     r11, #0
        beq     %F30
        movs    r0, #APC_LEVEL
        bl      KiRequestSoftwareInterrupt
30      ldr     r0, [sp, #ExPsr]
        msr     cpsr_c, r0

#if !defined(NT_UP)

;
; Synchronize the process ids of the other processors after a rollover and
; release the process id wrap lock.
;

        cmp     r10, #0
        beq     %F40
        bl      KiSynchronizeProcessIds
        ldr     r0, =KiProcessIdWrapLock
        movs    r1, #0
        SPIN_LOCK_RELEASE r0, r1
40

#endif

;
; Count the context switch of the processor and of the thread, and load the
; nonvolatile state of the new thread.
;

        ldr     r0, [r4, #PbContextSwitches]
        adds    r0, r0, #1
        str     r0, [r4, #PbContextSwitches]
        ldr     r0, [r6, #ThContextSwitches]
        adds    r0, r0, #1
        str     r0, [r6, #ThContextSwitches]
        ldr     r0, [sp, #ExFpscr]
        vmsr    fpscr, r0
        mov     r0, r6                          ; current thread
        mov     r1, r11                         ; kernel APC pending
        ldr     lr, [sp, #ExSwapReturn]
        add     r12, sp, #ExR4
        ldm     r12, {r4-r11}
        vldm    sp, {d8-d15}
        bx      lr

;
; A context switch from a DPC routine, which most likely called a wait
; function.
;

KiSwapFromDpc
        movs    r0, #ATTEMPTED_SWITCH_FROM_DPC
        bl      KeBugCheck
        LEAF_END_NO_PDATA SwapContext

        LTORG

;++
;
; KiProcessDpcList
;
; Routine Description:
;
;    This routine retires the DPC list of the processor on the interrupt
;    stack, whose bounds become those of the processor meanwhile; then the
;    bounds of the current thread's stack are restored. It is entered and
;    left with interrupts disabled.
;
; Arguments:
;
;    r0 - interrupt enable at entry to the dispatch interrupt
;
;--

        NESTED_ENTRY KiProcessDpcList
        PROLOG_PUSH {r4, r5, r11, lr}
        PROLOG_STACK_SAVE r4                    ; the stack of the thread
        mov     r5, r0
        CP_READ r1, 15, 0, 13, 0, 4             ; PCR
        ldr     r0, [r1, #PcInterruptStack]
        str     r0, [r1, #PcInitialStack]
        sub     r2, r0, #KERNEL_STACK_SIZE
        str     r2, [r1, #PcStackLimit]
        mov     sp, r0                          ; switch to the interrupt stack
        str     sp, [r1, #PcOnInterruptStack]
        mov     r0, r5
        bl      KiRetireDpcList
        CP_READ r1, 15, 0, 13, 0, 4
        ldr     r0, [r1, #PcCurrentThread]
        ldr     r2, [r0, #ThInitialStack]
        ldr     r3, [r0, #ThStackLimit]
        str     r2, [r1, #PcInitialStack]       ; the bounds of the thread's stack
        str     r3, [r1, #PcStackLimit]
        movs    r0, #0
        str     r0, [r1, #PcOnInterruptStack]
        EPILOG_STACK_RESTORE r4
        EPILOG_POP {r4, r5, r11, pc}
        NESTED_END KiProcessDpcList

;++
;
; KiRetireDpcList
;
; Routine Description:
;
;    This routine retires the DPC list of the processor on the current stack
;    (from the dispatch interrupt the interrupt stack, from the idle loop the
;    idle thread's): each entry is removed under the DPC lock and its DPC
;    routine called with interrupts enabled as they were at entry to the
;    dispatch interrupt (from the idle loop enabled), the DPC routine active
;    flags of the PRCB and the PCR set. When the list is empty the flags and
;    the DPC interrupt requested flag are cleared, and the list is looked at
;    once more: a DPC queued while the flags were set requested no interrupt.
;    It is entered and left with interrupts disabled.
;
; Arguments:
;
;    r0 - interrupt enable for the DPC routines
;
;--

        NESTED_ENTRY KiRetireDpcList
        PROLOG_PUSH {r4-r8, lr}
        CP_READ r7, 15, 0, 13, 0, 4             ; PCR
        ldr     r4, [r7, #PcPrcb]
        add     r5, r4, #PbDpcListHead
        add     r6, r4, #PbDpcLock
        mov     r8, r0
5       str     sp, [r4, #PbDpcRoutineActive]   ; set DPC routine active
        str     sp, [r7, #PcDpcRoutineActive]
10      ldr     r0, [r5, #LsFlink]
        cmp     r0, r5
        beq     %F60                            ; the DPC list is empty

#if !defined(NT_UP)

        SPIN_LOCK_ACQUIRE r6, r4, r1
        ldr     r0, [r5, #LsFlink]
        cmp     r0, r5
        beq     %F50                            ; the DPC list is empty

#endif

        ldr     r1, [r0, #LsFlink]
        str     r1, [r5, #LsFlink]
        str     r5, [r1, #LsBlink]
        sub     r0, r0, #DpDpcListEntry         ; DPC object
        ldr     r1, [r0, #DpDeferredContext]
        ldr     r2, [r0, #DpSystemArgument1]
        ldr     r3, [r0, #DpSystemArgument2]
        ldr     r12, [r0, #DpDeferredRoutine]
        movs    lr, #0
        str     lr, [r0, #DpLock]               ; clear DPC inserted state
        ldr     lr, [r4, #PbDpcQueueDepth]
        subs    lr, lr, #1
        str     lr, [r4, #PbDpcQueueDepth]

#if !defined(NT_UP)

        movs    lr, #0
        SPIN_LOCK_RELEASE r6, lr

#endif

        cmp     r8, #0
        beq     %F20
        cpsie   i
20      blx     r12                             ; call the DPC routine
        cpsid   i
        b       %B10

#if !defined(NT_UP)

50      movs    r0, #0
        SPIN_LOCK_RELEASE r6, r0

#endif

60      movs    r0, #0
        str     r0, [r4, #PbDpcRoutineActive]   ; clear DPC routine active
        str     r0, [r7, #PcDpcRoutineActive]
        str     r0, [r4, #PbDpcInterruptRequested] ; clear DPC interrupt requested
        dmb
        ldr     r0, [r5, #LsFlink]
        cmp     r0, r5
        bne     %B5                             ; the DPC list is not empty
        EPILOG_POP {r4-r8, pc}
        NESTED_END KiRetireDpcList

        END
