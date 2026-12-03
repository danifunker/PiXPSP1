# arm!32: x86 programs on the port

The user, 2026-12-02: "I want something similar to how FX!32 worked, we could call it arm!32", and asked
whether the code Wine has for x86 on ARM64 can be used on ARMv7. This is the survey of that night and a
proposal; nothing of it is built into the system yet, and the choices marked **to decide** are the user's.

## What FX!32 was, and what is wanted here

FX!32 ran x86 programs for NT on Alpha: an emulator that ran a program the first time, and a translator
that turned what had run into Alpha code in the background and kept it on the disk, so the second run was
fast. Calls of the program into Windows went to the Alpha DLLs of the system through "jackets". Wanted
here: an x86 program for Windows XP started like any other (a double click, a shortcut, CreateProcess) on
the ARM system, with no part of the system depending on it (memory `x86-emulation-optional`).

## What the trees have: nearly the whole frame, of Microsoft's own

XP was also built for 64-bit machines, and its layer for 32-bit x86 programs there, WoW64, is in the tree
with the tools that generate it. One of those machines was the 64-bit Alpha, which cannot run x86 code
itself, so the tree also has **Microsoft's own x86 translator**, the one the RISC versions of NT 4.0 had
as "Wx86":

| Piece | Where | Size | What it is |
|---|---|---|---|
| wow64.dll | `base\wow64\wow64` | 11,400 lines | starts the x86 side of a process, dispatches its system calls, threads, exceptions, callbacks |
| the NT thunks | `base\wow64\whnt32` (a template, expanded by `tools\genthnk` from the headers) | 5,500 | one thunk for each of ntdll's system calls |
| the window manager's thunks | `windows\core\wow64win\whwin32`, `whcon` | 9,400 | the same for win32k and the console |
| the registry view | `base\wow64\regremap` | 13,500 | a registry of its own for the x86 side (Wow6432Node) |
| the CPU interface | `base\wow64\inc\wow64cpu.h` | - | CpuProcessInit, CpuSimulate, CpuGetContext ...: what wow64.dll asks of a processor module |
| **mscpu**, the x86 translator | `base\wow64\mscpu` | 45,000 | decoder, analysis, a library of "fragments" (each x86 instruction in C, the x87 with it), a compiler that strings calls of fragments and short inline sequences into a translation cache; its code generator exists for the 64-bit Alpha alone (`fraglib\cpu\axp64`, `compiler\axp64`: 8,000 lines) |
| the hooks | kernel (`Wow64Process`, 29 files), ntdll's loader, ole32 and RPC (`wx86`) | - | compiled for 64-bit machines only |

The shape of WoW64: the x86 program runs with **the x86 DLLs of Windows** (ntdll, kernel32, user32, ole32 and
the rest, as they are on the x86 CD), all of it through the translator; only where x86 ntdll, user32 and
gdi32 would enter the kernel does control pass to native code, which makes the system call for it. The
kernel, win32k, the drivers and csrss are the machine's own.

## The two shapes

**A. As WoW64: the x86 system DLLs run too, the boundary is the system call.** Under a thousand system calls to
pass on (those of NT and those of win32k), and here they need no conversion at all in most cases: x86 and ARM
are both 32-bit and little-endian, and the structures of NT are laid out alike on both (Microsoft's x86
compiler aligns 64-bit members to 8 as ARM does). WoW64's thunks exist to turn 32-bit pointers into
64-bit ones; for arm!32 the generator is run with a template that passes the arguments through, and by
hand only where the two machines differ: CONTEXT, exceptions, thread start, callbacks from win32k.
Everything a program can do in user mode works as on x86, since it *is* the x86 code of Windows: COM,
OLE automation, the **Visual Basic run-times as they are on the CD**, Jet and MDAC, the text converters
of WordPad, Spider, Media Player 6.4, installers. Cost: all of user mode is translated, the system DLLs
too (drawing, files, the network are native from the system call down); and a second set of system
DLLs, x86, in a directory of its own (some hundreds of MB), from the user's own XP CD.

**B. As FX!32 and Wx86 did: only the program is x86, its calls go to the ARM DLLs through jackets.**
Faster, since the system's own code runs natively. But it needs a jacket for every function of every DLL
a program may call (tens of thousands), for callbacks in both directions (window procedures, hooks,
enumerations), for every COM interface that crosses, and it breaks wherever a program and the system
share memory that holds code addresses. Microsoft's Wx86 thunk DLLs are not in any tree, FX!32's jacket
database never was public. And an x86 DLL that has no ARM twin (the VB run-time, Jet) is x86 code that
calls into the system from *inside*, which this shape handles worst.

**Proposed: A**, the shape the tree is built for; with what FX!32 added on top in a later phase: the
translation of each x86 image kept on the disk, so that the system DLLs are translated once and not at
every start (mscpu already keeps its translations by entry point; the cache is to be given a file).
B's speed can be approached later for single hot DLLs without changing the frame.

## The processor module: **to decide**

- **mscpu with a code generator for ARM** (proposed to begin with). It is in the tree, written for this
  very interface, and Microsoft shipped it. A probe of that night: of the 48 sources of its portable parts 29 compile
  for ARM untouched; the rest stop at the places that name the machine (the floating point control word,
  the function table of the translation cache, `#error Unknown machine type`). To write: the generator
  (`fraglib\cpu\arm`, as axp64's 6,400 lines), the entry and exit of the translation cache and the
  interlocked helpers in assembler (some 1,700 lines on Alpha). Speed: a fragment-calling translator,
  good for the programs of the time on a Pi 4, not for games.
- **Box86's dynarec** (what was noted on 2026-11-18): a faster translator for exactly ARMv7, MIT licence,
  but written around Linux processes; its CPU core would be put behind the same interface. More speed
  for more foreign code.
- **Wine's ARM64 work**: not usable as code. Wine's layer is WoW64 again (32-bit on 64-bit), and its
  translators, FEX and Box64, generate ARM64 code. What carries over is the confirmation of shape A:
  it is how Wine and Microsoft both run x86 on ARM today.

Because both sit behind `wow64cpu.h`, the choice can be made late, or changed; everything else below is
needed for either.

## What has to be written, in order

1. **The kernel lets an x86 image be a process** (as under `_WIN64` for a 32-bit image): the section of
   an i386 image is accepted, the process is marked, the native ntdll is mapped as always and the x86
   ntdll beside it; a second PEB and TEB for the x86 side. The process starts in native code.
2. **ntdll's loader hands such a process to arm32.dll** (wow64.dll built for this machine) where it
   would snap the program's imports.
3. **arm32.dll and the thunks**: the tree's wow64 with its generator run for equal pointer sizes; by hand:
   the dispatch of an x86 system call, CONTEXT in both directions, exceptions (x86 frames against ARM
   tables), APCs and callbacks of win32k, the batch of GDI and the client information of the TEB.
4. **The processor module** (above), first to "hello world" in a console (ntdll, kernel32, csrss).
5. **The x86 side of the system**: a directory for the x86 DLLs (as SysWOW64), file and registry
   redirection (regremap), CreateProcess of an x86 image from an ARM process and back, setup copying
   the x86 files from the CD's I386 when the user wants x86 programs.
6. **Windows**: user32, gdi32, the callbacks; then COM across processes (an x86 client of an ARM
   server: the wire format is the same, which is what the tree's `wx86` hooks in RPC were for).
7. **The translation kept on the disk** (the FX!32 part), then what measurement asks for.

Each step can be tried in the emulator. The first sight of it working is at step 4.

## A second look: the start of a process is Wx86's, and mostly still there

WoW64 is for a 64-bit kernel. The 32-bit RISC versions of NT ran x86 programs with **Wx86**, wholly in
user mode, and its plumbing is still in the XP tree under `WX86`: `CreateProcess` of kernel32
(process.c, module.c, pathmisc.c with the directory of x86 DLLs, thread.c) starts a process from an x86
image and marks it, the loader of ntdll knows such images (`LdrpWx86FormatVirtualImage`), the TEB has
its fields (`Wx86Thread`), ole32 and RPC have their hooks. The kernel already maps an image of another
machine: the section is made and the caller told so (STATUS_IMAGE_MACHINE_TYPE_MISMATCH, a success code;
creasect.c). What Wx86 loaded then, wx86.dll and its thunk DLLs, is in no tree: shape B. So steps 1 and 2
above shrink to: build kernel32 and ntdll with those paths for ARM, and write the module they load
(arm32.dll) to set up the x86 side as WoW64's wow64.dll does (a PEB and TEB of its own for the x86
ntdll, made in user mode), with mscpu, whose `cpumain` is still named wx86cpu, as its processor. No
change to the kernel is known to be needed for a first program; that is to be shown by trying.

## To decide (the user)

1. Shape A, as proposed?
2. mscpu first, with Box86's translator as the later alternative behind the same interface, or Box86
   from the start?
3. The x86 DLLs of Windows come from the user's XP CD and are needed on the installed system: on the
   card as an optional component of setup ("x86 program support"), which is how it stays optional?
4. With shape A the VB run-times, Jet/MDAC, Web Folders, the text converters and Spider need no
   reimplementation: they are x86 files of the CD. Take "VB run-times to reimplement" off the list?
