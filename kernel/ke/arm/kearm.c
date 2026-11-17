/*++

Copyright (c) 2026

Module Name:

    kearm.c

Abstract:

    ARMv7-A kernel architecture glue for the NT 3.5 / Raspberry Pi 2 port: the
    system startup C entry, which initializes the boot processor's PCR from the
    structures the OS Loader allocated, turns on the caches and calls
    KiInitializeKernel (the KE/MIPS X4START.S KiSystemBegin sequence), and the
    APC software interrupt.

Environment:

    Kernel mode.

--*/

#include "ki.h"

extern VOID KiArmInitializeVectors(ULONG Number);
extern VOID KiArmStartTranslation(PLOADER_PARAMETER_BLOCK LoaderBlock);
extern VOID KiArmStartProcessorTranslation(PKPROCESS Process);

//
// KiApcInterrupt - the APC_LEVEL software interrupt (PCR->InterruptRoutine
// [APC_LEVEL]): deliver kernel mode APCs through the genuine KiDeliverApc.
// User mode APCs are delivered as a thread returns to user mode (KiTrapExit),
// so no frames are needed (KE/MIPS XXAPCINT.S builds none for kernel mode).
//

VOID KiApcInterrupt(VOID)
{
    KiDeliverApc(KernelMode, NULL, NULL);
}

//
// Turn on the caches, which the ARC firmware leaves off: invalidate the data and
// unified caches by set and way to the level of coherency, the instruction cache,
// the branch predictor and the TB, then enable the data and instruction caches
// and branch prediction. The translation table walks are cached as well
// (tbarm.c). The interlocked operations need the caches on a Cortex-A53, which
// makes exclusive accesses to uncached memory through a global monitor the
// BCM2837 does not have.
//

#define SCTLR_C     (1 << 2)
#define SCTLR_Z     (1 << 11)
#define SCTLR_I     (1 << 12)

static VOID KiArmEnableCaches(VOID)
{
    ULONG Clidr = _MoveFromCoprocessor(15, 1, 0, 0, 1);
    ULONG Level, Ccsidr, LineShift, Ways, Sets, WayShift, Way, Set;

    for (Level = 0; Level < ((Clidr >> 24) & 7); Level += 1) {
        if (((Clidr >> (Level * 3)) & 7) < 2) {
            continue;
        }

        _MoveToCoprocessor(Level << 1, 15, 2, 0, 0, 0);
        __isb(_ARM_BARRIER_SY);
        Ccsidr = _MoveFromCoprocessor(15, 1, 0, 0, 0);
        LineShift = (Ccsidr & 7) + 4;
        Ways = (Ccsidr >> 3) & 0x3FF;
        Sets = (Ccsidr >> 13) & 0x7FFF;
        WayShift = Ways != 0 ? _CountLeadingZeros(Ways) : 0;
        for (Way = 0; Way <= Ways; Way += 1) {
            for (Set = 0; Set <= Sets; Set += 1) {
                _MoveToCoprocessor((Way << WayShift) | (Set << LineShift) | (Level << 1),
                                   15, 0, 7, 6, 2);
            }
        }
    }

    _MoveToCoprocessor(0, 15, 2, 0, 0, 0);
    __dsb(_ARM_BARRIER_SY);
    _MoveToCoprocessor(0, 15, 0, 7, 5, 0);
    _MoveToCoprocessor(0, 15, 0, 7, 5, 6);
    _MoveToCoprocessor(0, 15, 0, 8, 7, 0);
    __dsb(_ARM_BARRIER_SY);
    __isb(_ARM_BARRIER_SY);
    _MoveToCoprocessor(_MoveFromCoprocessor(15, 0, 1, 0, 0) | SCTLR_C | SCTLR_Z | SCTLR_I,
                       15, 0, 1, 0, 0);
    __isb(_ARM_BARRIER_SY);
}

//
// System startup, called from KiSystemStartup (armstart.asm) with the loader
// parameter block: install the exception vectors, initialize the PCR from the
// structures the OS Loader allocated, start translation, turn on the caches,
// and initialize the kernel (the KE/MIPS X4START.S KiSystemBegin sequence).
// Returns as the idle thread at HIGH_LEVEL. Another processor runs it from
// KiInitializeSystem with the structures KeStartAllProcessors allocated and
// its number in its processor block (HalStartNextProcessor); its startup has
// taken the kernel-only table and turned its caches on, and it takes the
// table of the idle process.
//

VOID KiArmInitialize(PLOADER_PARAMETER_BLOCK LoaderBlock)
{
    PKPCR Pcr = (PKPCR)(KSEG0_BASE | (LoaderBlock->u.Arm.PcrPage << PAGE_SHIFT));
    CCHAR Number = ((PKPRCB)LoaderBlock->Prcb)->Number;
    ULONG Midr;

    KiArmInitializeVectors(Number);
    KiSetProcessorControlRegion(Pcr);
    KiSetCurrentThread(LoaderBlock->Thread);
    KiSetCurrentTeb(NULL);

    //
    // Initialize the PCR from the structures and stacks the OS Loader allocated
    // (BlSetupForNt), as KE/MIPS X4START.S KiSystemBegin does.
    //

    Midr = _MoveFromCoprocessor(15, 0, 0, 0, 0);
    Pcr->MajorVersion = PCR_MAJOR_VERSION;
    Pcr->MinorVersion = PCR_MINOR_VERSION;
    Pcr->Prcb = (PKPRCB)LoaderBlock->Prcb;
    Pcr->InitialStack = (PVOID)LoaderBlock->KernelStack;
    Pcr->PanicStack = (PVOID)LoaderBlock->u.Arm.PanicStack;
    Pcr->InterruptStack = (PVOID)LoaderBlock->u.Arm.InterruptStack;
    Pcr->CurrentThread = (PKTHREAD)LoaderBlock->Thread;
    Pcr->Teb = NULL;
    Pcr->ProcessorId = Midr;
    Pcr->Number = Number;
    Pcr->CurrentIrql = HIGH_LEVEL;
    Pcr->CachePolicy = CACHED_POLICY;
    Pcr->AlignedCachePolicy = CACHED_POLICY << 3;
    Pcr->FirstLevelDcacheSize = LoaderBlock->u.Arm.FirstLevelDcacheSize;
    Pcr->FirstLevelDcacheFillSize = LoaderBlock->u.Arm.FirstLevelDcacheFillSize;
    Pcr->FirstLevelIcacheSize = LoaderBlock->u.Arm.FirstLevelIcacheSize;
    Pcr->FirstLevelIcacheFillSize = LoaderBlock->u.Arm.FirstLevelIcacheFillSize;
    Pcr->SecondLevelDcacheSize = LoaderBlock->u.Arm.SecondLevelDcacheSize;
    Pcr->SecondLevelDcacheFillSize = LoaderBlock->u.Arm.SecondLevelDcacheFillSize;
    Pcr->SecondLevelIcacheSize = LoaderBlock->u.Arm.SecondLevelIcacheSize;
    Pcr->SecondLevelIcacheFillSize = LoaderBlock->u.Arm.SecondLevelIcacheFillSize;

    //
    // The data and instruction cache fill sizes and alignments: those of the
    // second level caches if there are, else of the first (the DMA alignment
    // of the HAL and the default alignment requirement of a device).
    //

    Pcr->DcacheFillSize = Pcr->SecondLevelDcacheSize != 0 ?
        Pcr->SecondLevelDcacheFillSize : Pcr->FirstLevelDcacheFillSize;
    Pcr->DcacheAlignment = Pcr->DcacheFillSize - 1;
    Pcr->IcacheFillSize = Pcr->SecondLevelIcacheSize != 0 ?
        Pcr->SecondLevelIcacheFillSize : Pcr->FirstLevelIcacheFillSize;
    Pcr->IcacheAlignment = Pcr->IcacheFillSize - 1;

    //
    // Build and load the kernel's translation tables and the page directory,
    // or, on another processor, take the table of the idle process.
    //

    if (Number == 0) {
        KiArmStartTranslation(LoaderBlock);
        KiArmEnableCaches();

#if !defined(NT_UP)

    } else {
        KiArmStartProcessorTranslation((PKPROCESS)LoaderBlock->Process);

#endif

    }

    KiInitializeKernel((PKPROCESS)LoaderBlock->Process,
                       (PKTHREAD)LoaderBlock->Thread,
                       (PVOID)LoaderBlock->KernelStack,
                       (PKPRCB)LoaderBlock->Prcb,
                       Number,
                       LoaderBlock);
}

//
// NT 5.1: the machine dependent routines the kernel of XP adds, with their
// ARM bodies: interrupt disable, DPC state, page zeroing, the floating point
// state of a kernel mode user, the processor state of hibernation, and the
// object of an unexpected interrupt.
//

KINTERRUPT KxUnexpectedInterrupt;

BOOLEAN
KeDisableInterrupts (
    VOID
    )

/*++

Routine Description:

    This function disables interrupts.

Return Value:

    Whether interrupts were enabled (KeRestoreInterrupts restores them).

--*/

{
    return KiDisableInterrupts();
}

BOOLEAN
FASTCALL
KeTryToAcquireSpinLockAtDpcLevel (
    IN PKSPIN_LOCK SpinLock
    )

/*++

Routine Description:

    This function attempts to acquire a spin lock at DISPATCH_LEVEL or above
    without waiting.

Return Value:

    TRUE if the lock is acquired, FALSE if it is owned.

--*/

{
#if defined(NT_UP)

    UNREFERENCED_PARAMETER(SpinLock);
    return TRUE;

#else

    return KiTryToAcquireSpinLock(SpinLock);

#endif
}

VOID
KeZeroPage (
    IN PVOID PageBase
    )

/*++

Routine Description:

    This function zeroes a page.

Arguments:

    PageBase - Supplies the virtual address of the page.

--*/

{
    RtlZeroMemory(PageBase, PAGE_SIZE);
}

NTSTATUS
KeSaveFloatingPointState (
    OUT PKFLOATING_SAVE FloatSave
    )

/*++

Routine Description:

    This function saves the floating point state a kernel mode caller is
    about to use: the floating status and control of VFP. The registers a
    caller uses are its own, as the procedure call standard has them, and a
    context switch keeps the nonvolatile ones; the dispatch interrupt keeps
    the volatile ones of an interrupted thread.

Return Value:

    STATUS_SUCCESS.

--*/

{
    FloatSave->Fpscr = _MoveFromCoprocessor(10, 7, 1, 0, 0);
    return STATUS_SUCCESS;
}

NTSTATUS
KeRestoreFloatingPointState (
    IN PKFLOATING_SAVE FloatSave
    )

/*++

Routine Description:

    This function restores the floating status and control saved by
    KeSaveFloatingPointState.

Return Value:

    STATUS_SUCCESS.

--*/

{
    _MoveToCoprocessor(FloatSave->Fpscr, 10, 7, 1, 0, 0);
    return STATUS_SUCCESS;
}

VOID
KiRestoreProcessorControlState (
    IN PKPROCESSOR_STATE ProcessorState
    )

/*++

Routine Description:

    This function restores the control state of the processor that
    KiSaveProcessorControlState saved: the translation registers, then the
    system control register, with the TB flushed.

--*/

{
    _MoveToCoprocessor(ProcessorState->Ttbcr, 15, 0, 2, 0, 2);
    _MoveToCoprocessor(ProcessorState->Ttbr0, 15, 0, 2, 0, 0);
    _MoveToCoprocessor(ProcessorState->Ttbr1, 15, 0, 2, 0, 1);
    _MoveToCoprocessor(ProcessorState->Dacr, 15, 0, 3, 0, 0);
    _MoveToCoprocessor(ProcessorState->Contextidr, 15, 0, 13, 0, 1);
    __isb(_ARM_BARRIER_SY);
    _MoveToCoprocessor(ProcessorState->Sctlr, 15, 0, 1, 0, 0);
    __isb(_ARM_BARRIER_SY);
    KeFlushCurrentTb();
}

VOID
__cdecl
KeSaveStateForHibernate (
    IN PKPROCESSOR_STATE ProcessorState
    )

/*++

Routine Description:

    This function saves the state of the processor for hibernation: its
    context and its control state.

--*/

{
    RtlCaptureContext(&ProcessorState->ContextFrame);
    KiSaveProcessorControlState(ProcessorState);
}

BOOLEAN
KiInitMachineDependent (
    VOID
    )

/*++

Routine Description:

    This function performs the machine dependent initialization of phase 1:
    none on ARM, whose processors the HAL and KiArmInitialize prepared.

Return Value:

    TRUE.

--*/

{
    return TRUE;
}
