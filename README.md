# PiXPSP1 - Windows XP SP1 on the Raspberry Pi

Windows XP SP1 (NT 5.1, build 2600) ported to 32-bit ARM (ARMv7-A) on the Raspberry Pi 2, 3 and 4, on PINT's ARC
firmware. It is PINT's sibling: PINT is NT 3.5 and NT 4.0, this is NT 5.1.

Not started; this file is the plan. `arcfw`, `drivers`, `build`, `tools` and `sdcard` are PINT's as of `1381-danifunker`
a9dab85, still aimed at the NT 4.0 tree.

## Layout

As PINT's: the port's own files, and edit scripts (`*.ntdiff`, PINT's `tools/ntdiff.pl`) for the files of the XP tree
it changes. The XP tree itself is not part of this repository.

    arcfw/     PINT's ARC firmware (Pi boot, SD, USB, HDMI console); the loaders boot from it as from an Alpha's ARC
    boot/      osloader and setupldr on ARC (base/boot: the ARC path of lib/, bldr/, setup/), kdcom, bootvid
    hal/       halarm.dll: NT 5's HAL interface (dispatch tables, PnP and power hooks) over PINT's NT 4.0 HAL
    kernel/    ke, mm, rtl, ex, ps, kd64 for ARM; headers (ntarm.h, ksarm.h, the ARM parts of winnt.h and ntddk.h)
    drivers/   PINT's drivers: bcmemmc (SCSI miniport), bcmeth and bcmwlan (NDIS miniports), bcmusb, bcmvideo, bcmsound
    crt/       msvcrt for ARM
    ported/    the edit scripts for the rest of the tree (ntdll, win32k, csrss, services, setup, shell...)
    sdcard/    the system and setup disk images, config.txt, the hives
    build/     the build scripts (PINT's, adapted to XP's sources.inc, dirs and makefile.def)
    tools/     host tools

## Build

As PINT's: in Docker with Microsoft C for ARM (msvc-arm32). The XP tree (`XPSP1`) goes beside this tree; on the
development machine it is `BigDisk/src/nt5src/Source/XPSP1/NT`, and outputs go to BigDisk, not the root disk.

## Plan

The reference for the processor-specific code is XP's Alpha port (32-bit, RISC, ARC boot): `ke/alpha` (24,000
lines), `mm/alpha`, `ex/alpha`, `ps/alpha`, the Alpha headers in `public/sdk/inc` and the ARC code of `base/boot`.
PINT's NT 4.0 ARM code is the other half: the same processor work, against older structures.

Everything up to the desktop is done in QEMU (raspi2b, raspi3b, raspi4b); a real Pi is checked at the marked points.

0. **Headers and build.** ARM sections in the public headers, ksarm.h, PINT's build scripts reading XP's
   `sources.inc`/`dirs`, ARM sources taken from the Alpha lists. Done when ntoskrnl's libraries compile.
1. **Kernel to a console in QEMU.** ke (traps, context switch, IRQL, spinlocks, APCs, callbacks, KPCR/KPRCB), mm
   (ARMv7 page tables with NT 5's session space and system PTEs), rtl (unwinder, exception dispatch), ex, ps, kd64 and
   kdcom.dll, the HAL, bootvid.dll, the ARC osloader. Uniprocessor kernel first. Done when NT 5 starts smss. **Pi.**
2. **Native and Win32 boot.** ntdll, smss, csrss, kernel32, win32k (with the GDI engine), the storage stack (scsiport
   with bcmemmc, disk, partmgr, mountmgr, ftdisk, fastfat, NTFS), the PnP root enumerator, bcmvideo. A system disk
   made by the build (hives included), as PINT's is, not by setup. Done at winlogon. **Pi.**
3. **User mode to the desktop.** lsass, services and svchost, winlogon/msgina, explorer and the shell, the
   multiprocessor kernel. Done at the desktop with SMP. **Pi.**
4. **Devices.** bcmeth on NDIS 5.1 with TCP/IP, bcmusb input, bcmsound, bcmwlan. Done when the network and sound work on
   real hardware. **Pi.**
5. **DirectX 8.1.** DirectDraw, DirectSound, DirectInput, DirectMusic, DirectPlay, Direct3D on the software
   rasterizer. **Pi.**
6. **Setup card.** XP's text and GUI setup on ARC, as PINT 4.0's setup card, files expanded, one FAT32 partition.
7. **Direct3D on the GPU.** A Direct3D driver for the VideoCore GPU, after everything else works. **Pi.**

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
- **oleaut32** (and stdole2.tlb): NT 4.0's `oleauto`, as PINT builds it.
- **rsaenh/rsabase**: NT 4.0's `windows/base/ntcrypto/scp`.
- **rsa32, bignum** (SHA, MD5, RC4, DES for advapi32, rpcrt4...; x86 libraries only): written anew, on BearSSL (in PINT's IE).
- **winhlp32**: NT 4.0's `win4help`. **mfc42**: PINT's MFC 4.2.
- **Remote Desktop** (rdpwd, rdpdd, tsddd, rdpclip, mstsc; Fast User Switching may want tsddd): Server 2003's
  `termsrv`. Later.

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

- **Setup card with expanded files.** The setup card holds every file uncompressed (space is no concern), as PINT
  4.0's does; text setup copies them as they are, so no cabinet.dll and no `*.??_` names.
- **One FAT32 partition** on the card, for the Pi's boot files, NT and the data, grown with the card
  (`fatresize`/GParted). XP's fastfat and its loader (`base/boot/lib/fatboot.c`, `IsBpbFat32`) read FAT32, and XP mounts
  FAT32 volumes larger than the 32 GB its own format makes. Two changes: PINT's firmware reads the card with NT 4.0's
  boot library (`boot.lib`, `build/build.sh`), which has no FAT32, so it links XP's instead; and
  `sdcard/make-sd-image.sh` formats with `mkfs.vfat -F 32` instead of `-F 16`. Files stay under 4 GB (FAT32's limit).
- **No activation.** Nothing needs patching out:
  - the logon-time activation check is XP's winlogon, which the tree lacks; Windows 2000's winlogon, used instead,
    has none;
  - licdll (the license agent) and wpabaln (the reminder balloons) are not in the tree and not built;
  - setup's `Activationrequired()` (`base/ntsetup/syssetup/utils.cpp`) only decides whether to auto-activate and
    whether to put back the "Activate Windows" shortcut; without licdll it says "required", so the shortcut is dropped
    from `syssetup.inx` (data, not code) and OOBE is skipped (unattended setup, as PINT's);
  - the kernel's expiry (`ExpNtExpirationData`) is set only by evaluation media's hives; the build's hives don't.
- **No product key.** XP's key check (`pidgen.dll`, `base/ntsetup/pidgen`) links `shortsig.lib`, `bignum.lib` and
  `rsa32.lib`, which exist only as x86 libraries, so it cannot be built for ARM at all. Its place takes our own
  `pidgen.dll` with the same seven exports (`PIDGenA/W`, `PIDGenSimpA/W`, `SetupPIDGenA/W`, `VerifyPIDSequenceW`) that
  takes any key and returns a well-formed product ID, the way the other missing DLLs get replacements; and the
  unattended answer file gives a fixed placeholder key, so setup never shows the key page (`syssetup/pid.c`: a key in
  the answer file skips the dialog). No change to setup's code.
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
`XRMPFPP_EN`, Windows XP Professional with SP1, 29 August 2002, 6,659 files, complete. Data only, no CD code is used
(`DRIVER.CAB`, `SP1.CAB` and the rest are x86 code). Its names are `layout.inx`'s with the extension's last letter `_`
(`NTCMDSW.CH_`), expanded with `cabextract`/`expand`; Professional's help files end in `W` (Home's in `P`).

The tree has the fonts (`windows/core/ntgdi/fonts`), cursors, most sounds, wallpapers, Luna's bitmaps (packthem makes
`luna.msstyles`), the NLS tables and the setup INFs and hives. From the CD's `I386`:

- help: `NTDEFW.CH_`, `NTARTW.CH_`, `NTCMDSW.CH_`, `WIND_W.CH_`, `GLOSW.CH_`, `HOWTOW.CH_`, `WINDOWS.HL_` and the
  rest of the `*.CH_`, `*.HL_`, `*.CN_` files `layout.inx` names (262 `.CH_` on the CD); `PCHDT_W3.CA_` only if the
  Help and Support Center ever runs (it needs the script engines);
- sounds: `SOUND*.WA_`, `MUSIC.WM_`;
- themes: `LUNA.TH_`, `CLASSIC.TH_`.

## QEMU

QEMU on this machine is emulation (TCG on x86), not KVM, so a boot is slow; the time goes to fewer, better boots:

- scripted boots: build, boot headless with a timeout, read the serial log for the milestone or the bugcheck;
- the gdb stub (`run.sh -gdb`) and `-d int,guest_errors` for the kernel's first steps, before KD works;
- a qcow2 overlay over the built disk (`-snapshot`, `savevm`/`loadvm`), so a test starts after the boots it doesn't test;
- one QEMU at a time (several at once crashed the machine).

QEMU does not model the caches, so instruction cache and TLB maintenance, SMP memory ordering, SDHOST and SDIO, HDMI and
jack audio, and the real USB controller are checked on the Pi.
