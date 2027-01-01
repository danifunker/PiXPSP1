# Plan: further processors for PiXPSP1

Written 2026-12-31. **State:** RISC-V is in progress since 2027-01-01 (branch `riscv64`). No code changes for the other three until the user says to start them.

Order set by the user on 2026-12-31. This is long-term work: none of it is expected quickly, so every phase has to leave something that works by itself.

| Order | Port | First machine | Detail |
|---|---|---|---|
| 1 | RISC-V 64 | QEMU `virt`, then Orange Pi RV2 | [riscv-plan.md](riscv-plan.md) |
| 2 | Alpha / AXP64 | AlphaServer ES40 in an emulator | below |
| 3 | MIPS | SGI Indy in an emulator, then Indigo R4K | below |
| 4 | PowerPC | not chosen | below |

What each port has to change, and the quirks found so far: [porting-guide.md](porting-guide.md).

State words, as in the RISC-V plan: **todo**, **source** (written, not built), **built**, **emu** (shown in an emulator), **board** (shown by the user on real hardware).

## To resume: paste this

> We are porting PiXPSP1 to further processors. Read `docs/new-ports-plan.md` in full, then the plan of the port in hand. Ask me whether the hold on code changes is lifted for that port and which open decisions I have settled. Then carry on from the first step that is not done. Update the state columns as you go, and do not mark anything done that was not run.

## Work the ports share

Phases 1 and 2 of the RISC-V plan come first for all four:

- **A platform is any name with a `.conf`**, with no fixed list and no silent ARM64 default (step 1.2).
- **The compiler sits behind one interface** (step 1.3), so a second Microsoft compiler or clang is one more file in `build/toolchains/`.
- **The source compiles with clang** (phase 2). One clang now covers every processor in this plan (see below), so this work pays off four times.

Two further pieces serve the three older processors only:

| Step | Work | State |
|---|---|---|
| S1 | Put back the `_ALPHA_`, `_MIPS_` and `_PPC_` branches XP dropped from shared headers (`nt.h`, `ntos.h`, `ke.h`, `ex.h`, `mi.h`, `ntrtlp.h`, `perf.h`, `atlbase.h`). A scratch version exists in `pixp-build/scratch/nt-cpu-test/ov` and `pixp-build/scratch/axp-test`. | todo |
| S2 | ARC start-up: `osloader` and `setupldr` from XP's ARC code, which the 32-bit ARM port already uses | todo |

## The compilers, tested

Compiled only, on 2026-12-31. **Nothing any of them produced has been run.**

Microsoft's compilers run on Linux through the `tenox7/ntsdk` Docker image. It states no licence, so use it at build time and do not ship it.

Kernel C files, random samples. XP's figures are with the dropped header branches put back in a scratch copy.

| Target | Compiler | NT 4.0 | XP |
|---|---|---|---|
| Alpha, 32-bit | cl 10.10 | 61 of 62 | 19 of 23 |
| Alpha, 32-bit | cl 13.00 | not run | 15 of 22 |
| AXP64 | cl 13.00 `-Ap64` | not run | 18 of 26 |
| MIPS | cl 10.00 | 61 of 62 | 12 of 22 |
| PowerPC | cl 10.10 | 60 of 61 | 10 of 20 |

- **C++ decides it.** The cl 10 compilers lack `bool`, `explicit`, `typename`, `mutable`, explicit specialisation, member templates, `__declspec(uuid)`, `__declspec(align)`, `__FUNCTION__` and `__forceinline`. XP has about 33,600 C++ files, so those compilers cannot build it.
- **cl 13.00 for Alpha has all of these.** Half of an `ole32` sample compiled. GDI, window manager and shell samples stopped on shared headers (S1), so they gave no result.
- **cl 13.00 crashes** ("internal compiler error") on some files, such as `cache/prefboot.c`, at every optimisation level. The cause is not found.

### clang, from `sjljeh/llvm-project`

Commit `d1bab072e8453e7d582dcbb491a38d780aa168d0`, clang 24, built on 2026-12-31 in `pixp-build/scratch/llvm-nt`. Eight of its files each lacked an `#include`; the fixes are in `missing-includes.patch` there. Targets: `alpha`, `alpha64`, `mipsel`, `powerpcle` and `riscv64`, each with `-pc-windows-msvc`.

The same XP kernel files as in the table above:

| Target | Microsoft | clang |
|---|---|---|
| Alpha, 32-bit | 19 of 23 | 20 of 23 |
| AXP64 | 18 of 26 | 22 of 26 |
| MIPS | 12 of 22 | 16 of 22 |
| PowerPC | 10 of 20 | 12 of 20 |

- **Every C++ feature in the list above compiles on all five targets**, `catch` included.
- **XP's own C++ compiles for all four older processors:** 3 of 8 COM files on each, with one header line corrected. The other five stop at `stdid.hxx:108`. GDI, window manager and shell files still stop on shared headers.
- **Run, not only compiled:** small programs with `__try`, `__finally`, an access violation, `catch`, rethrow and destructors, linked with its `lld-link` against NT 4.0's C library and run with `ntrun`, unoptimised and at `-O2`. On Alpha and MIPS every result equals that of Microsoft's compiler. On PowerPC all agree but one: a rethrow at `-O2` destroys an object once more than Microsoft's build, which itself differs from Alpha and MIPS there. It is not known whether the compiler, NT's library or `ntrun` is at fault.
- **Not run:** AXP64, which `ntrun` does not support, and anything on a real NT system. RISC-V structured exceptions run since 2027-01-01 (`tools/rv64/unwind`).

clang is therefore the compiler to plan for on MIPS and PowerPC, and a real alternative on Alpha. Its support for these processors is days old, so expect faults in it. Pin the commit and keep a copy.

## Port 2: Alpha / AXP64

### What there is

| Piece | Where |
|---|---|
| Kernel | XP's tree still has Alpha in `ke` (22,622 lines), `mm` (6,037, and 5,918 for AXP64), `ex`, `ps`, `lpc`, `config`. Windows 2000 has `rtl` and `kd64`. |
| HALs, firmware interface, PALcode, C run-time | NT 4.0 (`nthals/hal*`, `fw/alpha/pal`) |
| A working 64-bit system to compare with | Build 2210 of 2000-03-02 (checked), from the user's NAS: kernel, `ntdll`, loader, HALs including Tsunami (ES40, DP264), and WOW64. Copy in `pixp-build/scratch/axp64-2210`. |
| x86 programs on AXP64 | XP's tree has the translator, `base/wow64/mscpu`: 53,838 lines, with its AXP64 code generator |
| 32-bit reference | Windows 2000 RC2 (2128), free and checked, on the NAS |

### Machines

| Machine | Use | Limits |
|---|---|---|
| ES40 emulator, `ES40-Emu/es40` | AlphaServer ES40: 21264 and Tsunami. Actively maintained, and can be driven by script. | GPL-2.0, so a test tool only. Booting 2210 on it has not been tried. |
| The user's AlphaStation 200 on MiSTer | 21064; it ran NT 4.0 | 128 MB. Build 2210 has no HAL for the 21064, so for 32-bit Alpha only. |

### Open decisions

| # | Question | Recommendation |
|---|---|---|
| A1 | AXP64 or 32-bit Alpha first? | AXP64: the ARM64 port has already made the source 64-bit clean here, and 2210 is a reference to compare with. 32-bit Alpha would run on the MiSTer and use NT 4.0 and Windows 2000 drivers. |
| A2 | Microsoft's cl 13.00 or clang? | Settle it after step 2.3. One compiler for the whole system, since a C++ library cannot mix them. |

### Phases

| Step | Work | Done when | State |
|---|---|---|---|
| 2.1 | Boot build 2210 in the ES40 emulator, then record how: firmware, disk, kernel debugger | It reaches its desktop or stops at a known point | todo |
| 2.2 | S1 for Alpha, then `ntdll`, kernel and HAL built with cl 13.00; find the cause of its crashes | They link | todo |
| 2.3 | The same with clang, and small tests of `__try`, unwinding and `catch` run on 2210 | A1 and A2 are settled | todo |
| 2.4 | Swap our kernel and HAL into the 2210 system, one file at a time | The mixed system boots | todo |
| 2.5 | Our own loader and text setup | Text setup runs to its end | todo |
| 2.6 | Win32k, GDI, user mode, GUI setup | The desktop in the emulator | todo |
| 2.7 | x86 programs through `mscpu` | x86 Notepad runs | todo |
| 2.8 | Real hardware, or the other width | The user's choice | todo |

Step 2.1 changes no source and needs no decision. Step 2.4 is why Alpha is easier to debug than the others: a working system of the same family exists to swap parts into.

## Port 3: MIPS, SGI Indy and Indigo R4K

### What there is

| Piece | Where |
|---|---|
| Kernel | Windows 2000: `ke` (24,777 lines), `rtl` (7,010), `mm` (4,064), never part of a released system. NT 4.0 has the whole processor port, including the C run-time and GDI. |
| Microsoft's SGI HAL | NT 4.0 `nthals/halsgi` (8,679 lines), written for the **Indigo R4000**. NT 3.5 has its REX display driver (`video/sgirex`) and the SCSI driver (`miniport/wd33c93`). |
| Firmware, HAL and drivers for SGI machines | [`irixfans/shoji`](https://github.com/irixfans/shoji), BSD 3-Clause, in Rust, for NT 4.0: little-endian PROMs, and drivers for graphics, SCSI, network, sound and serial |

SGI's own firmware runs the processor big-endian, and NT is little-endian. shoji's firmware solves this on the Indy: it restarts the processor in the other byte order and gives NT an ARC layer.

### Machines

| Machine | NT 4.0 today | Graphics | Emulator |
|---|---|---|---|
| Indy, R4400 | Installs and reaches the desktop **in the emulator only** (the user's `iris-le-test/nt4-indy`) | Newport | iris |
| Indigo R4K | Never started. shoji has a design, `windigo-nt-platform.md`, and no code. | LG1 or Express | QEMU's `indigo-r4000`, an unmerged draft according to shoji. MAME has an IP20 driver, not checked. |

**Indy first, then the Indigo.** By shoji's design notes the Indigo shares the Indy's processor family, memory controller, SCSI, network and serial chips, but differs in its I/O controller (HPC1, possibly big-endian for DMA), interrupt controller, clock chip, serial keyboard and graphics. Only R4000 and R4400 processors can be switched; an R5000 Indy does not start.

Check the memory of any real machine before choosing it: XP needs 64 MB at least, and setup wants more.

### Rules

- **Code may come from shoji, and nothing goes back.** Its rules forbid its authors to open leaked Windows source, so nothing written here, and no facts learned from that source, may reach it.
- shoji's driver interfaces are NT 4.0's. XP's HAL and display interfaces have more entry points, so its HAL is a base to extend, not a file to copy.

### Phases

| Step | Work | Done when | State |
|---|---|---|---|
| 3.1 | Run the exception tests of "The compilers, tested", and larger ones, on NT 4.0 itself. Look at floating point and `-O2` above all. | The test programs pass on the emulated Indy's NT 4.0 | todo |
| 3.2 | S1 for MIPS; kernel and `ntdll` from Windows 2000's MIPS code brought up to XP | They link | todo |
| 3.3 | HAL for the Indy from shoji's, extended to XP's interface | The kernel starts in iris with debug output | todo |
| 3.4 | Loader and text setup through shoji's firmware | Text setup runs to its end | todo |
| 3.5 | Win32k, GDI, user mode, GUI setup; Newport, SCSI and network drivers | The desktop in iris | todo |
| 3.6 | A real Indy | The user starts it from a disk | todo |
| 3.7 | Indigo R4K: HAL from `halsgi` and the Indy's, LG1 display, serial keyboard | The desktop in an emulator, then on the board | todo |

Step 3.6 waits for shoji too: it has never run on real hardware, and it needs a changed firmware chip in the machine.

## Port 4: PowerPC

| Piece | Where |
|---|---|
| Kernel | Windows 2000: `ke` (22,596 lines), `rtl` (8,345), `mm` (3,753). NT 4.0 has the rest, including HALs (`halppc`, `halcaro`, `haleagle`, `halfire`, `halps` and others). |
| Emulator | QEMU `40p`: runs NT 4.0, 192 MB at most |

It is last because it has the same compiler problem as MIPS, no current project that supplies firmware and drivers, and the weakest test machine.

| Step | Work | Done when | State |
|---|---|---|---|
| 4.1 | Choose a machine with at least 256 MB that an emulator can show | The user has chosen | todo |
| 4.2 | The compiler check of step 3.1, on NT 4.0 in QEMU `40p` | The test programs pass | todo |
| 4.3 | Then as MIPS, steps 3.2 to 3.5 | The desktop in an emulator | todo |

## Next actions

None of these changes the source, so they can be done during the hold:

1. Done: the hold ended for RISC-V on 2027-01-01.
2. Step 3.1 of the RISC-V plan, the written page-table design.
3. Step 2.1 above, booting build 2210 in the ES40 emulator.
