# PiXPSP1 - Windows XP SP1 on the Raspberry Pi

Windows XP SP1 (NT 5.1, build 2600) ported to 32-bit ARM (ARMv7-A) on the Raspberry Pi 2, 3 and 4, on PINT's ARC
firmware. It is PINT's sibling: PINT is NT 3.5 and NT 4.0, this is NT 5.1.

`arcfw`, `drivers`, `build`, `tools` and `sdcard` began as PINT's (`1381-danifunker` a9dab85).

## Where things are

| Place | What |
|---|---|
| `GAPS.md` | the running log: what was found, done and left, by date. The newest state is at its end |
| `MISSING-COMPONENTS.md` | what XP has that a card does not: left out on purpose, no source, not built yet |
| `ARM32.md`, `ARM64.md` | the two ports (ARM64: Raspberry Pi 4 and 5, QEMU/UTM, VMware Fusion) |
| `ARCH-CASES.md` | every place the code had to tell the processor apart |
| `GPL-COMPONENTS.txt`, `licenses/` | what on a card is GPL or LGPL and where its source is |
| `docs/` | plans, sweeps, reviews and port notes (`PLAN-ARM64.md`, `MESA-PORT.md`, `WINE-PARITY.md`, ...); `docs/history/` what is no longer current |
| `build/` | the build: `build/pixp.sh --platform arm\|arm64 STAGE...`, `build/make-card.sh`; [`build/README.md`](build/README.md) is the map of its scripts |
| `tools/` | programs the build calls and ones run by hand ([`tools/README.md`](tools/README.md)) |
| `scripts/` | the working loop around the build: patch cycle, emulator rigs, debugging ([`scripts/README.md`](scripts/README.md)) |
| `kernel/`, `hal/`, `boot/`, `arcfw/`, `drivers/`, `ported/` | the port itself: its own files, and edit scripts (`.ntdiff`) over the source trees, never the trees' files |
| `third_party/` | Wine, Mesa, FFmpeg, Box86/Box64 as the port uses them |
| `apps/`, `sdk/`, `sign/`, `sdcard/` | the bundled programs' recipes, the SDK for outside programs, driver signing, what goes on a card beside Windows |
| `clanker/docs/` | an assistant's working notes on the port |

Other documents name these by file name alone, as they did when all were at the top: `PLAN-ARM64.md` is
`docs/PLAN-ARM64.md`.

## Status (2026-11-30)

XP's own setup installs from the card to the desktop, in QEMU and on a Raspberry Pi 3A+: text setup, the GUI
setup wizard, the Welcome screen, Explorer, the network (Ethernet in QEMU, the wireless adapter on the board),
Remote Desktop into the machine, four processors. `GAPS.md` is the running log of what was found and done;
the three lists here are the summary. The sections further down were written as the plan and some of them
are older than this one: where they differ, this one is right.

### Taken from other projects

Everything is compiled for ARM from source; no x86 code of the XP CD is on the card.

| From | What |
|---|---|
| The Windows XP SP1 source tree | The system: kernel, executive, win32k, the shell, setup, the services, the networking stack, IIS, and the C run-time DLL (`msvcrt.dll`, `base\crts`). |
| The Windows Server 2003 tree | The Remote Desktop stack (`termsrv`: the server's drivers, the clipboard, the client), which XP's tree lacks. |
| The Windows 2000 tree | `winlogon.exe` (brought in line with XP's binary: the Welcome screen, sessions), Winsock's provider (`mswsock`, `msafd`), `msxml.dll`. |
| The NT 4.0 tree | `winhlp32`, `ntbackup`, `crtdll`, `ftsrch`; the base of two files of the executive that no NT 5 tree has (`ex\exinit.c`, `ex\systime.c`); the static C run-time libraries. |
| PINT (https://github.com/tenox7/PINT), NT 4.0 on the Pi | The ARC firmware, the HAL it grew from, the drivers of the board (SD card, Ethernet, wireless, USB with keyboard, mouse and Ethernet, video, sound), the ARM parts of the C run-time, `tools/ntdiff.pl` and the shape of the build. |
| Wine (LGPL; `third_party/wine`, each module named there with its reason) | `oleaut32`, `cabinet`, Uniscribe (`usp10`, under XP's own `lpk.dll`), `jscript`, `vbscript`, `msxml2`/`msxml3`, the RSA provider `rsaenh` (with libtomcrypt). Used only where no Microsoft tree has source. |
| Visual C++ 6.0 | The source of MFC 4.2 (`mfc42.dll`, `mfc42u.dll`). |
| The XP SP1 CD | Data only: INFs, fonts, code page tables, help, sounds, bitmaps, the type libraries inside its programs, the content of IIS (`IIS6.CAB`, written again without the two cabinets of code it holds). |
| MZ-IME (https://github.com/katahiromz/mzimeja) | The Japanese input method, built for ARM. |
| The repositories of `apps/` | The programs for NT 4.0 on ARM in `\NT4APPS` (see "Apps and games"). |
| Written for the port | `rsa32` (MD4, MD5, SHA-1, RC4, DES, 3DES, RC2, AES, RSA: the tree has it as x86 libraries only), route, arp, nslookup, ftp and the other TCP/IP tools the tree lacks, the ARM kernel and HAL code, the replacement of the activation DLL, the build and card tools. |

### Missing (work that is open)

- **mshtml** (the HTML engine): User Accounts in Control Panel does not open, nor other pages built on it;
  the out-of-box experience (OOBE) also lacks a source file no tree has.
- **Sound** through XP's WDM audio stack (the board's driver is PINT's, of the NT 4.0 kind). Next on the list.
- **DirectX**, in software since 2026-11-30 (emulator; no board has run it): DirectDraw over the port's own
  software layer (the HEL, which no tree has), Direct3D 6/7 on the RGB rasterizer, Direct3D 8 on the reference
  rasterizer, display modes at 16 and 32 bits, `dxdiag`. *Missing*: any use of the VideoCore (no Direct3D
  HAL, no overlays; DirectDraw draws through GDI), `opengl32.dll`, DirectPlay 4, D3DX beyond the five
  functions dxdiag calls.
- **Video playback**: DirectShow (`quartz.dll`, whose link project no tree has: the port's) plays AVI
  (uncompressed, Microsoft RLE; Video 1 and MJPEG untried), and Media Player 5.1 (`mplay32`) plays AVI
  through MCI. MPEG-1 video and MPEG audio decode through FFmpeg's libavcodec (LGPL, `third_party/ffmpeg`)
  behind the port's `mpgcodec.ax`. *Missing, in no tree*: the QuickTime parser, an MPEG-2 splitter, Media
  Player 6.4 and 8 (x86 binaries). Sound is untried (none in the emulator).
- **USB devices** beyond keyboard, mouse and Ethernet: no storage (a USB stick does nothing) and no other class;
  the plan is for `bcmusb` to hand devices to XP's own class drivers.
- **IIS**: the FTP server, the common part and the management console are there since 2026-11-29; the Web
  service itself (`w3svc.dll`, ASP) and SMTP still have unresolved names.
- **NTFS**: text setup formats a second partition with it and Windows installs and runs there (the card's
  first partition stays FAT32, which the Pi starts from).
- **exFAT** (XP SP1 has none; `exfat.sys` is the port's own driver, loaded when a volume has an exFAT boot
  sector). Volumes are **read and written**: files of any size, long and Unicode names, creating, deleting,
  renaming and moving, attributes and times, the label, removal while mounted. What it does not do:
  - **no `format`**: an exFAT volume has to be formatted on another computer (Windows, macOS, Linux's
    `mkfs.exfat`); `format` says so;
  - **no `chkdsk`**, at the prompt or at start-up: nothing here repairs an exFAT volume. A volume that was
    not removed cleanly stays marked dirty until another computer checks it; it is still mounted and used;
  - **TexFAT** volumes (the transaction-safe variant of Windows CE devices, with two FATs; no desktop
    system makes them) are mounted to be read only, by their active FAT; not tried, for want of one;
  - no opportunistic locks, no defragmenter requests, no file IDs; Windows cannot be installed on it or
    started from it (the card's first partition is FAT32, a system partition FAT32 or NTFS).
  Tried in the emulator only so far, against volumes made and checked by Linux (GAPS.md, "exFAT").
- **Crash dumps**: the driver side is PINT's; not tried under XP, and `savedump.exe` does not link yet.
- **Programs built with unresolved names** and so not on the card (some 50: Dr. Watson, the NetWare
  client, the Connection Manager, others): `SETUP-GAPS.txt` and
  `GAPS.md` list them.
- **IPsec's IKE**: IPSEC Services runs (policy and filters) on the port's own module in place of
  Microsoft's `oakley`, which is in no tree; it does not negotiate keys.
- **Not confirmed on a board**: the idle processors' halt, the time of a shutdown (about a minute on a black
  screen on a Pi 3A+), Pi 3B and Pi 4 since the changes of November.

### Deferred or left out (decisions)

| | |
|---|---|
| Product activation | Out: its servers are gone and its engine is not in any tree. A replacement DLL answers "activated". |
| Windows Update, Automatic Updates, BITS | Out. |
| 16-bit and DOS programs (NTVDM, WOW), 6to4 | Out: x86 only. |
| Optical drives, IEEE 1394 | Out: the boards have neither. |
| Windows Media Player and its codecs; MDAC, Jet, ODBC | Deferred: no source in any tree. |
| The Visual Basic run-times | Deferred: to be written again from their exports and behaviour. |
| Bluetooth | Deferred. |
| HyperTerminal, Phone Dialer, Chat, NetMeeting, Internet Connection Wizard, Flash | Left out. Spider Solitaire (no source anywhere): later. |
| Wireless setup in Windows (Wireless Zero Configuration) | Left out: the network is named in `config.txt`, as on PINT, and XP sees an Ethernet adapter. |
| x86 programs | Optional and later: a separate emulator host, never a part the system needs. |
| East Asian languages | Optional at setup; Japanese input by MZ-IME. |
| PINT's RDP server for the console (ntrdps) | Not bundled: XP has Terminal Services. |

## Layout

As PINT's: the port's own files, and edit scripts (`*.ntdiff`, PINT's `tools/ntdiff.pl`) for the files of the XP tree
it changes. The XP tree itself is not part of this repository.

    arcfw/     PINT's ARC firmware (Pi boot, SD, USB, HDMI console); the loaders boot from it as from an Alpha's ARC
    boot/      osloader and setupldr on ARC (base/boot: the ARC path of lib/, bldr/, setup/), kdcom, bootvid
    hal/       halarm.dll: NT 5's HAL interface (dispatch tables, PnP and power hooks) over PINT's NT 4.0 HAL
    kernel/    base\ntos for ARM: ke, mm, rtl, ex, ps, kd64 (each <comp>\arm\sources, as Alpha's alpha\sources),
               headers (ntos\inc: arm.h, the ARM parts of the others)
    drivers/   PINT's drivers: bcmemmc (SCSI miniport), bcmeth and bcmwlan (NDIS miniports), bcmusb, bcmvideo, bcmsound
    crt/       msvcrt for ARM
    ported/    the edit scripts for the rest of the tree (ntdll, win32k, csrss, services, setup, shell...); tools/
               the build's own: makefile.def and makefile.plt with an ARM machine, armmk.inc; nt4/ for files of the
               NT 4.0 tree
    sdcard/    the system and setup disk images, config.txt, the hives
    build/     the build scripts (PINT's, adapted to XP's sources.inc, dirs and makefile.def)
    tools/     host tools
    third_party/wine/  the files of Wine (LGPL) that stand-in modules are built of: see "Wine" below

## Build

As PINT's: in Docker with Microsoft C for ARM (msvc-arm32), from a mirror of this repository named `RASPI`. The
build tree is laid out like PINT's, and on the development machine it is `BigDisk/pixp-build`:

    pixp-build/XPSP1          -> the XP SP1 tree (src/nt5src/Source/XPSP1/NT), mounted at /work/nt
    pixp-build/nt35           -> PINT's (msvc, the ADK of the ARC DOS shell)
    pixp-build/nt40/private   -> the NT 4.0 tree (the firmware's bases, soundlib, oleaut32...), at /work/private
    pixp-build/nt40/public    -> the NT 4.0 public tree, at /work/public
    pixp-build/work/RASPI     the mirror (rsync of `git ls-files -co --exclude-standard`), with obj/
    pixp-build/work/{nt,private,public}   empty: the containers mount the trees there

The mount points must be real directories: a symlink inside `/work` makes Docker mount the tree at the
symlink's host path, and `realpath` then leaves `/work`. ntdiffs name XP's files `nt/...` and NT 4.0's
`private/...`. Outputs go to BigDisk, not the root disk.

A component of the XP tree is read as XP's own build reads it. `build/srcmacro.sh` takes a `sources`
under `/work/nt` through XP's `makefile.def` and `makefile.plt` (the port's, with an ARM machine), the
port's `armmk.inc`, `project.mk`, the component's `sources`, `sources.inc` and `arm\sources`. It
follows nmake's rules: macros expanded when used, `$(X:a=b)`, `EXIST()`, and full `!IF` expressions.
So `TARGETNAME`, `SOURCES`, `ARM_SOURCES`, the include path (`INCPATH1`) and the defines (`CDEFINES`:
`_WIN32_WINNT=0x0501`, `NT_UP`, `_NTSYSTEM_`...) are the ones XP's build gives. The sources are read
from `obj/xp/tree` (`build/xptree.sh`): the XP tree as links, with the port's versions of its files in
their place, so a header of the tree includes the port's version of its neighbour. Unlike NT 4.0's
sources, XP's are not filtered; their ARM parts are ntdiffs.

    build/make-xplib.sh base/ntos/rtl/up             # a LIBRARY of the XP tree -> obj/xp/lib/<component>/
    build/make-xplib.sh base/boot/kdcom              # an image (HAL, driver, DLL) -> obj/xp/image/, its import
                                                     # library from its .def -> obj/xp/lib/
    ARMSTUB=1 build/make-xplib.sh base/ntos/ke/up    # leaving out the ARM sources the port doesn't have yet
    build/make-ksarm.sh                              # ksarm.h from ke\arm\genarm.c and XP's structures
    build/make-xpkernel.sh up                       # ntoskrnl.exe from the libraries (mp: ntkrnlmp.exe)
    ALLOW_UNRESOLVED=1 build/make-xpkernel.sh       # list what does not resolve yet

Before compiling, `make-xplib.sh` runs the header pass (`build/xpgen.sh`, when the port's headers changed). It
publishes the port's `published` sources and regenerates the public headers with XP's own recipes, into
`obj/xp/gen`, which the view lays over the tree. XP's build tools that the pass needs are built for the image's
ARM Wine from XP's sources, as PINT builds NT 4.0's (`tools/make-tools.sh`): `genlvl` (the debug print filter
of `componentid.tab`), with `munge` (wdm.h) next. ksarm.h goes to `obj/xp/ks`, where XP's ke makefile.inc puts
`ks$(TARGET_DIRECTORY).h` (`public\sdk\inc`).

## Plan

The reference for the processor-specific code is XP's Alpha port (32-bit, RISC, ARC boot): `ke/alpha` (24,000
lines), `mm/alpha`, `ex/alpha`, `ps/alpha`, `lpc/alpha`, `config/alpha`, `po/alpha`, `ntos/inc/alpha.h` and
`public/sdk/inc/ntalpha.h`. PINT's NT 4.0 ARM code is the other half: the same processor work, against older structures.

XP SP1 had already started dropping the Alpha port, and its tree has holes there:

- **`rtl/alpha` and `kd64/alpha` are gone.** `rtl/up/alpha/sources` still lists the unwinder and exception dispatch,
  but the files are not there. Windows 2000's tree has both (`ntos/rtl/alpha`, `ntos/kd64/alpha`), and they are the
  Alpha reference for those parts, next to PINT's ARM rtl.
- **No Alpha in the build.** There is no `alphamk.inc`, and `makefile.plt` sets `ALPHA=0`. `ntos/makefil0` makes
  ntddk.h, wdm.h, nthal.h and ntosp.h from the i386, amd64 and ia64 headers only. The port adds ARM where XP's
  build does: an `ARM` machine in `makefile.plt`/`makefile.def` and `armmk.inc`; `ntarm.w` and `nxarm.w` in
  `base/published` (published as `ntarm.h` and `nxarm.h`, as `ntalpha.w` is); `ntos/inc/arm.h` (XP's `alpha.h`
  layout and tags, PINT's ARM definitions); and ARM branches in `ntdef.w`, `nt.w`, `ntrtl.w`, `ke.h`, `ex.h`,
  `ntos.h`, `ntrtlp.h` and `ntdbg.w`. The public headers are then made again from these sources by XP's own
  recipes (`build/xpgen.sh`: `base/published/makefile.inc` for winnt.h, `ntos/makefil0` for ntddk.h, nthal.h,
  miniport.h, ntifs.h, ntosp.h). Run on the tree's own sources, those recipes reproduce the shipped headers
  exactly, so the generated headers are the tree's plus ARM.
- **No 32-bit Alpha loader.** `base/boot/bldr` has only i386 and ia64, and `base/boot/lib` has amd64, axp64, i386,
  ia64 and a leftover `mips`. Windows 2000's tree has no boot code at all. The ARC model for osloader and setupldr
  is ia64's ARC path in `base/boot`, alongside PINT's NT 4.0 ARM osloader.

Everything up to the desktop is done in QEMU (raspi2b, raspi3b, raspi4b); a real Pi is checked at the marked points.

0. **Headers and build.** ARM sections in the public headers, ksarm.h, PINT's build scripts reading XP's
   `sources.inc`/`dirs`, ARM sources taken from the Alpha lists. Done when ntoskrnl's libraries compile.
   Status: every library of `base\ntos` compiles for ARM, uniprocessor and multiprocessor, from XP's portable
   sources (`build/make-xplib.sh`, with `ARMSTUB=1` for the ARM sources of each `arm\sources` list, which phase 1
   writes from PINT's and Alpha's). Two of ex's sources, `exinit.c` and `systime.c`, are in no tree (Gaps); phase 1
   writes them, once ntoskrnl links. mm's machine header, `mm\arm\miarm.h`, is PINT's (the MIPS R4000 page tables and
   PTE formats PINT's ARM TB code fills from: 4 KB pages, 4 MB page directory entries, the self map at 0xC0000000)
   with NT 5's additions taken from XP's Alpha and x86 headers: session space at 0xDE000000 (where Alpha has it),
   the VAD bitmap page in hyperspace, the zeroing PTEs, the paging file and fault status encodings. XP's own Alpha
   no longer compiled there (its 32-bit headers lack NT 5's fields), so where XP's generic 32-bit code assumes x86's
   PTE bits (owner, large pages, cache bits), ARM takes the 64-bit or Alpha path instead.
1. **Kernel to a console in QEMU.** ke (traps, context switch, IRQL, spinlocks, APCs, callbacks, KPCR/KPRCB), mm
   (ARMv7 page tables with NT 5's session space and system PTEs), rtl (unwinder, exception dispatch), ex, ps, kd64 and
   kdcom.dll, the HAL, bootvid.dll, the ARC osloader. Uniprocessor kernel first. Done when NT 5 starts smss. **Pi.**
   Status: in QEMU the kernel runs through its initialization, phase 0 and phase 1 (the HAL, the
   object manager, the registry, PnP, I/O), mounts the boot volume (phase 2's storage stack), loads
   ntdll.dll and starts smss.exe, which runs and stops the system (STATUS_SYSTEM_PROCESS_TERMINATED)
   because the card has no Windows subsystem yet (csrss, win32k: phase 2). Done in QEMU. The pieces:
   - `OSLOADER.EXE` (`build/make-xposloader.sh`): XP's `base\boot\bldr` and `base\boot\lib` on the
     ARC firmware, which starts it. Its ARM parts are `boot/lib/arm`: PINT's `ntsetup.c` (the
     loader block's ARM part), the console the loader takes from the BIOS on x86 (`armcons.c`),
     and the network boot and boot debugger it does without (`armmach.c`).
   - ntoskrnl.exe with its resources (the bugcheck messages of `nls\bugcodes.mc`, the boot
     screen's bitmaps), hal.dll (`hal/halarm`: PINT's HAL on NT 5's interface, `hal.src`'s ARM
     exports), kdcom.dll, bootvid.dll and XP's fastfat.sys, each built by `build/make-xplib.sh`.
   - The SYSTEM hive (`build/make-xphive.sh`): the one XP's setup starts from, its
     `setupreg.ini` through REGINI as PINT makes its hives, with what text setup then adds:
     HIVESYS.INF of the CD (`tools/inf2reg.pl`) and `build/xphive-setup.reg` (the code pages,
     the HAL's OEM font, the license data the kernel checks).
   - The card (`build/make-xpcard.sh` -> `obj/xp/xp-sd.img`): the firmware, the loader in
     `\os\winnt50`, the system in `\WINDOWS`.

   Every library of `base\ntos` compiles with its ARM sources, uniprocessor and multiprocessor. ke runs
   on NT 5's scheduler: `KiSwapThread` is XP's C, and ARM's `ctxsw.asm` gives it `KiSwapContext`, the
   dispatch interrupt and the idle loop on the protocol of XP's AMD64 kernel (the per-processor queued
   dispatcher and context swap locks, `IdleSwapBlock`), on PINT's frames; the queued spinlocks are AMD64's
   `queuelock.c` with ARM's barriers. mm's `initarm.c` is XP's Alpha one (its 1 GB KSEG0 is the port's) with the
   R4000 cache policy of PINT's and XP's hyperspace (VAD bitmap, working set list, zeroing PTEs). kd64 is IA-64's
   with ARM's registers and AMD64's control space; the debug services take XP's arguments. ex's `exinit.c` and
   `systime.c` are NT 4.0's with XP's additions (Gaps), and the SLIST routines with their fault resume are
   AMD64's on `ldrexd`/`strexd`.
   kdcom.dll is XP's with a PL011 port layer (`boot/kdcom/armkdcom.c`, in place of the 16550 one): UART0 in the
   HAL's fixed device window as COM1, at 48 MHz.
   bootvid.dll keeps XP's 640x480 16 color screen, which the kernel's boot screen draws on, as palette indices
   shown centered and enlarged by a whole factor on the frame buffer the firmware describes in the configuration
   tree (`boot/bootvid/armvid.c`: vga.c's text, scrolling and bitmaps over a shadow screen, a palette change
   redrawing it; bootdata.c's font).
2. **Native and Win32 boot.** ntdll, smss, csrss, kernel32, win32k (with the GDI engine), the storage stack (scsiport
   with bcmemmc, disk, partmgr, mountmgr, ftdisk, fastfat, NTFS), the PnP root enumerator, bcmvideo. A system disk
   made by the build (hives included), as PINT's is, not by setup. Done at winlogon. **Pi.**
   Status: the storage stack runs in QEMU and mounts the card. XP's scsiport, classpnp, disk, partmgr,
   ftdisk (`drivers\storage\newft`), mountmgr, volsnap and wmilib build unchanged; PINT's SD miniport
   (`drivers/bcmemmc`, in the view as `drivers\raspi\bcmemmc`) runs on XP's scsiport as it is. NT 5's
   scsiport takes an adapter of the Internal bus only from Plug and Play, so the HAL is a Plug and Play
   driver as x86's is (`hal/halarm/armpnp.c`): it enumerates the SD controller the firmware describes
   (`ARC\ScsiAdapter`, with the firmware's resources as its boot configuration) and translates the
   interrupts of its devices; `build/xpcard.reg` binds the device to bcmemmc (CriticalDeviceDatabase,
   `PnpInterface`). The HAL gives NT 5's DMA adapters too (`armdma.c`: its adapter object begins with a
   `DMA_ADAPTER`, scatter/gather lists from the runs `IoMapTransfer` gives, no map registers). mm on
   ARM: a free system PTE is zero (as on x86 and Alpha), and memory may be mapped uncached (DMA common
   buffers) as normal noncacheable memory beside its cached KSEG0 mapping.
   ntdll.dll and smss.exe build from XP's sources: ntdll's ARM part is small (`ported/base/ntdll`: the
   loader thunk of PINT, `ldrctx.c` of Alpha's, AMD64's critical sections in C, the system service
   stubs gensrv makes from `ke\arm\services.stb`), over the user mode rtl (`kernel/rtl/user/arm`,
   with the large integer and 64-bit compare and exchange entries ntdll exports); rsa32.lib, a binary
   of x86 in the tree, is the port's own MD5 (`ported/ds/security/rsa32`). mm takes an image of ARM's
   machine as a 32-bit image (`creasect.c`), and ke initializes the idle function (`PoInitializePrcb`).
   The Win32 subsystem builds from XP's sources: win32k.sys (its service table and the stubs of user32 and
   gdi32 from `ported/windows/core/kmode/arm`'s templates, gre with AMD64's C tiler), csrss, csrsrv,
   basesrv, winsrv, kernel32, user32, gdi32, msimg32, powrprof, videoprt (`portarm.c`: no PC video BIOS),
   watchdog and dxapi. A new process's page directory no longer takes its parent's page table window and
   hyperspace (`mm/procsup.c`: on ARM session space and paged pool lie above them), which had smss
   running on the System process's working set list. In QEMU smss now loads win32k and stops with
   STATUS_NO_MEMORY (being debugged). advapi32 (a merged DLL with MIDL stubs) is not built yet.
3. **User mode to the desktop.** lsass, services and svchost, winlogon/msgina, explorer and the shell, the
   multiprocessor kernel. Done at the desktop with SMP. **Pi.**
   Status (2026-11-19, QEMU raspi3b, the disk text setup installs): the system starts to the
   **Welcome screen** of XP (winlogon, lsass, services, msgina; logonui.exe with shgina, DirectUser and
   DirectUI), and the limited account `User` (blank password) logs on from its tile: profile made of
   `Default User`, userinit run, and **Explorer as the shell**: taskbar, Start menu, Recycle Bin (classic
   look: visual styles are not installed). The side by side assemblies are installed by XP's own installer, `sxs.dll`, from an `asms` tree
   the build makes (`build/make-xpasms.sh`): Common-Controls 6.0 and its policy so far, with version
   5.82 in `system32`. GUI setup is not run: `pixpsetup.exe` (`ported/base/ntsetup/pixpsetup`) is the setup command of
   the first boot and does its part (profiles, the registration of `syssetup.inf`'s DLLs, the account,
   the end of setup); `GAPS.md` lists what that leaves out, and everything else known to differ from XP.
   What was missing and how it was filled: the interface compiler of DirectUser, GIDL, written anew
   (`tools/xpgidl.pl`); `msvcp60.dll` built of XP's own run-time sources (`base\crts\crtw32\stdcpp64`, a
   `sources` file of the port); `oleaut32.dll` of Wine (below); XP's additions to winlogon written into
   Windows 2000's (the Welcome screen's status host, the profile server, dispatch table 1.4).
4. **Devices.** bcmeth on NDIS 5.1 with TCP/IP, bcmusb input, bcmsound, bcmwlan. Done when the network and sound work on
   real hardware. **Pi.**
5. **DirectX 8.1.** DirectDraw, DirectSound, DirectInput, DirectMusic, DirectPlay, Direct3D on the software
   rasterizer. **Pi.**
6. **Setup card.** XP's text and GUI setup on ARC, as PINT 4.0's setup card, files expanded, one FAT32 partition.
   Status: text setup reaches its Welcome screen in QEMU (`build/make-xpsetupcard.sh`, `obj/xp/xp-setup-sd.img`).
   The firmware's environment starts `\arm\setupldr` (`build/make-xpsetupldr.sh`: XP's `boot\setup` on ARC,
   with Alpha's ARC HAL detection and IA64's ARC video and SCSI detection, `haldtect.c` and `arcdtect.c`).
   It loads the kernel, the HAL, the SD card's storage stack, bcmvideo, the input class drivers and setupdd.sys,
   and the kernel starts usetup.exe as `\arm\system32\smss.exe`, as XP's media do; setupdd draws on the Pi's
   frame buffer through bcmvideo. TXTSETUP.SIF and LAYOUT.INF are made from XP's `mergedcomponents\setupinfs`
   (`build/make-xptxtsetup.sh`, XP's prodfilt with the port's platform letter `r`): the ntdiffs of
   `txtsetup.inx`, `layout.inx` and `usa\txtsetup.txt` add the Pi's machine, HAL, display, SD card, USB input
   and `\arm`, and leave out the PC's buses and input, and the drivers not yet built (NTFS and ksecdd need
   EFS and the kernel crypto libraries, which are binaries in the tree). `r` counts as a 32-bit platform
   (XP's `@3`), and XP tags its 16-bit support `@3` too, as 64-bit Windows has none: the ntdiffs of
   `layout.inx` and `usa\layout.txt` make those entries x86-only (`@i`): NTVDM, WOW, the DOS kernel and
   programs, the Win16 DLLs and drivers, their VDDs (about 110 files), and 6to4svc.dll. SETUPREG.HIV is setupreg.ini's hive
   with the SD miniport's key (`build/xpsetupreg.reg`). The setup loader always loads `ntkrnlmp.exe`: the
   uniprocessor kernel stands in for it until phase 3. The port's own libraries for what the tree has only as
   binaries: `fdi.lib` (`ported/base/fdi`: tells a cabinet from a file; the card's files are expanded) and,
   in rsa32, MD4, RC4 and DES (with the LAN Manager hash), checked against the standards' test vectors.
   With a USB keyboard (`-device usb-kbd`), setup goes through the license (the CD's EULA.TXT and SETUPP.INI,
   data of the CD), the partition list (the card through bcmemmc) and the file system choice, and starts the
   copy. On the Pi's ARC firmware the card is an MBR disk:
   setupdd takes its system partition from the firmware's SYSTEMPARTITION, as NT 4.0's setup did
   (`sppart3.c`: XP took ARC system partitions from EFI boot entries on GPT disks only). The card is 4 GB
   (sparse). What setup copies (`tools/xpsetupfiles.pl`: 2,571 files on a new install) is on the card when
   the port has it: the CD's data files, expanded (`build/make-xpcddata.sh`: INFs, fonts, help, sounds;
   never its code), and the images built here (`build/build-xplist.sh` builds the components of the 1,444
   code files in bulk, from the list the report makes). XP's MIDL 6.00 is a host tool
   (`build/make-xpmidl.sh`; its driver starts midlc by the Unix spawn of Wine, `tools/midl/xpmidlexec.cxx`),
   and make-xplib compiles the `.idl` of SOURCES and runs a component's `makefil0` in pass 0 (eventlog's
   stubs): the RPC parts of the system build.

   Text setup now runs to its end in QEMU with no error screen ("This portion of Setup has completed
   successfully"), and the installed system boots from its own disk:
   - *What setup copies and the card lacks* stays in the card's TXTSETUP.SIF but marked not to be copied
     (`tools/xpsetupgaps.pl`: codes 3,3; setup looks some files up by name), and is listed with the
     component that builds each in `SETUP-GAPS.txt`, the list to work off.
   - *The registry*: `hivesys/sft/def/cls/usd.inf` are made for ARM of the tree's `.inx`
     (`build/make-xptxtsetup.sh`). The ntdiff of `hivesys.inx` adds what the Pi needs to boot: the SD
     miniport's critical device entry and `PnpInterface` (without them the second stage stops with 0x7B:
     after the first boot the loader takes `system.sav`, the hive setup saved, until GUI setup ends, so
     the keys must come from setup itself), and the video miniport's service with the frame buffer
     display driver. `dmreg.inf` (dynamic disks: Veritas binaries, no source) is left out on ARM.
   - *The driver cabinet*: setup wants `drvindex.inf` and the cabinets it names; the CD's are x86 code, so
     the card has its own `driver.cab` of the drivers built here (`tools/xpdrivercab.pl`, stored).
   - `autochk.exe` is built (the file system utilities' native library, `base\fs\utils\ntlib`), so
     the check of the drive runs. XP's setup takes a keyboard that is not HID for the PC's i8042:
     on ARM that entry names the Pi's USB driver.
   - *The first boot* reaches the XP boot screen ("Setup is being restarted", sprestrt), win32k.sys
     loads and initializes (with its resources: the script names of GDI), and csrss.exe runs. kernel32,
     advapi32 (673 of 673 exports) and rpcrt4 (511 of 511) are whole, compared with the CD's
     (`tools/xpcompare.pl` reads the export and import tables of each image the port builds and of its
     x86 original, which is only read). rpcrt4 is XP's RPC run-time and NDR engine: the ARM parts of
     NDR are `ported/com/rpc/ndr20/arm` (the call of a server routine, the stubless proxy methods and the
     forwarders, after PINT's of NT 4.0; float and 64-bit arguments by value are not handled yet).
     rsa32 gained SHA-1 and the public key operation of RSA, checked against known answers.
   - *What the tree lacks*: winlogon is not in the XP SP1 tree (nor in Server 2003's); the port's is
     that of Windows 2000 (`ported/ds/security/gina/winlogon`, edit scripts over `w2k`), which compiles
     against XP's headers, with `shutinit.idl` written again after its generated header. The C run-time
     DLL is PINT's of NT 4.0 for now (XP's `base\crts` is not built yet).
   - *The build*: `build/build-xpdeps.sh` builds a component after the components whose libraries it
     links (an index of the 7,400 libraries of the tree and of its `.idl` and `.mc` names the directory
     of each); a library the tree builds is never taken from the NT 4.0 build. makefile conditions
     continued over lines are read right (every component had been compiled as a Far East build), a
     `.def` a makefile makes is used (DLLs had no exports), ATL 3.0 and `math.h` take ARM, and
     GDI display drivers (`GDI_DRIVER`: framebuf.dll) are linked.
   - A run of setup in QEMU is driven by its screens (the status bar names
     the prompt), about 5 minutes from the firmware to the reboot.
7. **Direct3D on the GPU.** A Direct3D driver for the VideoCore GPU, after everything else works. **Pi.**

## Time zones

The registry's time zones are the 142 of Windows today (Unicode CLDR `windowsZones.xml`), each one's rule
computed from the IANA tz database (2026f) by `tools/xptimezones.pl`, which also makes a `.reg` to update
a system already installed. The system's own zone keys are kept and take today's rules; the zones it lacked
are added (among them Canada's of 2026: British Columbia, Alberta with the Northwest Territories, Manitoba;
and Yukon). After importing such a `.reg`, choose the time zone again in Date and Time: the system keeps
its own copy of the current zone's rule until then.

The system keeps one rule a zone for every year: "the n-th (or last) weekday of a month, at a local time"
(the per-year rules of Windows, "dynamic DST", came with Vista). Three zones change their clocks relative
to another day, which no such rule matches every year; in the years listed the change comes a week off:

| Zone | Real rule | Rule kept | Years a week off (2028-2047) |
| --- | --- | --- | --- |
| Greenland Standard Time (Nuuk) | 01:00 UTC on the last Sunday of March and October (23:00 local the Saturday before) | last Saturday, 23:00 | start of DST in 2029, 2035, 2040, 2046 (late) |
| Israel Standard Time | the Friday before the last Sunday of March, 02:00 | 4th Friday of March | start of DST in 2030, 2041, 2047 (early) |
| West Bank Standard Time | the Saturday before the last Sunday of March and of October | last Saturday | start in 2029, 2035, 2040, 2046; end in 2036-2039, 2043 |

Every other zone is right for every year. To regenerate the list when tz changes: get the release
(`tzdata*.tar.gz` from data.iana.org), compile it with `zic -d DIR`, take CLDR's `windowsZones.xml`, and
run the tool as its header says.

## Drivers

All of PINT's drivers come along. NT 5 still reads the ARC hardware tree they find their devices in
(`Hardware\Description\System\MultifunctionAdapter\0`), but its port drivers want PnP device objects with resources,
and the Pi has no ACPI or PnP BIOS to make them. So the first new driver is a small **root bus driver** (boot start,
in the CriticalDeviceDatabase) that turns the ARC tree into devices, `BCM\EMMC`, `BCM\VIDEO`, `BCM\AUDIO`, `BCM\GENET`,
`BCM\WLAN`, with their memory ranges and interrupts. Every driver then installs from an INF.

| Driver | NT 4.0 base | XP SP1 base | To load | Gaps on XP |
|---|---|---|---|---|
| bcmemmc (SD) | scsiport, class2, disk, diskdump | PnP scsiport, classpnp, disk, `storage/port/diskdump` | scsiport refuses `Internal` adapters unless `Parameters\PnpInterface` marks them safe; a devnode with the resources | SCSIAdapter INF, boot-critical entry |
| bcmvideo | videoprt (patched), framebuf, jazz miniport bases | `drivers/video/ms/port`, `ms/framebuf` | loads as a legacy miniport against XP's `video.h`; PINT's videoprt patch redone on XP's | display driver rebuilt on XP's framebuf; Luna needs 16 bpp or more; power and child callbacks for PnP; jazz bases stay from the NT 4.0 tree |
| bcmusb | own DWC2 and xHCI, kbdclass/mouclass as an i8042-style port | kbdclass/mouclass still take legacy ports; usbport has only UHCI, OHCI, EHCI | loads as a legacy driver | XP's USB stack (hubs, HID, mass storage) needs usbport miniports for DWC2 and xHCI: large; kept as is at first |
| bcmeth | NDIS 3.0 miniport on bcmusb | NDIS 5.1 (takes 3.0 miniports) | NDIS 5.1 starts adapters only from PnP devnodes: a Net INF with `Ndi` sections | the NT 4.0 oemnad INFs and NetworkCards entries are gone |
| bcmwlan | NDIS 3.0, 802.3 only, in-chip supplicant | NDIS 5.1, Wireless Zero Configuration | as bcmeth | WZC needs NdisPhysicalMediumWirelessLan and the OID_802_11 set, but SP1 has no WPA OIDs (they came with the WPA hotfix and SP2): WPA2 stays in `config.txt`, WZC kept off the adapter, status OIDs read only |
| bcmsound | NT 4.0 soundlib, drvlib, synthlib, mmdrv | no soundlib or sndsys32; drvlib, synthlib, mmdrv still there; portcls (WDM) | soundlib carried from the NT 4.0 tree as a private library; winmm still loads Drivers32 | tray volume and the Audio and Volume tabs work through winmm; kmixer, DirectSound hardware and the speaker settings need a portcls driver (msvad and fmsynth samples), later |

Setup: XP's `txtsetup.inx` still has the ARC maps (`[Map.Display]`, `[Map.SCSI]`...), so PINT's text-setup entries
carry over; GUI setup is all PnP and INFs. The hives come from XP's `hive*.inx`, not PINT's `oak/*.ini`.

## Gaps in the XP SP1 tree

Everything is compiled for ARM, so a component the tree has only as x86 libraries is as missing as one it lacks. The
same leak has Windows Server 2003 (`nt5src/Source/Win2K3`, same NT 5 code base); it was checked for every gap below
and fills only the Remote Desktop stack.

Filled from the other leaks or from PINT:

- **winlogon.exe**: not in XP's tree nor Server 2003's (`ds/security/gina/winlogon`: both `dirs` files name it, neither
  tree has it; the only `TARGETNAME=winlogon` is the `sunlogon` stub); Windows 2000's (`windows/gina/winlogon`) as the
  base, under XP's msgina (which both trees have).
- **mswsock, msafd** (Winsock's provider; nothing networks without them): Windows 2000's `net/sockets/winsock2`.
- **oleaut32** (and stdole2.tlb): Wine's (see "Wine" below); NT 4.0's `oleauto` still makes `stdole32.tlb` with its mktyplib.
- **rsaenh/rsabase**: NT 4.0's `windows/base/ntcrypto/scp`.
- **rsa32, bignum** (SHA, MD5, RC4, DES for advapi32, rpcrt4...; x86 libraries only): written anew, on BearSSL (in PINT's IE).
- **winhlp32**: NT 4.0's `win4help`. **mfc42**: PINT's MFC 4.2.
- **Remote Desktop** (rdpwd, rdpdd, tsddd, rdpclip, mstsc; Fast User Switching may want tsddd): Server 2003's
  `termsrv`. Later.

- **ex\exinit.c, ex\systime.c** (the executive's initialization; system time and time zones): named by
  `ex/sources.inc` but in none of the XP, Server 2003 or Windows 2000 trees. Written as ntdiffs of NT 4.0's
  (`ntos/ex`): XP's phase 1 initializers, the system lookaside lists and the per-processor pool lookaside pointers,
  `ExVerifySuite`, the time refresh lock and `ExUpdateSystemTimeFromCmos`, `ExSetTimerResolution`, and
  `NtShutdownSystem` as XP's (from its ntoskrnl.exe: the power manager's shutdown actions). NT 4.0's product type
  and evaluation checks stay, as XP's config still honours their protected keys.
- **NtLockProductActivationKeys** (product activation's service, `config`): cut from the tree. `config\cmwpa.c`
  returns what XP's does (from its ntoskrnl.exe: the activation private version, the safe boot mode); XP's also pins
  its activation key, whose path it keeps encrypted, which the port leaves out.

Missing everywhere (XP, 2003, Windows 2000, NT 4.0); written, stubbed or left out:

- **cabinet.dll** (FDI/FCI): not needed for setup, whose card has its files expanded (below). setupapi and the text
  setup driver still link it; a stub that reports "no cabinet" until something needs a real one.
- **usp10** (Uniscribe): lpk and riched20 link it. A stub without complex scripts.
- **jscript, vbscript, Windows Script Host, msxml**: the Help and Support Center and parts of the shell use them. Out.
- **fontsub, t2embed, the Type 1 font drivers**: stubs.
- **DirectShow** (quartz: video in games' cutscenes, media playback), **Windows Media Player, COM+, MDAC**: out, or
  later. Old AVI playback (Video for Windows, mciavi32) is in the tree.
- **arp, route, hostname, ftp, tftp, finger, rsh...**: the tree has ipconfig, netstat, pathping, ping, tracert.
- `base/mvdm` (NTVDM, 16-bit Windows) and `wow64` are x86 only and skipped.

## Decisions

- **No product activation.** XP's activation servers are gone, and its activation engine is not in the tree:
  XP's build copied it in as prebuilt, obfuscated x86 binaries (`licdll.dll` and the SKU-dependent WPA DLLs,
  `tools/postbuildscripts/scp_wpafiles.cmd`). The port has no activation: `licdll.dll` is a same-export
  replacement that reports the system activated, with no grace period (phase 3, with winlogon), and the kernel's
  `NtLockProductActivationKeys` (`config\cmwpa.c`) returns XP's values and locks nothing.
- **Pi 2, 3 and 4; not the Pi 5.** The port is 32-bit ARMv7, which the Pi 2's Cortex-A7 and the Cortex-A53
  and A72 of the Pi 3 and 4 run at every privilege level. The Pi 5's Cortex-A76 runs 32-bit code only in user
  mode, so a 32-bit kernel cannot run on it, natively or under a hypervisor; and its USB, Ethernet and SD hang off
  the RP1 chip, which needs drivers of its own. On a Pi 5 it runs in QEMU; natively it would need an AArch64
  kernel. The Pi 4 differs from the Pi 2 and 3 in its interrupt controller (GIC-400), peripheral base, SD
  controller and USB (PCIe xHCI): a HAL and drivers of its own, the same kernel.
- **Setup card with expanded files.** The setup card holds every file uncompressed (space is no concern), as PINT
  4.0's does; text setup copies them as they are, so no cabinet.dll and no `*.??_` names.
- **One FAT32 partition** on the card, for the Pi's boot files, NT and the data, grown with the card
  (`fatresize`/GParted). XP's fastfat and its loader (`base/boot/lib/fatboot.c`, `IsBpbFat32`) read FAT32, and XP mounts
  FAT32 volumes larger than the 32 GB its own format makes. Files stay under 4 GB (FAT32's limit). Done:
  - The firmware links XP's boot library, not NT 4.0's (`build/build.sh`): fatboot (FAT32), cdfsboot, nlsboot, and
    the disk cache and range lists fatboot reads through. The firmware's drivers keep their contexts in the boot
    library's file table, so the whole firmware is compiled against XP's headers, with the boot library's include
    path and defines. The firmware's ARM additions to `arc.h` are now in XP's `arc.w`, where the loader and kernel
    take them too. `arcfw/arm/fwblmem.c` gives the cache the loader routines it calls (descriptors, `ArcCacheClose`):
    the firmware never starts the cache, so fatboot reads the card directly. The boot run-time library and the C
    run-time are still PINT's NT 4.0 builds, until the ARM rtl is built from XP's tree.
  - `sdcard/make-sd-image.sh` makes a FAT32 partition (type 0x0c). The setup card stays FAT16 until it installs XP
    (it installs NT 4.0, which can't read FAT32).
  - Checked in QEMU on a FAT32 card: the boot menu, the ARC DOS shell listing a directory of 120 files over many
    clusters and reading a nested file, and the default entry starting the loader from `\os\winnt50`.
- **No activation.** Nothing needs patching out:
  - the logon-time activation check is XP's winlogon, which the tree lacks; Windows 2000's winlogon, used instead,
    has none;
  - licdll (the license agent) and wpabaln (the reminder balloons) are not in the tree and not built;
  - setup's `Activationrequired()` (`base/ntsetup/syssetup/utils.cpp`) only decides whether to auto-activate and
    whether to put back the "Activate Windows" shortcut; without licdll it says "required", so the shortcut is dropped
    from `syssetup.inx` (data, not code) and OOBE is skipped (unattended setup, as PINT's);
  - the kernel's expiry (`ExpNtExpirationData`) is set only by evaluation media's hives; the build's hives don't.
- **The product key.** XP's key check, `pidgen.dll` (`base/ntsetup/pidgen/pidgen/wks`; syssetup delay-loads it), is built
  from the tree. Of its libraries only `shortsig.lib` (the signature of a key: an elliptic curve over a prime field,
  `lib/<arch>/shortsig.lib`) exists as x86, IA64 and AMD64 binaries alone, and Server 2003 has no source of it either:
  its verifying half (`CryptVerifySig`, `CryptGetKeyLens` and what they call) is written from the x86 objects, function
  by function, in `ported/base/ntsetup/pidgen/lib/shortsig` (signing and key generation are not needed and not
  there). `tools/shortsigtest/run.sh` runs it on the host against the x86 objects of the tree, on the public keys of
  pidgen.dll and random data, and they agree; a real product key was not at hand to try. GUI setup's key page
  (`syssetup/pid.c`) so checks a key as XP's does; no change to setup's code. The card takes XP Professional
  retail keys (pidgen's Professional key set, and `setupp.ini`'s `Pid=55274000`, retail media).
  To build a card that does not ask for the key, put yours, alone on one line, in `pixp-build/productkey.txt`
  (outside the repository; `PRODUCTKEY_FILE=` names another file): `build/make-xpsetupcard.sh` then writes
  `\arm\winnt.sif` with `[GuiUnattended]` and `[UserData] ProductKey`, which the setup loader loads and text setup
  hands to GUI setup. Text setup stays attended (it is unattended only with `[Unattended]`); GUI setup runs in its
  default unattended mode, DefaultHide, which hides only the pages the file answers: the Product Key page, the key
  still checked by pidgen. The scripts check only its form and never print it; the card image holds it, so keep
  images built with it to yourself.
- **DirectX 8.1** (XP SP1's) is part of the system, below.

## DirectX 8.1

The tree has all of it, the same as Server 2003 (both DirectX 8.x; neither has DirectX 9):

| Part | Where | On the Pi |
|---|---|---|
| DirectDraw (`ddraw`, `dxg.sys`) | `multimedia/directx/dxg/dd`, `windows/core/dxkernel` | works in emulation on any display driver; a DirectDraw HAL in bcmvideo's display driver (primary surface, flip, blits to the framebuffer) for full-screen page flipping |
| Direct3D 8 (`d3d8`, `d3d8thk`) | `dxg/d3d8` | the x86 geometry libraries (ikpsgp, iwpsgp, x3d) are already left out for AMD64 and IA64 (`d3d8/bldlink.inc`): ARM takes the same path, the portable C pipeline |
| Direct3D 7 and earlier (`d3dim700`) | `dxg/d3d` | as d3d8 |
| software rasterizers | `dxg/swrast/rgb` (`d3d8rgb`, C spans in `cspan`, the MMX spans x86 only), `dxg/ref8` (`d3dref8`) | the Pi has no Direct3D hardware driver, so 3D runs on these |
| DirectSound, DirectSound3D | `directx/dsound` | over bcmsound's wave device (emulated mode) |
| DirectInput 7 and 8 | `directx/dinput` | keyboard and mouse; joysticks only with HID (bcmusb today has none) |
| DirectMusic (`dmusic`, `dmime`, `dmsynth`...) | `directx/dmusic` | software synthesizer over DirectSound |
| DirectPlay 4 and 8 | `media/dplayx`, `directx/dplay` | over Winsock (needs mswsock, from Windows 2000) |
| `dxdiag` | `directx/dxdiag` | |

3D in games: they ask for a hardware ("HAL") Direct3D device, and without a GPU driver there is none. Until the rest
works, Direct3D runs on the software rasterizer. The Direct3D driver for the VideoCore GPU (Mesa's vc4 and v3d drivers
as the reference) is a large project of its own, taken up after everything else works.

## From the XP SP1 CD

`Software/Operating Systems/Windows/Windows XP/32-bit/Windows XP.ver.SP1.English.iso` on the NAS: volume
`XRMPFPP_EN`, Windows XP Professional with SP1, 29 August 2002, 6,659 files, complete. Its code is x86
(`DRIVER.CAB`, `SP1.CAB` and the rest), so none of it runs on the Pi. Where the trees lack something, its binaries are
the reference for reverse engineering, and their data (resources, dialogs, strings, bitmaps) can be lifted or patched. Its names are `layout.inx`'s with the extension's last letter `_`
(`NTCMDSW.CH_`), expanded with `cabextract`/`expand`; Professional's help files end in `W` (Home's in `P`).

**Type libraries** come from the CD too. A DLL that embeds one (`1 TYPELIB "shldisp.tlb"` in shell32's
resources) gets it in the tree from MIDL, and the MIDL of the port, which runs on the host, cannot
write type libraries. A type library describes interfaces (names, identifiers, argument types) and is
the same on every processor, so the build takes the `TYPELIB` resource of the CD's image of the same
name and embeds that (`tools/xptlb.pl`, used by `build/make-xplib.sh` when the resource compiler asks
for a `.tlb` that is not there; the images are those `build/make-xpcddata.sh` puts in
`pixp-build/xpcd/code/files`).

The tree has the fonts (`windows/core/ntgdi/fonts`), cursors, most sounds, wallpapers, Luna's bitmaps (packthem makes
`luna.msstyles`), the NLS tables and the setup INFs and hives. From the CD's `I386`:

- help: `NTDEFW.CH_`, `NTARTW.CH_`, `NTCMDSW.CH_`, `WIND_W.CH_`, `GLOSW.CH_`, `HOWTOW.CH_`, `WINDOWS.HL_` and the
  rest of the `*.CH_`, `*.HL_`, `*.CN_` files `layout.inx` names (262 `.CH_` on the CD); `PCHDT_W3.CA_` only if the
  Help and Support Center ever runs (it needs the script engines);
- sounds: `SOUND*.WA_`, `MUSIC.WM_`;
- themes: `LUNA.TH_`, `CLASSIC.TH_`.
- setup data: `HIVESYS.INF`, the SYSTEM hive's keys that text setup adds (`build/make-xphive.sh`, from
  `pixp-build/xpcd/inf`: `7z e` of the ISO's `I386/HIVESYS.INF`), which the tree lacks.

## Sources and patches

The repository carries no file of the source trees it is built over, only edit scripts (`FILE.ntdiff`,
`tools/ntdiff.pl`). Each script names its source files and their SHA-256; the build applies the scripts at its
start and says, by tree (Windows XP, Server 2003, Windows 2000, NT 4.0, Visual C++ 6.0, the ARC kit), when a
source is missing or is not the file the script was made over.

    perl tools/ntdiff.pl verify NTROOT arcfw boot drivers hal kernel ported    # check every source, by tree
    perl tools/srcaudit.pl scan NTROOT                                        # hash the trees once (cached)
    perl tools/srcaudit.pl audit NTROOT                                       # tracked files that are tree text

`NTROOT` is a directory with the trees under the names the scripts use (`nt`, `ws03`, `w2k`, `private`,
`public`, `vc6`, and `../nt35`). The audit is to report no file as the same as a tree file.

### Licence

What the port itself wrote (its own files, and the lines an edit script adds) is under the MIT licence
(`LICENSE`). That does not cover what it is applied to or built with: the Windows source trees and the CD, which
are Microsoft's and are not in the repository; `third_party/` (Wine and FFmpeg under the LGPL, Mesa and Box64
under MIT, each with its own notices); and PINT's files, which keep PINT's terms.

## Wine (files with no Microsoft source)

Some files of the system have no source in any of the Microsoft trees (the cabinet library, the
script engines, the cryptographic providers, OLE Automation). Wine is the last resort: a file is
taken from it only when none of the XP SP1, Server 2003, Windows 2000 and NT 4.0 trees has a source
that XP's images can use, and each such case is named here. For those the port builds the corresponding module of
[Wine](https://www.winehq.org/) with the same compiler as everything else: same exports, a drop-in
for the original. The files of Wine used are in the repository, `third_party/wine` (release 11.0,
GNU LGPL 2.1 or later; its `README.md` has the notices, the list of modules and the changes made),
so a build needs nothing fetched:

    build/make-winelib.sh dlls/jscript          # -> obj/xp/image/jscript.dll, obj/xp/lib/jscript.lib
    build/make-winelib.sh dlls/cabinet libs/zlib

Built so far: `cabinet.dll`, `jscript.dll`, `vbscript.dll`, `oleaut32.dll` and `usp10.dll` (Uniscribe: the XP tree has only `lpk.dll`, its caller; the 2003 tree headers and a failure stub; Windows 2000 and NT 4.0 nothing. sysdm.cpl, lpk, richedit and mshtml import it). oleaut32: the XP tree has only the stub it links against (`enduser\stuff\oleaut32`),
Server 2003 nothing, Windows 2000 `mktyplib` alone, and NT 4.0's OLE Automation lacks exports XP's
images import and reads only the older type library format. To add a module, or move to another
release of Wine: `build/get-wine.sh` (fetches the whole release beside the NT trees and builds its
`widl`), then `tools/wine-vendor.sh` (copies into `third_party/wine` what the modules of its
`MODULES` list are built of). Running x86 programs is not part of this: it is planned as a separate,
optional component.

## East Asian languages (optional)

Nothing of them is installed by setup. They come as XP installs them: Regional and Language Options,
Languages, "Install files for East Asian languages" (or its unattended form, `rundll32
shell32,Control_RunDLL intl.cpl,,/f:FILE` with `LanguageGroup=7`, 8, 9 or 10), from the setup files
the card keeps in `\arm`. The fonts, code pages and keyboard layouts are XP's. The input methods are
those the port can build:

- **Japanese**: [MZ-IME Japanese Input](https://github.com/katahiromz/mzimeja) (mzimeja, by Katayama
  Hirofumi MZ, GNU GPL version 3), built unchanged by `build/make-mzimeja.sh` from a clone of its
  repository beside the NT trees (`build/local.conf`, `MZIMEJA`). No Microsoft tree has the source of
  a Japanese IME: XP's is the IME of Office. It is the layout "Japanese Input System (MZ-IME)";
  Alt+` turns it on and off on a keyboard without the Japanese keys. Its licence is on the card and
  in `%ProgramFiles%\mzimeja\mzimeja.txt`.
- **Chinese and Korean**: the IMEs XP's tree has the source of (QuanPin, ShuangPin, ZhengMa, NeiMa,
  Phonetic, ChangJie, Quick, DaYi, Array, Unicode; Korean IME 2000).
- **Not there**, because no tree has their source: the IMEs of Office (Microsoft Pinyin, New
  Phonetic, New ChangJie), the IME pad of Office, handwriting, the soft keyboard and voice input.
  `tools/xpintl.pl` takes their names out of the `intl.inf` of the card (`build/intl-nosource.lst`),
  so that a language group installs with no question for a file.

Quirks:

- **Log off once after installing a language group.** The programs running in the session that
  installed it do not get the IME.
- **A program shows the text as empty boxes where its font has no East Asian characters** and is not
  one Windows links to an East Asian font: Notepad's Lucida Console is such a font. Choose another in
  the program (Format, Font: Lucida Sans Unicode, Tahoma, Microsoft Sans Serif, MS Gothic, MS UI
  Gothic). XP finds a font by itself for any text, through its language pack (`lpk.dll`), which the
  port does not have yet (GAPS.md); what is typed and converted is right either way.
- MZ-IME converts a sentence less well than the IME of Office; its own readme says so.

## Apps and games (programs for NT 4.0 on ARM)

The setup card carries programs built for Windows NT 4.0 on ARM, of PINT (https://github.com/tenox7/PINT) and of
ports made for it, in `\NT4APPS`; XP runs them as they are. They are taken the way PINT takes them, and from the
same recipes: each program has `apps/NAME.sh`, which names its GitHub repository (`REPO`), what to take of the
newest release that has it (`GET`), and where it goes under `\NT4APPS` (`DEST`, `FILES`). `build/get-apps.sh arm32`
downloads them into `pixp-build/nt4apps/disk`, each file checked against the SHA-256 GitHub has of it, and
fetches a program again only when its release changes. The card build copies that directory to the card and only
reports a newer release (`CHECK=1`); the download is started by hand:

    build/get-apps.sh arm32            # every recipe
    build/get-apps.sh arm32 vintrdp    # one

Each `.exe` gets an item in the Start menu when the system is installed (Programs > PiNT Apps; PiNT Games for what
is under `GAMES`), made from the directories by `tools/xpstartmenu.pl`: a recipe is all a program needs.

- `\NT4APPS\APPS`: 7-Zip, Archaic (a web browser through WRP), CoolPlayer, FileZilla, Notepad++, Neko Project II,
  ntfetch, ntrdpc, PuTTY, TenoxVNC, vintrdp; and, built locally from source with no recipe, ntldd, vncsclnt,
  PicView, 16Edit, GreenPad and Internet Explorer 1.5.
- `\NT4APPS\GAMES`: the games of ntgames, OpenTTD, Pinball, Prince of Persia, Sabre, ScummVM, WiNTown.
- `\NT4APPS\UBENCH`: UnixBench (no recipe upstream).
- Not taken: ntrdps, PINT's RDP server for the console. XP has Terminal Services listening on the same port.

### Adding a program

As in PINT: the program's own GitHub repository builds it for NT 4.0 on ARM and puts it in a release; a pull
request here adds `apps/NAME.sh` and a line in the list above. The recipe format is PINT's (the comments of
`build/get-apps.sh arm32`; PINT's README, "Adding a program to PINT"), so a recipe written for one works for the
other; PINT's two setup INF lines are not needed here. When PINT's list gains a program, its recipe is copied.

## Windows Server 2003 source (reference)

The Server 2003 tree (build 3790, `src/nt5src/Source/Win2K3/NT` next to XP SP1's in the same archive) is a second
reference, not a source of missing files. It has no Alpha at all (no `ke/alpha`, `rtl/alpha`, `kd64/alpha` or 32-bit ARC
loader), and it lacks `ex\exinit.c`, `ex\systime.c` and `hivesys.inx` just as XP SP1 does. Where both have a
component (the storage stack: `drivers/storage/newft` (ftdisk), `drivers/filters/mountmgr`, scsiport; AMD64),
XP SP1's is built and Server 2003's is compared for later fixes.

## Windows 2000 RC2 for Alpha (reference)

`Software/DEC-Alpha/Windows NT5 Betas` on the NAS: Windows 2000 Professional 5.00.2128.1 (RC2, the last
Alpha build) and 5.00.2072.1, for 32-bit Alpha on ARC; an installed RC2 disk in
`Software/MiSTer_Images/DECAlphaStation200`. The nearest thing to NT 5 on a RISC machine booted by ARC firmware, the
path XP's tree dropped. Used as a reference only, like the XP CD (extracted to `pixp-build/alpha`):

- `OSLOADER.EXE` and `SETUPLDR`: NT 5's ARC loader and setup loader. RC2's osloader keeps its COFF symbol table
  (`tools/coffsyms.pl`: 1,091 functions), the model for the ARM osloader (its machine-specific parts: `BlSetupForNt`,
  the PAL loading, granularity hints, the Bd debugger).
- 24 `HAL*.DLL`: NT 5's HAL interface on ARC machines without ACPI, the model for `halarm.dll`.
- `NTOSKRNL.EXE`, `NTKRNLMP.EXE` (no symbols): NT 5's kernel on a software-filled TB, where XP's Alpha headers no
  longer compile; a reference for `exinit.c` and `systime.c`.
- `TXTSETUP.SIF`, `HIVESYS.INF`, `HAL.INF`: setup data of an ARC machine (phase 6).

## Serial console (a board on a debug cable)

The system can be watched and driven over the serial port alone, UART0 (the PL011) on GPIO 14 and 15
of the header, 115200 8N1: a USB serial cable on pins 8 (TXD), 10 (RXD) and 6 (ground). It is NT's own
headless support (the Emergency Management Services of XP's tree), on the PL011:

- **Firmware and loaders.** With no USB keyboard attached the firmware puts its console on the serial
  port (its menu, the loaders' progress and messages), and takes its keys from it.
- **The system.** The loaders then tell the kernel to redirect (`boot/lib/arm/armmach.c`; the environment
  variable `HEADLESS=1` asks for it whatever the console is, `HEADLESS=0` never; a kernel debugger on
  the port, `/DEBUG`, has it to itself). The kernel's headless terminal is XP's, its port package on the
  PL011 (`kernel/init/port.c`). From then on:
  - a **bug check** is written to the serial port as text, stop code and parameters included;
  - **text setup** shows its screens there and takes its keys from it (and offers its Express Setup);
  - the kernel's boot messages appear there;
  - in the running system `sacdrv.sys`, the Special Administration Console, answers at a `SAC>` prompt:
    `t` lists the processes, `k` kills one, `d` dumps the kernel log, `restart`, `shutdown`, `crashdump`
    (`?` for the rest).

`tools/serialterm.pl` is the terminal for scripts: it keeps the serial stream, shows the screen as text
(a VT100, 25 by 80) and sends keys. The same for a real board and for QEMU:

    perl tools/serialterm.pl run /dev/ttyUSB0 /tmp/pi &         # or the socket of QEMU: -serial unix:ser.sock,server,nowait
    perl tools/serialterm.pl wait /tmp/pi "Welcome to Setup" 300
    perl tools/serialterm.pl key /tmp/pi enter                  # enter esc f8 up down ... or text: t enter
    perl tools/serialterm.pl screen /tmp/pi                     # the screen now
    perl tools/serialterm.pl tail /tmp/pi 60                    # what scrolled by (SAC output, a bug check)

In QEMU, leave out `-device usb-kbd` to get the serial console. Verified there: the firmware menu, the
loader, text setup's first screens with keys, a bug check, and the SAC prompt of the installed system.
Not yet on a board. GUI-mode setup and the desktop are not on the serial port: only the SAC is.

## QEMU

QEMU on this machine is emulation (TCG on x86), not KVM, so a boot is slow; the time goes to fewer, better boots:

- scripted boots: build, boot headless with a timeout, read the serial log for the milestone or the bugcheck;
- the gdb stub (`run.sh -gdb`) and `-d int,guest_errors` for the kernel's first steps, before KD works;
- a qcow2 overlay over the built disk (`-snapshot`, `savevm`/`loadvm`), so a test starts after the boots it doesn't test;
- one QEMU at a time (several at once crashed the machine).
- the screen of a headless boot: `build/run.sh -display none -vnc 127.0.0.1:1`, watched with `vncviewer -Shared
  127.0.0.1:1`; the monitor's `screendump` takes a picture of it.

QEMU does not model the caches, so instruction cache and TLB maintenance, SMP memory ordering, SDHOST and SDIO, HDMI and
jack audio, and the real USB controller are checked on the Pi.
