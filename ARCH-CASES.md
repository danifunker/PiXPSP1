# Per-architecture cases: what the XP tree needs for every processor it does not know

XP's source knows x86, IA64 and AMD64 (and, in older files, MIPS, Alpha and PowerPC). A processor it does
not know falls silently into the last `#else` of each chain, or into nothing where a block is `#ifdef _X86_`
only. This file is the list of those places, kept so that the next processor (ARM64 was the first, and is done; riscv64 is planned) does not
have to find them again: each row says what the tree does without a case, what the 32-bit ARM port did, and
what ARM64 will need.

How to use it for a new processor:

1. Go through the tables below and give each row its case (the ARM column names the file under `ported/`
   that has the pattern).
2. Every other file the ARM port touched for the processor's sake is found with
   `grep -rlE '^\+.*(_ARM_|_M_ARM|PROCESSOR_ARCHITECTURE_ARM|IMAGE_FILE_MACHINE_ARM)' ported --include='*.ntdiff'`
   (179 edit scripts on 2026-11-29): each `+` line with `_ARM_` is a place that wanted a case.
3. The sweeps that produced this list, with what they checked and found already handled and what they did
   not cover, are `ARM-SWEEP.md` (headers and the core components) and `ARM-SWEEP-DX-IIS.md` (DirectX and IIS).

Rules for new entries: a row for every case added for a processor's sake, at the time it is added; the
"without a case" column says what went wrong (or would), so that the row can be judged again for 64 bits.

## Calling convention and data layout (the dangerous ones: wrong values, no error)

| Where (XP tree) | Without a case | 32-bit ARM (2026-11-29 unless dated) | ARM64 |
|---|---|---|---|
| `public/sdk/inc/crt/stdarg.h`, `base/crts/crtw32/h/stdarg.h` | "A guess at the proper definitions for other platforms": `va_arg` steps by words, no alignment. An `__int64`, `double` or `LARGE_INTEGER` after an odd number of words was read one word early, and everything after it. Found through autochk hanging in chkdsk. | ARM branch with `_APALIGN` (alignment of the type), both headers. | **Done 2026-12-04**, both headers, as the compiler's own vadefs.h: `__va_start`, slots of 8 bytes, the alignment of the type, a type over 16 bytes by reference. Found as predicted: the "guess" printed the same value for every `%x` of the loader's BlPrint. `varargs.h` (the old style) still has only the guess. |
| `base/ntos/rtl/message.c` (RtlFormatMessage) | A 64-bit insert (`%1!I64d!`) taken from a `va_list` as two `va_arg(ULONG_PTR)`: skips no padding. | Under `_ARM_` one `va_arg(ULONGLONG)`, split in two. | Not needed (one slot of 64 bits; check the `_WIN64` path of the same code). |
| `base/crts/crtw32/h/cruntime.h` (`UNALIGNED`) | Empty for an unknown processor, inside the run-time's own sources: scanf stores a `double` or `__int64` to wherever the caller points with an aligned store. | `_M_ARM` added to the list that gets `__unaligned`. | Add `_M_ARM64`. |
| `base/ntos/io/iomgr` qsinfo.c, qsfs.c, dir.c, read.c, write.c, qsquota.c; `windows/core/ntuser/kernel` ntstubs.c, userk.h | Only x86 probes the caller's buffer for 4 byte (I/O) or 1 byte (win32k strings and arrays) alignment; every other processor gets the "RISC" rule (the natural alignment of the structure, 8 for a class with a LARGE_INTEGER, 2 for a Unicode string) and STATUS_DATATYPE_MISALIGNMENT otherwise. Code that passes a byte buffer works on x86 and fails elsewhere. | x86's rule for `_ARM_` (the user's decision; the processor reads unaligned). | 64-bit: the tree's `_WIN64` branches apply (natural alignment, x86's rule for WOW64); decide the same question again, ARM64 reads unaligned too. |
| `multimedia/directx/dmusic/dmsynth/mix.cpp` (Mix8, Mix16, Mix8Filter, Mix16Filter and the mono ones) | The C mixers add into the output buffer in their x86 and Alpha branches only ("TODO -- overflow detection on ia64"): every other processor computes each sample and drops it. DirectMusic through the interleaved path (DX6/DX7 style ports) is silent; the DX8 path (mixmulti.cpp) is right. | `MixAddSaturate` at each of the six places (not yet heard: no sound device in the emulator). | The same file, the same fix: it is not keyed on ARM, so ARM64 has it once this file is used. |
| `inetsrv/iis/inc/readmost.hxx` (CDataCache, the cached date strings of iisrtl) | The read barrier is IA64's `__mf` only; on another weakly ordered processor a reader can take a half written value. | `__dmb(_ARM_BARRIER_ISH)` for `_M_ARM`. | `__dmb` too (`_M_ARM64`). **The class of problem is wider**: lock-free code written for x86's ordering (double-checked initialisation, spin flags) is not swept. |

## Platform names and switches (wrong or missing behaviour)

| Where | Without a case | 32-bit ARM | ARM64 |
|---|---|---|---|
| `base/subsys/sm/server/sminit.c` | `PROCESSOR_ARCHITECTURE=Unknown` in every process's environment. | `ARM`. | `ARM64` (and `PROCESSOR_ARCHITEW6432` handling if WOW64 comes). |
| `base/ntsetup/syssetup/registry.c` (`ARCH_DIR`) | Anything not x86 is `ia64`: MiniSetup judges a source on disk missing. | `arm`. | The platform directory of that build. |
| `base/pnp/setupapi` infsdisk.c, infflist.c, infopenv.c, diutil.c, fileq1.c | A caller that names the platform (SP_ALTPLATFORM_INFO) is refused: no `.NTARM` decoration, no `arm` source disk suffix. The native path was ported earlier (inf.h, infload.c). | Cases for `PROCESSOR_ARCHITECTURE_ARM` in each switch and both checks. | New suffix strings (`.NTarm64`) and cases in the same places, and in inf.h/infload.c. |
| `shell/shell32/cpnamespc.cpp` (`IsX86`) | False: Control Panel hides the Network Setup Wizard and System Restore tasks and does not use the User Accounts of Home Edition. | True for `_ARM_` too (the port builds all three). | The same, if those are built. |
| `shell/services/bamsrv/*.cpp`, `shell/services/dll/shsvcs.def`, `dll/sources`, `shell/ext/gina/systemsettings.cpp` | The Fast User Switching Compatibility service is compiled for x86 only, yet registered on every 32-bit build: a service that cannot start. | Built and exported for `_ARM_`. | XP removes the service on `_WIN64` (bamservice.cpp); decide then. |
| `base/ntos/config/cmgquota.c` | SYSTEM hive limit 32 MB (x86: a quarter of memory, 200 MB at most). | x86's formula. | The same question for 64 bits. |
| `ds/win32/ntcrypto/randlib/cpu.c` | No CPU counters in the random number generator's seed ("no non-x86 counter handling code at this time"). | PMCCNTR (enabled there) and CNTVCT, kernel mode. | PMCCNTR_EL0 and CNTVCT_EL0, readable in user mode too if enabled. See also "Open". |
| `base/ntsetup/syssetup/storinst.c` (`DISABLE_IMAPI`) | CD burning service disabled on anything not x86. | Left disabled on purpose (the user, 2026-11-29: no CD burning on a Pi). | Decide per machine. |
| D3D links: `dxg/d3d/dx6/d3d/sources.inc`, `dxg/d3d/dx7/link/sources.inc`, `dxg/d3d8/bldlink.inc` (2026-11-30) | `!if !($(AMD64) \|\| $(IA64))` takes "not 64-bit" for x86: the i386-only prebuilt Intel/AMD geometry libraries (ipsgp, ikpsgp700, iwpsgp700, ikpsgp800, iwpsgp800), x3d.lib and the MMX rmmxspan.lib are asked for. | `!if $(386)` in the port's copies (not keyed on ARM). The code that would call them is `_X86_`. Not done: `dxg/swrast/rgb/{dll,lib}/sources`, `dxg/d3d8/gensym` (not built). | Nothing more: `$(386)` is 0 there too. |
| D3D primitive setup `dxg/d3d/dx6/rast/setup/daytona`, `dxg/d3d/dx7/rast/setup/daytona` (2026-11-30) | Only `i386\sources` (assembler walk and setup), `amd64\sources` and `ia64\sources` (the C ones, `cppsrc.inc`) exist: an unknown processor gets neither, and rsetup.lib lacks TriSetup_*, AddFloatAttrs_*, FillSpanFloatAttrs_* (34 names unresolved in d3dim700.dll). | `ported/.../setup/daytona/arm/sources`: `cppsrc.inc`, with ARM_SOURCES set from its O_FILES (srcmacro.sh does not expand the `$(TARGET_DIRECTORY)_SOURCES` it defines). | An `arm64\sources` the same way. |
| `multimedia/directx/dxdiag/sysinfo.cpp` (GetProcessorVendorNameAndType) (2026-11-30) | The NT chain knows IA64, MIPS, Alpha and PPC: the System tab and the saved report say "Unknown". Processor speed is `_X86_` only. | An ARM case: ProcessorNameString, else Identifier, of `HARDWARE\DESCRIPTION\System\CentralProcessor\0`, else "ARM". No speed. | Add `PROCESSOR_ARCHITECTURE_ARM64` to the same case. |
| `base/ntsetup/textmode/cmdcons` main.c, bootsect.c (Recovery Console: FIXBOOT, FIXMBR) | Both commands are switched off on an ARC machine (`RcIsArc`); the code behind FIXBOOT writes an x86 boot sector, FIXMBR says "only on x86". | 2026-11-30: FIXBOOT stays and copies the system loader again (`\arm\osloader.exe` of the card to `\OS\WINNT50`); FIXMBR stays off (no first-sector code is run). | The same shape: the loader of that build; if the boards start through UEFI there, the EFI branch of the console instead. |
| `base/boot/setup/setup.c` (SETUPLDR, `ImageType=cmdcons`) | The console is loaded from `\cmdcons`, the directory `winnt32 /cmdcons` makes on a PC. | Under `_ARM_` from the directory the loader was started from (`\arm` of the card); the firmware has a menu entry that starts it so. | The same, with that card's directory. |
| `multimedia/opengl/client` (opengl32.dll: the entry points of the API) (2026-11-30) | Assembler for i386 (`gliapi.asm`, `noopapi.asm`) and IA64 (`gleapi.s`): with neither, the 342 gl* exports do not exist. | `client\arm\sources`: the C of the tree, `glapi.c` (each entry calls through the dispatch table of the thread) and `noopapir.c`. | The same two files. |
| `multimedia/opengl/server/generic` (glgen.lib: the generic implementation, MCD glue, allocation) (2026-11-30) | Pass 0 compiles and runs `gl<arch>.c` to write the structure offsets for the assembler (or m4 for AMD64/IA64); i386 has spans, transforms and primitives in assembler. | `makefile.inc`: an ARM branch that writes an empty header; `arm\sources` with no sources (the C of the tree is used). | The same. An assembler span or transform later would need the real offsets. |

## Open (known, not done)

| Where | Without a case | Note |
|---|---|---|
| `printscan/ui/printui/compinfo.cxx`, `printscan/print/spooler/splsetup/install.c` | Printer "additional drivers" does not know the platform (splsetup/util.c is ported). | Not traced end to end. |
| urlmon cdlapi.cxx, shdocvw iedisp.cxx (`navigator.cpuClass`), mshtml history.cxx, `base/wmi/ntdll/trcapi.c`, devmgr sysinfo.cpp, newdev miscutil.c | The processor is "Other"/unknown/blank. | Cosmetic. |
| `windows/core/ntgdi/gre` GDITrace `(va_list)&firstParam` in functions that are not variadic | Garbage after the fourth traced value. | Debug tracing only. |
| `base/ntdll/query.c`, `base/ntos/ob` (`#if i386`), rpcrt4 memory.cxx | Stack back traces and object reference tracing record nothing. | Needs RtlWalkFrameChain for the processor. |
| A hardware random number generator | The seed has timing sources only. | The Pi has one (BCM2835 RNG; RNG200 on the Pi 4): a HAL or driver feed into ksecdd would be the real source. |
| `multimedia/directx/dxg/d3d/dx6` d3dcreat.cpp, d3ddev.cpp | Direct3D 6 refuses the Ramp device on anything not x86. | For when old games are tried. |
| IIS SMTP: `staxcore/fcache2/dll/fcache.cpp`, `staxinc/align.h` (`#error`), `staxinc/sync.hxx` | Do not compile for an unknown processor. | Not built; work items for SMTP. |
| `inetsrv/iis/setup/osrc/initapp.cpp` | IIS setup calls every unknown processor "x86": x86-only INF entries run. Right for the port by accident. | Make it explicit. |
| Memory ordering in lock-free code (dplay pools, dsound/dmusic threads, atq, double-checked initialisation everywhere) | x86 orders stores; ARM does not. | Not swept: the most likely remaining class of ARM-only faults in threaded services. Full lists: `ARM-SWEEP-DX-IIS.md`. |

## Windows Installer: the processor of a script (2026-12-02)

`admin\darwin\src\engine\script.cpp` (CScriptGenerate::InitializeScript) and `inc\script.h`: the low and
high word of the script header's platform are chosen from Alpha, x86 and IA64 alone, anything else is a
failure (error 1711 at the first record of every installation). ARM added. `engine.cpp` ProcessPlatform
already took ARM with Alpha ("we accept anything"). For ARM64: the same two places, and the question of
which packages to accept once x86 code runs.
`shell\shell32\dll.cpp`: INSTALL_MSI (webfldrs.msi, x86 code of Office) is not defined for ARM.

## ARM64: the headers (2026-12-04)

Branch `arm64`, `ARM64.md`. The cases of the shared headers so far, each either the twin of the `_ARM_` case
(what is the processor's) or of the `_AMD64_` case (what is the 64-bit system's):
`base\published` ntdef.w (UNALIGNED, POINTER_64, FIRMWARE_PTR, DECLSPEC_IMPORT, the 64-bit shifts), nt.w
(ntarm64.h, nxarm64.h), ntrtl.w (the 64-bit cases, RtlExtendedMagicDivide inline), ntimage.w (machine 0xAA64,
IMAGE_REL_ARM64_*), ntpsapi.w (GDI_HANDLE_BUFFER_SIZE64, no WX86), ntxcapi.w (RtlUnwindEx), mce.h;
`ntos\inc` ntos.h, ex.h (fast mutex functions, ExInterlockedCompareExchange64, SLIST region, no obsolete
lookaside locks), ke.h (KeLowerIrql/KeRaiseIrql as functions, KeTickCount a LARGE_INTEGER, process ids),
hal.h, io.h (no pshpack4), ps.h (PsInvertedFunctionTable), perf.h (cycle count).
Left as AMD64's alone: KINTERRUPT.TrapFrame, KTHREAD.AlignmentEmulationFlags, KPROCESS.IopmOffset, the HAL's
NMI/machine check/MCA interfaces, RtlCopyMemoryNonTemporal, `__stdcall` (the compiler ignores it).

## ARM64: the loader (2026-12-04)

`ARM64.md`, "The loader and what it hands the kernel". The loader is XP's EFI loader, which the tree has for
IA64 alone, so a case is the twin of `_IA64_` wherever that stands for "the firmware is EFI":
`base\published` arc.w (`SYSTEM_BLOCK` is `GlobalSystemBlock`; `ARM64_LOADER_BLOCK`), `boot\inc` bldr.h
(TARGET_IMAGE, the headless terminal, OsLoaderBase, the escape sequence, GPT), netboot.h, `boot\lib`
blres.c (the image's resources by its NT headers), bootlib.h (DRIVE_CONTEXT.DeviceHandle), the includes of
bldria64.h and bootia64.h in the shared sources (bldrarm64.h and `efi\arm64\bootarm64.h` are those headers
with the ranges of memory and the PAL taken out), `boot\bldr` osloader.c (the loader's name, BuildArcTree
in place of NTDETECT), regboot.c, `boot\tftplib` (ia64\rom.c, the UDP routines over PXE).
Not IA64's twin, on purpose:
- `boot\efi\sumain.c`: the SAL, the PAL and the memory descriptors (IA64's fixed regions below 80 MB that
  its translation registers cover) are IA64's alone; ARM64's descriptors are built in `efi\arm64\memory.c`.
- `boot\lib\blmemory.c`: IA64's limits of 16 MB to 80 MB are not ARM64's (its bounds are those of the run
  of memory it took).
- `boot\efi\biosdrv.c`: BlGetDriveId, GetHardDrive, GetDriveCount and the two Find routines know ATAPI,
  SCSI and vendor device paths; ARM64 has `efi\arm64\efidisk.c` (any whole disk with media).
- `boot\efi\entry.c`: the boot partition's name by that numbering, not by the bus of the boot device.
- `boot\bldr\osloader.c`: the boot debugger and resume from hibernation stay IA64's (not ported); the
  kernel is entered by `BlTransferToKernel` (its own stack and page tables), not by a call.
- `boot\bldr\i386\parsboot.c` (BOOT.INI and its menu), which IA64 does not use at all: built for ARM64,
  with the PC's boot sector chaining left to `_X86_`, the display operations by the EFI routines, and the
  messages taken as Unicode (the file assumed strings of bytes throughout); `efi\arcemul.c`
  BlpTranslateDosToArc, which was under `#if 0`, is ARM64's for the same file.
Found on the way, not ARM64's alone: `boot\efi\biosdrv.c` and `efiutil.c` computed the pages of nine
allocations as `size >> PAGE_SIZE` (zero pages, always) and then wrote to them and freed them; corrected to
the pages the size needs.
`base\crts\crtw32\string`: the machine's list of sources for the kernel's run-time (`nt\arm64\sources`, the
portable C, as the 32-bit port's `dll\arm\sources`). `base\ntos\rtl\arm64\chkstk.asm`: no probing in the
loader either (there is no TEB behind x18 there).

## ARM64: PCI, the storage stack, a boot disk (2026-12-05)

- `base\ntos\mm\sysload.c`: the kernel's resource section is found and made writable for the bug check
  (`MiLocateKernelSections`, `MmMakeKernelResourceSectionWritable`) under `_X86_` only in XP; ARM64 added,
  as Server 2003 added AMD64. ARM64's page is made dirty with it: writable and clean is read only to the
  processor, and a bug check is no place for the fault that sets the bit.
- `published\ntarm64.w`: the closing `#endif` of the `_ARM64_` block carries the `ntminiport` marks, or
  the generated miniport.h has one `#if` more than `#endif`.
- `hals\halarm64`: an interrupt requirement of a PCI device (any line, 0 to 0xFF, from pci.sys) is
  translated to the one vector of the line the HAL routed (`HalpTranslatePciRequirements`); an x86 HAL
  leaves the choice to the arbiter and reprograms the router, which a GIC's fixed wiring does not have.
- `hals\halarm64`: I/O ports are memory (`HalTranslateBusAddress` returns the window with address space
  0); DMA has no map registers (see GAPS.md).
- The kernel exports what 64-bit drivers call and 32-bit ones had in line or from the HAL
  (`arm64def.src`): the S-list entry points, `KeTestSpinLock`, `KeTryToAcquireSpinLockAtDpcLevel`,
  `KeAcquireSpinLockRaiseToSynch`, `MmHighestUserAddress` and its kin as data, `RtlCopyMemory`,
  `RtlPcToFileHeader`, `RtlPrefetchMemoryNonTemporal`.
- `drivers\symc810` (NT 4.0's miniport): pointers kept in `ULONG` fields and casts used as lvalues
  removed; its own `UINT8`/`UINT16`/`UINT32` dropped for the system's. Not a processor case but found
  here: the driver passed a structure on its entry's stack as the context of `ScsiPortInitialize` and
  read it in its find-adapter routine, which XP's port driver calls after the entry has returned for
  an enumerated adapter; the adapter's kind is now taken from its PCI device identifier.
- pci, scsiport, classpnp, disk, partmgr, ftdisk, mountmgr, wmilib, fastfat: built for ARM64 with no
  change of their own.

## ARM64: ntdll and what it links (2026-12-05)

- `rtl\arm64\trampoln.asm`: the user mode dispatchers, entered with what ke\arm64 sets up: the context
  at the stack pointer for an APC (arguments in x0-x2, the routine in x3) and for an exception (the
  record in x19, the context in x20); a callout frame for a callback, the function taken from the
  PEB's table by the TEB in x18. `ntdll\arm64\ldrthunk.asm` hands the APC's context to the loader.
- `ke\arm64\trap.asm`: x18 is made the TEB on every return to user mode (a new thread's context has
  zero there, and a context set by a debugger may have anything).
- `ntdll\arm64\ldrctx.c`: the start address a relocated program's context carries is in x0.
- `ntdll\arm64def.src`: AMD64's list, and the interlocked functions the compiler calls by name.
- `published\winbase.w`: the interlocked functions are the intrinsics on ARM64 as on AMD64 (the x86
  branch made `InterlockedExchangePointer` a 32-bit exchange).
- `rtl\heappage.c`, `wmi\ntdll\tracelib.h`: ARM64 beside AMD64 (page size, alignment) and beside ARM
  (no cycle counter in user mode: the interrupt time).
- `rtl\arm64\exdsptch.c`: the user mode function table of the unwinder named AMD64's
  `KiUserExceptionDispatch`; ARM64's is `KiUserExceptionDispatcher`.
- `rtl\arm64\chkstk.asm`: the user mode probe did not assemble (a 64-bit mask and a page-sized
  immediate the assembler would not encode); shifts instead.
- `crts\fpw32\tran`: the portable C transcendentals as AMD64 takes them; `arm64\fpctrl.asm` gives the
  32-bit port's C (`arm\filter.c`, `arm\ieee.c`) the one word it works on, the FPSCR layout, from the
  two registers AArch64 keeps it in; `_frnd` is one instruction; `trans.h`, `cv.h` with ARM64 beside ARM.
- `crts\crtw32\misc\arm64`: `_setjmp`, `_setjmpex`, `longjmp`; `h\setjmp.h` has the jump buffer (24
  quadwords: frame, x19-x28, fp, lr, sp, FPCR/FPSR, d8-d15) and maps `setjmp` to `_setjmpex`;
  `rtl\arm64\restore.c` takes the registers of the buffer at the end of a long jump's unwind.
- `mm\creasect.c`: a 64-bit image may be ARM64's (the check named IA64 and AMD64).
- The build: the header pass uses XP's hsplit for a recipe with an extract file (`-x`, winbase.w), and
  quotes `SetStubsFile('...')` of the shfusion2 recipe for the shell. uuid.lib for ARM64 needs
  `com/published/idlole/*` built first (MIDL), then `com/published/uuid`, `mergedcomponents/uuid`.
- `ntdll\ldrinit.c`, `ldrsnap.c`, `ldrapi.c`, `ldrp.h`: the list of dynamic function tables is
  initialized and an image is put in and taken out of the loader's inverted function table under
  `_AMD64_` only; ARM64 added (the first local unwind of the loader looked ntdll's own function up,
  found no table and walked a list with no head). `RtlInitializeHistoryTable` stays AMD64's.
  `verifier.c`: the handle mark bit of a 64-bit system.
- Image bases (build/make-xplib.sh): ARM64 takes the tree's 64-bit table, `lib\amd64\coffbase.txt`; a
  base it has below 4 GB is moved up by 4 GB. With one default base for all, smss.exe and ntdll.dll
  met at 0x140000000 and the process could not be made (C0000018).
- `config\arm64\initarm64.c`: the kernel enters the processors in the hardware description
  (`CentralProcessor\<n>`: Identifier, VendorIdentifier, from the main identification register), as the
  x86 and IA64 kernels do; the 32-bit port has them from the ARC firmware's tree, and the EFI loader's
  tree has none. The session manager does not start without the identifier.
- `sm\server\sminit.c`: PROCESSOR_ARCHITECTURE is "ARM64". A 64-bit session manager needs
  `KnownDLLs\DllDirectory32` in the hive and the directory it names (tools/a64krn/disk.reg, SysWow64 on
  the test disk): the hive of the ARM64 system has to carry it (GAPS.md).

## ARM64: the screen, the other processors, the clock, kdcom (2026-12-06)

- `boot\bootvid\sources.inc`, `boot\kdcom\sources`: the test was `$(ARM)` alone, so ARM64 compiled
  XP's VGA code (it wrote to I/O ports that are not there, and showed nothing) and would have taken
  the 16550 package. `$(ARM) || $(ARM64)` now. **A sources file that tests `$(ARM)` is a case to look
  at for ARM64.**
- `boot\bootvid\armvid.c`: on ARM64 the frame buffer is the loader block's (`u.Arm64`), a pixel is
  made of the firmware's colour masks, and the address is the HAL's (`HAL_FRAME_BUFFER_VA`), not
  KSEG0 (memory is not all mapped there).
- `ntos\inc\arm64.h`: the HAL's range of addresses is 128 MB (4 MB, AMD64's, does not hold a frame
  buffer); the loader keeps page tables for it (`boot\efi\arm64\memory.c`).
- `boot\kdcom\armkdcom.c`: `PORT_SAVED` is set while the debugger has the port; the package took it
  for the opposite and sent and received nothing then (**both architectures**: the 32-bit kdcom never
  met a debugger). On ARM64 the port's address is the HAL's mapping and the line's rate is left as
  the firmware set it (the generic UART of the server base architecture has no divisors).
- `hals\halarm64`: `KdComPortInUse` is the HAL's to export; `KdGetAcpiTablePhase0` and
  `KdMapPhysicalMemory64` of the private dispatch table are set in `HalInitializeProcessor`, before
  the debugger initializes.
- `ke\arm64\initkr.c`: the multiprocessor kernel has an array of nodes that nothing fills (the
  uniprocessor one has `KiNode0` in it by its initializer; x86 fills it in kernlini.c): the first
  entry is set when the first processor initializes. `ke\arm64\allproc.c` has `KiQueryProcessorNode`
  (x86 has it in its allproc.c).
- `ke\arm64\ctxswc.c`: a flag another processor clears is read through a volatile pointer in a wait
  loop (`KiBarrierWait`): the compiler read it once and looped for good.
- `init\init.c` calls `HalInitSystem` on a processor that is started with the phase the system is in
  (1), not 0: the HAL tells such a call by the processor's number.
- `mm\sysload.c`: the multiprocessor x86 kernel's `Writable` bit of a page table entry is not
  ARM64's (which has the software dirty bit on both kernels).
- `rtl\mp\arm64\sources`: the machine sources are named for each variant directory (`up`, `mp`).
- `hals\halarm64\halint.c`: a GIC tells a processor its own bit in the target fields of the
  processor's own interrupts; QEMU's does so in the last three of them only.
- `hals\halarm64` is built `NT_UP=0` and takes its spin locks by the functions both kernels export
  (`KeAcquireSpinLockAtDpcLevel`): the uniprocessor kernel does not export `KiAcquireSpinLock`.

## ARM64: win32k (2026-12-06)

- Machine directories, each the 32-bit port's with AMD64's choices: `windows\core\kmode\arm64` (the
  service table and stubs: eight register arguments, quadword entries, the number in x16; the image
  base in the session space is AMD64's), `ntgdi\gre\arm64` (the C tiler, no assembly offsets),
  `ntgdi\math\daytona\arm64` (the IEEE float library), `umode\arm64`, `drivers\video\ms\port\arm64`
  (the 32-bit port's portarm.c: no video BIOS).
- Every place the 32-bit port wrote `defined(_AMD64_) || defined(_IA64_) || defined(_ARM_)` (GDI's
  floats are the processor's: `ntgdistr.h`, gre, the font drivers, gdi32's csxobj) now names
  `_ARM64_` too; `engine.hxx` and `csxobj.hxx` take AMD64's efloat.hxx. The x86 form of the
  transforms in `DC_ATTR` (hmgshare.h, for the x86 programs of arm!32) is **not** taken on ARM64:
  its 32-bit side is WOW64's (stage 5).
- `kmode\win32k.src`: an ARM64 section of the kernel's routines a display driver takes through
  win32k (AMD64's list, and the interlocked functions the compiler calls by name).
- `ntcon\server\input.c`: the recursion count of a critical section that is held once is 1 (x86,
  AMD64, ARM, ARM64; IA64's is 0).
- `mm\session.c`, `mm\sysload.c`: `TempPte.u.Long |= MM_PTE_EXECUTE` makes an entry of a loaded
  image executable on the machines that have such a bit. ARM64's `MM_PTE_EXECUTE` is an entry of the
  protection table and is the processor's read only bit: the pages of an image loaded after boot
  were read only and written to for ever (the first such image is win32k.sys). Not done on ARM64.
  **Any use of an `MM_PTE_*` protection mask outside the protection table is a case to look at.**

## ARM64: the Win32 user mode core, first pass (2026-12-06)

- **MIDL** (`build/make-xpmidl.sh`, the host tool both builds share): XP's MIDL writes the 32-bit and the
  64-bit stubs of an interface into one file, under `#if !defined(_M_IA64) && !defined(_M_AMD64)` and
  `#if defined(_M_IA64) || defined(_M_AMD64)`. An ARM64 compile took the 32-bit stubs, without a
  word. The tool is built of a copy of `codegen\filecls.cxx` that names `_M_ARM64` in both. **Every
  ARM64 component with stubs built before this was wrong.** `rpc.w` (`__RPC_WIN64__`), `rpcproxy.w`,
  `rpcndr.w`: ARM64 beside the 64-bit machines.
- `com\rpc\ndr20\arm64` (new): the stubless proxy methods and the call of a server routine
  (stubless.asm), the delegation forwarders (forward.asm), the stubless client (IA64's, entered with
  the caller's registers) and `arm64args.cxx`. The format of the 64-bit machines has every argument
  in a quadword of a block, in order; ARM64 counts the general and the floating registers apart, so
  the block is made of the registers and the stack by the mask of floating arguments of the
  procedure's header (IA64's), and taken apart the same way for a server routine. The engine follows
  IA64 where it passes that mask (`Invoke`, interp2.h, srvcall, async, asyncu), where a float through
  `...` is a double (mulsyntx), and where the client call is split from its variadic entry (cltcall,
  asyncu); it follows AMD64 for the register type and the argument pointer (interp.h, ndrpall.h).
- `base\win32\client\arm64` (new): the context of a new thread, process or fiber (x0, x1 the start
  address and the parameter), the fiber switch (x19 - x28, fp, d8 - d15; the TEB in x18), the stack
  switch of a thread that ends. `sxs.c`: the processor architecture is ARM64's.
- `public\sdk\inc\crt\setjmp.h` had no ARM64 jump buffer (the C run-time's own header had); a field
  of it named `Reserved` met a macro of the console server, so it is `Spare` in both.
- `public\sdk\inc\crt\math.h`: the float functions the compiler has as intrinsics are not defined in
  line on ARM64 either. `ndr64types.h`: ARM64 is a platform.
- ATL (`atl21\atlwin.h`, `atlwin21.h`, `atl30\atlbase.h`, passport's `atlbase.h`): the thunk of a
  window procedure for ARM64 (two loads of the literals after the code and a branch).
- Where the 32-bit port wrote `defined(_ARM_)` beside `_AMD64_` or `_IA64_` in a test, ARM64 is
  named too (16 files of com, ds, admin, inetcore, sdktools; the negated tests get `&& !defined(_ARM64_)`).
  Three tests that name IA64 for another reason were left as they are (`ntrtl.w`, the loader).
- `ke\arm64\genarm64.c`: the offsets of a fiber, for kernel32's assembly.
- **`tools/arm64sweep.pl`** (2026-12-06): ARM64 beside AMD64 in every preprocessor test of the tree
  that names IA64 and AMD64 together ("a 64-bit machine"): 198 lines of 115 files, 109 of them
  new versions (`ported/...`). Left out on purpose: the kernel, loader, HAL, C run-time and ntdll
  (ported by hand), `base\published`, and the headers the header pass makes. A test of one machine
  alone, and a chain `#if IA64 ... #elif AMD64`, are not touched: those are still found one at a
  time (`ndrmisc.h`'s argument pointer was one).
- Makefiles say it too: `!if $(IA64) || $(AMD64)` in `rpc\runtime\dll\sources.inc` and
  `rpc\ndr20\sources.inc` (the NDR64 engine is part of a 64-bit rpcrt4). Seventeen such lines in the
  tree; `!IF $(IA64)` alone is seventy more, each to be read.
- The public RPC headers are the checked-in copies (`public\sdk\inc\rpc.h`, `rpcproxy.h`,
  `rpcndr.h`), not made of `com\published\inc\*.w` by this build.
- The jump buffer's registers x19 - x28 are one array (`Saved19To28`): `kbd.h` has scan code macros
  named X19 to X28, and the console server includes it before `setjmp.h`. For the same reason
  `ntcon\server\precomp.h` undefines them before `ntosp.h` on ARM64 (the structures of the kernel
  have the registers by name).
- `com\rpc\ndr64`: the same three `Invoke` calls and float promotion as ndr20.

## ARM64: the cases the 32-bit port added for ARM alone (2026-12-06)

The 32-bit port wrote about 230 tests of `_ARM_` (or `_M_ARM`) into 142 files of the tree. On ARM64
none of them is true, so each falls into the `#else` of its chain: an `#error` where there is one,
silently the wrong case where there is none. They were read one at a time; `tools/arm64chain.pl`
writes the ARM64 branch of a chain where it is the ARM one under the other name.

- **The names of the platform** are those Windows has for ARM64: the INF decoration `.NTARM64` and
  the source disk suffix `arm64` (setupapi: `inf.h`, `infload.c`, and every switch over an alternate
  platform), the platform directory `arm64` (syssetup `dynupdt.c`, `registry.c`; sfc `sfcp.h`;
  ocmanage `.arm64`), `ClassInstall32.NTARM64` (`afpnp.c`), `AutoRun.Arm64` (shell hardware
  detection), `PROCESSOR_ARCHITECTURE_ARM64` and `IMAGE_FILE_MACHINE_ARM64` wherever the ARM case
  had the ARM constants (setupapi, fusion's default architecture, the Windows Installer's script
  header, the dump header and default machine of dbghelp, the stack walks of ole32, burnslib, DirectUser,
  MFC and IIS). comctl32's side-by-side directory is `arm64_comctl32_6.0.0.0_0000`.
- **Decisions of the port, not of the machine**, which were written as `_ARM_`: no product activation
  (`syssetup\utils.cpp`), the Welcome screen as the default (`shgina\dllreg.cpp`), the Home Edition
  features in Control Panel (`cpnamespc.cpp`), the bad application manager service built
  (`shell\services`, fourteen files and its `sources`), no Web Folders package (`shell32\dll.cpp`),
  no Wireless Zero Configuration (`netsetup\edc.cpp`), the time peer polled at each start
  (`ntpprov.cpp`), the hive limit (`cmgquota.c`), the Windows Installer accepting any package
  platform and its allocator's alignment of 8. All of them hold for ARM64 as well.
- **Not taken over**: everything of arm!32, the 32-bit port's layer for x86 programs (`ldrinit.c`,
  `srvtask.c`, `vdm.c`, `hooks.c`, `queue.c`, kernel32's two private exports): ARM64 gets WOW64 as XP
  has it for its 64-bit machines. `rtl\message.c`: a 64-bit insert is two list entries on ARM64 as on
  AMD64 and IA64. The alignment tests `_X86_ || _ARM_` of the first sweep: ARM64 takes the Win64 case,
  but for `stralign.h` and `uastrfnc.h`, where ARM64 is with the machines that need no aligned
  string functions (as today's SDK has it).
- **kernel32.def**: the forwarders to ntdll's unwinder are AMD64's set, and `BaseProcessStart` and
  `BaseThreadStart` are exported without thunks, as on AMD64.
- **`ds\win32\ntcrypto\randlib\cpu.c`**: the counters the random number generator gathers in kernel
  mode are PMCCNTR_EL0 and CNTVCT_EL0, read with the compiler's `_ReadStatusReg`.
- **Machine directories**: `arm64\sources` beside each `arm\sources` the port added, in syssetup
  (the ARM platform file: nothing to do), imagehlp (the checksum in C), dbghelp (no Debug Interface
  Access libraries) and the COM call frames (below). Fifteen more are open: the C run-time DLL's
  directories, mshtml, IIS's spud, Direct3D's rasterizer setup, OpenGL.
- **The COM interceptors** (`com\ole32\com\txf\callframe\arm64`): the methods of the four vtables
  are assembly on ARM64. The 32-bit port, like AMD64, has them as C++ functions of variable
  arguments that take the address of `this` as the argument list; the ARM64 compiler keeps x0 away
  from x1 - x7 in such a function, so the list would be broken. The assembly stores x0 - x7 right
  below the caller's stack arguments and hands that list on. `Invoke` loads x0 - x7 and the stack
  from such a list. Floating point arguments (d0 - d7) are not carried: GAPS.md.
- **A minidump** (`minidump\platform.h`, `minidump.c`): the program counter and stack pointer of the
  ARM64 context, and its 33 registers scanned for module references.
- **ATL** (`atl30\atlcom.h`): the thunk of a method called through `__stdcall` is ARM64's too.
- Makefile conditions that named ARM alone: `shell\services\dll\sources`, pchealth's binary release,
  the export list rule of `netui\common\src\dll3`, dbghelp's `sources`.
- **The build**: a component's generated headers (MIDL, the message compiler) are made by the `idl`
  directory beside it, which the 32-bit build made once by hand. `scratch/a64/pass0.pl` finds them
  from the `$(O)` directories the INCLUDES of a component name.

Open from this reading: text setup (`sppart3.c`, `spsetup.c`, `bootsect.c`: the disk layout and boot
entries of a UEFI machine), the spooler's platform (`splsetup\util.c`: an environment name for ARM64
drivers), MFC's dispatch call (`oledisp1.cpp`, `dispimpl.h`, `afxv_cpu.h`), Direct Animation's
export list, the side-by-side store's name for the architecture.

## ARM64: the filters and termination handlers of the C compiler (2026-12-06)

- **`rtl\arm64\chandler.c`, `xcptmisc.asm`, `exdsptch.c`**: on ARM64 an exception filter or a `__finally`
  block is a routine of its own that takes the frame pointer (x29) of its function as its second
  argument and runs with that function's x19 - x28. Both are in the nonvolatile register record of the
  dispatcher context; the establisher frame the unwinder returns is the stack pointer of the caller and
  is of no use to it. The handler passed the establisher frame, as AMD64's does, and the dispatcher
  pointed the record at the context it had already unwound. A `__finally` of ntdll's loader then
  addressed its locals 16 bytes off (the first process that loaded a DLL, csrss, ended with
  STATUS_SXS_INVALID_DEACTIVATION). `RtlpExecuteCHandlerFunclet` loads the registers and calls the
  routine; the dispatcher keeps the registers of a function before it unwinds it. Kernel and ntdll both.
- **`tools/xpimports.pl`**: reads 64-bit images (the wider optional header, 8-byte thunks).
- **`build/make-xplib.sh`**: a target of NTTARGETFILE0 in another directory's `$(O)` named by a full path
  (`$(PROJECT_ROOT)\inc\$(O)\brdispp.h`) had only one of its two path changes applied, so its rule was
  never found; and a run for a program of UMAPPL no longer empties `$(O)` (the message header of the
  library was gone before the directory beside it was built).
- **`winbase.h`**: the ARM64 change is in the checked-in public copy, not in `winbase.w`: making the
  header anew replaced the copy the 32-bit port keeps, which has two repeated typedefs taken out for MIDL.
- **`ntarm.w`**: the prototype of `NtCurrentTeb` in the ARM part is for ARM alone (MIDL takes a second
  prototype for an error; every other machine read it too).
- **The test disk** (`tools/a64krn`): SOFTWARE and DEFAULT hives made of the CD's `hivesft.inf`,
  `hivecls.inf` and `hivedef.inf` (`mkhives.sh`, `tools/inf2reg.pl -software | -default`), and the
  language tables kernel32 maps.
- **The display in the hardware description** (`config\arm64\initarm64.c`): the frame buffer's
  controller is entered under the first internal bus the description has (the loader's "ACPI BIOS"
  adapter), not under an adapter of its own. The video port driver counts the display controllers it
  asks for across all buses of a type, so controller 0 of a second internal bus is never asked for;
  the miniport was unloaded and win32k stopped with 0xB4. With this, `efifb.sys` and XP's `framebuf.dll`
  put win32k in graphics mode on the firmware's frame buffer (QEMU, 800 x 600).
- `dxg.sys` and `dxgthk.sys` build as they are and are on the test disk.

## ARM64: the C run-time DLL and C++ exception handling (2026-12-06)

- **msvcrt.dll** builds for ARM64 (the 32 components of `base\crts` for the DLL) and links with nothing
  unresolved. New machine files: the stack probe (`startup\arm64\chkstk.asm`), `_fltused`
  (`dllstuff\arm64\dllsupp.asm`), the routines of structured exception handling and nonlocal gotos
  (`misc\arm64\jmpuwind.asm`), and `arm64\sources` in nine directories. The compiler helpers of the
  32-bit machine (division, shifts, 64-bit conversions) have no ARM64 counterpart: the processor does them.
- **`libw32\msvcrt.src`**: the C++ names of the exports are the ARM64 compiler's (64-bit pointers,
  `size_t`): a section of their own, made from the 32-bit list and the names the objects define. XP's
  AMD64 section has the names of an early compiler and is of no use. `_setjmp` for `setjmp`, no `_dtoul`.
- **C++ exception handling** (`crtw32\eh`): the frame handler of the 32-bit port serves ARM64 too. The
  compiler's tables are the same (image offsets, the state in the frame at `dispUnwindHelp` from the
  establisher frame) with one field more in a handler, `dispFrame`. What differs:
  - `langapi\include\ehdata.h`: addresses are 64 bits (`EHADDRESS`), a pointer-to-member displacement and
    the displacements of a handler are `int`, the dispatcher context is ARM64's, and the header packs its
    structures to 8 on ARM64. With the packing of 4 it has for every other machine the type descriptor
    and the exception record, which hold pointers, were read 4 bytes off: a catch block was entered but
    its object was never stored.
  - `eh\arm64\handlers.asm`: a catch block or unwind action is called with x19 - x28 and x29 of its
    function loaded (it is not handed the frame as an argument, unlike a filter of C). The routine must
    not have a frame pointer of its own in its unwind codes (`PROLOG_SAVE_REG_PAIR_NO_FP`): x29 is the
    funclet's function's while it runs, and an exception rethrown from a catch block is dispatched
    through this frame.
  - `frame.cpp`: the search of the try blocks tested the entry before the map before it tested for the
    end of the map; on a 64-bit machine that entry is at an address 80 GB away. `throw.cpp`: the
    parameters of the exception are `ULONG_PTR`. The vector constructor and destructor iterators take
    `size_t`.
- **`rtl\arm64\chandler.c`**: a target of an unwind at the end address of a scope is outside the scope.
  The ARM64 compiler puts the continuation of a `return` out of a `__try` body there, after the call of
  the `__finally` block in line, and expects the handler to call the block; AMD64's handler, which this
  one was made from, takes that address for a leave within the scope. ntdll's `LdrpLoadDll` left the
  loader lock held that way and the second thread of csrss waited for it for ever.
- **The test** (`sdktools\ehtest`, run as the initial command of the session manager: `A64KRN_INITIAL=ehtest.exe`):
  eight of eight, the first Win32 program of the ARM64 build to run to its end.

## ARM64: winlogon starts (2026-12-06)

- **`rtl\arm64\trampoln.asm`, KiUserCallbackDispatcher**: the two prologue lines that describe the callout
  frame to the unwinder are before the entry point now (`KiUserCallbackDispatch`, with
  `KiUserCallbackDispatcher` as an alternate entry after them). The stack allocation among them is an
  instruction on ARM64, and the routine, entered at its first line, read the frame sixteen bytes low: the
  first callback win32k ever made (into user32, while winlogon loaded it) called a function of the table by
  a number that was text.
- **kernel32 `process.c`, `vdm.c`; basesrv `srvsxs.c`**: an image of machine ARM64 is of processor
  architecture ARM64 (CreateProcess ended the new process with "No mapping for ImageInformation.Machine"),
  a 64-bit binary, and has a default activation context named `arm64`.
- **Link maps have 64-bit addresses**: `tools/xpdefdeco.pl` (the C++ names of a DLL's exports, and its jump
  is ARM64's), `xpownfirst.pl` (the operators new and delete of the component before msvcrt's, by their
  64-bit names too) and `xpsrcorder.pl` (the order of the initializers) read eight hex digits and found
  nothing. Images linked before this may have the C run-time's operator new where the CD's has the
  component's own, and their static initializers in another order: a relink of the whole set is due.
- **`build/make-xplib.sh`**: `-Zc:tlsGuards-` (as the kernel's options have it); a library of a published
  directory named in OBJLIBFILES is the one at the top of the libraries (`svcguid.lib` of
  `make-xpguidlibs.sh`, which has GUID_FinalizerCID, before the smaller one of `enduser\stuff\svcguid`).
- **The test disk** is an installed system (`disk.reg`: no setup in progress, product type `WinNT`), has
  every image that links with nothing unresolved, and the fonts. On it the session manager starts csrss
  and winlogon, and winlogon runs; it cannot start a process yet (`sxs.dll` is not built).
- **The frame buffer is not device memory**: `drivers/efifb` mapped the firmware's frame buffer with
  MmNonCached, which on ARM64 is device memory (MAIR attribute 5), and there a store that is not aligned
  is an alignment fault: the first text the display driver drew stopped the system, 0x1E with 80000002 in
  RtlMoveMemory. It asks for VIDEO_MEMORY_SPACE_P6CACHE now (MmWriteCombined: normal memory, not cached).
  Any driver that copies to a mapping of MmMapIoSpace(MmNonCached) with RtlCopyMemory has the same fault
  waiting; registers are read and written with the HAL's aligned accessors and are not affected.
- **The version stamp of an image** (`ntver` of `build/msvc.sh`, `tools/pe2img -version -misc`) took PE32
  alone and failed, unseen, on every ARM64 image: all kept the linker's subsystem version 6.02, and the
  kernel, which reports its own image's as the version of NT, said 6.2. `pe2img` takes PE32+ for these two
  options now (the data directories are 16 bytes further on); `scratch/a64/restamp.sh` stamped the images
  linked before. A mix of stamped and unstamped images shows as error 193 from CreateProcess.
- **Modules of Wine** (`build/make-winelib.sh`): the machine of the link and of the import libraries is
  msvc.sh's, the defines are `_ARM64_`/`__aarch64__`, the C run-time libraries those of `obj/xp/lib`;
  `tools/wine/winecompat.h` has Microsoft C's variable arguments for ARM64 (slots of 8 bytes, an argument
  over 16 bytes by reference); Wine's `winnt.h` wrote its 128-bit shift and multiply with `__int128`,
  which Microsoft C has not (`third_party/wine/patches/winnt-msvc-arm64-128.patch`: `__umulh`).
  `cabinet.dll` is the first one built.
- **setupapi**: the suffixes of ARM64 for INF sections and source disks (`pszNtArm64Suffix`,
  `pszArm64SrcDiskSuffix`) were declared and used but not defined (infload.c).
- **The test disk, 2026-12-06**: `ksecdd.sys` (the LSA takes its random numbers of it), `npfs.sys` (the
  endpoints of RPC over named pipes) and `null.sys` are on it. services.exe and lsass.exe start. An
  installed system needs the databases of the LSA and SAM, which a boot with setup in progress makes:
  `A64KRN_SETUP="pixpsetup.exe User"` of `tools/a64krn/run.sh` is such a boot, and pixpsetup runs to its
  end in it; the profiles, the accounts and the logon wait for the shell's DLLs (comctl32, shlwapi,
  shell32), which msgina.dll and userenv's InitializeProfiles load.
- **The initializers of C++ objects** (`crtw32/h/sect_attribs.h`): the case the 32-bit port found on
  2026-11-29 (the run-time's `.CRT$XCA`/`XCZ` writable, the compiler's `.CRT$XCU` read-only, the linker keeps
  them apart and `__xc_a`..`__xc_z` is empty) held for ARM64, whose compiler defines neither `_M_ARM` nor
  `_ARM_`: no global object of an image linked with msvcrt.lib was constructed. shell32.dll used one in
  DllMain (CMountPoint::_rsMtPtsLocalDL, a null vtable) and services.exe entered a lock of NCObjAPI.dll that
  was never initialized. `_M_ARM64` is in the condition now; the run-time was rebuilt and the 26 components
  whose map showed the two in different sections relinked (`scratch/a64/out/round25.lst`). The check: in an
  image's map, `.CRT$XCA` and `.CRT$XCU` must be in the same section.
- **Wine's usp10** builds for ARM64 as it is. DirectUI's parser sources are made by
  `build/make-xpduiparser.sh` in the ARM64 mirror as in the 32-bit one.
- **x18 in kernel mode** (2026-12-09): NtCurrentTeb reads x18 in kernel mode as in user mode
  (`nxarm64.w`), and the context switch loaded TPIDR_EL0 and the PCR with the new thread's TEB but not x18:
  after a switch inside the kernel a thread ran on with the TEB of the thread before it, or none. win32k
  wrote through a null TEB (xxxCreateThreadInfo, 0x1E), services.exe failed to initialize now and then. It
  showed when USB interrupts made switches frequent. `KiSwapStacks` loads x18 from the new thread
  (`ke/arm64/miscs.asm`).
- **Input on the ARM64 test machine**: XP's own USB and HID drivers (usbport, usbohci, usbehci, usbhub,
  usbd, hidclass, hidparse, hidusb, kbdhid, mouhid, kbdclass, mouclass) build as they are but for two
  things: `KeGetCurrentThread` was not in wdm.h (`arm64.h`, the wdm tags), and usbport's power.c defines
  InterlockedOr itself for Win64, which the ARM64 compiler has as an intrinsic. The machine has a PCI OHCI
  controller with a keyboard and a tablet; `disk.reg` has their services and critical device database
  entries (no INFs on the test disk). Selective suspend of HID devices stops the system (GAPS.md).
  `scratch/a64/keys.sh` types into the guest. A user logs on with the keyboard.
- **What lpk.dll reads inside a Uniscribe string analysis** (2026-12-09): XP's language pack takes the
  width of a line straight from the analysis (`psa->size.cx`), and Wine's usp10 put the members it reads at
  their 32-bit offsets with byte arrays as room between them. On ARM64 the width was read from the wrong
  place and came back 0: DrawText with DT_CALCRECT and DT_WORDBREAK gave no width and broke no line, so a
  message box was as wide as its caption and clipped its text. The head of Wine's analysis is now XP's
  `STRING_ANALYSIS` member for member (`usp10p.h`), right for both pointer sizes, with the offsets of each
  checked (`third_party/wine/patches/usp10-standalone.patch`). Build: `make-winelib.sh dlls/usp10
  dlls/gdi32/uniscribe`.
- **Fonts of the ARM64 test disk**: its SOFTWARE hive comes from the hive INFs, which name Tahoma Bold
  only; text setup adds Tahoma, Microsoft Sans Serif and the MS bitmap fonts (`[FontListE]` of
  TXTSETUP.SIF). `tools/a64krn/mkhives.sh` merges that list too. Not a processor case, but it looked like one.
- **pci.sys and its message table** (2026-12-09; not a processor case, found on ARM64): XP's sources of
  pci.sys, pciide.sys and intelide.sys end with `link -edit -section:.rsrc,!d`, as spcmdcon.sys's do: the
  resources of a driver are discardable and are freed with INIT once it has initialized, and pci.sys reads a
  device's description from its message table whenever no INF names the device (`PciGetDescriptionMessage`).
  The build did this for spcmdcon alone. In the ARM64 setup boot the first device without a description was
  STOP 0x50 in `LdrpSearchResourceSection_U`. `make-xplib.sh` now keeps `.rsrc` for every component whose
  sources ask for it. The 32-bit pci.sys had the same fault waiting.
- **Side by side assemblies on ARM64** (2026-12-09): the name of the processor in a manifest is "arm64"
  (the build's SXS_PROCESSOR_ARCHITECTURE of an ARM64 image), and XP's table of names
  (`fusion/utils/helpers.cpp`) had ARM but no ARM64: one entry added. `make-xpasms.sh` evaluated the
  manifest macros without the processor and wrote "arm" into the ARM64 assemblies; it passes it now.
  pixpsetup takes the assemblies from `\arm64\asms` of the source on ARM64 (`\arm\asms` on the 32-bit
  port), and the test rig puts them there with a one-line `$winnt$.inf` of its own that names the source.
  Without the common controls 6.0 assembly syssetup.dll does not load (error 14001) and every class
  installer of setup fails with a message box. GDI+ builds as it is (its `pdrivers` directory must not
  exist twice in the tree in two cases).
- **The hash of an image in a side by side manifest** (2026-12-09): the installer checks a DLL of an
  assembly not by the SHA-1 of its bytes but of imagehlp's digest stream, and `tools/xpsxsman.pl` made that
  stream for PE32 images only: an ARM64 DLL got the hash of its bytes, and SxsInstallW failed with 14028
  (the file does not match its manifest). The stream of a PE32+ image is the same but for the longer NT
  headers (264 bytes) and the place of the data directories; the tool makes both now.
  On the way: `sdktools/hashtest` (a test fixture: the provider's SHA-1 and MD5, and the steps of
  CryptAcquireContext by hand) showed the provider and its hashes right on ARM64; Wine's rsaenh asks for the
  name of the user when a context is acquired, which fails with RPC_S_SERVER_UNAVAILABLE in the first two
  seconds after the SAM's event, so pixpsetup waits for the LSA to answer before it installs assemblies.
- **XP's own GUI setup on ARM64, first steps** (2026-12-09, late): `setup.exe -newsetup` runs on the test
  disk (`A64KRN_GUISETUP=1 A64KRN_SETUP="setup.exe -newsetup" tools/a64krn/run.sh`; the rig writes the
  `$winnt$.inf` text setup would leave: every parameter syssetup's phase 0 reads, the source, the product
  key from the builder's own file). What it needed so far: the setup INFs made in the ARM64 mirror with
  `[SourceDisksNames.arm64]`, `[SourceDisksFiles.arm64]` and the source in `\arm64`
  (`make-xptxtsetup.sh`: the ARM lines of the port under the name setupapi looks up on ARM64; the lines of
  the Pi are still in them); `ie.inx` knows `_M_ARM64`; syssetup's `SetUpProcessorNaming` had no case for
  ARM64, so the platform directory was empty and setup asked for "asms" in `C:\`.
- **Images of the same name from two directories** (2026-12-09; not a processor case): a pass over the
  directories the 32-bit tree had built by hand built `dll/chicago`, `sunlogon` and the like, which wrote
  rpcrt4.dll, winlogon.exe and five more over the right ones; lsass no longer initialized. The ARM64 mirror's
  table of owners (`obj/xp/cache/owner`) had a third of the entries; it is seeded from the 32-bit one, and
  make-xplib.sh refuses the others.
- **MSXML's page arithmetic** (2026-12-10): `VMManager::SIZET` (`inetcore/xml/core/base/vmm.hxx`) is the
  integer a page address is masked in, 64 bits for `_ALPHA_` alone and 32 otherwise: the compiler refuses the
  cast back to a pointer on ARM64 (C4312), in every source that includes the header, 174 of msxml.dll. It is
  64 bits for `_WIN64` now.
- **The type libraries an importlib names** (2026-12-10): MIDL looks for them on the include path, and the
  tree has them per machine in `public\sdk\lib\<machine>` for its own machines only. The 32-bit port falls
  back to those of i386 when its own directory is missing; on ARM64 the directory exists (the build writes
  danim.tlb and a few more there) and lacks the rest, so `HelpServiceTypeLib.idl` of pchealth did not find
  msxml.tlb ("expecting a type specification near IXMLDOMNode") and 146 sources of the Help Center had no
  header. `make-xplib.sh` adds the directory of ia64 (the 64-bit type libraries) after the machine's own.
- **The checksum of TCP/IP** (2026-12-10): `tcpxsum` is in assembly for every processor of the tree; the
  port's C routine (`tcp/nt/arm/xsum.c`) reads unaligned 32-bit words and has nothing of ARM in it, so
  `ARM64_SOURCES` names the same file. tcpip.sys had linked with the symbol unresolved.
- **Smaller 64-bit cases of 2026-12-10**: itss's `MHANDLE` (the LZX contexts handed out as handles) was
  pointer-sized for IA64 and AMD64 by name only, now for `_WIN64`; rasman's `ServiceRequest` called its
  three-argument thunk through the two-argument pointer type (a warning for a 32-bit compiler, C2197 for a
  64-bit one); the stub odbc32 defined `SQLColAttributeW/A` with the 32-bit last parameter against the
  header's `SQLLEN *`; text setup's `PlatformExtension` (".arm64") and its netcard request, and the printer
  setup DLL's platform table (`PlatformARM64`, "Windows ARM64", "arm64") had no ARM64 case and stopped at
  `#error "No Target Architecture"`; the billboard of setup showed the texts of the 64-Bit Edition, which
  speak of the Itanium processor: ARM64 takes the 32-bit texts as ARM does.
- **The single-thread C library of ARM64 was the multithread one** (2026-12-10): `base/crts/libw32/lib/st`
  wrote a libc.lib, but none of the seventeen `st` directories it is made of had been built for ARM64 (six
  of them had no `st\arm64\sources`), and make-xplib.sh took the libraries of the same names that the `mt`
  directories had made. A DLL with an entry of its own that uses a locale function (modemui, hid, sfmapi,
  wzcsapi: strftime) then pulled the lock table, with it `_amsg_exit`, and with that the start-up object of
  a program: "unresolved wWinMain" in a DLL. The 32-bit port links NT 4.0's libc.lib there and never met
  it. The `st` directories have their ARM64 sources now (the same as `mt`) and are built before the library.
- **The kernel's resources were discardable** (2026-12-10; both ports): XP's build ends the link of the
  kernel with `link -edit -section:.rsrc,!d` (`init\up\sources.cmn`); `make-xpkernel.sh` did not. The
  linker marks the `.rsrc` of a `-driver` image discardable, the kernel frees it with INIT, and the first
  bug check faults in `KeGetBugMessageText` reading the message table: a second stop (0xA) replaces the
  data of the first, and the screen stays blue and empty. Met on ARM64 when setup's network stage
  stopped (ndis.sys, loaded as an import of tcpip.sys while the test rig still had its service disabled,
  had an uninitialized packet pool list). The script keeps the section now; the 32-bit kernel has the same
  fault until it is linked again. How the stop was read without a breakpoint: `gdbserver` through QEMU's
  monitor on the stopped machine, the stack named by `scratch/a64/stkname.pl`.
- **Not a processor case: hash leaves in version 1.3 hives** (2026-12-10). The stop that blocked GUI setup on
  ARM64 (0xA in MmMapViewInSystemCache or CcGetVirtualAddress under CmpMapCmView, intermittent in time but
  always the same value) was the test rig's hives: REGINI makes them as version 1.3, hivexregedit then
  adds keys with "lh" subkey lists, which belong to version 1.5. The kernel reads both kinds, but
  CmpSplitLeaf goes by the hive's version when a list is full and copied half of an lh list as four-byte
  entries into an "li" list; the next lookup took a name hash for a cell number and asked for a view 2.4 GB
  into a 4 MB file. It showed only once the setup source had every driver, because only then did a list
  (the device classes' keys) fill up. Found with two throwaway checks in the kernel that stopped at the first
  bad value (a bin header: not it; a leaf entry out of range: it), then the leaf read from the stopped guest:
  signature "li", count 507, contents 253 pairs. `tools/hivelf.pl` rewrites the lh lists of a 1.3 hive as lf,
  in the order of the upper-case names, and the rig runs it over its hives. Any other place that edits a
  hive with hivex needs the same (the 32-bit scripts that do are listed by `grep -l hivex build tools`).

## 64-bit images told by the machine, not by the header (2026-12-10)

XP tests `FileHeader.Machine == IMAGE_FILE_MACHINE_IA64` (sometimes with AMD64) where it means "this image
has the 64-bit optional header". Found so far, and changed to the magic of the optional header:
`windows\core\ntuser\client\extract.c` (GetResourceTablePE: icons out of program files; none came out of an
ARM64 image) and `windows\core\ntuser\kernel\kbdlyout.c` (ReadLayoutFile: keyboard layout DLLs). The tree has
not been swept for the rest. Likewise `_WIN64` standing for "IA64" where a feature was left out for that
machine: the visual styles (themesrv\themeservice.cpp, themeui\dllreg.cpp and priv.h).

## Theme data: the parent link of a section and 8-byte alignment (2026-12-11)

`shell/themes/uxtheme/loader.cpp` (CopyClassGroup) sets the "jump to parent" index of each copied section with
`*(u.pi-1)`, the int before the end of the block. Entries are padded to ALIGN_FACTOR, 8 on a 64-bit build, so
the entry that holds the index (8 bytes of header, 4 of data) ends with 4 bytes of filler and the write went
there: every section kept a parent index of 0 and nothing was inherited. XP never ran this on 64 bits (visual
styles were off for IA64), and the tree of Server 2003 has the same line. Seen on ARM64 as Luna's caption and
window frame drawn as a white border fill with square corners: `[Window.Caption]` takes `BgType = ImageFile`
from `[Window]`. Not a case for the 32-bit port (factor 4, no filler).

## sizeof(&array): the compiler of 2001 against today's (2026-12-11)

Not a processor case, but found on ARM64 and true of the 32-bit port as well. `sizeof(&array)` was the size of
the array to Microsoft's C compiler of the time (the "&" on an array was ignored); it is the size of a pointer
now. kmixer (drivers\wdm\audio\filters\kmixer\device.c) builds the names of its create items that way through
DEFINE_KSCREATE_ITEM and was opened by nobody: GAPS.md, "Sound plays". Fixed there. A search of drivers\ and
base\ntos for `sizeof(&` and for DEFINE_KSCREATE_ITEM with an address found no second case; macros that take
sizeof of an argument (DEFINE_KSCREATE_ITEM, RTL_CONSTANT_STRING-like ones) are where to look in other trees.


## COM's catalog told 64-bit servers by the machine; Wow64Info above 4 GB (2026-12-18)

Two more of the kind "64-bit images told by the machine" (2026-12-10) and "64-bit DLLs above 4 GB", both
found on card 27:

- `com\ole32\com\catalog\class.cxx`, InternalGetFileType: under `_WIN64`, RPCSS checks the image of every
  LocalServer32 and drops the key when the type is unknown. The type came from `Machine & IMAGE_FILE_32BIT_MACHINE`
  (a Characteristics flag, set by chance in 0x14c and 0x1c0/0x1c4), then IA64 or AXP64. ARM64 (0xAA64) was
  neither: every native .exe COM server was "not registered" (REGDB_E_CLASSNOTREG), among them wmiprvse.exe,
  the WMI provider host (wmic: "Class not registered"). Now by the magic of the optional header. The 32-bit
  port does not compile this code, which is why wmic works there.
- `base\wow64\wow64\wow64.c`: the TLS slot WOW64_TLS_WOW64INFO, which 32-bit code reads as a 32-bit pointer
  (Wow64GetSystemNativePageSize, wow64t.h), held &Wow64SharedInfo inside wow64.dll, based at 0x1_6b000000
  on ARM64 (below 4 GB on IA64). x86 kernel32's GlobalMemoryStatus(Ex) read 0x6b0304d8 and faulted: x86 Notepad
  vanished on File > Open. Now a copy allocated below 4 GB. Other values handed to 32-bit code as 32-bit
  pointers into a 64-bit DLL would fail the same way. Searched: the 32-bit side reaches 64-bit data through
  NtCurrentTeb64() (wow64t.h, w32wow64.h, kernel32 pathmisc.c). The 64-bit TEB of a WOW64 thread is below 4 GB
  (x18 = 0x7fffb000 in the fault record), so the TEB itself is fine; of its TLS slots, 32-bit code dereferences
  only this one (WOW64_TLS_FILESYSREDIR is written by 32-bit code). NtCurrentPeb64() (w32wow64.h) also keeps 32
  bits of the 64-bit PEB address: not checked where that PEB is.
- `base\ntos\io\iomgr\misc.c` (NtQueryFullAttributesFile): the probe of the caller's buffer took 8-byte
  alignment on every machine but x86. On the 32-bit port x86 programs call it with buffers on a stack of 4-byte
  alignment (arm!32 passes the service on as it is), and got STATUS_DATATYPE_MISALIGNMENT by where their stack
  was: `GetFileAttributesEx` failed, and the x86 Windows Installer found no package (2318). Now x86's rule on
  ARM, as the other I/O probes have since ARM-SWEEP.md. ARMv7 needs 4-byte alignment only for a 64-bit load.
  ARM64 keeps 8: there x86 code comes through WOW64's thunks, which copy.
- `admin\darwin\src\engine` (Windows Installer), 32-bit ARM only: "64-bit" in the Installer's two-helper scheme
  stands for the machine's own code and "32-bit" for x86 (GetServerPath, the custom action context, the
  helper's own answer in msiexec\server.cpp, self-registration, ODBC). ARM64 is `_WIN64` and has XP's scheme
  unchanged. `ProcessPlatform`'s Alpha path, which 32-bit ARM shares, lacked the AddRef the Intel path has.
- Transfers through a handle of a disk (`\\.\PhysicalDriveN`, `\Device\HarddiskN\Partition0`, a volume
  opened as a device) need the caller's buffer aligned to the device's `AlignmentRequirement`, which
  `IoCreateDevice` starts at `HalGetDmaAlignmentRequirement() - 1`: 0 on x86, the line of the data cache less
  one on every RISC port of NT, 63 on both ARM ports (`hal\halarm\j4flshio.c`, `halarm64\halmisc.c`). A
  program written on x86 that reads a sector into memory of the heap (8-byte alignment) or of its stack gets
  STATUS_INVALID_PARAMETER from `NtReadFile` here; `VirtualAlloc` memory works. Found 2026-12-25 with ReactOS
  DiskPart, which listed no disk; its heap memory is aligned by the port's shim (`pixpdp.c`). XP's own tools
  align (ulib, fmifs). Left as it is in the kernel: the rule is what keeps a DMA transfer from sharing a cache
  line with other data, and no driver of the port was looked at for whether it could go. x86 programs under
  arm!32 or WOW64 that read disks directly would meet it too; none is known.
- `ported\multimedia\opengl\mesa\compat\xpprintf.c`, `xpcrt.c` (the port's own): the arguments after "..."
  were taken as `(char *)&Last + size`, the x86 form. On 32-bit ARM the compiler homes r0 to r3 next to the
  stack arguments of a variadic function and it held; on ARM64 it does not hold. `__va_start`, as <stdarg.h>.
  Searched the port's own sources for the same form (2026-12-25): these two files only.


## RPC: procedure headers on ARM64, Automation proxies on 32-bit ARM (2026-12-28)

- `com\rpc\ndr20` (ARM64): the extensions of an interpreted procedure's header come in two layouts, told apart by their size
  byte. The mask of floating arguments was looked for where only the older one has it, so a proxy in the newer layout put
  its arguments into the wrong registers. `arm64\arm64args.cxx`. A header that is as long as the 64-bit form is not
  proof of what stands in it: the size byte is.
- Wine's `rpcndr.h`, `oleaut32`, `dispex` (32-bit ARM): proxies made by widl call `NdrClientCall2` with the arguments
  themselves after the format, where XP's `rpcrt4` wants the address of the first; and they name a pointer-sized
  integer `FC_INT3264` or `FC_UINT3264`, codes XP's 32-bit engine does not know (on 32 bits it is `FC_LONG`, `FC_ULONG`).
  Either stops every Automation call from one thread or process to another. Seen from outside: no toolbar in Help Center, no
  theme set at a user's first logon. Any other module with proxies from widl needs the same header.
- Memory above 1 GB on the 32-bit port (Pi 4, 400), 2026-12-29: KSEG0 is one gigabyte, and the TB refill (`kernel\ke\arm\tbarm.c`)
  and the HAL's cache maintenance reached every page through it. They now go through page windows at 0xFE000000, eight a
  processor, for pages above it. Any other code of the port that adds KSEG0_BASE to a page number must check the page
  against 1 GB first. ARM64 has no such case. The 32-bit loader
  stays below 1 GB (`BlUsableLimit`).
- The loader's arena on ARM64, 2026-12-29: `boot\efi\arm64\memory.c` maps up to 256 MB at KSEG0 for itself, and
  `MiInitMachineDependent` counts every mapped page as in use: 243 MB never reached the free lists, on any ARM64 machine,
  until the mappings of what is free of it were cleared first (`mm\arm64\initarm64.c`). 32-bit ARM has a direct map no
  page table describes, so nothing was lost there.
- The EMMC2 of a BCM2711 (both ports): its DMA reaches 1 GB on the B0 stepping (Pi 4B up to revision 1.2) and all memory
  below 0xFC000000 on the C0 (later 4B, 400, CM4). Buffers beyond go through a bounce buffer (`bcmemmc.c`).

## The functions of Service Pack 3 (2026-12-29)

- Exported C++ names carry the processor (`QAE` on x86, `QAA` on ARM, `QEAA` on 64 bits), so the ordinals of SP1's x86
  files do not find them by name. `tools/xpdeford.pl` compares them without those letters.
- A new information class of the kernel needs its thunk in `base\wow64\whnt32\whnt32.tpl`, or an x86 program gets the
  64-bit structure. `SystemLogicalProcessorInformation` has 24 bytes a record on 32 bits and 32 on 64;
  `ProcessCookie` and `ProcessExecuteFlags` are plain numbers.
- `RtlGetUnloadEventTrace` gives an array programs walk with a record size of their own: 0x54 bytes on 32 bits, 0x60 on 64.
- `EncodePointer` mixes in the process cookie, which is 32 bits wide on every processor: the high half of a 64-bit
  pointer stays as it is.
- The caller of `bind` (`GetOwnerModuleFromTcpEntry`) is found by a walk up the user stack from the kernel. x86 follows
  EBP; the ARM ports follow the frame pointer in the same way (r11, x29: the caller's frame pointer and the return
  address lie together there), from the registers the system service saved, without the `.pdata` of the images
  (`RtlpWalkUserFrameChain` in `kernel\rtl\arm\getcalr.c` and `arm64\stkwalk.c`).
- `KiFastSystemCall`, `KiFastSystemCallRet` and `KiIntSystemCall` name x86 code. The ARM ports export the names, with
  the port's own way into the kernel behind them.
- `mswsock`'s setup has to register the TCP/IP providers twice on 64 bits (`WSCInstallProvider64_32`): x86 programs read a
  catalog of their own. Systems installed before run `tools/x86-sockets.cmd`.
- An exception inside code Box64 translated has an ARM64 address. `CpuResetToConsistentState` finds the x86 address and
  registers for it, and faults Box64 makes itself (divide, `INT n`, privileged) get the codes a Pentium would give.
- The firewall (`ipnat`, `ipnathlp`, `hnetcfg`, the box on the Advanced page, `[Homenet]` of the answer file): XP has it on
  32-bit systems alone, and says so with `_WIN64` in `ncperms.cpp`, `edc.cpp` and `netsetup.cpp`. ARM64 is let through there.
- x86 programs: a library made from a `.def` has no argument sizes, and an x86 import by name needs `_Name@N`.
  `scripts/build/x86deps.py` takes the sizes from the objects that ask.
- The free space text setup asks for (`WinDirSpace` of `txtsetup.sif`) is that of XP's x86 CD, 1.06 GB. An ARM64 system
  with its x86 programs needs more: `make-xptxtsetup.sh` adds 650000 KB there. 32-bit keeps XP's numbers.
- C++ exceptions on a machine with function tables: a catch block runs below the frames the exception left, which are
  unwound and still on the stack. The frame handler calls it through a frame whose unwind code is "a context record
  at the stack pointer" (`_CallOnContext` in `crts\crtw32\eh\arm\handlers.asm` and `arm64`), so that a walk from the
  catch block reaches the function of the catch at once. A new machine needs that routine, an unwinder that knows
  such a frame, and the three others of the file. `sdktools\ehtest` is the test; `tools/ehdump.py` shows the tables.
- The order of the try blocks in the compiler's map is not the same on every machine: a try block inside a catch block
  comes before the try block of that catch on x86 and 32-bit ARM, after it on ARM64. The handler asks each block
  whether it belongs to the frame (`_TryBlockOfFrame`), not the order.
- The stack check of riscv64 (`__chkstk`) is called with its return address in `t0`; `ra` is still the caller's, who may
  never save it. "A leaf returns to `ra`" is wrong there, and a stack overflow is raised there. It has unwind data
  written by hand with a code of the port's own (`T0_LEAF_ENTRY` in `kxriscv64.h`, `UWC_RETURN_T0` in `vunwind.c`).
- An unwinder is not proved by exceptions raised by calls: those are never in a prologue or epilogue.
  `tools/rv64/unwind` interrupts a run of varied functions at random instructions and walks from each.

## riscv64: cases found while the kernel's shared files were compiled (2027-01-01)

- `ported\public\sdk\inc\crt\excpt.h`: the last `#else` declares `__C_specific_handler` with Itanium's six arguments, and
  ARM64 takes it. riscv64 has the four of AMD64, which is what is called.
- `ported\public\sdk\inc\crt\stdarg.h`: its last `#else` is a guess with slots of 4 bytes, and no error. riscv64 uses
  clang's own.
- `kernel\ke\miscc.c`: ARM64 stores the two lower parts of the system time at once, because it reads them so. riscv64
  reads them as x86 does and keeps the three stores.
- `kernel\ex\handle.c`: `_assume (0)` was a call of a function that exists nowhere, unseen because the compiler dropped it.

## The unwinder: four faults found on 2027-01-01 (`tools/tests/xuwtest.c` tests them on a new port)

- **The frame of a trap is named by its trap frame, not by the stack pointer after it** (`rtl\arm64\vunwind.c`,
  `rtl\arm\vunwind.c`). After a system service the unwound stack pointer is the program's, any value. The dispatcher
  took it for the end of the stack and never called `KiSystemServiceHandler`, so a service with arguments in memory,
  called on a stack that cannot be read, was STOP 0x1E. Both loops of `exdsptch.c` also end below the stack.
- **"No progress" needs the same program counter and the same stack pointer** (`rtl\arm64\exdsptch.c`). XP's AMD64 source
  compares the program counter alone, which is also the same in two frames of a function that called itself: an
  exception or long jump from the third call ended the program. Server 2003 dropped the test. 32-bit ARM has it only
  for functions without unwind data.
- **A TEB in a general register must survive an unwind** (`rtl\arm64\capture.asm`, `RtlpCopyContext`). `RtlUnwindEx` uses two
  context records in turn; AMD64 has the TEB in GS and copies none. x18 came from the stack after every second unwind.
  csrss ended that way after a `subst` (basesrv's broadcast thread, in RPC): STOP 0xF4.
- **The flag of a collided unwind is not set in a search** (`rtl\arm64\exdsptch.c`). It is one of the bits of
  `EXCEPTION_UNWIND`: the handler of C ran termination handlers during the search, and again in the unwind.
- The second and fourth were in `rtl\riscv64` too. There the handler of C also keeps its place as a scope index, not as the
  end address of the scope (`rtl\riscv64\chandler.c`): clang gives nested scopes one range. Code of clang on a port whose
  handler is XP's has that fault still, when an exception is raised in a termination handler.

## 32-bit values shifted by 32 and more, found with clang (2027-01-02)

Microsoft's compiler makes 0 of a 32-bit value shifted by a constant of 32 or more (measured with the ARM compiler), so what
these places compute is wrong in XP itself on every processor. Corrected under `_RISCV64_` only; the ARM ports are as they
were, and nothing here has been seen to fail on them.

- `windows\core\ntgdi\gre\trimesh.cxx`: colours at the edge of a triangle in `GradientFill` (`<< 48`).
- `sdktools\pdh\pdhlog\log.c`: the upper half of a log file's size. Sizes above 4 GB.
- `net\ndis\uio\sys\ndisuio.h`: the cancel ID of a send keeps the top byte of a pointer in 32 bits.
- `admin\wmi\wbem\winmgmt\winmgmt2\wbemdelta.cpp`, `admin\wmi\wbem\providers\framework\thrdlog\provtype.cpp`,
  `multimedia\dshow\filterus\dexter\black\prop.cpp`: the same slip.
- `admin\pchealth\client\common\pfcommon\util.cpp`, `AlignTo8Bytes` and its neighbour: cases of a switch that are never met,
  and the byte order of another machine.
- `sdktools\pdh\pdhlog\log_bin.c`, `log_wmi.c`: where the catalog of a log is, and the size of a set of logs. Above 4 GB.
- `ds\published\inc\dnsapi.w`, `InlineFlipUnaligned48Bits`: the time of a signed DNS message (TSIG), whose two upper bytes
  are 0 until 2106; the third is shifted into the sign, so the time is negative from 2038 on.
- `ds\ese98\src\inc\cpage.hxx`, `GetLatchHint`: a flag of 32 bits shifted by 62, so the hint is given for leaf pages too, which
  have none. 64-bit only.
- `base\fs\utils\dfrg\ntfssubs.cpp`: the upper 16 bits of a file record number. Volumes with more than 4 billion records.
- `admin\wmi\wbem\winmgmt\adap\adapperf.cpp`, `windows\advcore\gdiplus\engine\text\imager\span.cpp`: harmless, the result has
  32 bits.
