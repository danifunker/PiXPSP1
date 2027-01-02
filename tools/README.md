# tools/

Programs the build scripts call, and ones run by hand: readers and writers of the formats of the build
(edit scripts, INFs, catalogs, images), makers of update packages, checks.

This file is written by `tools/scriptmap.py` from the scripts themselves: who runs whom, and the first
sentence of each script's own comment. Do not edit it; run the tool after adding or removing a script.

| Group | Scripts |
|---|---|
| Run by a stage of `build/pixp.sh` (or by `build/make-card.sh`) | 49 |
| Run by hand: steps of a build from nothing, packages, fetches | 40 |
| The NT 4.0 build this port grew from (it still makes the host tools) | 8 |
| Aids for porting and testing | 12 |

## Run by a stage of `build/pixp.sh` (or by `build/make-card.sh`)

| Script | What it is for |
|---|---|
| `apps64/a64.sh` | run COMMAND (a shell command line) in the directory it is started from, with Microsoft C for ARM64 set up to build programs of XP for the ARM64 port against the kit (tools/apps64/env.sh |
| `apps64/env.sh` | armasm64, dumpbin, editbin, cvtres, nmake, mt, undname) on the PATH under their own names, run by the image's wine-msvc pointed at bin/Host*/arm64 as build/msvc.sh does for the XP build, and set up so |
| `apps64/mkkit.sh` | make (or make anew) the ARM64 kit, what a program outside the XP build is built against for the ARM64 port (APPS64.md, "The kit") |
| `apps64/pever.pl` | give an ARM64 image of the kit the versions of XP, operating system and subsystem 5.01, and its checksum again. |
| `apps64/rt/ilkgen.pl` | armasm64 source of the interlocked routines of Microsoft C for ARM64, for a64rt.lib. |
| `ffmpeg-config.sh` | The configuration of FFmpeg (LGPL |
| `fon2fw.pl` | fon2fw.pl - convert Windows .FON fonts to ARC firmware font tables (the Jazz vgaoem.obj/8514oem.obj) |
| `host.sh` | run an NT build tool (obj/host/TOOL.EXE, tools/make-tools.sh) on the 32-bit ARM Wine of the build image. |
| `manifest.py` | The file manifest of the port |
| `mesa-gen.sh` | the sources Mesa generates, made once outside the build (the user, 2026-11-30 |
| `mesa-lists.pl` | from the list of what Mesa's own build compiles (tools/mesa-gen.sh), the three files build/make-mesalib.sh reads, for the ICD of the port (the core of Mesa, its compilers, the Gallium helpers, the sof |
| `ntdiff.pl` | The sources of the port that are NT's own with ARM changes are kept as edit scripts (FILE.ntdiff) over the NT tree (PRIVATE, PUBLIC), which this repository does not carry. |
| `pekeepsection.pl` | what "link -edit -section:NAME,!d" does to a linked image |
| `setuphw.pl` | The machines, devices and drivers of a platform (build/setup) put into its setup lists (build/make-xptxtsetup.sh) |
| `strip-product-key.sh` | take the Windows product key out of a PiXP setup card image, so the image can be given to someone else. |
| `wine-parsers.sh` | the parsers bison makes of the grammars of the vendored Wine modules (third_party/wine/dlls/*/*.y), for both ports (third_party/wine/gen/mod and mod64) |
| `winespec.pl` | The exports of a module of Wine (its .spec) as a module definition file of the linker |
| `xpcabdata.pl` | a cabinet of the XP CD that holds data and some code (the x86 code the port never carries) written again with its data alone |
| `xpcardcmp.pl` | A setup card against the last good one (the user, 2026-11-26 |
| `xpdatafile.pl` | exit 0 when every FILE is data, 1 when one is code (the code of the machine of a tree or a CD, x86, which the port never carries) |
| `xpdef64.pl` | an export list that names C++ functions and data by the decorated names of a 32-bit compiler (the lists the tree keeps for x86, the port's for ARM), for a 64-bit build |
| `xpdefdeco.pl` | the exports of DEF that are C++ functions, which a .def names undecorated while what links the DLL names them decorated. |
| `xpdrivercab.pl` | The driver cabinet of the setup source and its index |
| `xpduiparser.pl` | the grammar and the scanner of DirectUI's markup with what XP's own Bison and Flex skeletons gave them written in (build/make-xpduiparser.sh tells what). |
| `xpfatfit.pl` | a FAT32 volume made larger than the image it goes into (its file allocation tables long enough for the largest card, build/make-card.sh) is given the sector count of the partition of the image |
| `xpfipsmac.pl` | writes into fips.sys the MAC of its own file, which the driver checks when it starts (ds\win32\ntcrypto\fips\selfmac.c, SelfMACCheck |
| `xpforward.pl` | an export of a DLL made a forwarder to another DLL's (the loader then binds whoever imports it to the target) |
| `xpgapcomps.pl` | The components to try for the files setup copies and the card lacks (SETUP-GAPS.txt names, for each file, the directories of the tree that make an image of that name) |
| `xpgidl.pl` | GIDL, the interface compiler of DirectUser (windows\advcore\duser), which XP's build runs as a tool of the tree it has only as an x86 program (tools\x86\gidl.exe |
| `xpimplibmore.pl` | does the import library the linker made of a DLL (LINKLIB) import names that the one made of its .def (DEFLIB) has not? Those are the exports the sources mark themselves, __declspec(dllexport) |
| `xpinfarm.pl` | An INF of the CD given its source disks for ARM. |
| `xpinfaudit.pl` | The INFs of a setup card, checked for ARM (the user, 2026-11-26, after iis.inf |
| `xpintl.pl` | the intl.inf of the card (XP's, Unicode) as the port installs the language groups |
| `xpmakecat.pl` | a security catalog (.cat) of files, as XP's makecat makes one of a catalog definition with <hash> members |
| `xpmiscaudit.pl` | the MISCFILES of the components of LIST whose copy in IMAGEDIR (obj/xp/image) is not the file of the component |
| `xpmkcab.pl` | SysWOW64\wbem, build/make-wow64x86.sh |
| `xpmklibs.pl` | the libraries a component's makefile.inc makes in pass 1 beside its own (NTTARGETFILES of a LIBRARY |
| `xpownfirst.pl` | what an image defines itself and the link took of the C run-time DLL. |
| `xpres.pl` | The resources of an image of the XP SP1 CD as a resource file (.res, as rc writes it), for a resource-only DLL the tree has no source of (xpsp1res.dll |
| `xpscan.pl` | What stands between a set of components of the XP tree and their build, found by reading them instead of building them |
| `xpsetupfiles.pl` | the files XP's text setup copies on a new install, as setupdd's spcopy.c makes its copy list |
| `xpsetupgaps.pl` | The files text setup copies that the setup card does not carry yet (code the port has not built, or built with names still unresolved |
| `xpsfclist.pl` | the list of protected files of System File Protection for ARM, of XP's list for x86 (base\subsys\sm\sfc\files\<language>\x86_wks.h, x86_per.h) |
| `xpsrcorder.pl` | The components to link again for the order of their C++ constructors (build/build-xp.sh srcorder). |
| `xpstartmenu.pl` | the Start menu of programs put on the setup card to try (the directory EXTRA of build/make-card.sh, whose content goes to the root of the card) |
| `xpsxsdefs.pl` | The side by side defines of a component (SXS_MANIFEST_DEFINES of makefile.def |
| `xpsxsman.pl` | the manifest of a side by side assembly as XP's build makes it of its source. |
| `xptlb.pl` | A type library out of an image of the XP SP1 CD |
| `xpwdmaudio.pl` | The wdmaudio.inf of the CD without the two software devices of the WDM audio stack that no tree has the source of |

## Run by hand: steps of a build from nothing, packages, fetches

| Script | What it is for |
|---|---|
| `apps64/mkddk.sh` | add (or add anew) to the ARM64 kit what a driver outside the XP build is built against |
| `apps64/mkmidl.sh` | add (or add anew) to the ARM64 kit the interface compiler of the port, kit/host |
| `arm64chain.pl` | in each FILE, give every "#elif defined(_ARM_)" branch of a conditional chain (and an #if defined(_ARM_)" that opens one with further branches) an ARM64 branch before it |
| `arm64sweep.pl` | ARM64 beside AMD64 in the tests of XP's sources that name both 64-bit machines. |
| `box64-vendor.sh` | Copy into third_party/box64 the part of Box64 (MIT licence, github.com/ptitSeb/box64) that the x86 processor of the ARM64 port's WOW64 is built of (build/make-wow64cpu.sh) |
| `coffsyms.pl` | the symbol table of a Microsoft COFF image or object (a reference binary, such as Windows 2000 RC2's Alpha osloader.exe, which kept its) |
| `ffmpeg-vendor.sh` | Copy into third_party/ffmpeg the files of FFmpeg (LGPL, release 4.4.5) that the port's MPEG decoders are built of |
| `gapclass.py` | say why each row of build/manifest/files.tsv that is only "gap:not built" is not built. |
| `genkey.pl` | generate Windows XP SP1 product keys (CD keys) for the PiXPSP1 builds, or recommend one from an options file (tools/genkey.opt) for any OS/product. |
| `mfcdef.pl` | the names of an export list of the MFC library of Visual C++ 6.0 (its Alpha release |
| `mfcdef64.pl` | an export list of the MFC library for ARM64, made of the port's list for ARM (the Alpha list of Visual C++ 6.0 with the names the ARM compiler gives, tools/mfcdef.pl) and the names the ARM64 compiler  |
| `pi4/mkcard.sh` | The SD card image of the Raspberry Pi 4 test (ARM64.md, "The Raspberry Pi 4") |
| `pi4/mksetupcard.sh` | the setup card of the ARM64 port at OUT (default pixp-build/tmp/pi4/setupcard.img). |
| `pi5/input_test.py` | Run ARM64 bcmusb.sys with mock NT services and RP1 keyboard/mouse. |
| `pi5/smoke.py` | Run ARM64 ARC through Pi 5 system page table allocation (Unicorn 2.1.4). |
| `pi5upd/make.sh` | The update "Pi 5 memory" for an installed ARM64 system (a Pi 4 or Pi 5 installed from card41 or later), made of the ARM64 build |
| `piaudio/make.sh` | The update "WDM audio" for an installed ARM64 system on a Raspberry Pi |
| `pixpahci/make.sh` | The AHCI CD/DVD driver (drivers/pixpahci) as a package for an installed system |
| `pixpaud/make.sh` | The update "WDM audio and USB audio" for an installed 32-bit system, made of the build |
| `pixpcam/make.sh` | The camera update for an installed ARM64 system |
| `pixphda/make.sh` | The High Definition Audio driver (drivers/pixphda) as a package for an installed ARM64 system |
| `pixphgfs/make.sh` | The shared-folders drive for an installed ARM64 system on a VMware machine |
| `pixpicons.py` | BMP form (XP reads no PNG icons) |
| `pixpnetbt/make.sh` | The fix of NetBT for an installed ARM64 system |
| `pixpvideo/make.sh` | The display update for an installed ARM64 system on a virtual machine |
| `scriptmap.py` | write build/README.md and tools/README.md, the map of the scripts of the build. |
| `serialterm.pl` | The serial terminal of the machine from a script |
| `srcaudit.pl` | which files of this repository are text of the source trees it is built over (the Windows XP, Server 2003, Windows 2000 and NT 4.0 trees, the MFC source of Visual C++ 6.0, the ARC kit), which the repo |
| `srccheck.sh` | check the sources and media the build expects from outside the repository against sources.lock, the list of what they were when the port was last built from them. |
| `wine-vendor.sh` | Put in the repository (third_party/wine) the files of Wine its modules of the port are built of, so that build/make-winelib.sh needs no tree of Wine |
| `xpcompare.pl` | Compare the images the port builds with those of the XP SP1 CD, as a reference for what each must offer |
| `xpcomplusdata.pl` | the static data of the COM+ catalog of XP SP1 (no source tree has it) as C++, read from the x86 image of the CD. |
| `xpfindsource.sh` | Where the source trees mention the files the port lacks |
| `xpguidlib.pl` | the GUIDs of a library the XP tree has only as an x86 binary (public\sdk\lib\i386\svcguid.lib, oledb.lib, wiaguid.lib |
| `xpimports.pl` | Check what an image imports against what the port's DLLs export |
| `xpsst.pl` | a serialized certificate store (.sst) of PEM certificates, as crypt32 writes one with CertSaveStore(CERT_STORE_SAVE_AS_STORE) and as initpki takes the root stores of its resources (IDR_ROOTS, IDR_AUTHROOTS |
| `xpsysnum.pl` | the number of each system service stub the two DLLs export under one name (ntdll.dll |
| `xptimezones.pl` | the time zones of Windows as they are today, in the registry format of XP (or NT 4.0 / 3.5), their rules computed from the IANA tz database. |
| `xptypename.pl` | XP (public\sdk\inc\crt, the Dinkumware library of Visual C++ 6) name without it, as the compiler of their day allowed |
| `xpunglue.pl` | which C++ since 2011 reads as a literal with a suffix |

## The NT 4.0 build this port grew from (it still makes the host tools)

| Script | What it is for |
|---|---|
| `hive/hives.sh` | The container half of make-hives.sh |
| `hive/make-hives.sh` | Build the registry hives the way public\oak\bin\mkhives.cmd does |
| `hive/utils.pl` | MarkAsSystemHive argument of CmpOpenHiveFiles ahead of ClusterSize |
| `inf/infs.sh` | The container half of make-infs.sh |
| `inf/make-infs.sh` | Build the INF files of the ARM workstation as the NT build makes those of a platform (setup\inf\win4 |
| `make-tools.sh` | Build NT's build tools into obj/host |
| `midl/gen-midl.sh` | The pass 0 of the NT build |
| `riscdef.pl` | the module definition file of a DLL of C++ exports for a RISC machine (ARM) from the one of the Intel machine, as the RISC .def files of the class library have their names (ntmfc\src\mips against ntmfc\src\i386) |

## Aids for porting and testing

| Script | What it is for |
|---|---|
| `a64krn/mkhives.sh` | The SOFTWARE and DEFAULT hives of the ARM64 kernel test's disk, as XP's setup makes them for a new system |
| `a64krn/run.sh` | The test of the ARM64 kernel |
| `a64krn/txtcopy.pl` | txtcopy.pl TXTSETUP.SIF SOURCEDIR WINDOWSDIR ARCH What text setup does with the files of its source, for the test rig that starts GUI setup without it |
| `a64ldr/osopts.pl` | osopts.pl DESCRIPTION ESPGUID ESPSTART ESPSECTORS LOADER SYSGUID SYSSTART SYSSECTORS PATH OPTIONS Prints, in hexadecimal, a boot entry of the firmware (the value of a Boot#### variable, EFI_LOAD_OPTIO |
| `a64ldr/run.sh` | The test of the ARM64 loader |
| `a64unwind/run.sh` | The test of the ARM64 run-time library's exception handling (test.c) |
| `hivelf.pl` | make the subkey lists of a registry hive file what its format version says they are. |
| `inf2reg.pl` | the registry sections of a setup INF (HIVESYS.INF) as a .reg file for hivexregedit --merge, as text setup applies them to the SYSTEM hive (spconfig.c) |
| `pi4/run.sh` | the ARM64 firmware (obj/arcfw64.bin) in QEMU raspi4b with the card of mkcard.sh (tmp/pi4/sd.img) |
| `pi4/shot.sh` | a picture of the screen of the machine run.sh started (through its monitor). |
| `shortsigtest/fixpc32.pl` | the field) as R_386_PC32 (relative to its start) |
| `shortsigtest/run.sh` | the port's shortsig (ported/base/ntsetup/pidgen/lib/shortsig, the verification of the product keys' signatures) against the x86 objects of the XP tree's shortsig.lib, on the host |

