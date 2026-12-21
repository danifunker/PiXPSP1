/*++

Module Name:

    halmp.c

Abstract:

    The other processors of the ARM64 HAL: each is started through the
    firmware's power state coordination interface (PSCI, CPU_ON), which
    enters it at a physical address with the translation off, at the
    exception level the firmware left the first processor at.

    The entry is HalpProcessorStart (halasm.asm). It gets the physical
    address of a block of what the processor needs: the translation control
    of the first processor, a translation table that maps the page of the
    entry at its physical address (made here: the kernel's table has no
    such mapping: halfw.c), the system half of the kernel's table, and where to go
    on once the translation is on: HalpProcessorStartMapped, which puts the
    kernel's table in place of the temporary one and enters the kernel
    where the processor state says, with the loader block.

    The memory the processor reads before its caches are on (the block, the
    tables, the entry's code) is written back from the data cache first.

Environment:

    Kernel mode, phase 1 of system initialization.

--*/

#include "halp.h"
#include "stdio.h"

#if !defined(NT_UP)

#define PSCI_CPU_ON 0xC4000003UI64

//
// The block the entry reads (halasm.asm has the offsets).
//

typedef struct _HALP_PROCESSOR_START {
    ULONG64 IdentityTable;
    ULONG64 SystemTable;
    ULONG64 TranslationControl;
    ULONG64 MemoryAttributes;
    ULONG64 SystemControl;
    ULONG64 Continue;
    ULONG64 KernelTable;
    ULONG64 LoaderBlock;
    ULONG64 Entry;
} HALP_PROCESSOR_START, *PHALP_PROCESSOR_START;

VOID
HalpProcessorStart (
    VOID
    );

VOID
HalpProcessorStartEnd (
    VOID
    );

VOID
HalpProcessorStartMapped (
    VOID
    );

static HALP_PROCESSOR_START HalpStartBlock;
static RESTART_BLOCK HalpRestartBlock[MAXIMUM_PROCESSORS];
static ULONG HalpNextProcessor;
static ULONG HalpStartedProcessors = 1;
static ULONG64 HalpBootMpidr;

#define HAL_SYSREG_MPIDR_EL1    ARM64_SYSREG(3, 0, 0, 0, 5)
#define HAL_SYSREG_SCTLR_EL1    ARM64_SYSREG(3, 0, 1, 0, 0)
#define HAL_SYSREG_TTBR0_EL1    ARM64_SYSREG(3, 0, 2, 0, 0)
#define HAL_SYSREG_TCR_EL1      ARM64_SYSREG(3, 0, 2, 0, 2)
#define HAL_SYSREG_MAIR_EL1     ARM64_SYSREG(3, 0, 10, 2, 0)

#define HAL_MPIDR_AFFINITY      0x000000FF00FFFFFFUI64

static ULONG64 HalpStartTable;

BOOLEAN
HalStartNextProcessor (
    IN PLOADER_PARAMETER_BLOCK LoaderBlock,
    IN PKPROCESSOR_STATE ProcessorState
    )

/*++

Routine Description:

    This function is called to start the next processor: the next of the
    processors the firmware's tables name that is not the one that runs,
    by the firmware's CPU_ON. The processor enters the kernel at the
    program counter of the processor state with the loader block as its
    argument; it finds its stack in the loader block.

Arguments:

    LoaderBlock - Supplies a pointer to the loader parameter block.

    ProcessorState - Supplies a pointer to the processor state to be used to
        start the processor.

Return Value:

    If a processor is successfully started, then a value of TRUE is
    returned. Otherwise a value of FALSE is returned. If a value of TRUE is
    returned, then the logical processor number is stored in the processor
    control block specified by the loader block.

--*/

{

    PKPRCB Prcb = (PKPRCB)LoaderBlock->Prcb;
    ULONG64 KernelTable;
    ULONG64 Entry;
    ULONG64 Result;
    ULONG Length;
    CHAR Text[96];

    if (HalpBootMpidr == 0) {
        HalpBootMpidr = _ReadStatusReg(HAL_SYSREG_MPIDR_EL1) | (1UI64 << 63);
    }

    //
    // What every processor is started with: the translation of this one,
    // and the tables.
    //

    Entry = (ULONG64)MmGetPhysicalAddress((PVOID)(ULONG_PTR)HalpProcessorStart).QuadPart;
    Length = (ULONG)((ULONG_PTR)HalpProcessorStartEnd - (ULONG_PTR)HalpProcessorStart);
    if (HalpStartTable == 0) {
        HalpStartTable = HalpCreateIdentityTable();
        if ((HalpStartTable == 0) ||
            (HalpIdentityMap(HalpStartTable, Entry, Length, FALSE) == FALSE)) {

            HalpStartTable = 0;
            return FALSE;
        }
    }

    HalpStartBlock.IdentityTable = HalpStartTable;

    //
    // The kernel's table is that of the process this runs in, the system
    // process, which has the table of the idle process a processor starts
    // in: its first half for the user's addresses, its second for the
    // system's.
    //

    KernelTable = _ReadStatusReg(HAL_SYSREG_TTBR0_EL1) & 0x0000FFFFFFFFF000UI64;
    HalpStartBlock.KernelTable = KernelTable;
    HalpStartBlock.SystemTable = KernelTable + 0x800;
    HalpStartBlock.TranslationControl = _ReadStatusReg(HAL_SYSREG_TCR_EL1);
    HalpStartBlock.MemoryAttributes = _ReadStatusReg(HAL_SYSREG_MAIR_EL1);
    HalpStartBlock.SystemControl = _ReadStatusReg(HAL_SYSREG_SCTLR_EL1);
    HalpStartBlock.Continue = (ULONG64)(ULONG_PTR)HalpProcessorStartMapped;
    HalpStartBlock.LoaderBlock = ProcessorState->ContextFrame.X0;
    HalpStartBlock.Entry = ProcessorState->ContextFrame.Pc;

    while (HalpNextProcessor < HalpProcessorCount) {
        if (((HalpProcessorMpidr[HalpNextProcessor] ^ HalpBootMpidr) & HAL_MPIDR_AFFINITY) == 0) {
            HalpNextProcessor += 1;
            continue;
        }

        Prcb->Number = (CCHAR)HalpStartedProcessors;
        Prcb->RestartBlock = &HalpRestartBlock[HalpStartedProcessors];
        RtlZeroMemory(Prcb->RestartBlock, sizeof(RESTART_BLOCK));

        //
        // What the processor reads with its caches off is in memory.
        //

        HalpCleanDcacheRange(&HalpStartBlock, sizeof(HalpStartBlock));
        HalpCleanIdentityTables();
        HalpCleanDcacheRange((PVOID)(ULONG_PTR)HalpProcessorStart, Length);
        //
        // The Pi 3 and 4 secondaries wait in ARC for a restart block.
        // On Pi 5 PSCI starts each core directly at HalpProcessorStart.
        //

        if (HalpRaspberryPi && !HalpBcm2712) {
            Result = HalpRaspberryPiStartProcessor(
                         (ULONG)(HalpProcessorMpidr[HalpNextProcessor] & 0xFF),
                         Entry,
                         (ULONG64)MmGetPhysicalAddress(&HalpStartBlock).QuadPart) ? 0 : (ULONG64)-1;

        } else {
            if (HalpBcm2712) {
                sprintf(Text, "Pi 5 HAL: PSCI CPU_ON %lx\n", (ULONG)HalpProcessorMpidr[HalpNextProcessor]);
                HalpSerialOutput(Text);
            }
            Result = HalpPsciCall(PSCI_CPU_ON,
                                  HalpProcessorMpidr[HalpNextProcessor] & HAL_MPIDR_AFFINITY,
                                  Entry,
                                  (ULONG64)MmGetPhysicalAddress(&HalpStartBlock).QuadPart,
                                  HalpPsciUseHvc);
        }

        HalpNextProcessor += 1;
        if (Result == 0) {
            if (HalpBcm2712) {
                HalpSerialOutput("Pi 5 HAL: CPU_ON accepted\n");
            }
            HalpStartedProcessors += 1;
            return TRUE;
        }

        sprintf(Text,
                "HAL: processor %lu was not started: the firmware said %ld\n",
                HalpNextProcessor - 1,
                (LONG)Result);

        HalDisplayString((PUCHAR)Text);
    }

    return FALSE;
}

#else


BOOLEAN
HalStartNextProcessor (
    IN PLOADER_PARAMETER_BLOCK LoaderBlock,
    IN PKPROCESSOR_STATE ProcessorState
    )

{
    UNREFERENCED_PARAMETER(LoaderBlock);
    UNREFERENCED_PARAMETER(ProcessorState);

    return FALSE;
}

#endif


BOOLEAN
HalAllProcessorsStarted (
    VOID
    )

/*++

Routine Description:

    This function executes platform specific operations when all processors
    have been started; it is called on each. Device interrupts go to the
    first processor already.

Return Value:

    TRUE.

--*/

{
    return TRUE;
}
