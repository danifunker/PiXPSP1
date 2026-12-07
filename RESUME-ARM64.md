# Resume prompt: PiXPSP1, ARM64 port (written 2026-12-06)

Paste the text below into a new session in `/home/dani/repos/PiXPSP1` (branch `arm64`).

---

Continue the ARM64 port of PiXPSP1 on branch `arm64` (QEMU virt first; hardware only at weekends). Read
`MEMORY.md` first (in particular `arm64-port-decisions`, `arm64-kernel-debug`, `after-restart`,
`one-build-stream`, `qemu-two-sessions`), then `ARCH-CASES.md` from "ARM64: the Win32 user mode core" to the
end, which is the log of everything below.

## Where it stands

See `git log` on `arm64` for the last pushed commit (2026-12-06 evening: "ARM64: lsass and services start; a
setup boot runs to its end", and what followed it).

In QEMU (uniprocessor and four processors): loader, kernel, HAL, the disk stack, smss, win32k in graphics mode
on the firmware frame buffer (`efifb.sys` + XP's `framebuf.dll`), csrss fully initialized and drawing windows
(the hard error popups are the first real windows of the ARM64 build), `msvcrt.dll`, `libcmt.lib`, C++
exception handling, `sxs.dll`, and the real **winlogon.exe, services.exe and lsass.exe run** (confirmed by
name). `ksecdd.sys`, `npfs.sys` and `null.sys` are on the test disk.

Solved on 2026-12-06 (details in ARCH-CASES.md, the last entries): the 0x1E stop (frame buffer mapped as
device memory; unaligned stores fault there), the version stamp (no ARM64 image was stamped: `pe2img` took
PE32 only; the kernel reported NT 6.2), Wine modules for ARM64 (`build/make-winelib.sh`; `cabinet.dll` and
`oleaut32.dll` built, generated files of ARM64 in `third_party/wine/gen/mod64`).

**Two kinds of test boot** (`tools/a64krn/run.sh`):
- plain: the disk is an installed system. lsass then fails (`LsapDbInitializeServer` pass 2, C000000D)
  because the SECURITY hive has no account domain: only a setup boot makes the LSA and SAM databases.
- `A64KRN_SETUP="pixpsetup.exe User"`: a boot with setup in progress. LSA and SAM make their databases,
  winlogon runs the setup command, and pixpsetup (the named fallback of the 32-bit bring-up) runs to its end;
  its log is `\WINDOWS\pixpsetup.log` on the disk. winlogon then restarts the system, and QEMU exits
  (`-no-reboot`): the disk it leaves is the installed system to boot next (do not rebuild it with run.sh
  in between; boot it with `shot.sh` or `kbrk.sh`).

**Reached on 2026-12-06, late:** the setup boot completes (profiles, account domain, user "User", "done"),
and the disk it leaves boots to the **"Log On to Windows" dialog** (msgina's classic dialog). A copy of that
disk is `tmp/a64krn/disk.installed.img`. Two general faults were fixed on the way: no C++ global object was
constructed in images linked with msvcrt.lib (`sect_attribs.h`, see ARCH-CASES.md; check: `.CRT$XCA` and
`.CRT$XCU` in the same section of an image's map), and the shell's DLLs (comctl32 v5, shlwapi, shell32,
Wine's oleaut32 and usp10) are built.

**The current blocker:** logging on has not been tried. Typing into the guest needs the monitor's `sendkey`
(shot.sh only takes a picture) and a keyboard: check which input devices the ARM64 test machine has
(`qemu.cmd` has none; the 32-bit QEMU slots use USB or PS/2) and that their drivers are built (i8042prt or
the USB HID stack, kbdclass, mouclass).

## Next steps, in order

1. Input: a keyboard and mouse for the test machine, and their drivers; then log on as "User" (blank
   password) by `sendkey`, and follow userinit and explorer (`explorer.exe` links with two symbols
   unresolved, DesktopV2_Build and DesktopV2_Create; `browseui.dll` and `shdocvw.dll` have unresolved symbols).
2. The Welcome screen (a must-have): `logonui.exe` needs `duser.dll`, which needs GDI+ (not built for ARM64
   at all: `windows/advcore/gdiplus/...`) and FirstEntrySList for ARM64 (duser `engine/base/list.inl`).
   Then the v6 common controls and GDI+ assemblies (`build/make-xpasms.sh`), which setup installs via sxs.dll.
3. What pixpsetup.log still names: `mswsock.dll`, `scecli.dll` (8 unresolved), `wininet.dll`, the INF files
   of an installation (syssetup.inf). Compile failures: `ddraw` (38 files), `sclogon2` (sclgnrpc.h).
4. A full relink of everything (`NOCACHE=1`) for the map-tool fixes of `b6af793`.
5. The other Wine modules for ARM64 as needed (jscript, vbscript, rsaenh, msxml3: build once from the whole
   tree, `WINE=/home/dani/pixp-src/wine bash make-winelib.sh dlls/NAME ...` in the ARM64 mirror, and copy
   `pixp-src/wine-gen/mod64/dlls/NAME` to `third_party/wine/gen/mod64/`).
6. Commit and push `arm64` at each milestone (standing permission; never force, never other branches).
7. Later, as the user set: a desktop, then the real GUI setup on ARM64, WOW64, GICv3, a board, and only then
   re-verify the 32-bit build (shared files changed: `ehdata.h`, `frame.cpp`, `trnsctrl.h`, `sect_attribs.h`,
   `make-xplib.sh`, `make-winelib.sh`, `pe2img.c`, `winecompat.h`, Wine's `winnt.h`, `ntarm.w`, the
   `winbase.h` copy, `efifb.c`).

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
- `scratch/a64/ubrk-mk.sh OUT ADDR...` writes a KBRK_EXTRA file that reports w0 at user addresses (the
  return addresses after each call of a function: `bls.pl IMAGE MAP START END` lists its calls); this is how
  the failing step of lsass was found, level by level. `restamp.sh` stamps all images again.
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
