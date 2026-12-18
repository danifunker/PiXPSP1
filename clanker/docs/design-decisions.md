# Design decisions

The choices that shape the port, each with its reason.

These notes were written while the work was done and are kept as they were, edited only to leave out the
build machine and its owner's working arrangements. Dates are those of the work. A path beginning `~/pixp-build`
is the build directory (`PIXP_BUILD`); `<archive disk>` is wherever large old images are kept.

## Arm64 port decisions

*ARM64 port started 2026-12-04 on branch arm64; same tree with arm64 dirs; UEFI+ACPI generic; Pi stays the main target; Fusion/Qualcomm later*

the project owner started the ARM64 port on 2026-12-04 ("cut a new branch and start working on it"), ahead of the remaining items of "roadmap-after-card87" (FFmpeg DirectShow filters, sound drivers).

Decisions (decided 2026-12-04):
- Same repository and tree, `arm64` directories beside `arm`; work on branch `arm64` (cut from `mesa-opengl` at 3d1721d). Shared fixes should stay usable by the 32-bit build.
- The name stays PiXP: the Raspberry Pi is the main target. VMware Fusion on Apple Silicon and "maybe" Qualcomm laptops are wanted but "can come later".
- x86 on ARM64: the project owner wants to use the translator that Wine's WoW64 interface takes (BTCpu* contract; FEX or Box64's wowbox64) instead of the Box86 glue of "x86-emulation-optional". My plan, not contradicted: XP's own WoW64 source for the thunks, Wine only as reference for the BTCpu interface (see "wine-last-resort").
- My recommendation, accepted implicitly ("Ok great"): loader on UEFI + ACPI from the start, bring-up in QEMU `virt`; Pi 4/5 through UEFI firmware. Apple Silicon and new Qualcomm cores have no 32-bit ARM mode, so a full native ARM64 user mode is needed.
- the project owner can test on hardware only at weekends: see "testing-requests-hardware-only".

**How to apply:** design notes go in `ARM64.md` in the repo; every per-processor case still goes in `ARCH-CASES.md` ("arch-cases-log").

Loader (2026-12-04, my decisions while writing it, the project owner not yet asked; details in `ARM64.md`):
- What to boot comes from the firmware's boot entry if it has Windows' options, otherwise from `BOOT.INI` on the partition the loader came from (the PC's menu). Tell the project owner this is my choice when reporting; they may want something else.
- The loader needs firmware at exception level 1. The Pi's UEFI firmware runs at level 2: open item before any Pi test (logged in `GAPS.md`).
- Tests: `tools/a64unwind/run.sh` (run-time library) and `tools/a64ldr/run.sh` (loader with a stand-in kernel), both in QEMU `virt` under EDK2.

the owner's instruction on pace (2026-12-04, twice: "why did you stop?", "please don't stop until we have something"): on this port, keep working from one milestone into the next without ending the turn to ask; report at real results.

Order of work (decided 2026-12-06): win32k and the Win32 subsystem for ARM64 first; the 32-bit build is re-verified against the shared changes only once ARM64 boots (to a desktop). Do not interrupt the ARM64 work for it.

**Pi 4 first, own firmware (decided 2026-12-12).** the project owner called ARM64 on the Pi "the biggest win" and moved it ahead of the remaining ARM64 gaps (x86 emulation, FFmpeg filters, IME). Board order: Pi 4 first (the project owner can test on one), Pi 5 afterwards (needs RP1/PCIe drivers, no QEMU model). Boot route: asked UEFI firmware (pftf/RPi4) or own firmware, the project owner chose "Own firmware, like 32-bit": an ARM64 counterpart of `arcfw.bin`, no third-party UEFI on the card, no ACPI on the Pi, rehearsed in QEMU `raspi4b`. This replaces "Pi 4/5 through UEFI firmware" above; UEFI+ACPI stays for QEMU virt and later PCs/VMs. the project owner also allowed downloading the pftf RPi4 UEFI zip (reference only now; not needed for this route).

**EFI loader on the Pi's firmware: confirmed by the project owner (2026-12-12, "Yes, EFI loader").** The Pi 4 uses the same `osloader.efi` as every ARM64 machine; `arcfw64.bin` answers its EFI calls and hands over the ARC configuration tree. Not an ARC flavour of the loader. Test rig: `tools/pi4/` (mkcard.sh, run.sh, shot.sh) and `pixp-build/scratch/a64/pi4bug.sh`; state in `ARM64.md` "The Raspberry Pi 4" and the Pi 4 section of `GAPS.md`.

**No board test of ARM64 until the main drivers are in (decided 2026-12-12):** "Wait for USB, we should get all the main drivers in before starting ... we need usb, video, etc". Do not offer a Pi 4 test card before bcmusb, bcmvideo, bcmeth, bcmwlan, bcmsound (and bcmv3d) are on it.

**2026-12-14:** the work moved to a new branch, `arm64-continue`, cut from `arm64`.

## Arm64 two targets

*ARM64's two big targets are the Pi 4 and ARM64 virtualization with standard UTM/QEMU; one card/image must serve both with drivers pre-installed*

the project owner (2026-12-13): "it's Pi4 & arm64 virtualization as the two big targets". The same card/image is to work
on a Raspberry Pi 4 and in standard UTM / QEMU, with USB, display, network etc. pre-installed, including in
text-mode setup.

**Why:** the project owner asked whether the Pi card "will work with standard UTM / qemu as well"; on that date it only
ran in my own rig's QEMU `virt` (legacy devices: LSI 53C810, OHCI, i8255x with a QEMU patch, AC97, ramfb, GICv2,
TCG, and the firmware booting from a second virtio copy of the disk), not with what UTM/stock QEMU offer.

**How to apply:** measure the virtualization target against stock QEMU and UTM defaults (a boot disk the firmware
and XP both read, xHCI, a network adapter that works in unpatched QEMU, GICv3, KVM/HVF), not against
`tools/a64krn`'s device set. Do not call the virtualization side done on the rig alone. See
"arm64-port-decisions", "pi-devices-baked-in", "fix-tools-dont-work-around".

## Arm64 parity goal

*The ARM64 port is to reach functional parity with the 32-bit ARM (ARMv7) port; user, 2026-12-09*

On 2026-12-09, after the ARM64 build first reached the desktop in QEMU, the project owner said: "Fix all the items ... then try to get official xp setup working", and later that night: "We want this entire project to match functional parity with the armv7 version" and to keep working unattended on getting "everything resolved and built".

**Why:** the 32-bit ARM port is the finished reference: its card runs XP's text-mode and GUI setup and carries about 3,900 files.

**How to apply:** measure ARM64 against the 32-bit card, not against "it boots": the file list of the 32-bit card (`pixp-build32/obj/xp/card-files.txt`) against the ARM64 setup source (494 files missing on 2026-12-09), every component of the 32-bit build built, XP's own setup (text mode and the GUI wizard) instead of pixpsetup, then the board. See "arm64-port-decisions", "test-account-and-finish-line", "two-test-images-on-ssd".

## X86 emulation optional

*arm!32 (x86 programs on the port) — shape, translator and where the x86 DLLs come from, as the project owner decided 2026-12-03*

x86 Windows programs on the ARM port: the owner's name for it is **arm!32** (after FX!32). Design and state: `ARM32.md` in the repo.

Decisions by the project owner, 2026-12-03 (answers to the four questions of ARM32.md):

1. **WoW64 shape**: the x86 program runs with the x86 DLLs of Windows, all translated; only system calls cross to native code. Not FX!32-style jackets.
2. **Box86's translator from the start** (not Microsoft's mscpu first). Tree: `~/pixp-src/box86` (MIT).
3. The x86 DLLs come from the owner's XP CD and are **part of the default build and installation** (the project owner asked "can we source them as part of the default installation and build?"), not something setup asks about. **But it must be removable after installation** ("But will allow removal of this layer post install?"): my plan is an entry in Add/Remove Windows Components that takes the x86 files and the layer away again.
4. **"Reimplement the VB run-times" is off the list**: msvbvm50/60, Jet/MDAC, Web Folders, text converters, Spider run as the CD's x86 files under arm!32.

**Why:** 2026-11-18 the project owner asked for it as optional, "not something every part of the system depends on"; that still holds for the native system (my reading: nothing ARM may need the x86 side to work), though the files are now installed by default.

**How to apply:** no core component may depend on arm!32; see "deferred-components", "wine-as-source", "roadmap-after-card87".

## X86 wow64 build

*x86 programs on ARM64 — XP's own WOW6432 x86 DLLs built from the tree (user's choice 2026-12-16); mirror work86, test helpers, design decisions; x86 Notepad ran in QEMU 2026-12-16*

the project owner chose (2026-12-16, answer "1.") to build the x86 system DLLs of WOW64 from the XP tree with an x86 compiler, as Microsoft did (the `wow6432` directories), over keeping the CD's DLLs and hand-converting csrss messages. That answer was also the word for downloading the x86 MSVC toolset (`build/get-msvc-x86.sh`).

**Why:** XP's WOW64 x86 DLLs talk to the 64-bit csrss/LSA through wow64.dll; the CD's x86 DLLs send 32-bit messages. All other x86 DLLs are the CD's own, unchanged (XP64's design).

**How to apply:**
- x86 build: third mirror `~/pixp-build/work86/RASPI` (PIXP_ARCH=x86, obj on <archive disk>/pixp-build86), same `make-xplib.sh`; one build stream there too ("one-build-stream"). `bash ~/pixp-build/scratch/x86/x86lib.sh COMPONENT...` builds and prints a line each (logs in `scratch/x86/out`). After changing only a build script, run with `NOCACHE=1` (the cache keys on sources, not scripts). `LIBSHOW=1` lists the link's libraries.
- Processor: Box64 (`~/pixp-src/box64`, `build/make-wow64cpu.sh` in the ARM64 mirror, see "box64-as-source"); output in `work64/.../obj/xp/box64cpu/wow64cpu.dll`.
- Test on the QEMU virt guest: `bash ~/pixp-build/scratch/a64/x86run.sh [SRC=::/DST ...]` (env PROG, RUN) stops the guest, copies files, boots, attaches `exsx.py` (exceptions and system calls of X86* processes), types the program in the Run dialog. The tracer's kernel addresses are hard-coded: refresh from `ntkrnlmp.map` after a kernel relink. A gdb killed without detach leaves the VM paused. CD x86 files: `scratch/x86/cdget.sh` (CLOSE=1 follows imports).
- Design decisions made 2026-12-16 (mine, not the project owner's): an x86 process reserves 2–4 GB only; system-chosen addresses stay below 2 GB; ARM64 DLLs and Box64's memory live above 4 GB; x86 user32 matches the 64-bit user32's client procedures by low 32 bits.
- State and next steps: PLAN-ARM64.md rows W0–W7. Not yet on any card or in setup; x86 SxS assemblies (comctl32 v6) and rpcrt4 not built.

## Sxs approach

*Side by side assemblies go through XP's own installer (user's choice); how it is wired*

On 2026-11-19 the project owner chose, of the options I laid out, "A": side by side assemblies built as XP's build places them and installed by XP's own `sxs.dll` in the setup pass, with unsigned catalogs — not a WinSxS tree pre-made on the host. They consider SxS an important XP feature needed "for most apps".

**Why:** it keeps XP's code doing the work (directory names, registry), and carries over unchanged to real GUI setup.

**How to apply:** new assemblies go into `build/make-xpasms.sh` (asms tree: manifest via `tools/xpsxsman.pl`, catalog via `tools/xpmakecat.pl`); `pixpsetup` installs `<source>\arm\asms`. Images get their manifest resource from `make-xplib.sh` only when relinked. Things I learned the slow way: sxs checks a DLL's hash as imagehlp's PE digest (not the file's SHA-1); a `.cat` must exist but is not verified while setup is in progress; the policy assembly is needed for a 6.0.0.0 dependency to resolve; `pixpsetup /asms` plus scratch/asmsrun.sh tests an install in ~10 minutes instead of a 30-minute setup pass.

## D3d option a

*Direct3D on the GPU: user chose option A (2026-12-02); pixpd3d8.dll is the device on OpenGL for D3D 6/7/8; how to test it and its switches*

the project owner chose option A of D3D-GPU-OPTIONS.md on 2026-12-02 ("Yes go with that recommendation").

`pixpd3d8.dll` (ported/multimedia/directx/dxg/swrast/pixpd3d) is a D3D8 software-device DLL written on the raw callbacks that draws with OpenGL; d3d8.dll maps D3DDEVTYPE_HAL to it, d3dim700.dll/d3dim.dll take it as HAL provider, ddraw.dll tells it of locks and blits (DDPixpRegister). Microsoft's dx8sddifw.h framework does not compile with the current compiler: do not retry it.

**How to apply:**
- Test with `ddtest d3d8hal|d3dhal|d3d3hal [seconds]` and `irrtest d3d8`; trace with PIXPD3D_TRACE=1 (pixpd3d8.log in the current directory).
- Frames are shown by OpenGL only on a 3D core; the emulator (softpipe) keeps the GDI path unless PIXPD3D_PRESENT=1 (0 forces GDI on a board). Test both in the emulator when touching the present path: softpipe is ten times slower by OpenGL, which is expected, not a fault.
- DirectDraw's emulated Blt/BltFast read system-memory surfaces without InternalLock: any lazy read-back needs the explicit PixpSurfaceRead calls in ddsblt.c/alphablt.c.
- Reporting pixel shader caps makes programs call D3DX's assembler, which the port's d3dx8.lib does not have (returns error text).
- Open pieces are listed at the end of D3D-GPU-OPTIONS.md. See "driver-signing-port" for shipping it in a zip.

## Driver signing port

*The port signs its own files (test root + catalogs); update zips with drivers must carry a catalog and add it with pixpcat; never tell the project owner "nothing is signed"*

The port has its own driver signing: `build/make-xpsetupcard.sh` makes a test root and signer (obj/xp/sign, key never leaves the build machine), `tools/xpmakecat.pl` signs nt5.cat/nt5inf.cat of every card, setup installs the root. Files that came with a card verify ("trusted").

the project owner (2026-12-02): "the port should treat its own driver files as trusted we NEED this before proceeding with any testing". A one-off registry edit on one image was rejected as not repeatable.

**Why:** it was once wrongly reported that nothing in the port is signed, after a Found New Hardware wizard came up; the real cause was drivers copied from an update zip that were in no catalog (and not in the Windows source).

**How to apply:**
- Any update zip that brings a driver (.sys) or INF must also bring a catalog of its files (`perl tools/xpmakecat.pl -osattr 2:5.1 -sign $K/signer.key $K/signer.cer $K/testroot.cer OUT.cat FILES`) and run `pixpcat add OUT.cat` (ported/sdktools/pixpcat; also `pixpcat verify FILE`, `pixpcat list`), and copy the drivers to the Windows source `arm` folder.
- Since 2026-12-02 setupapi honours policy Ignore in server-side installs (fileutil.c, fileq4.c); the policy comes from the card's answer file, so it is in every install.
- Catalogs in CatRoot have the system attribute: `dir` / `mdir` need /a, -a (I mistook the folder for empty once).
- See "fix-real-setup-not-switch", "emulator-test-pitfalls".
- ARM64 (2026-12-11): checked on the installed test disk with policy Warn; the rig's catalogs come from `tools/a64krn/run.sh` (same key). Two traps when testing by hand: an INF parsed before its catalog was added keeps "unsigned" in its .PNF (delete `inf\NAME.PNF`); an open Found New Hardware wizard blocks every later device install until closed. The HKLM policy value cannot be set with reg.exe (setupapi restores the default).

Added 2026-12-17 (supersedes "key never leaves the build machine"): the project owner decided the port's signing key is to be PUBLIC and in the repository ("we need to commit the private signing key INTO the repository altogether. It should be public."). It is in `sign/` (testroot/signer .cer and .key), pushed; `build/make-xpsetupcard.sh` copies it to `obj/xp/sign`. Do not treat these key files as secrets any more (still never print key material needlessly). A second, also public, developer key for third-party drivers is in `sdk/driversign/` (`sign-driver.sh OUT.cat FILE...`); GUI setup installs its root as `pixpdev.cer` after `testroot.cer`; WinCDEmu is signed with it. The second root is not yet verified by an install.

## Wdm audio both ports

*Build XP's WDM audio stack (not only the legacy bcmsound driver); do it on ARM64 and backport to the 32-bit port*

the project owner asked on 2026-12-11: "Don't forget later to also build the WDM style sound drivers, and that will have to be backported to the arm32 version as well."

**Why:** neither port builds XP's WDM audio stack (portcls, sysaudio, kmixer, wdmaud, usbaudio, the KS filters); sound on the 32-bit port is the port's own legacy driver bcmsound.sys with bcmsnd32.dll. Without the WDM stack there is no USB audio and no sound in QEMU virt.

**How to apply:** a later task, after the driver work in hand. Source is in the XP tree under drivers/wdm/audio and drivers/ksfilter (ks.sys and stream.sys are built already). Do it on the `arm64` branch first, then carry it to the 32-bit build (main); my reading is that "backport" means the same components built and installed there, not a separate implementation. QEMU has usb-audio, AC97 and ES1370 to test against. See "roadmap-after-card87" and "arm64-parity-goal".

User decision (2026-12-11): the sourceless DRM key library (pkcryptk) stays a port version that refuses every operation; "not sure drm audio is important now in this port". Do not reverse engineer it unless asked.
Backport notes for the 32-bit port: the kmixer create-item fix (sizeof(&array)) and the removal of aec.sys/dmusic.sys from wdmaudio.inf apply there too (GAPS.md, "Sound plays").

State 2026-12-11: done on both ports (stack builds, in xp-components.lst; ARM64 tested on QEMU AC97 and usb-audio, 32-bit on the DDK's virtual device msvad via `sndtest`). The 32-bit mirror is built with `pixp-build/scratch/a32/a32lib.sh`. What 32-bit still lacks for real WDM sound: isochronous transfers in bcmusb (USB audio) and a WDM miniport for the Pi's own audio.

USB audio on 32-bit (2026-12-11): bcmusb.sys got isochronous transfers on the DesignWare core (interrupt-driven, usbbus.c) and plays through QEMU's usb-audio on the Pi 3 machine. Still hardware-only work: split transactions for a full speed device behind the on-board hub of a Pi 2/3 (every USB sound device there), isochronous endpoints in xhci.c for the Pi 4. The Pi drivers build as components `drivers/raspi/<name>` (not build/make-driver.sh).

2026-12-11, later: bcmusb also has isochronous code for the Pi 4 xHCI (polled by the child thread) and split transactions for a full speed device behind the Pi 2/3 hub. Neither has run on a board; all three paths (direct, hub, xHCI) need the owner's hardware test, and no card/update contains them yet. USB_PIPE (usbhost.h) is embedded by bcmeth.sys: never change its layout (doing so gave STOP 0xA in bcmeth).

## Wifi config txt

*Wi-Fi stays configured in config.txt (PiNT style) and appears to XP as plain Ethernet; no XP wireless layer*

Wi-Fi on the Pi is handled at the driver/firmware level as in PiNT: bcmwlan.sys reads `wifi_ssid`, `wifi_password`, `wifi_security`, `wifi_country` (and `debug_wifi=1` → C:\WLAN.LOG) from C:\CONFIG.TXT and presents an Ethernet-like (802.3) adapter to XP.

**Why:** the project owner said (2026-11-20) that doing it in the Windows XP layer (Wireless Zero Configuration, network list UI) "seems more complicated" and asked to "just report it as an ethernet like connection for now defined via config.txt".

**How to apply:** do not build wireless OIDs, wzcsvc integration or a network-picker UI for Wi-Fi unless the project owner asks. The chip firmware files are not in the repo; the setup card takes them from `WLANFW` (default: pint-build's `WINNT/System32/Drivers/BCMWLAN`). See "first-pi-boot".

## Serial console

*How to drive a real Pi (or QEMU) over the serial debug cable — headless/EMS on the PL011 plus tools/serialterm.pl*

Since 2026-11-18 the port has serial bluescreen and remote control, for driving the owner's real Pi 3 over a debug cable (UART0/PL011, GPIO 14/15, 115200 8N1).

- Firmware console goes to serial when no USB keyboard is attached; loaders then pass a headless redirection block; kernel headless terminal runs on the PL011 (`kernel/init/port.c.ntdiff`); `sacdrv.sys` gives a `SAC>` prompt in the running system.
- `tools/serialterm.pl run|screen|tail|key|wait` is the scripted terminal (works on `/dev/ttyUSB0` and on a QEMU `-serial unix:` socket). Prefer it to VNC screenshots for text setup and bug checks.
- Verified in QEMU only (menu, loader, text setup keys, forced bug check, SAC). GUI setup and desktop are not on serial.

**How to apply:** find the tty device, start `serialterm.pl run`, then use wait/key/screen. See "missing-user-mode-sources" for what still blocks logon.

## Pi devices baked in

*Pi hardware must be pre-installed by setup with signing auto-accepted, never installed by hand - on ARM64 as on ARM32*

All of the Pi's devices (SD, USB keyboard/mouse, display, sound, 3D, Ethernet, Wi-Fi) must be pre-installed as part of the setup process: "We should NEVER need to manually install this hardware, it needs to be entirely baked in, and the signing needs to be auto-accepted the same way we are doing the arm32" (decided 2026-12-12).

**Why:** the project owner rejected my suggestion that an administrator could install the network adapters through the Found New Hardware wizard on a first ARM64 board card, and the hand-made test card (`tools/pi4/card.reg`) that only starts devices through the critical device database.

**How to apply:** on ARM64 use the 32-bit port's mechanism, not a fixture: the Pi's entries of hivesys.inx/hivesft.inx/txtsetup/layout, the `drivers\inf\raspi*.inf` in the signed catalogs GUI setup installs, the port's test root trusted and policy as on 32-bit ("driver-signing-port"). Never offer a wizard, a prompt or a manual step as the way a board device gets installed. A board card is not offered until this holds ("arm64-port-decisions").

## Typelibs from cd

*Type libraries embedded in DLL resources are extracted from the XP CD's binaries, by the owner's decision*

Type libraries (`.tlb`, e.g. `shldisp.tlb` in shell32) are taken from the TYPELIB resources of the XP SP1 CD's x86 images, not built.

**Why:** our MIDL runs under Wine on the host and cannot write type libraries; Wine's widl needed per-file fix-ups. On 2026-11-18 the project owner chose "Extract the type libraries from the CD" over fixing up widl. A type library is interface description data, processor-independent, so this stays within the "CD data only, never its code" rule.

**How to apply:** `tools/xptlb.pl IMAGE [ID OUT]`; `build/make-xplib.sh` calls it automatically when RC reports a missing `.tlb`, using the CD image of the same name from `pixp-build/xpcd/code/files`. Don't spend time making widl or MIDL produce them. See "reverse-engineering-ok" and "wine-as-source".

## No activation

*PiXPSP1 has no Windows Product Activation; licdll is a same-export "activated" replacement*

the project owner wants XP activation disabled entirely in PiXPSP1: XP's activation servers no longer exist (the OS is 25 years old).

**Why:** activation can't be completed anymore, and XP's WPA engine isn't in the source tree (prebuilt obfuscated x86 binaries copied by `tools/postbuildscripts/scp_wpafiles.cmd`), so it couldn't run on ARM anyway.

**How to apply:** when winlogon/setup need activation (phase 3), supply `licdll.dll` as a same-export replacement reporting "activated, no grace period"; keep `config\cmwpa.c`'s NtLockProductActivationKeys returning XP's values with no key locking. Don't port or emulate WPA checks. README Decisions records this.

## Align with xp welcome screen

*User wants the port to behave like XP (not W2K) where sources differ, and the XP Welcome logon screen is a must-have*

Where the port uses Windows 2000 source for a component XP lacks source for (winlogon above all), align its behaviour with the XP SP1 binary, and treat the **XP Welcome screen** (friendly logon UI, with Fast User Switching behind it) as a required feature, not an optional extra.

**Why:** on 2026-11-18 the project owner said "drop it try to align closer with WinXP" (about W2K-only auto-enrollment in winlogon) and "I really want the Windows XP Welcome screen, that's one of the defining features".

**How to apply:** when W2K code does something XP's binary doesn't (or lacks something it does), follow XP: check the CD binary's imports/strings (report: the archive disk `pixp-build/xpcd/report/winlogon-xp-imports.txt`). For the Welcome screen: msgina (XP source), `logonui.exe` and shgina (shell/ext/logonui, shgina), DirectUI/duser, uxtheme + Luna, and winlogon's calls to msgina's private `Shell*` ordinals (ShellStatusHost*, ShellIsFriendlyUIActive, ShellSwitchUser...). Classic logon dialog first only as a stepping stone. See "missing-user-mode-sources".

## No standins gaps file

*User wants missing pieces written out correctly, not minimal stand-ins; skipped features go in GAPS.md*

When a dependency is large or has no source (gdiplus, parts of lsasrv, the themes service were the examples I
gave), do not put in a minimal same-export stand-in: build or write the real thing, and log any feature that is
skipped or differs from XP in the gaps file (`GAPS.md` at the repo root, created 2026-11-18; `SETUP-GAPS.txt`
is a generated file list and cannot hold notes).

**Why:** the owner's answer on 2026-11-18, when asked whether minimal stand-ins listed as debt were acceptable
for the Welcome screen work: "No, I want you to write them out correctly, if there are any features you are
skipping log them to the gaps file."

**How to apply:** For the logon/Welcome/shell work and, by my reading, the port in general. Existing agreed
exceptions stay ("wine-as-source", "missing-user-mode-sources", "deferred-components", "no-activation").
