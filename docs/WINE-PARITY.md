# Wine modules against Microsoft's

The port builds 21 modules of Wine 11.0 (`third_party/wine/MODULES`) where no Microsoft source tree has the
component. Two failures of Help and Support on ARM64 (2026-12-19) came from places where Wine does less than
Microsoft's module and says so only in a FIXME nobody sees: JScript's caller object refused
`SID_SContainerDispatch`, and `function window::onload()` could not be bound because XP's MSHTML has no
`IBindEventHandler`. This file is the plan for finding the rest before they show, and the record of what was found.

## Plan

1. **Reference list** (host): for each module, the Microsoft file it stands in for and the versions
   (`scripts/wine/parity-ref.sh`).
2. **Static checks** (host): exports and ordinals against the CD's file (`tools/xpcompare.pl`); the COM classes,
   ProgIDs, interfaces and type libraries Microsoft's file registers against Wine's; every FIXME and stub of a
   module set against its callers in the XP, Server 2003 and Windows 2000 trees and the CD's pages and scripts;
   the CD's scripts and pages scanned for constructs Wine's engines lack, and compiled with the port's engines.
3. **Runtime checks** (emulator): Wine's FIXME and ERR output written to a log on the image while a fixed list of
   XP scenarios runs; Wine's own conformance tests (`dlls/*/tests`) on the port and, as the baseline, on the
   x86 references; the same small scripts on PiXP and on XP with Microsoft's modules, outputs compared.
4. **Fixes**, by how much XP uses the module: jscript, vbscript, oleaut32, msxml3, scrrun, wshom, scrobj, then
   the rest. Each as a `PiXP:` edit, tried in the emulator; what is left goes to GAPS.md.
5. **Repository**: the five modules built from the Wine tree on BigDisk (hlink, dispex, msscript.ocx, qdvd,
   qcap with libs/strmbase) vendored into `third_party/wine` like the others.

## References

| Name | What | Note |
|---|---|---|
| xpcd | the XP SP1 CD (`XPISO`), `I386` | the baseline: the files XP SP1 has |
| xpx86 | an installed x86 XP (`BigDisk/cdv-xp/x86/disk.qcow2`) | **SP3** (5.1.2600.5512, JScript 5.7): Microsoft's code, newer than SP1 |
| xp64 / xp64-wow | an installed XP x64 (`BigDisk/winxp-x64`), system32 and SysWOW64 | Server 2003 SP1 files (5.2.3790.1830) |

Copies of the files are in `BigDisk/pixp-wineref`, one folder each.

## Step 1: the modules and versions (2026-12-19)

"?" is a file without a version resource; "-" no file.

| Module | ARM64 | ARM | XP SP1 CD | x86 XP (SP3) | XP x64 | XP x64 WOW |
|---|---|---|---|---|---|---|
| cabinet.dll | 5.0.2147.1 | 1100.62016.1025.62145 | 5.1.2600.1106 | 5.1.2600.5512 | 5.2.3790.1830 | 5.2.3790.1830 |
| jscript.dll | 5.8.7601.16982 | 5.8.7601.16982 | 5.6.0.6626 | 5.7.0.16599 | 5.6.0.8827 | 5.6.0.8827 |
| vbscript.dll | 5.8.7601.16978 | 5.8.7601.16978 | 5.6.0.7426 | 5.7.0.16599 | 5.6.0.8827 | 5.6.0.8827 |
| oleaut32.dll | 10.0.19043.1466 | 10.0.19043.1466 | 3.50.5016.0 | 5.1.2600.5512 | 5.2.3790.1830 | 5.2.3790.1830 |
| usp10.dll | ? | ? | 1.409.2600.1106 | 1.420.2600.5512 | 1.422.3790.1830 | 1.422.3790.1830 |
| rsaenh.dll | 5.1.2600.2180 | 5.1.2600.2180 | 5.1.2600.1029 | 5.1.2600.5507 | 5.2.3790.1830 | 5.2.3790.1830 |
| msxml3.dll | 8.110.7601.24402 | 8.110.7601.24402 | 8.30.9926.0 | 8.90.1101.0 | 8.70.1104.0 | 8.70.1104.0 |
| msxml2.dll | ? | ? | 8.30.8709.0 | 8.30.9529.0 | - | 8.30.9528.0 |
| mciqtz32.dll | 6.5.1.900 | 6.5.1.900 | 6.4.2600.0 | 6.5.2600.5512 | 6.5.3790.1830 | 6.5.3790.1830 |
| wscript.exe | ? | - | 5.6.0.6626 | 5.7.0.16599 | 5.6.0.8827 | 5.6.0.8827 |
| cscript.exe | ? | - | 5.6.0.6626 | 5.7.0.16599 | 5.6.0.8827 | 5.6.0.8827 |
| scrrun.dll | 5.8.7600.16385 | - | 5.6.0.6626 | 5.7.0.16599 | 5.6.0.8827 | 5.6.0.8827 |
| wshom.ocx | ? | - | 5.6.0.6626 | 5.7.0.16599 | 5.6.0.8827 | 5.6.0.8827 |
| scrobj.dll | ? | - | 5.6.0.6626 | 5.7.0.16599 | 5.6.0.8827 | 5.6.0.8827 |
| xmllite.dll | ? | - | - | 1.0.1018.0 | - | - |
| hlink.dll | ? | 5.1.2600.1106 | 5.0.0.4513 | 5.2.3790.2748 | 5.2.3790.1830 | 5.2.3790.1830 |
| dispex.dll | ? | - | 5.6.0.6626 | 5.7.0.16599 | 5.6.0.8827 | 5.6.0.8827 |
| msscript.ocx | ? | - | 1.0.0.7615 | 1.0.0.16599 | - | 1.0.0.8827 |
| qdvd.dll | 6.5.1.904 | - | 6.4.2600.1106 | 6.5.2600.5512 | 6.5.3790.1830 | 6.5.3790.1830 |
| qcap.dll | 6.5.1.900 | - | 6.4.2600.1106 | 6.5.2600.5512 | 6.5.3790.1830 | 6.5.3790.1830 |

Found:
- **The 32-bit port lacks ten of these modules** that ARM64 has: scrrun, wshom.ocx, wscript, cscript, scrobj,
  xmllite, dispex, msscript.ocx, qdvd, qcap. They were added on ARM64 only (from 2026-12-15).
  Its hlink.dll is XP's own (5.1.2600.1106: the exports-only DLL of `enduser\stuff\hlink`, which has no object),
  where ARM64 has Wine's. This is the 32-bit side of the parity goal: to be built there too.
- **Version numbers** are Wine's: JScript and VBScript say 5.8.7601 (Windows 7), oleaut32 10.0.19043, msxml3
  8.110.7601; XP SP1 has 5.6, 3.50 and 8.30. Nine ARM64 modules have no version resource. Programs and
  setup checks that read a version see a newer, or no, component.
- msxml2.dll is in XP x64's SysWOW64 only; xmllite.dll is in no XP SP1 (the SP3 install has it).
- cabinet.dll of the 32-bit port reports 1100.62016.1025.62145, a version resource that is not one: to be looked at.

## Step 2a: exports (2026-12-19, ARM64)

`tools/xpcompare.pl` against the XP SP1 CD's files (log: `pixp-build/logs/wine-parity-exports-arm64-1219.log`).
jscript, vbscript, rsaenh, wshom.ocx and qdvd have every export. Missing:

| Module | Missing | Used by XP? |
|---|---|---|
| scrobj.dll | DllRegisterServerEx(A/W), DllUnregisterServerEx, GenerateTypeLib(W) | **yes**: regsvr32 registers a `.wsc` through `DllRegisterServerEx` (below) |
| hlink.dll | 12: HlinkCreateShortcut*, HlinkResolveShortcut*, HlinkPreprocessMoniker, HlinkOnRenameDocument, HlinkSetSpecialReference, HlinkGetValueFromParams, HlinkResolveStringForData, OleSaveToStreamEx | no importer or lookup in the trees |
| oleaut32.dll | OACreateTypeLib2, OleLoadPictureFileEx, Get/SetVarConversionLocaleSetting | none found |
| msxml3.dll, msxml2.dll | private #6–#12, DllMain | none found |
| qcap.dll | AudioGetCaptureDeviceInfo, AudioReleaseCaptureDeviceInfo | callers take them from dxmrtp.dll |
| cabinet.dll | DeleteExtractedFiles, GetDllVersion | none (fax's GetDllVersion is its own) |
| mciqtz32 | MCIEntry32 | none found |
| dispex | GetProxyDllInfo | none found |
| msscript.ocx, scrrun.dll | DLLGetDocumentation | none found |
| usp10.dll | UspDllControl | none found |

Ordinals differ (usp10: 27; msscript, scrobj, scrrun: 5; msxml3, msxml2, hlink, qcap: 4). None of the
build's 357 images that import a Wine module imports one of these by ordinal or misses a name
(`tools/xpimports.pl`, log `wine-parity-importers-arm64-1219.log`). Lookups at run time (`GetProcAddress` by name)
were searched in the XP tree as strings.

**Found, to fix:**
- **CmdLib is not registered on ARM64** (card 29: no `Microsoft.CmdLib` in the software hive). Setup runs
  `regsvr32 /s %11%\cmdlib.wsc`; XP's regsvr32 finds `.wsc` → `scriptletfile\AutoRegister` → scrobj.dll and calls
  its `DllRegisterServerEx(W)` with the file, which Wine's scrobj does not export ("entry point not found",
  silently with /s). The note in scrobj.c that regsvr32 "then calls DllInstall" is wrong for XP's regsvr32.
  XP's administration scripts that include CmdLib (eventquery.vbs and the others) fail without it.
- **The x86 registration of cmdlib.wsc names `C:\windows\system32`**: wowlist.exe, run under the host's Wine by
  build/make-xptxtsetup.sh, expanded `%11%` with the host Wine's directory. The only such line of the 249.

## Step 2b: COM classes (2026-12-19, ARM64)

`scripts/wine/parity-com.pl`: the classes and type libraries registered to each module in the software hive of
XP x64 (64-bit view) and of the installed x86 XP, against card 29's (logs `wine-parity-com-x64ref-1219.log`,
`wine-parity-com-x86ref-1219.log`; hives in `BigDisk/pixp-wineref/hives`). Same classes for jscript (but
JScript.Compact, which is not in SP1 or XP x64), vbscript, oleaut32, hlink, dispex, msscript.ocx, wshom.ocx
(Wine has WshExec registered besides).

| Module | Microsoft registers, the port does not | In Wine? |
|---|---|---|
| msxml3.dll | Microsoft.XMLDOM(.1.0), Microsoft.FreeThreadedXMLDOM, Microsoft.XMLHTTP(.1.0), Microsoft.XMLParser, Msxml (XMLDocument) | **implemented, not registered**: on the port XP's old msxml.dll (MSXML 2.0) serves these ProgIDs, on XP msxml3 does |
| msxml3.dll | XML islands (MsxmlIsland, XML Island 3.0), XML data source objects (Microsoft.XMLDSO, Msxml2.DSOControl(.3.0)), XML Viewer Moniker, XML Moniker 3.0, XML Document 3.0 (`xmlfile`: how IE shows an .xml file), XML Script Engine, two unnamed | no |
| scrobj.dll | Scriptlet.Context, .Constructor, .Factory, .HostEncode, the `script:` moniker, ScriptletHandler.Automation/.Event/.ASP/.Behavior, **Microsoft.CmdLib.1** | no (CmdLib: the regsvr32 failure of step 2a) |
| scrrun.dll | HTML.HostEncode, ASP.HostEncode, JSFile.HostEncode, VBSFile.HostEncode (the script encoder) | no |
| qdvd.dll | DVD State and four unnamed DVD classes | to check |
| qcap.dll | AVI mux property pages, AudioInputMixer property page, Infinite Pin Tee Filter (Wine has VFW Capture and Audio Capture Filter besides) | to check |
| wscript.exe | WSHRemote (LocalServer32) | no |

Threading models that differ: oleaut32's Obsolete Font and PSSupportErrorInfo (none on Microsoft's, Both on the
port); msxml3's SAXAttributes and SAXAttributes 3.0 (Apartment on Microsoft's, Both on the port).

## Step 2c: stubs against XP's callers (2026-12-19)

`scripts/wine/parity-stubs.py`: functions of a module whose body only says FIXME and fails, and the files of the
XP tree that call a method of that name (scripts: `.Name`; C/C++: `->Name(`), log
`pixp-build/logs/wine-parity-stubs-1219.tsv`. Matching by name is coarse: common names (Clone, Reset,
GetTypeInfo, value) match hundreds of unrelated files, so a hit is a lead, confirmed by reading the caller.

| Module | Stubs | With a name match in the tree |
|---|---|---|
| msxml3 | 239 | 156 |
| vbscript | 67 | 44 |
| scrrun | 51 | 42 |
| scrobj | 38 | 35 |
| wshom.ocx | 31 | 20 |
| oleaut32 | 25 | 9 |
| jscript | 22 | 20 |

Confirmed so far:
- **VBScript built-ins that are stubs** (E_NOTIMPL): Execute, ExecuteGlobal, Eval, GetRef, Escape, Unescape,
  Filter, SetLocale, GetLocale, Erase. Of the scripts XP ships (layout.inf), **evtquery.vbs calls GetLocale()**
  (line 1925). The rest of the shipped scripts (cmdlib.wsc, pagefile.vbs, the prn*.vbs, pubprn.vbs) use none
  (Execute in cmdlib.wsc is RegExp.Execute). Scripts of users and other programs commonly use Execute, Eval and GetRef.
- **scrrun's TextStream**: Line, Column, AtEndOfLine, Skip, SkipLine are stubs, as are Drive.Path,
  Drive.ShareName and Drive.RootFolder; the pipe stream of WshExec (StdOut/StdIn of WScript.Shell.Exec) has
  no reading or writing at all.
- jscript: the IActiveScript thread calls (GetScriptThreadID, GetCurrentScriptThreadID,
  GetScriptThreadState, InterruptScriptThread) and AddTypeLib: the Help Center's trusted scripts
  (`admin\pchealth\helpctr\service\trustedscripts\scriptwrapper_serverside.cpp`) call them; WMI's script
  consumer (scrcons) calls GetScriptThreadID. To be confirmed at run time (step 3).

## Step 2d: the pages and scripts XP ships (2026-12-19)

Corpus: card 29's `PCHealth\HelpCtr\System` and `Vendors`, `Web`, and system32's scripts (101 pages and
scripts; copies in `BigDisk/pixp-wineref/corpus-card29`; OOBE's folder still to add).

- **Objects created** (`ActiveXObject`, `CreateObject`, `GetObject` by ProgID; `<OBJECT classid>`): 30, of which
  29 are registered on the port. The missing one is Microsoft.CmdLib (eventquery.vbs, pagefileconfig.vbs): step 2a's bug
  (log `pixp-build/logs/wine-parity-progids-1219.log`).
- **Languages**: JavaScript 32 blocks, JScript 22, VBScript 6.
- **`function object::event()`**: 26 in 21 files, every one on `window` (onload 11, onbeforeunload 9, onunload 3,
  onresize 3). All failed before 239f5ceb, which aborted their whole script blocks. They now bind through the window's connection point.
- **`<SCRIPT FOR EVENT>`**: 7 in 4 files (Remote Assistance's program lists, the NavBar toolbar): MSHTML binds these
  itself, through the engine's IActiveScriptParseProcedure (Wine's engines have it; their AddScriptlet stubs are not used).
- No conditional compilation (`@cc_on`), `.caller` or `execScript`; `new Enumerator` 119 times in 20 files and
  `VBArray` 6 times (both in Wine's JScript; to be exercised in step 3); `On Error Resume Next` in 22 files.

## Step 3: runtime (2026-12-19, ARM64, card 29)

**The FIXME log.** winecrt0 now writes FIXME and ERR lines to the file the environment variable PIXP_WINELOG
names (8d1cd71c). The first run produced no file, and showed that **no Wine module of the port has ever printed
a FIXME**: build/make-winelib.sh compiled them with `-DWINE_NO_DEBUG_MSGS`, which in Wine's debug.h removes
FIXME and WARN, though its comment said fixmes stayed. Removed. The modules are rebuilt, and the run is repeated.
wscript.exe and cscript.exe do not link Wine's debug output at all. The five modules built from the full Wine
tree (hlink, dispex, msscript.ocx, qdvd, qcap) use that tree's unchanged winecrt0 until step 5.

**Scenarios** (`pixp-build/scratch/card29/parity`: pscrrun.vbs, pjs.js, prun.cmd; outputs in `out/`):

| Scenario | Result on the port |
|---|---|
| eventquery.vbs, pagefileconfig.vbs | **fail**: "Unable to include the common module CmdLib.Wsc" (CmdLib not registered, step 2a) |
| VBScript: GetLocale, Execute, Eval, GetRef, Escape | **fail**: error 445 or the statement fails ("Object doesn't support this action") |
| scrrun TextStream: SkipLine, Line, AtEndOfLine | **fail** (445) |
| scrrun Drive.Path, Drive.RootFolder | **fail** |
| WScript.Shell.Exec | starts the program; **StdOut.ReadAll / Status fail** (E_NOTIMPL, 0x80004001) |
| JScript: Microsoft.XMLDOM, Msxml2.DOMDocument with XPath, Enumerator, VBArray, MSScriptControl (VBScript Eval inside) | work |
| prnmngr.vbs -l, prncnfg.vbs -g | run (no printers: 0, "not found" as expected) |
| wmic /format:list | works |
| wmic /format:htable | output to compare with Microsoft's: empty `<H1>`, a row nested in a row |

**The FIXME log, second run** (FIXMEs compiled in; 44 lines; copy in `BigDisk/pixp-wineref/pixp-wine-card29-1219.log`):

| Module | Message | Seen in | Weight |
|---|---|---|---|
| vbscript | `vbcaller_QueryService` refuses `{44aca674-…}` (IWbemContext, asked for by WMI scripting) | prnmngr.vbs, prncnfg.vbs | **high**: the JScript caller bug of c69aa1e2 in VBScript; VBScript pages calling the Help Center's objects are refused the same way |
| vbscript | Global_GetLocale, Execute, Eval, GetRef, Escape | pscrrun.vbs | high (GetLocale: evtquery.vbs) |
| scrrun | textstream_SkipLine, get_Line, get_AtEndOfLine; drive_get_Path, get_RootFolder; pipestream_ReadAll | pscrrun.vbs, pjs.js | high |
| scrrun | create_error: unsupported error code 32 (sharing violation) | pjs.js | medium: the script gets a wrong error |
| wshom | WshExec has no IDispatchEx | both | low |
| wscript | `//nologo` ignored; Host_Quit does not clean up its engine | every cscript run | low |
| jscript | SetScriptState(SCRIPTSTATE_INITIALIZED) unimplemented | pjs.js | medium |
| jscript | SetProperty 0x70000001 unimplemented (MSHTML sets it) | HelpCtr | to look at |
| msxml3 | domdoc readyState stub, parseError a dummy | HelpCtr | medium: pages that wait on readyState |
| msxml3 | class factory has no IClassFactoryEx (`{342d1ea0-…}`) | pjs.js | low (JScript falls back) |
