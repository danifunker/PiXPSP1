;++
;
; Module Name:
;
;    miscs.asm
;
; Abstract:
;
;    The small pieces of the ARM64 kernel that have to be assembly: the swap
;    of kernel stacks at the heart of a context switch, the start of a new
;    thread, a call on another stack, the dispatch code of an interrupt
;    object, and the translation buffer and cache instructions the compiler
;    has no intrinsic for.
;
;    The 32-bit port has its context switch, its dispatch interrupt, the
;    retirement of the DPC list and its idle loop in assembly (ke\arm
;    ctxsw.asm, armstart.asm), as MIPS had them. Here they are C (ctxswc.c)
;    around KiSwapStacks: a context switch is a call that returns on the
;    stack of another thread.
;
;--

#include "ksarm64.h"
#include "kxarm64.h"

        IMPORT  KeLowerIrql
        IMPORT  KeBugCheck
        IMPORT  KiSwapContextComplete
        IMPORT  KiExceptionExit
        IMPORT  KiArm64ChainedDispatch
        IMPORT  KiArm64InterruptDispatchRaise
        IMPORT  KiArm64InterruptDispatchSame

        TEXTAREA

;++
;
; PKTHREAD
; KiSwapStacks (
;    IN PKTHREAD OldThread,
;    IN PKTHREAD NewThread
;    )
;
; Routine Description:
;
;    Leaves the kernel stack of one thread for that of another. The
;    nonvolatile state of the caller (x19 - x28, the frame pointer, the
;    return address, d8 - d15, the floating point control) is saved in an
;    exception frame on its stack, at which the thread's KernelStack points
;    from then on; the state of the new thread is loaded from the frame its
;    KernelStack points at, and the routine returns there: for a thread that
;    was switched from, to its own call of this routine; for a new thread,
;    to KiThreadStartup with the registers KiInitializeContextThread put in
;    the frame.
;
;    Called with interrupts disabled. Everything else of a context switch is
;    the caller's (ctxswc.c, KiSwapContextInternal).
;
; Arguments:
;
;    OldThread (x0) - the thread whose stack is left.
;
;    NewThread (x1) - the thread whose stack is taken.
;
; Return Value:
;
;    The thread whose stack was left to come here (x0 is not touched): for
;    the caller, when its thread runs again, the thread that the processor
;    it now runs on ran before.
;
;--

        NESTED_ENTRY KiSwapStacks

        PROLOG_STACK_ALLOC ExceptionFrameLength
        PROLOG_SAVE_REG_PAIR_NO_FP fp, lr, #ExFp
        PROLOG_SAVE_REG_PAIR x19, x20, #ExX19
        PROLOG_SAVE_REG_PAIR x21, x22, #ExX19 + 16
        PROLOG_SAVE_REG_PAIR x23, x24, #ExX19 + 32
        PROLOG_SAVE_REG_PAIR x25, x26, #ExX19 + 48
        PROLOG_SAVE_REG_PAIR x27, x28, #ExX19 + 64
        PROLOG_SAVE_REG_PAIR d8, d9, #ExD8
        PROLOG_SAVE_REG_PAIR d10, d11, #ExD8 + 16
        PROLOG_SAVE_REG_PAIR d12, d13, #ExD8 + 32
        PROLOG_SAVE_REG_PAIR d14, d15, #ExD8 + 48

        mrs     x9, FPCR
        str     w9, [sp, #ExFpcr]
        clrex                                   ; no exclusive access continues
        mov     x9, sp
        str     x9, [x0, #ThKernelStack]        ; save old kernel stack pointer
        ldr     x9, [x1, #ThKernelStack]        ; get new kernel stack pointer
        mov     sp, x9
        ldr     w9, [sp, #ExFpcr]
        msr     FPCR, x9

;
; x18 is the TEB of the thread that runs, in kernel mode as in user mode: NtCurrentTeb
; reads it there too (win32k and the executive call it after waits), and no code of
; the kernel changes it otherwise. A system thread has none: zero.
;

        ldr     x18, [x1, #ThTeb]

        EPILOG_RESTORE_REG_PAIR d14, d15, #ExD8 + 48
        EPILOG_RESTORE_REG_PAIR d12, d13, #ExD8 + 32
        EPILOG_RESTORE_REG_PAIR d10, d11, #ExD8 + 16
        EPILOG_RESTORE_REG_PAIR d8, d9, #ExD8
        EPILOG_RESTORE_REG_PAIR x27, x28, #ExX19 + 64
        EPILOG_RESTORE_REG_PAIR x25, x26, #ExX19 + 48
        EPILOG_RESTORE_REG_PAIR x23, x24, #ExX19 + 32
        EPILOG_RESTORE_REG_PAIR x21, x22, #ExX19 + 16
        EPILOG_RESTORE_REG_PAIR x19, x20, #ExX19
        EPILOG_RESTORE_REG_PAIR fp, lr, #ExFp
        EPILOG_STACK_FREE ExceptionFrameLength
        EPILOG_RETURN

        NESTED_END KiSwapStacks

#if !defined(NT_UP)

        IMPORT  KiIpiServiceRoutine

;++
;
; VOID
; KeIpiInterrupt (
;    IN PKTRAP_FRAME TrapFrame
;    )
;
; Routine Description:
;
;    The interprocessor interrupt, called by the HAL at IPI_LEVEL: the
;    requests of this processor are processed, and if a freeze is requested
;    the execution of the processor is frozen with its state in the trap
;    frame and in an exception frame, which is built here (the nonvolatile
;    registers, which are put back from it afterwards).
;
; Arguments:
;
;    TrapFrame (x0) - the trap frame of the interrupt.
;
;--

        NESTED_ENTRY KeIpiInterrupt

        PROLOG_STACK_ALLOC ExceptionFrameLength
        PROLOG_SAVE_REG_PAIR_NO_FP fp, lr, #ExFp
        PROLOG_SAVE_REG_PAIR x19, x20, #ExX19
        PROLOG_SAVE_REG_PAIR x21, x22, #ExX19 + 16
        PROLOG_SAVE_REG_PAIR x23, x24, #ExX19 + 32
        PROLOG_SAVE_REG_PAIR x25, x26, #ExX19 + 48
        PROLOG_SAVE_REG_PAIR x27, x28, #ExX19 + 64
        PROLOG_SAVE_REG_PAIR d8, d9, #ExD8
        PROLOG_SAVE_REG_PAIR d10, d11, #ExD8 + 16
        PROLOG_SAVE_REG_PAIR d12, d13, #ExD8 + 32
        PROLOG_SAVE_REG_PAIR d14, d15, #ExD8 + 48

        mov     x1, sp                          ; exception frame
        bl      KiIpiServiceRoutine

        EPILOG_RESTORE_REG_PAIR d14, d15, #ExD8 + 48
        EPILOG_RESTORE_REG_PAIR d12, d13, #ExD8 + 32
        EPILOG_RESTORE_REG_PAIR d10, d11, #ExD8 + 16
        EPILOG_RESTORE_REG_PAIR d8, d9, #ExD8
        EPILOG_RESTORE_REG_PAIR x27, x28, #ExX19 + 64
        EPILOG_RESTORE_REG_PAIR x25, x26, #ExX19 + 48
        EPILOG_RESTORE_REG_PAIR x23, x24, #ExX19 + 32
        EPILOG_RESTORE_REG_PAIR x21, x22, #ExX19 + 16
        EPILOG_RESTORE_REG_PAIR x19, x20, #ExX19
        EPILOG_RESTORE_REG_PAIR fp, lr, #ExFp
        EPILOG_STACK_FREE ExceptionFrameLength
        EPILOG_RETURN

        NESTED_END KeIpiInterrupt

#endif

;++
;
; KiThreadStartup
;
; Routine Description:
;
;    The first switch to a new thread returns here from KiSwapStacks, with
;    the context switch frame KiInitializeContextThread built gone from the
;    stack, interrupts disabled, IRQL at SYNCH_LEVEL and
;
;       x19 - the user mode context record, or NULL for a system thread
;       x20 - start context
;       x21 - start routine
;       x22 - system routine
;       x23 - the trap frame of a user thread (below it the exception
;             frame, which the stack pointer is at)
;
;    x0 is the thread the processor ran before: the context switch is ended
;    first (the context swap lock of a multiprocessor released).
;
;    Interrupts are enabled, IRQL is lowered to APC_LEVEL and the system
;    routine called. If it returns, a user thread exits to user mode through
;    its trap frame; a system thread bug checks.
;
;--

        LEAF_ENTRY KiThreadStartup

        bl      KiSwapContextComplete           ; end the context switch
        msr     FPSR, xzr                       ; clear floating status
        msr     DAIFClr, #2
        mov     w0, #APC_LEVEL
        bl      KeLowerIrql
        mov     x0, x21                         ; start routine
        mov     x1, x20                         ; start context
        blr     x22                             ; call the system routine
        cbz     x19, %F10
        b       KiExceptionExit                 ; exit to user mode

10      mov     w0, #NO_USER_MODE_CONTEXT
        bl      KeBugCheck

        LEAF_END KiThreadStartup

;++
;
; VOID
; KiCallOnStack (
;    IN PVOID Routine,
;    IN ULONG_PTR Argument,
;    IN PVOID Stack
;    )
;
; Routine Description:
;
;    Calls a routine with one argument on another stack (the DPC list is
;    retired on the interrupt stack), and returns on the caller's.
;
; Arguments:
;
;    Routine (x0) - the routine.
;
;    Argument (x1) - its argument.
;
;    Stack (x2) - the highest address of the stack to call it on.
;
;--

        NESTED_ENTRY KiCallOnStack

        PROLOG_SAVE_REG_PAIR fp, lr, #-16!

        mov     x9, x0
        mov     x0, x1
        mov     sp, x2
        blr     x9
        mov     sp, fp

        EPILOG_RESTORE_REG_PAIR fp, lr, #16!
        EPILOG_RETURN

        NESTED_END KiCallOnStack

;++
;
; KiInterruptTemplate
;
; Routine Description:
;
;    The dispatch code of an interrupt object, of which every object has a
;    copy (KeInitializeInterrupt). The HAL's interrupt dispatcher calls it
;    through PCR->InterruptRoutine[] with x1 = the trap frame. It finds the
;    interrupt object it is in by its own address and goes on in the
;    object's dispatcher with x0 = the interrupt object and x1 = the trap
;    frame.
;
;    It must be DISPATCH_LENGTH instructions.
;
;--

        LEAF_ENTRY KiInterruptTemplate

        adr     x0, KiInterruptTemplate         ; the dispatch code of the object
        sub     x0, x0, #InDispatchCode         ; the object
        ldr     x9, [x0, #InDispatchAddress]
        br      x9

        LEAF_END KiInterruptTemplate

;++
;
; KiChainedDispatch
; KiFloatingDispatch
; KiInterruptDispatchRaise
; KiInterruptDispatchSame
;
; Routine Description:
;
;    The dispatchers of an interrupt object, entered from the object's
;    dispatch code with x0 = the interrupt object and x1 = the trap frame.
;    They are C (intsupc.c); the kernel declares these names without
;    arguments. The floating dispatch is the plain one: a trap has saved the
;    floating registers of the interrupted code already.
;
;--

        LEAF_ENTRY KiChainedDispatch
        b       KiArm64ChainedDispatch
        LEAF_END KiChainedDispatch

        LEAF_ENTRY KiFloatingDispatch
        b       KiArm64InterruptDispatchRaise
        LEAF_END KiFloatingDispatch

        LEAF_ENTRY KiInterruptDispatchRaise
        b       KiArm64InterruptDispatchRaise
        LEAF_END KiInterruptDispatchRaise

        LEAF_ENTRY KiInterruptDispatchSame
        b       KiArm64InterruptDispatchSame
        LEAF_END KiInterruptDispatchSame

;++
;
; KiUnexpectedInterrupt
; KiPassiveRelease
;
; Routine Description:
;
;    An interrupt on a vector not connected to an interrupt object is
;    dismissed, and so is one that has been passively released.
;
;--

        LEAF_ENTRY KiUnexpectedInterrupt
        ret
        LEAF_END KiUnexpectedInterrupt

        LEAF_ENTRY KiPassiveRelease
        ret
        LEAF_END KiPassiveRelease

;++
;
; VOID
; KeFlushCurrentTb (
;    VOID
;    )
;
; Routine Description:
;
;    Flushes the translation buffer of every entry of the address space in
;    force, on all processors (the instruction is broadcast by the
;    processors themselves; there is no interprocessor interrupt for it).
;
;--

        LEAF_ENTRY KeFlushCurrentTb

        dsb     ishst
        tlbi    vmalle1is
        dsb     ish
        isb
        ret

        LEAF_END KeFlushCurrentTb

;++
;
; VOID
; KiFlushSingleTb (
;    IN BOOLEAN Invalid,
;    IN PVOID Virtual
;    )
;
; Routine Description:
;
;    Flushes the translation of one page from the translation buffer, on all
;    processors.
;
; Arguments:
;
;    Invalid (w0) - not used.
;
;    Virtual (x1) - an address in the page.
;
;--

        LEAF_ENTRY KiFlushSingleTb

        dsb     ishst
        ubfx    x1, x1, #12, #44                ; the page of the address, no address space identifier
        tlbi    vae1is, x1
        dsb     ish
        isb
        ret

        LEAF_END KiFlushSingleTb

;++
;
; VOID
; KiArm64SetTranslationBase (
;    IN ULONG64 DirectoryTableBase
;    )
;
; Routine Description:
;
;    Makes a top level page table the one of both halves of the address
;    space (its first half for the user's addresses, its second for the
;    system's, which hold the same system entries in every process but for
;    the page tables' own mapping, hyperspace and the session), and flushes
;    what the translation buffer has of the address space left.
;
; Arguments:
;
;    DirectoryTableBase (x0) - the physical address of the top level table.
;
;--

        LEAF_ENTRY KiArm64SetTranslationBase

        msr     TTBR0_EL1, x0
        add     x0, x0, #0x800
        msr     TTBR1_EL1, x0
        isb
        tlbi    vmalle1
        dsb     nsh
        isb
        ret

        LEAF_END KiArm64SetTranslationBase

;++
;
; VOID
; KiArm64SweepDcacheRange (
;    IN PVOID BaseAddress,
;    IN SIZE_T Length
;    )
;
; VOID
; KiArm64SweepIcacheRange (
;    IN PVOID BaseAddress,
;    IN SIZE_T Length
;    )
;
; Routine Description:
;
;    The first cleans the data cache over a range to the point where the
;    instruction fetch reads it; the second also invalidates the instruction
;    cache over the range, on all processors.
;
; Arguments:
;
;    BaseAddress (x0) - the address of the range.
;
;    Length (x1) - its length in bytes.
;
;--

        LEAF_ENTRY KiArm64SweepDcacheRange

        cbz     x1, %F20
        add     x1, x0, x1                      ; end
        mrs     x2, CTR_EL0
        mov     x4, #4
        ubfx    x3, x2, #16, #4                 ; log2 of the words of a data cache line
        lsl     x3, x4, x3
        sub     x5, x3, #1
        bic     x0, x0, x5
10      dc      cvau, x0
        add     x0, x0, x3
        cmp     x0, x1
        blo     %B10
        dsb     ish
20      ret

        LEAF_END KiArm64SweepDcacheRange

        LEAF_ENTRY KiArm64SweepIcacheRange

        cbz     x1, %F40
        add     x1, x0, x1                      ; end
        mrs     x2, CTR_EL0
        mov     x4, #4
        ubfx    x3, x2, #16, #4                 ; log2 of the words of a data cache line
        lsl     x3, x4, x3
        and     x5, x2, #0xf                    ; of an instruction cache line
        lsl     x5, x4, x5
        sub     x6, x3, #1
        bic     x7, x0, x6
10      dc      cvau, x7
        add     x7, x7, x3
        cmp     x7, x1
        blo     %B10
        dsb     ish
        sub     x6, x5, #1
        bic     x7, x0, x6
30      ic      ivau, x7
        add     x7, x7, x5
        cmp     x7, x1
        blo     %B30
        dsb     ish
        isb
40      ret

        LEAF_END KiArm64SweepIcacheRange

        END
