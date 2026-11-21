;++
;
; Module Name:
;
;    hifreqlk.asm
;
; Abstract:
;
;    The high frequency system spin locks and the clock data (the ARM
;    EX\MIPS\HIFREQLK.S). On a multiprocessor each lock sits in its own cache
;    line so a hot lock never shares a line with another high use variable;
;    the uniprocessor build packs them. The tick count, the clock increments
;    and the DPC queue tuning values the clock interrupt reads on every tick
;    share a cache line of their own.
;
;    NT 5.1 (EX\AMD64\HIFREQLK.ASM): the locks of XP, the ready, idle and
;    sleeping summaries of the dispatcher and power manager, the TB flush
;    time stamp, the I/O lookaside IRP limits, and the PFN dereference list of
;    memory management.
;
;--

#include "kxarm.h"

        MACRO
        SPINLOCK $Name
        EXPORT  $Name
#if !defined(NT_UP)
        ALIGN   64
#endif
$Name   DCD     0
        MEND

        MACRO
        VALUE   $Name, $Value
        EXPORT  $Name
$Name   DCD     $Value
        MEND

        AREA    |.data|, DATA, READWRITE, ALIGN=6

        DCD     0
        SPINLOCK CcMasterSpinLock               ; cache manager master lock
        SPINLOCK CcWorkQueueSpinLock            ; cache manager work queue lock
        SPINLOCK CcVacbSpinLock                 ; cache manager VACB lock
        SPINLOCK CcDeferredWriteSpinLock        ; cache manager deferred write lock
        SPINLOCK CcDebugTraceLock               ; cache manager debug trace lock
        SPINLOCK CcBcbSpinLock                  ; cache manager BCB lock
        SPINLOCK NonPagedPoolLock               ; nonpaged pool allocation lock
        SPINLOCK ExpResourceSpinLock            ; resource package lock
        SPINLOCK IopCompletionLock              ; I/O completion lock
        SPINLOCK IopCancelSpinLock              ; I/O cancel lock
        SPINLOCK IopVpbSpinLock                 ; I/O VPB lock
        SPINLOCK IopDatabaseLock                ; I/O database lock
        SPINLOCK IopErrorLogLock                ; I/O error log lock
        SPINLOCK IopTimerLock                   ; I/O timer lock
        SPINLOCK IoStatisticsLock               ; I/O statistics lock
        SPINLOCK KdpDebuggerLock                ; kernel debugger lock
        SPINLOCK KiContextSwapLock              ; context swap lock
        SPINLOCK KiDispatcherLock               ; dispatcher database lock
        SPINLOCK KiFreezeExecutionLock          ; freeze execution lock
        SPINLOCK KiFreezeLockBackup             ; freeze execution backup lock
        SPINLOCK KiProfileLock                  ; profile lock
;
; The hardware trigger: a bug check increments it as a 64-bit value on every
; machine but x86 (ke\bugcheck.c, InterlockedIncrement64), which the
; multiprocessor kernel does with an exclusive load of a doubleword: two
; words, on a doubleword boundary (on a word boundary the load traps, in the
; bug check itself).
;

        ALIGN   8
        EXPORT  KiHardwareTrigger
KiHardwareTrigger DCD 0, 0
        SPINLOCK MmPfnLock                      ; page frame database lock
        SPINLOCK MmSystemSpaceLock              ; system space lock
        SPINLOCK MmChargeCommitmentLock         ; charge commitment lock
        SPINLOCK PspEventPairLock               ; event pair lock
        SPINLOCK PsLoadedModuleSpinLock         ; loaded module list lock
        SPINLOCK FsRtlStrucSupSpinLock          ; file system run-time structures lock
        SPINLOCK NtfsStructLock                 ; NTFS structures lock
        SPINLOCK AfdWorkQueueSpinLock           ; AFD work queue lock

;
; The ready, idle and sleeping summaries, the TB flush time stamp and the I/O
; lookaside IRP limits.
;

#if !defined(NT_UP)
        ALIGN   64
#endif
        VALUE   KiIdleSummary, 0
        VALUE   KiReadySummary, 0
        VALUE   PoSleepingSummary, 0
#if !defined(NT_UP)
        ALIGN   64
#endif
        VALUE   KiTbFlushTimeStamp, 0
#if !defined(NT_UP)
        ALIGN   64
#endif
        VALUE   IopLookasideIrpFloat, 0
        VALUE   IopLookasideIrpLimit, 0

;
; The clock data. KeTickCount is a KSYSTEM_TIME (low part, high part 1, high
; part 2): the clock ticks since the system started.
;

        ALIGN   64
        EXPORT  KeTickCount
KeTickCount DCD 0, 0, 0
        VALUE   KeMaximumIncrement, 0           ; longest clock interval of the HAL (100 ns)
        VALUE   KeTimeAdjustment, 0             ; system time added on each tick (100 ns)
        VALUE   KiTickOffset, 0                 ; time left to the next tick (100 ns)
        VALUE   KiMaximumDpcQueueDepth, 4       ; DPCs queued before a medium DPC interrupts
        VALUE   KiMinimumDpcRate, 3             ; DPC requests per tick that start batching
        VALUE   KiAdjustDpcThreshold, 20        ; ticks between rises of the queue depth
        VALUE   KiIdealDpcRate, 20              ; request rate that keeps the queue depth

;
; The PFN dereference list of memory management (an SLIST header, 8 byte
; aligned), its deferred list and the system locked page count.
;

#if !defined(NT_UP)
        ALIGN   64
#else
        ALIGN   8
#endif
        EXPORT  MmPfnDereferenceSListHead
MmPfnDereferenceSListHead DCD 0, 0
        VALUE   MmPfnDeferredList, 0
        VALUE   MmSystemLockPagesCount, 0
#if !defined(NT_UP)
        ALIGN   64
#endif
        DCD     0

        END
