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
| Firmware | UEFI with ACPI, from the first day. Bring-up in QEMU's `virt` machine with EDK2. The Pi through its UEFI firmware; no second boot path unless that proves unusable. |
| Loader | XP's own EFI loader (`base\boot\efi`, written for IA64): the ARC emulation over EFI, so that SETUPLDR and OSLOADER stay XP's. `BOOTAA64.EFI`. |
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
   (`xpgen.sh`) runs in the ARM64 mirror and `ntos.h` compiles. **Not done:** `make-ksarm.sh` (ksarm64.h) for the
   machine, the scripts that still write `arm` (make-dll.sh, make-exe.sh, make-driver.sh, make-xpkernel.sh, the
   loaders), and the use of the assembler macros `kxarm64.h`/`kxarm64unw.h` (in the kits, by
   `build/get-msvc-arm64.sh`).
2. **Loader.** `base\boot\efi` for ARM64: file systems, the hive, the boot drivers, the loader block, the
   page tables, the jump. Surveyed 2026-12-04, not started: the boot library (`boot\lib`) compiles for ARM64 but
   for 14 files that wait for the per-machine pieces. To write: `bldrarm64.h` and the ARM64 cases of `bldr.h` and
   `arc.w` (in boot code the case to follow is IA64's wherever it stands for EFI: `SYSTEM_BLOCK` as
   `GlobalSystemBlock`, the EFI memory map, GPT; `TARGET_IMAGE` is ARM64), an `ARM64_LOADER_BLOCK` (the PCR and
   top level table pages, the stacks, the EFI system table and memory map, the ACPI root, the frame buffer of
   GOP), `boot\lib\arm64` and `boot\efi\arm64` in place of IA64's 17 files (memory and page tables, the
   transfer to the kernel, the I/O and PCI access the detection uses), `bldr\arm64\initarm64.c`, and the link
   scripts for `BOOTAA64.EFI` (make-xposloader.sh and make-xpsetupldr.sh write `arm`).
3. **Kernel to the first thread.** The run-time library is in (2026-12-04): `rtl\arm64` with the unwinder
   (`vunwind.c`, from the compiler's documentation of its unwind data: records and packed entries, prologues
   and epilogues, the frames of traps), exception dispatch and unwind (AMD64's `exdsptch.c`), the C language
   handler, context capture and restore, the interlocked lists, memory moves; `ke\arm64\genarm64.c` gives
   `ksarm64.h`. `ntosrtl.lib` builds, and `tools/a64unwind/run.sh` runs it under EDK2 in QEMU: a walk out of
   four frame shapes and exceptions through filters, termination handlers and handlers pass. Not exercised
   there: an exception inside a prologue or an epilogue, a collided unwind, a nested exception. Not written:
   long jump in `RtlRestoreContext` (with the C run-time's setjmp), the user mode trampolines
   (`trampoln.asm`, with ntdll). Then: `ke\arm64` (start, traps, system calls, context switch, interrupts),
   `rtl\arm64` (unwinding, exception dispatch), `mm\arm64`, the HAL; phase 1 to the session manager.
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

## Build

The build scripts name `/work/RASPI` and `obj/xp` everywhere. The 64-bit build therefore gets its own build
mirror of the same repository (`<build>/work64/RASPI`, mounted at the same place in the container) and its
own `obj`; what it builds for is decided by the mirror itself (`build/arch.sh`), which gives the container
`PIXP_ARCH=arm64` and the host tools of the 32-bit mirror. Sync it as the 32-bit one, to `work64/RASPI`. One
build stream at a time still holds across both. **Disk:** the 32-bit `obj` is 16 GB and lives on the large disk
since 2026-12-04 (`work/RASPI/obj` is a link to it; the mirror itself stays where it was, because the scripts
reach the source trees as `work/..`), which leaves the fast disk to the 64-bit build.

## Open questions

- **The disk in QEMU and Fusion.** XP has drivers for IDE and SCSI adapters of its time; `virt` offers
  virtio, NVMe, AHCI and USB. Fusion on ARM offers NVMe and SATA (AHCI). An AHCI or NVMe miniport is needed;
  Server 2003's tree is to be searched first.
- **A 64-bit MIDL and type libraries.** The 32-bit build takes type libraries from the x86 CD; 64-bit ones
  must be generated.
- **The Pi's UEFI firmware on the Pi 5** and what its ACPI tables describe.
- **Which pieces of the 32-bit port are not 64-bit clean**: the W2K winlogon, the modules from Wine, pixpd3d8,
  the port's own drivers.
