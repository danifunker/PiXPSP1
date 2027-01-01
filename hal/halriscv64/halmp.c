/*++

Module Name:

    halmp.c

Abstract:

    The other processors of the RISC-V HAL: each is started by the firmware
    (the hart state management of the SBI), which enters it at a physical
    address in supervisor mode without address translation.

    The entry is HalpProcessorStart (halasm.s). It gets the physical address
    of a block with what the processor needs: the address space of the system
    process, where to go on in it, and the kernel's entry and argument.

Environment:

    Kernel mode, phase 1 of system initialization.

--*/

#include "halp.h"
#include "stdio.h"

static HALP_PROCESSOR_START HalpStartBlock;
static RESTART_BLOCK HalpRestartBlock[MAXIMUM_PROCESSORS];
static ULONG HalpNextHart;
static ULONG HalpStartedProcessors = 1;


BOOLEAN
HalStartNextProcessor (
    IN PLOADER_PARAMETER_BLOCK LoaderBlock,
    IN PKPROCESSOR_STATE ProcessorState
    )

/*++

Routine Description:

    This function is called to start the next processor: the next of those the
    firmware's tables name that is not the one that runs. The processor
    enters the kernel at the program counter of the processor state with the
    loader block as its argument; it finds its stack in the loader block.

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
    ULONG Number = HalpStartedProcessors;
    ULONG64 HartId;
    LONG64 Status;
    CHAR Text[96];

    if (Number >= MAXIMUM_PROCESSORS) {
        return FALSE;
    }

    //
    // The address space is that of the process this runs in, the system
    // process, which the idle process a processor starts in shares.
    //

    HalpStartBlock.Satp = __riscv_read_csr(satp);
    HalpStartBlock.Continue = (ULONG64)(ULONG_PTR)HalpProcessorStartMapped;
    HalpStartBlock.LoaderBlock = ProcessorState->ContextFrame.A0;
    HalpStartBlock.Entry = ProcessorState->ContextFrame.Pc;

    while (HalpNextHart < HalpProcessorCount) {
        if (HalpNextHart == HalpProcessorHart[0]) {
            HalpNextHart += 1;
            continue;
        }

        HartId = HalpHarts[HalpNextHart].HartId;
        HalpProcessorHart[Number] = (UCHAR)HalpNextHart;
        LoaderBlock->u.RiscV64.HartId = HartId;
        Prcb->Number = (CCHAR)Number;
        Prcb->RestartBlock = &HalpRestartBlock[Number];
        RtlZeroMemory(Prcb->RestartBlock, sizeof(RESTART_BLOCK));
        KeMemoryBarrier();

        Status = HalpSbiCall(SBI_HSM,
                             SBI_HSM_HART_START,
                             HartId,
                             (ULONG64)MmGetPhysicalAddress((PVOID)(ULONG_PTR)HalpProcessorStart).QuadPart,
                             (ULONG64)MmGetPhysicalAddress(&HalpStartBlock).QuadPart);

        HalpNextHart += 1;
        if (Status == 0) {
            HalpStartedProcessors += 1;
            return TRUE;
        }

        sprintf(Text,
                "HAL: processor %I64u was not started: the firmware said %ld\n",
                HartId,
                (LONG)Status);

        HalDisplayString((PUCHAR)Text);
    }

    return FALSE;
}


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
