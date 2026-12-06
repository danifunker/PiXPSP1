/*++

Module Name:

    ipic.c

Abstract:

    The interprocessor requests of the ARM64 kernel: the 32-bit port's
    ke\arm\mpipi.asm (which follows mpipia.asm of x86) in C.

    A request is a bit in the request summary of the target's processor
    block, and the HAL's interprocessor interrupt. A packet is posted in the
    processor block of the sending processor: the target set, the worker
    and its parameters; each target gets the address of that block (the
    SignalDone of its own block, taken while it is NULL: a target with a
    packet pending is waited for) with the packet ready bit of its request
    summary, and clears its member in the target set when done
    (KiIpiSignalPacketDone), which the sender waits for
    (KiIpiStallOnPacketTargets of xipi.c). A packet to more than one
    processor is waited for on the packet barrier, set here and cleared by
    the last target.

    In the uniprocessor kernel requests are never sent (lockc.c has what it
    needs of this).

Environment:

    Kernel mode only.

--*/

#include "ki.h"

#if !defined(NT_UP)


static
VOID
KiIpiMergeRequest (
    IN PKPRCB Prcb,
    IN ULONG Request
    )

{

    LONG Old;

    do {
        Old = (LONG)Prcb->RequestSummary;
    } while (InterlockedCompareExchange((PLONG)&Prcb->RequestSummary,
                                        Old | (LONG)Request,
                                        Old) != Old);
}


ULONG
KiIpiProcessRequests (
    VOID
    )

/*++

Routine Description:

    This routine processes the interprocessor requests of the current
    processor and returns a summary of the requests processed: it calls the
    worker routine of a ready packet with the address of the processor block
    of the sending processor, which the worker passes to
    KiIpiSignalPacketDone, and requests APC and DPC software interrupts.

Return Value:

    The request summary.

--*/

{

    PKPRCB Prcb = KeGetCurrentPrcb();
    PKPRCB Source;
    PKIPI_WORKER Worker;
    PVOID Parameter1;
    PVOID Parameter2;
    PVOID Parameter3;
    ULONG Summary;

    Summary = (ULONG)InterlockedExchange((PLONG)&Prcb->RequestSummary, 0);

    //
    // The packet after the request.
    //

    __dmb(_ARM64_BARRIER_SY);
    if ((Summary & IPI_PACKET_READY) != 0) {
        Source = (PKPRCB)Prcb->SignalDone;
        Worker = Source->WorkerRoutine;
        Parameter1 = Source->CurrentPacket[0];
        Parameter2 = Source->CurrentPacket[1];
        Parameter3 = Source->CurrentPacket[2];

        //
        // The next packet may be posted to this processor.
        //

        __dmb(_ARM64_BARRIER_SY);
        Prcb->SignalDone = NULL;
        (Worker)((PKIPI_CONTEXT)Source, Parameter1, Parameter2, Parameter3);
    }

    if ((Summary & IPI_APC) != 0) {
        KiRequestSoftwareInterrupt(APC_LEVEL);
    }

    if ((Summary & IPI_DPC) != 0) {
        KiRequestSoftwareInterrupt(DISPATCH_LEVEL);
    }

    return Summary;
}


VOID
FASTCALL
KiIpiSend (
    IN KAFFINITY TargetProcessors,
    IN KIPI_REQUEST IpiRequest
    )

/*++

Routine Description:

    This routine requests an operation on the target processors.

Arguments:

    TargetProcessors - Supplies the set of processors.

    IpiRequest - Supplies the request.

--*/

{

    KAFFINITY Targets = TargetProcessors;
    ULONG Number;

    for (Number = 0; Targets != 0; Number += 1, Targets >>= 1) {
        if ((Targets & 1) != 0) {
            KiIpiMergeRequest(KiProcessorBlock[Number], (ULONG)IpiRequest);
        }
    }

    //
    // The requests visible before the interrupt.
    //

    __dsb(_ARM64_BARRIER_SY);
    HalRequestIpi((ULONG)TargetProcessors);
}


VOID
KiIpiSendPacket (
    IN KAFFINITY TargetProcessors,
    IN PKIPI_WORKER WorkerFunction,
    IN PVOID Parameter1,
    IN PVOID Parameter2,
    IN PVOID Parameter3
    )

/*++

Routine Description:

    This routine requests the execution of a worker function on the target
    processors.

Arguments:

    TargetProcessors - Supplies the set of processors.

    WorkerFunction - Supplies the worker.

    Parameter1 - Parameter3 - Supply its parameters.

--*/

{

    PKPRCB Prcb = KeGetCurrentPrcb();
    KAFFINITY Targets;
    PKPRCB Target;
    ULONG Number;

    Prcb->TargetSet = TargetProcessors;
    Prcb->WorkerRoutine = WorkerFunction;
    Prcb->CurrentPacket[0] = Parameter1;
    Prcb->CurrentPacket[1] = Parameter2;
    Prcb->CurrentPacket[2] = Parameter3;

    //
    // A packet to more than one processor is waited for on the packet
    // barrier.
    //

    if ((TargetProcessors & (TargetProcessors - 1)) != 0) {
        Prcb->PacketBarrier = 1;
    }

    //
    // The packet before the requests.
    //

    __dmb(_ARM64_BARRIER_SY);
    Targets = TargetProcessors;
    for (Number = 0; Targets != 0; Number += 1, Targets >>= 1) {
        if ((Targets & 1) == 0) {
            continue;
        }

        Target = KiProcessorBlock[Number];
        while (InterlockedCompareExchangePointer((PVOID *)&Target->SignalDone,
                                                 (PVOID)Prcb,
                                                 NULL) != NULL) {

            //
            // The target has a packet pending.
            //

            KeYieldProcessor();
        }

        KiIpiMergeRequest(Target, IPI_PACKET_READY);
    }

    __dsb(_ARM64_BARRIER_SY);
    HalRequestIpi((ULONG)TargetProcessors);
}


VOID
FASTCALL
KiIpiSignalPacketDone (
    IN PKIPI_CONTEXT SignalDone
    )

/*++

Routine Description:

    This routine signals that the current processor is done with a packet:
    it clears its member in the target set of the packet, in the processor
    block of the sending processor, after its own accesses to the packet and
    the data of the request.

Arguments:

    SignalDone - Supplies the address of the processor block of the sending
        processor.

--*/

{

    PKPRCB Source = (PKPRCB)SignalDone;
    KAFFINITY SetMember = KeGetCurrentPrcb()->SetMember;
    LONG64 Old;
    LONG64 New;

    //
    // The work before the signal.
    //

    __dmb(_ARM64_BARRIER_SY);
    do {
        Old = (LONG64)Source->TargetSet;
        New = Old & ~(LONG64)SetMember;
    } while (InterlockedCompareExchange64((PLONG64)&Source->TargetSet, New, Old) != Old);

    if (New == 0) {

        //
        // The last target: clear the packet barrier.
        //

        __dmb(_ARM64_BARRIER_SY);
        Source->PacketBarrier = 0;
    }
}

#endif
