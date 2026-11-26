# Review of the ARM kernel machine layer and the HAL for faults that show only on real multi-core hardware

2026-11-25. Read-only review: nothing was built, run or changed. Sources read in the repository
(`kernel/`, `hal/halarm`), compared with XP SP1 (`base/ntos/ke`, `ke/i386`, `ke/amd64`, `ke/ia64`).
Two built images outside the work tree were disassembled to check one question (NEON in interrupt
paths): `pixp-build/pi3a-test/ntoskrnl.exe` + `hal.dll` (2026-11-22) and the drivers in
`pixp-build/image-backup-20261125`.

Confidence words used below:
- **confirmed by reading**: the code does what is described; no assumption about timing is needed to
  call it a defect.
- **plausible**: the defect is real by the rules of the architecture, but whether a Cortex-A53 shows it,
  or how often, is not known.
- **speculative**: a risk, no defect shown.

Nothing here is proven to be the cause of the Pi 3A+ failures. No finding was reproduced.

## Summary

| # | Finding | Class | Could explain |
|---|---------|-------|---------------|
| A1 | A packet sent to more than one processor is never waited for | definite | corruption (0xD1 indirectly), hangs |
| A2 | The interprocessor interrupt is acknowledged with no barrier: a request can be lost | definite by the rules, plausible in effect | dead hang |
| A3 | A preempted thread is marked "blocked from idle swap" and readied with no barrier between the two stores | definite by the rules, plausible in effect | both stops 0xD1 |
| A4 | The dispatch interrupt does not clear `DpcInterruptRequested` when the DPC list is empty | definite | stalls of up to a quantum, not a dead hang |
| A5 | The user callback code reads the current thread through the PCR with interrupts enabled (second pass) | definite | both stops 0xD1, any corruption |
| B1 | Process ids are handed out again before the other processors have left the old ones | probable (made much worse by A1) | corruption of any kind |
| B2 | Interrupt and TB-miss paths do not save the volatile VFP/NEON registers | probable, latent today | zeros written by an interrupted copy; 0xD1 |
| B3 | Instruction cache purge of a page read depends on the packets of A1/A2 | probable | wrong instructions executed, any stop |
| B4 | The system timer interrupt is acknowledged with a posted write and not checked on entry | plausible | double clock ticks |
| B5 | XP's generic code is compiled with ISO `volatile`; IA64 gave it ordering | plausible, not enumerated | unknown |
| B6 | No cache invalidation after a DMA read | latent (SD runs by PIO on hardware) | file corruption with `SDDMA` |
| B7 | `HalSetTimeIncrement` races with the clock interrupt | plausible, minor | time drift |
| B8 | Kernel stack limits of the exception dispatcher ignore large stacks (second pass; not hardware specific) | probable | stop 0x1E in win32k paths |
| B9 | Driver items: link state of bcmwlan, the shared VideoCore mailbox (second pass) | plausible, minor | wrong link state, a stalled driver start |

Today's three fixes: all three are correct as far as they go; **none of them is likely to be the cause of
what was seen** (details in the last section but one).

Suggested order of work: A5, A1, A2, A3 (a few lines of assembly each), then B1, B2, then the rest.

The review was done in two passes. The second (kernel files left over, `kernel/rtl/arm`, the rest of the
HAL, the driver sources) added A5, B8, B9 and the section "Second pass" below.

---

## (a) Definite bugs

### A1. `KiIpiStallOnPacketTargets` returns at once when a packet has more than one target

- **Where**: `kernel/ke/arm/mpipi.asm:183` (`KiIpiSendPacket`), `:239` (`KiIpiSignalPacketDone`);
  the waiting side is XP's own `base/ntos/ke/xipi.c:182`, which the ARM kernel compiles unchanged (it is
  in `ke/sources.inc`; the port has no version of its own).
- **What the code does**: the ARM send and signal routines are the NT 4.0 MIPS protocol: the sender
  stores the target set in `Prcb->TargetSet`, each target clears its bit. XP's `KiIpiStallOnPacketTargets`
  waits on `Prcb->TargetSet` only when the set has **one** bit; with more it waits on
  `Prcb->PacketBarrier`. Nothing in the port ever sets `PacketBarrier` (the only mention in `kernel/` and
  `hal/` is the field in `kernel/inc/arm.h:898`), so it is always zero.
- **What XP does**: `ke/i386/mpipia.asm:343` sets `PacketBarrier` in `KiIpiSendPacket` when the set has
  more than one bit, and `:415-418` clears it in `KiIpiSignalPacketDone` when the last target clears its bit.
- **Effect**: on a four-processor Pi every packet to "all other processors" has three targets, so the
  sender never waits. Callers: `KiSynchronizeProcessIds` (`tbarm.c:1421`), `KeFlushIoBuffers`,
  `KeSweepIcache`, `KeSweepDcache`, `KeChangeColorPage` (`flush.c`), `KiCalibratePerformanceCounter`
  (`allproc.c:370`).
  1. The sender reuses its one packet (`CurrentPacket`, `WorkerRoutine`, `TargetSet` in its PRCB) for the
     next request while a slow target has not read the first. `KiIpiSendPacket` writes the new packet
     *before* it waits for the target's pending bit, and the target reads the packet *after* it takes
     its summary (`mpipi.asm:98-110`). The target then runs the second worker for the first request, and
     the first worker never runs on it. If the first was the process id synchronisation, that processor
     keeps its old address space id (see B1).
  2. `KiSynchronizeProcessIds` returns and the process id wrap lock is released while the other processors
     still run on ids of the old sequence (B1).
  3. `KiCalibratePerformanceCounter`: `Count` is a local of the sender; targets spin on `*Number != 0`
     at IPI_LEVEL after the sender has returned and its stack slot is reused. A target that reads it late
     can spin for ever: a dead processor.
  4. Cache sweeps return before the other processors have swept (B3).
- **Why QEMU hides it**: targets take the interrupt within microseconds and nothing delays them; on
  hardware a target can sit with interrupts off or at a raised IRQL far longer.
- **Symptoms it could explain**: memory corruption of any kind through B1 (so, indirectly, the stops
  0xD1), a processor lost at IPI_LEVEL and with it a hang.
- **Confidence**: confirmed by reading.
- **Smallest fix**: in `mpipi.asm`, as x86 does: in `KiIpiSendPacket`, if the target set has more than
  one bit, store 1 to `PbPacketBarrier` before the `dmb`; in `KiIpiSignalPacketDone`, when the `strex`
  succeeds and the new set is zero, store 0 to `PbPacketBarrier` (after a `dmb`).

### A2. The interprocessor interrupt is acknowledged without a barrier

- **Where**: `hal/halarm/sysint.c:920` (`HalpIpiInterrupt`), then `KiIpiProcessRequests`
  (`mpipi.asm:93`).
- **What the code does**: the target writes the mailbox clear register (device memory, a posted write),
  then loads and clears its request summary in normal memory. The sender stores the summary, `dsb`, then
  writes the mailbox set register. There is no barrier on the target between the device write and the
  load.
- **Effect**: accesses to device memory are not ordered against accesses to normal memory. The target's
  load of the summary can be satisfied before its clear reaches the mailbox. A sender that stores a
  request and sets the mailbox in that gap has its set wiped by the late clear, and the request was not
  seen: it stays in the summary until *another* interrupt arrives for that processor. For a packet with
  one target the sender spins for ever; if it holds a lock the others need, nothing sends another and
  the machine is dead.
- **What the reference does**: the Duo HAL acknowledges and then reads on a strongly ordered processor;
  x86 has an APIC with end-of-interrupt. Linux on the same block reads the mailbox and clears it with
  ordered I/O accessors.
- **Why QEMU hides it**: device writes take effect at once.
- **Symptoms**: the dead hangs in GUI setup.
- **Confidence**: the ordering rule is confirmed; that a BCM2837 shows the gap is plausible.
- **Smallest fix**: `__dsb(_ARM_BARRIER_SY)` after the mailbox clear in `HalpIpiInterrupt` (a read back of
  the mailbox register is stronger still). The same care is due wherever a device write is followed by a
  decision made from normal memory (B4).

### A3. `IdleSwapBlock` and the thread's hand-over to an idle processor are two plain stores

- **Where**: `kernel/ke/arm/ctxsw.asm:198` (`KxUnlockDispatcherDatabase`) and `:374`
  (`KiDispatchInterrupt`): `strb r0, [r5, #ThIdleSwapBlock]`, then `bl KiReadyThread`.
- **What the code does**: the thread being switched from is marked blocked, then readied. If an idle
  processor exists, `KiReadyThread` (`ke/thredsup.c:578`) stores the thread in that processor's
  `NextThread`. The idle loop (`armstart.asm:231-243`) reads `NextThread` with no lock, takes the context
  swap lock and tests `IdleSwapBlock`. At that moment the first processor does **not** yet hold the
  context swap lock (it takes it in `SwapContext`, `ctxsw.asm:435`, after `KiReadyThread` returns), and
  no barrier lies between its two stores.
- **Why it matters**: on x86 stores become visible in program order, so a processor that sees
  `NextThread` also sees `IdleSwapBlock == 1`. ARM gives no such order. If the idle processor sees the
  thread but not the block, it takes the context swap lock first, loads the thread's **old** saved
  `KernelStack` and runs the thread while the first processor is still executing on that stack. Result:
  one thread on two processors, a stack overwritten from both, a thread that is running and in a ready
  or wait list at once: exactly "a list of the dispatcher holding a null link".
- **What XP does**: the same two stores on x86 and AMD64 (safe by total store order) and on IA64
  (`ke/ia64/ctxswap.s:330`), whose processors in practice release stores in order.
- **Symptoms**: both stops 0xD1 (`KiWaitTest` null wait block, `KiFindReadyThread+0xEC` null link).
- **Confidence**: the dependence on store order is confirmed by reading. Whether a Cortex-A53 lets the
  later store pass the earlier one here is plausible, not known; the window is narrow, the event (a
  preempted thread handed to an idle processor) is very frequent.
- **Smallest fix**: `dmb` after each of the two `strb ... ThIdleSwapBlock` (lines 198 and 374), before
  `KiReadyThread`.

### A4. `DpcInterruptRequested` is not cleared when the DPC list is empty

- **Where**: `kernel/ke/arm/ctxsw.asm:312-324` (`KiDispatchInterrupt`); the flag is cleared only at the
  end of `KiRetireDpcList` (`:691`), which is called only when the list is not empty. The idle loop has
  the same shape (`armstart.asm:214-221`).
- **What XP does**: AMD64 clears it unconditionally on entry to the dispatch interrupt
  (`ke/amd64/ctxswap.asm`, `and dword ptr PbDpcInterruptRequested[rbx], 0`).
- **Effect**: a DPC queued (flag set, interrupt requested) and removed again by `KeRemoveQueueDpc` before
  the interrupt runs leaves the flag set with an empty list. From then on `KeInsertQueueDpc`
  (`ke/dpcobj.c:193`) requests no interrupt on that processor, and `KeUpdateRunTime`
  (`kernel/ke/arm/clock.c`, the test of `DpcInterruptRequested | DpcRoutineActive`) does not either. DPCs
  wait until that processor goes idle or a quantum ends. All device interrupts are on processor 0.
- **Symptoms**: stalls of I/O of up to a quantum; not a dead hang by itself.
- **Confidence**: confirmed by reading; how often a DPC is removed in that window is not known.
- **Smallest fix**: clear `PbDpcInterruptRequested` at label 10 of `KiDispatchInterrupt`, with the
  dispatch request bit, whether or not the list is empty.

### A5. `callout.asm` reads the current thread through the PCR with interrupts enabled

- **Where**: `kernel/ke/arm/callout.asm:95-96` (`KiCallUserMode`), `:219-220` (`KeSwitchKernelStack`),
  `:286-287` (`NtCallbackReturn`): `CP_READ rX, 15, 0, 13, 0, 4` (the PCR) followed by
  `ldr rY, [rX, #PcCurrentThread]`, at PASSIVE_LEVEL with interrupts enabled.
- **What the code does**: two instructions. If the thread is preempted between them and resumes on
  another processor, the first register still holds the PCR of the processor it left, whose current
  thread is by then **another thread**. `irql.asm` states this rule in its header and follows it; these
  three places do not. Every other use of `PcCurrentThread` in the kernel is made with interrupts
  disabled (`trap.asm`, `ctxsw.asm`), and `miscs.asm` reads the thread from the user read-only thread id
  register, which is the thread's own.
- **Effect** in `KiCallUserMode` (every win32k callback to user mode): the wrong thread's trap frame is
  copied, and the wrong thread gets `ThCallbackStack` and `ThInitialStack` set to **this** thread's
  kernel stack. That thread's next entry from user mode builds its frames on a stack in use by another
  thread: two threads on one kernel stack, with the dispatcher's lists as the first casualty. In
  `NtCallbackReturn` the wrong thread's callback frame is unwound. In `KeSwitchKernelStack` (once per
  GUI thread) the wrong thread's stack fields are changed.
- **Why QEMU hides it**: QEMU takes interrupts only between translation blocks, and the two
  instructions are in one block. On hardware the window is one instruction wide.
- **How often**: a rough order of magnitude only: about 10^3 interrupts a second, a window of a
  nanosecond or two, perhaps one interrupt in twenty leading to a preemption that moves the thread, and
  about 10^4 callbacks a second while the GUI works give one hit in tens of minutes. That is the range
  in which the Pi fails; it is an estimate, not a measurement.
- **What XP does**: x86 reads the thread with one instruction through `fs`; AMD64 through `gs`.
- **Symptoms**: both stops 0xD1, and any other corruption of a thread's kernel stack.
- **Confidence**: confirmed by reading. Whether it has been hit is not known.
- **Smallest fix**: in the three places read the thread with `CP_READ rY, 15, 0, 13, 0, 3` (as
  `miscs.asm:67` does) instead of going through the PCR. The later reads of the PCR in the same routines
  are already made after `cpsid i`.

---

## (b) Probable bugs

### B1. A process id can be given to a second process while another processor still runs the first on it

- **Where**: `kernel/ke/arm/tbarm.c:1187` (`KiAssignProcessId`), `:1264-1299` (`KiSwapAddressSpace`),
  `:1421` (`KiSynchronizeProcessIds`); `ctxsw.asm:499` and `:526`.
- **What the code does**: at a rollover the ids restart at 0, every table is purged, and the other
  processors are told to move the process they run to a new id. Only the processor that rolls over takes
  the wrap lock (`tbarm.c:1279`: taken only when `KiMasterPid + 1 >= KeNumberProcessIds`). After the
  rollover any processor's context switch assigns ids 1, 2, 3 ... under the TB lock alone.
  `SwapContext` releases the context swap lock (`:499`) before it synchronises (`:526`).
- **Effect**: until processor C has run `KiSynchronizeProcessIdsTarget` it keeps running process Q on
  old id X and refills table X from Q's page directory. If X is assigned to process R meanwhile, R and Q
  share a first-level table and an ASID. That covers user space, hyperspace and the page table window, so
  memory management on one processor edits the page tables of the wrong process. With A1 the sender does
  not wait at all, and with A1's packet overwrite the synchronisation can be skipped on a processor
  altogether, so the window is not microseconds but unbounded.
- **Why QEMU hides part of it**: QEMU flushes its whole TLB on every write of the context id register
  (no LPAE), so stale entries tagged with an ASID never survive there; on hardware they do.
- **Symptoms**: any corruption, including the stops 0xD1 and stops in memory management.
- **Confidence**: the window is confirmed by reading; that it has been hit is plausible. With 64 ids and
  the hundreds of processes GUI setup creates, rollovers are frequent.
- **Smallest fix**: fix A1 first. Then take the wrap lock for *every* assignment of a new id, not only
  for the one that rolls over (`tbarm.c:1278-1279`: drop the second half of the condition), with the
  same enable/yield/disable loop. An assignment then waits until the rollover's synchronisation is done.

### B2. Interrupts and TB misses do not save the volatile VFP/NEON registers

- **Where**: `kernel/ke/arm/trap.asm` `KiDataAbortEntry`/`KiPrefetchAbortEntry` (push `r0-r3, r12, lr`
  only, then `KiFillTb`), `KiInterruptException` (saves `d8-d15` only); `intsup.asm` saves `d0-d7`,
  `d16-d31` only for an interrupt object with `FloatingSave`. `kernel/inc/arm.h:576-580` states the
  design: saved "only by the exception and system service paths".
- **Why it matters**: the design assumes C code at interrupt level never uses those registers, as on
  MIPS. Microsoft C for ARM vectorises loops with NEON on its own. In the 2026-11-22 kernel
  `KiArmStartTranslation` in `tbarm.c` is vectorised (`vmov.i64 q8`, `vst1.32 {d16-d17}`), as are
  `HvpHeaderCheckSum`, `MmAllocatePagesForMdl`, `IopIrpStackProfilerTimer` and others, and win32k.sys has
  about 200 such instructions. If any loop on the TB-miss path (`KiFillTb`, `KiAllocateL2Table`,
  `KiSessionL2Table`, `KiDropSessionSlot`, `KiPurgeTable`) or in an interrupt routine is vectorised, the
  interrupted code resumes with `q8` and up changed. An interrupted `vld1`/`vst1` pair then stores
  zeros or foreign data: null list links.
- **What I checked**: in the images named at the top, the HAL, bcmemmc, bcmwlan, bcmusb and the 11-22
  `KiFillTb` path contain no NEON. I could **not** check the current kernel (it is in the work tree),
  and `tbarm.c` changed on 11-24/25 with new loops on the miss path. Two hardware failures followed
  changes to that file.
- **Why QEMU hides part of it**: QEMU takes interrupts only at translation block boundaries, never
  between two instructions of a straight-line copy. (A TB miss is taken exactly in QEMU too, so a
  vectorised miss path would show there as well.)
- **Confidence**: the gap is confirmed by reading; that the current build has NEON on such a path is
  unknown.
- **Smallest fix**: (1) disassemble the current `ntkrnlmp.exe`, `hal.dll` and the Pi drivers and look
  for `vld1`/`vst1`/`vmov.i`/`vdup` in `KiFillTb` and its callees and in every interrupt routine;
  (2) make it safe by construction: push `d0-d7`, `d16-d31` and FPSCR around the call of `KiFillTb` in
  both abort entries, and save them in the trap frame (it has the space, `TrVolatileD`) in
  `KiInterruptException` before the HAL dispatcher is called.

### B3. The instruction cache purge of a page read depends on packets

- **Where**: `hal/halarm/j4cache.asm:137` and `:203` (`ICIALLU`, which acts on the executing processor
  only), reached from `HalFlushIoBuffers` for `MDL_IO_PAGE_READ`; the other processors are reached by
  `KeFlushIoBuffers`'s packet (`kernel/ke/arm/flush.c:622-647`). Same for `KeSweepIcache`
  (`NtFlushInstructionCache` with no range, used after the loader relocates an image; driver load).
- **Effect**: with A1 the caller does not wait for the other processors, and with A2 a processor may
  not purge at all. A page frame that held code before and is read again (or relocated) can then be
  executed from stale instruction cache lines on another processor. QEMU has no caches.
- **Symptoms**: wrong instructions in user or pageable kernel code: any stop, any application fault.
- **Confidence**: plausible.
- **Smallest fix**: use the broadcast forms `ICIALLUIS` (`c7, c1, 0`) and `BPIALLIS` (`c7, c1, 6`) in
  `HalPurgeIcachePage` and `HalSweepIcache`; then no packet is needed for the instruction cache at all.
  Fix A1 and A2 regardless.

### B4. The system timer interrupt is acknowledged by a posted write and not checked

- **Where**: `hal/halarm/clock.c:200` (`HalpClockInterrupt`); also the profile interrupt.
- **Effect**: the write to `ST_CS` may not have taken effect when the interrupt returns; the source is
  still pending, the handler is entered again and counts a second tick (`KeUpdateSystemTime` twice).
  Linux's driver for this timer tests the match bit on entry for this reason.
- **Confidence**: plausible. **Fix**: on entry return unless `ST_CS` has the channel's match bit;
  read `ST_CS` back after clearing it.

### B5. XP's portable code relies on `volatile` meaning more than ISO gives it

- **Where**: the build (`build/make-xplib.sh:143`, `CLOPTS`) has no `/volatile:ms`; the ARM compiler's
  default is `/volatile:iso`.
- **Why it matters**: XP's only weakly ordered target was IA64, where the compiler gave every volatile
  load acquire and every volatile store release semantics. Code that was correct there for that reason
  has no ordering on ARM. I did not enumerate the places; the port's own code uses explicit barriers and
  the interlocked intrinsics are full barriers, which covers most of it.
- **Confidence**: plausible, not enumerated. **Fix to consider**: build `base/ntos` with `/volatile:ms`
  (check that this compiler accepts it for ARM), which turns each volatile access into an ordered one.

### B6. No invalidation after a DMA read (latent)

- **Where**: `hal/halarm/jxhwsup.c:324` (`IoFlushAdapterBuffers` does nothing).
- **Effect**: a Cortex-A53 fetches lines speculatively through the cached direct map during the
  transfer; they must be invalidated after it. On hardware the SD card runs by programmed I/O and USB
  uses an uncached common buffer, so this is not live. It becomes live with the load option `SDDMA`.
- **Fix**: for a read, invalidate the buffer's lines in `IoFlushAdapterBuffers`.

### B7. `HalSetTimeIncrement` and the clock interrupt

- **Where**: `hal/halarm/clock.c:372`. XP calls it on any processor (timer resolution requests). The
  clock interrupt on processor 0 reads `HalpNewTimeIncrement` then `HalpNextIntervalCount` with no
  barrier and then zeroes the first: a new value written in between is lost while the caller is told it
  took effect. Minor: time drift.

### B8. The exception dispatcher's kernel stack limits ignore large stacks (not hardware specific)

- **Where**: `kernel/rtl/arm/xcptmisc.asm:179-186` (`RtlpGetStackLimits`): high limit =
  `PCR->InitialStack`, low limit = high limit - `KERNEL_STACK_SIZE`.
- **Effect**: a GUI thread has a large kernel stack. An exception raised more than `KERNEL_STACK_SIZE`
  below the initial stack (a probe of a user buffer failing deep in win32k is an ordinary event) finds
  its frames "outside the stack": `RtlDispatchException` (`exdsptch.c:187`, `:221`) sets
  `EXCEPTION_STACK_INVALID` and returns FALSE, and the kernel stops with 0x1E instead of running the
  handler. The same limits are used by `RtlUnwind` (`exdsptch.c:882`) and the caller walks in `getcalr.c`.
- **What the references do**: MIPS NT 4.0 and x86 XP take the low limit from the thread or the PCR
  (`StackLimit`). The PCR's `StackLimit` is kept current here (`ctxsw.asm:466`, `callout.asm`,
  `trap.asm` on the interrupt stack).
- **Confidence**: probable; I did not check the value of `KERNEL_STACK_SIZE` against the large stack
  commit. QEMU would show it as well, so it is not a cause of the Pi-only failures.
- **Fix**: return `PcStackLimit` as the low limit (read with the same interrupts-off sequence).

### B9. Driver items

- **bcmwlan, link state** (`drivers/bcmwlan/bcmwlan.c`, `WlanSetLink` `:808-809` and `WlanTimer` `:910-912`):
  the thread stores `LinkState` and then `LinkChanged` with no lock; the timer tests and clears
  `LinkChanged` and then reads `LinkState`. Without ordering the timer can take the flag with the old
  state and the change is not indicated until the next one. Fix: set and take both under `Adapter->Lock`.
- **The VideoCore mailbox** (`drivers/bcmusb/bcmusb.c:258-305`, `drivers/bcmemmc/bcmemmc.c:439-516`, and
  whoever else calls the property channel): each driver writes its request and takes the next response
  of channel 8 with no lock common to the drivers. Two calls at once can take each other's response;
  the loser spins for its timeout. Mostly at start, where drivers initialise one after another.

### Smaller items

- `kernel/ke/arm/initkr.c:462`: a secondary processor sets its bit in `KiIdleSummary` with a plain
  read-modify-write and without the dispatcher lock while processor 0 may clear bits under it. Boot only;
  a lost bit leaves the processor out of the idle set until it has run a thread.
- `hal/halarm/clock.c:494` (`HalCalibratePerformanceCounter`): the 64-bit bias is written in two halves
  while other processors may read it; see also A1 for the stack variable.
- `kernel/ex/arm/intrlock.c:54` (`ExInterlockedAddUlong`): adds under the caller's spin lock; x86 uses a
  locked add and ignores the lock. Safe only if nobody updates the same word with `Interlocked...`. The
  only callers in `base/ntos` are the executive's own increment/decrement fallbacks. Simplest: implement
  it with `InterlockedExchangeAdd`.
- `kernel/ke/arm/interlock.asm:179` (`InterlockedCompareExchange`): leaves the exclusive monitor set when
  the compare fails (no `clrex`). Harmless as written.
- `hal/halarm/jxenvirv.c`: `strlen`/`strcpy` on the caller's buffers under a spin lock; a page fault
  there is a stop 0xA. Only if a caller passes pageable memory; more likely on a 512 MB machine.

---

## (c) Looks suspicious, is fine (do not re-check)

- **Queued spin locks** (`kernel/ke/arm/queuelock.c`): acquire, try and release are AMD64's with barriers
  in the right places (wait bit set before the entry is linked, barrier after the grant is seen, barrier
  before the release). Mutual exclusion holds. The interlocked intrinsics carry their own barriers.
- **Plain spin locks** (`kernel/inc/kxspin.h`, `spinlock.asm`): `ldrex`/`strex` with `dmb` after the
  acquire and before the release; release does `dsb` + `sev`.
- **SLISTs** (`kernel/rtl/arm/slist.asm`): barrier before the push is published and after the pop;
  sequence number against ABA; the fault-and-resume of the pop is wired (`trapc.c`).
- **`interlock.asm`**: full barrier each side.
- **Fast mutex** (`kernel/ex/arm/fmutex.c`): interlocked count; fine.
- **Idle wait in WFE** (`hal/halarm/initsys.c:334`): interrupts are enabled before `wfe`, an event set
  between the idle loop's test and the `wfe` is latched, and every processor has its own clock tick
  (`HalpStartProcessorClock`), so a missed event costs at most one tick.
- **`KiDispatchInterrupt`** takes the next thread without re-testing it after the try-lock: XP does the
  same.
- **`SwapContext`**: Running set before the dispatcher lock is released; context swap lock taken before
  and released after the stack and address space are left; `ActiveProcessors` changed by plain
  read-modify-write, but always under the global context swap lock (also in `KiSwapProcess`), as AMD64.
- **SYNCH_LEVEL == DISPATCH_LEVEL**: nothing above DISPATCH_LEVEL takes the dispatcher lock.
- **IRQL routines** (`irql.asm`): read and write the PCR with interrupts off; software requests cannot be
  lost between `KeLowerIrql` and the dispatch.
- **Lazy IRQL in the HAL** (`sysint.c`): mask-and-request, unmask on lower; the local mask is per PCR.
- **TB miss on a purged kernel stack**: `KiFillTb` runs on a per-processor abort stack and touches only
  the direct map; the interrupt and trap entries tolerate a miss while they build a frame.
- **`KiFillTb` against a flush**: the PTE is read under the TB lock and the flush takes the lock after
  the memory manager changed the PTE; the release barrier orders them.
- **Hardware descriptors**: table walks cached and inner shareable like the tables; `dsb` before and
  after each change; address space switch through the kernel-only table; broadcast invalidation by
  address for all ASIDs.
- **`KeDisconnectInterrupt` sweeping the caches with the dispatcher lock held**: targets spinning for the
  lock take the interrupt (IPI_LEVEL is above).
- **Time values** (`clock.c`, the query macros in `arm.h`): High2, Low, High1 with barriers; readers
  retry.
- **The uncached alias of DMA common buffers next to the cached direct map**: swept before it is mapped;
  nothing reads it through the cached alias.
- **`exceptn.c`, `apcuser.c`, `callback.c`, `buserror.c`, `timindex.c`, `thredini.c`, `threadbg.asm`**
  (second pass): the context copied to and from the frames includes the volatile floating registers the
  trap paths saved; user APC and exception dispatch build their frames on the thread's own stack; no
  shared state. Counters are bumped through `KeGetCurrentPrcb()` at low IRQL, which can hit the PRCB of
  the processor just left: statistics only.
- **The unwinder** (`kernel/rtl/arm/vunwind.c`, `exdsptch.c`, `chandler.c`, `context.c`, `getcalr.c`, the
  assembly helpers): works on the caller's context record and stack only, no static state; function
  tables are found through the loaded module list under its lock. Apart from B8, nothing.
- **bcmemmc**: `StartIo`, the interrupt routine and the bus reset are serialised by SCSIPORT; the
  driver has no timer or DPC of its own. Unaligned buffers go through a bounce buffer.
- **bcmusb**: no interrupt at all: one thread polls the host under a mutex; the input queues to the
  class drivers are under a spin lock with a DPC. Transfer and property buffers are an uncached common
  buffer.
- **bcmwlan**: send is serialised by NDIS (one producer), the thread is the one consumer, the receive
  ring has the thread as producer and the timer as consumer, counts under `Adapter->Lock`; every
  register write and its delay are synchronised with the interrupt routine; the timer cannot miss a
  kick. Only the link flag (B9).
- **The SMP enable bit of the Cortex-A53**: not set by the port (firmware, kernel or HAL). It is set by
  the Raspberry Pi firmware's own stub before `arcfw.bin` runs, since `config.txt` does not set
  `kernel_old`. Worth one line in the HAL that reads it and stops if it is clear.

---

## Today's three fixes

1. **Idle loop order** (`armstart.asm:269-274`): now x86's and IA64's order, with a barrier where IA64 has
   a release store. Correct and harmless. But XP's AMD64 idle loop (`ke/amd64/idle.asm`) clears
   `NextThread` *before* it sets `CurrentThread`, the order the port had, and the code that preempts a
   standby thread re-tests `NextThread` under the context swap lock (`ke/thredsup.c:653-676`). The old
   order leads to an extra preemption at worst. **It is unlikely to have been the cause of the stops.**
2. **Event signal on queued lock release** (`queuelock.c:185`, `:205`): correct, and it removes a delay.
   But a sleeping processor is woken by its own clock tick within one interval, so the missing signal
   could cost about 10 ms, **not a dead stop**. The hang needs another explanation (A2, A1).
3. **Session space tables** (`tbarm.c`, slots per session): no fault found by reading. The code sits on
   B1, and B2 should be checked against the object code of exactly this file.

## What each symptom could be

- **Stop 0xD1, null wait block in `KiWaitTest`; stop 0xD1, null link in `KiFindReadyThread`**: A5 (a
  thread given another thread's kernel stack); A3 (one thread on two processors); B2 (zeros stored by an interrupted copy); B1 with A1 (corruption through
  shared tables).
- **Dead hang one minute in; dead hang at "Installing devices"**: A2 (lost request, sender spins); A1
  (a processor left spinning at IPI_LEVEL). A4 and the missing event signal give stalls, not stops.
- **Cross-linked files after an interrupted setup (run 31 card)**: nothing found for the PIO path;
  B6 only with `SDDMA`.

## Second pass: other observations

These are not faults, but they bear on why hardware differs from QEMU.

- **Two driver threads run at real-time priority and busy-wait** (`drivers/bcmusb/bcmusb.c:682`,
  `drivers/bcmwlan/bcmwlan.c:827`, both `LOW_REALTIME_PRIORITY`). In QEMU the USB host answers at once
  and there is no Wi-Fi chip. On a Pi the USB thread spins on frame boundaries and the Wi-Fi thread
  moves data by programmed I/O every 10 ms, so real-time threads become ready and preempt normal threads
  far more often. That drives the preemption paths, the dispatch requests between processors and the
  hand-over of preempted threads to idle processors: exactly the paths of A2, A3 and A5.
- **The SD driver moves each block inside its interrupt routine** and issues the stop command there
  (`drivers/bcmemmc/bcmemmc.c:1130-1180`, `:1755-1865`), with busy-waits of up to about 0.2 s for a block
  and 1 s for a command. It runs at device level on processor 0, so the clock and interprocessor
  interrupts still nest, but DPCs and threads of processor 0 wait. Not a correctness fault.
- **The real-time clock is read over I2C at HIGH_LEVEL under a spin lock** (`hal/halarm/jxtime.c`,
  `HalQueryRealTimeClock`, `HalSetRealTimeClock`, `HalpClockTransfer`): about 2 ms with a clock chip
  fitted, up to the 10 ms timeout without an answer. Nothing interrupts that processor meanwhile, which
  is the kind of delay that turns A1 and B1 from microseconds into milliseconds. `HalpClockBase` is read
  after the lock is released (a torn 64-bit read is possible, rarely).
- **`HalDisplayString` writes to the serial port at HIGH_LEVEL** under the display lock
  (`hal/halarm/jxdisp.c:339-369`), waiting for the transmitter for each character. Only while strings
  are displayed.
- **Scatter/gather DMA** (`hal/halarm/armdma.c`, `HalpBuildScatterGatherList`,
  `HalpPutScatterGatherList`) does no cache maintenance before or after the transfer; see B6. Its user
  would be the Ethernet of a Pi 4, not the Pi 3A+.
- **The status lights** (`hal/halarm/lights.c`, load option `LIGHTS`): per-processor state drawn from
  each processor's own clock tick. For the next dead hang on a Pi they would tell at a glance whether
  processors still take clock interrupts and at what level each is stuck, which separates A2 (one
  processor spinning at raised IRQL, the others following) from a deadlock of threads. With
  `LIGHTS=STOP` a thread that stays in kernel mode for 4000 ticks is stopped as stuck; a long
  kernel-mode computation would trip that falsely.

## Not done

- **Kernel**: `alignem.c` (emulation of unaligned accesses), `dmpstate.c`, `genarm.c` were not read.
- **HAL**: `pcisup.c`, `pcibus.c`, `pcip.h` (Pi 4 only) were not reviewed. `armpnp.c`, `busdata.c`,
  `adjust.c`, `jxusage.c`, `jxbeep.c`, `jxreturn.c` were searched for locks, IRQL changes, waits and
  device accesses (none of concern found) but not read line by line. The GIC path of `sysint.c` (Pi 4)
  was read but not weighed.
- **Drivers**: `drivers/bcmwlan/chip.c` (the chip's protocol, 2341 lines, all in the one thread),
  `drivers/bcmusb/xhci.c` (Pi 4), `drivers/bcmemmc/crashdmp.c`, and the USB protocol logic of
  `usbhost.c` beyond its wait loops were not reviewed. `bcmeth`, `bcmsound`, `bcmvideo` were not in scope.
- **XP's portable code** was not searched for reliance on store order or `volatile` (B5), nor for other
  two-step reads of per-processor data at low IRQL (the pattern of A5) in C: `PCR->...` and
  `KeGetCurrentPrcb()->...` are two steps on ARM wherever interrupts are enabled.
- **The current kernel binary** was not examined (B2).
- No finding was tested.
