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
5. **Setup card.** XP's text and GUI setup on ARC, as PINT 4.0's setup card.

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

Everything is compiled for ARM, so a component the tree has only as x86 libraries is as missing as one it lacks.

Filled from the other leaks or from PINT:

- **winlogon.exe**: not in XP's tree (`ds/security/gina/winlogon`); Windows 2000's (`windows/gina/winlogon`) as the base.
- **mswsock, msafd** (Winsock's provider; nothing networks without them): Windows 2000's `net/sockets/winsock2`.
- **oleaut32** (and stdole2.tlb): NT 4.0's `oleauto`, as PINT builds it.
- **rsaenh/rsabase**: NT 4.0's `windows/base/ntcrypto/scp`.
- **rsa32, bignum** (SHA, MD5, RC4, DES for advapi32, rpcrt4...; x86 libraries only): written anew, on BearSSL (in PINT's IE).
- **winhlp32**: NT 4.0's `win4help`. **mfc42**: PINT's MFC 4.2.

Missing everywhere; written, stubbed or left out:

- **cabinet.dll** (FDI/FCI): text setup and setupapi decompress with it. A new one, or a setup card with expanded files.
- **usp10** (Uniscribe): lpk and riched20 link it. A stub without complex scripts.
- **jscript, vbscript, Windows Script Host, msxml**: the Help and Support Center and parts of the shell use them. Out.
- **fontsub, t2embed, the Type 1 font drivers**: stubs.
- **DirectShow, Windows Media Player, the RDP stack (Fast User Switching may want tsddd), COM+, MDAC, activation
  (licdll), the command-line TCP/IP tools**: out, or later (PINT has ping, tracert, netstat from this tree).
- No ARM in the Direct3D geometry libraries (x86 only); `base/mvdm` and `wow64` are x86 only and skipped.

## From an XP SP1 CD (I386)

The tree has the fonts (`windows/core/ntgdi/fonts`), cursors, most sounds, wallpapers, Luna's bitmaps (packthem makes
`luna.msstyles`), the NLS tables and the setup INFs and hives. The CD gives what it lacks; names are `layout.inx`'s with
the extension's last letter `_` (`NTCMDSP.CH_`), expanded with `cabextract`/`expand`. Data only, no CD code is used:

- help: `ntdefp.chm`, `ntartp.chm`, `ntcmdsp.chm`, `windp.chm`, `wind_p.chq`, `glosp.chm`, `howtop.chm`,
  `whatnewp.chm`, `common.chm`, `notepad.chm`, `mspaint.chm`, `calc.chm`, `sysdmp.chm`, `displayp.chm`, `mouse.chm`,
  `access.chm`, `iexplore.chm`, `windows.hlp`, `winhlp32.hlp`, `windows.cnt`, `winhlp32.cnt`;
  `pchdt_p3.cab` only if the Help and Support Center ever runs (it needs the script engines);
- sounds: `sound*.wav`, `wmpaud1-9.wav`, `music.wma`;
- the themes `luna.the`, `classic.the`;
- OOBE and activation art (`wpa*.jpg`, `oemcoa.jpg`, `mslogo.jpg`...) only if OOBE runs.

## QEMU

QEMU on this machine is emulation (TCG on x86), not KVM, so a boot is slow; the time goes to fewer, better boots:

- scripted boots: build, boot headless with a timeout, read the serial log for the milestone or the bugcheck;
- the gdb stub (`run.sh -gdb`) and `-d int,guest_errors` for the kernel's first steps, before KD works;
- a qcow2 overlay over the built disk (`-snapshot`, `savevm`/`loadvm`), so a test starts after the boots it doesn't test;
- one QEMU at a time (several at once crashed the machine).

QEMU does not model the caches, so instruction cache and TLB maintenance, SMP memory ordering, SDHOST and SDIO, HDMI and
jack audio, and the real USB controller are checked on the Pi.
