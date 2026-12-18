# State of components

Where larger pieces of work stood when last recorded.

These notes were written while the work was done and are kept as they were, edited only to leave out the
build machine and its owner's working arrangements. Dates are those of the work. A path beginning `~/pixp-build`
is the build directory (`PIXP_BUILD`); `<archive disk>` is wherever large old images are kept.

## Rdp terminal services state

*How Remote Desktop / Terminal Services is wired in the port, how to test it in QEMU, and where it stood on 2026-11-23*

the project owner wants RDP into the Pi working (2026-11-23: "once you get RDP up and running, please make an installer for me"). State that evening, on the run 32 install (`pixp-build/xp-inst.img`):

- Works (2026-11-24): listener, logon dialog in the session, logon with the client's name and password (winlogon calls XP's WinStationQueryLogonCredentialsW), desktop, reconnect, qwinsta, shutdown with XP's "other people are logged on" prompt.
- Not XP-like: same user at console and over RDP gets two sessions (no console hand-over). Open: behaviour after several abandoned connections; a one-off restart at console logon.
- Test pitfalls: FreeRDP without /u cancels the connection itself; a blank password is refused by XP over RDP; leave ~90 s between attempts; capture the client window with `xdotool search --name TITLE` + `gst-launch-1.0 ximagesrc xid=...`. Test account in `pixp-build/scratch/rdp-test.env`.

Things that had to be true first (all in GAPS.md, "Remote Desktop"): kernel suite mask 0x110 (TerminalServer + SingleUserTS; rebuild `base/ntos/ex/{mp,up}` THEN `build/make-xpkernel.sh` — the kernel script only links); TS stack modules signed by `build/make-xptscert.sh` (re-run after any relink of rdpwd/tdtcp/rdpwsx/rdpdd/termdd; the card build calls it); session space cached per process in `kernel/ke/arm/tbarm.c` (rebuild `base/ntos/ke/{mp,up}`).

**How to apply:** test with `QNET="-netdev user,id=n0,hostfwd=tcp:127.0.0.1:13389-:3389,hostfwd=tcp:127.0.0.1:10445-:445 -device usb-net,netdev=n0" bash scratch/bootinst.sh`, enable Remote Desktop in System > Remote, then `xfreerdp /v:127.0.0.1:13389 /sec:rdp /cert:ignore` (it opens a window on the owner's desktop; there is no headless X on the host). Probe scripts in the session scratchpad were `rdpprobe.pl` (X.224) and `smbneg.pl` (SMB negotiate); gdb traps: KeBugCheck2, NtTerminateProcess, KiDispatchException from `obj/xp/kernel/mp/ntkrnlmp.map`. Only one gdb can hold port 1235: kill stale `gdb-multiarch` by pid first. See "debug-facts-logon", "qemu-slirp-network-test".

**2026-11-25 (late):** console hand-over works in QEMU: winlogon creates `Local\WinlogonTSSynchronizeEvent` and, on single-session systems, connects an RDP logon to the owner's existing session (connect.c, winlogon.c ntdiffs); not yet on a Pi, not committed that night. The wrong Start menu over RDP is vintrdp's nine-grid decoding (client fault; patch in `pixp-build/rdptest/vintrdp-ninegrid-off.patch`, user's vintrdp repo untouched). Headless test rig: docker image `pixp-rdptest-u` (Xvfb :9, xdotool, smbclient, rdesktop; scripts in `pixp-build/rdptest`: vt.sh, rd.sh, shot.sh, smb.sh; Linux vintrdp builds in `rdptest/vt-target*`), run with `--network host` and the env file mounted. Ubuntu's rdesktop swaps red and blue there (client artifact); FreeRDP 2 aborts on XP's rdpdr; xdotool on the Wayland desktop does not reach FreeRDP. Still open: no clock in a remote session's tray, RDP speed on the Pi.

## First pi boot

*The pre-built XP disk image booted on the owner's real Raspberry Pi (2026-11-19); what they asked for next*

On 2026-11-19 the project owner wrote `xp-pi-test.img.xz` (the QEMU-proven disk with current firmware) to an SD card and reported "First run is successful" on their real Pi: it reached the desktop. They noted it "did say that it was taking a while to setup network connections". Before this, nothing of the port had run on a board.

**Why it matters:** real hardware works for the boot path, SD and USB input; the gap is now usable programs, not bring-up.

**How to apply:** their priority list of programs, in their words: eventvwr, rundll32, taskmgr, mmc, notepad, paint, fontview, credui. They also want existing NT 4.0 ARM applications packaged onto the disk to try (PiNT's, their `nt4ports` repo, their `vintrdp`, tenox7's `ntrdpc`, the games), knowing they may not work. See "program-inventory-request".

## Program inventory request

*User steers by XP's .exe and .cpl list; how to regenerate the built / unresolved / not-built inventory*

the project owner steers what gets built next by user-visible programs: on 2026-11-19 they asked "what other items are we missing ... from the application and control panel list" (earlier: "from the application exe perspective", DLLs follow).

**Why:** programs and control panels are what they try on the Pi; DLL lists are not.

**How to apply:** the inventory is `built.txt`+`gui.txt` vs `code.txt`+`guicode.txt` of `pixp-build/xpcd/report` (tools/xpsetupfiles.pl), filtered to `.exe`/`.cpl`, each checked in `obj/xp/image` for an image and a non-empty `.unresolved`. On 2026-11-19: 81 of 349 .exe built whole, 30 with unresolved names, 238 not built; .cpl 5 built, 2 unresolved, 12 not (later that day desk, timedate, access built). Report it grouped by what the project owner would recognise, and say what blocks each group (MFC, network stack, audio, WMI, IE, Terminal Services). Also wanted in the image: PiNT apps/games incl. tenox7/PINTBALL, default wallpapers/sounds.

## Arch cases log

*ARM64 variant is planned; every per-architecture case added goes into ARCH-CASES.md so it is not rediscovered*

An ARM64 variant of the port is planned (the project owner, 2026-11-29: "I don't want to have to go through this again when we start building ARM64 variant as well").

**Why:** XP's tree has no ARM case; unknown processors fall silently into generic `#else` branches (stdarg.h's va_arg guess crashed autochk and broke printf of 64-bit values). Finding these took a debugging session and two Opus sweeps.

**How to apply:** whenever a case is added for the processor's sake (an `_ARM_`/`_M_ARM` branch, a PROCESSOR_ARCHITECTURE switch, a platform name), add a row to `ARCH-CASES.md` in the repo at that time: where, what the tree does without the case, what ARM got, what ARM64 will need. The sweeps' full reports (with "checked, already handled" and "not covered" lists) are `ARM-SWEEP.md` and `ARM-SWEEP-DX-IIS.md`. See "no-standins-gaps-file".
