# Gaps: what the port skips or does differently from Windows XP SP1

Features left out, behaviour that differs from the XP binary, and things not verified against it. Each entry
says where it is and what would close it. (`SETUP-GAPS.txt` is something else: the generated list of files text
setup would copy that are not built yet.)

## Build

- **DirectUI's markup parser** (`build/make-xpduiparser.sh`, `tools/xpduiparser.pl`). XP generates `parse.cpp`
  and `scan.cpp` with its own Bison and Flex and changed skeletons that are not in the tree; the port uses the
  host's Bison 3 and Flex 2.6 and writes the skeletons' additions around the grammar. Difference: a failed
  allocation *inside the scanner* is reported through `yyerror` (`YY_FATAL_ERROR` of `scan.l`) and the scanner
  then goes on with a null buffer, where XP's skeleton returned failure through `yylex`'s `pfRes`. Only under
  memory exhaustion while parsing UI markup. To close: allocate through a wrapper that unwinds the scan.
- **GUID libraries from x86 binaries** (`build/make-xpguidlibs.sh`). `svcguid.lib`, `oledb.lib`, `mdacuuid.lib`,
  `osptk.lib`, `wiaguid.lib` and `hlinkuuid.obj` exist in the tree only as x86 libraries; their GUID values are
  read out of them and compiled for ARM. `d3dx.lib` is made of its DirectDraw identifiers alone (all shell32
  takes of it): nothing else of D3DX exists for ARM yet (DirectX is phase 5).
- **C++ exports by ordinal** (`tools/xpdefdeco.pl`). An import library gets the decorated name of a `NONAME`
  C++ export from the map of the DLL's previous link, so the first build of such a DLL makes an import library
  without it and a second build corrects it (shlwapi's `GetTemplateInfoFromHandle`, ordinal 550).

## Libraries

- **DESX key layout** (`ported/ds/security/rsa32/desx.c`). `rsa32.lib` is an x86 binary in the tree; the port's
  `desxkey` takes the 24 bytes as DES key, input whitening, output whitening. Not checked against Microsoft's
  library. It matters only for data exchanged with a Microsoft-built system (EFS file keys); the LSA's uses
  (secrets held in memory) are self-contained. To close: compare with a known DESX ciphertext from an x86
  system.
- **ole32: `CoGetIIDFromMarshaledInterface`** is not exported: it exists only for the x86 emulation thunks
  (`WX86OLE`), which the port does not have.
- **C run-time**: `msvcrt.dll` is still PINT's NT 4.0 run-time; XP's `base\crts` is not built.

## Setup and logon

- **GUI setup does not complete** (2026-11-19). winlogon runs `setup -newsetup` and setup.exe starts, then dies
  with an illegal instruction (the processor in ARM state at an even address inside a DLL loaded away from its
  preferred base: syssetup.dll or setupapi.dll, both linked at the default base 0x10000). Not resolved. The test
  disk is taken past GUI setup by `build/xpsetupdone.reg` (setup not in progress, no `sprestrt`, `ProductType`
  "WinNT"), and what GUI setup would have made is seeded by hand as it turns out to be needed. To close: find
  the bad jump (a debugger that can read user pages not yet in the hardware page table would help: the gdb
  stub of QEMU cannot), and give the DLLs of the tree their bases of `coffbase.txt`.
- **Fast User Switching and Terminal Services logons.** winlogon is Windows 2000's with XP's additions written
  in. `WlxQueryConsoleSwitchCredentials` (dispatch table 1.4) answers that there are no credentials: winlogon
  takes no part in connecting another session to the console. The msgina exports for switching users, the
  logon mutex and the power button (ordinals 3, 4, 13, 20, 21, 22, 24, 25, 26) are not called.
