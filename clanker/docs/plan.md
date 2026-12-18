# Plan

The high-level plan of the port, as it stood on 2026-12-17. The day-by-day record is in `PLAN-ARM64.md` and
`GAPS.md` at the top of the repository; this is the shape of it.

## What the port is

Windows XP SP1, built from its source tree, for the Raspberry Pi: a 32-bit ARM port (Pi 3, Zero 2 W, Pi 4) and
an ARM64 port (Pi 4, and any standard ARM64 virtual machine with UEFI). One setup card per port, installed by
XP's own text setup and GUI setup. The repository holds patches against the source trees, not the trees.

## What "done" means

- The card installs with XP's real setup: text mode, then the GUI setup wizard, with no manual driver
  installation. Every device of the board is in place when setup ends.
- The Welcome screen logs on a limited account and the Explorer desktop comes up.
- Where the Windows 2000 source and the XP binary differ, the port follows XP.
- A feature that is missing is written out properly or listed in `GAPS.md`; nothing is replaced by a stand-in
  that pretends to work.
- ARM64 matches the 32-bit port in function; the 32-bit card is the measure.

## Order of work

Set on 2026-12-02 for the 32-bit port, and carried over:

1. exFAT: the file system driver, then format and check.
2. x86 programs: on 32-bit ARM an optional layer over Box86; on ARM64, XP's own WOW64 with Box64 as the
   processor and the x86 system DLLs built from the tree.
3. DirectShow filters backed by FFmpeg (LGPL build only).
4. Sound: XP's WDM audio stack, on ARM64 first and then back to the 32-bit port.

ARM64 followed from 2026-12-06: the kernel and HAL, win32k and the Win32 subsystem, setup on the generic
virtual machine, then the Pi 4 with the project's own firmware running the same EFI loader.

## Open on 2026-12-17

- **Stall while files are installed (ARM64).** The signature catalog's database engine sizes its cache from
  the 64-bit address space; a cap was added but the stall is not confirmed gone.
- **Side by side for x86 programs.** An x86 installer cannot get version 6 of the common controls.
- **WinCDEmu.** Installs; the CD-ROM class driver was added for it; a mounted image as a drive letter is not
  yet confirmed.
- **Help and Support, WMI on first boot.** Fixes are in; both wait for a clean install to confirm.
- **Components without source in any tree.** COM+, Indexing Service's native side, the CD burning filter,
  Removable Storage, and others: `GAPS.md`.
- **Backports to the 32-bit port.** The fixes found on ARM64 that apply to both: registry seeding has no
  32-bit counterpart, but the shadow frame buffer, the script fixes and the CD-ROM driver do.
- **Verification.** Several fixes of 2026-12-17 are in the source and on a card but have not been through a
  full install in the emulator.

## How work is checked

- A change is built for one component (`scripts/build/lib.sh`), then tried on an emulated machine
  (`scripts/hardware/`), then on a card on real hardware.
- Full installs are expensive and are run sparingly; an installed image is patched and re-tested in between.
- Before a commit that adds files, `tools/srcaudit.pl` checks that nothing of a source tree has entered the
  repository. `tools/srccheck.sh` checks the outside sources against `sources.lock`.
