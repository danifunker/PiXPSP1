# An SDK for the port: programs built with Visual C++ of today

Programs for the ARM port of Windows XP can be built with a current Microsoft compiler for ARM:
the cross compiler the port itself is built with (MSVC 14.44 in the container
`tenox7/msvc-arm32`), or the ARM tools of Visual Studio 2017 (v141). The compiler brings its own
headers and those of its Windows SDK; this SDK adds what it lacks for XP on ARM:

- **the libraries** (`lib/arm`): the import libraries of the system DLLs the port builds, and the
  C run-time;
- **the C run-time**: `msvcrt.dll` of the system. The headers of the compiler are those of the
  Universal CRT, which the system does not have, so `xpcrt.lib` (`sdk/crt`, the port's own code)
  gives what those headers expect on top of what `msvcrt.dll` exports; `msvcrt.lib` is the
  startup code and import library of `msvcrt.dll`, `msvcrtxp.lib` a few functions more;
- **the C++ standard library**: the compiler's own, linked statically into the program
  (`libcpmt.lib` of the compiler, not part of this SDK); `xpcrt.lib` gives it what it asks of the
  run-time and of later Windows;
- **the subsystem version**: the linker of today writes no version below 6.02 for ARM, and XP
  loads no image above 5.01, so the version is written into the image after the link.

Make it with `build/make-xpsdk.sh` (after the components are built): the result is
`obj/xp/sdk`, with the tests of `sdk/test` built the same way.

## The ARM64 port (PiXP64)

For the ARM64 port the SDK is made from the files of this directory alone, so it can be made on
any Windows machine with Visual Studio's C++ tools for ARM64, a hosted runner of GitHub Actions
among them. Nothing of the port's build is needed:

- **the import libraries** come from definition files, `defs/arm64` (one per DLL the port builds:
  the names a program may import, written from the port's libraries by `tools/lib2def.py`), which
  the librarian turns into libraries;
- **the startup code** is the SDK's own (`crt/start`): the entry points, the initializers and
  static constructors, `atexit`, the stack probe and stack cookie helpers of the compiler
  (`crt/arm64`);
- **the C run-time** is `msvcrt.dll` of the system, XP's own on this port (`time_t` is 64 bits
  wide there), with `xpcrt.lib` for what the headers of today expect;
- `uuid.lib` is that of the compiler's Windows SDK.

### In a workflow of GitHub Actions

    jobs:
      build:
        runs-on: windows-latest
        steps:
          - uses: actions/checkout@v4
          - uses: OWNER/REPOSITORY/sdk@BRANCH        # this repository and the branch with the SDK
          - run: xpcc -windows -o app.exe src\app.c src\more.c app.rc winmm.lib
          - uses: actions/upload-artifact@v4
            with: { name: app, path: app.exe }

The step makes the SDK on the runner (about a minute) and puts `xpcc` on the path; `PIXP64_SDK`
names its directory. `.github/workflows/sdk.yml` of this repository does this for the tests of
`test`. `xpcc` takes what `xpcc.sh` below takes, and `.rc` files.

### On a Windows machine

    powershell -File sdk\build-sdk.ps1 -Out C:\pixp64-sdk
    C:\pixp64-sdk\bin\xpcc -o hello.exe hello.c

By hand, in a command prompt of the ARM64 tools (`vcvarsall x64_arm64`):

    cl -c -MT -EHsc -Zc:threadSafeInit- -D_WIN32_WINNT=0x0501 -DWINVER=0x0501 app.c
    link -machine:arm64 -nodefaultlib -subsystem:console -entry:mainCRTStartup app.obj ^
         -libpath:%PIXP64_SDK%\lib\arm64 libcpmt.lib xpcrt.lib msvcrt.lib kernel32.lib user32.lib ...
    powershell -File %PIXP64_SDK%\bin\xpsubsys.ps1 app.exe

A library the SDK does not have is then taken from the Windows SDK of the compiler if it is
there, and may name functions XP does not have: those show when the program starts, not at link
time. Name only libraries of `lib\arm64` to have the linker check.

### In the build of the port

`build/make-xpsdk.sh` in the ARM64 mirror makes the same SDK with the cross compiler
(`obj/xp/sdk`), with the tests; `DEFS=1` writes `defs/arm64` anew from the libraries of the build
first. Do that when a DLL gains exports.

Seen running on the ARM64 port (QEMU): `ctest`, `cpptest`, `stltest`, `wintest` and `dlltest`
with its DLL (a static object of a DLL constructed at load and destroyed at unload), built both
ways: by `make-xpsdk.sh` with the cross compiler (MSVC 14.44), and by the workflow on a hosted
runner (`windows-latest`, Visual C++ 19.52), whose artifact was copied to the guest.

Not tried: the tools on a Windows machine outside a runner, a Windows runner that is itself
ARM64, CMake or MSBuild projects (only `xpcc` and the command lines above).

## With the cross compiler

    sdk/xpcc.sh hello.c                     # hello.exe, a console program
    sdk/xpcc.sh -windows -o app.exe app.c more.c winmm.lib
    sdk/xpcc.sh -dll -o my.dll my.c my.def

Run it in the directory of the sources. `XPARM_SDK` names the SDK when it is not `obj/xp/sdk`
beside the script.

## With Visual Studio 2017

Not tried in Visual Studio yet: the toolset is written from the layout of one, with the options
the cross compiler is run with.

1. Install the ARM compiler of Visual Studio 2017 ("Visual C++ compilers and libraries for ARM").
2. Copy `vs2017` of the SDK to
   `<Visual Studio>\Common7\IDE\VC\VCTargets\Platforms\ARM\PlatformToolsets\v141_xparm`
   (`Toolset.props`, `Toolset.targets`, `xpsubsys.ps1`).
3. Set the environment variable `XPARM_SDK` to the directory of the SDK (the one with `lib\arm`).
4. In a project for the platform ARM, choose the platform toolset `v141_xparm`.

The same by hand, with any Visual C++ for ARM of 2017 or later:

    cl -c -MT -EHsc -Zc:threadSafeInit- -D_WIN32_WINNT=0x0501 -DWINVER=0x0501 app.c
    link -machine:arm -nodefaultlib -subsystem:console -entry:mainCRTStartup app.obj ^
         -libpath:%XPARM_SDK%\lib\arm libcpmt.lib xpcrt.lib msvcrt.lib msvcrtxp.lib kernel32.lib user32.lib ...
    powershell -File xpsubsys.ps1 app.exe

Entry points: `mainCRTStartup`, `wmainCRTStartup`, `WinMainCRTStartup`, `wWinMainCRTStartup`,
`_DllMainCRTStartup`.

## What works, and what does not

Seen running on the port (QEMU), built with the cross compiler: the tests of `sdk/test`. C: the
printf and scanf families with the formats of today (`%lld`, `%zu`), `snprintf`, 64-bit `time_t`,
`stat`, `strtoll`, the `_s` functions, C99 rounding and classification, files over 2 GB by
position, `/GS` stack cookies. C++: classes, virtual functions, `new`/`delete` in their forms,
static constructors, exceptions, `dynamic_cast` and `typeid`, templates. The C++ standard library:
strings, containers, algorithms, smart pointers, `std::function`, string and file streams,
`cout` (`stltest.cpp`). A windowed program.

Not there:

- **Threads of the C++ standard library** (`<thread>`, `<mutex>`, `<condition_variable>`,
  `<future>`) and `<filesystem>`: not tried, and not expected to link (they rest on Windows
  Vista and later). Use the Win32 calls. The locale of `<locale>` and of the streams is always
  the "C" locale: `msvcrt.dll` keeps its own to itself.
- **Thread-safe statics of functions** (`-Zc:threadSafeInit-` is required) and `thread_local`.
- **Functions of the Universal CRT not bridged**: only what is listed in `sdk/crt` is added to
  what `msvcrt.dll` of NT 4.0 exports (the port still runs that one, GAPS.md). A missing one
  shows as an unresolved symbol at link time, never at run time. Locale arguments (`_l`
  functions) and `%a` formats are not handled; `time_t` values past 2038 are refused.
- **`/MD`**: compile with `/MT`. No code of the static run-time is linked (there are no default
  libraries); `/MT` only keeps the headers from declaring the functions as imports.
- **The API of later Windows**: the headers of the Windows SDK declare all of it; what XP SP1
  does not export shows as an unresolved symbol, and a DLL the port does not build yet has no
  import library here.
- The handler of `/GS` frames does not check the cookie while an exception unwinds (it is
  checked when the function returns).
