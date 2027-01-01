/*
 * procinfo.c: which processors of the system are one package and one core, and the caches they have, for
 * NtQuerySystemInformation(SystemLogicalProcessorInformation), which Windows XP has from Service Pack 3 (and
 * Server 2003 without the packages and the caches). The records and their order are those of SP3's kernel: for each
 * package its record, before that of its first core; for each core its record, then those of the caches it is the
 * first to hold; and at the end one for each NUMA node. (SP3 names a group by its highest processor, which gives
 * the same groups.)
 *
 * What a processor is comes from its own registers, read on each in turn: MPIDR (its place in the system), CLIDR
 * and CCSIDR (its caches). A system of this port has one package. The registers do not say which processors share
 * a cache; the last level is taken as the cluster's, the levels before it as the core's own, which is so on the
 * Cortex-A53 and A72 (level 2 shared) and the A76 (level 3 shared) of the Raspberry Pi.
 */
#include "ki.h"

#pragma alloc_text(PAGE, KeQueryLogicalProcessorInformation)

#define KI_MAXIMUM_CACHES 8

typedef struct _KI_PROCESSOR_TOPOLOGY {
    KAFFINITY Core;                             // the processors of its core
    KAFFINITY Cluster;                          // those that share its last cache
    ULONG64 Mpidr;
    ULONG Caches;
    ULONG LastLevel;
    CACHE_DESCRIPTOR Cache[KI_MAXIMUM_CACHES];
} KI_PROCESSOR_TOPOLOGY, *PKI_PROCESSOR_TOPOLOGY;

#define MPIDR_MT (1 << 24)                      // affinity level 0 is a thread, not a core

#if defined(_RISCV64_)

static
VOID
KiReadTopology (
    OUT PKI_PROCESSOR_TOPOLOGY Topology
    )

//
// RISC-V has no registers that tell this: what there is is in the PCR, where the HAL
// puts what the firmware says of the processor. Each hart is taken as a core, all as
// one cluster, and the second level as the cluster's.
//

{
    PKPCR Pcr = PCR;
    PCACHE_DESCRIPTOR Cache = &Topology->Cache[0];
    ULONG Index;

    Topology->Mpidr = Pcr->HartId & 0xFF;
    Topology->LastLevel = 2;
    for (Index = 0; Index < 3; Index += 1) {
        Cache->Level = (Index == 2) ? 2 : 1;
        Cache->Type = (Index == 0) ? CacheData : (Index == 1) ? CacheInstruction : CacheUnified;
        Cache->Size = (Index == 0) ? Pcr->FirstLevelDcacheSize :
                      (Index == 1) ? Pcr->FirstLevelIcacheSize : Pcr->SecondLevelDcacheSize;
        Cache->LineSize = (USHORT)((Index == 0) ? Pcr->FirstLevelDcacheFillSize :
                                   (Index == 1) ? Pcr->FirstLevelIcacheFillSize : Pcr->SecondLevelDcacheFillSize);
        Cache->Associativity = 0;
        if (Cache->Size != 0) {
            Cache += 1;
            Topology->Caches += 1;
        }
    }
}

#else

#if defined(_ARM64_)

#define KiReadMpidr() ((ULONG64)_ReadStatusReg(ARM64_SYSREG(3, 0, 0, 0, 5)))
#define KiReadClidr() ((ULONG)_ReadStatusReg(ARM64_CLIDR_EL1))
#define KiMmfr2CacheIndex() ((ULONG)(_ReadStatusReg(ARM64_SYSREG(3, 0, 0, 7, 2)) >> 20) & 0xF)
#define KiSelectCache(Selector) _WriteStatusReg(ARM64_SYSREG(3, 2, 0, 0, 0), (Selector)); __isb(_ARM64_BARRIER_SY)
#define KiReadCcsidr() ((ULONG64)_ReadStatusReg(ARM64_CCSIDR_EL1))

#else

#define KiReadMpidr() ((ULONG64)_MoveFromCoprocessor(15, 0, 0, 0, 5))
#define KiReadClidr() ((ULONG)_MoveFromCoprocessor(15, 1, 0, 0, 1))
#define KiMmfr2CacheIndex() 0
#define KiSelectCache(Selector) _MoveToCoprocessor((Selector), 15, 2, 0, 0, 0); __isb(_ARM_BARRIER_SY)
#define KiReadCcsidr() ((ULONG64)_MoveFromCoprocessor(15, 1, 0, 0, 0))

#endif

static
VOID
KiReadTopology (
    OUT PKI_PROCESSOR_TOPOLOGY Topology
    )

//
// Reads the registers of the processor this runs on. CSSELR and CCSIDR are used
// with interrupts off, for the thread is not the only one to select a cache.
//

{
    ULONG Clidr = KiReadClidr(), WideIndex = KiMmfr2CacheIndex();
    ULONG Level, Type, Side, Ways;
    ULONG64 Ccsidr, Sets;
    PCACHE_DESCRIPTOR Cache;
    BOOLEAN Enable;

    Topology->Mpidr = KiReadMpidr();
    for (Level = 1; Level <= 7; Level += 1) {
        Type = (Clidr >> ((Level - 1) * 3)) & 7;
        if (Type == 0) {
            break;
        }

        Topology->LastLevel = Level;

        //
        // 1 instruction only, 2 data only, 3 both apart, 4 unified: the data side
        // first, as the processors SP3 knows list theirs.
        //

        for (Side = 0; Side < 2; Side += 1) {
            if ((Side == 0 ? Type == 1 : (Type != 1 && Type != 3)) ||
                Topology->Caches == KI_MAXIMUM_CACHES) {
                continue;
            }

            Enable = KeDisableInterrupts();
            KiSelectCache(((Level - 1) << 1) | Side);
            Ccsidr = KiReadCcsidr();
            KeEnableInterrupts(Enable);
            if (WideIndex != 0) {
                Ways = (ULONG)(Ccsidr >> 3) & 0x1FFFFF;
                Sets = (Ccsidr >> 32) & 0xFFFFFF;

            } else {
                Ways = (ULONG)(Ccsidr >> 3) & 0x3FF;
                Sets = (Ccsidr >> 13) & 0x7FFF;
            }

            Cache = &Topology->Cache[Topology->Caches];
            Topology->Caches += 1;
            Cache->Level = (UCHAR)Level;
            Cache->Associativity = (Ways + 1 >= CACHE_FULLY_ASSOCIATIVE) ? CACHE_FULLY_ASSOCIATIVE : (UCHAR)(Ways + 1);
            Cache->LineSize = (USHORT)(1 << (((ULONG)Ccsidr & 7) + 4));
            Cache->Size = (ULONG)((Ways + 1) * (Sets + 1) * Cache->LineSize);
            Cache->Type = (Side == 1) ? CacheInstruction : (Type == 4) ? CacheUnified : CacheData;
        }
    }
}

#endif

NTSTATUS
KeQueryLogicalProcessorInformation (
    OUT PVOID SystemInformation,
    IN ULONG SystemInformationLength,
    OUT PULONG ReturnedLength
    )

//
// Called by NtQuerySystemInformation inside its try. The length needed is
// returned whether or not the buffer takes it; the records that fit are written.
//

{
    PSYSTEM_LOGICAL_PROCESSOR_INFORMATION Output = SystemInformation;
    PKI_PROCESSOR_TOPOLOGY Topology, This, Other;
    KAFFINITY Active = KeActiveProcessors, Mask, Done = 0;
    NTSTATUS Status = STATUS_SUCCESS;
    ULONG Length = 0, i, j, Shift;

    PAGED_CODE();

    Topology = ExAllocatePoolWithTag(PagedPool, sizeof(*Topology) * MAXIMUM_PROCESSORS, 'pTeK');
    if (Topology == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    RtlZeroMemory(Topology, sizeof(*Topology) * MAXIMUM_PROCESSORS);
    for (i = 0; i < MAXIMUM_PROCESSORS; i += 1) {
        if ((Active & AFFINITY_MASK(i)) != 0) {
            KeSetSystemAffinityThread(AFFINITY_MASK(i));
            KiReadTopology(&Topology[i]);
            KeRevertToUserAffinityThread();
        }
    }

    for (i = 0; i < MAXIMUM_PROCESSORS; i += 1) {
        This = &Topology[i];
        Shift = (This->Mpidr & MPIDR_MT) != 0 ? 8 : 0;
        for (j = 0; j < MAXIMUM_PROCESSORS; j += 1) {
            Other = &Topology[j];
            if ((Active & AFFINITY_MASK(i)) == 0 || (Active & AFFINITY_MASK(j)) == 0) {
                continue;
            }

            //
            // The affinity levels are bits 0 to 23 and 32 to 39.
            //

            #define KI_AFFINITY(Mpidr) ((Mpidr) & 0xFF00FFFFFFUI64)

            if ((KI_AFFINITY(This->Mpidr) >> Shift) == (KI_AFFINITY(Other->Mpidr) >> Shift)) {
                This->Core |= AFFINITY_MASK(j);
            }

            if ((KI_AFFINITY(This->Mpidr) >> (Shift + 8)) == (KI_AFFINITY(Other->Mpidr) >> (Shift + 8))) {
                This->Cluster |= AFFINITY_MASK(j);
            }
        }
    }

    //
    // The records, in a try of their own for the pool: the buffer is the caller's.
    //

    try {

        #define KI_RECORD(TheMask, TheRelationship)                                 \
            Length += sizeof(*Output);                                              \
            if (Length > SystemInformationLength) {                                 \
                Status = STATUS_INFO_LENGTH_MISMATCH;                               \
            } else {                                                                \
                Output->ProcessorMask = (TheMask);                                  \
                Output->Relationship = (TheRelationship);                           \
                Output->Reserved[0] = 0;                                            \
                Output->Reserved[1] = 0;

        #define KI_RECORD_END                                                       \
                Output += 1;                                                        \
            }

        for (i = 0; i < MAXIMUM_PROCESSORS; i += 1) {
            This = &Topology[i];
            Mask = AFFINITY_MASK(i);
            if ((Active & Mask) == 0) {
                continue;
            }

            if (Done == 0) {
                KI_RECORD(Active, RelationProcessorPackage)
                KI_RECORD_END
            }

            Done |= Mask;
            if ((This->Core & (Mask - 1)) == 0) {
                KI_RECORD(This->Core, RelationProcessorCore)
                    Output->ProcessorCore.Flags = (This->Core != Mask) ? LTP_PC_SMT : 0;
                KI_RECORD_END
            }

            for (j = 0; j < This->Caches; j += 1) {
                KAFFINITY Holders = (This->Cache[j].Level == This->LastLevel) ? This->Cluster : This->Core;

                if ((Holders & (Mask - 1)) == 0) {
                    KI_RECORD(Holders, RelationCache)
                        Output->Cache = This->Cache[j];
                    KI_RECORD_END
                }
            }
        }

        KI_RECORD(Active, RelationNumaNode)
            Output->NumaNode.NodeNumber = 0;
        KI_RECORD_END

    } finally {
        ExFreePool(Topology);
    }

    *ReturnedLength = Length;
    return Status;
}
