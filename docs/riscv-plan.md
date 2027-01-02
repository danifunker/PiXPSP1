# Plan: PiXPSP1 on RISC-V 64, Orange Pi RV2 first

Written 2026-12-31. **State: in progress** since 2027-01-01, on branch `riscv64`, when the user lifted the hold on code changes for this port alone. What is shared is kept usable for Alpha, MIPS and PowerPC.

First of four ports: the order, and the work they share, are in [new-ports-plan.md](new-ports-plan.md).

This replaces `OrangePiRV2-RESUME-PROMPT.md` for work in this repository. That prompt was written for a separate LiberNT session and tells its reader to stay out of PiXPSP1, so do not paste it here. The hardware facts in `OrangePiRV2-rv2-handoff.tar.gz` still apply.

State words: **todo**, **source** (written, not built), **built**, **qemu** (shown in an emulator), **board** (shown by the user on the RV2).

## To resume: paste this

> We are porting PiXPSP1 to RISC-V 64, with the Orange Pi RV2 (8 GB) as the first board. Read `docs/riscv-plan.md` in full, then the documents it lists under "Read first". Work on branch `riscv64`. Carry on from the first step in the plan that is not done. Update the state column as you go, and do not mark anything done that was not run.

## Read first

1. This file, and [porting-guide.md](porting-guide.md): the files a port changes, in order, and the quirks found so far. Keep it up to date.
2. `docs/review/batch3-build.md`, part B: what the build assumes about the processor, and its 14 ordered steps.
3. `docs/review/batch1-kernel.md`, `batch1-hal-boot.md` and `batch4-usermode-base.md`, the portability part of each.
4. `ARCH-CASES.md` (every place the architecture matters) and `ARM64.md` (the decisions this port inherits).
5. From the handoff archive: `RV2-HANDOFF.md`. Use the hardware manifest and the device tree only to look things up. Unpack outside the repository.

## Settled

| Decision | Consequence |
|---|---|
| Start from the ARM64 port | It already deals with weak memory ordering, a link register, memory-mapped I/O only, non-coherent DMA and hardware that is not a PC. The x64 source is the reference for flushing other processors' TLBs by interrupt, IA64 for three-level page tables. |
| LiberNT code may be used (GPL-3.0) | An exception to the LGPL/permissive-only rule. List everything taken in `GPL-COMPONENTS.txt`. |
| Nothing goes back to LiberNT | No pull requests, patches, code or files from this project. |
| First board: Orange Pi RV2, 8 GB | Ky X1 (SpacemiT K1). QEMU `virt` comes before it. |
| D1: the hold ended 2027-01-01 | Branch `riscv64`, cut from `main` |
| D3: calling convention `lp64d` | The newer clang's default, and its unwind data for saved floating-point registers is right (step 3.5) |
| D4: the newer clang, `sjljeh/llvm-project` | Its structured exception handling passed step 3.5. C++ `catch` with it has still only been compiled. |

## Open decisions

| # | Question | Recommendation | Needed before |
|---|---|---|---|
| D2 | May LiberNT code be linked into the kernel, HAL or `ntdll`? | Keep it in separate drivers and only use it as a reference for the core. Linking it in puts GPL-3.0 and Microsoft code in one file, which could be a problem if cards are shared. | Phase 3 |

## The board

| Subject | Fact |
|---|---|
| Processor | 8 cores, RVA22 plus vector 1.0, **not RVA23** |
| Paging | Sv39 only: three levels, 256 GB for each half of the address space |
| Useful extensions in its device tree | `zicbom` (cache maintenance, 64-byte blocks), `svpbmt` (uncached and device pages), `sstc` (timer), `svinval` |
| Interrupts, timer | PLIC at `0xE0000000`, CLINT at `0xE4000000`, 24 MHz timebase |
| Firmware | OpenSBI, then U-Boot, which can start an EFI loader. Device tree, no ACPI. |
| Debug port | UART0 at `0xD4017000`, 115200 8N1, **3.3 V** |
| RAM | 0–2 GB and 4–10 GB. Device registers and PCIe windows are at 2–4 GB. |

**DMA is the main trap on the 8 GB board.** SD, eMMC, Wi-Fi and USB reach only the low 2 GB. Ethernet reaches that and the next 2 GB of RAM. A driver that works on a 4 GB board can corrupt memory on this one, so the HAL needs bounce buffers, and DMA is not cache-coherent.

### Board safety

- Never drive GPIO 79 low: it is shared with USB power.
- Never run the Banana Pi Wi-Fi fix-up: it drives GPIO 116, which is the RV2's PCIe supply.
- Never reset the PHY at `0xC0B10000`: USB 3 runs on it.
- Ask the user before writing any disk or SD card, and before changing the SPI flash.
- Items marked ⚠ in the handoff are unconfirmed. Check them on the board.

## The compiler

Microsoft has no RISC-V compiler. The candidate is LiberNT's clang 24, release `llvm-20261015` of `LiberNT/libernt-build-toolchain`:

- file `llvm-20261015-ubuntu-22.04-x86_64.tar.xz`, 136 MB
- SHA-256 `9d5d918ceee272fcead9838984dd6c8dc503b9fc29a5d12bf1d7458747198861`
- target `riscv64-pc-windows-msvc`, COFF machine `0x5064`

Tested on 2026-12-31 by compiling and linking only. **Nothing it produced has been run.**

| Works | Does not |
|---|---|
| `__try` / `__except` / `__finally` in C and C++ | C++ `catch` in the Microsoft ABI: "Funclet EH is not implemented for this target" |
| DLLs with imports, exports and unwind data; delay loading; `.def` libraries; resources | Unwind data for saved floating-point or vector registers |
| Driver-style images marked 5.1, EFI programs | Some Visual C++ 7 habits (implicit `int`, member pointers without `&`) |
| `-volatile:ms`, destructors, `throw`, RTTI | |

### A newer clang

`sjljeh/llvm-project`, commit `d1bab072e8453e7d582dcbb491a38d780aa168d0`, built from source on 2026-12-31 (details in [new-ports-plan.md](new-ports-plan.md)). Against the table above:

- Structured exception handling **runs**: `tools/rv64/unwind` passed on 2027-01-01 in QEMU, for `lp64` and `lp64d`, each unoptimised and optimised.
- C++ `catch` compiles, using `__CxxFrameHandler4`. The run-time library must supply that handler.
- Code that saves floating-point registers compiles with both `lp64` and `lp64d`.
- Its default processor has no vector extension, so it no longer assumes RVA23.
- Its unwind format is newer than the release's (version 0, built like ARM64's).

The rule that nothing goes back to LiberNT covers this compiler too, small fixes included, until the user says otherwise.

Rules that follow:

1. Always pass `-march=rv64gc` or another explicit value. The default is RVA23, which the RV2 does not have.
2. Pass `-mabi=lp64d` (D3).
3. Pass `-fasynchronous-unwind-tables`. With `-ffreestanding`, clang otherwise writes unwind data only for functions that have a handler, and nothing else can be walked.
4. Pass `-fms-volatile`: the gcc-style driver does not know `-volatile:ms`.
5. In assembler sources write `lla`, not `la`: `la` crashes the assembler (it asks for a global offset table, which PE does not have).
6. Do not use vector code at first.

Real source, with improvised include paths, so these are minimum figures: 137 of 215 C files and 17 of 25 GDI C++ files compiled. DCOM gave 0 of 20, all stopped by one implicit type at `sem32.hxx:175`. Shell, WMI and the spooler gave no result. Of 71 C files tried with the same clang for both processors, 44 compiled for RISC-V and 45 for ARM64, so most failures are not about RISC-V.

A rough scan finds up to 316 of 2,548 components asking for C++ exceptions or the standard library, led by WMI (79) and pchealth (66).

## The hard parts

**1. Page tables.** NT reaches its page tables by making the top-level table point to itself. RISC-V cannot do this: an entry that points to a table has no read permission and is not a readable page. The remark in `batch1-kernel.md` that Sv48 fits nearly unchanged is too hopeful for that reason, and the RV2 has only Sv39 anyway. Two ways out:

| Way | For | Against |
|---|---|---|
| A second set of tables that maps every page-table page into the usual window | `MiGetPteAddress` and the code around it keep working | Extra pages, and each change to the table tree must update both |
| A direct map of all RAM, walking the tables through it (LiberNT's way) | One set of tables; simple hardware side | MM does arithmetic on PTE addresses everywhere, so a large change to shared code |

Recommendation: the first, refined in [riscv-paging.md](riscv-paging.md): MM's tables stay as they are, and the processor gets twins of the directories. The user chose it on 2027-01-01.

**2. Room in a page-table entry.** RISC-V leaves software two bits in a valid entry, and the reserved high bits must be zero. Count what XP's 64-bit MM keeps there (copy-on-write, write, prototype, working-set index) and find a place for the rest. This belongs in the same design.

**3. Address space.** 256 GB for each half is much less than the ARM64 layout uses. Every system region needs a new base.

**4. Accessed and dirty bits.** The processor may leave them to software, so the fault handler must be able to set them.

**5. Entry from user mode.** There is one spare register, `sscratch`, for finding the processor block. `tp` holds the TEB in user mode and has to be swapped on entry. The kernel must never trust its value from user mode (finding 1 of `batch1-kernel.md` was that fault on ARM).

**6. TLB and instruction cache.** There is no broadcast. Other processors are reached through the firmware (SBI) or by interrupt packets.

**7. Unwinding.** The ARM64 dispatcher carries over. The part that reads the unwind codes is new and the port's own, `kernel/rtl/riscv64/vunwind.c`. One code is ours too: `__chkstk` is called with its return address in `t0`, which no code of the format can say, and a stack overflow is raised inside it.

## Phases

Each phase ends with something shown, and the next one does not start before it.

### Phase 1: build system, no RISC-V yet

| Step | Work | State |
|---|---|---|
| 1.1 | What is left of the build findings in `docs/review/README.md` (batch 3). Findings 1, 2 and 8 are fixed. Finding 4 is fixed in part: a check catches a stray apostrophe, but the 41 quoted blocks are still inside their scripts. | todo |
| 1.2 | A platform is any name with a `.conf`: no fixed list, no silent ARM64 default | todo |
| 1.3 | Move the Microsoft compiler calls behind one interface, a new `build/toolchains/msvc.sh`, with no change in behaviour | todo |
| 1.4 | Keep the compiler somewhere durable, pinned by commit and SHA-256: `build/get-clang-nt.sh` puts it in `pixp-build/clang-nt` | built |

**Done when** both ARM cards build and `build/pixp.sh compare` finds no unexplained difference from the last good ones.

### Phase 2: clang, proved on ARM64

| Step | Work | State |
|---|---|---|
| 2.1 | `build/toolchains/clang/`, with its flags and the old-C switches | built |
| 2.2 | Build one library, then `ntdll`, then the kernel for ARM64 with clang | todo |
| 2.3 | Fix the source clang rejects, in a way both compilers accept | todo |

**Done when** an ARM64 system with the clang-built kernel and `ntdll` reaches the desktop in QEMU. This separates compiler faults from port faults.

### Phase 3: RISC-V tools and design

| Step | Work | State |
|---|---|---|
| 3.1 | The page-table and address-space design (hard parts 1 to 4): [riscv-paging.md](riscv-paging.md). The tables are tried in QEMU (`tools/rv64/paging`); twin directories chosen by the user on 2027-01-01. | source |
| 3.2 | `build/platforms/riscv64.conf`, machine macros, headers, structure offsets for the assembler | built |
| 3.3 | Machine number and relocations in `pe2img`, `pever.pl`, `peinfo.py`, `xpcardcmp.pl` and the image loader | todo |
| 3.4 | A rig, `tools/rv64`: QEMU `virt`, Sv39 only, PLIC, EDK2 | todo |
| 3.5 | Small test programs in the rig: `__try` and unwinding (`tools/rv64/unwind`) | qemu |
| 3.6 | The same for barriers and atomics: `tools/rv64/rtl`, four processors. Missing fences only show on a board. | qemu |

The rig must use `-cpu rv64,sv48=off,sv57=off`, or it will accept page tables that the RV2 does not. Its RAM has no hole at 2–4 GB, so it cannot show the DMA faults of the 8 GB board.

**Done when** the test programs pass in QEMU and the user has accepted the design.

### Phase 4: loader, HAL and kernel in QEMU

| Step | Work | State |
|---|---|---|
| 4.1 | EFI loader, `BOOTRISCV64.EFI`, sharing ARM64's EFI code. Both loaders link. The setup loader runs in QEMU and starts the kernel (`tools/rv64/setup/run.sh`). `osloader` starts the installed system from NTFS. | works in QEMU |
| 4.2 | HAL: PLIC, SBI timer, interprocessor interrupts and reset, 16550 serial port, kernel debugger. `hal/halriscv64` passes its test with two processors (`tools/rv64/hal/run.sh`, under a minute). Not tested: DMA, the display, Plug and Play, and `kdcom`, which need the kernel. Not there: a driver for the clock of QEMU's machine, the profile interrupt, interrupt controllers other than the PLIC, machines without ACPI tables, devices that are not coherent (5.3). | done |
| 4.3 | Kernel: traps, context switch, system calls, MM, unwinder. One processor first. Both kernels link (`scripts/build/kernel.sh riscv64 mp all`). Traps, context switch, system calls and the unwinder pass their tests (`tools/rv64/trap`, `unwind`). MM is written and has not run. | in work |
| 4.4 | `ntdll`, text setup and its drivers. Runs in QEMU to its end: partition, NTFS format, copy, registry, restart. | works in QEMU |
| 4.5 | All processors | todo |

Two traps: QEMU's RISC-V `virt` has the same ACPI maker name ("BOCHS ") as its ARM machine but other addresses, so `halpci.c` would match it wrongly. And unaligned access can be slow or trap on real boards, so use the aligned copy routines.

**Done when** text setup runs to its end in QEMU with several processors.

### Phase 5: the RV2 boots

| Step | Work | State |
|---|---|---|
| 5.1 | The user collects logs under the vendor's Linux (section 5 of `RV2-HANDOFF.md`) | todo |
| 5.2 | Start from U-Boot by device tree, with serial output | todo |
| 5.3 | HAL DMA: cache maintenance, the reach of each device, bounce buffers | todo |
| 5.4 | SD card, USB, firmware frame buffer | todo |
| 5.5 | The 8 GB memory test (section 4 of `RV2-HANDOFF.md`) | todo |

**Done when** text setup runs from the SD card on the board and 5.5 passes. Write no further drivers before that, or memory faults will look like driver faults.

Step 5.1 changes nothing in the repository and can be done at any time. It needs a 3.3 V serial adapter and a spare microSD card.

### Phase 6: desktop

| Step | Work | State |
|---|---|---|
| 6.1 | Win32k, GDI, user mode and setup, widening the component list as the source compiles | todo |
| 6.2 | C++ `catch`: the run-time part, `__CxxFrameHandler4` (D4) | todo |
| 6.3 | The components that need it: WMI, pchealth, parts of the shell | todo |
| 6.4 | XP's GUI setup, then the Welcome screen and Explorer, in QEMU and then on the board | todo |

**Done when** a full installation reaches the desktop on the RV2. `build/pixp.sh --platform riscv64 diff --against arm64` lists what is missing.

### Phase 7: the rest of the board

In this order: Ethernet, eMMC, analogue audio, Wi-Fi, Bluetooth, PCIe and NVMe. Registers, sequences and acceptance tests are in sections 6 to 10 of `RV2-HANDOFF.md`; `rv2-bsp/` has sample C whose tests pass only against simulated registers. LiberNT has drivers for the chip's GPIO, I2C, power controller, Ethernet, USB, SD, display and audio.

Two licence points: Linux code is GPL-2.0, so take register facts from it, not code. The Wi-Fi firmware repository states no licence, so keep those files out of the repository.

**Later:** x86 programs (Box64 has a RISC-V back end, and its interpreter needs none), 3D graphics, HDMI audio.

## Size

The ARM64 code to rework is about 36,000 lines: HAL 12,700, `ke` 11,500, `rtl` 6,200, `mm` 6,000. Much of it is C that changes little. There is no time estimate: the page-table design and the new compiler are both unknown until tried.

## Next action

**2027-01-02, stopped in the middle of a rebuild so that the user can work on ARM.** To go on, on branch `riscv64`:

1. Finish the short rebuild. The list is `~/pixp-build/scratch/rv64/rebuild-20270102.lst` (398 parts, about 180 done; what is done is skipped): `PIXP_PJ=6 CJ=2 bash build/pixp.sh -p riscv64 tool list LIST`, twice, then `PIXP_TAIL=30 CJ=10 bash build/pixp.sh -p riscv64 wine`. Never while another branch is checked out: the run reads this folder.
2. `build/pixp.sh -p riscv64 drivers`: `pixpe1k` and `pixphda` have not been built for RISC-V yet, and the setup lists stop without them.
3. `build/pixp.sh -p riscv64 lists`, then point `tools/rv64/setup/run.sh` at those lists: it still renames ARM64's.
4. `python3 ~/pixp-build/scratch/rv64/cmp.py`: what is missing against ARM64. Look at msi, ssinc, netui, ntdsa, the five Wine modules, imgutil. Write the list here.
5. The one full rebuild that the compiler change calls for (about 2,600 parts) comes before the first card. Ask the user first.

Before that:

The design of step 3.1 is settled. `kernel/ke/riscv64` is written. Its test passes (`tools/rv64/trap/run.sh`, ten seconds, one emulator). `kernel/mm/riscv64` is written and compiles. `hal/halriscv64` is written and passes its test. Both kernels, the HAL, `kdcom` and `bootvid` link with nothing missing. The EFI loaders, the boot drivers, `ntdll` and `usetup` link too. Text setup runs to its end and the installed system starts as far as the missing `smss.exe`, stop 6F (2027-01-01): `tools/rv64/setup/build.sh`, then `run.sh disk`, `start`, `log`, `shot`, `key`. Next: `kernel32` (compiles; needs `conlibk.lib` and `dload.lib`), `smss`, `csrss`, `win32k`, `winlogon` and GUI setup. Then the remaining build-system steps of phase 1. Step 5.1 can be done at any time.
