# Resume prompt: PiXPSP1, ARM64 port (written 2026-12-06, updated 2026-12-10)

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

**Reached on 2026-12-09:** XP's own USB and HID drivers give the test machine a keyboard and a tablet (OHCI);
"User" **logs on** by typed keys (`scratch/a64/keys.sh WAIT1 WAIT2 OUT.png shift-u s e r ret`), userinit runs,
shows its "Limited Virtual Memory" notice (no paging file on the test disk) and starts
`C:\WINDOWS\Explorer.EXE`. The shell images link with nothing unresolved (explorer, browseui, shdocvw,
shell32, winspool.drv, comdlg32, certcli, WinSCard). Fixed on the way: x18 was not reloaded on a context
switch; dialogs were all in bold (the test hive lacked text setup's font list); message boxes had no width
(what lpk.dll reads inside Wine's Uniscribe analysis, 64-bit layout). All in ARCH-CASES.md.

**Reached on 2026-12-09, evening: the desktop.** The test disk now goes through XP's real setup path
(`A64KRN_SETUP="pixpsetup.exe User"`, about six minutes): side by side assemblies installed by sxs.dll
(common controls 6.0, GDI+), DLLs registered from syssetup.inf, device classes and devices installed from
the INFs, paging file made. The disk it leaves boots to the **Welcome screen** (logonui, duser, GDI+);
`keys.sh 110 90 OUT.png down down ret` selects "User" and logs on; **Explorer runs: taskbar, Start menu,
Recycle Bin**. Found New Hardware comes up for QEMU's virtio devices (no driver: expected).

What it took (all in ARCH-CASES.md, the entries of 2026-12-09): INF files, text setup's directories, every
built driver and a 2 GB disk for the test rig (setup makes a 1.5 GB paging file; on a smaller disk it fills
the disk and registry writes fail, which looked like DllRegisterServer failures); pci.sys keeps its .rsrc;
the name ARM64 in sxs and in the manifests; the image digest of PE32+ DLLs in `tools/xpsxsman.pl`;
`\arm64\asms` as the source of assemblies; Wine's rsaenh built (`make-winelib.sh dlls/rsaenh libs/tomcrypt`).

A sweep of every component of the 32-bit list ran (`scratch/a64/out/full1.lst`, then full2, full3 with the
header-generating directories `pass0.pl` finds): about 1,700 of 1,916 build; what is left is mostly
generated headers still missing (mshtml's types.hdl first) and about 220 pointer-size casts (C4312).
`windows/advcore/gdiplus/engine/pdrivers` must be named in lower case: "PDrivers" makes a second, empty
directory in the tree and GDI+ stops compiling (make-xplib.sh should refuse that; not fixed).

Open: `modemui.dll` missing (a rundll32 box during setup that pixpsetup waits three minutes for);
hlink.dll and userenv.dll do not register; 196 of the 277 files setup registers are not built or do not load;
a host tool run under qemu-arm ends with an assertion in about 25 component logs (not identified);
the selective-suspend stop (GAPS.md); the 32-bit build is not re-verified (pci.sys needs a rebuild there too).

Test-rig traps met on 2026-12-09: a sweep list must keep `IMPLIB=1` on `enduser/stuff/oleaut32` (else XP's
stub replaces Wine's oleaut32.dll; rebuild with `make-winelib.sh dlls/oleaut32`); usp10 is
`make-winelib.sh dlls/usp10 dlls/gdi32/uniscribe`; `kgdb.sh` keeps only the last KGDB_LINES (60) lines;
QEMU's MS OS descriptor turns on selective suspend, which stops the system (GAPS.md; `msos-desc=off`).

**Reached on 2026-12-10: XP's own GUI setup** (`setup.exe -newsetup`) runs on ARM64 in place of pixpsetup:
billboard, assemblies, catalogs, file copy, "Installing Devices", and the wizard's first page (Regional and
Language Options). How to run and watch it:
`A64KRN_SKIPMISSING=1 A64KRN_GUISETUP=1 A64KRN_QEMU="-no-shutdown" A64KRN_SETUP="setup.exe -newsetup"
A64KRN_SECONDS=3 bash tools/a64krn/run.sh` builds the disk (4 GB, one FAT32 partition, the setup source in
`\arm64`, a `$winnt$.inf` the rig writes: never print it), then `scratch/a64/qrun.sh start`, `qrun.sh shot
OUT.png`, `qrun.sh key ret`, `qrun.sh stop` drive a QEMU that keeps running across calls. Setup's logs after
a stop: `MTOOLS_SKIP_CHECK=1 mcopy -i tmp/a64krn/disk.img@@1M ::/WINDOWS/setupapi.log .` (also setuperr.log,
setupact.log). A missing file shows as a "Files Needed" box (Esc skips it, but a skipped file of a device
fails that device: skipping usbui.dll left the OHCI controller without a driver and the keyboard dead on the
first wizard page). Keep only `disk.img` and `disk.installed.img` in `tmp/a64krn` (user's rule).

The measure of parity is `scratch/a64/parity.sh`: every image the 32-bit build has "ok" (BUILD-STATUS.txt)
against the ARM64 mirror. 2026-12-10 morning: 21 missing, 83 linked with names unresolved, of 1,074. Most
of the 83 wait for MFC: mfc42.dll is the VC6 source against the tree's 64-bit-ready MFC 4.2 headers, and
the sources need the 64-bit port the headers already have (`scratch/a64/mfcsync.pl OLDINC NEWINC SRCDIR`
rewrote 120 definitions to the declarations; the rest is compile-driven, `CC_ERRS=40` shows 40 errors of a
failing source). What is left otherwise is in the components 64-bit XP never shipped (System Restore,
DirectAnimation, dx7vb, NetWare, the Help Center): each needs its own pointer-size fixes.

Traps met on 2026-12-10: the port's generator scripts must be run in the ARM64 mirror too
(`cd work64/RASPI/build && bash make-xpduiparser.sh`, `make-xpthemes.sh` done; `make-mesalib.sh`,
`make-mzimeja.sh`, `make-ffmpeglib.sh`, `make-xptscert.sh` not yet); ignored generated sources of the
repository (COM+ catalog data: schemablobs.cpp, sdtfxd_data.cpp, stwiring.cpp) are not carried to the mirror
by `a64lib.sh` and were copied by hand; an image named by two directories is refused by the owner table
(`obj/xp/cache/owner`), which was seeded from the 32-bit one; a "failure" whose only failing source is the
directory's test program (ftpadmin.cxx) fails on the 32-bit build as well and is not a gap.

**Later on 2026-12-10:** setup goes through its first three wizard pages (regional, name, computer name; the
product key of the answer file is accepted without a page) into "Installing Network". Fixed on the way:
usbui.dll and ntprint.dll built; hid.dll and three more DLLs needed a real single-thread libc.lib (it had
been made of the multithread parts); NDIS was still disabled in `tools/a64krn/disk.reg` (stop 0xA in
ndis.sys when tcpip.sys loaded); the kernel's `.rsrc` was discardable, so a bug check showed an empty blue
screen (`make-xpkernel.sh` keeps it now; the 32-bit kernel needs the same relink). Open at the end of the
day: in "Installing Network" netcfgx.dll calls `MprAdminServerConnect` through a delay load that fails
(mprapi.dll imports activeds.dll, which was linked with 35 names unresolved and is not on the disk), a
null call that kills setup's network thread: the stage then hangs. `scratch/a64/out/fix10.lst` (made by
`chain11.sh` from the parity count) rebuilds it and the rest of the list.

Aids written that day (all in `scratch/a64`): `wiz64.sh OUT.png` drives the first three pages and stops at the
next dialog or a blue screen (`WIZ_HOOK=script` runs after the third page: a gdb attach through the monitor's
`gdbserver tcp:127.0.0.1:12451`); `stkname.pl GDBOUT KERNELMAP IMAGEDIR` names a kernel stack dump by the
loaded module list, `uname.pl DUMP IMAGEDIR` a user mode one by the images' preferred bases;
`depcheck.sh DISKLIST IMAGE...` follows an image's imports (delay-loaded too) for DLLs missing from a test
disk; `parity.sh` counts images against the 32-bit build; `c4312.pl` and `argcast.pl` apply the two
commonest 64-bit fixes from a build log; `ov.sh begin|end REL` makes an overlay of a tree file;
`out/arm-only-overlays.txt` lists overlays with an ARM case and no ARM64 one, still to be read.
The rig keeps no staged image of an earlier run any more: a stale ole32.dll in `tmp/a64krn/esp` had hidden
for a day that the build had lost its own to a clobbering directory.

**End of 2026-12-10:** setup got through "Installing Network" (activeds.dll linked, the rig's setup source
has this build's drivers) and into "Registering components", where it stops moving after msutb.dll (next
in syssetup.inf is msimtf.dll); most registrations that fail are DLLs not on that disk yet. MFC links with
nothing unresolved (mfc42.dll, mfc42u.dll, the export lists made again by `tools/mfcdef64.pl` from kept
objects: `KEEP=1`). Parity: 2 missing (dx7vb.dll and tsbvcap.sys, recorded in GAPS.md as not ported) and
31 unresolved. Many of the 31 want a C++ function that another DLL exports under its plain name: the
decorated name gets into that DLL's import library only on its second build (`tools/xpdefdeco.pl` reads
the map of the build before), and 85 such DLLs had been built once. `scratch/a64/chain14.sh` rebuilds
them (`out/fix14.lst`) and then the parity list twice; `out/parity-after14.txt` has the count after it.
Then: a fresh setup run (`wiz64.sh`), and `tools/xpdef64.pl` (32-bit decorated names in export lists) has
no confirmed case yet.

**Night of 2026-12-10, last state:** parity 2 missing (both recorded as not ported) and 19 unresolved
(`scratch/a64/out/parity.txt`: danim, datime, g711codc, three ias DLLs, input, mmcndmgr, mstime, netid,
netui2, ntlanman, qedit, shmedia, spoolss, wbemupgd, wiasf, wmiadap, wmisvc). MFC, mmc.exe and the IIS DLLs
link. Two build-script faults found on the way: an import library rewritten after the link lost the C++
names of its exports (fixed), and the nothrow operators come from the port's `base\crtsup` beside XP's
msvcrt.lib now. **Setup is blocked by a kernel stop** that repeats once the setup source has all drivers:
0xA under CmpMapCmView / CcMapData (GAPS.md, "a stop in the cache manager's mapping of a registry hive").
That is the next thing to find; stop screens show their text now, and `stop4.gdb`-style dumps through the
monitor's gdbserver with `stkname.pl` name the stack.
**2026-12-10, later: the stop was the rig's hives, and setup runs to its end.** The registry stop was not a
kernel fault: version 1.3 hives with version 1.5 subkey lists, written by hivexregedit (GAPS.md has the
whole of it; `tools/hivelf.pl` corrects them, in the rig and in the card scripts). On corrected hives XP's
GUI setup ran to "GUI mode Setup has finished" in 28 minutes and the machine restarted; the installed disk
is `tmp/a64krn/disk.installed.img`. That run was not clean: `SkipMissingFiles`, signing policy Ignore, an
armed Esc for a "Files Needed" box, and 101 "could not register" lines in setuperr.log (66 DLLs not built,
17 built with names unresolved, 17 built that failed). The user's order (2026-12-10): **fix everything
first, the strict run afterwards.** Done since: the rig places files as text setup does
(`tools/a64krn/txtcopy.pl`: wbem, ime, ieuinit.inf, the type libraries) which accounts for most of the 17;
stale uuid.lib/strmbase.lib rebuilt (devenum, qedit, mstime, mmcndmgr, g711codc link); the nothrow operator
delete (three IAS DLLs); `build/make-xpvfw32.sh`; the IIS admin DLLs (iisrsta.h was not made);
`sysoc.inf` without arm32, no SysWOW64 runonce. In hand when this was written: DirectAnimation
(message parameters of pointer size), the W2K msxml.dll (nine of its libraries do not compile for 64 bits
yet), the DLLs whose export lists hold 32-bit decorated names (`tools/xpdef64.pl` works from the map of the
link before: they need a second build; lists `scratch/a64/out/fix23.lst` to `fix25.lst`).
Not looked at: iasrecst.dll throws a C++ exception in DllRegisterServer; the first boot after setup shows
"ieuinit.inf is not found" (the file is placed now, not seen again yet); why a run stalled after msutb.dll
once and not again.
**2026-12-10, afternoon: second finished setup run, and the first logon.** After the fixes above (parity by
`parity.sh`: 2 missing, both recorded, 0 unresolved) setup ran to its end in 16 minutes with 74 "could not
register" lines instead of 101, no failed program start, no arm32.inf. Of the 74, five are files the 32-bit
card has: mpgcodec.ax (the FFmpeg filters are not built for ARM64), activeds.dll (0x80040154), userenv.dll
(DllInstall 0x80041006, the RSoP MOF), eventcls.dll and swprv.dll (0x8000ffff; both failed on the 32-bit
port too on 2026-11-27). Six more are built and do not load (qasf, diactfrm, compatui, dsdmo, dxtmsft,
dpvacm: a dependency missing, not on the 32-bit card either). The installed disk (`disk.installed.img`)
boots to the desktop as Administrator with no error box; classic look, no Welcome screen, no OOBE: not
looked into. The run still had SkipMissingFiles and signing policy Ignore. **The user (2026-12-10): no
further full install for a couple of hours unless everything else is fixed; work from the logs
(scratchpad logs5, copy them out of the disk again if gone) and patch the installed disk.**
**2026-12-10, evening. The user's order of work: 1) themes and icons, 2) WMI, 3) Welcome screen,
4) restart, 5) the additional DLLs, compressed folders among them, 6) Box64 (approved as a source the same
day: its WoW64 processor DLL behind XP's own base\wow64; nothing started).** Done on the installed disk,
without a new install (the user asked for none for some hours): 1) Luna and every icon (visual styles were
off for all 64-bit builds; user32 took only IA64 images for 64-bit ones); 2) WMI (the rig left a second
fastprox.dll in system32); 3) the Welcome screen and a logon of a limited user from it (OOBE runs on neither
port, msobmain.cpp is missing); 4) restart (an uncleared page table page in kernel\mm\arm64\initarm64.c:
`A64KRN_RAMFILL=1` is the test, and it matters on a board); 5) compressed folders open a zip in Explorer;
qasf.dll links. Left of 5): compatui.dll (the single-thread C++ library, base\crts\crtw32\stdcpp\stp: "Native
wchar_t must be defined", 27 files), dxtmsft.dll (dxtrans.dll: TranFact.h not made; msftsrc.lib: f3debug.h
not found), dsdmo.dll (eaxreverb.lib of Creative is a binary no tree has for ARM), diactfrm.dll (D3DX,
binary only), dpvacm.dll (the Voxware header is missing). None of them is on the 32-bit card.
How things were found, worth keeping: a batch file on the disk started from the Run box
(`qrun.sh key meta_l-r ... c shift-semicolon backslash t dot c m d ret`) with its output read back by mcopy;
temporary trace lines that append to c:\tt.log (ERRORTRACE reached no log from repdrvfs); the debugger
attached from the start with hbreak on msvcrt!_CxxThrowException and KiDispatchException; module bases
worked out from return addresses that must follow a call. `a64lib.sh` runs `nd.sh sync`, which writes a
changed working file back into its .ntdiff: restore the .ntdiff after temporary edits of such a file.
The disk in `tmp/a64krn/disk.img` is the patched installed one (accounts User and Second added);
`disk.installed.img` is the state right after setup.
**2026-12-11, night. The user: finish the DLLs, then "get all of the drivers working, like sound and
everything else"; then driver signing and pre-trust as on arm32 (after the drivers).** Done: compatui.dll
(libcp.lib), Device Manager (MMC) opens, and the first network adapter works in QEMU: e100bex.sys on
`-device i82559c`, DHCP and ping (GAPS.md, "the first network adapter", has the six faults it took; the test
needs the private QEMU with slirp and build/qemu/eepro100-rfd-eof.patch). `devcon.exe` is built
(base/pnp/tools/devcon) and on the test disk: `devcon status *` names each device with a problem.
**Not started: the seven drivers of the Pi** (drivers/bcmemmc, bcmeth, bcmsound, bcmusb, bcmv3d, bcmvideo,
bcmwlan: the only drivers of the 32-bit card ARM64 lacks; built there by build/build-nt.sh and
build/make-driver.sh, 39,000 lines; they need a board or QEMU's raspi4b to be tried), sound in the emulator
(neither port builds the WDM audio stack; QEMU has usb-audio, AC97, ES1370), a port INF and catalog for
e100bex, the signing work, a fresh install with all of today's fixes (the user asked for none for some
hours on 2026-12-10; everything since is patched into `tmp/a64krn/disk.img`).
Watch for: a driver that reaches registers through a non-volatile structure pointer (miscompiled, see
GAPS); `IMAGE_FILE_MACHINE_IA64` or `_M_IA64` standing for "64-bit" (three found: icons, RTTI, themes).

**2026-12-11, later. The Pi's drivers, the DLLs, the adapter in setup, signing, Luna's frame.**
- The seven drivers of the Pi compile and link for ARM64 (`drivers/bcmsound/piarm64.h`; components
  `drivers/raspi/<name>`); what a board still needs is in GAPS.md ("the Pi's drivers build").
- The files setup could not register are sorted in GAPS.md ("the files setup registers that were not
  built"): asctrls.ocx, tdc.ocx, tlntsvr.exe, scardssp.dll, slbiop.dll, netsh.exe, slbcsp.dll build now; 50 have no source
  in any tree; dxmrtp.dll, h323msp.dll have source and do not build yet.
- The 8255x adapter is in setup: `drivers/inf/arm64/nete100x.inf`, with `e100bex.sys`, gets layout and
  txtsetup lines in the ARM64 block of `build/make-xptxtsetup.sh`, so the rig's catalogs hold both.
- Signing checked on the installed disk with the policy XP itself defaults to (Warn; the HKLM value cannot be
  set by hand, setupapi restores it): a catalog made by `tools/xpmakecat.pl`, added with `pixpcat add`; the
  adapter removed with devcon and found again installed by itself from nete100x.inf, rank 0x2001 (trusted),
  no prompt, "Driver is running". Two traps of that test: an INF read before its catalog is there keeps
  "unsigned" in its .PNF (delete the PNF); and a Found New Hardware wizard that is open (the virtio disk has
  no driver) holds every later installation until it is closed.
- Luna's caption and frame were a white border fill on every window: ARCH-CASES.md, "Theme data: the parent
  link". Fixed in uxtheme (loader.cpp.ntdiff) and on the test disk.
- The user (2026-12-11): the WDM audio stack is to be built on ARM64 and then backported to the 32-bit
  port. Not started. Still open as well: a run of setup with the policy not Ignore and no skip settings (the
  user holds full installs), Box64 behind XP's WOW64, the virtio disk and the other flagged devices.

**2026-12-11, WDM audio (the user asked for it on ARM64, then backported to the 32-bit port).** The whole
stack compiles and links (GAPS.md, "The WDM audio stack builds"); in QEMU with `-device AC97` the DDK sample
driver installs signed and runs, and wdmaud, sysaudio, splitter, swmidi install. **Next, in this order:**
(1) the logon that hangs with the card present (winlogon in wdmaud.sys SoundDispatch, svchost in a KS create:
GAPS.md, "WDM audio in the emulator"; boot with `scratch/a64/qemu.cmd.ac97` copied to `tmp/a64krn/qemu.cmd`,
`qemu.cmd.net` is the one without the card; `wt.py` for the stacks); (2) aec.sys and the kernel dmusic.sys out
of the port's wdmaudio.inf; (3) a sound played (QEMU's wav file); (4) the 32-bit port. The test disk has the
audio files and three extra catalogs (t13, t15, t17) added by hand with pixpcat; a fresh install gets all of
it from the layout.

**2026-12-11, sound plays in QEMU.** With `-device AC97` the installed system logs on and plays a wave file
to the end (checked against the wav file QEMU writes). Three faults, all in GAPS.md, "Sound plays": aec.sys
and dmusic.sys (no source) out of wdmaudio.inf (the rig does it, tools/a64krn/run.sh; on the test disk their
registry keys were removed by hand), kmixer's create items (`sizeof(&array)`, ARCH-CASES.md), and the AC97
sample's repeated write of the run bit, which QEMU's model does not take. The user decided the DRM key library
stays as it is (it refuses). `tmp/a64krn/qemu.cmd` is the variant with the card now; the test disk has the
kernel of the current build (it had an older one, and the map did not fit). Trace helpers: `irp.py`, `cnt.py`,
`st.py`, `runt*.sh`, `sym.pl` in scratch/a64. **Next for audio:** recording, MIDI, DirectSound on the WDM
device, the mixer programs, USB audio in QEMU (`-device usb-audio`), then the 32-bit port (same INF change in
build/make-xpsetupcard.sh, same kmixer fix) and a WDM miniport for the Pi.

**2026-12-11, the rest of audio.** `sndtest.exe` (ported/sdktools/sndtest: wave, mixer, midi, rec, ds, dscap)
passes every part on QEMU's AC97, and wave, mixer and DirectSound on QEMU's usb-audio; GAPS.md, "The rest of
it". New: usbccgp.sys (drivers/wdm/usb/usbccgp, built on neither port before). The ARM64 audio components,
for a rebuild: drivers/wdm/audio/{backpln/portcls, drm/..., sysaudio, filters/kmixer, filters/splitter,
filters/swmidi, legacy/wdmaud.sys, legacy/wdmaud.drv, usbaudio}, drivers/ddk/wdmaudio/ac97/driver,
drivers/ksfilter/..., drivers/wdm/usb/usbccgp (the names as in scratch/a64/out). Emulator command lines in
scratch/a64: qemu.cmd.ac97 (wav file out), qemu.cmd.ac97none (with an input, for recording),
qemu.cmd.usbaudio; `tmp/a64krn/qemu.cmd` is the AC97 one. The test disk has the rig's wdmaudio.inf and the
catalogs t25 (usbaudio, usbccgp, kmixer, ac97smpl) and t27 (wdmaudio.inf) added by hand.
**Next for audio: the 32-bit port**, then a WDM miniport for the Pi.

**2026-12-11, the WDM audio stack on the 32-bit port.** Built and linked for 32-bit ARM, in
build/xp-components.lst, and tried in the 32-bit emulator on the DDK's virtual device (GAPS.md, "The 32-bit
port has the stack too"). The 32-bit mirror (`pixp-build/work/RASPI`) was synced to this branch for it, the
first time since 2026-12-04: its header pass ran, the audio components and devcon were built, **nothing else
of the 32-bit build was rebuilt or re-verified against the shared changes** (step 5 below still stands).
Helpers: `scratch/a32/a32lib.sh COMPONENT`, `runlist.sh LIST OUT`, the lists audio.lst and ksproxy.lst; the
32-bit emulator through `scratch/vm/cmds.sh` with VM=2 (`xp-inst2.img`, which now has the stack, the
virtual device and the test tools; the disk of before is BigDisk/pixp-vm/xp-inst2.before-wdm.img).
**Open for sound on the 32-bit port:** isochronous transfers in bcmusb (USB audio), a WDM miniport for the
Pi's own audio, a card with the new files.

**2026-12-11, USB audio on the 32-bit port.** bcmusb.sys has isochronous transfers on the DesignWare core
(drivers/bcmusb: usbhost.c, usbbus.c "Isochronous transfers", bcmusb.c) and the USBDI bus interface; QEMU's
usb-audio plays on the Pi 3 machine (GAPS.md, "USB audio on the 32-bit port"). The Pi's drivers are built
as components `drivers/raspi/<name>` (`scratch/a32/a32lib.sh drivers/raspi/bcmusb`; build/make-driver.sh is
the NT 4.0 era script and does not find its trees any more). Test: `VM=2 QNET="-netdev user,id=n0 -device
usb-net,netdev=n0 -audiodev wav,id=a0,path=... -device usb-audio,audiodev=a0" bash scratch/vm/cmds.sh TAG
"c:\t40.cmd@150"`. Isochronous endpoints on the xHCI of a Pi 4 are written (xhci.c XhciIso*, usbbus.c BusXiso*)
and have never run: GAPS.md says what a board has to show. Split transactions for a full speed device behind
the hub of a Pi 2/3 are written too (usbhost.c UsbStartIsoSplit, usbbus.c BusSplit*), their order of things
tried in the emulator by forcing the split path (one line in UsbOpenIsoPipe that sets *Split; BUS_SPLIT_DATA
192 so that QEMU's device takes the parts). **USB_PIPE must not change: bcmeth.sys embeds it** (a field added
to it gave STOP 0xA in bcmeth). **Open, hardware only:** a first run of each of the three paths on a board
(Pi Zero/A+ direct, Pi 2/3 hub, Pi 4 xHCI); no card or update has these drivers yet.

## The Raspberry Pi 4 (2026-12-12: first, before the rest; the user: "the biggest win")

`ARM64.md`, "The Raspberry Pi 4", has the design and what was reached; `GAPS.md`, the section of the same
day, what is open. In short: the port's own firmware for ARM64 (`build/make-arcfw64.sh`, `arcfw\arm64`)
starts the unchanged EFI loader through an EFI face of its own (`fwefi.c`) and hands it the ARC
configuration tree; the HAL knows the BCM2711 without ACPI (`halrpi.c`); bcmemmc is the boot disk; a system
installed in `virt` starts to the Welcome screen in QEMU `raspi4b` on four processors
(`tools/pi4/mkcard.sh`, `run.sh SECONDS`, `shot.sh`; `PI4_MP=1` for the multiprocessor kernel;
`scratch/a64/pi4bug.sh` for a bug check). Nothing has run on a board. Next there: the six other drivers of
the board on the card (bcmusb first: no keyboard or mouse yet, and QEMU's raspi4b has no xHCI to try it
on), a card image for a board (the GPU firmware's files and config.txt with `arm_64bit=1`,
`kernel=arcfw64.bin`), then SETUPLDR and text setup. The Pi 5 comes after the Pi 4.

## Next steps, in order

1. XP's GUI setup through all its wizard pages to the first logon, without `A64KRN_SKIPMISSING` and without
   Esc: each "Files Needed" name and each line of setuperr.log is a component to build or fix.
2. MFC 4.2 for ARM64 (see above), then relink what waits for it (mmc, wordpad, mspaint, the snap-ins).
3. `parity.sh` down to zero; the Wine modules ARM64 lacks (jscript, vbscript, msxml3, msxml2, mciqtz32:
   `scratch/a64/chain7.sh` runs them); Mesa, the Japanese IME, the FFmpeg filters, the Terminal Services
   signatures.
4. Text-mode setup for ARM64 (setup loader, setupdd.sys, the machine lines of txtsetup.sif and layout.inf,
   which are still the Pi's), then a card image and a board.
5. Re-verify the 32-bit build: shared files changed (`make-xplib.sh`, `msvc.sh`, `host.sh`, `xpsxsman.pl`,
   `xpinfarm.pl`, `make-xpasms.sh`, `make-xptxtsetup.sh`, `make-xpthemes.sh`, `pixpsetup.c`, the usp10 patch,
   `sect_attribs.h`, the EH headers); pci.sys needs a rebuild there for its .rsrc; danim.tlb was not copied
   to danim\lib on either port (fixed in make-xplib.sh on 2026-12-10, not rebuilt for 32-bit).
6. Commit and push `arm64` at each milestone (standing permission; never force, never other branches).

## Open items already known

- hlink.dll has no DllRegisterServer (a 32-bit gap as well); userenv.dll's DllInstall fails under pixpsetup.
- COM interceptors and NDR on ARM64 do not carry floating point arguments (GAPS.md).
- The spooler's own environment name is "Windows NT x86" on both ports (splcom.h has no ARM case) while the
  printer setup DLL says "Windows ARM" / "Windows ARM64": not looked at.
- Selective suspend (QEMU's MS OS descriptor) stopped the system once and was not reproduced (GAPS.md).
- A host tool run under qemu-arm sometimes ends with an assertion; `tools/host.sh` retries it.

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
