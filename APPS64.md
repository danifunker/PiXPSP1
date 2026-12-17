# The extra programs of the card, for ARM64

The 32-bit card carries programs beside Windows: `\NT4APPS` (builds for NT 4.0 on ARM, fetched by
`build/get-extras.sh` from the recipes `extras/*.sh`, and a few built locally) and `\PIXPPORTS\GAMES`
(DOOM, QUAKE). All are 32-bit ARM. The ARM64 system has no 32-bit layer, so the user decided
(2026-12-14) to build every one of them again, natively, as programs of XP for ARM64 (PE32+, AArch64,
operating system and subsystem version 5.01, linked against the port's own msvcrt.dll).

This file is the plan and the state of that work: the kit they are built with, the inventory of the
programs and their sources, and a status table. Gaps of the port that a program runs into are logged at
the end for the XP session.

## The kit

`tools/apps64/` builds an outside program for the ARM64 port without touching the build mirrors:

| File | What |
|---|---|
| `mkkit.sh` | Copies, read-only from `pixp-build/work64/RASPI`, XP's SDK headers as the ARM64 build sees them (`obj/xp/tree/public/sdk/inc`: the XP tree, the port's `ported/public`, the generated headers) and the port's ARM64 libraries (`obj/xp/lib/*.lib`, then `obj/xp/lib/public/sdk/lib`) to `BigDisk/pixp-apps64/kit`. A copy, so that a program builds against libraries that do not change under it while the XP session builds. Run it again to take a newer state of the port; `kit/KIT` says when it was taken. |
| `a64.sh` | `a64.sh 'COMMAND'`: runs COMMAND in the directory it is started from, in the container of the 32-bit build's image (`tenox7/msvc-arm32`, Wine), with Microsoft C for ARM64 on the PATH as `cl`, `link`, `lib`, `rc`, `nmake`, `armasm64`, `dumpbin`. Mounts the compiler and this directory read-only, `BigDisk/pixp-apps64` and the current directory writable, nothing of `work` or `work64`. Afterwards it stamps every ARM64 image the command wrote (`pever.pl`) and gives the files back to the user. |
| `env.sh` | The settings, sourced in the container: `INCLUDE` = `tools/apps64/inc`, the kit's headers, its `crt`, and last a few of the compiler's own (intrin.h, arm_neon.h, vcruntime.h, sal.h); `LIB` = the kit's libraries only; `CL` = `-D_ARM64_ -MD -GS- -d2FH4- -Zc:threadSafeInit- -Zc:sizedDealloc- -Zc:tlsGuards-` and XP as the target version; `_LINK_` refuses the compiler's own run-time libraries by name. `A64_CL` and `A64_LINK` add options. |
| `pever.pl` | Sets operating system and subsystem version 5.01 and the checksum in an ARM64 image (the ARM64 linker writes 6.02 whatever it is told, and XP runs no image of a later version than its own). `pever.pl -check FILE...` reports machine, PE32+, versions and subsystem. |
| `inc/` | Headers an outside program expects that XP's SDK lacks: `stdint.h`, `inttypes.h` (I64 formats, as msvcrt.dll prints them), `stdbool.h`. |
| `mkddk.sh` | Adds `kit/ddk`: XP's DDK headers as the build sees them (`obj/xp/tree/public/ddk/inc`) and the kernel import libraries (ntoskrnl, hal, ksecdd), the kernel C run-time (libcntpr) and `a64krt.lib` (the interlocked routines of `rt/ilkgen.pl` alone, nothing of msvcrt): what a driver outside the build links to. Its own stamp, `ddk/DDK`, so that a new ddk does not rebuild every program. |
| `mkmidl.sh` | Adds `kit/host`: XP's MIDL as the port builds it (`build/make-xpmidl.sh`: XPMIDL, MIDLC, MIDLCPP of the shared host tools, `work/RASPI/obj/host`, an ARM program on the image's ARM Wine), laid out so that its tools find each other, and `stdole2.tlb`. Its 64-bit stubs are those the port's NDR engine takes on ARM64; the MIDL of the Windows SDK writes a format of its own for ARM64. |

`A64_CPU=arm` gives every script of the kit the 32-bit ARM port instead: `mkkit.sh`, `mkddk.sh`, `mkmidl.sh` make
`kit32` from `pixp-build/work/RASPI` (read-only, as for ARM64), `a64.sh` runs Microsoft C for ARM with `-D_ARM_`
against it and stamps ARM images (`pever.pl -arm`), `build/get-extras64.sh` puts its sources in `src32` (give it a
`DISK64` of its own). kit32 has no interlocked routines (Microsoft C for ARM makes them inline), no `libcntpr.lib`
and no `oldnames.lib` of ARM (the 32-bit mirror has neither; `env.sh` links without oldnames there).

The choices in `CL`, and why:

- `-MD`: the C run-time is msvcrt.dll of the port. The kit's `msvcrt.lib` is XP's: the import library of
  the DLL with its startup objects (`mainCRTStartup`, `WinMainCRTStartup`, `_DllMainCRTStartup`).
- `-GS-`: msvcrt.dll of XP has no security cookie (`__security_check_cookie`).
- `-d2FH4-`: C++ frames for `__CxxFrameHandler3`, which msvcrt exports; the default FH4 handler is
  vcruntime140's.
- No thread-safe statics, sized deallocation, TLS guards: each needs a helper of vcruntime140.
- `-D_ARM64_`: as the XP build of ARM64 defines it. Without it the port's `windows.h` takes `_M_ARM64`
  for `_AMD64_` (see "Gaps of the port").

C++: no STL beyond what XP's SDK has (the STL of Visual C++ 6, `msvcp60.dll`); the programs here were
written for the PINT SDK, which has none, and carry their own compat headers where they need them.

Proof (2026-12-14), in `BigDisk/pixp-apps64/test`: `hello.c` (console, `GetVersionEx`), `hellow.c` (a
window, `DrawText`), `hellopp.cpp` (a static constructor and a C++ exception caught) build and link;
`pever.pl -check` says each is AA64 PE32+, os 5.01, subsystem 5.01; they import only kernel32, user32,
gdi32 and msvcrt (`__getmainargs`, `_initterm`, `__C_specific_handler`, ...). Built, not run.

### Usage

    tools/apps64/mkkit.sh                         # once, and whenever the port's libraries change
    cd /run/media/dani/BigDisk/pixp-apps64/test
    tools/apps64/a64.sh 'cl -nologo -O2 hello.c kernel32.lib'
    tools/apps64/a64.sh 'nmake -f makefile CPU=ARM64'
    perl tools/apps64/pever.pl -check hello.exe

## Where the programs come from

Owner "user" is a repository of `danifunker` (local checkouts in `/home/dani/repos`); "tenox7" and
"roytam1" are other people's. 64-bit: whether the code has been built for a 64-bit target before (the
casts of pointers to `LONG` and `DWORD` that NT 4.0 code is full of are the main work of a 64-bit port).

| Card | Program | Source | Owner | Build | Needs beyond Win32 | 64-bit before | Outlook |
|---|---|---|---|---|---|---|---|
| APPS/7ZIP | 7-Zip 9.20 | `nt4ports/7zip` (patches + RAR5 over the 7z920 source) | user | `pint/build.sh`: 7-Zip's nmake files, `CPU=ARM` | C++, no STL | yes (x64, IA64) | easy |
| APPS/NOTEPADPP | Notepad++ 3.3 | `nt4ports/notepad++` (patches + compat) | user | `pint/build.sh`: cl lines | C++, Scintilla, compat in place of the STL | Scintilla partly | moderate |
| APPS/FILEZILLA | FileZilla 2.2.32 | `nt4ports/filezilla` (whole source) | user | `nt4/build.sh` (ntsdk / PINT SDK) | MFC 4.2/6.0 (the port has `mfc42.lib` for ARM64), its own STL (`nt4/stl`) | no | hard |
| APPS/NP2 | Neko Project II (np2_gdi) | `nt4ports/np2_gdi` | user | `pint/build.sh` | C, GDI, waveOut | yes (np2 x64) | moderate |
| GAMES/SCUMMVM | ScummVM 2.9.1 | `nt4ports/scummvm-2.9` (patch + include) | user | `pint/build.sh`: create_project, cl | C++17 without the STL, SDL 1.2.15, zlib | yes | moderate, large |
| UBENCH | UnixBench 6.0.1 | `byte-unixbench` (portable harness) | user (fork) | `UnixBench/portable/build-pint.sh` | C | yes | easy |
| APPS/VINTRDP | vintrdp | `vintrdp` | user | Cargo with `ruststdwinnt4` (`cargo-nt4`, thumbv7a-nt4-windows-msvc) | Rust: a std for XP on AArch64 | Windows 10 ARM64 build exists, but needs Windows 10 | hard: a new target in `ruststdwinnt4` |
| APPS/ARCHAIC | Archaic (WRP browser) | tenox7/archaic | tenox7 | Makefile, `ports/nt.md` | C, Winsock | yes | easy |
| APPS/COOLPLAYER | CoolPlayer 2.19 | tenox7/coolplayer | tenox7 | Makefile | C, libmad, Ogg/Vorbis, zlib, waveOut | partly | moderate |
| APPS/NTFETCH | ntfetch | tenox7/ntfetch (copy in `PINT_danifunker/apps/ntfetch`) | tenox7 | Makefile | C | yes (NT 3.1 to 11) | easy (an ARM64 line) |
| APPS/NTRDPC | ntrdpc | tenox7/ntrdpc | tenox7 | makefile | C, BearSSL | BearSSL yes | moderate |
| APPS/PUTTY | PuTTY 0.85 | tenox7/puttyNT | tenox7 | Makefile | C | yes (upstream PuTTY) | easy |
| APPS/TENOXVNC | TenoxVNC | tenox7/tenoxvnc (copy in `PINT_danifunker/apps/tenoxvnc`) | tenox7 | Makefile.w32 | C, zlib, JPEG | partly | easy |
| GAMES/NTGAMES | 11 games | tenox7/ntgames (copy in `PINT_danifunker/apps/games`) | tenox7 | per game | C, GDI | no | easy |
| GAMES/OPENTTD | OpenTTD (0.4-era, C) | tenox7/openttdNT | tenox7 | Makefile | C, its own MIDI | partly | moderate |
| GAMES/PINTBALL | Space Cadet Pinball | tenox7/PINTBALL | tenox7 | `nmake -f pint.mak` | C++ without the STL, GDI, waveOut, MCI | yes (upstream) | moderate |
| GAMES/POP | SDLPoP | tenox7/popNT + tenox7/SDL4NT | tenox7 | nmake | C, SDL 2 for NT (SDL4NT) | yes | moderate |
| GAMES/SABRE | SABRE flight simulator | tenox7/sabreNT | tenox7 | nmake | C++ | no | moderate |
| GAMES/WINTOWN | WiNTown (Micropolis) | tenox7/wintown | tenox7 | Makefile | C, GDI | partly | easy |
| APPS/NTLDD.EXE, NTLDDGUI.EXE | ntldd | roytam1/ntldd (`BigDisk/nt4work/roytam/src/ntldd`) | roytam1 | `nt4work/roytam/build.sh` (cl lines) | C; reads PE32+ already | yes | easy |
| APPS/VNCSCLNT.EXE | vncsclnt | roytam1/vncsclnt (same place) | roytam1 | same | C, Winsock | ? | easy |
| APPS/PICVIEW.EXE | PicView (stbiview) | roytam1/stbiview (same place) | roytam1 | same | C, stb_image | yes | easy |
| APPS/16EDIT.EXE | 16Edit | roytam1/16Edit (same place) | roytam1 | same | C++ | ? | easy |
| APPS/GREENPAD.EXE | GreenPad | roytam1/rtoss `GreenPad-vc4` (same place) | roytam1 | same | C++ (its own kilib) | yes (GreenPad x64) | moderate |
| APPS/IEXPLORE.EXE | Internet Explorer 1.5 | `PINT/apps/ie` (tenox7/PINT; the user's fork danifunker/PINT) | tenox7 | NT `sources` (PINT build) | C, BearSSL | no | hard: 1995 code |
| PIXPPORTS/GAMES/DOOM | Chocolate Doom 2.3.0 | `pixpports/chocdoom` + `pixpports/sdl12` | user | XP `sources` files, `build.sh` through `make-xplib.sh` | C, SDL 1.2 (DirectDraw, DirectSound), SDL_mixer, SDL_net | yes | moderate: a kit build in place of make-xplib |
| PIXPPORTS/GAMES/QUAKE | SDL Quake 1.0.9 | `pixpports/sdlquake` + `pixpports/sdl12` | user | same | C, SDL 1.2 | partly | moderate |

Every program has a source. The data files (Freedoom, LibreQuake, OpenTTD's, Pinball's, PoP's, SABRE's,
ScummVM's, UnixBench's text) are not processor-specific and are taken from the 32-bit card as they are.

Not built: the pixpports `irrlicht`/`irrtest` (a test, not on the card).

## Where the ARM64 programs go

`build/get-extras64.sh` writes them to `BigDisk/pixp-apps64/disk` (`DISK64`), laid out as the 32-bit
`pixp-build/nt4apps/disk`: `NT4APPS/APPS/...`, `NT4APPS/GAMES/...`, `NT4APPS/UBENCH`, `PIXPPORTS/GAMES/...`.
Each program directory holds the ARM64 builds under the names the 32-bit card has, and the rest of that
directory (licences, data, configuration, saves) taken from the 32-bit card; where a 32-bit README describes
the PINT build, the ARM64 recipe lays its own over it (`extras64/NAME/`). So `tools/xpstartmenu.pl` and
`pintapps.inf` apply as they are.

What the ARM64 card builds (the XP session's files, not changed here) would need, in
`tools/a64txt/mkdisk.sh` (and likewise `tools/pi4/mksetupcard.sh`):

    # (before the mformat: the Start menu of the extra programs, in the $OEM$ of the setup source)
    EXTRA64=${EXTRA64-/run/media/dani/BigDisk/pixp-apps64/disk}
    [ -z "$EXTRA64" ] || [ ! -d "$EXTRA64" ] || perl "$R/tools/xpstartmenu.pl" "$EXTRA64" "$S/\$OEM\$" || exit 1
    # (after the mcopy of EFI and arm64: the programs, at the root of the card)
    [ -z "$EXTRA64" ] || [ ! -d "$EXTRA64" ] || mcopy -i "$D@M" -s "$EXTRA64"/* ::/ || exit 1

Two more things there: the image is about 170 MB larger (`SECTORS`), and its `winnt.sif` says
`OemPreinstall = No`, under which setup does not copy `$OEM$` or run its `CMDLINES.TXT`: the Start menu
items would need that, or however the 32-bit card gets `pintapps.inf` run (not looked at here: its answer
file is made from the product key, which this work does not read).

## Status

| Program | Built | Run | Recipe | Blocking |
|---|---|---|---|---|
| (kit) hello, hellow, hellopp | yes | no | — | — |
| 7-Zip 9.20 (9 images: 7z, 7za, 7zFM, 7zG, 7z.dll, 7-zip.dll, 7z.sfx, 7zCon.sfx, Formats\\Rar5.dll) | yes | no | `extras64/7zip.sh` | — (change: nt4ports, on GitHub main since 2026-12-14) |
| PuTTY 0.85 (8 programs) | yes | no | `extras64/puttyNT.sh` | — (change: pointer-sized window words; local clone `repos/puttyNT` branch arm64; PINT build checked unbroken) |
| ntfetch | yes | no | `extras64/ntfetch.sh` | — (unchanged upstream) |
| TenoxVNC | yes | no | `extras64/tenoxvnc.sh` | — (unchanged upstream) |
| ntgames (11 games) | yes | no | `extras64/ntgames.sh` | — (change: `pint.sh arm64`, local clone branch arm64) |
| WiNTown | yes | no | `extras64/wintown.sh` | — (unchanged upstream: the subclassing first changed is only compiled for NT 3.x, OLD_NT; found by the review) |
| ntldd, ntlddgui, vncsclnt, PicView, 16Edit, GreenPad | yes | no | `extras64/roytam.sh` | — (unchanged upstream, same commits as the 32-bit card) |
| Archaic | yes | no | `extras64/archaic.sh` | — (unchanged upstream) |
| CoolPlayer 2.19 | yes | no | `extras64/coolplayer.sh` | — (pointer-sized window words; and, after the review, the codec cookies, which hold a pointer for WinAmp plug-ins, and the wave/mixer callbacks as DWORD_PTR) |
| ntrdpc | yes | no | `extras64/ntrdpc.sh` | — (unchanged upstream) |
| PINTBALL | yes | no | `extras64/PINTBALL.sh` | — (change: DWORD_PTR for MCI/wave, INT_PTR dialog procedures, SetWindowLongPtrW; local clone branch arm64. The PINT build was not tried again: the local PINT SDK copy lacks stdint.h even for the unchanged source) |
| SABRE | yes | no | `extras64/sabreNT.sh` | — (change: WPARAM/LPARAM window procedures) |
| OpenTTD (2004 C version) | yes | no | `extras64/openttdNT.sh` | — (station widget swap; after the review: the window's custom area was 16 bytes and a rename window wrote a 24-byte struct into it on 64-bit, now 24; settings offsets and minilzo's pointer type 64-bit. Its saves come from the 32-bit card; loading them was not tried) |
| Prince of Persia (SDLPoP + SDL4NT) | yes | no | `extras64/popNT.sh` | — (change: popNT 64-bit intptr_t; SDL4NT's NT 4.0 mode 64-bit aware and the real InterlockedCompareExchange in place of a stub that is not atomic) |
| UnixBench | yes | no | `extras64/ubench.sh` | — (unchanged; the PINT-named second copy left out) |
| Neko Project II | yes | no | `extras64/np2.sh` | — (64-bit patch in nt4ports/np2_gdi/patches: INTPTR, COM messages, state file, waveOut callback, HINSTANCE) |
| Notepad++ 3.3 | yes | no | `extras64/notepadpp.sh` | — (64-bit patch in nt4ports/notepad++/patches; Scintilla's NotifyHeader.idFrom pointer-sized) |
| Chocolate Doom 2.3.0, SDL Quake 1.0.9 (pixpports) | yes | no | `extras64/doom.sh`, `extras64/quake.sh` (take the images make-xplib made, kept in `BigDisk/pixp-apps64/built/pixpports`) | — (built with make-xplib in work64 on 2026-12-14, in a window the XP session gave; Quake needed 64-bit fixes: alignment casts, and QuakeC string offsets of static strings moved into the hunk. pixpports local clone branch arm64) |
| FileZilla 2.2.32 (FileZilla, FzSFtp) | yes | no | `extras64/filezilla.sh` | — (nt4ports/filezilla: CPU=arm64 in nt4/Makefile against XP's own mfc42.dll; 64-bit fixes to item data, layer callbacks, the crash log. The builds for the other CPUs were not tried again) |
| ScummVM 2.9.1 (all the 32-bit card's engines; 50 MB) | yes | no | `extras64/scummvm.sh` | — (nt4ports/scummvm-2.9/arm64/build.sh; SDL_config.h and pint_crt.cpp made 64-bit aware; no pointer truncation warning in its 3216 sources) |
| Internet Explorer 1.5 | no | no | — | built from NT 4.0's private source (`private/net/sockets/internet/ui/mosaic`) with PINT's `apps/ie` edit scripts, by PINT's build: needs that tree and build for ARM64 (or the component brought into make-xplib); 1995 Mosaic code, 64-bit cleanliness unknown |
| vintrdp | no | no | — | Rust: needs an `aarch64` target for XP in danifunker/ruststdwinnt4 (its std patch is for NT 4.0 on ARM and x86 today; `cargo-nt4`, import libraries of XP ARM64) — a project of its own |
| WinCDEmu 4.1 (new, not on the 32-bit card: the virtual CD/DVD drive; driver, mounter, Explorer menu, autorun disabler, `wcdsetup.exe`) | yes, ARM64 and ARM | no | `extras64/wincdemu.sh` (`A64_CPU=arm` for the 32-bit port) | not installed on a card yet: see "WinCDEmu" below |

## WinCDEmu

sysprogs/WinCDEmu at 07e0924 (2018, the last), with BazisLib 7363a16 and STLport-kernel a0ad014 of sysprogs, and WTL
8.0 (sourceforge, sha256 checked), each patched by `extras64/wincdemu.build/patches/*.diff`. The x64 build of
upstream was 64-bit clean already; what the port needed was XP's DDK and SDK in place of Windows 7's:

- The driver (`build-sys.sh`, 61 sources: BazisLib's kernel half, ImageFormats, BazisVirtualCDBus): against `kit/ddk`.
  `inc/a64wcd.h` declares what XP keeps in ntifs.h (ZwWaitForSingleObject, ZwDuplicateObject, ZwOpenProcess, ...),
  the MMC-5 feature descriptors and profiles WinCDEmu reports (BD, HD DVD, DVD+R DL; XP's ntddmmc.h is MMC-3, with
  shorter structures under the same names), and the SAL annotations; `a64wcdk.c` makes SecLookupWellKnownSid (Vista's
  ksecdd), `_itoa_s`, `_snprintf_s`, and `_memicmp` for ARM. STLport-kernel learned `_M_ARM64`; BazisLib's constructor
  table uses `#pragma section` on ARM64 as on AMD64. It imports from ntoskrnl.exe alone.
- The programs (`build-app.sh`, 97 sources): XP's ATL 3.0 and WTL 8.0, `-Zc:wchar_t-` for msvcp60.dll's strings.
  The two COM servers are written for ATL 7's module classes: `inc/a64atl7.h` gives them CAtlDllModuleT,
  CAtlExeModuleT (with ATL 7's shutdown of a local server), OBJECT_ENTRY_AUTO and the rest on ATL 3.0; they register
  by XP's atl.dll. Their stubs are XP MIDL's (`kit/host`). vmnt_lng.h/.cpp, which upstream makes with BazisLib's
  Windows-only strgen.exe, are made by `strgen.pl` (the same 71 IDs; the English .lng of upstream has 63 of them, the
  rest are newer).
- `wcdsetup.exe /install` (`wcdsetup.cpp`) does what upstream's installer does, whose stub and packager are not in
  its source: the root device `root\\BazisVirtualCDBus` from `BazisVirtualCDBus.inf` (now with `.NTarm64` and `.NTarm`
  models and `arm64`/`arm` source disks), the COM registrations, the six image types. `/uninstall` undoes it.

Not there: the menu items have no icon (made with WIC, which came with Vista); "Create ISO" from a folder runs
`mkisofs.exe` (cdrtools, a separate download upstream ships with its installer), not built here; registration for the
user alone (`regsvr32 /i:user`, ATL 9) registers for the machine.

For a card: the driver must be in the port's catalogs (pixpcat, `obj/xp/sign`: the XP session's), and setup must run
`C:\\NT4APPS\\APPS\\WINCDEMU\\wcdsetup.exe /install` once (CMDLINES.TXT), with a Start menu item for
`vmnt64.exe /settings`. Built, not run: nothing of it has run on the port yet.

## Gaps of the port

- `windows.h` (ported): with `_M_ARM64` and no `_ARM64_` defined, it defines `_AMD64_` (the line
  `(!defined(_AMD64_) && !defined(_ARM64_)) && (defined(_M_AMD64) || defined(_M_ARM64))`), and
  `winnt.h` then has no `CONTEXT` (C2061 on `PCONTEXT`). An outside program that includes `windows.h`
  is hit unless it defines `_ARM64_` itself (the kit does). How the XP build passes it was not looked at.
- Interlocked routines: Microsoft C 19.44 for ARMv8.0 (the Cortex-A72 of the Pi 4 has no LSE atomics) does not
  make `_InterlockedIncrement` and the rest inline at all, whatever the headers say (`#pragma intrinsic`,
  `<intrin.h>`, or none of XP's headers): every use is a call to a routine of that name; with
  `-arch:armv8.1` it writes `ldaddal`/`swp`, which the A72 has not. The port's ntdll.dll exports the plain
  ones (the XP build links ntdll.lib last into every image), but not the `_acq`, `_rel`, `_nf` forms or the
  8- and 16-bit ones, which programs call too (SDL's spinlocks: `_InterlockedExchange_acq`). The kit's
  `a64rt.lib` has all 140 of them as exclusive load/store loops (`tools/apps64/rt/ilkgen.pl`). For the
  port: a component that uses the ordered forms would not link against ntdll.lib alone.
- `winnt.h` (ported) defines `_ARM64_BARRIER_SY` and `_ARM64_BARRIER_ISH` as macros (0xf, 0xb). The compiler's
  own `arm64intr.h` names the same values as enum constants, so a program that includes `<intrin.h>` after
  `windows.h` does not compile (C2059 in arm64intr.h, line 41; PicView through stb_image.h). The kit wraps
  `arm64intr.h` (`tools/apps64/inc/arm64intr.h`). In `winnt.h` the macros could be guarded, or taken from the
  compiler's enum.

## Published

- danifunker/nt4ports and danifunker/pixpports: the ARM64 work is on `main` on GitHub (2026-12-14, user's go;
  the 32-bit PINT build of FileZilla and the changed SDL Quake sources checked first). nt4ports' package
  scripts make `*-xp-arm64.zip` beside the NT 4.0 zips. The recipes of 7-Zip, Notepad++, Neko Project II,
  FileZilla and ScummVM take nt4ports from GitHub at b002e59.
- tenox7's repositories: pull requests from danifunker's forks (2026-12-14), branch `arm64` of each, built
  for ARM64 and for PINT 4.0 (object files compared), not run: tenox7/puttyNT#4, coolplayer#1, PINTBALL#1,
  sabreNT#1, openttdNT#1, SDL4NT#1, popNT#1, ntgames#3 (pint.sh arm64, in place of arm64.sh). WiNTown needs no
  change (no PR). The local clones in `BigDisk/pixp-apps64/repos` stay what the recipes build;
  `BigDisk/pixp-apps64/pr-review/SUMMARY.md` has the details.
