# Porting PiXPSP1 to another processor

How to add a platform without searching the whole tree again. Started 2027-01-01 with the riscv64 port and kept up to date as it goes. Alpha, MIPS and PowerPC are to use it next.

| For | Read |
|---|---|
| What to change, in which order, and the traps | This file |
| What a port still lacks | `tools/archgap.sh NEW`, below |
| What goes wrong without a case, place by place | [ARCH-CASES.md](../ARCH-CASES.md) |
| How the build names a processor | [review/batch3-build.md](review/batch3-build.md), part B |
| The plan of each port | [riscv-plan.md](riscv-plan.md), [new-ports-plan.md](new-ports-plan.md) |

## Keeping it true

With every change made for a processor's sake:

1. A new file or kind of file goes in "The files" below.
2. A surprise goes in "Quirks" if the next port will meet it, or in `ARCH-CASES.md` if it belongs to one place in the source.
3. A file that names ARM64 and needs nothing for the new platform goes in `docs/porting-none.tsv`, with the reason.

## What is still missing

`tools/archgap.sh` compares a new platform with a finished one (ARM64 unless `-r` says otherwise), so the list is never out of date:

```bash
tools/archgap.sh riscv64
```

```bash
tools/archgap.sh riscv64 -v kernel/inc
```

`DIR` is a directory or file of ARM64's own with no counterpart. `CASE` is a shared file with a case for ARM64 alone. At the start of riscv64 there were 86 of the first and 639 of the second.

The tool finds places where ARM64 is *named*. It cannot find a place that needs a case and never had one.

**What a case for ARM64 means.** Decide which it is before copying it:

| The case says | For a new platform |
|---|---|
| "64 bits, not x86" (`_AMD64_ \|\| _ARM64_`) | Every 64-bit port. Not 32-bit MIPS or PowerPC. |
| "Exceptions by function tables" | riscv64, Alpha, MIPS and PowerPC |
| "Four levels of page tables" | Neither riscv64 (three) nor the 32-bit ports |
| "Weak memory ordering" | riscv64, Alpha and PowerPC |
| "The machine's own registers or instructions" | New code |

## The files

Order of work. Each row can be built and tested before the next.

| # | What | Where | riscv64 |
|---|---|---|---|
| 1 | Context, unwind data and dispatcher structures, intrinsics | `ported/base/published/nt<cpu>.w`, `nx<cpu>.w` | done |
| 2 | Assembler macros | `kernel/inc/kx<cpu>.h` | done |
| 3 | Unwinder, exception dispatch, context capture and restore | `kernel/rtl/<cpu>/` | tested in QEMU |
| 4 | Test of 3, before there is a kernel | `tools/rv64/unwind`, `tools/a64unwind` | done |
| 5 | Page tables and address space: a design, then a test | [riscv-paging.md](riscv-paging.md), `tools/rv64/paging` | settled: twin directories |
| 6 | The platform | `build/platforms/<cpu>.conf`; the mirror `work-<cpu>` comes by itself (`scripts/common.sh`, `build/arch.sh`) | done |
| 7 | The compiler, behind Microsoft's tool names | `build/get-clang-nt.sh`, `build/toolchains/clang/`, `build/msvc.sh` | done |
| 8 | Machine macros of the tree's makefiles | `ported/tools/<cpu>mk.inc`, `makefile.plt`, `makefile.def`; `build/srcmacro.sh`; `build/make-xplib.sh`, `build/make-owntlb.sh` | done |
| 9 | Publishing the headers of 1 | `ported/base/published/sources`, `makefile.inc`, `nt.w`, `ntdef.w`, `ntrtl.w`, `ntpsapi.w`, `ntxcapi.w`; `kernel/makefil0` | done |
| 10 | Machine number, relocations; loader block | `ntimage.w`, `arc.w` | done |
| 11 | Kernel header: processor block, trap frame, IRQL, addresses | `kernel/inc/<cpu>.h`; cases in `ntos.h`, `ke.h`, `ex.h`, `hal.h`, `io.h`, `ps.h`, `perf.h`, `ki.h`; public headers: `tools/archgap.sh NEW ported/public` | compiled; the page-table window waits for 5 |
| 12 | Structure offsets for the assembler | `kernel/ke/<cpu>/gen<cpu>.c`, `build/make-ksarm.sh` | done |
| 13 | Traps, context switch, system calls | `kernel/ke/<cpu>/` | done; its test passes |
| 13a | Test of 13, linked with the kernel's own libraries, before the kernel starts | `tools/rv64/trap` | passes |
| 14 | Memory manager | `kernel/mm/<cpu>/`; cases in 15 shared files, most in `session.c`, `sysload.c`, `procsup.c`. With three levels: `forksup.c` and `specpool.c` as well | compiled, not run |
| 15 | The small parts of the kernel | `kernel/{ex,ps,po,lpc,kd64,config}/<cpu>`; cases in the shared files there and in `init/init.c` | compiled |
| 15a | The kernel's image: exports, base address, C run-time | `kernel/init/<cpu>def.src`, `build/make-xpkernel.sh`; `ported/base/crts/crtw32/{misc,string}/nt/<cpu>`, `misc/<cpu>`; both `setjmp.h` | both kernels link; only names of the HAL are missing |
| 15b | Debugger transport and boot video driver | `boot/kdcom/<serial port>.c`, `boot/kdcom/sources`; cases in `boot/bootvid/armvid.c` | linked, not run. The port: see "access size" under riscv64 |
| 16 | HAL | `hal/hal<cpu>/`; cases in `hal/halarm64/{halpci,halpnp}.c`; `build/platforms/<cpu>.conf` | linked; `tools/rv64/hal` passes |
| 17 | EFI loader | `boot/efi/<cpu>` (page tables, machine, the jump to the kernel); one-line `sources` in `boot/{bldr,lib,tftplib,setup}/<cpu>`; cases in about 28 shared files of `boot`; `build/make-xposloader.sh`, `make-xpsetupldr.sh` | runs in QEMU: loads the kernel and the drivers and starts them |
| 17a | Text setup: drivers, `ntdll`, `usetup` | `kernel/rtl/<cpu>/trampoln.*`, `ported/base/ntdll/<cpu>` and `<cpu>def.src`, `ported/drivers/video/ms/port/<cpu>`; cases in `ported/base/ntsetup/textmode/kernel`, `ported/base/wmi/ntdll/tracelib.h` | runs to its end in QEMU: partition, NTFS format, copy, registry, restart. `tools/rv64/setup/build.sh` builds all of it, `run.sh` makes the disk and starts it, `where.py` says where the kernel stopped |
| 17b | C and C++ run-time: `libc`, `libcmt`, `msvcrt`, `msvcp60` | `ported/base/crts/crtw32/{eh,misc,startup,dllstuff,string,helper}/<cpu>` and a `sources` for each variant (`dll`, `mt`, `st`, `dlllib`); `langapi/include/ehdata.h`, `h/trnsctrl.h` | builds; `tools/rv64/cxxeh` runs the 31 checks of `ehtest` on it in QEMU: all pass |
| 17c | The processor in shared sources of user mode: conditions, processor names, thunks that are written as machine code, memory barriers | about 400 files: `tools/archcase.py`, then `tools/archgap.sh`. Thunks: `public/sdk/inc/{atl21,atl30}`, `ds/security/passport/atlmfc`, `dshow/filters/image2/ap/thunkproc.h`. Barriers: `rsa32/aes.c`, `iis/inc/readmost.hxx`. | conditions done; directories of machine code open in `callframe`, `ndr20`, `cdutil`, `spud`, `mfc42`, `syssetup` |
| 17d | MIDL: a stub names its processor | `build/make-xpmidl.sh`; a clang platform gets its own in `obj/midl` | built |
| 18 | `kernel32`, RPC, COM | `ported/base/win32/client/<cpu>`, `ported/com/rpc/ndr20/<cpu>` | |
| 19 | `win32k` and GDI | `ported/windows/core/**/<cpu>` | |
| 20 | Setup: file lists, driver INFs, the hives | `build/setup/<cpu>.txt` (machines, devices, drivers: which groups the platform has), `drivers/inf/<cpu>`, `build/manifest/not-for.tsv` and the column of `files.tsv` (`tools/manifest.py column`); `build/make-xptxtsetup.sh` is the same for all | lists made, not run |
| 21 | Tools that know machine numbers | `tools/pe2img.c`, `tools/apps64/pever.pl`, `scripts/wine/peinfo.py` | |

**What a 64-bit port can take from ARM64 as it is:** `ps/arm64/psctxarm64.c` (if the exception frame is right below the trap frame and a system service saves both), `lpc/arm64/lpcmove.c`, `po/arm64/xsum.c`. `config/arm64/initarm64.c` needs a case for the processor's name and its loader block. The files of `ex/arm64` and `kd64/arm64` need new comments and register names and little else.

**What the HAL owes the kernel (riscv64):** the cache sizes and `HartId` in the processor block, the `HartId` of each processor it starts, the interrupt sources turned on in `sie`, and its handler in `InterruptRoutine[IRQ_VECTOR]`, called with its own address and the trap frame.

**What a UEFI and ACPI machine can take from the ARM64 HAL as it is:** DMA (`armdma.c`, `armmap.c`, `jxhwsup.c`), the display (`haldisp.c`), Plug and Play (`halpnp.c`), PCI (`halpci.c`, with a row for the machine), and the list of exports. `hal/halriscv64/rv*.c` are wrappers of a few lines that compile them (`shared.h`). The processor's own are the tables, the interrupts, the clock, the processors, the firmware calls and the caches: about 2,000 lines.

Each library has a small `sources` file for the processor in every variant that is built (`up`, `mp`, `boot`, `user`): a missing one gives a library without its machine code, and no error. Assembler sources end in `.asm` for Microsoft's assembler and `.s` for clang (`ASM_SUFFIX` in `makefile.plt`).

## The tools

| Tool | For |
|---|---|
| `tools/archgap.sh NEW` | What is still missing |
| `tools/archcase.py NEW FILE...` | Adds NEW to the conditions that name ARM64 among others and prints what each leads to. Lines marked `HAND` name ARM64 alone and are left to you; `--alone` takes those too, `--twin` copies an ARM64 file for NEW. Changes files only with `--write`. |
| `scripts/build/lib.sh NEW COMPONENT` | Builds one library, 10 to 60 seconds |
| `tools/armsame.py` | Shows what the two ARM compilers see differently in every changed file. Seconds, no build. |
| `tools/objcmp.py OLD.lib NEW.lib` | Is it the same machine code? For showing that another platform did not change. |
| `tools/rv64/ccfail.sh [BINDIR [PATTERN]]` | With a directory `build-state/ccfail` in the mirror, the build leaves the command of each source that fails there. This compiles them again, with a compiler that need not be installed, and lists those still failing. About a minute for 100. |
| `tools/rv64/lvcast`, `rtl`, `unwind`, `paging`, `trap`, `cxxeh` | Tests of the compiler, the assembler routines, the unwinder, the page tables, the trap handling and C++ exceptions |

## Rules that save time

- **Publish a new `.w` in the same commit** (row 9). One that is not listed stops the header pass of every platform, not only its own.

- **Both ARM builds must come out the same** after a change to a shared file. `build/pixp.sh compare` shows it.
- **No file of a source tree in the repository.** A file made from one is kept as a patch: `scripts/build/nd.sh new FILE SOURCE`, then `perl tools/srcaudit.pl audit NTROOT FILE...` with only the new files. The whole audit takes over five minutes; a list takes seconds.
- **Test a piece alone before there is a kernel.** A UEFI program in QEMU starts in seconds.
- **Exceptions raised by a call do not prove an unwinder:** they never happen in a prologue or epilogue. Interrupt a program at random instructions and walk the stack from each.

## Quirks

### All platforms

| Quirk | What to do |
|---|---|
| NT maps its page tables through themselves. This needs one entry to be both a pointer and a page. | Check it first. Alpha and the 64-bit ARM can; riscv64 cannot and uses twin directories, which no other port needs. MIPS and PowerPC fill the translation buffer from software or a hash table and have NT 4 code to follow. |
| `__chkstk` has its own calling convention on each processor | Its caller may not have saved the return address yet, and stack overflow is raised inside it. Test a walk from there. |
| Where a fault goes on has no caller | Its unwind data must say that the whole context is on the stack |
| `NtCurrentTeb()` in kernel code | Works only where the TEB has a register of its own. On riscv64 `tp` is the processor block in the kernel, so the executive and win32k must go through the thread. |
| A processor asleep in the idle loop | The ARM ports wake it with `sev`. Elsewhere it needs an interrupt: the idle code sets its bit in `PoSleepingSummary`, and the dispatcher sends one. |
| `ex/alpha/splocks.c` defines locks that `hifreqlk` has too | A new port puts all of them in its `hifreqlk` and leaves `splocks.c` out |
| A debug service moves on by the length of its breakpoint | `kdtrap.c` adds 4, so the breakpoint of a service has 4 bytes even where a shorter one exists |
| There are two `stdarg.h`: `public/sdk/inc/crt` and the C run-time's own, `base/crts/crtw32/h` | Both need the processor's case. Without it the last `#else` guesses, everything compiles, and every `sprintf` of the kernel reads wrong arguments. |
| The HAL links against `ntoskrnl.lib`, the kernel against `hal.lib` | After a new export of the kernel: link the kernel (`up`), then the HAL. The list of unresolved names must be empty. |
| On an empty tree images are linked before the libraries they need: the log says OK and the image is nearly empty (`win32k.sys` of 76 KB) | The list is built twice for this. Judge an image by its `.unresolved` file and its size beside another platform's, not by the log. |
| `oleaut32`, the script engines, `msxml3`, `rsaenh` and others are in no component list | They are Wine's: the stage `wine` of `build/pixp.sh`. Most names unresolved in a first pass are those of `oleaut32`. |
| One build flow | A platform is its `.conf` and a column of the manifest. Cases go into the shared scripts; a script of its own is for tests only. |
| `build/platforms/<cpu>.conf` of a platform with clang is read in the container too | It may name host variables (`msvc.sh` gives `PIXP_REPO` a value). Do not edit it during a build: one undefined name there ended 2847 components. |
| Wine's sources under clang | `make-winelib.sh` tells it to be today's compiler, not XP's: with 13.10, `msxml3` and its libraries do not compile |
| An x86 default is often the last `#else` | No error, wrong behaviour. See `ARCH-CASES.md`. |
| Libraries only a script makes, or a component in no list: an image that lacks them links all the same, with names unresolved, and the build says OK | `LIBRARY_SCRIPTS` and `ALSO_COMPONENTS` in `build/platforms/<cpu>.conf`. Compare `obj/xp/lib` and `obj/xp/image` with a finished platform's, by name and by size |
| A `makefil0` in a directory of its own without a `sources` file (`com/rpc/locator/idl`): no list can name it, and what it makes for its neighbour is cleared when that is built | A `sources` of the port with `TARGETTYPE=NOTARGET`; `make-xplib.sh` marks the files as the neighbour's to keep (`.foreign`) |
| A generated file is half there: one component copied it while MIDL was still writing it in another (`activscp_i.c`, without its 64-bit half: `uuid.lib` lacked `IID_IActiveScript`, and five of Wine's modules did not link) | Delete the copy and build the component again |
| `.unresolved` of ARM and ARM64 cuts C++ names short (`"public:`), so a count of names does not compare two platforms | Compare the libraries instead |

- **Setup lists: no board in the shared files.** The patches of `setupinfs` hold what every platform has. Machines, devices and drivers are in `build/setup`: a group for each kind of hardware (`raspi`, `uefi`, `vmware`) and side (`bits64`, `x86`, `wow64`), and a file for each platform that includes groups and adds its own computer, loader name and adapters. `tools/setuphw.pl` puts them in, and stops the build when a list names a driver nobody built. A new platform starts with `include common`, `bits64` if it is 64-bit, and the groups of its machines.
- **`SysWOW64` on every 64-bit platform.** The session manager opens that directory under `_WIN64` and ends without it, x86 programs or not.

### clang in place of Microsoft's compiler

| Quirk | What to do |
|---|---|
| With `-ffreestanding`, only functions with a handler get unwind data | `-fasynchronous-unwind-tables` |
| `&Member` inside its class, `(PFN)Function` as a template argument, `T x = e` where no copy can be made, two enumerations of one typedef name in C | Taken by our clang: `llvm-msvc-old-cxx.patch`, `llvm-msvc-lvalue-cast.patch`; tests in `tools/rv64/lvcast` |
| Nested `__try` scopes have the same start and end in the scope table; Microsoft's compiler ends the inner one first | `__C_specific_handler` keeps its place in `DISPATCHER_CONTEXT.ScopeIndex`, and both dispatchers and `RtlpUnwindHandler` hand it on. XP's AMD64 handler moves the control PC to the end of the scope: every outer handler of the frame is then skipped when an unwind runs into another |
| The gcc-style driver does not know `-volatile:ms` | `-fms-volatile` |
| Structure offsets cannot be read from an armasm listing | Compile `asm volatile("->NAME %c0" : : "i"(value))` with `-S -fno-integrated-as` and take the marked lines |
| A cast that is assigned to, or whose address is taken, is an error: `(ULONGLONG)x.QuadPart = 0` | The sources are full of it, so our compiler has a patch: `build/toolchains/clang/llvm-msvc-lvalue-cast.patch` |
| A cast to a smaller integer is assigned to (`(ULONG)Offset += 8` changes the low half of a 64-bit variable) | The same patch |
| C++ without a type (`const Size = 240;`), functions known only from a `friend` line, `typedef struct {...};` inside a struct, `main` with four parameters, too many arguments to a macro | `llvm-msvc-old-cxx.patch`. `tools/rv64/lvcast` tests all of them. |
| A `PCHAR` is subtracted from a `PUCHAR` | `llvm-msvc-lvalue-cast.patch`, for integers of one size |
| Arrays in C++ call `operator new[]`, where Microsoft's compiler takes the plain `new` if no array form is declared | The array forms in `ported/base/fs/utils/ulib/src/newdel.cxx` |
| A 32-bit value shifted by 32 or more gives nothing definite | An error in `wrap.sh`. Widen the value before the shift. |
| `clang-cl -EP` of a file with an unknown suffix writes nothing and reports no error | `wrap.sh` passes it with `-Tc` |
| A variable without a value is given to a function that does not look at it (the AVL tables of RTL on an empty tree). Clang takes the path for impossible and removes the test that leads to it | `-Xclang -no-enable-noundef-analysis` in `wrap.sh` |
| `-merge:INITDATA=INIT`: Microsoft's linker makes the section writable, lld leaves it code, and the first write is stop BE | `wrap.sh` keeps INITDATA a section of its own, writable and discardable |
| `abs` used without a declaration | Declared in `after.h` |
| The C++ exception tables are of version 4, which the run-time of the tree cannot read | `-fno-ms-cxx-eh4` in `wrap.sh`. For riscv64 it works only with `llvm-riscv-cxx-eh3.patch`. |
| `throw` or `try` in a source compiled without `-GX` is an error, to Microsoft's compiler a warning | `wrap.sh` compiles such a source again with `-EHsc` |
| A definition says `signed char *` (the run-time's `_TSCHAR`) where the prototype says `char *`; a default template argument is said twice | `llvm-msvc-old-cxx.patch` |
| `atexit` used without a declaration in C++ | Declared in `after.h` |
| In a class template, a name of the base class that is also a function outside (`unitbuf`, `hex`, `in`) means the one outside | `ios_base::` before it: `stdhpp64`, `public/sdk/inc/crt` |
| `template<> locale::id X<char>::id;` only declares | Left out for clang: the definition in the class template serves, and must stand before the explicit instantiation |
| `lld` drops an import whose `__imp_` pointer the image defines itself | Do not define it (`stdcpp64/crtstate.cpp`) |
| Microsoft's `lib` takes `*.obj` that matches nothing | `wrap.sh` drops it |
| XP's C++ uses what only the old compiler took: a `for` variable after its loop, template arguments on a constructor's name, `(p) ? p : ""` as a `char *`, a copy through a private constructor, one variable linked as C and as C++, `void main` | In the compiler, `llvm-msvc-old-cxx.patch`; tested by `tools/rv64/lvcast` |
| `sizeof TYPE`, `unsigned char(x)`, `delete[n] p`, `const` without a value, `int g[];` as a declaration, `NULL` or an integer for a pointer template argument, an access declaration, `throw()` in a `typedef`, a literal as a `void *`, `c ? a : b` of two classes that convert to each other (Microsoft's takes the type of `a`) | In the compiler, same patch and test |
| The name of a member function alone stands for a pointer to it, and a pointer to an object cast to a class derived from its own is a constant (the tables of MSHTML) | Same patch and test |
| An object with a copy constructor or destructor handed to `...` (`printf("%s", String)`): clang passed the address of a copy | Its bytes, as Microsoft's compiler does: `llvm-msvc-lvalue-cast.patch`; `tools/rv64/lvcast/vararg.cpp` runs it |
| `__try` in a function that also has objects with destructors is an error | Allowed without `-EH`; the objects are not destroyed when an exception passes, as with Microsoft's |
| Wide strings in a source are code page 1252; a `\` followed by a space does not continue a line; `<old.h >` has a space too many | Same patch and test |
| `and`, `or`, `not` as names (`query.h`) | `-fno-operator-names` in `wrap.sh` |
| Names and statements only the old compiler took: a base's private `typedef` in `friend`, `list<T>::iterator i;` and `T::Type(x)` without `typename`, `const count` as a parameter, `(D::Method)` for a pointer, `= 0L` for a pure function, a specialization without `template<>` or after the use, a static member of a base defined through the class | In the compiler, `llvm-msvc-old-cxx.patch`; `namespace round2` of `tools/rv64/lvcast/test.cpp` has each form |
| C with two declarations that do not agree: `f();` and then `f(BOOLEAN b) {}`, two integers of one size, a pointer for an integer | In the compiler, `tools/rv64/lvcast/old.c`. A different number of parameters stays an error: it is a real fault (`iphlpapi/dll/str2add[aw].c`). |
| `f(1UL, 1)` with an `int` and a `DWORD` form: Microsoft's compiler prefers the change that keeps the sign and size alone | In the compiler (`SemaOverload.cpp`); standard C++ calls it ambiguous |
| `auto_ptr<T> p = new T` uses a copy constructor that does not compile | Microsoft's compiler never looks at it, and neither does ours |
| Which form does Microsoft's compiler take? | Ask XP's own, 13.00.9176, which runs under Wine on the host. Measured answers replaced several guesses. |
| `int m[0];` at the end of a structure, with values: clang drops them in C with only a warning | An error in `wrap.sh`. Write `m[]` (`ratpak.h`). |
| A string among the values of a `WORD` table goes into the table with Microsoft's compiler | A structure instead (`shell/shdocvw/htmlstr.h`) |
| A structure with functions that name the structure, where the name comes only after the `}` | Name it at the beginning (`net/unimodem/src/tsp/cdev.h`) |
| `"..\..\resolver\idl\resrpc.h"` is not found: clang leaves out include directories that do not exist, and Windows takes `missing\..` out of a name | `make-xplib.sh` makes the processor's directory of a component; `winpath.c` does the rest |
| `WPP_EVAL(WPP_) ## ...` of the trace headers pastes `)` | `make-xpwpp.sh` rewrites that line of each `.tmh` |
| A constant shift by 32 or more of a 32-bit value: Microsoft's compiler makes it 0, silently | The places found are in `ARCH-CASES.md`, "32-bit values shifted by 32 and more" |
| `llvm-rc` cannot read the resources of about 75 components | Microsoft's `rc`, in the container, makes them for any processor (`wrap.sh`) |
| Parallel builds below one directory ran its `makefil0` at the same time and made empty headers (Direct3D's `tmp.wx`) | `make-xplib.sh` locks that step per directory |
| A new tree lacks headers (`mdcodes.h`, `drs.h`) that no component of the list makes: their directories were built by hand in the ARM trees | The `components` stage builds `build/xp-first.lst` before the list, twice in a new tree (`build/build-xp.sh`, `build_first`; since 2027-01-02) |
| A component starts with its `obj` directory emptied: in an alphabetical list the maker of a header and those who include it run at the same moment, and fail in every round. Each header published also changes the cache key of every component, so the second round of a new tree built everything again | The same: makers of headers go into `build/xp-first.lst`. Sign of it: "file not found" for a header that is there when one looks |
| Some directories of `build/xp-first.lst` are programs nobody ships (`scardsvr`, `cluadmex`, `mqsnap`), there for a header alone. Counted as failures they hide the real ones | `build/xp-first-headers.lst`: these are built as far as their headers (`HEADERS_ONLY` of `build/make-xplib.sh`) |
| FFmpeg needs the headers of a C99 run-time. Microsoft's know no processor but its own; the library was made for 32-bit ARM whatever the platform | `build/make-ffmpeglib.sh` compiles against Wine's headers where the compiler is clang; what differs is in `third_party/ffmpeg/clang` |
| Components in no list, built by hand in the ARM trees: `base/dloadhandler` (delayed loading; `winlogon` and about 70 more want it), `com/rpc/locator/client`, `wrtrshim` (`vssapi.dll`), the smart card providers, `usbui`, `hccoin` and others | `FIRST_COMPONENTS` and `ALSO_COMPONENTS` of `build/platforms/<cpu>.conf` |
| `((OnCommand))(...)`, a member function called through two pairs of brackets (`HANDLE_MSG`): `shell32`, `netshell`, `netplwiz` | The compiler (`llvm-msvc-lvalue-cast.patch`), tested in `tools/rv64/lvcast` |
| `LIBRARY VERSION` in a definition file, `@1, NONAME` with a comma, two `DLGINCLUDE` resources in one image | The linker and the library manager (`llvm-msvc-link.patch`) |
| An inline function declared in a header and defined in one source alone: clang writes no body the other files can link (`AlignIt` of the spooler) | Not inline in the port's copy |
| Three sources of the COM+ catalog are made from the CD and have no patch | `pixp_sync` copies them into a new mirror |
| `win32k.sys`, `DRIVERBASE` | The address of session space for images on the processor: `ported/windows/core/kmode/<cpu>/sources` |
| RPC's arguments | RISC-V shares `com/rpc/ndr20/arm64/arm64args.cxx`: a float beyond fa7 takes the next integer register, then the stack, and a single has ones above it |
| Sources use `\` and any case in file names | `winpath.so`, loaded into the compiler |
| `warning.h` makes C4312 an error, which here also hits 8- and 16-bit values | `after.h`, included after it |
| A definition that differs from its declaration is an error | Correct the source |
| A function used without a declaration is an error | Keep it so: in a 64-bit build it cuts pointers to 32 bits |
| `LOCAL` in a macro of the assembler is not known | `.Lname\@` |
| A source with an unknown suffix was left out of the library without a word | `make-xplib.sh` now says so |
| `lld` leaves no spare record in the debug directory, and `pe2img -misc` needs one | `-cetcompat`, added to each link with `-debug` in `wrap.sh` |
| `lld` words an undefined symbol in its own way | `make-xplib.sh` and `make-xpkernel.sh` know both |
| The body of `make-xplib.sh` is in single quotes | No apostrophe in its comments |
| `lld` rebuilds and sorts the function table itself | Nothing; `.pdata` can be written by hand |
| A function compiled for size (also one marked `cold`) with a large frame: "Prologue in f has 28 bytes, but unwind codes describe 24". The pass that makes instructions short changes the saves of the prologue behind their unwind codes | `llvm-riscv-make-compressible.patch` leaves prologues and epilogues alone |
| `CILong` to `SetValue(DWORD)` or `SetValue(BOOL)`: Microsoft's compiler takes the first, clang calls it ambiguous. A private typedef used in a derived class; a function called with fewer arguments than its second declaration has; an arithmetic class where a struct is assigned | The source, one line each: `mdkeys.h`, `header.h` of WebDAV, `scrptmgr.cpp`, `proplist.cpp` |
| An inline function that is called and expanded everywhere leaves no copy in the object; Microsoft's compilers of before 2015 left one. Other files and export lists count on it: 1146 exports of `mfc42.dll`, and every inline function defined in a `.cpp` and used from another | `llvm-msvc-old-cxx.patch`: with `-fms-compatibility-version` below 19 a used inline function is kept (weak). One that nothing uses is still dropped, as Microsoft's compiler drops it |
| A DLL linked against a static run-time wants `wWinMain`: `lld` looks for the entry point last, and took `wwincrt0.obj` for the first name that all startup objects share (`_amsg_exit`) | `wrap.sh` asks for the entry point by name (`-include:`) |
| "duplicate resource: type ID 0/name ID 0": several `.res` files put together with `copy /b` (`msi.dll`), each with a null entry | `llvm-msvc-link.patch` |
| `netui0.dll` to `netui2.dll` with an empty export list, no error: `uixport` reads `link -dump -symbols` and takes names with `()` after `notype` alone, which are the functions | `wrap.sh` writes it |
| `new T[n]` where the source declares no `operator new[]` calls the plain `new` with Microsoft's compilers of before 2015 (and `delete[]` the plain `delete`); clang calls the array form, which 15 images do not link | `llvm-msvc-old-cxx.patch` does the same. No sized `delete` either: `-Zc:sizedDealloc-` in `wrap.sh` |
| A `.def` names a C++ variable without its decoration (`w32time.def`), or has `@119NONAME` in one word (`tlsapi.def`) | `llvm-msvc-link.patch`; `make-xplib.sh` puts the space in |
| `typename X` where X has no `::`; an explicit instantiation of a template of `std` inside another namespace; a member type found in the enclosing class through the class itself | The source: `ds/security/csps/cryptoflex` |
| `llvm-lib` takes no object without a processor ("unknown machine: 0") | `make-xpoldnames.sh` writes the one of the platform |

**INF sources go through Microsoft's preprocessor, on every platform.** Clang's `-EP` joins lines that end in `\` and shrinks blanks, so the platform filter left its `@@:` marks inside registry values. `make-xptxtsetup.sh` uses the image's ARM compiler with the macros of the platform, and stops if a mark is left.

### riscv64

| Quirk | What to do |
|---|---|
| `la` in an assembler source crashes this clang | `lla` |
| `__chkstk` is called with its return address in `t0`; `ra` is still the caller's | `T0_LEAF_ENTRY` in `kxriscv64.h`, and an unwind code of the port's own |
| Instructions are 2 or 4 bytes, and unwind data counts them | Prologue macros force the size (`WIDE`) |
| The control address of a call is the return address less 2 | Not 4, as on ARM64 |
| Clang makes every C variable declared without a value a definition of its own; XP's headers declare the same one in many files | `-fcommon` in `build/toolchains/clang/wrap.sh` |
| Clang does not inline a function into a `__try`; it makes a copy, which collides with an exported function of the same name | `static` on the inline one (`KeGetCurrentIrql` in `riscv64.h`) |
| The jump buffer is known in three places | `setjmp.h`, `misc/riscv64/jmpbuf.h` and `RTL_JUMP_BUFFER` in `rtl/riscv64/restore.c` must agree |
| The dispatcher context has no record of the saved registers, as ARM and ARM64 have | The C++ run-time takes them from the context record (`DC_REGISTERS` in `ehdata.h`). In the search phase that is already the caller's, so a catch block runs with the context of the unwind's end (`CatchIt` in `eh/frame.cpp`). |
| A catch or unwind block needs the frame pointers of its function | `_CallSettingFrame` (`eh/riscv64/handlers.s`) loads `s0` from the context and passes the establisher frame in `a1`, from which a realigned function computes `s1` again |
| Arguments: `fa0` to `fa7`, and when these are used up floats go on in the integer registers that are left, then to the stack. A `float` in a 64-bit register has its upper half set to ones. | For every routine that builds a call (`ndr20`, `callframe`, MFC's `olecall_.s`) |
| The result pointer of a member function | `this` is in `a0`, the result pointer in `a1` |
| A routine relies on its caller to widen an integer to the whole register: by its type to 32 bits, and from there with the sign, those without a sign too (`a < b` compares 64 bits). ARM64 ignores the upper half | Whatever builds a call from data must do it: RPC (`NdrpRiscvExtendArgs`, `Ndr64pRiscvExtendArgs`, before each `Invoke`), `DispCallFunc` of `oleaut32`; MFC's slots already are. A negative `LONG` was a large positive one to every RPC server. |
| A structure of 16 bytes may be parted between `a7` and the stack | `DispCallFunc`; `tools/rv64/dispcall` tests it |
| A thunk of `auipc t0, 0` and two loads | Its data must be aligned to 8: `pack(push,8)`, not ARM64's 4 |
| `__fastfail` is not supported by the compiler | An `ebreak` with a marker instruction after it |
| The accessed and dirty bits are set by software | In the fault handler, as MM does on ARM64 |
| Flushing one address does not cover changed directories; no flush reaches other processors | [riscv-paging.md](riscv-paging.md), "Translation buffer" |
| No processor number in a register that user mode may not change | Kernel mode keeps the processor block in `tp`, user mode the TEB; `sscratch` holds the other |
| One entry for every trap, and nothing says whether the stack is good | `KiTrapEntry` compares it with the limit in the processor block and stops on the panic stack. The limit must be kept right on every stack switch. |
| `sepc` is the address of the `ecall`, not of what follows | The entry adds 4 |
| A field of the processor block read in two instructions may be another processor's by the second | Disable interrupts around it, beyond the first 2048 bytes |
| `fence.i` is local | `KeSweepIcache` runs on all processors |
| No register tells the vendor or the caches | The firmware does (SBI, base extension) for the one, the device tree or ACPI for the other |
| `tp` in a trap frame may be another processor's, if the thread moved | The exit stores the right one in the frame first |
| A load reservation survives a trap | The exit ends it with a store conditional |
| A load reaches 2048 bytes, and the processor block is larger | `FIELD_ADDRESS` in `trap.s`; what a trap needs first is at the start of the block |
| A pointer to a table and a page have different entries, so MM's self-map cannot be what the processor walks | Twin directories, `kernel/mm/riscv64/twin.c` and [riscv-paging.md](riscv-paging.md). Every store to a directory entry must use one of MM's macros. |
| The entry of a table must not have the user bit | `MI_SET_OWNER_IN_PTE` does nothing; `mminit.c` leaves the bit out of directories |
| A frame in an entry starts at bit 10, in `DirectoryTableBase` at bit 12 | `MI_GET_DIRECTORY_FRAME_FROM_PROCESS` has its own version |
| Three levels, as IA64, but session space has no top level table of its own | IA64's `_MI_PAGING_LEVELS == 3` code in `procsup.c` serves; `session.c` has its own cases |
| A breakpoint may have to fit in 2 bytes | The debugger writes `c.ebreak` |
| Machine number 0x5064; XP has no processor architecture number for it | 16, the port's own (`ntexapi_h.w`) |
| The memory type of a page (Svpbmt) is in bits that are reserved without the extension: a set bit faults | `KeProcessorExtensions`, which the HAL sets from the firmware's RHCT table before anything is mapped; `MI_MEMORY_TYPE` in `miriscv64.h`. QEMU's default processor has no Svpbmt. |
| The PLIC ignores the completion of a source that is not enabled, and the source is then silent for good | Complete before disabling; enable, complete and disable when a service disabled its own source (`halint.c`) |
| QEMU's PLIC looks for pending interrupts when a priority is written, not when a source is enabled | Enable first, then the priority |
| A device's interrupt that IRQL puts off | Stays claimed; the processor interrupts itself when IRQL drops |
| The register spacing of a 16550 in the SPCR table is in the access size, byte 3 of the address. QEMU gives a bit width of 32 for byte registers. | `kdcom` and `halacpi.c` test for an access size of 3 |
| A processor is started without translation, and the kernel has no mapping at physical addresses | The instruction after the write of `satp` faults, and `stvec` holds the address to go on at (`halasm.s`) |
| The firmware's run-time services run at physical addresses | An address space of their own for the time of a call (`halfw.c`) |
| EDK2 for QEMU's `virt` has no clock behind its run-time clock service | The date starts at a fixed one in 2024 |
| The firmware's console turns interrupts on | A test that must not have them writes to the serial port itself |
| QEMU accepts more than the board: four-level tables, missing flushes | `-cpu rv64,sv48=off,sv57=off,svadu=off`; flushes can only be proved on hardware |

### Alpha, MIPS, PowerPC

Nothing of these has been built yet. What was learned by testing compilers is in [new-ports-plan.md](new-ports-plan.md).

## Log

What each step of a port changed, newest first.

| Date | Platform | Changed |
|---|---|---|
| 2027-01-02 | riscv64 | Row 20: `build/setup`, `tools/setuphw.pl`, `drivers/inf/riscv64`, the manifest's column and its rules. The Pi's lines left the patches of `setupinfs`; `tools/xptxt64.pl` and the `hive*.add` lists became groups. The lists of both ARM ports were compared before and after, section by section: the same, but for two safe-mode lines of `efifb.sys` on 32-bit ARM and `arm32.dll` on ARM64, files those ports do not have. RISC-V's lists are made; nothing was installed from them. |
| 2027-01-02 | riscv64 | One new compiler (inline functions kept, plain `new` for arrays, prologues, `.res` files, export lists), the entry point asked for by name, the libraries ARM64 got by hand (`LIBRARY_SCRIPTS`, twelve makers in `ALSO_COMPONENTS`), the smart card provider `cryptoflex`, an IDL step for the RPC locator. The 398 parts this touches are built again, not the whole tree. Nothing of it has run. |
| 2027-01-02 | riscv64 | What the second pass left: eight corrected sources (IIS, jet500, router manager, cluster), the two test programs `ddtest` and `glinfo` with the registers of RISC-V, FFmpeg for RISC-V (85 sources), a list of directories built for their headers alone, four more makers of headers. Test-compiled one by one; the components are not built again yet, and nothing of it has run. |
| 2027-01-02 | riscv64 | The `components` stage over 2820 components: 2752 built. Most of the 68 others were one fault of order (see the quirks: makers of headers), the rest three habits of Microsoft's compiler and linker, and components in no list. `build/build-xp.sh` builds `build/xp-first.lst` first, on every platform. `winlogon.exe` has an image for the first time, every part of `ole32` and `shell32` compiles; none of it has run. |
| 2027-01-02 | riscv64 | Wine's modules: `build/make-winelib.sh` knows the platform (the files widl made for ARM64 serve), `include/winnt.h` and `DispCallFunc` have its cases (`third_party/wine/patches/riscv64.patch`), `tools/wine/asm/oleaut32/riscv64/thunks.s`. `oleaut32`, `rsaenh`, `jscript`, `vbscript`, `cabinet`, `mciqtz32`, `xmllite`, `qdvd`, `qcap` and two more have images; none has run. The others wait for `uuid.lib` and `version.dll`. RPC widens the integers it gives a server (see the quirks). The kernels stage of `riscv64.conf` is the one of ARM64. |
| 2027-01-02 | riscv64 | The shared causes of the 647 that failed: of 1469 sources that did not compile, 1297 did when compiled again on their own, and most of the rest waited only for a header the build makes. Three rounds of the compiler (`build/toolchains/clang/*.patch`), about 35 sources, and six producers of headers that no list had: `inetcore/xml/idl` (173 files waited for it), `inetcore/xml/xml/resource`, `printscan/print/spooler/spoolss/idl`, `admin/pchealth/helpctr/rc/bdychannel/im_inc`, `enduser/hlink`, `inetsrv/iis/svcs/infocomm/log/idl`. To find such producers at once: compare the generated headers of two trees instead of waiting for each error. |
| 2027-01-02 | riscv64 | First pass over all 2696 components: 2049 built, 647 not. The shared causes, in order of size: habits of Microsoft's compiler (see the quirks), about 190 headers no earlier component makes (`build/xp-first.lst` grew from 137 to 180 directories), the resource compiler, trace headers (`WPP` in `build/platforms/<cpu>.conf`). Corrected sources are in `ported/` under `_RISCV64_`. |
| 2027-01-01 | riscv64 | The unwinder's faults of ARM64 that were here too, and one of this compiler: a collided unwind lost the outer handlers of its frame (see the quirks of clang). `kernel/rtl/riscv64/{exdsptch.c,chandler.c,xcptmisc.s}`, `kernel/ke/riscv64/genriscv64.c`; `tools/rv64/unwind` has cases for all three, each seen to fail before. `main` merged. |
| 2027-01-01 | arm, arm64 | **A system service on an unreadable stack was STOP 0x1E on both ports**, reproduced by an ordinary user, fixed on `main`: the frame of a trap is named by its trap frame, as on riscv64 (`kernel/rtl/arm64`, `kernel/rtl/arm`). Test: `tools/tests/xuwtest.c`, which a new port should run. |
| 2027-01-01 | arm64 | **A program from a `subst` drive stopped the machine (0xF4).** `subst` makes `basesrv` start a thread in `csrss` that tells the windows of the new drive. RPC in it handles an exception, and the unwind gave it a wrong `x18` (the TEB): `RtlUnwindEx` uses two context records in turn and did not copy the register, which AMD64 does not have. Still on `main` until this fix, and it died by chance, by what lay on the stack. A port with its TEB in a register must not restore it from a context. |
| 2027-01-01 | arm64 | **A long jump or an exception out of a function that had called itself twice ended the program.** The loops of `exdsptch.c` took the same program counter in two frames for a broken function table, as XP's AMD64 code does. The stack pointer must be the same too. riscv64 had the same test. |
| 2027-01-01 | arm64 | **A `__finally` ran twice** when an exception was raised during an unwind: `RtlDispatchException` set the flag of a collided unwind in the exception record, which the handler of C reads as "unwinding". riscv64 had the same code. |
| 2027-01-01 | riscv64 | Row 17c: the processor's directories of user mode and `win32k` (COM call frames, RPC, MFC, system call stubs, GDI, OpenGL, Direct3D, debug help, IIS). RPC, GDI math, OpenGL's generic part and the stubs compile; COM call frames, MFC and `win32k` are not built whole yet, and nothing of it has run. `build/xp-first.lst`. |
| 2027-01-01 | riscv64 | Rows 17b to 17d: the C and C++ run-time with its exceptions, tested by `tools/rv64/cxxeh`; RISC-V in the conditions of about 400 shared files; MIDL for riscv64; thunks and barriers. Order of work changed: every component is compiled and the shared causes fixed first, then `kernel32`, `smss` and `csrss`, then `win32k` and what needs it. Setup waits until there is a system to install. |
| 2027-01-01 | riscv64 | Text setup runs to its end, and the installed system starts from NTFS as far as `smss.exe`, which is not built. Floating point of the run-time: `ported/base/crts/fpw32/tran/riscv64/fpctrl.c`, tested by `tools/rv64/fpctrl`, and cases in `cv.h`, `trans.h`, `ieee.c`. `kernel32` compiles and does not link yet: `ported/base/win32/client/riscv64`, `kernel32.src`, `lcompat.c`, `sxs.c`, the fiber and TEB offsets in `gen<cpu>.c`, `processorarchitecture.h`. The name of the processor is also in `tools/xpsetupgaps.pl` (the section of files to copy) and, as the name of the EFI boot file, in `txtsetup.sif`. Open: the cabinet writer of `setupdd`, `GUID_NULL` and three interface identifiers in `ntdll` (`uuid.lib`). |
| 2027-01-01 | riscv64 | Text setup starts. What the first starts found, each worth a look on the next processor: **(1)** the system PTE lists count from `MI_PTE_BASE_FOR_LOWEST_KERNEL_ADDRESS`, which must be below all of system space, not KSEG0 (`mi<cpu>.h`); **(2)** `NtCurrentTeb` is used in the kernel too (`ps/create.c`, win32k): where the register of the TEB holds the PCR in kernel mode it must read `KPCR.Teb` (`nx<cpu>.w`), or the locale of the first thread lands in the interrupt table; **(3)** the list of 64-bit machines in `MiVerifyImageHeader` (`mm/creasect.c`); **(4)** the address of QEMU's configuration device in `drivers/efifb/efifb.c`; **(5)** shifts by 32 and more in `mm/allocpag.c`, `ex/sysinfo.c` and `po/hiber.c` (there by `PAGE_SIZE` in place of `PAGE_SHIFT`, a slip of XP, corrected for RISC-V only). `tools/xpdefdeco.pl` writes its jumps for LLVM's assembler too. |
| 2027-01-01 | riscv64 | Rows 17 and 17a: `boot/efi/riscv64` and cases in the shared loader files; the boot drivers, `ntdll` and `usetup`. Three more habits of Microsoft's compiler in ours. `exp.c`: sector numbers above 32 bits were cut, on ARM64 too. Open: `ntdll` lacks the floating point functions, `setupdd` the cabinet writer, `autochk` and `autofmt` `new[]`. |
| 2027-01-01 | riscv64 | Row 16: `hal/halriscv64`, two cases in `hal/halarm64`, `tools/rv64/hal`. Both kernels, the HAL, `kdcom` and `bootvid` link with nothing missing. The HAL's test found the missing case in the run-time's `stdarg.h`. `KeProcessorExtensions` in the kernel, for the memory types. `kdcom` tests the access size now. |
| 2027-01-01 | riscv64 | Row 15a: `init/riscv64def.src`, `rtl/riscv64/interlck.s`, `crtw32/misc/riscv64`, `make-xpkernel.sh`, `kernel.sh riscv64`. Row 15b: `boot/kdcom/rvkdcom.c` (16550), `boot/bootvid`. Both kernels link but for the HAL. `tools/rv64/rtl` tests the interlocked functions. The long jump has not run. |
| 2027-01-01 | riscv64 | Row 14: `kernel/mm/riscv64`, cases in 15 shared files of `kernel/mm`. Compiles, not run. The trap test ran for the first time and found two bugs: `FIELD_ADDRESS` with the same register twice overwrote the base, and the unwinder named the frame of a trap from user mode by the user's stack pointer, so that the handler of the system service dispatcher was never called (`rtl/riscv64/vunwind.c`). ARM64's unwinder does the latter too, by reading; not tested there. |
| 2027-01-01 | riscv64 | Rows 13 and 15: the rest of `kernel/ke/riscv64` (context switch, IRQL, callouts, TB flushes, interprocessor interrupts, start), `kernel/{ex,kd64,ps,lpc,po,config}/riscv64`; cases in `ke/procinfo.c` and `config/arm64/initarm64.c`; `tools/rv64/trap`. All of the kernel but `mm` compiles. Not run yet. |
| 2027-01-01 | riscv64 | `kernel/ke/riscv64/trap.s`: traps, system services, interrupts. Service number in `t0`. Not run yet. |
| 2027-01-01 | riscv64 | Rows 6 to 12 and the shared kernel files: the compiler and its wrappers, platform, makefile macros, headers, `kernel/inc/riscv64.h`, structure offsets, memory and list routines. All of the kernel but `ke` and `mm` compiles. |
| 2027-01-01 | riscv64 | `docs/riscv-paging.md`, `tools/rv64/paging`: page-table design and its test |
| 2027-01-01 | riscv64 | `kernel/rtl/riscv64`, `kernel/inc/kxriscv64.h`, `ntriscv64.w`, `nxriscv64.w`, `tools/rv64/unwind`: exception handling and its test |
