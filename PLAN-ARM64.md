# Plan: ARM64 after card14 (written 2026-12-15, from the user's list of that day)

Rules for this plan: at most three full builds; everything is grouped into those; between builds the
installed test disk is patched (one image at a time, no full install per fix). Nothing here is done
until its line says so. Skipped or reduced items go to GAPS.md as before.

State words: **todo**, **source** (written, not built), **built**, **qemu** (shown in an emulator),
**board** (shown by the user on hardware).

## Build 1: more boards, speed, the small fixes

**card15 (2026-12-15) is the first card of this build**: what the table says is built or shown in QEMU is on it; a row that says todo is not. It was not installed anywhere yet.

| # | Item | What it takes | State |
|---|---|---|---|
| 1a | Pi 3A+, Pi 3B, Pi Zero 2 W: firmware | `arcfw64` needed nothing: it starts in QEMU `raspi3b` and `raspi3ap`, finds the card on the SDHOST, loads setup. The card gets `bootcode.bin`, `start.elf`, `fixup.dat`; **the device trees of these boards (`bcm2710-rpi-*.dtb`) are not in `sdcard/firmware` yet.** | qemu |
| 1b | The same boards: HAL | `halarm64`: a second interrupt controller beside the GIC (the BCM2835 controller and the BCM2836 per-processor one, from `halarm\sysint.c`), the timer interrupt through it, serial port and watchdog addresses, starting the other processors, DMA below 1 GB with the VideoCore offset. The main piece. Done as `halbcm.c` (vectors 0-63 the controller's sources, 64 the mailbox of a processor, 65 its timer). | qemu |
| 1c | The same boards: drivers and setup | bcmusb's older controller path, bcmemmc on SDHOST/EMMC, bcmwlan on the 43436/43455, bcmeth on the Pi 3B's USB Ethernet: all exist from the 32-bit port and compile for ARM64; run them. The hive and INFs for these boards. In QEMU: bcmemmc on the SDHOST, bcmusb's older controller with a keyboard, bcmvideo, four processors, 512 MB. Not shown: the pointer, wireless, Ethernet of the 3B, sound, a restart. | qemu |
| 1d | The same boards: test | QEMU `raspi3ap` and `raspi3b` (64-bit, 512 MB / 1 GB, USB keyboard works there): firmware, text setup, GUI setup, desktop. Then the user's boards. Sound is tested by the user afterwards. So far: text setup to the partition list, and a system installed in `virt` to the desktop. A whole installation on these machines is not done yet. | qemu (part) |
| 6a | Pi 4 speed: the processor clock | The firmware asks the VideoCore for the highest ARM clock rate at start (nothing does today; the card has `initial_turbo=0`). Check on a board with `force_turbo=1` first. The firmware now sets the highest rate and prints "Processor clock: N MHz (was M MHz)". | source |
| 6b | Pi 4 speed: cache sweeps | HalFlushIoBuffers sweeps the whole data cache for a transfer it cannot reach by address and the whole instruction cache on every page read; do both by range. Read again: the common path (a buffer mapped in system space) already works by range for data; the instruction cache has to be emptied whole because the page is executed at another address than it was filled at. The whole-data sweep is left for buffers with no address. No change until something is measured. | no change |
| 6c | Pi 4 speed: the frame buffer | Measure a fill, a scroll and a window drag against the 32-bit port; decide on the mapping (uncached today) or a shadow buffer in the display driver. | todo |
| 2a | `compmgmt.msc`: "another version of MMC" | Find why the console file is refused (MMC reads it through msxml3 on ARM64, msxml.dll on 32-bit). Opens on the card14 build in QEMU (Run, `compmgmt.msc`): not reproduced. The user saw it on card11; to be tried again on a board with card14 or later. | not reproduced |
| 2b | Tray area and clock missing over Remote Desktop | Reproduce with the nine-grid-off client, trace the orders. The user sees the tray on their client (2026-12-15), and Microsoft's mstsc on the 32-bit port drew it against the ARM64 guest: nothing to do. | closed |
| 2c | The console is at 640x480 after a Remote Desktop connection (user's Pi 4, 2026-12-15; seen on the 32-bit port before) | The console must come back in the mode it had, whatever the Remote Desktop session ran at: find what mode win32k asks bcmvideo for when the session returns to the console (the saved settings of the display, or none and the default), and keep the console's mode apart from the session's. Not reproduced in QEMU (2026-12-15), on either port: the 32-bit system on raspi3b (console 1024x768, session 800x600) and the ARM64 system on raspi3b with bcmvideo (1024x768 with 800x600, 1920x1080 with 1280x1024): the Welcome screen during the session and the session back at the console keep the console's mode. Left as a board-only fault (the user: no more cycles now). `pi4-test/diag/rdpdiag.cmd` collects the stored display settings on the board. What a board differs in: the VideoCore is asked for the frame buffer again when the console's display starts anew, and may refuse or answer otherwise than QEMU's. | board only |
| 2d | Remote Desktop drops after about 90 seconds without input (user's Pi 4, 2026-12-15; "the numbers might be slightly off") | Reproduce with a client left alone; look at who ends it (the keep-alive of the client or of termsrv, an idle or disconnect limit in the registry, the TCP keep-alive of tdtcp). Not reproduced: mstsc of the 32-bit port held an idle session on the ARM64 guest for four minutes. The user: it disconnects once only. Board-only for now (the wireless link is a candidate); `rdpdiag.cmd` also takes the sessions and the network state. | board only |
| 9 | ScummVM (ARM64) ends with a Visual C++ run-time error (user's Pi 4, 2026-12-15) | Reproduce from its Start menu entry, read the message, fix in its build (`nt4ports/scummvm-2.9/arm64`) or in the port's run-time. Reproduced in QEMU. Cause: `FindCompleteObject` of the C++ run-time (msvcrt.dll, `crtw32\eh\rtti.cpp`) read the construction displacement before a virtual base as 8 bytes on a 64-bit machine; it is 4. Every `dynamic_cast` on such a class threw "no RTTI data" (ScummVM's first one, on its graphics manager). Fixed in the source; test `rttitest` (pixp-apps64/src/rttitest) extended with the case. With the rebuilt msvcrt.dll on the test disk: `rttitest` passes its new cases (it ended at the first of them before) and ScummVM shows its launcher. No game started; not on a board (the fix reaches a board with the next card). | qemu |
| 4c | `spcmdcon.sys` (Recovery Console) | Find its source in the tree, build, into text setup. `spcmdcon.sys` builds. Not in text setup's lists, not run. | built |
| 4d | `ssflwbox.scr` | `multimedia\opengl\scrsave\flwbox`; builds on 32-bit. The ARM64 file was the Direct3D program of the same name; the OpenGL one is built again, nothing unresolved. Not on the card yet. | built |
| 4e | pibginfo | Moved (2026-12-15): `nt4ports/pibginfo` (pushed, b3fa984) with `arm64/build.sh`; `apps/pibginfo` is gone here; `build/make-xpapps.sh` (32-bit) and `tools/a64txt/mkdisk.sh` (ARM64) take it from the clone `NT4PORTS` of build/local.conf names. The ARM64 program builds (15 KB) and goes into the setup source as `system32\pibginfo.exe`; not run on ARM64, and the 32-bit script is not run since the change. | built |
| 8 | Sysprep (user, 2026-12-15: to ship prepared images) | Source is in the XP tree, `base\ntsetup\opktools`: `sysprep.exe`, `setupcl.exe` (the new SIDs at the next start), `factory.exe`, with `opklib`/`syslib`; mini-setup is part of syssetup. Build, run `sysprep -reseal -mini` on an installed system in QEMU, show that the next start runs mini-setup (asking for name and product key) and reaches the desktop. A prepared image must not hold the build's product key: check that. `sysprep.exe` and `setupcl.exe` build (the x86-only `cleandrm.lib` left out on ARM). In QEMU: `sysprep -reseal -mini` runs, shuts down, and the next start shows mini-setup's first page. Open: "Your grace period limit has been reached and will not be reset" is shown on the way (there is no activation in the port: the message should not come); mini-setup not walked to its end (the product key page); factory mode is not wanted (user, 2026-12-15): `factory.exe` is not built and Sysprep's `-factory` is to be refused with a message; an answer file (`sysprep.inf`) with the product key filled in so that mini-setup does not ask (made by the build without printing the key; left out of an image meant for others); the drivers of every board in the image so that mini-setup's device detection installs them without a question; neither file is on the card yet. | qemu (part) |

## Build 2: other processors' programs, IME, codecs

| # | Item | What it takes | State |
|---|---|---|---|
| 5a | x86 programs | XP's own WOW64 (`base\wow64`: wow64.dll, wow64win.dll, the generated thunks, wow64cpu's interface), the kernel's side of it (32-bit PEB/TEB, image mapping, the 32-bit ntdll), `SysWOW64` filled with the x86 DLLs of the XP CD, and Box64's `wowbox64.dll` as the processor (approved 2026-12-10). **Now** (user, 2026-12-15: "let's do x86 32bit programs right now"). | started |
| 3 | Ethernet on the Pi 4 | Shared memory a network driver asks for cached is still cached (GAPS.md); fix in the HAL/NDIS path, then the user's board. Wi-Fi works on the board (user, 2026-12-15). Moved to build 2 (user, 2026-12-15), with the Ethernet of the Pi 3B (behind USB). | todo |
| 7a | `cscript.exe` / `wscript.exe` | No source in the XP, 2003 or W2K trees found so far (search NT4 too); else Wine's `programs\wscript` and `cscript` on the script engines already in. Moved to build 2 (user, 2026-12-15). | todo |
| 4a | Japanese IME | mzimeja (`pixp-build/mzimeja`) and imepad for ARM64, as on 32-bit. Builds for ARM64 with nothing unresolved (`mzimeja.ime`, `imepad.exe`, `ime_setup32.exe`, `dict_compile.exe`); it needed the static C run-time of the SDK for ARM64 (`build/get-ucrt-arm64.sh`, downloaded with the user's word 2026-12-15). Not on the card, not run. | built |
| 4b | FFmpeg codecs | FFmpeg (LGPL build) for ARM64, then `mpgcodec.ax`. `ffmpeg.lib` and `mpgcodec.ax` build for ARM64 with nothing unresolved. Not on the card, no file played. | built |

### x86 programs on ARM64: the stages (started 2026-12-15)

The 32-bit port has this already as arm!32 (ARM32.md): Box86 behind `arm32.dll`, system calls passed on by
number because x86 and 32-bit ARM lay their structures out alike. ARM64 cannot pass them on: pointers are
twice as wide. It takes XP's real WOW64, which the tree has for IA64 and AMD64 with the tools that generate
its thunks, and an x86 processor behind its `Cpu*` interface.

Where it stands: an x86 program started on the ARM64 guest is refused with "Attempt to access invalid
address" (CreateProcess; the kernel's own WOW64 paths are compiled, being under `_WIN64`, but were never
run). `base\wow64\wow64` does not compile for ARM64 yet (7 of its sources: the kernel headers it takes,
and `nt32.h`, which the thunk tools generate); `whnt32` and `cpu` stop in pass 0 (the tools).

| Stage | What | State |
|---|---|---|
| W0 | **First x86 program ran, 2026-12-16** (QEMU virt guest, MP kernel): `x86t.exe`, a console program for x86 that imports ntdll.dll alone, was started from the Run dialog, ran under Box64 behind XP's wow64.dll with the x86 `ntdll.dll` and `kernel32.dll` the tree builds (`wow6432`), made its system calls through the generated thunks and wrote `C:\\x86ok.txt`. What it took, in order: (1) XP's WOW64 takes the pages of the machine for 8 KB (IA64) and an x86 image for "unformatted": `NATIVE_PAGE_SIZE` 4 KB in `ldrrsrc.c` and ntdll's `ldrp.h` (CreateProcess read the image's resources at the wrong place: "Only part of a ReadProcessMemory..."); (2) wow64.dll keeps the entry points of the 64-bit kernel32 in 32 bits and wants it mapped at its base: kept whole (`Kernel32Exports64Full`, `Wow64pLookupEntryPoint64`), and no address-space holes for the 64-bit DLLs (`init.c`); (3) the kernel lets user mode read the timer's counter and frequency (CNTKCTL_EL1: Box64 reads CNTFRQ_EL0, STATUS_PRIVILEGED_INSTRUCTION before); (4) the address space of an x86 process: reserved from 2 GB to 4 GB only, free above for the ARM64 DLLs at their own bases and for Box64's code cache, and a range the system chooses stays below 2 GB (`procsup.c`, `vadtree.c`, `addrsup.c`; the special place for ntdll.dll is gone); (5) the processor DLL: the x86 stack pointer from the stack wow64.dll made, the selectors of WOW64 (CS 23: Box64 took 1B for 64-bit code), its own memory asked for above 4 GB (`overlay/src/os/os_wine.c`). The x86 build: `ntdll.dll` and `kernel32.dll` link with nothing unresolved (the kernel-mode C run-time `libcntpr`, `exsup`, `etwclnt`, `rsa32`, `conlibk`, `nlslib`, `winlza` built for x86; three string sources the XP tree lacks from NT 4.0; `-arch:IA32`; the import library of the link itself). Next: user32, gdi32 and the rest of the list in W6, the x86 common controls assembly (x86 Notepad stops at its manifest), a console program on kernel32, then a window. | first run |
| W1 | The kernel makes a process of an x86 image. **2026-12-16:** "Attempt to access invalid address" found and fixed: for an x86 image the memory manager reserves everything from 2 GB up, and the 64-bit ntdll.dll of this port is based above 4 GB (the machines XP had WOW64 for kept it below 2 GB), so PspMapSystemDll had no place for it. The reservation is now made around the system DLL (`kernel/mm/procsup.c`, `kernel/ps/psinit.c`). In QEMU the process is created now, and CreateProcess stops one step later with "Only part of a ReadProcessMemory or WriteProcessMemory request was completed": LdrFindCreateProcessManifest (kernel32 looking for a manifest in the new process's image) cannot read the resource directory of the image in the new process (NtReadVirtualMemory, STATUS_PARTIAL_COPY). Next: where the kernel mapped the x86 image and what its PEB says (gdb: the process's VADs). How to trace: scratchpad `sx.py` logs failing system calls by process at KiSystemServiceExit. | started |
| W2 | The thunk tools as host tools (`base\\wow64\\tools`: sortpp, genthnk, gennt32t, idlclean, ppm2pps) and what they generate. **Done 2026-12-16 (built, not run):** the tools are built with the 32-bit port's XP build and run by `build/nmk.awk`/`xpnmk.sh` (`nmk_btool`, `nmk_genthnk`); `base\\wow64\\cgen` preprocesses Windows' headers as x86 inside the ARM64 build (an ARM64 branch in its makefile.inc: `_ARM64_` to `_X86_`, `/Zc:wchar_t-`) and makes the database (`winincs.ppm`, 8.5 MB) and `nt32.h`; `whnt32.lib` (297 system services, 125,000 generated lines), `whbase.lib`, `csrbase.lib`, `csrnls.lib`, `regremap.lib` build with nothing failing. Found on the way: nmk.awk did not expand a macro rewritten step by step (`X=$(X:a=b)`), gennt32t needed the C++ stream library of a compiler of 2002 (now a few lines of its own), sortpp knows no `wchar_t` type. | built |
| W3 | `wow64.dll` for ARM64. **2026-12-16 (built, not run):** every source compiles; the ARM64 parts are written (`ported/base/wow64/wow64/arm64`: the 64-bit context of a 32-bit thread by BaseInitializeContext's registers, the debugger notification, the stack switch of a thread that ends; Wow64PrepareForException has nothing to do where the x86 code runs on the 64-bit stack). It links with one thing missing: the `Cpu*` functions of the processor module (W4). To do: the 64-bit loader of ntdll hands an x86 process to it (run it). | built, needs W4 |
| W4 | The processor: Box64 (approved 2026-12-10) behind `wow64cpu.dll`. **2026-12-16 (built, not run):** `build/make-wow64cpu.sh` compiles Box64 (pixp-src/box64, commit in `ported/base/wow64/box64/gen/UPSTREAM`; its own list for its Windows module, 277 objects: interpreter, the translator's passes four times, its small C run-time) with clang for aarch64-windows-msvc against the headers of the port's own tree, with a few empty POSIX headers (`posix/`), name-case bridges (`case/`), five changed files (`overlay/`) and the port's side `glue.c` (XP's `Cpu*` interface in place of Wine's `BTCpu*`; system calls by `call fs:[0C0h]` to a page with `int 2Eh` below 4 GB) and `rt.c`; lld-link makes `wow64cpu.dll` (4.9 MB) on ntdll.dll and wow64.dll alone. With it `wow64.dll` and `wow64win.dll` link with nothing unresolved. Not handled yet: the context of a thread stopped inside the simulation, processor features from the kernel, the system call entry of the CD's own ntdll (`sysenter` by the shared page) if W6 goes that way. | built |
| W5 | The window manager's thunks (`windows\\core\\wow64win`). **2026-12-16 (built, not run):** its own header database, `whwin32.lib`, `whcon.lib`, `csruser.lib`, `conlibk.lib` and `wow64win.dll` build for ARM64 with nothing unresolved. To do: callbacks and the console at run time. First sight: x86 Notepad. | built |
| W6 | The x86 side of the system: `SysWOW64`, file and registry redirection, CreateProcess both ways, setup. XP's WOW64 does not run the x86 DLLs of the x86 CD as they are: it has its own builds of about a dozen (`wow6432` directories of the tree: ntdll, kernel32, user32, gdi32, imm32, lpk, rpcrt4, secur32, comctl32 v6, the keyboard layouts), compiled for x86 with `BUILD_WOW6432`, which talk to the 64-bit csrss and LSA through wow64.dll. **The user chose to build them from the tree (2026-12-16).** Done that night: `build/get-msvc-x86.sh` fetched the x86 compiler and MASM of the same Visual C++; a third mirror, `pixp-build/work86/RASPI` (obj on BigDisk/pixp-build86), is an x86 build (`arch.sh`, `msvc.sh`: PIXP_ARCH=x86, the tree's own i386 makefile settings, `ml` for the .asm sources, the calling convention of i386mk.inc). `base/ntos/rtl/wow6432` builds (82 sources, rtl.lib). `base/ntdll/wow6432`: 34 sources compile; open: `emf386.asm` ("segment attributes cannot change: Alignment" from the assembler of today), sources the first pass did not make (the system call stubs of gensrv), then the link. After ntdll: kernel32, user32, gdi32 and the rest of the list; the other x86 DLLs from the CD. | started |
| W7 | COM between x86 and ARM64 processes, installers, what programs turn up. | todo |

## Build 3: the larger XP components, and what the boards turned up

| # | Item | What it takes | State |
|---|---|---|---|
| 7c | Help and Support Center | Source is in the tree (`admin\pchealth\helpctr`); the help database and content come from the CD. | todo |
| 7e | WMI provider host | `admin\wmi\wbem`: find what `wmiprvse.exe` lacks; several providers are built already. | todo |
| – | Fixes from the board tests of builds 1 and 2 | | todo |

## Scoping and recommendations (the user asked)

### 5. x86, x64 and 32-bit ARM programs

One WOW64 serves every 32-bit guest: wow64.dll and wow64win.dll convert system calls, and the processor
is a separate DLL chosen by the machine type of the program. What each guest needs of its own is a
processor DLL and a directory of system DLLs built for it (Windows 10 on ARM64 did the same: SysWOW64
for x86, SysArm32 for ARM).

- **x86: yes, first.** Almost all software of XP's time. System DLLs come from the XP CD, the processor
  from Box64. Unknown until tried: which ntdll functions `wowbox64.dll` imports that XP lacks.
- **32-bit ARM: possible, second, smaller audience.** No translator; the processor DLL switches to
  AArch32. Costs kernel work (traps, system calls and context of a 32-bit thread) and a second set of
  system DLLs (the 32-bit port's own). It would run the 32-bit port's programs unchanged. Limits: the
  Pi 4 and Pi 5 cores can do it; Apple processors cannot, so it would not work under UTM on a Mac. The
  PiNT programs are already rebuilt for ARM64, which takes away much of the reason.
  Recommendation: after x86 works, and only if the user wants it.
- **x64: recommended against for now.** It is not a WOW case: a 64-bit guest in a 64-bit system. To my
  knowledge Box64's Windows DLL covers 32-bit x86 only, and FEX's x64 mode needs the whole system built
  as ARM64EC (to be checked against the current sources before this is final). The other route, x64
  system DLLs with a pass-through call layer, needs XP's user mode built for AMD64, a third port. XP
  for x64 came in 2005 on the 2003 kernel; there is little x64 software for this system.

### 7. The larger components

| Component | Source | Recommendation |
|---|---|---|
| cscript / wscript | Not in the trees; Wine has both | Build 1 (small; the engines are in). |
| Help and Support Center | XP tree | Build 3. Large (its own shell, database, services) but it is what F1 and "Help and Support" open. |
| WMI provider host | XP tree | Build 3; needed by System Information, some MMC snap-ins and scripts. |
| MSDTC | Not in the XP tree (COM+ is absent from it); Wine has only a stub of `xolehlp` | Leave out, log in GAPS.md. Nothing on the card uses distributed transactions. |
| The Extended view of services.msc (what the user took for an MDAC matter, 2026-12-15) | no MDAC in it | Found and mostly fixed the same day, in QEMU: (1) `stdole2.tlb` and `stdole32.tlb` were on no card (the CD's lists had them under code): in the ARM64 source now; (2) the page declares `function document.onselectstart()`, a form of JScript the script engine (Wine's jscript) did not parse, so none of its script ran: added (`third_party/wine/dlls/jscript`, parser regenerated for both ports); (3) the value of an expression procedure is returned. The list, the selection, the description and the links work. **Open:** the blue header is far too tall: the `expression()` values of the page's style sheet are not applied. Both ports need all of it; the 32-bit build has none yet. |
| MDAC itself | not in any tree | Still the question of what needs it. Scripts asking for `ADODB.Connection` get "can't create object"; so do `Scripting.FileSystemObject` and `WScript.Shell` (no scrrun.dll, no wshom.ocx: with cscript/wscript in build 2, Wine has both), `InternetExplorer.Application` and `MMC20.Application` (local servers: not looked at), and `Shell.Application`'s `Windows()` faults (c0000005). For ADO, OLE DB and ODBC without Jet, Wine's msado15, oledb32 and odbc32 are the only source: to be weighed once something on the card asks for them. |
| MDAC (ADO, OLE DB, ODBC, Jet), the earlier note | Not in the trees; Wine has ODBC, a partial oledb32 and msado15, no Jet | Stays deferred (user, earlier). Without Jet it opens no .mdb; x86 programs can bring their own x86 MDAC once 5a works. |
| Microsoft Agent | No source anywhere | Leave out on ARM64. The x86 files from the CD may run under 5a for x86 programs. |

## Board tests (the user, 2026-12-15)

card15 installed on the Pi 4 first; the same card then moved to the Pi Zero 2 W, the Pi 3A+ and the Pi 3B.
Per board: the firmware's "Processor clock" line, whether the desktop is reached, devices with a yellow mark.

### card15 on the boards (the user, 2026-12-15)

| Board | Report | What was done |
|---|---|---|
| Pi 4 | Installs. "Processor clock: 1500 MHz (was 600 MHz)": the system had run at 600 MHz. The line passes too fast. | The rate is on the firmware's menu screen now (fix 3). |
| Pi 4 | No sound, all drivers started. | bcmsound gave the DMA engine the physical address of its ring; the engine is on the VideoCore's bus and needs the alias at 0xC0000000 (the 32-bit HAL adds it, the ARM64 HAL does not). Added in the driver (fix 3). **Not confirmed on the board.** The user, later that day: the Pi Zero 2 W (1000 MHz), the 3A+ (1400 MHz) and the 3B (1200 MHz) work with fix 3, sound and keyboard; **the Pi 4 is still silent over HDMI**. Its HDMI audio is another path of the driver (the VC5 blocks, the audio clock from the firmware). Needs the driver's log from the board: `debug_sound=1` in config.txt, then `SOUND.LOG` of the card's first partition. |
| Pi 4 | "Standard floppy disk controller" with a yellow mark; an unknown device. | The floppy: the kernel's firmware mapper turned any `DiskController` of the configuration tree into *PNP0700. It reports none on the ARM ports now (`kernel/io/pnpmgr/mapper.c`); with the relinked kernel the device is gone from the list in QEMU. **In the next card, not in fix 3.** The unknown device: `devdiag.cmd` (fix 3) collects it. |
| Pi Zero 2 W | Starts; no USB keyboard or mouse. | bcmusb's buffer for the older USB controller had the same wrong address as the sound's. Added in the driver (fix 3); works in QEMU as before. **Not confirmed on the board.** |
| Pi 3B | 1200 MHz; no keyboard. | The same. |
| Pi 3A+ | The clock line could not be read. | On the menu screen with fix 3. |

More from the Pi 4 the same day (the installed card15):

| Report | What is known | State |
|---|---|---|
| FileZilla: "the application configuration is incorrect" | Its manifest names itself and the common controls as `X86`; the assemblies of ARM64 are `arm64` (the 32-bit port names its own `x86`, so it never showed there). `build/get-extras64.sh` rewrites the manifests of every program before it builds (the program arm64, what it depends on `*`); FileZilla, Notepad++ and CoolPlayer had one. FileZilla and CoolPlayer start in QEMU with the rebuilt programs (in fix 3). Notepad++ ended at once with an access violation: its call into Scintilla's direct function passed the parameters as `int` (and three window words were stored through `long`). Fixed in the patch of nt4ports (8ce217a); it opens a file in QEMU. In fix 3. | qemu |
| The script of fix 3 did not find `:put` | My edit of the script cut its middle out. Rewritten, and run in the XP guest before it was sent again. | done |
| Volume Shadow Copy errors in the event log (CoCreateInstance 0x80040154, WRTWRTIC 2113 and 2078) | `vssvc.exe` is not built (and of COM+ `catsrv.dll` and `clbcatq.dll` are not): a writer that starts finds no coordinator. Find the source (`drivers\storage\volsnap\vss`), build it, or keep the writers from starting. | todo |
| Windows File Protection: "An internal certificate chaining error" for IASNT4.CAT | A catalog of the CD on the card that the port's test root does not sign. Leave it off the card or sign it with the others. | todo |
| The properties of the FTP site (IIS console) close the dialog | Not looked at. | todo |
| Memory use went to about 660 MB for a moment | Not looked at; which process is not known. | todo |

The Pi 4 with fix 3 (the user, 2026-12-15, evening; `DEVDIAG-1.TXT` attached):

| Report | What is known | State |
|---|---|---|
| The Extended view of Services still empty | Windows File Protection put the old jscript.dll back: the fix brought no catalog for its files (the rule of 2026-12-02 for update zips, not followed), and the setup files on the card are a source it restores from without asking. The same had happened on the test disk, unnoticed. Fix 3 now has `pixpfix3.cat`, adds it with pixpcat, and copies the files to the card's setup folder and the cache first; in QEMU the new file stays and the view works after the script. | qemu |
| `debug_sound=1` writes no SOUND.LOG | bcmsound looks for config.txt on `\ArcName\scsi(0)disk(0)rdisk(0)partition(1)`, the 32-bit firmware's name of the card; the ARM64 loader names it `multi(0)`. With Windows on a second partition the driver read neither `debug_sound` nor `sound_output` on ARM64. It tries both names now (in fix 3). bcmwlan has the same name for config.txt and its log: not changed (the wireless adapter works on the user's board; to be looked at). | built |
| A sound of under a second takes 3 to 4 seconds; nothing over HDMI | Not explained. The log, once it is written, says which output the driver chose and the clocks it found. | needs the board |
| The unknown device | `ROOT\ARC_HAL\0000`, the HAL's own device (hardware ID `arm64_acpi_up`): it runs, but has no name and the class "Unknown". Needs a name and a class from an INF. | todo |
| The Remote Desktop faults | Not seen again by the user: kept in the list, not worked on. | parked |

Later reports (the user, 2026-12-15, night):

| Report | What is known | State |
|---|---|---|
| Pi 4: SOUND.LOG says "HDMI: HSM clock 0 Hz", "Setting AUTO: output jack" | The driver gave HDMI up at its first question to the VideoCore and played on the jack. Its mailbox call took the first answer in the mailbox for its own; it empties the mailbox first and waits for the answer that names its buffer now (as bcmemmc), and on a BCM2711 a rate of zero no longer ends HDMI (the audio clock is fixed there). `pi4-test/pixp64-pi4-fix4.zip`. The user: with fix 4 the sounds of Windows play over HDMI. | board |
| Pi 4 with fix 4: Windows' sounds play over HDMI; Chocolate Doom and Quake are "super choppy" | The sound library the driver is built on (soundlib of the tree) sized its buffer for 16 completions a second: a program's writes came back every 62 ms, and the games of SDL keep 46 ms (Doom) or 92 ms (Quake) queued. An eighth of a second became a thirty-second. `wavtest` (pixp-apps64/src/wavtest) plays as SDL does and logs the pacing: in QEMU's Pi 3B the buffers that came back in a burst went from 104 of 215 to 25 (44100 Hz) and from 26 of 107 to 1 (11025 Hz); QEMU's output runs twice too fast, so its times say little. `pi4-test/pixp64-pi4-fix5.zip` with the test. Shared with the 32-bit port, not built there. | built, needs the board **Fix 5 on the Pi 4 (the user, wavtest.log): three formats paced right; at 44100 Hz with buffers of 23 ms, 52 of 215 late and 43 ms at worst; and the sounds of Windows now broke up a little.** Both from the engine reading 21 ms at a time against halves of 16 ms: a reading could run into a half not filled again. The ring's halves are 512 frames (10.7 ms) now: in QEMU no buffer comes back in a burst in any of the four formats. `pixp64-pi4-fix6.zip`. | built, needs the board |
| The boards run hot when idle; the firmware shows its temperature warning; a Pi 3B "almost burning" after hours of doing nothing | **Fixed 2026-12-16 (QEMU):** the multiprocessor kernel's idle routine (`PopIdle0`) spins with interrupts enabled until the HAL's idle handlers promote the processor to a halting state, and none did (the power manager takes no single handler on one processor, and the HAL's registration was not seen to arrive). On ARM it now halts the processor itself, as the uniprocessor kernel does (`kernel/po/pidle.c`). The emulated Pi 3B idles at 10-19 % of a host CPU where it took 100 %, reaches the desktop in 136 s (was over 300); the emulated Pi 4 in 62 s. On card16. To see on a board: the temperature. After that: lowering the clock rate with the load, which the user asked for (not started). | card16, needs the board |
| Fix 6 on the Pi 4 (the user): Windows' sounds right; wavtest's log clean in all four formats, yet its second tone (44100 Hz, buffers of 23 ms: Doom's format) heard in pieces; Doom "mostly fine" with its music half a second behind; Quake "very wrong" | Three things. (1) The driver: buffers came back on time, but with 46 ms queued the output still ran dry between two of them; the ring's halves are 256 frames (5.3 ms) and soundlib's 7.8 ms now. The time of a half had overflowed an int all along; at 256 frames it came out negative and the timer of the silent output hung the system (a machine with no HDMI and no jack: the emulator); computed in 64 bits, and the silent output now keeps time by the clock (wavtest in QEMU: the totals are the nominal ones, 0 late, 0 in a burst). (2) Quake: SDL Quake gave its mixer the 512 frames of one SDL callback for its whole buffer and mixed a tenth of a second ahead into it from two threads; it has a ring of its own now (pixpports, branch arm64). (3) SDL took DirectSound first, which on this port is dsound.dll's emulation over the same wave device; the wave output is first now. Doom's music is its OPL synthesizer in the same stream: it slows when the stream breaks up, so it should follow. | card16, needs the board |
| Ethernet (Pi 4) works when the cable is in at the start, not when it is plugged in later | Read again 2026-12-16: bcmeth does look at the link each second and reports a change to NDIS (the media connect and disconnect indications), so the fault is below that, in what the PHY says after a start without a cable. The QEMU the rig has does not emulate the Pi 4's Ethernet ("NIC ... not created"), so it cannot be seen here. To ask of the board: do the lights of the jack come on when the cable goes in after the start, and does `ipconfig` show "Media disconnected"? | open, needs the board |
| The firmware's menu has "Start Windows" only after an installation; its countdown of 5 seconds cannot be set | **Done 2026-12-16:** "Windows XP Setup" is a choice of the menu for good (the setup loader of the card's `\\arm64`), the Recovery Console starts by the ARM64 path (it named `arm\\setupldr`), and `boot_countdown=N` of config.txt sets the seconds. Seen in QEMU (the menu); the Setup choice itself not started from an installed card yet. | card16 |
| The catalog step of an update takes long on a board | 46 seconds in QEMU for a second catalog; minutes on a card. The script of fix 4 says so before it starts. | noted |

A first attempt put the alias into the HAL (as the 32-bit HAL has it): the SD miniport under the 64-bit
scsiport then stopped the system (0x2E in ScsiPortMoveMemory); taken back, cause not found.

## Later: the 32-bit ARM port (user: later this week, not in these builds)

Logged as they come up; known today:

- netsh, convert, logman/relog, the telnet server, gdiplus, the WDM audio stack, XP's USB stack
  (built on ARM64, never rebuilt for 32-bit).
- The kernel and driver link change for INITCONST/PAGECONST (the Remote Desktop stop).
- rdpdd field flags; IIS service start type and the log end search; `xpsp1res.dll` link rule.
- HAL: "It is now safe to turn off your computer" (source only).
- The programs and Start menu groups of card14; the card sized to its content.
- `stdole2.tlb` and `stdole32.tlb` on the card; the jscript changes (the Extended view of services.msc).
- `build/make-xpapps.sh` takes PiBGInfo from nt4ports: the 32-bit mirror needs `NT4PORTS` (its build/local.conf).
- Whatever of builds 1 to 3 is shared code.
