# Resume prompt: PiXPSP1, ARM64 port (written 2026-12-06)

Paste the text below into a new session in `/home/dani/repos/PiXPSP1` (branch `arm64`).

---

Continue the ARM64 port of PiXPSP1 on branch `arm64` (QEMU virt first; hardware only at weekends). Read
`MEMORY.md` first (in particular `arm64-port-decisions`, `arm64-kernel-debug`, `after-restart`,
`one-build-stream`, `qemu-two-sessions`), then `ARCH-CASES.md` from "ARM64: the Win32 user mode core" to the
end, which is the log of everything below.

## Where it stands

Last pushed commit: `9b7e3cb` "ARM64: the static multithread C run-time and sxs.dll". The working tree is clean
(this file is excluded from commits in `.git/info/exclude`).

In QEMU (uniprocessor and four processors): loader, kernel, HAL, the disk stack, smss, win32k in graphics mode
on the firmware frame buffer (`efifb.sys` + XP's `framebuf.dll`), csrss fully initialized, `msvcrt.dll` and
`libcmt.lib` with C++ exception handling (test `sdktools/ehtest` passes 8 of 8), `sxs.dll`, and the real
**winlogon.exe starts and creates two processes** (services.exe and lsass.exe by the order of its code; not
confirmed by name).

**The current blocker:** right after those two processes are created the kernel stops with
`0x1E KMODE_EXCEPTION_NOT_HANDLED`, exception `80000002` (datatype misalignment), at `RtlMoveMemory+0x20`
(UP kernel, map address `fffff800008031b0`; parameter 4 is 1). Not investigated yet. First questions: who
calls RtlMoveMemory there (dump the kernel stack at `KeBugCheck2` and name the words with the kernel map),
whether the fault is a real alignment fault of the processor (stack pointer or SCTLR alignment checking) or
a status raised by a probe of a user buffer, and whether `kernel/rtl/arm64/movemem.asm` is at fault or its
caller's arguments.

## Next steps, in order

1. Find and fix the 0x1E stop above.
2. Boot and trace (see "How to trace" below): confirm services.exe and lsass.exe by name and follow them.
   The SAM and SECURITY hives are not prepared: the kernel should create them empty; whether lsass
   initializes them outside setup is not known. Then msgina / the logon screen (the Welcome screen needs
   `logonui.exe`, not built yet; `kerberos.dll` is not built either).
3. A full relink of everything (`out/round8.lst` plus the later round lists, `NOCACHE=1`): three tools that
   read link maps (`xpdefdeco.pl`, `xpownfirst.pl`, `xpsrcorder.pl`) did nothing on ARM64 until `b6af793`, so
   older images may bind msvcrt's operator new instead of their own and order static initializers differently.
4. Commit and push `arm64` at each milestone (standing permission; never force, never other branches).
5. Later, as the user set: reach a desktop, then WOW64, GICv3, a board, and only then re-verify the 32-bit
   build (shared files were changed: `ehdata.h`, `frame.cpp`, `trnsctrl.h`, `make-xplib.sh`, `ntarm.w`,
   the `winbase.h` copy; `chandler.c` is ARM64-only).

## Open items already known

- `odbc32` and `windows/netdde/src/toolkit` fail to compile; three uuid directories fail to generate
  (two cluster ones, `windows/advcore/ctf/uuid`). None is on the logon path.
- COM interceptors and NDR on ARM64 do not carry floating point arguments (GAPS.md).
- Text-mode setup, the spooler's platform name, MFC's dispatch call and the side-by-side store's architecture
  name have no ARM64 case yet (end of "the cases the 32-bit port added for ARM alone" in ARCH-CASES.md).
- The test disk is marked as an installed system in `tools/a64krn/disk.reg`; the real GUI setup on ARM64 is a
  later stage.

## How to build

- One build stream at a time. Helper scripts are in `/home/dani/pixp-build/scratch/a64/` (not in the repo):
  - `a64lib.sh COMPONENT [ENV=VAL]`: sync the repo to the ARM64 mirror and build one component; log in
    `out/<component with _>.out`; the summary line counts P0 (midl/mc), CC and AS failures.
  - `runlist.sh LIST OUT [ENV=VAL]`: a list of components (a line may end in `IMPLIB=1`); run it in the
    background, it takes from minutes to hours.
  - `kernel.sh` (UP kernel) and `cd work64/RASPI/build && bash make-xpkernel.sh mp`.
  - `pass0.pl LIST` (idl/mc directories a list includes from), `needs.pl LIST` ("not built yet" libraries to
    components), `rellibs.pl LIST` (libraries named by relative path with no library yet).
  - `nd.sh begin|end|new|sync` for `.ntdiff` overlays (`nd.sh new` overwrites an existing `.ntdiff`: check first;
    the source path is relative to the ntroot, `nt/...`).
- An edit under `ported/public`, `ported/base/published`, `ported/windows` or `kernel/inc` re-runs the header
  pass at the next build and removes headers the idl directories published: batch such edits, then rebuild
  `out/pass0.lst` before the components.
- Images with a non-empty `.unresolved` are never put on the disk (run.sh skips them).

## How to trace

- `tools/a64krn/run.sh` builds `tmp/a64krn/disk.img` and runs it; `A64KRN_SECONDS=3` just rebuilds the disk.
  A boot changes the disk, so rebuild it before each traced boot. The guest's files:
  `mtype -i tmp/a64krn/disk.img@@1M ::/name`.
- UP kernel displacement is `0x6bee2000` (pass `KBRK_DELTA=`/`OB_DELTA=` to skip the measuring boot).
  `kbrk.sh SYMBOL...` with `KBRK_EXTRA=file.gdb`; set `KGDB_LINES=3000` or the output is cut to 60 lines.
- User mode: `hbreak *0xADDR` from the DLL's map (DLLs load at their preferred bases), set inside the
  commands of a breakpoint on `NtCreateProcessEx`. `ures.pl DUMP MAP...` names the words of a stack dump.
  A breakpoint on `ntdll!DbgPrint` / `DbgPrintEx` printing the format string found two of today's bugs at once.
- `shot.sh SECONDS OUT.png` boots the saved command line and takes a screen picture.
- At most two emulators at once in total; stop only my own by PID.

## Rules that must not be forgotten

- Never read or print `pixp-build/productkey.txt`, `winnt.sif` or `$winnt$.inf`; card images stay local.
- No Python for build tooling; XP-tree edits as `.ntdiff`; no apostrophes inside the single-quoted container
  scripts of `build/*.sh`; `rm` only with literal absolute paths.
- Fix causes, no stand-ins in the product; log per-processor cases in `ARCH-CASES.md`, gaps in `GAPS.md`.
- Send each new kind of QEMU screenshot to the user; ask the user only for real decisions or hardware tests.
