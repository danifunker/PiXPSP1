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
| 5 | Page tables and address space: a design, then a test | [riscv-paging.md](riscv-paging.md), `tools/rv64/paging` | waits for the user |
| 6 | The platform | `build/platforms/<cpu>.conf` | |
| 7 | The compiler, behind Microsoft's tool names | `build/msvc.sh` and the wrappers it sources | |
| 8 | Machine macros of the tree's makefiles | `ported/tools/<cpu>mk.inc`, `makefile.plt`, `makefile.def`; `build/srcmacro.sh`; `build/make-xplib.sh` | |
| 9 | Publishing the headers of 1 | `ported/base/published/sources`, `makefile.inc`, `nt.w`, `ntdef.w`, `ntrtl.w`, `ntpsapi.w`, `ntxcapi.w`; `kernel/makefil0` | |
| 10 | Machine number, relocations; loader block | `ntimage.w`, `arc.w` | |
| 11 | Kernel header: processor block, trap frame, IRQL, addresses | `kernel/inc/<cpu>.h`; cases in `ntos.h`, `ke.h`, `ex.h`, `hal.h`, `io.h`, `ps.h`, `perf.h` | |
| 12 | Structure offsets for the assembler | `kernel/ke/<cpu>/gen<cpu>.c`, `build/make-ksarm.sh` | |
| 13 | Traps, context switch, system calls | `kernel/ke/<cpu>/` | |
| 14 | Memory manager | `kernel/mm/<cpu>/`; cases in 15 shared files, most in `session.c`, `sysload.c`, `procsup.c` | waits for 5 |
| 15 | The small parts of the kernel | `kernel/{ex,ps,po,lpc,kd64,config,init}/<cpu>` | |
| 16 | HAL | `hal/hal<cpu>/` | |
| 17 | Loader and text setup | `boot/efi/<cpu>`, `boot/bldr/<cpu>`, `boot/setup/<cpu>` | |
| 18 | `ntdll`, `kernel32`, C run-time, RPC, COM | `ported/base/ntdll/<cpu>`, `ported/base/win32/client/<cpu>`, `ported/base/crts/**/<cpu>`, `ported/com/rpc/ndr20/<cpu>` | |
| 19 | `win32k` and GDI | `ported/windows/core/**/<cpu>` | |
| 20 | Setup: file lists and driver INFs | `build/make-xptxtsetup.sh`, `drivers/inf/<cpu>` | |
| 21 | Tools that know machine numbers | `tools/pe2img.c`, `tools/apps64/pever.pl`, `scripts/wine/peinfo.py` | |

Each library has a small `sources` file for the processor in every variant that is built (`up`, `mp`, `boot`, `user`): a missing one gives a library without its machine code, and no error.

## Rules that save time

- **Both ARM builds must come out the same** after a change to a shared file. `build/pixp.sh compare` shows it.
- **No file of a source tree in the repository.** A file made from one is kept as a patch: `scripts/build/nd.sh new FILE SOURCE`, then `perl tools/srcaudit.pl audit NTROOT FILE...` with only the new files. The whole audit takes over five minutes; a list takes seconds.
- **Test a piece alone before there is a kernel.** A UEFI program in QEMU starts in seconds.
- **Exceptions raised by a call do not prove an unwinder:** they never happen in a prologue or epilogue. Interrupt a program at random instructions and walk the stack from each.

## Quirks

### All platforms

| Quirk | What to do |
|---|---|
| NT maps its page tables through themselves. This needs one entry to be both a pointer and a page. | Check it first. Alpha and the 64-bit ARM can; riscv64 cannot and uses twin directories. MIPS and PowerPC fill the translation buffer from software or a hash table and have NT 4 code to follow. |
| `__chkstk` has its own calling convention on each processor | Its caller may not have saved the return address yet, and stack overflow is raised inside it. Test a walk from there. |
| Where a fault goes on has no caller | Its unwind data must say that the whole context is on the stack |
| An x86 default is often the last `#else` | No error, wrong behaviour. See `ARCH-CASES.md`. |

### clang in place of Microsoft's compiler

| Quirk | What to do |
|---|---|
| With `-ffreestanding`, only functions with a handler get unwind data | `-fasynchronous-unwind-tables` |
| The gcc-style driver does not know `-volatile:ms` | `-fms-volatile` |
| Structure offsets cannot be read from an armasm listing | Compile `asm volatile("->NAME %c0" : : "i"(value))` with `-S -fno-integrated-as` and take the marked lines |
| `lld` rebuilds and sorts the function table itself | Nothing; `.pdata` can be written by hand |

### riscv64

| Quirk | What to do |
|---|---|
| `la` in an assembler source crashes this clang | `lla` |
| `__chkstk` is called with its return address in `t0`; `ra` is still the caller's | `T0_LEAF_ENTRY` in `kxriscv64.h`, and an unwind code of the port's own |
| Instructions are 2 or 4 bytes, and unwind data counts them | Prologue macros force the size (`WIDE`) |
| The control address of a call is the return address less 2 | Not 4, as on ARM64 |
| `__fastfail` is not supported by the compiler | An `ebreak` with a marker instruction after it |
| The accessed and dirty bits are set by software | In the fault handler, as MM does on ARM64 |
| Flushing one address does not cover changed directories; no flush reaches other processors | [riscv-paging.md](riscv-paging.md), "Translation buffer" |
| The firmware's console turns interrupts on | A test that must not have them writes to the serial port itself |
| QEMU accepts more than the board: four-level tables, missing flushes | `-cpu rv64,sv48=off,sv57=off,svadu=off`; flushes can only be proved on hardware |

### Alpha, MIPS, PowerPC

Nothing of these has been built yet. What was learned by testing compilers is in [new-ports-plan.md](new-ports-plan.md).

## Log

What each step of a port changed, newest first.

| Date | Platform | Changed |
|---|---|---|
| 2027-01-01 | riscv64 | `docs/riscv-paging.md`, `tools/rv64/paging`: page-table design and its test |
| 2027-01-01 | riscv64 | `kernel/rtl/riscv64`, `kernel/inc/kxriscv64.h`, `ntriscv64.w`, `nxriscv64.w`, `tools/rv64/unwind`: exception handling and its test |
