/*++

Module Name:

    kearm64.c

Abstract:

    The ARM64 kernel's processor glue (after the 32-bit port's kearm.c): the
    C entry of system startup, which takes the processor from what the
    loader left (ARM64.md, "The loader and what it hands the kernel") to the
    kernel's own state, initializes the processor control region from the
    structures the loader allocated and calls KiInitializeKernel; the APC
    software interrupt; and the machine dependent routines the kernel of XP
    asks of every port.

Environment:

    Kernel mode.

--*/

#include "ki.h"

//
// The exception vectors (trap.asm).
//

extern UCHAR KiArm64VectorTable[];

//
// The system control register: what the kernel sets and what it clears of
// what the firmware left. Set: stack pointer alignment checks at both
// levels, user access to the cache type register, to the cache maintenance
// instructions and to the zeroing of a cache line, wait instructions not
// trapped. Cleared: alignment checks of data (code compiled for Windows
// reads and writes unaligned), writable implies not executable, big endian
// data at either level.
//

#define SCTLR_A         (1UI64 << 1)
#define SCTLR_SA        (1UI64 << 3)
#define SCTLR_SA0       (1UI64 << 4)
#define SCTLR_DZE       (1UI64 << 14)
#define SCTLR_UCT       (1UI64 << 15)
#define SCTLR_NTWI      (1UI64 << 16)
#define SCTLR_NTWE      (1UI64 << 18)
#define SCTLR_WXN       (1UI64 << 19)
#define SCTLR_SPAN      (1UI64 << 23)
#define SCTLR_E0E       (1UI64 << 24)
#define SCTLR_EE        (1UI64 << 25)
#define SCTLR_UCI       (1UI64 << 26)

//
// SPAN: an exception leaves "privileged access never" (PSTATE.PAN) as it
// was. Without it a processor that has PAN sets it at every exception, and
// the kernel, which reads the memory of user mode and the page table
// entries of it in its handlers, faults there for good: the firmware of
// VMware Fusion hands the processor over with SPAN clear, and the first
// fault of a system thread never ended (2026-12-23; the firmware of QEMU
// and the port's own for the Raspberry Pi have it set).
//

#define SCTLR_SET       (SCTLR_SA | SCTLR_SA0 | SCTLR_DZE | SCTLR_UCT | \
                         SCTLR_NTWI | SCTLR_NTWE | SCTLR_UCI | SCTLR_SPAN)

#define ARM64_ID_AA64MMFR1_EL1  ARM64_SYSREG(3,0, 0, 7,1)   // Memory model features: PAN in bits 23:20
#define ARM64_PAN               ARM64_SYSREG(3,0, 4, 2,3)   // PSTATE.PAN

#define SCTLR_CLEAR     (SCTLR_A | SCTLR_WXN | SCTLR_E0E | SCTLR_EE)

#define ARM64_CNTKCTL_EL1       ARM64_SYSREG(3,0,14, 1,0)   // Counter-timer kernel control
#define CNTKCTL_EL0PCTEN        (1UI64 << 0)
#define CNTKCTL_EL0VCTEN        (1UI64 << 1)

//
// Floating point and SIMD are not trapped at either level (CPACR_EL1.FPEN).
//

#define CPACR_FPEN      (3UI64 << 20)


VOID
KiApcInterrupt (
    VOID
    )

/*++

Routine Description:

    The APC_LEVEL software interrupt (PCR->InterruptRoutine[APC_LEVEL]):
    delivers kernel mode APCs. User mode APCs are delivered as a thread
    returns to user mode (KiTrapExit), so no frames are needed.

--*/

{
    KiDeliverApc(KernelMode, NULL, NULL);
}


static
VOID
KiArm64CacheSize (
    IN ULONG Selection,
    OUT PULONG Size,
    OUT PULONG FillSize
    )

/*++

Routine Description:

    Reads the size and the line size of one cache.

Arguments:

    Selection - Supplies the cache: its level less one, shifted left once,
        with the low bit set for an instruction cache (CSSELR_EL1).

    Size - Receives the size of the cache in bytes; zero if there is none
        at that level.

    FillSize - Receives the size of its line in bytes.

--*/

{

    ULONG64 Clidr;
    ULONG64 Ccsidr;
    ULONG Type;

    *Size = 0;
    *FillSize = 0;
    Clidr = _ReadStatusReg(ARM64_CLIDR_EL1);
    Type = (ULONG)(Clidr >> ((Selection >> 1) * 3)) & 7;

    //
    // (The cache type of the level: 1 an instruction cache only, 2 a data
    // cache only, 3 separate caches, 4 a unified cache.)
    //

    if ((Type == 0) ||
        (((Selection & 1) != 0) && ((Type & 1) == 0)) ||
        (((Selection & 1) == 0) && (Type == 1))) {
        return;
    }

    _WriteStatusReg(ARM64_CSSELR_EL1, Selection);
    __isb(_ARM64_BARRIER_SY);
    Ccsidr = _ReadStatusReg(ARM64_CCSIDR_EL1);
    *FillSize = 1 << ((ULONG)(Ccsidr & 7) + 4);
    *Size = *FillSize *
            (((ULONG)(Ccsidr >> 3) & 0x3ff) + 1) *
            (((ULONG)(Ccsidr >> 13) & 0x7fff) + 1);
}


VOID
KiArm64Initialize (
    IN PLOADER_PARAMETER_BLOCK LoaderBlock
    )

/*++

Routine Description:

    System startup, called from KiSystemStartup (start.asm) on the kernel
    stack of the loader block with interrupts masked: installs the exception
    vectors, sets the system control the kernel runs with, initializes the
    PCR from the structures the loader allocated and initializes the kernel.
    Returns as the idle thread at HIGH_LEVEL.

    The translation is the loader's and stays: both halves of the address
    space by the top level page table, which becomes the page table of the
    system process (initkr.c), the memory attributes the kernel's.

Arguments:

    LoaderBlock - Supplies a pointer to the loader parameter block.

--*/

{

    PKPCR Pcr = (LoaderBlock->u.Arm64.PcrAddress != 0) ?
                    (PKPCR)LoaderBlock->u.Arm64.PcrAddress :
                    (PKPCR)KSEG_ADDRESS(LoaderBlock->u.Arm64.PcrPage);
    CCHAR Number = ((PKPRCB)LoaderBlock->Prcb)->Number;
    ULONG64 Ctr;

    _WriteStatusReg(ARM64_VBAR_EL1, (ULONG64)KiArm64VectorTable);
    _WriteStatusReg(ARM64_CPACR_EL1, CPACR_FPEN);
    _WriteStatusReg(ARM64_SCTLR_EL1,
                    (_ReadStatusReg(ARM64_SCTLR_EL1) | SCTLR_SET) & ~SCTLR_CLEAR);

    //
    // (PAN itself off, on a processor that has it: whoever ran before may
    // have left it on.)
    //

    if (((_ReadStatusReg(ARM64_ID_AA64MMFR1_EL1) >> 20) & 0xF) != 0) {
        _WriteStatusReg(ARM64_PAN, 0);
    }

    __isb(_ARM64_BARRIER_SY);

    //
    // The counter of the generic timer and its frequency (CNTVCT_EL0,
    // CNTPCT_EL0, CNTFRQ_EL0) can be read in user mode, as on Windows for
    // ARM64: the x86 processor of WOW64 (Box64, wow64cpu.dll) reads them for
    // the time stamp counter of x86. Without, the first read ended an x86
    // program with STATUS_PRIVILEGED_INSTRUCTION.
    //

    _WriteStatusReg(ARM64_CNTKCTL_EL1,
                    _ReadStatusReg(ARM64_CNTKCTL_EL1) | CNTKCTL_EL0PCTEN | CNTKCTL_EL0VCTEN);

    __isb(_ARM64_BARRIER_SY);

    KiSetProcessorControlRegion(Pcr);
    KiSetCurrentThread(LoaderBlock->Thread);
    KiSetCurrentTeb(NULL);

    //
    // Initialize the PCR from the structures and stacks the loader allocated
    // (BlSetupForNt).
    //

    Pcr->MajorVersion = PCR_MAJOR_VERSION;
    Pcr->MinorVersion = PCR_MINOR_VERSION;
    Pcr->Prcb = (PKPRCB)LoaderBlock->Prcb;
    Pcr->InitialStack = (PVOID)LoaderBlock->KernelStack;
    Pcr->PanicStack = (PVOID)LoaderBlock->u.Arm64.PanicStack;
    Pcr->InterruptStack = (PVOID)LoaderBlock->u.Arm64.InterruptStack;
    Pcr->CurrentThread = (PKTHREAD)LoaderBlock->Thread;
    Pcr->Teb = NULL;
    Pcr->ProcessorId = (ULONG)_ReadStatusReg(ARM64_MIDR_EL1);
    Pcr->Number = Number;
    Pcr->CurrentIrql = HIGH_LEVEL;
    Pcr->CachePolicy = CACHED_POLICY;
    Pcr->AlignedCachePolicy = CACHED_POLICY << 2;

    //
    // The caches, from the processor's own description of them: the first
    // level's, and the second level's if there is one.
    //

    KiArm64CacheSize(0, &Pcr->FirstLevelDcacheSize, &Pcr->FirstLevelDcacheFillSize);
    KiArm64CacheSize(1, &Pcr->FirstLevelIcacheSize, &Pcr->FirstLevelIcacheFillSize);
    KiArm64CacheSize(2, &Pcr->SecondLevelDcacheSize, &Pcr->SecondLevelDcacheFillSize);
    KiArm64CacheSize(3, &Pcr->SecondLevelIcacheSize, &Pcr->SecondLevelIcacheFillSize);
    if (Pcr->SecondLevelIcacheSize == 0) {
        Pcr->SecondLevelIcacheSize = Pcr->SecondLevelDcacheSize;
        Pcr->SecondLevelIcacheFillSize = Pcr->SecondLevelDcacheFillSize;
    }

    //
    // The data and instruction cache fill sizes and alignments are the
    // smallest lines of all the caches (CTR_EL0), which the cache
    // maintenance of a range steps by, and the DMA alignment of the HAL.
    //

    Ctr = _ReadStatusReg(ARM64_CTR_EL0);
    Pcr->DcacheFillSize = 4 << ((ULONG)(Ctr >> 16) & 0xf);
    Pcr->DcacheAlignment = Pcr->DcacheFillSize - 1;
    Pcr->IcacheFillSize = 4 << ((ULONG)Ctr & 0xf);
    Pcr->IcacheAlignment = Pcr->IcacheFillSize - 1;

    KiInitializeKernel((PKPROCESS)LoaderBlock->Process,
                       (PKTHREAD)LoaderBlock->Thread,
                       (PVOID)LoaderBlock->KernelStack,
                       (PKPRCB)LoaderBlock->Prcb,
                       Number,
                       LoaderBlock);
}

//
// NT 5.1: the machine dependent routines the kernel of XP adds, with their
// ARM64 bodies: interrupt disable, DPC state, page zeroing, the floating
// point state of a kernel mode user, the processor state of hibernation,
// and the object of an unexpected interrupt.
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
    about to use: the floating point control register. The registers a
    caller uses are its own, as the procedure call standard has them, and a
    context switch keeps the nonvolatile ones; a trap keeps all of them of
    the interrupted code.

Return Value:

    STATUS_SUCCESS.

--*/

{
    FloatSave->Fpcr = (ULONG)_ReadStatusReg(ARM64_FPCR);
    return STATUS_SUCCESS;
}


NTSTATUS
KeRestoreFloatingPointState (
    IN PKFLOATING_SAVE FloatSave
    )

/*++

Routine Description:

    This function restores the floating point control saved by
    KeSaveFloatingPointState.

Return Value:

    STATUS_SUCCESS.

--*/

{
    _WriteStatusReg(ARM64_FPCR, FloatSave->Fpcr);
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

    PKSPECIAL_REGISTERS Special = &ProcessorState->SpecialRegisters;

    _WriteStatusReg(ARM64_MAIR_EL1, Special->Mair);
    _WriteStatusReg(ARM64_TCR_EL1, Special->Tcr);
    _WriteStatusReg(ARM64_TTBR0_EL1, Special->Ttbr0);
    _WriteStatusReg(ARM64_TTBR1_EL1, Special->Ttbr1);
    _WriteStatusReg(ARM64_CONTEXTIDR_EL1, Special->Contextidr);
    _WriteStatusReg(ARM64_VBAR_EL1, Special->Vbar);
    _WriteStatusReg(ARM64_CPACR_EL1, Special->Cpacr);
    __isb(_ARM64_BARRIER_SY);
    _WriteStatusReg(ARM64_SCTLR_EL1, Special->Sctlr);
    __isb(_ARM64_BARRIER_SY);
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
    none on ARM64, whose processors the HAL and KiArm64Initialize prepared.

Return Value:

    TRUE.

--*/

{
    return TRUE;
}
