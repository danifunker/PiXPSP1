/*++

Module Name:

    keriscv64.c

Abstract:

    The RISC-V 64 kernel's processor glue (ke\arm64\kearm64.c): the C entry of
    system startup, which takes the processor from what the loader left to the
    kernel's own state, initializes the processor control region from the
    structures the loader allocated and calls KiInitializeKernel; the APC
    software interrupt; and the machine dependent routines the kernel of XP
    asks of every port.

Environment:

    Kernel mode.

--*/

#include "ki.h"

//
// NtCurrentTeb (nxriscv64.h) reads the TEB from the PCR by this offset.
//

C_ASSERT(FIELD_OFFSET(KPCR, Teb) == 112);

//
// The trap entry (trap.s).
//

VOID KiTrapEntry (VOID);

//
// What the processors can do (riscv64.h), which the HAL tells.
//

ULONG KeProcessorExtensions;

//
// The lines of the caches, until the HAL tells others (the processor itself
// does not say): what every processor the port runs on has.
//

#define KI_DEFAULT_CACHE_LINE 64
#define KI_DEFAULT_CACHE_SIZE (32 * 1024)

//
// What user mode may read of the counters: the time, which is the time stamp
// counter of the port (ntriscv64.w), and the retired instructions and cycles.
//

#define SCOUNTEREN_CY 0x1
#define SCOUNTEREN_TM 0x2
#define SCOUNTEREN_IR 0x4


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


VOID
KiRiscv64Initialize (
    IN PLOADER_PARAMETER_BLOCK LoaderBlock
    )

/*++

Routine Description:

    System startup, called from KiSystemStartup (start.s) on the kernel stack
    of the loader block with interrupts disabled: installs the trap entry,
    sets the status the kernel runs with, initializes the PCR from the
    structures the loader allocated and initializes the kernel. Returns as
    the idle thread at HIGH_LEVEL.

    The translation is the loader's and stays: its tables become those of the
    system process (initkr.c).

    N.B. tp is not the PCR until it is set here: nothing before that may use
         the PCR, the current thread or the IRQL.

Arguments:

    LoaderBlock - Supplies a pointer to the loader parameter block.

--*/

{
    PKPCR Pcr = (LoaderBlock->u.RiscV64.PcrAddress != 0) ?
                    (PKPCR)LoaderBlock->u.RiscV64.PcrAddress :
                    (PKPCR)KSEG_ADDRESS(LoaderBlock->u.RiscV64.PcrPage);
    CCHAR Number = ((PKPRCB)LoaderBlock->Prcb)->Number;

    //
    // A trap takes the PCR from tp and the stack limit from the PCR, so both
    // are there before the trap entry is.
    //

    Pcr->InitialStack = (PVOID)LoaderBlock->KernelStack;
    Pcr->StackLimit = (PVOID)(LoaderBlock->KernelStack - KERNEL_STACK_SIZE);
    Pcr->PanicStack = (PVOID)LoaderBlock->u.RiscV64.PanicStack;
    Pcr->InterruptStack = (PVOID)LoaderBlock->u.RiscV64.InterruptStack;
    KiSetProcessorControlRegion(Pcr);
    __riscv_write_csr(stvec, (ULONG_PTR)KiTrapEntry);

    //
    // No source of interrupts is enabled until the HAL enables it. The status:
    // the kernel may read and write user pages, a page that is only executable
    // is not readable, and the floating registers are on.
    //

    __riscv_write_csr(sie, 0);
    __riscv_clear_csr(sstatus, SSTATUS_MXR | SSTATUS_SPP | SSTATUS_SPIE);
    __riscv_set_csr(sstatus, SSTATUS_SUM | SSTATUS_FS_DIRTY);
    __asm__ __volatile__ ("fscsr zero");
    __riscv_write_csr(scounteren, SCOUNTEREN_CY | SCOUNTEREN_TM | SCOUNTEREN_IR);

    //
    // Initialize the PCR from the structures and stacks the loader allocated
    // (BlSetupForNt).
    //

    Pcr->MajorVersion = PCR_MAJOR_VERSION;
    Pcr->MinorVersion = PCR_MINOR_VERSION;
    Pcr->Self = Pcr;
    Pcr->Prcb = (PKPRCB)LoaderBlock->Prcb;
    Pcr->Prcb->Pcr = Pcr;
    Pcr->CurrentThread = (PKTHREAD)LoaderBlock->Thread;
    Pcr->Teb = NULL;
    Pcr->HartId = LoaderBlock->u.RiscV64.HartId;
    Pcr->Number = Number;
    Pcr->CurrentIrql = HIGH_LEVEL;
    Pcr->CachePolicy = CACHED_POLICY;
    Pcr->AlignedCachePolicy = CACHED_POLICY;
    Pcr->CurrentPdr = KiRiscv64DirectoryTableBase();

    //
    // The HAL corrects these from the tables of the firmware. The alignment is
    // what a device's memory that is not coherent is flushed by.
    //

    Pcr->FirstLevelDcacheSize = KI_DEFAULT_CACHE_SIZE;
    Pcr->FirstLevelDcacheFillSize = KI_DEFAULT_CACHE_LINE;
    Pcr->FirstLevelIcacheSize = KI_DEFAULT_CACHE_SIZE;
    Pcr->FirstLevelIcacheFillSize = KI_DEFAULT_CACHE_LINE;
    Pcr->SecondLevelDcacheSize = 0;
    Pcr->SecondLevelDcacheFillSize = 0;
    Pcr->SecondLevelIcacheSize = 0;
    Pcr->SecondLevelIcacheFillSize = 0;
    Pcr->DcacheFillSize = KI_DEFAULT_CACHE_LINE;
    Pcr->DcacheAlignment = KI_DEFAULT_CACHE_LINE - 1;
    Pcr->IcacheFillSize = KI_DEFAULT_CACHE_LINE;
    Pcr->IcacheAlignment = KI_DEFAULT_CACHE_LINE - 1;

    KiInitializeKernel((PKPROCESS)LoaderBlock->Process,
                       (PKTHREAD)LoaderBlock->Thread,
                       (PVOID)LoaderBlock->KernelStack,
                       (PKPRCB)LoaderBlock->Prcb,
                       Number,
                       LoaderBlock);
}

//
// NT 5.1: the machine dependent routines the kernel of XP adds: interrupt
// disable, DPC state, page zeroing, the floating point state of a kernel mode
// user, the processor state of hibernation, and the object of an unexpected
// interrupt.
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

    This function saves the floating point state a kernel mode caller is about
    to use: the control and status register. The registers a caller uses are
    its own, as the calling standard has them, and a context switch keeps the
    nonvolatile ones; a trap keeps all of them of the interrupted code.

Return Value:

    STATUS_SUCCESS.

--*/

{
    FloatSave->Fcsr = (ULONG)__riscv_read_csr(fcsr);
    return STATUS_SUCCESS;
}


NTSTATUS
KeRestoreFloatingPointState (
    IN PKFLOATING_SAVE FloatSave
    )

/*++

Routine Description:

    This function restores the floating point control and status saved by
    KeSaveFloatingPointState.

Return Value:

    STATUS_SUCCESS.

--*/

{
    __riscv_write_csr(fcsr, FloatSave->Fcsr);
    return STATUS_SUCCESS;
}


VOID
KiRestoreProcessorControlState (
    IN PKPROCESSOR_STATE ProcessorState
    )

/*++

Routine Description:

    This function restores the control state of the processor that
    KiSaveProcessorControlState saved. It is called with interrupts disabled
    and leaves them so.

--*/

{
    PKSPECIAL_REGISTERS Special = &ProcessorState->SpecialRegisters;

    __riscv_write_csr(stvec, Special->Stvec);
    __riscv_write_csr(scounteren, Special->Scounteren);
    __riscv_write_csr(satp, Special->Satp);
    KeFlushCurrentTb();
    __riscv_write_csr(sie, Special->Sie);
    __riscv_set_csr(sstatus, SSTATUS_SUM | SSTATUS_FS_DIRTY);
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
    none, the HAL and KiRiscv64Initialize prepared the processors.

Return Value:

    TRUE.

--*/

{
    return TRUE;
}
