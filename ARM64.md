# PiXP on ARM64

The 64-bit port of the same system: Windows XP SP1 for AArch64. Started 2026-12-04 on the branch `arm64`.
The Raspberry Pi stays the main target (Pi 4, and the Pi 5, whose cores run no 32-bit kernel); VMware Fusion
on Apple Silicon and Qualcomm laptops are wanted later, which decides the shape below: nothing of the boot
path or the HAL may assume a Pi.

This file is the design and the state of it. Per-processor cases still go to `ARCH-CASES.md`.

## Decisions

| Question | Decision |
|---|---|
| Where the code lives | The same tree: `arm64` directories beside `arm`, cases under `_ARM64_` in the shared edit scripts. |
| Compiler | Microsoft C 14.44 for ARM64 (`build/get-msvc-arm64.sh`), the same family as the 32-bit build: `cl`, `armasm64`, `link -machine:arm64`. Structured exception handling is the compiler's own. |
| Firmware | UEFI with ACPI in QEMU's `virt` machine with EDK2 (and later PCs and virtual machines). **The Pi: the port's own ARC firmware, as the 32-bit port has** (user, 2026-12-12; see "The Raspberry Pi 4"): no third-party UEFI on the card and no ACPI there. |
| Loader | XP's own EFI loader (`base\boot\efi`, written for IA64): the ARC emulation over EFI, so that SETUPLDR and OSLOADER stay XP's. `BOOTAA64.EFI`. |
| What to boot | The firmware's boot entry if it carries Windows' options (IA64's way, `BlGetEfiBootOptions`); otherwise `BOOT.INI` on the partition the loader came from, with the PC's menu (`bldr\i386\parsboot.c`). A card written on another machine describes itself, and the firmware's default boot file needs no boot entry. (Decided while writing the loader, 2026-12-04; the user has not been asked.) |
| Disks in the loader | `multi(0)disk(0)rdisk(n)`: the n-th whole disk with media the firmware lists, whatever its bus and removable or not (`boot\efi\arm64\efidisk.c`). IA64's routines know ATAPI and SCSI device paths only. |
| Models in the tree | AMD64 for everything 64-bit that is not IA64's alone: `ke\amd64`, `mm\amd64` (four levels of page tables, nine bits each, as AArch64 with 4 KB pages), `rtl\amd64` (unwinding by tables). The 32-bit ARM port for the processor itself. |
| User mode | All native ARM64. Apple's and Qualcomm's newer cores have no 32-bit ARM state at all. |
| 32-bit programs | WOW64 from XP's source (`base\wow64`) and its thunk generators. Two guests: ARM32 images where the processor has AArch32 at EL0 (the Pi), x86 images through a translator. |
| x86 translator | The interface Windows and Wine give a translator DLL (`BTCpuProcessInit`, `BTCpuSimulate`, `BTCpuNotifyMemory*` ...), so that FEX or Box64's `wowbox64` plugs in. Wine's `wow64.dll` is the reference for that interface only; its thunks are for Wine's own system calls. Replaces the Box86 glue of `ARM32.md` on this build. |
| Name | PiXP. |

## The machine as the system sees it

- Image machine `IMAGE_FILE_MACHINE_ARM64` (0xAA64); `_ARM64_`, `_M_ARM64`, `_WIN64`; `PROCESSOR_ARCHITECTURE_ARM64` (12).
  Platform directory `arm64`, INF decoration `.NTarm64`.
- Data model LLP64, as every Win64. `CONTEXT`, the unwind data (`.pdata`/`.xdata`) and the calling convention
  are those Microsoft documents for Windows on ARM64, since the compiler emits them.
- Kernel at EL1, user at EL0. Started at EL2 (a board without a hypervisor), the loader drops to EL1.
- 4 KB pages, 48 bits of address, `TTBR0_EL1` for the user half and `TTBR1_EL1` for the system half. The
  layout of the system half follows `miamd.h`, with the page tables mapped onto themselves.
- `x18` is the TEB in user mode and the PCR in kernel mode (the compiler keeps off it).
- System calls: `svc`, the service number as its immediate.
- Interrupts and time through the HAL only: GIC version 2 or 3 and the generic timer, found by ACPI (MADT, GTDT);
  the console of the debugger and of headless setup by SPCR/DBG2; reset and the other processors by PSCI;
  PCI by MCFG.
- Display: the frame buffer the firmware's GOP leaves, handed over by the loader, for bootvid and a plain
  frame buffer display driver. The Pi's V3D and Mesa path come after, as a platform driver.

## Stages

0. **Tools.** Done 2026-12-04: the compiler under Wine; a UEFI program built with it starts in QEMU `virt`
   (EDK2 of QEMU 11.1) and reports EL1.
1. **Build system.** The switch is in (2026-12-04): `build/arch.sh`, `msvc.sh` (`A`, `AU`, `MACH`), the makefile
   scripts, `makefile.plt`/`makefile.def` with an ARM64 branch and `arm64mk.inc`; `srcmacro.sh` gives a component
   `-D_WIN64 -D_ARM64_=1 -DARM64=1`, `TARGET_DIRECTORY=arm64`, `obj\arm64`. The headers are in (2026-12-04): `ntarm64.w` and
   `nxarm64.w` (CONTEXT, the function table and unwind types, the intrinsics, the TEB in x18) beside `ntarm.w`,
   `ntos\inc\arm64.h` (the PCR, the frames, the page table entry, the address space of AMD64), and the ARM64
   cases of ntdef, ntrtl, ntimage, ntpsapi, ntxcapi, mce, ex.h, hal.h, ke.h, io.h, ps.h, perf.h; the header pass
   (`xpgen.sh`) runs in the ARM64 mirror and `ntos.h` compiles. `stdarg.h` has the compiler's variable
   arguments for ARM64 (without it every `va_arg` read the wrong place). `make-xposloader.sh` links the EFI
   loader. **Not done:** the scripts that still write `arm` (make-dll.sh, make-exe.sh, make-driver.sh,
   make-xpkernel.sh, make-xpsetupldr.sh).
2. **Loader.** `base\boot\efi` for ARM64: file systems, the hive, the boot drivers, the loader block, the
   page tables, the jump. **OSLOADER works (2026-12-04)**: `obj/xp/image/osloader.efi`, by
   `build/make-xposloader.sh` in the ARM64 mirror, from the boot library, the EFI library with its ARM64
   directory (`boot\efi\arm64`: memory.c, miscc.c, miscs.asm, ntsetup.c, efidisk.c, stubs.c), the loader
   (`bldr\arm64\initarm64.c`, and the PC's parsboot.c for BOOT.INI), the TFTP library, the boot run-time and
   configuration libraries and XP's own C run-time. `tools/a64ldr/run.sh` runs it under EDK2 in QEMU's virt
   machine as the firmware's default boot file on a FAT disk: it reads BOOT.INI, shows the menu, loads the
   hive, the NLS files, the font and stand-ins for the kernel, the HAL, kdcom.dll and two boot drivers, ends
   the boot services and enters the stand-in kernel, which checks the processor's state and the loader block
   and reports on the serial port (passes). The design is in "The loader and what it hands the kernel"
   below, with what is not done. With `A64LDR_QEMU="-device ramfb"` the loader block has the firmware's frame buffer (800 by 600; nothing
   draws on it yet). The same test passes (2026-12-04) under firmware that runs at exception level 2
   (`A64LDR_QEMU="-M virt,virtualization=on"`, with the interrupt controller of either kind); from a disk
   with a GUID partition table, the loader and BOOT.INI on the EFI system partition and the system on a
   second partition, NTFS (`A64LDR_DISK=gpt`), on a virtio, USB, NVMe or SCSI disk (`A64LDR_BUS`); and
   started by a boot entry of the firmware that carries Windows' options, without a BOOT.INI
   (`A64LDR_BOOT=entry`, IA64's way: `tools/a64ldr/osopts.pl` makes the entry). Not tried: an SD card's
   controller (QEMU's EDK2 has no driver for the one QEMU offers), network boot, a compressed file on
   NTFS, real firmware other than QEMU's EDK2: the Pi's. The 32-bit loader was
   rebuilt with the shared changes and links; it was not booted again.
3. **Kernel to the first thread.** The run-time library is in (2026-12-04): `rtl\arm64` with the unwinder
   (`vunwind.c`, from the compiler's documentation of its unwind data: records and packed entries, prologues
   and epilogues, the frames of traps), exception dispatch and unwind (AMD64's `exdsptch.c`), the C language
   handler, context capture and restore, the interlocked lists, memory moves; `ke\arm64\genarm64.c` gives
   `ksarm64.h`. `ntosrtl.lib` builds, and `tools/a64unwind/run.sh` runs it under EDK2 in QEMU: a walk out of
   four frame shapes and exceptions through filters, termination handlers and handlers pass. Not exercised
   there: an exception inside a prologue or an epilogue, a collided unwind, a nested exception. Not written:
   long jump in `RtlRestoreContext` (with the C run-time's setjmp), the user mode trampolines
   (`trampoln.asm`, with ntdll).

   **The kernel builds and starts (2026-12-04).** All 23 components of `base\ntos` compile for ARM64 and
   `build/make-xpkernel.sh` links ntoskrnl.exe with nothing unresolved but what it imports from the HAL,
   kdcom and bootvid. `tools/a64krn/run.sh` boots it with the real loader under EDK2 in QEMU, with
   stand-ins for those three that trace their calls on the serial port. **It runs to stop 0x7B,
   INACCESSIBLE_BOOT_DEVICE** (`IopMarkBootPartition`, status C0000034): the loader loads the kernel;
   `KiSystemStartup`, `KiArm64Initialize` and `KiInitializeKernel` run; phase 0 of the executive
   completes, memory management on the loader's page tables included; the first context switch starts
   the system thread, and phase 1 goes through the HAL's second call, the boot video driver, the object
   manager, security, memory management, the cache manager, the registry and into the I/O manager, which
   creates device objects, asks the HAL to translate bus addresses, and then cannot open the boot disk:
   there is no disk driver, the test's two boot drivers are empty images. All of it without one
   interrupt: the stand-in HAL has no interrupt controller and no clock, so nothing that waits for time
   has run, and no user mode. Two things were found on the way: AMD64's `initamd.c` leaves the page of
   the system process's working set list as it gets it, and a page the firmware had is not zero (it is
   zeroed now, as x86 does); and an exception in a system thread (a divide by zero, the stand-in had not
   set the clock's increment) was caught by the thread's filter, so exception dispatch and the unwinder
   work over real kernel frames. A bug check's text does not reach the boot video driver yet (its screen
   is prepared, nothing is displayed): to be looked at. What is written:
   - `ke\arm64`: start.asm; trap.asm (the vectors, trap frames, exception and interrupt dispatch, the
     system service dispatcher, `NtContinue`, `NtRaiseException`, the exit); trapc.c (aborts to memory
     management, breakpoints and the other exceptions by their syndrome); irql.asm (the 32-bit port's
     IRQL in the PCR, software interrupts by request bits); ctxswc.c (the context switch, the dispatch
     interrupt, the DPC list and the idle loop in C around `KiSwapStacks` of miscs.asm); callout.asm (the
     callback to user mode, `KeSwitchKernelStack`); tbarm64.c; intsupc.c; lockc.c; kearm64.c; the service
     stub and table templates; and the 32-bit port's C files brought over (initkr.c, exceptn.c, thredini.c,
     apcuser.c, callback.c, clock.c, intobj.c, flush.c, dmpstate.c, buserror.c, queuelock.c, mpipi.c).
     (Multiprocessor since 2026-12-06: below.)
   - `mm\arm64`: miarm64.h (AMD64's header with the page table entry of AArch64, its comment says how:
     software dirty and access bits the way the multiprocessor x86 kernel keeps its dirty bit, no large
     pages, no working set index in the entry), dataarm64.c, initarm64.c (AMD64's, large pages off, the
     working set list page zeroed).
   - `ex\arm64`, `kd64\arm64`, `ps\arm64`, `config\arm64`, `lpc\arm64`, `po\arm64`: the 32-bit port's
     files adapted, the hot data with AMD64's widths, the checksum in C.
   - `rtl\arm64\interlck.asm`: the compiler of this build (19.44) does not expand the interlocked
     intrinsics in line on ARM64 but calls functions of their names; these are the functions, which the
     kernel also exports. Every image built for ARM64 needs them from somewhere.
   - A trap saves all the floating registers in its trap frame; the frame of a system service saves
     none and is told by its fault status (`KI_SERVICE_FRAME`); a context set in a frame makes it a
     full one.
   - No address space identifiers: a change of address space flushes the translation buffer. Flushes
     use the instructions the processors broadcast themselves, so there is no interprocessor
     interrupt for them.

   **The HAL, first cut (2026-12-04): `hals\halarm64`.** For a machine with UEFI and ACPI, a GIC of
   version 2 and the generic timer: it finds the ACPI tables from the root pointer of the loader block
   (the interrupt controller in the MADT, the virtual timer's interrupt in the GTDT, the serial port in
   the SPCR, how the firmware's power interface is called in the FADT), maps device registers in the
   HAL's range of addresses by writing the page table entries the loader left empty, runs the GIC with
   the 32-bit port's lazy IRQL, and ticks the clock every ten milliseconds from the virtual timer.
   With it in place of the stand-in the kernel reaches the same stop 0x7B having taken some 600 clock
   interrupts on the way (`tools/a64krn/run.sh` uses the real HAL when it is built), so the interrupt
   entry and exit, the interrupt stack, IRQL, the dispatch interrupt and timers have run. Page faults
   of paged pool are served, and the debug print's break instruction returns. Not in the HAL yet:
   GAPS.md.

   **A boot disk (2026-12-05): PCI in the HAL, and an LSI 53C810.** The HAL reads the PCI configuration
   space through the window the ACPI MCFG table names, enumerates a PCI root (`PCI_HAL\PNP0A03`) for
   XP's own `pci.sys`, with the bus's I/O and memory windows and the interrupt of each slot from a
   table of machines keyed by the ACPI OEM identifier (there is no AML interpreter to ask `_CRS` and
   `_PRT`; the one entry is QEMU's virt machine), translates I/O ports to the memory window they are
   mapped in, and does DMA with the bus address equal to the physical one. The storage stack is XP's,
   built for ARM64 unchanged: pci, scsiport, classpnp, disk, partmgr, ftdisk, mountmgr, fastfat. The
   SCSI miniport is NT 4.0's `symc810` (XP's source tree has no miniport for the Symbios adapters, only
   the binary on its CD), made clean for 64 bits. `tools/a64krn/run.sh` attaches one disk image twice,
   as a virtio disk for the firmware and the loader and as a SCSI disk on the 53C810 for the kernel,
   which finds its boot disk by the signature the loader hands it. The kernel now mounts the boot
   volume, finishes the I/O system's initialization and stops with 0x6B (C0000034, phase 2): there is
   no `ntdll.dll` to map yet. A bug check's text is shown now (the kernel's message resource was read
   only when the text was trimmed in place, as on AMD64 in Server 2003).

   **ntdll (2026-12-05).** Built and linked for ARM64 with the user mode run-time library (the
   dispatchers the kernel enters user mode at, `rtl\arm64\trampoln.asm`), the C run-time's math and
   set jump for ARM64, and uuid.lib. The kernel maps it and finds its entry points; the stop is now
   0x6F (C0000034): no `smss.exe`.

   **User mode runs (2026-12-06).** With smss.exe built (base\urtl, sm\client, sm\server: no change
   of their own) the kernel makes the first process, the loader in ntdll initializes it, and the
   session manager runs and makes system calls: it makes the known DLL directories, the page file
   and the environment, loads the other hives, and stops where it loads the Win32 subsystem, for
   which there is no `win32k.sys` yet (C0000034, reported as the fatal error C000021A).

   **The screen (2026-12-06).** The loader hands the kernel the frame buffer of the firmware's
   graphics output protocol. The HAL maps it at a fixed place in its range of addresses, which is 128
   MB now (`HAL_FRAME_BUFFER_VA`, the upper half; not cached), and writes its own text on it with the
   OEM font (`haldisp.c`, the 32-bit port's `jxdisp.c`). bootvid is the 32-bit port's frame buffer
   driver (`armvid.c`: XP's 640x480 VGA screen kept as palette indices and drawn enlarged in the
   middle), with the pixel made of the masks the firmware gives; it draws at the same address. The
   boot screen and a bug check are on the display. `tools/a64krn/run.sh` gives QEMU a display the
   firmware drives as a frame buffer (`ramfb`) and keeps a picture of the screen at the end
   (`screen.png` in the test's directory).

   **Multiprocessor (2026-12-06).** `ntkrnlmp.exe` and one HAL for both kernels.
   - The kernel (`ke\arm64`): the context switch, the dispatch interrupt and the idle loop of
     ctxswc.c with what the 32-bit port's assembly does on a multiprocessor and found out on boards
     (the context swap lock taken before the dispatcher lock is released and held until the stack is
     left; `IdleSwapBlock`; the idle loop takes a thread under the context swap lock and only in the
     standby state, and orders its two stores). A context switch is still a call: `KiSwapStacks`
     returns the thread the processor ran before, and `KiSwapContextComplete` ends the switch on the
     new stack (a new thread calls it from `KiThreadStartup`). Nothing read of the processor before
     the call is used after it: the thread may be on another processor. The interprocessor requests
     are C (`ipic.c`); `KeIpiInterrupt` builds the exception frame a freeze needs. A processor that
     is started gets its PCR by address (`PcrAddress` of the loader block: nonpaged pool is not in
     KSEG0 here).
   - The HAL: the processors are those the MADT names; each is started through PSCI (`CPU_ON`) at
     `HalpProcessorStart`, which the firmware enters at its physical address with the translation
     off, at exception level 1 or 2 (from 2 it goes to 1 as the loader does). It turns the
     translation on with the first processor's control values and a table of the HAL's that maps
     the stub where it is (`halfw.c` makes such tables), goes on at its address in the system, puts
     the kernel's table in place and enters `KiSystemStartup`. Each processor has its own interface
     of the GIC, its own timer (the first keeps the system's time, the others their run time), and
     the interprocessor interrupt, a software interrupt of the GIC; what is masked and requested of
     a processor's own interrupts for the lazy IRQL is kept for each processor, and a software
     interrupt that comes at too high a level is sent again to the processor itself when IRQL drops.
     Device interrupts all go to the first processor.
   - In QEMU: four processors, firmware at level 1 and at level 2, to the same stop as the
     uniprocessor kernel (`KeNumberProcessors` 4, `KeActiveProcessors` 0xF).

   **The real time clock (2026-12-06)** is the firmware's `GetTime` and `SetTime`. The loader does
   not set a virtual address map, so the services run where the firmware runs them: the HAL makes a
   table that maps what the firmware's memory map marks as run-time at its physical addresses, and
   for a call puts it in place of the user half's table on the calling processor, interrupts
   disabled, one call at a time (`halfw.c`). The kernel's boot time in QEMU is the time of day.

   **kdcom (2026-12-06)** is XP's, with the 32-bit port's PL011 package. XP's setup code asks the
   HAL for the debug port table and for a mapping, through the HAL's private dispatch table, before
   the HAL is initialized; the HAL answers with the firmware's serial port console redirection
   table, which has that layout, and with its own mapping of the port. With `/DEBUG` the debugger's
   packets are on the serial port. No debugger has answered them (GAPS.md).

   **win32k.sys (2026-12-06)** is built for ARM64 (the GDI engine, USER, the font drivers, halftone;
   ARCH-CASES.md has what it took) with watchdog.sys, dxapi.sys and the video port. The session
   manager loads it into session space and its initialization returns; the stop is now the missing
   csrss.exe (C0000034).

   Then: the rest of stage 4.
4. **User mode to a desktop.** ntdll, csrss, win32k, winlogon, the shell; text setup and GUI setup.
5. **WOW64 for ARM32**, then **x86** through the translator interface.
6. **Platforms.** The Pi 4 and 5 on UEFI; Fusion; later Qualcomm.

## The kernel's shape

Two models meet in `ntos\inc\arm64.h`, and the rule for a case in shared kernel code follows from them:

- **What is the processor's follows the 32-bit port** (`_ARM_` cases get an ARM64 twin): the PCR in a system
  register (`TPIDR_EL1`), the current thread in `TPIDRRO_EL0`, IRQL kept by the kernel with the HAL's interrupt
  controller behind `PCR->InterruptRoutine`, exception and trap frames, cache and barrier functions.
- **What is the 64-bit system's follows AMD64** (`_AMD64_` cases get an ARM64 twin): four levels of page
  tables that the processor walks itself, mapped onto themselves at AMD64's addresses, the layout of the
  address space, `KeTickCount` and the times as one 64-bit quantity, the function table and unwinding types.
- **One top level table for both halves.** `TTBR0_EL1` is the process's top level table and `TTBR1_EL1` its
  second half (47 bits each side), so the table is AMD64's PML4 and `mm\amd64` applies as it is.
- **The trap frame holds all of v0-v31**: the calling standard keeps only the low halves of v8-v15 and the
  compiler uses the registers in the kernel.

## The loader and what it hands the kernel

The loader is an EFI program and stays one until it has everything loaded. The firmware runs it on the
firmware's own page tables, which map memory at its physical addresses in the first half of the address
space (`TTBR0_EL1`); the second half is free while the firmware runs. The loader (`boot\efi\arm64`):

- **takes one run of memory** from the firmware at once (256 MB if there is that much in one piece, down
  to 48 MB; below 4 GB, because the loader library computes addresses from 32-bit page numbers) and
  allocates everything from it (`BlUsableBase`, `BlUsableLimit`);
- **builds the kernel's top level page table at its first instructions** and gives its second half to
  `TTBR1_EL1`: the run of memory and the loader's own image at `KSEG0_BASE` plus their physical addresses, in
  4 KB pages, the table mapped onto itself at `PXE_SELFMAP`. An entry that points at a table carries the
  attribute bits of a page (they are ignored there), so that it is a valid page entry through the self map.
  The kernel's memory attributes are the upper four of `MAIR_EL1` (`CACHED_POLICY` 4), since the register
  serves the firmware's tables too and EDK2 uses the lower four;
- **relocates its own image to KSEG0** and runs there: an address of anything in the loader, which the
  loader block may point at, is one the kernel can use. The firmware is called as before (`FlipToPhysical`
  and `FlipToVirtual`, where IA64 changes its addressing mode, do nothing: both mappings are in force);
- **describes memory** from the firmware's map: its own run is free memory and what it allocates of it,
  the page tables are memory management's data, its image stays (firmware permanent: the loader block
  points at strings in it), what the firmware frees with its boot services is firmware temporary (the
  kernel takes it), what the firmware keeps is firmware permanent. The map is read again when the boot
  services have ended, for memory the firmware took to keep in between.

**At the kernel's entry point** (`BlArm64TransferToKernel`): exception level 1 on `SP_EL1`, the kernel stack
of the loader block; interrupts masked; x0 the loader block, x29 and x30 zero; `TTBR0_EL1` the top level
table and `TTBR1_EL1` its second half, each 47 bits with 4 KB pages, nothing mapped in the first half;
`MAIR_EL1` holding `ARM64_MAIR_VALUE`; `SCTLR_EL1` as the firmware had it; the vector base still the
firmware's and no longer mapped. In the loader block (`ARM64_LOADER_BLOCK`, arc.w): the interrupt and panic
stacks, the page of the PCR and the page of the shared user data (mapped at `KI_USER_SHARED_DATA`), the top
level table's page, the EFI system table and the ACPI root pointer (physical), the firmware's last memory
map, the frame buffer of the graphics output protocol. The page tables of the HAL's range
(`HAL_VA_START`) are in place, empty.

**Firmware that runs at exception level 2** (a Raspberry Pi's by default; QEMU's with
`virtualization=on`): level 2 has one translation table and no second half of the address space, so the
loader cannot stay there. The first thing `main` does is to take itself and the firmware to level 1 for
good (`BlArm64LeaveLevel2`, miscs.asm): the registers the firmware runs by are copied to their level 1
counterparts (the translation table base, control and attributes, the vector base, the system control;
the stack pointer and the interrupt mask stay), level 2 is set to trap nothing, to translate nothing a
second time and to give level 1 the timers, the processor's own identification and, with a GICv3, the
system register interface of the interrupt controller; then an exception return to the caller. The
firmware's code reads the level it runs at wherever the registers differ (EDK2 is built that way), so its
boot services go on working from level 1: the console, the disks, the timer's interrupt, the memory map,
`ExitBootServices`. Before that `BlArm64Level1Tables` (memory.c) clears, in every entry of the firmware's
page tables, the permission bit that at level 1 opens a page to user mode and that level 2 ignores: a
page user mode can write is one privileged code cannot execute. QEMU's EDK2 does not set the bit; an
older firmware may. The kernel finds `EntryExceptionLevel` 2 in the loader block and level 2 as the loader
left it: `HCR_EL2` with only RW set, the firmware's vectors still in `VBAR_EL2`, nothing that returns
there. Not tried on a board.

**Not done in the loader:** the boot debugger (`base\boot\bd`); resume from
hibernation; the floating point part of the kernel's C run-time (`base\crts\fpw32\tran\nt`, so
libcntpr.lib is not complete and the loader links its parts); SETUPLDR.

## Build

The build scripts name `/work/RASPI` and `obj/xp` everywhere. The 64-bit build therefore gets its own build
mirror of the same repository (`<build>/work64/RASPI`, mounted at the same place in the container) and its
own `obj`; what it builds for is decided by the mirror itself (`build/arch.sh`), which gives the container
`PIXP_ARCH=arm64` and the host tools of the 32-bit mirror. Sync it as the 32-bit one, to `work64/RASPI`. One
build stream at a time still holds across both. **Disk:** the 32-bit `obj` is 16 GB and lives on the large disk
since 2026-12-04 (`work/RASPI/obj` is a link to it; the mirror itself stays where it was, because the scripts
reach the source trees as `work/..`), which leaves the fast disk to the 64-bit build.

## The Raspberry Pi 4

Decided on 2026-12-12 by the user: the Pi comes before the remaining gaps of ARM64, the Pi 4 first (the
Pi 5 after it: its USB, Ethernet and SD card are other devices, behind RP1, and QEMU has no model of it),
and it boots **the port's own firmware, as the 32-bit card does** (`arcfw.bin`), not the Pi's UEFI
firmware. So ARM64 has two boot paths that meet at the kernel's entry:

| | QEMU `virt`, PCs | Raspberry Pi 4 |
|---|---|---|
| Firmware | EDK2 | `arcfw64.bin`: `arcfw\arm`'s sources built for ARM64 with `arcfw\arm64` (entry, traps, page tables) |
| Loader | `osloader.efi` (`boot\efi`) | the same `osloader.efi`: the firmware gives it the EFI services it calls (see stage 2) |
| What the HAL reads | ACPI (MADT, the PCI segment) | no ACPI root in the loader block: the BCM2711's fixed map |
| Devices | PCI | the HAL's own devices, as `hals\halarm\armpnp.c` reports them, with the seven drivers of `drivers\raspi` |

**The machine.** The Pi's GPU firmware loads `kernel=` of config.txt (with `arm_64bit=1`) at 0x80000 and
enters it at exception level 2 with the device tree in x0; the three other processors wait in its stub
for an address at 0xD8, 0xE0, 0xE8 and 0xF0 (QEMU's `raspi4b -kernel file.bin` does the same). The
interrupt controller is a GIC-400 (distributor 0xFF841000, processor interface 0xFF842000), which the
ARM64 HAL already drives; the clock is the virtual timer (interrupt 27); the serial port is the PL011
at 0xFE201000. There is no PSCI: a processor is started through the firmware's restart blocks, and a
restart or power off goes through the watchdog, as on the 32-bit port.

**Reached on 2026-12-12 (stage 1):** `build/make-arcfw64.sh` makes `obj/arcfw64.bin` (641,024 bytes), and
`qemu-system-aarch64 -M raspi4b -kernel arcfw64.bin -drive if=sd,format=raw,file=sd.img -serial file:...`
shows the banner, "Raspberry Pi 4 Model B v1.5, ARM-CortexA72", the SD card ("SD (EMMC): SD card, 128 MB")
and the ARC menu on the serial port; "Start Windows" ends at the missing loader. Not tried: a board, the
secondary processors' restart blocks, the display, USB (QEMU's raspi4b has no xHCI and no PCI Express).
What it took, beyond `arcfw\arm64` (start.asm, fwtrap.asm, mmu.c, main.c, fwarm64.h, fwwarn.h):
- the shared sources name the processor's registers, the restart state, the machine of an image and the
  base a program runs at through one set of macros (fwp.h for the 32-bit firmware, fwarm64.h);
- **a program runs at its physical address** on ARM64 (`FW_KSEG0_BASE` 0): the ARC interface passes
  addresses in 32 bits. The firmware maps KSEG0_BASE plus the physical address as well (the second half);
- `arc.w`: `ARM64_RESTART_STATE`, and `SYSTEM_BLOCK` at a fixed address for what is compiled with
  `ARC_SYSTEM_BLOCK` (the firmware and, later, the ARC programs), the EFI loader's block otherwise;
- `link` bases no ARM64 image below 4 GB (LNK1355): the firmware is linked at 0x1_0000_0000 and `pe2img`
  moves it to 0x80000 (PE32+, 64-bit relocations). An ARC program of ARM64 will need the same;
- C4312 (a ULONG made a pointer) is no error in the firmware (fwwarn.h): its addresses are below 4 GB.

**Stages.** 1) `arcfw64.bin` in QEMU `raspi4b`: level 1, identity page tables, the serial console, the
SD card, the ARC menu. 2) The loader (done, see below). **Chosen on 2026-12-12 and confirmed by the
user: not a second, ARC flavour of the loader for ARM64, but the EFI loader as it is, with the firmware
answering the EFI calls it makes.** Measured in `base\boot\efi` and
`boot\efi`: the text console (ConOut, ConIn), HandleProtocol and LocateHandle (block I/O, device path,
loaded image, graphics output), AllocatePool and AllocatePages, GetMemoryMap, ExitBootServices,
SetWatchdogTimer, the variables of `envvar.c`, GetTime and ResetSystem. An ARC flavour would need a
second build of bldr.lib and boot.lib for ARM64, the page table and loader block code of
`boot\efi\arm64` a second time behind ARC memory descriptors, ARC programs moved below 4 GB by a tool
(LNK1355) and 32-bit firmware pointers (`FIRMWARE_PTR`) in a 64-bit loader; the EFI face is one module of
the firmware, a PE32+ loader with relocations in it, and one loader for every ARM64 machine (SETUPLDR
later the same). The ARC menu and `arcdos` stay the firmware's own. No ACPI root in the configuration
tables tells the HAL it is on the Pi. 3) The HAL without ACPI
and its Pi devices; `bcmemmc` as the boot disk; a desktop from a disk made in `virt`. 4) USB, Ethernet,
video, sound, Wi-Fi, V3D. 5) SETUPLDR, text-mode setup, the card image; a board.

**Reached on 2026-12-12 (stage 2):** in QEMU `raspi4b` the firmware's "Start Windows" loads
`\EFI\BOOT\BOOTAA64.EFI` (the default OSLOADER of the ARM64 firmware) from the card, the loader shows
"Starting Windows...", loads the kernel, the HAL, the hives and the boot drivers of a system installed in
`virt` (the test disk copied and made 8 GB, `tmp/pi4/sd.img`; run with `scratch/a64/pi4run.sh SECONDS`),
ends the boot services and enters the kernel, which stops in the HAL: bug check 0x5C
(HAL_INITIALIZATION_FAILED), since the HAL finds no ACPI tables. That is where stage 3 begins. Not tried:
a board; the loader's menu and keys; the frame buffer (QEMU ran without a display).
- `arcfw\arm64\fwefi.c` is the EFI face: `FwPrivateExecute` hands a file to it first, and it runs the
  file if it is a PE32+ image of ARM64 with the EFI application subsystem (loaded into pages of its own,
  relocated, entered through `FwpTransfer` on a stack of 512 KB). It builds the memory map from the ARC
  memory descriptors (what the firmware keeps is reserved, with no run time attribute: there is nothing
  for the kernel to map or call), and gives pages from the top of memory down and pool as whole pages.
  Handles: the image, the frame buffer (graphics output, by bit masks), the card and its primary
  partitions as block devices over the firmware's own `scsi(0)disk(0)rdisk(0)partition(0)`, with device
  paths of a vendor node and the partition's node (the loader finds its disk and partition from them).
  The console is the firmware's (ARC control sequences out, keys in); there are no variables (the loader
  then reads BOOT.INI), no configuration tables, and every other entry answers EFI_UNSUPPORTED. `Exit`
  goes back to the firmware's menu.
- The loader: no ACPI root is no error on ARM64 (`sumain.c`); **the caches**: the firmware runs without
  them, as the 32-bit one does, and the ARM64 kernel never turns them on, so the loader does when the
  boot services have ended (`BlArm64EnableCaches`, miscs.asm; nothing to do after EDK2).
- Memory on a Pi 4 is what the board's firmware reports as the ARM's below 1 GB, as on the 32-bit port;
  the rest of a 2, 4 or 8 GB Pi 4 is not given to the system yet (its older devices address the first
  gigabyte only). A Pi 5 gives all of it since 2026-12-22 (`arcfw/arm/jxmemory.c`: the `/memory` node of
  the device tree; the firmware maps the first 4 GB, `arcfw/arm64/mmu.c`).

**Reached on 2026-12-12 (stage 3, first part):** `hals\halarm64\halrpi.c`: with no ACPI root in the
loader block and Cortex-A72 cores the HAL takes the BCM2711's fixed map (GIC-400 at 0xFF841000 and
0xFF842000, the virtual timer's interrupt 27, the PL011 at 0xFE201000, four processors), resets through
the power manager's watchdog (as `halarm\jxreturn.c`) and calls no run-time service (no real time
clock). In QEMU `raspi4b` the uniprocessor kernel then initializes with the clock interrupt running,
loads the boot drivers and stops with bug check 0x7B (INACCESSIBLE_BOOT_DEVICE, from
`IopMarkBootPartition`): the system on the card was installed in `virt` and has no driver for the SD
card. Next: `bcmemmc` and the HAL's Pi devices (`halpnp.c`) for ARM64, then the other processors
(`HalStartNextProcessor` returns FALSE on the Pi: they wait in the firmware for their restart blocks).

**Reached on 2026-12-12 (stage 3, the boot disk):** the system on the card starts to the Welcome
screen in QEMU `raspi4b` (`tools/pi4/mkcard.sh` makes the card from the kernel test's disk, `run.sh`
runs it, `shot.sh` takes a picture). What it took:
- **The devices.** The firmware writes its ARC configuration tree out as a configuration table of EFI
  (`boot\inc\arctable.h`; `FwEfiInitializeTree`), the loader adds the components to its own tree
  (`boot\efi\arm64\fwtree.c`: not the disks and the processors, which it and the kernel describe
  themselves), and the HAL enumerates them on the Pi as the 32-bit HAL does (`HalpAddChild`, back in
  `halpnp.c`): ARC\ScsiAdapter with its registers, the mailbox and interrupt 158.
- **`bcmemmc`** builds for ARM64 as it is and runs: card found, interrupts, sectors read.
- **The DMA adapter of a device of the board.** The 64-bit kernel asks only the bus for it
  (`IoGetDmaAdapter`: no legacy fallback), so the HAL's devices answer the bus interface.
- **A clock.** With no time at all winlogon ends (GAPS.md). The loader takes the firmware's time into
  the loader block (`FirmwareTime`) and the HAL keeps a clock in memory from it (`halrpi.c`).
- **The other processors** (the same day): no PSCI, so the HAL fills the restart block of a processor
  that waits in the firmware (the ARC system block is at 0x1000) with the address of
  `HalpProcessorStart` and its argument, sets the start bit and sends an event
  (`HalpRaspberryPiStartProcessor`); `HalpProcessorStart` turns the firmware's translation off and
  empties the data cache of a processor that comes with its caches off. All four take the clock
  interrupt; the multiprocessor kernel reaches the Welcome screen.
- **No map registers means a base of NULL** (`jxhwsup.c`): the 64-bit scsiport gives whatever base an
  adapter channel returned to `PutScatterGatherList`. That is the path of a miniport that does not ask
  for physical addresses, which bcmemmc is with programmed I/O (as on a board, and in this test): the
  HAL then freed what lay before its adapter object if a byte there was not zero. Bug check C2 at the
  first request on the multiprocessor kernel; on the uniprocessor one the byte happened to be zero.
- **Uncached common buffers** on the Pi: a second view of the pages, mapped as memory that is not
  cached (`HalAllocateCommonBuffer`), for what the VideoCore reads from memory.
Stage 3 is done as far as QEMU shows it; GAPS.md (the Pi 4 section) has what is open. Debugging: the
kernel's bug check with its call chain by `scratch/a64/pi4bug.sh` (KBRK_MAP for the multiprocessor
kernel), the SD card miniport's trace on the serial port with `/SOS /SDTRACE` in the card's BOOT.INI.

**Reached on 2026-12-12 (stage 4, as far as QEMU has the devices):** the test card has the board's
drivers, and bcmusb, bcmvideo (with framebuf), Bcmsound and bcmv3d run beside bcmemmc on four
processors, to the Welcome screen. What it took:
- **The firmware's bus is the first bus of the hardware description**, as on the 32-bit port: the
  drivers read their devices at `MultifunctionAdapter\0`. The loader puts the firmware's components
  before its own (`fwtree.c`), and describes no ACPI BIOS where there is none (`arctree.c`: that node
  was an internal bus before the board's).
- **The kernel leaves a display controller the firmware describes alone** (`config\arm64\initarm64.c`):
  it wrote its "UEFI Frame Buffer" over the VideoCore's entry, and bcmvideo did not know its device.
- **bcmvideo maps the frame buffer as uncached memory, not as a device** (ARM64): a copy at any
  alignment faults on device memory (bug check 1E, 80000002 in RtlMoveMemory).
- The multiprocessor kernel's libraries were those of 2026-12-06 and no longer linked:
  `scratch/a64/kernelmp.sh` builds them all. Debugging: `scratch/a64/pi4brk.sh`.

**Base drivers and text-mode setup (2026-12-12, after the user's "entirely baked in" and "build text
mode setup").**
- One installation has the drivers of every ARM64 machine of the port. The hive INF of the ARM64 mirror
  gets `drivers\inf\arm64\hivesys.add` (the Pi's SD controller and USB port driver, the PCI bus, the
  LSI 53C810, the UEFI frame buffer, USB controllers and HID, bound through the critical device
  database) and `hivesft.add` (the Pi's sound driver under names of its own beside the WDM audio
  system); `tools/xptxt64.pl` adds the drivers of a PCI machine to the lists text setup loads. The Pi's
  INFs are in the setup source and its catalogs. `tools/a64krn/run.sh` applies the ARM64 hive INFs as
  text setup does (then `build/xphive-setup.reg` again: the INF leaves the code pages empty).
- `setupldr.efi`: `boot\setup\arm64` (BlStartup, the display and adapter lists), the EFI cases of
  setup.c for ARM64, `SlDetectHal` in `boot\lib\haldtect.c` (the Pi by the firmware's name of the
  system, else `arm64_mp`); `build/make-xpsetupldr.sh` links it as `make-xposloader.sh` links the
  loader. The loader no longer calls the root of its tree an Itanium.
- Text setup: the system partition (sppart3.c), the loader's directory \EFI\BOOT (sputil.c), the
  mouse map, the loader in `[SystemPartitionFiles]` renamed to BOOTAA64.EFI by its line of the layout.
  `tools/a64txt/mkdisk.sh` makes the disk (the source of the kernel test, the driver cabinet, the copy
  list without what is not built, an answer file); `scratch/a64/trun.sh` runs and drives it.

- What the restart into the installed system needed (2026-12-12): the loader copied as BOOTAA64.EFI by
  the third field of its `[SystemPartitionFiles]` line (not by the layout line); BOOT.INI written by
  text setup; `Parameters\PnpInterface` of symc810 and bcmemmc in the hive INF (STOP 7B without: the
  port driver does not take the miniport for a Plug and Play device); the base drivers copied always,
  not by what text setup found (pci, bcmusb, bcmvideo, the class drivers); directory 82, SysWOW64, in
  `[WinntDirectories]` (the session manager ended with C0000034 making the 32-bit known DLLs).

## Open questions

- **The disk in QEMU and Fusion.** XP has drivers for IDE and SCSI adapters of its time; `virt` offers
  virtio, NVMe, AHCI and USB. Fusion on ARM offers NVMe and SATA (AHCI). An AHCI or NVMe miniport is needed;
  Server 2003's tree is to be searched first.
- **A 64-bit MIDL and type libraries.** The 32-bit build takes type libraries from the x86 CD; 64-bit ones
  must be generated.
- **The Pi's UEFI firmware on the Pi 5** and what its ACPI tables describe.
- **The working set index in a page table entry: settled (2026-12-04).** It is not kept there
  (miarm64.h, as x86 without PAE): `_HARDWARE_PTE_WORKING_SET_BITS` should become 0 in arm64.h and the
  field of `HARDWARE_PTE` reserved, which is still to be done; the memory manager's own entry
  (`MMPTE_HARDWARE`) has no such field already.
$1**Which pieces of the 32-bit port are not 64-bit clean**: the W2K winlogon, the modules from Wine, pixpd3d8,
  the port's own drivers.
