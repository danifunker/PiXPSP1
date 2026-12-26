# PiXPSP1: Windows XP SP1 on the Raspberry Pi

A port of Windows XP SP1 (NT 5.1, build 2600) to ARM, built from source: a 32-bit port for the older boards
and a 64-bit (ARM64) port for the Pi 4 and Pi 5 and for virtual machines. XP's own setup installs it from an
SD card: text setup, the GUI wizard, the Welcome screen, Explorer.

It is the sibling of [PINT](https://github.com/tenox7/PINT) (NT 3.5 and NT 4.0 on the Pi), whose ARC firmware,
HAL and board drivers it began from.

**This repository holds no Windows source and no Windows binaries.** It holds the port's own code and edit
scripts (`.ntdiff`) that are applied to source trees you supply. To build a card you need your own copies of
the trees and of the Windows XP SP1 CD, and your own product key.

## What runs where

| Port | Machines | State |
|---|---|---|
| 32-bit ARM | Raspberry Pi 2, 3, Zero 2 W, and the Pi 4 in 32-bit mode | Installs to the desktop. Network (Ethernet, Wi-Fi configured in `config.txt`), sound, USB, Remote Desktop, OpenGL (Mesa), x86 programs through `arm!32` (Office 2003 installs and runs) |
| ARM64 | Raspberry Pi 4 and 5, QEMU/UTM `virt` machines, VMware Fusion on Apple Silicon | Installs to the desktop. The same, with x86 programs through XP's WOW64; on the Pi 5 also NVMe drives (install onto, start from, copy the card to) |

Most testing is done in emulators; what has run on real boards, and what has not, is said card by card in
[`GAPS.md`](GAPS.md). Product activation is not part of the port.

## Where to read

| Read | For |
|---|---|
| [`GAPS.md`](GAPS.md) | the running log: what was found, done and left, by date; the newest state is at its end |
| [`MISSING-COMPONENTS.md`](MISSING-COMPONENTS.md) | what XP has that a card does not: left out on purpose, no source, not built yet |
| [`ARM64.md`](ARM64.md) | the design of the 64-bit port and its targets |
| [`ARM32.md`](ARM32.md) | `arm!32`: x86 programs on the 32-bit port |
| [`ARCH-CASES.md`](ARCH-CASES.md) | every place the code had to tell the processor apart |
| [`GPL-COMPONENTS.txt`](GPL-COMPONENTS.txt) | what on a card is GPL or LGPL, and where its source is |
| [`build/README.md`](build/README.md) | the build: every script and what runs it |
| [`sdk/README.md`](sdk/README.md) | building your own programs and drivers for the port |
| [`docs/`](docs) | plans, sweeps and notes on parts (`PLAN-ARM64.md`, `MESA-PORT.md`, `WINE-PARITY.md`, ...); [`docs/README-detailed-2026-11.md`](docs/README-detailed-2026-11.md) is the long README of the first weeks |

## Where the code comes from

| From | What |
|---|---|
| Windows XP SP1 source tree (yours) | the system itself |
| Windows Server 2003, Windows 2000, NT 4.0 trees (yours) | parts XP's tree lacks: the Remote Desktop stack, `winlogon`, a few programs |
| The XP SP1 CD (yours) | data only: INFs, fonts, help, sounds; and, for x86 programs, its x86 system files |
| [PINT](https://github.com/tenox7/PINT) | the ARC firmware, the HAL it grew from, the Pi's drivers |
| [Wine](https://www.winehq.org) (LGPL) | modules with no Microsoft source: script engines, `oleaut32`, `msxml3` and others (`third_party/wine`) |
| [Mesa](https://www.mesa3d.org), [FFmpeg](https://ffmpeg.org) (LGPL build), Box86/Box64 | OpenGL, media decoders, the x86 processor |
| [ReactOS](https://reactos.org) (GPL) | `diskpart.exe`, built unchanged as a separate program |
| [MZ-IME](https://github.com/katahiromz/mzimeja) (GPL) | the Japanese input method |

## Building

You need Linux with Docker (the compilers run in the `tenox7/msvc-arm32` image), about 100 GB of disk, and:

- the source trees named in [`build/local.conf.example`](build/local.conf.example) (XP SP1, Server 2003, Windows 2000,
  NT 4.0), the XP SP1 CD as an ISO, and checkouts of Wine, Mesa, MZ-IME and ReactOS;
- a product key in a file of your own (never in the repository).

```
cp build/local.conf.example build/local.conf      # then set the paths
tools/srccheck.sh                                 # the trees are the ones the patches were written against
build/pixp.sh --platform arm64 all                # or: --platform arm
build/make-card.sh --platform arm64 --out card.img
```

`build/pixp.sh` has the stages (`components`, `kernels`, `lists`, `card`, ...) and builds one component with
`one PATH`. What a platform ships is `build/manifest/files.tsv`; a card that does not match it is not made.
`build/make-card.sh --strip-key` makes a copy of a card without your product key. A first build from nothing
also needs the steps [`build/README.md`](build/README.md) lists as run by hand.

## Layout

| Place | What |
|---|---|
| `kernel/`, `hal/`, `boot/`, `arcfw/`, `drivers/` | the kernel's ARM layer, the HALs, the loaders, the firmware, the drivers of the boards and of virtual machines |
| `ported/` | everything else of the system: the port's own files, and edit scripts over the trees' |
| `third_party/` | Wine, Mesa, FFmpeg, Box86/Box64 as the port uses them |
| `build/`, `tools/`, `scripts/` | the build, the programs it calls, and the working loop around it (emulator rigs, debugging) |
| `apps/`, `sdk/`, `sign/`, `sdcard/` | recipes of the bundled programs, the SDK, driver signing, what a card holds beside Windows |
| `docs/`, `clanker/docs/` | documents; an assistant's working notes |

## Licence

The port's own code is under the MIT licence ([`LICENSE`](LICENSE)). Parts taken from other projects keep
theirs ([`GPL-COMPONENTS.txt`](GPL-COMPONENTS.txt), `licenses/`, `third_party/`). Windows is Microsoft's: nothing
here gives a right to it, and a card built with this repository contains Windows built from Microsoft's source
and files of Microsoft's CD.
