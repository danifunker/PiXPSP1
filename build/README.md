# build/

The scripts that make the system and its cards. The way in is `build/pixp.sh --platform arm|arm64 STAGE...`
(its head lists the stages) and `build/make-card.sh` for a card; a platform is a file of `build/platforms/`,
what it ships is `build/manifest/files.tsv`. The scripts run in a build tree, a copy of this repository that
`pixp.sh` brings up to date before each run.

This file is written by `tools/scriptmap.py` from the scripts themselves: who runs whom, and the first
sentence of each script's own comment. Do not edit it; run the tool after adding or removing a script.

| Group | Scripts |
|---|---|
| Run by a stage of `build/pixp.sh` (or by `build/make-card.sh`) | 45 |
| Run by hand: steps of a build from nothing, packages, fetches | 16 |
| The NT 4.0 build this port grew from (it still makes the host tools) | 25 |
| Aids for porting and testing | 4 |

## Run by a stage of `build/pixp.sh` (or by `build/make-card.sh`)

| Script | What it is for |
|---|---|
| `apps-release.sh` | the engine of build/get-apps.sh for programs taken ready-made from GitHub releases, as PINT takes its own (tenox7/PINT, build/build-extras.sh, whose recipe format this is). |
| `apps-source.sh` | the engine of build/get-apps.sh for programs built from source with the kit of tools/apps64 (APPS64.md) |
| `arch.sh` | on the host, from the build directory, before they start a container. |
| `build-xp.sh` | The components of a platform's build tree |
| `build-xplist.sh` | Build a list of components of the XP tree with build/make-xplib.sh, one after the other, and log one line for each |
| `build.sh` | Build the ARC firmware with Microsoft C for ARM |
| `gensave.sh` | keep the generated files but sources this build made (/tmp/f/gen, nttarget.sh and mcinc.sh |
| `get-apps.sh` | the programs that go on a setup card beside Windows (\NT4APPS, \PIXPPORTS), for one port |
| `get-msvc-arm64.sh` | The Microsoft C of the ARM64 build (ARM64.md) |
| `get-msvc-x86.sh` | The Microsoft C for x86, for the x86 side of the ARM64 port's WOW64 (PLAN-ARM64.md, stage W6 |
| `get-ucrt-arm64.sh` | The static C run-time of the Windows SDK for ARM64 (libucrt.lib and its companions), beside the one for 32-bit ARM the image tenox7/msvc-arm32 installed |
| `incdirs.sh` | Print the -I flags for an NT component as build.exe forms them |
| `make-arcfw64.sh` | Build the ARC firmware of the Raspberry Pi 4 for ARM64 |
| `make-arm32lib.sh` | Build the x86 processor of arm!32 (ARM32.md) as a static library that arm32.dll links (ported/base/arm32/dll) |
| `make-arm32x86.sh` | The x86 files of arm!32 (ARM32.md), from the image of the x86 XP SP1 CD (XPISO of build/local.conf) |
| `make-card.sh` | The card script: build/make-card.sh --platform NAME [options] Makes the setup card of a platform (build/platforms/NAME.conf) from what its build tree holds |
| `make-diskpart.sh` | Build ReactOS's DiskPart (base/system/diskpart, GPL version 2 or later) for the port |
| `make-ffmpeglib.sh` | Build the part of FFmpeg's libavcodec and libavutil (LGPL, release 4.4.5) that the port's MPEG decoders use (ported/multimedia/dshow/filters/mpeg1/codec |
| `make-mesalib.sh` | Build Mesa (MIT; release 24.0.9) for the port as an OpenGL installable client driver (ICD), the DLL that opengl32.dll of XP hands every call to when the display driver names it (MESA-PORT.md) |
| `make-mzimeja.sh` | Build MZ-IME Japanese Input (mzimeja, Katayama Hirofumi MZ |
| `make-winelib.sh` | Build a module of Wine (LGPL |
| `make-wow64x86.sh` | The x86 files of the ARM64 port's WOW64 (PLAN-ARM64.md, W6), for the setup card |
| `make-xpasms.sh` | The side by side assemblies of the system as XP's build places them for setup |
| `make-xpcddata.sh` | The data files of the XP SP1 CD that text setup copies on a new install, for the setup card (build/make-card.sh) |
| `make-xpduiparser.sh` | The parser of DirectUI's markup (windows\advcore\duser\directui\engine\parser |
| `make-xpkernel.sh` | Link NT 5.1's kernel for ARM as XP's base\ntos\init makefiles link it |
| `make-xplib.sh` | Build a component of the XP tree with Microsoft C for ARM, as XP's build.exe and makefile.def build it |
| `make-xposloader.sh` | Build OSLOADER.EXE of NT 5.1 for ARM, the ARC program PINT's firmware starts to load the system, as XP's base\boot\bldr\makefile.inc links the RISC (Alpha) one |
| `make-xpsetupldr.sh` | Build SETUPLDR of NT 5.1 for ARM, the ARC program that starts text setup, as XP's base\boot\setup\makefile.inc links it |
| `make-xpsfclist.sh` | the list of protected files (Windows File Protection, sfcfiles.dll) of the ports, made of XP's own list for x86 and of what the last 32-bit card had |
| `make-xptscert.sh` | Sign the modules of the Terminal Services stack, as the post build step of XP does (tools\postbuildscripts\tscert.cmd) |
| `make-xptxtsetup.sh` | Make the setup INFs of text setup for ARM, LAYOUT.INF and TXTSETUP.SIF (and GUI setup's SYSSETUP.INF), as XP's mergedcomponents\setupinfs\makefile.inc makes them for its platforms |
| `make-xpwpp.sh` | The trace headers (NAME.tmh) of a component whose sources file has RUN_WPP |
| `mcinc.sh` | mcinc.sh COMPONENTDIR - run the mc recipes of a component's MAKEFILE.INC (its NTTARGETFILE0 message files) and of the MAKEFIL0 of its directory and of those above it (the pass 0 of build.exe runs the  |
| `msvc.sh` | assembler, librarian and linker of the NT build, with the options and defines makefile.def gives a RISC machine. |
| `pixp.sh` | The one entry point of the build |
| `portdir.sh` | the directory of the port's versions of the files of an NT directory (lower case). |
| `qemu/build.sh` | the project's own QEMU, built as the tests expect it |
| `release.pl` | GET=... release.pl OWNER/NAME |
| `srcmacro.sh` | Print the value of a macro in an NT SOURCES file as nmake reads it under build.exe |
| `xp-check.sh` | checks around a run of build/build-xp.sh, for the faults the full 32-bit build of 2026-12-11 showed (a header of the port replaced in the view by the original a component published |
| `xpgen.sh` | The header pass of the XP tree, as XP's build makes its public headers (in the container) |
| `xpnmk.sh` | build/nmk.awk translates a target's recipe into calls of the nmk_* functions below, which run in the directory of the makefile in the view of the tree. |
| `xpscan.sh` | Read, without building them, what stands between components of the XP tree and their build (tools/xpscan.pl) |
| `xptree.sh` | the XP tree as the compiler reads it, obj/xp/tree |

## Run by hand: steps of a build from nothing, packages, fetches

| Script | What it is for |
|---|---|
| `get-mfc.sh` | The source of the MFC library, version 4.2, which XP's own MFC programs are written with (mmc, mspaint, wordpad, mshearts, magnify, ntbackup) |
| `get-wine.sh` | Fetch the Wine the port builds modules of (build/make-winelib.sh), at the version pinned here, and make what a build of them needs beside its sources |
| `make-arm32test.sh` | Build the x86 test programs of arm!32 (ported/base/arm32/test/*.c) with clang and lld of the image pixp-clang (make-arm32lib.sh) |
| `make-wow64cpu.sh` | Build the x86 processor of the ARM64 port's WOW64 (PLAN-ARM64.md, stage W4) as a static library that wow64cpu.dll links |
| `make-xpapps.sh` | The programs of the port that are not part of Windows XP (apps/) |
| `make-xpcard.sh` | The system card of phase 1 |
| `make-xpcdresdlls.sh` | Resource-only DLLs of the XP SP1 CD that no tree has the source of, for ARM |
| `make-xpguidlibs.sh` | The GUID libraries the XP tree has only as x86 binaries, for ARM |
| `make-xplinkopts.sh` | The link option objects of the C run-time (setargv.obj, binmode.obj, commode.obj, newmode.obj, noarg.obj, noenv.obj, smalheap.obj, wsetargv.obj) where a sources file names them, in the library directory |
| `make-xpmidl.sh` | Build XP's MIDL (com\rpc\midl) as a host tool |
| `make-xpoldnames.sh` | oldnames.lib of the C run-time for a build whose run-time is XP's (ARM64) |
| `make-xpsdk.sh` | The SDK of the port for programs built with Visual Studio (sdk/README.md) |
| `make-xpthemes.sh` | The visual style of Windows XP, luna.msstyles (luna.mst on the CD), of the sources of the tree (shell\themes\themedir\luna |
| `make-xptridenttools.sh` | Build the build tools of Trident (inetcore\mshtml\btools) as host tools |
| `make-xpvfw32.sh` | vfw32.lib of Video for Windows for a build that has none from an SDK (ARM64) |
| `set-trees.sh` | The paths of build/local.conf, checked and applied |

## The NT 4.0 build this port grew from (it still makes the host tools)

| Script | What it is for |
|---|---|
| `build-all.sh` | Build everything from scratch |
| `build-extras.sh` | Build the extras: programs too big for this repository, kept in their own, built with the PINT 4.0 SDK (build/make-sdk.sh) when their checkout, or a link to it, is in extras/ with the name of their recipe, extras/NAME.sh. |
| `build-nt.sh` | Build the components of NT 4.0 for ARM, the drivers, the user mode, the programs of the setup card and the apps of PINT, in the order they were first built (research/build-order.txt), each after what  |
| `build-sdktools.sh` | Build the tools of the SDK (private\sdktools) that build for ARM, in the order of its dirs (DIRS, then OPTIONAL_DIRS, then the tools no dirs file names), into sdcard/root/SDKTOOLS (\SDKTOOLS of the sy |
| `build-update.sh` | Build what changed since the last build |
| `gensrv.sh` | Make the system service dispatch table and stubs as KE\UP\MAKEFILE.INC and ntdll's MAKEFILE.INC make them |
| `inputs.pl` | the inputs of the build step of a component (stamp.sh). |
| `libpath.sh` | Print the library or object that a SOURCES names by its directory (obj\*\rev.obj, ..\server\obj\*\winreg.lib, ..\bin\*\acledit.lib, $(BASEDIR)\private\...\obj\*\name.lib, or *\rpcmtrt.lib |
| `make-dll.sh` | Build an NT user mode DLL from its component's SOURCES (TARGETTYPE DYNLINK) as makefile.def does, with Microsoft C for ARM |
| `make-driver.sh` | Build an NT kernel-mode driver from its component's SOURCES (TARGETTYPE DRIVER, MINIPORT, EXPORT_DRIVER or GDI_DRIVER) as makefile.def does, with Microsoft C for ARM |
| `make-exe.sh` | Build an NT user mode program (a SOURCES UMAPPL) as makefile.def does, with Microsoft C for ARM |
| `make-execlink.sh` | Build the NT kernel with Microsoft C for ARM |
| `make-ksarm.sh` | Generate ksarm.h, the structure offsets and constants of the ARM assembly (base\ntos\ke\arm\genarm.c of the port, the analog of XP's ke\alpha\genalpha.m4 and of PINT's genarm.c), with Microsoft C |
| `make-lib.sh` | Build an NT LIBRARY component from its sources file (TARGETNAME, C_DEFINES, INCLUDES, SOURCES) with Microsoft C for ARM, as build.exe does, plus its ARM sources listed in kernel/<component>.arm or the |
| `make-osloader.sh` | Build OSLOADER.EXE, the ARC program the firmware starts to load NT, as boot\bldr\mipsldr.rsp links the MIPS one |
| `make-sdk.sh` | Build the PINT 4.0 SDK (sdk/README.txt) |
| `make-setupldr.sh` | Build SETUPLDR, the ARC program that starts NT Setup, as boot\setup\mipsldr.rsp links the MIPS one |
| `make-stdole.sh` | Build stdole32.tlb, the type library of the standard types of OLE Automation (GUID, DISPPARAMS, EXCEPINFO, IUnknown, IDispatch, IEnumVARIANT), as oleauto\build\mktyplib.mak makes it for WIN32 |
| `mkfarm.sh` | Build the NT header farm under $1 (default /tmp/f). |
| `mkgen.sh` | The header pass of the NT build (the makefil0 and mc recipes) |
| `nttarget.sh` | (the machine: msvc.sh sets and exports A, AU and MACH |
| `rc.sh` | rc.sh COMPONENTDIR FILE.RC FLAGS... |
| `relinc.sh` | Print -I flags for the directories that sources and the headers beside them name in relative includes ("..\server\ssiapi.h", "..\string\strcat.c"), which the compiler resolves from the directory of th |
| `srclist.sh` | Print the sources NT's <component>/up/sources (or <component>/sources) builds, resolved to the on-disk file names |
| `stamp.sh` | when one of its inputs is newer than its stamp (obj/stamp/NAME, touched when it succeeds) |

## Aids for porting and testing

| Script | What it is for |
|---|---|
| `build-xpdeps.sh` | Build a component of the XP tree and, first, the components whose libraries it links and the port has not built yet (make-xplib.sh names each |
| `build-xporder.sh` | Build the components of a scan (build/xpscan.sh NAME ... |
| `make-xphive.sh` | The SYSTEM hive of NT 5.1 for the phase 1 card, as XP's base\ntsetup\hives makes SETUPREG.HIV (mkhives.cmd, mkhive1.cmd) |
| `run.sh` | Interactive QEMU run |

