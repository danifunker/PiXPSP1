# Debugging

How the kernel and user mode are looked into through the emulator, the facts of an installed system that the tools rely on, and the mistakes that cost time.

These notes were written while the work was done and are kept as they were, edited only to leave out the
build machine and its owner's working arrangements. Dates are those of the work. A path beginning `~/pixp-build`
is the build directory (`PIXP_BUILD`); `<archive disk>` is wherever large old images are kept.

## Arm64 kernel debug

*How to debug the ARM64 kernel test in QEMU - kernel is relocated, kbrk.sh/khang.sh/devtree.gdb in scratch/a64*

Debugging the ARM64 kernel test (`tools/a64krn/run.sh`, which writes `qemu.cmd` in `pixp-build/tmp/a64krn`):

- The kernel does **not** run at its linked base (0xFFFFF80000800000 is not RAM on QEMU virt): the loader
  relocates it to KSEG0 + physical. Displacement = `VBAR_EL1` - map address of `KiArm64VectorTable`
  (0x6c1a2000 on 2026-12-05; changes with image sizes). Breakpoints at map addresses never hit.
- Helpers in `~/pixp-build/scratch/a64/` (see "after-restart"):
  `kbrk.sh SYMBOL...` traces calls of kernel functions up to the bug check (KBRK_DELTA, KBRK_DUMP=1,
  KBRK_ATSTOP=file.gdb); `khang.sh SECONDS [file.gdb]` attaches after a free run; `devtree.gdb` dumps the
  PnP device tree (state, flags, problem, instance path, service); `mods.gdb`/PsLoadedModuleList for
  driver bases; `ksym.pl MAP KiArm64VectorTable <VBAR> ADDR...` names addresses.
- Since 2026-12-06 the test uses the real HAL, kdcom and bootvid, so the serial port shows nothing of the
  boot or of a bug check: read the stop from `tmp/a64krn/screen.png`, or run with `A64KRN_STANDIN_VID=1`
  to get the text on serial. `A64KRN_MP=4` runs ntkrnlmp.exe; then pass
  `KBRK_MAP=.../obj/xp/kernel/mp/ntkrnlmp.map` to kbrk.sh (displacement differs from the UP kernel's).
  `A64KRN_MACHINE=,virtualization=on` = firmware at EL2; `A64KRN_OPTIONS="/DEBUG"` = kernel debugger on.
- khang.sh/kbrk.sh rerun the disk of the LAST run.sh: use the map of the kernel that run installed.
- Loader-loaded images (hal, kdcom) execute at their KSEG0 address (right after the kernel image);
  PsLoadedModuleList shows an 0xfffffac0... alias for some. Breakpoints must use the KSEG0 address.
- Do not read GIC registers from gdb (`monitor xp` or x/ on the distributor): this QEMU build segfaults.
- Driver images have `.map` files in `work64/RASPI/obj/xp/image/`.
- Line endings differ per file (NT4 symc810 sources are LF, many XP files CRLF): check with `cat -A`
  before a perl edit that matches `\r\n`.

User mode on ARM64 (2026-12-06):
- Trace system calls on the UP kernel only (run.sh without A64KRN_MP): on four processors gdb skips breakpoints.
  A breakpoint on NtWaitForSingleObject floods (a kernel thread polls handle 0x78): filter on x0.
- User code: `hbreak *0xADDR` at an address of the DLL's map (ntdll, msvcrt and the rest load at their preferred
  bases), set from a kernel breakpoint's commands once the process exists (NtCreateProcessEx). `$SP_EL0` is the
  user stack at a system call; `scratch/a64/ures.pl DUMP MAP...` names the words of an `x/NNgx` stack dump.
  A `watch` on a user address reports only changes of value and misses early ones.
- The guest writes to `tmp/a64krn/disk.img`, not fat.img: read its files with `mtype -i disk.img@@1M ::/name`.
- `A64KRN_INITIAL=prog.exe` runs a program in the place of winlogon (the copy is marked GUI subsystem; the
  system stops with c000021a and the program's exit status when it ends; a result file needs `_commit`).
- Funclets: a `__finally`/filter of C takes x1 = the function's x29 (from DISPATCHER_CONTEXT.NonVolatileRegisters);
  a C++ catch/unwind funclet takes no frame argument and must find x29 and x19-x28 loaded. A thunk that changes
  x29 before a call must use PROLOG_SAVE_REG_PAIR_NO_FP, or the unwinder restores sp from the wrong x29.
- An edit under ported/public, ported/base/published, ported/windows or kernel/inc makes the next component build
  run the header pass again, which removes headers that idl directories published: batch such edits, then
  build `out/pass0.lst` again before the components.
- `scratch/a64/runlist.sh LIST OUT [ENV=VAL]` builds a list; `pass0.pl LIST` finds the idl/mc directories a list
  includes from; lists in `out/` (core.lst 369 under csrss, logon.lst, crt.lst, round8.lst).

Added 2026-12-06 (evening):
- Finding which step of a user-mode init fails: `scratch/a64/bls.pl IMAGE MAP START END` lists the `bl`s of a
  function with their targets; `scratch/a64/ubrk-mk.sh OUT ADDR...` (MK_N = number of stops) writes a
  KBRK_EXTRA file that prints w0 at those return addresses. Repeat one level down. kbrk.sh keeps the whole
  trace in `tmp/a64krn/brk.out` (its own output is the last 80 lines). The last Win32 error of the thread:
  `*(int*)($x18+0x68)`.
- kbrk.sh's software breakpoints on kernel functions miss calls now and then (NtCreateProcessEx showed 3 of 6);
  a user `hbreak` on the caller (kernel32!CreateProcessInternalW) did not.
- Error 193 from every CreateProcess = images and kernel disagree on the subsystem version (the kernel takes
  the NT version from its own image). `scratch/a64/restamp.sh` stamps every ARM64 image 5.01 again.
- `A64KRN_SETUP="pixpsetup.exe User"` of run.sh = a boot with setup in progress (LSA and SAM make their
  databases there, not in a plain boot). QEMU exits when winlogon restarts; `shot.sh` then says "no monitor".
- An alignment fault in the kernel on a mapped device range (ESR 0x96000061) = an unaligned store to device
  memory: map frame buffers write combined.

Added 2026-12-17: user-mode faults and hangs on an installed system in the Pi rig (`pitest.sh` with
`PT_ARGS="-gdb tcp:127.0.0.1:12477"`, gdb with `set remotetimeout 120`, attached after the desktop):
- Scripts in `scratch/a64`: `exonly.py` (PFX=name prefix: exceptions of a program at KiDispatchException,
  with stack words and its modules), `hang2.py` (WANT=prefixes, PFX=a process that still makes system
  calls: the project owner stacks of EVERY thread of the wanted processes, blocked ones too), `sample.py` (what each
  processor runs), `sxerr.py` (failing system services of one program), `stk2.py FILE [module...]` (names
  for `stk` lines from the map files, using each process's own module list). Kernel link addresses are
  hard-coded in them (VBAR table, KiDispatchException, KiSystemServiceExit, PsActiveProcessHead): refresh
  from `ntkrnlmp.map` after a kernel relink.
- gdb cannot read user memory at KiSystemServiceExit by virtual address: `maintenance packet
  Qqemu.PhyMemMode:1` and walk the page tables (4 KB pages, 4 levels) from TTBR0_EL1, or from the
  process's DirectoryTableBase (KPROCESS+0x28) for another process. KTHREAD: InitialStack +0x28, user trap
  frame 0x2e0 below it (zero when the kernel stack is swapped out), TrapFrame pointer +0x230, process +120,
  thread list entry +0x310 (list head KPROCESS+0x80), state +0x51. KTRAP_FRAME: Fp 0, Pc 8, X0 0x10 ... X18,
  Lr 0xa8, Sp 0xb0. A blocked thread's stack is read from its TEB's bounds (TEB+8 base, +0x10 limit; the TEB
  is a KTHREAD field v with [v+0x30]==v) and listed from the base down: the top is stale.
- A breakpoint on every system service exit makes the guest crawl: attach when the program is already in the
  state of interest, for a short time.
- A service host that "terminated unexpectedly" (1067) with no access violation: look for RaiseException
  codes (8007007f = a GetProcAddress that failed in ole32's OLEAUTOMATION_FUNCTIONS::Load).

Added 2026-12-17 (afternoon), a stall with idle processors on the Pi rig:
- `scratch/a64/sched.py` (gdb -x, port from `PT_ARGS="-gdb tcp:127.0.0.1:12477"` or the monitor command `gdbserver tcp:127.0.0.1:12477` on a running emulator): KiIdleSummary, KiReadySummary, PoSleepingSummary, KeTickCount, each PRCB's current/next thread and each processor's pc and timer. Ready summary 0 with one thread always current = everything waits on that thread, not a scheduling fault.
- Then `hang2.py` (PFX=CMD WANT=SVCHOST) + `stk2.py` for that thread's user stack. This found ESENT's cache chunks (address space / fixed count: tens of GB each on 64-bit) behind the "system stops responding while files install" report; the owner's guess of the idle halting was measured and ruled out.
- Read-only image access for results: `scratch/a64/rbpull.sh` (rb-cli; the Windows volume of the rig card is `sd.img@3`, the FAT one `@1`). Put test programs on the FAT partition (`C:` in the guest).

## Debug facts logon

*Non-obvious facts for debugging the installed XP disk in QEMU (bases, traps, disk layout)*

Facts found 2026-11-19 while bringing up the Welcome screen (helpers in pixp-build/scratch):

- win32k.sys is loaded at 0xE0800000 (not session space 0xBF800000); map addresses are relative to base 0x10000. Find a base again through KeServiceDescriptorTableShadow (obj/xp/kernel/up/ntoskrnl.map).
- DLLs linked at the default base 0x10000 (shgina, duser, oleaut32...) are relocated, and not to the same address every boot: breakpoints by map address only work for images with a coffbase. Read an import slot of a fixed-base caller to find them.
- hbreak addresses are global: filter by process name in the gdb commands; a `\?` in a printf label kills the gdb script silently (grep-filtered output hides it).
- userinit starts `C:\WINDOWS\Explorer.EXE`: explorer.exe belongs in WINDOWS, not system32 (scratch/putimg.sh puts everything in system32).
- Reading the disk image with mtools while QEMU runs gives stale data; stop QEMU first.
- A setup pass (pixpsetup) with DLL registration takes about 20 minutes in QEMU.

Added 2026-11-21 (QEMU gdb techniques that worked):
- Current thread = `$TPIDRURO_S`; process = `*(thread+0x44)`; image name at process+0x17c; TEB = `*(thread+0x20)`; PEB = `*(TEB+0x30)`; loader list at `*(PEB+0xc)+0xc` (base +0x18, size +0x20).
- A user-mode exception that kills a process never reaches the kernel as a second chance: trap `ntdll!RtlRaiseStatus` / `RtlRaiseException` with a condition on the code instead (scratch/hunt.sh loops boots until it fires).
- The stand-in msvcrt.dll loads at 0x77a30000 (size 0x41000) and has no map; resolve its addresses from its export table.
- Sampling pc + process once a second through a phase (scratch/samp.gdb) shows where boot time goes.
- A second QEMU of this session: scratch/boot2.sh, qkill2.sh, scratch2/*.sh (gdb 1236, mon2.sock, my-qemu2.pid).
- Never `pkill -f` or `ps | grep name | xargs kill` with a pattern that is also in the command line being run: it kills the shell. Select by exact argv fields with awk.

Added 2026-11-23 (heap corruption hunt, regsvr32 at first logon):
- The installed disk runs the multiprocessor kernel: gdb addresses come from `obj/xp/kernel/mp/*.map` (KiDispatchException), not `up/`. A breakpoint from the wrong map just never fires.
- At KiDispatchException: r0 = exception record, r1 = exception frame (r4-r11 at +0x40..+0x5c), r2 = trap frame (r0-r3, r12, sp, lr, pc, cpsr), r3 = previous mode. Filter by process: `*(unsigned*)(*(unsigned*)($TPIDRURO_S+0x44)+0x17c) == 0x73676572` ("regs").
- A true first logon again without reinstalling: with QEMU stopped, `mdeltree "::Documents and Settings/User"` and delete `ProfileList\<SID>` from the software hive. Deleting only the Active Setup key reruns the step but not the first-logon conditions.
- The process heap is at 0x140000 in every run and the layout repeats exactly, so a corruption can be walked back across reboots: watch the damaged word (`watch *(unsigned*)ADDR if <process filter>`), log pc/lr/stack at each write, repeat one level earlier. Heap: free list heads at heap+0x178 (8 bytes each), in-use bitmap at heap+0x158.

## Emulator test pitfalls

*Ways a guest test lied: stray scripts on the test disk, a machine left paused by gdb*

Before calling a guest program broken, rule out the test setup. Both happened on 2026-11-21 and cost hours:

- A leftover `C:\reg.cmd` on the test disk (xp-mp.img) ran instead of `reg.exe` because the prompt was at `C:\`. Run programs by full name (`reg.exe`) and keep test scripts out of the root.
- A gdb killed by `timeout` or `kill` leaves the QEMU paused and its breakpoints set; the guest then looks hung. After any gdb run check `info status` on the monitor, reconnect with `delete` + `detach`, then `cont`.

**How to apply:** verify a "broken program" with a second method before reporting it.

Added 2026-11-27:
- Timings in QEMU depend on host load: with the host at load 11 on 6 cores, two thirds of the guest's processor
  time was kernel spin-lock acquisition (KiTbLock) and tools looked hung (`tasklist /m` took ten minutes). Check
  `uptime` before calling something slow or stuck; `scratch/vm/threads.sh` and `scratch/kpc.py` show what waits.
- A slot's QEMU is stopped by `timeout` (boot.sh T, now 8 hours): a machine that vanishes mid-test may be that.
- gdb hardware breakpoints with conditions slow the guest to a crawl; sample instead.
- vm/cmds.sh runs each command through the Run dialog (waits for the dialog, Delete against its autocompletion);
  never edit a script of the kit while a run uses it.

Added 2026-12-17 (my own slips, an hour each):
- `pgrep -f NAME` / `while pgrep -f script.sh` matches the shell running that very command line: wait on a PID (`kill -0`), not on a name.
- A `kill $(cat qemu.pid)` at the end of one command killed the emulator a later, queued run had just started: one rig command at a time, and let a backgrounded pitest finish before starting the next.
- pitest.sh's desktop test looked for the green Start button only: a system whose Themes service is dead shows the classic grey taskbar and was reported as "no desktop" (now both are accepted).
- `ls -la | cut -c25-` cut the leading digit of a file size and made a 16 GB image look replaced by a 7 GB one.
- helpctr.exe run without `-FromStartHelp` exits at once by design when another instance answers; the Start menu passes the switch (test the owner's path).

## Board only paths inject

*Kernel code for ARM memory ordering never runs in QEMU; force the path with an inject build before the project owner tests it on the Pi*

A kernel path that only a real Cortex-A53 takes (stores seen out of order by another core, e.g. the idle loop's wait for the standby state) does not run in QEMU on an x86 host. A clean QEMU boot says nothing about it.

**Why:** 2026-11-28/29: two versions of the idle-loop fix went to the owner's Pi 3A+ after a clean QEMU boot and both stopped there (a counter that ran on: 0xC0DE0004; a clobbered r5: 0xD1 in KiIdleLoop). Each cost the project owner a flash-and-boot late at night.

**How to apply:** before handing such a kernel over, build once with the path forced (`PIXP_IDLE_INJECT` in kernel/ke/thredsup.c is the pattern), boot it to the desktop in QEMU, read the counter with gdb to see the path ran, then build the real one. Also: text setup's loader puts the kernel at 0x800F9000 (512 MB board), not 0x80400000, so stop addresses from text setup need rebasing before sym.pl. See "emulator-test-pitfalls", "testing-requests-hardware-only".

**Trap when doing this (2026-11-29):** the plain file of an .ntdiff source (e.g. kernel/ke/thredsup.c) is git-ignored, so the repo-to-build-tree sync does not carry it. A test edit copied by hand into the build tree stays there, newer than its script, and later builds keep using it: the "real" kernel handed to the project owner still had the inject define. After a test build, copy the repo's plain file back over the build tree's and grep the build tree for the define before linking. The build prints "ntdiff: ... has changes its script does not" when this happens; do not ignore that line.

**ARM64, added 2026-12-10:** QEMU started cold has all-zero RAM, a board and a warm restart do not. `A64KRN_RAMFILL=1` of `tools/a64krn/run.sh` starts the machine on memory filled with a pattern; run it before any ARM64 board test and after changes to the loader or early kernel init. It found an uncleared page table page in `kernel/mm/arm64/initarm64.c` (restart never came back). The loader has not been checked this way beyond booting once.

## Qemu slirp network test

*The QEMU with user networking for this project and how the network is tested in it*

The system QEMU (`/usr/local/bin/qemu-system-aarch64`, 11.1.2) has no `-netdev user`. A private build with libslirp is at `<archive disk>/pixp-build/qemu-slirp/build/qemu-system-aarch64` (built 2026-11-20 from `~/src/qemu-11.1.1`; run with `-L /usr/local/share/qemu` or VNC fails for want of keymaps). The scratch boot scripts (`bootcard.sh`, `bootinst.sh`, `bootser.sh`) use it with `${QNET--netdev user,id=n0 -device usb-net,netdev=n0}`; `QNET=""` boots without the adapter.

Traffic capture: add `-object filter-dump,id=f0,netdev=n0,file=…/net.pcap` to QNET and read with `tcpdump -n -r`. Guest→host TCP: connect to 10.0.2.2:PORT with a listener on host 127.0.0.1:PORT. Event log offline: `perl $S/evt.pl SysEvent.Evt [N]` after `mcopy` from `::WINDOWS/system32/config`.

See "qemu-two-sessions" and "fix-tools-dont-work-around".

Since 2026-11-23 the private build carries `build/qemu/hcd-dwc2-chdis.patch` (repo): `~/src/qemu-11.1.1/hw/usb/hcd-dwc2.c` is patched (`.orig` beside it), the binary before it is `pixp-build/qemu-slirp/qemu-system-aarch64.unpatched`. The system QEMU is unpatched. Pool corruption whose bad values are bytes of a network frame (0x02000004, 0x0060DD86) = this QEMU fault, not the kernel.

**ARM64 (2026-12-11):** network in QEMU virt is `-netdev user,id=n0 -device i82559c,netdev=n0` with the tree's e100bex.sys; it needs the private QEMU (slirp, and `build/qemu/eepro100-rfd-eof.patch`: without it no frame is received). The rig's `qemu.cmd` uses the system QEMU by default: replace the binary and add `-L /usr/local/share/qemu`. Capture as above. Verified: DHCP lease and ping of 10.0.2.2.

## Check network after install

*After every full install in QEMU, check the network (address, distinct netcfg instance IDs), not just that the desktop appears*

A full install that reaches the desktop is not verified until the network is looked at: the adapter has TCP/IP and an address, and `Control\Network\{class}\` holds distinct instance GUIDs (offline: `mcopy` the SYSTEM hive, `hivexregedit --export`).

**Why:** runs 48 to 50 (2026-11-28) were reported clean on "reached the desktop" while every network component had the instance ID `{00000000-0000-4000-8000-000000000000}`: rpcrt4.dll had linked Microsoft's stub rsa32 (base\stublibs\rsa32, empty rc4), so UuidCreate returned zeros. the project owner found it on the Pi and had to insist ("something in the networking stack has changed") after I blamed an SD glitch and then the hive's ready-made adapters. Both guesses were wrong; the registry showed the cause in minutes.

**How to apply:** when the project owner reports a fault twice, pull the data (hive, logs) before offering a theory. After a link-affecting build change, grep the maps for unexpected library origins (`grep -l "RSA32:rsa32.obj" obj/xp/image/*.map`). See "emulator-test-pitfalls", "build-tree-gotchas".
