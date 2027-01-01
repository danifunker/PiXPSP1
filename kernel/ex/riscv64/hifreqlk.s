//
// hifreqlk.s: the high frequency system spin locks and the clock data of the
// RISC-V 64 kernel (ex\arm64\hifreqlk.asm, ex\amd64\hifreqlk.asm). On a
// multiprocessor each lock has a cache line of its own, so that it never shares
// one with another variable of high use; the uniprocessor build packs them. The
// tick count, the clock increments and the values for the DPC queue that the
// clock interrupt reads on every tick share a line of their own.
//
// The locks ex\alpha\splocks.c has for the other ports are here too, so that
// no lock is defined twice.
//

#include "ksriscv64.h"

        .macro  SPINLOCK Name
        .globl  \Name
#if !defined(NT_UP)
        .balign 64
#endif
\Name:
        .quad   0
        .endm

        .macro  VALUE Name, Value
        .globl  \Name
\Name:
        .word   \Value
        .endm

        .macro  VALUE64 Name, Value
        .globl  \Name
        .balign 8
\Name:
        .quad   \Value
        .endm

        .data
        .balign 64

        .quad   0
        SPINLOCK CcMasterSpinLock               // cache manager master lock
        SPINLOCK CcWorkQueueSpinLock            // cache manager work queue lock
        SPINLOCK CcVacbSpinLock                 // cache manager VACB lock
        SPINLOCK CcDeferredWriteSpinLock        // cache manager deferred write lock
        SPINLOCK CcDebugTraceLock               // cache manager debug trace lock
        SPINLOCK CcBcbSpinLock                  // cache manager BCB lock
        SPINLOCK NonPagedPoolLock               // nonpaged pool allocation lock
        SPINLOCK ExpResourceSpinLock            // resource package lock
        SPINLOCK IopCompletionLock              // I/O completion lock
        SPINLOCK IopCancelSpinLock              // I/O cancel lock
        SPINLOCK IopVpbSpinLock                 // I/O VPB lock
        SPINLOCK IopDatabaseLock                // I/O database lock
        SPINLOCK IopErrorLogLock                // I/O error log lock
        SPINLOCK IopTimerLock                   // I/O timer lock
        SPINLOCK IoStatisticsLock               // I/O statistics lock
        SPINLOCK KdpDebuggerLock                // kernel debugger lock
        SPINLOCK KiContextSwapLock              // context swap lock
        SPINLOCK KiDispatcherLock               // dispatcher database lock
        SPINLOCK KiFreezeExecutionLock          // freeze execution lock
        SPINLOCK KiFreezeLockBackup             // freeze execution backup lock
        SPINLOCK KiProfileLock                  // profile lock
//
// The hardware trigger: a bug check increments it as a 64-bit value
// (ke\bugcheck.c, InterlockedIncrement64).
//

        .balign 8
        .globl  KiHardwareTrigger
KiHardwareTrigger:
        .quad   0
        SPINLOCK KiPowerNotifyLock              // power notify lock
        SPINLOCK MmAllowWSExpansionLock         // working set expansion lock
        SPINLOCK PoolTraceLock                  // pool trace lock
        SPINLOCK MmPfnLock                      // page frame database lock
        SPINLOCK MmSystemSpaceLock              // system space lock
        SPINLOCK MmChargeCommitmentLock         // charge commitment lock
        SPINLOCK PspEventPairLock               // event pair lock
        SPINLOCK PsLoadedModuleSpinLock         // loaded module list lock
        SPINLOCK FsRtlStrucSupSpinLock          // file system run-time structures lock
        SPINLOCK NtfsStructLock                 // NTFS structures lock
        SPINLOCK AfdWorkQueueSpinLock           // AFD work queue lock

//
// The ready, idle and sleeping summaries, the TB flush time stamp and the I/O
// lookaside IRP limits.
//

#if !defined(NT_UP)
        .balign 64
#endif
        VALUE64 KiIdleSummary, 0
        VALUE64 KiReadySummary, 0
        VALUE64 PoSleepingSummary, 0
#if !defined(NT_UP)
        .balign 64
#endif
        VALUE   KiTbFlushTimeStamp, 0
#if !defined(NT_UP)
        .balign 64
#endif
        VALUE   IopLookasideIrpFloat, 0
        VALUE   IopLookasideIrpLimit, 0

//
// The clock data. KeTickCount is one 64-bit quantity: the clock ticks since
// the system started.
//

        .balign 64
        .globl  KeTickCount
KeTickCount:
        .quad   0
        VALUE   KeMaximumIncrement, 0           // longest clock interval of the HAL (100 ns)
        VALUE   KeTimeAdjustment, 0             // system time added on each tick (100 ns)
        VALUE   KiTickOffset, 0                 // time left to the next tick (100 ns)
        VALUE   KiMaximumDpcQueueDepth, 4       // DPCs queued before a medium DPC interrupts
        VALUE   KiMinimumDpcRate, 3             // DPC requests per tick that start batching
        VALUE   KiAdjustDpcThreshold, 20        // ticks between rises of the queue depth
        VALUE   KiIdealDpcRate, 20              // request rate that keeps the queue depth

//
// The PFN dereference list of memory management (an SLIST header, 16 bytes
// and 16 byte aligned), its deferred list and the system locked page count.
//

#if !defined(NT_UP)
        .balign 64
#else
        .balign 16
#endif
        .globl  MmPfnDereferenceSListHead
MmPfnDereferenceSListHead:
        .quad   0, 0
        VALUE64 MmPfnDeferredList, 0
        VALUE64 MmSystemLockPagesCount, 0
#if !defined(NT_UP)
        .balign 64
#endif
        .quad   0
