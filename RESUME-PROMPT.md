You're picking up PiXPSP1 (this folder, /home/dani/repos/PiXPSP1): a port of Windows XP SP1 (NT 5.1, build 2600) to 32-bit ARM (ARMv7-A) on the Raspberry Pi 2, 3 and 4, built on PINT's ARC firmware and drivers. PINT (/home/dani/repos/PINT_danifunker, branch 1381-danifunker) is the sibling project that ports NT 4.0 and NT 3.5 the same way, and it's the model to follow for layout, build style and conventions.

Read README.md first. It's the plan: the phases, the per-driver table, the gaps in the XP tree and how each one is filled, the decisions already made, DirectX 8.1, and the files to take from the XP SP1 CD. Don't re-ask anything it already settles. Then read PINT's README.md and skim its build/, tools/ntdiff.pl and kernel/ to see how NT 4.0 was ported.

## Where things are

- XP SP1 source: /run/media/dani/BigDisk/src/nt5src/Source/XPSP1/NT. Server 2003 (same NT 5 base, only useful for the Remote Desktop stack): .../nt5src/Source/Win2K3/NT.
- Windows 2000 leak (incomplete; source of winlogon, mswsock, msafd): /run/media/dani/BigDisk/src/windows_2000_source_code/win2k/private.
- NT 4.0 source (PINT builds against it; this project still needs it for the firmware's bases, the jazz video miniport bases, soundlib, oleaut32, rsabase, win4help): /run/media/dani/BigDisk/src/windows_nt_4_source_code/nt4/{private,public}.
- XP SP1 CD (Professional, volume XRMPFPP_EN; data files only, never its code): the NAS, a gvfs mount at /run/user/1000/gvfs/smb-share:server=daninas.local,share=software/Operating Systems/Windows/Windows XP/32-bit/Windows XP.ver.SP1.English.iso. Note the mount is under /run/user/1000/gvfs, not /run/media.
- PINT's build tree is /run/media/dani/BigDisk/pint-build (work/RASPI = a mirror of the repo, work/private, work/public, nt35, XPSP1 symlink). Make this project its own tree on BigDisk the same way.
- arcfw/, drivers/, build/, tools/ and sdcard/ here are copies of PINT's as of 1381-danifunker a9dab85. They still point at the NT 4.0 tree.

## Environment rules (learned the hard way on PINT)

- The root disk (/) is about 97% full. Build outputs and copies go on BigDisk, never on /.
- Everything builds in Docker with Microsoft C for ARM (image tenox7/msvc-arm32; the compiler is installed in BigDisk/msvc-arm32). The scripts expect the repo at /work/RASPI and the NT trees beside it. The repo folder isn't named RASPI, so build from an rsync mirror made from `git ls-files -co --exclude-standard` (rsync's own .gitignore filter breaks on `!` lines). Docker leaves root-owned files in obj/; chown them back with a container.
- The image's Wine and host tools are 32-bit ARM. They need a binfmt_misc entry for ARM ELF with the F flag, and that entry is lost on reboot. sudo doesn't work in Claude sessions, so if it's missing, ask the user to run `docker run --privileged --rm tonistiigi/binfmt --install arm`.
- Docker gives containers a soft limit of 1024 open files, and LIB/LINK then fail with LNK1104. PINT's build/msvc.sh raises it with `ulimit -n $(ulimit -Hn)`.
- Full builds take a long time. Run them in the background and read the log.
- QEMU: only one instance at a time. Running several in parallel crashed the machine. QEMU 11.1.2 is installed (raspi2b, raspi3b, raspi4b; see build/run.sh). It's emulation (TCG on an x86 i5), so make every boot count: scripted headless boots with a timeout that read the serial log, the gdb stub, and qcow2 overlays/snapshots.

## How the user wants the work done

- Same lean structure as PINT: the port's own files, plus `*.ntdiff` edit scripts over the source tree's files. Never commit the source trees, generated files, CD files or Wi-Fi firmware blobs.
- Don't patch OS components to get around a problem. When a driver needs something, do what Microsoft's own drivers of that class do. Processor-port changes as ntdiffs (ke, mm, rtl, headers) are expected. A missing DLL gets a replacement with the same exports (as pidgen.dll and cabinet.dll do in the README), not hacks in its callers.
- Host tools in Perl, shell or C. No Python (the upstream maintainer asked for this on PINT).
- Commit only when the user asks. Use the Co-Authored-By line from the session's attribution reminder. No remote yet; don't push.
- Do as much as possible in QEMU. The user tests on a real Pi at the milestones marked **Pi** in the README, so tell them when one is ready and exactly what to look for.
- Keep the README current as decisions are made.
- Licensing is open (the user is asking PINT's maintainer). Don't publish anything.

## What to do now: phase 0 (headers and build)

1. Set up the build tree on BigDisk for this project, with the XP tree, the NT 4.0 tree and msvc as the scripts need them. Get the copied PINT build scripts running there unchanged first (firmware and drivers against NT 4.0), so you have a known-good baseline.
2. Teach the build scripts XP's build files: `sources.inc`, `dirs`, `makefile.def` conventions, `$(O)`. Take ARM source lists from the Alpha ones the way PINT took them from MIPS (see build/srclist.sh, nmk.awk, riscgate.sed and kernel/*.arm in PINT).
3. Add ARM sections to XP's public headers (winnt.h, ntddk/wdm.h, the nt*.h set, with ntalpha.h as the model; PINT's kernel/inc/ntarm.h and arm.h are the NT 4.0 versions). Generate ksarm.h from a genarm.c reworked against XP's structures.
4. Make the firmware link XP's boot library (base/boot/lib, which has FAT32) instead of NT 4.0's, and switch sdcard/make-sd-image.sh to `mkfs.vfat -F 32`. In QEMU, check that the firmware reads a FAT32 card (its boot menu, and running a program from the card). NT 4.0 itself can't boot from FAT32, because its osloader and fastfat have no FAT32 support, so don't use it for this test.
5. Phase 0 is done when the ntoskrnl libraries (rtl, ex, ke, mm, io, ...) compile for ARM. ke/mm/rtl may compile with stubbed ARM parts at this stage. The real ARM code is phase 1.

Before writing code, give me a short plan for these steps and anything in the README that looks wrong once you've read the trees. Then start.
