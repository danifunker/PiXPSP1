# scripts

The working scripts of the port: what is run day to day to build a component, drive an emulated machine, read
its state and debug it. They used to live outside the repository, in a scratch directory on one machine; a
survey on 2026-12-17 kept the ones below and brought them here.

| Folder | For | Scripts |
|---|---|---|
| [`build/`](build/README.md) | the patch cycle, building components and the kernel, build-order lists | 15, and 5 porting aids in [`build/porting/`](build/porting/README.md) |
| [`runtime/`](runtime/README.md) | a guest or its disk image, whatever machine runs it | 7 |
| [`debug/`](debug/README.md) | gdb through the emulator: addresses, stacks, traces | 30 |
| [`drivers/`](drivers/README.md) | device and driver bring-up | 4 |
| [`hardware/pi4/`](hardware/pi4/README.md) | the Raspberry Pi 4 rig (QEMU `raspi4b`) | 6 |
| [`hardware/arm64/`](hardware/arm64/README.md) | the generic ARM64 virtual machine (QEMU `virt`) | 9 |
| [`hardware/arm32/`](hardware/arm32/README.md) | the 32-bit ARM port in QEMU, by numbered slots | 21 |
| [`hardware/x86/`](hardware/x86/README.md) | a reference x86 Windows XP machine | 1 |
| [`wine/`](wine/README.md) | checking the Wine modules against the Microsoft files they stand in for ([WINE-PARITY.md](../docs/WINE-PARITY.md)) | 4 |

Each folder's `README.md` is a table of its scripts: what each does and why it was written. The tables are
generated from [`MANIFEST.tsv`](MANIFEST.tsv) by `mkreadme.pl`; change the manifest, not the tables.

The build scripts proper (`build/` at the top of the repository) and the tools they call (`tools/`) are a
separate matter: those make the system and the cards. What is here is the loop around them.

## Settings

Nothing here names a path of one machine. `common.sh`, which every shell script sources, takes the build
directory from `build/local.conf` and derives the rest:

| Variable | Meaning | Default |
|---|---|---|
| `PIXP_BUILD` | the build directory: mirrors `work/`, `work64/`, `work86/`, test machines in `tmp/` | `~/pixp-build` |
| `PIXP_LOGS` | where every script writes its log | `$PIXP_BUILD/logs` |
| `PIXP_TMP` | scratch files of a run | `$PIXP_BUILD/tmp/scripts` |
| `PIXP_NTROOT` | links to the reference source trees, made by `build/ntroot.sh` | `$PIXP_BUILD/ntroot` |
| `PIXP_VM` | a second place for large disk images | `$PIXP_BUILD/vm` |

## The usual loop

    scripts/build/ntroot.sh                            # once: the reference trees the patches are read against
    scripts/build/nd.sh begin ported/path/file.c       # open a patched file, edit it ...
    scripts/build/nd.sh end ported/path/file.c         # ... and write the patch back
    scripts/build/lib.sh arm64 path/of/component       # build it (arm, x86 for the other mirrors)
    scripts/hardware/pi4/pitest.sh raspi4b 900 'run:cmd' sleep:10 shot:/tmp/a.png off
    scripts/runtime/rbpull.sh /tmp/out                 # hives, event logs and setup logs off the card image

## State of the move

Checked on 2026-12-17: every script passes its interpreter's syntax check; `build/ntroot.sh`, `build/nd.sh`
(an existing patch reproduced byte for byte) and `build/lib.sh` (one component built) were run from here. The
rest were moved with their paths rewritten to the variables above and have **not** each been run from their
new place; a script that still assumes its old neighbours will say so on first use.

## What the survey did not keep

The scratch directory held 407 scripts (and about 2,000 logs). 97 are here, three of them merged from several
(`lib.sh`, `runlist.sh`, `kernel.sh`). The other 310 were not kept; they stay in the working directory's
archive and are not needed to build or test anything:

| What | About | Why not |
|---|---|---|
| gdb command files, one per bug | 103 | Each sets breakpoints at addresses of one day's kernel for one fault. The reusable ones became the Python scripts in `debug/`. |
| Numbered trial runs (`t83.sh`, `menu-build2.sh` ... `7`, `iis2.sh`, `hivereg3.sh`, `run47.sh`) | 60 | One investigation each, written by copying the previous attempt and changing a line. |
| The first 32-bit rig (`bootinst.sh`, `bootcard.sh`, `keys.sh`, `shot.sh`, `wiz.sh`, `wiz2.sh`, `watch.sh`, `qkill.sh`) | 25 | Superseded by the slot kit in `hardware/arm32/`, which does the same for four machines side by side. |
| Build orders of one day (`chain5.sh` ... `chain15.sh`, `batch.sh`, `cc1.sh`) | 12 | Each lists what to build after the previous step of one bring-up; `runlist.sh` with a list does it. |
| One-time source edits (`pnp.pl`, `dma.pl`, `misc.pl`, `winlong.pl`, and some 60 other Perl programs) | 67 | Each applied one mechanical change to the tree; the result is in the patches. |
| Duplicates of kept scripts (`hang.py`, `sample2.py`, `ps2.py`, `sx2.py`, `ex.py`, `runt2.sh` ... `runt4.sh`, `a32lib.sh`, `x86lib.sh`, `kernelmp.sh`) | 15 | An earlier or slightly varied copy of one that is here. |
| Guest-side command files (`reg.cmd`, `wsh.cmd` ...) | 15 | Commands for one test inside the guest. |
| Tools of the reconstruction notes (`complus-re`, `gdip-re`, `shellport`) | 13 | They belong to research on components without source, not to the daily loop. |

Why there were so many: each new question got a new script instead of an option on an existing one, and
nothing was ever folded back or removed. The rule from here on is that a script is changed in place, takes its
variation as an argument, and is listed in the manifest with its reason.
