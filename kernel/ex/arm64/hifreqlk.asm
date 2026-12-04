;++
;
; Module Name:
;
;    hifreqlk.asm
;
; Abstract:
;
;    The high frequency system spin locks and the clock data of the ARM64
;    kernel (the 32-bit port's ex\arm\hifreqlk.asm, with the widths of
;    EX\AMD64\HIFREQLK.ASM: a spin lock, an affinity, a pointer and a count
;    of pages are 64 bits). On a multiprocessor each lock sits in its own cache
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

#include "kxarm64.h"

        MACRO
        SPINLOCK $Name
        EXPORT  $Name
#if !defined(NT_UP)
        ALIGN   64
#endif
$Name   DCQ     0
        MEND

        MACRO
        VALUE   $Name, $Value
        EXPORT  $Name
$Name   DCD     $Value
        MEND

        MACRO
        VALUE64 $Name, $Value
        EXPORT  $Name
        ALIGN   8
$Name   DCQ     $Value
        MEND

        AREA    |.data|, DATA, READWRITE, ALIGN=6

        DCQ     0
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
; The hardware trigger: a bug check increments it as a 64-bit value
; (ke\bugcheck.c, InterlockedIncrement64).
;

        ALIGN   8
        EXPORT  KiHardwareTrigger
KiHardwareTrigger DCQ 0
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
        VALUE64 KiIdleSummary, 0
        VALUE64 KiReadySummary, 0
        VALUE64 PoSleepingSummary, 0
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
; The clock data. KeTickCount is one 64-bit quantity: the clock ticks since
; the system started.
;

        ALIGN   64
        EXPORT  KeTickCount
KeTickCount DCQ 0
        VALUE   KeMaximumIncrement, 0           ; longest clock interval of the HAL (100 ns)
        VALUE   KeTimeAdjustment, 0             ; system time added on each tick (100 ns)
        VALUE   KiTickOffset, 0                 ; time left to the next tick (100 ns)
        VALUE   KiMaximumDpcQueueDepth, 4       ; DPCs queued before a medium DPC interrupts
        VALUE   KiMinimumDpcRate, 3             ; DPC requests per tick that start batching
        VALUE   KiAdjustDpcThreshold, 20        ; ticks between rises of the queue depth
        VALUE   KiIdealDpcRate, 20              ; request rate that keeps the queue depth

;
; The PFN dereference list of memory management (an SLIST header, 16 bytes
; and 16 byte aligned), its deferred list and the system locked page count.
;

#if !defined(NT_UP)
        ALIGN   64
#else
        ALIGN   16
#endif
        EXPORT  MmPfnDereferenceSListHead
MmPfnDereferenceSListHead DCQ 0, 0
        VALUE64 MmPfnDeferredList, 0
        VALUE64 MmSystemLockPagesCount, 0
#if !defined(NT_UP)
        ALIGN   64
#endif
        DCQ     0

        END
