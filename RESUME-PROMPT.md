You're picking up PiXPSP1 (this folder, /home/dani/repos/PiXPSP1): a port of Windows XP SP1 to 32-bit ARM (ARMv7) on the Raspberry Pi 3, on PINT's ARC firmware. Work through the night without asking questions. The goal, in order:

1. Clear the last unresolved symbols of the logon chain's DLLs.
2. Build the logon services that have no image yet.
3. Boot the installed test disk in QEMU and get winlogon running.
4. Get to the **Windows XP Welcome screen** (the friendly logon UI, not only the classic dialog). The user called it one of XP's defining features.

Read README.md and the memory index first (they hold the decisions). Then read this whole file.

## Where things are

- Repo: /home/dani/repos/PiXPSP1. Builds never run here: they run from the **mirror**, /run/media/dani/BigDisk/pixp-build/work/RASPI, which is an rsync of the repo's tracked and untracked-not-ignored files.
- Sync, always this way (atomic; never `cp` a script over the mirror's while a build runs, it breaks the build):
  `cd /home/dani/repos/PiXPSP1 && git ls-files -co --exclude-standard | rsync -a --files-from=- . /run/media/dani/BigDisk/pixp-build/work/RASPI/`
- XP SP1 tree: /run/media/dani/BigDisk/pixp-build/XPSP1 (a symlink; `find` needs a trailing slash or `-L`). Windows 2000: pixp-build/w2k. NT 4.0: pixp-build/nt40. Server 2003: pixp-build/ws03 (a symlink to BigDisk/src/nt5src/Source/Win2K3/NT; /work/ws03 in the build containers, ws03/... in an ntdiff). Wine 11.0: BigDisk/src/wine (the used part is vendored in third_party/wine).
- CD reference binaries (x86, read only, never run or shipped): pixp-build/xpcd/code/files. Reports: pixp-build/xpcd/report.
- Outputs: mirror's obj/xp/image (images, with NAME.unresolved and NAME.link.err), obj/xp/lib, obj/xp/scan.
- Helper scripts from the last session, kept on BigDisk: /run/media/dani/BigDisk/pixp-build/scratch (below, `$T`).
- Test disk with XP installed by text setup: pixp-build/xp-inst.img (FAT, partition at 1 MiB: `mcopy -o -i xp-inst.img@@1M FILE ::WINDOWS/system32/name`). Setup card: mirror's obj/xp/xp-setup-sd.img.

## Rules

- Lean repo: the port's own files plus `*.ntdiff` edit scripts over tree files. Never commit source trees, generated files or CD files. Exceptions already agreed: third_party/wine (LGPL, with notices), type libraries taken from CD images at build time.
- Don't patch OS components to work around problems. Processor-port and compiler-compatibility ntdiffs are fine. A missing DLL or library gets a same-export replacement.
- Where Windows 2000 source stands in for missing XP source (winlogon), **follow the XP binary's behaviour**.
- No Python on the host. Perl, shell, C.
- No product activation: never port WPA.
- Commit as you go, after each thing that works, with a clear message ending in
  `Co-Authored-By: Claude Fable 5.2 <noreply@anthropic.com>`. The user asked for commits throughout this work. **Do not push.**
- QEMU: at most two instances may exist in total and another session may own one. Run **one**, and stop only your own by its recorded PID (`bash $T/qkill.sh`; `$T/bootser.sh` and `$T/bootinst.sh` record it in pixp-build/my-qemu.pid). Never `pkill`/`pgrep` QEMU by name. Yours uses VNC 127.0.0.1:5901, gdb 127.0.0.1:1235, pixp-build/mon.sock, pixp-build/ser.sock.
- `pkill -f PATTERN` also matches the shell running it if the pattern text appears in the same command line: write patterns with a bracket (`build-xporde[r]`) and never put the literal string elsewhere in that command.
- Report results as they are. If something is not verified, say so.

## The tools (all run from the mirror)

- `build/make-xplib.sh COMPONENT` builds one XP component (a directory with a `sources` file) for ARM. `ALLOW_UNRESOLVED=1` links anyway and lists what is missing; `IMPLIB=1` builds only its import library; `ONLY="a.c b.c"` compiles just those and shows their errors.
- `build/xpscan.sh NAME COMPONENT...` (tools/xpscan.pl) reads components and everything they link **without building**: writes obj/xp/scan/NAME/report.txt (ARM gaps, compiler problems, missing or generated sources and headers, libraries nothing builds), order.lst and edges.txt. About 5 minutes for 290 components. **Scan first, fix what it lists, then build**: do not find errors one build at a time.
- `build/build-xporder.sh NAME` builds a scan's components once each, in dependency order, three at a time (`CJ=2 JOBS=3`). Log: pixp-build/xpcd/report/NAME-build.log (`component<TAB>IMAGE|LIB|IMPLIB|NOLINK|FAIL<TAB>detail`). A full pass of 290 takes about 1 h 45 min: run it in the background. `DONE=oldlog` skips libraries already built, but only trust that when no header or builder rule changed since.
- `bash $T/port.sh TREE/PATH 'PERL-SUBSTITUTION'` makes or updates the port's version of a tree file as an ntdiff (the file is `\r\n`: write `\r?\n` in patterns). For a Windows 2000 file: copy it into ported/, then `perl tools/ntdiff.pl make $T/ntroot ported/PATH w2k/private/...`; for one of Server 2003, the same with `ws03/PATH`.
- `perl tools/xpimports.pl <mirror>/obj/xp/image a.dll b.exe` checks an image's imports against the exports of our images: run it on anything before putting it on the disk.
- `perl tools/xpcompare.pl -v <image dir> <CD files dir> name.dll` compares exports and imports with the CD's binary. `perl $T/imp.pl` and `$T/delay.pl` list a CD image's static and delay-loaded imports by name.
- `tools/xptlb.pl` takes a type library out of a CD image; make-xplib.sh uses it by itself when a resource script needs a `.tlb`.
- Serial console: `bash $T/bootser.sh` boots xp-inst.img with the serial port as console (`IMG=...` for another disk), then `perl tools/serialterm.pl screen|tail|key|wait /run/media/dani/BigDisk/pixp-build/ser ...`. Bug checks, the kernel's boot messages and the `SAC>` prompt (`t` lists processes, `d` dumps the kernel log) come out there. `bash $T/shot.sh NAME` takes a screenshot to pixp-build/shots. `$T/mods.gdb` lists loaded kernel modules through the gdb stub. `$T/instreg.sh FILE.reg -- SRC DEST...` merges registry keys into the installed SYSTEM hive (needs hivexregedit) and copies files.
- Kernel pieces use a different wrapper: `bash $T/allc.sh init/up` (see `$T/rebuild-up.sh` for kernel, HAL and loaders).

## State at hand-off (commit be91949)

The scan `guisetup` covers the GUI-setup and logon chain: 290 components. Its target list is the argument list of the last `build/xpscan.sh guisetup ...` run; reuse it and add to it:

`ds/security/gina/winlogon base/ntsetup/syssetup ds/security/gina/userenv/main ds/security/cryptoapi/pki/crypt32 ds/security/cryptoapi/ui/cryptui shell/shlwapi/dll shell/comctl32/v6/multilingual shell/shell32/winnt com/ole32/dll/daytona printscan/print/spooler/spoolss/client/daytona termsrv/winsta/client inetcore/wininet/dll base/pnp/setupapi/unicode base/subsys/sm/sfc/files/usa shell/lib/stock shell/lib/stock4 shell/lib/shguid shell/lib/ieguid net/winnet mergedcomponents/uuid ds/security/common/wxlpc/server ds/security/common/wxlpc/client printscan/print/spooler/spoolss/idl`

Link clean (0 unresolved): winlogon.exe, userenv, shlwapi, comctl32, setupapi, syssetup, crypt32, wininet, kernel32, user32, gdi32, advapi32, rpcrt4, sfc, cfgmgr32, ws2_32, winsta, mpr, winmm, profmap.

Still unresolved:
- **winspool.drv (1):** `ADsGetObject`: needs activeds' import library on its link (ds/adsi).
- **cryptui.dll (31):** imports of the certificate-services client. Build `IMPLIB=1 ds/security/services/ca/certcli` (the DLL itself is not needed), then relink.
- **shell32.dll (27):** 5 `ualstr*` (fixed in shell/published/inc/uastrfnc.h; rebuild shell/published/inc, then shell32's libraries); 4 DirectUI parser symbols (windows/advcore/duser/directui/engine/parser fails with "no source parse.cpp": the file comes from a parser generator, find its rule); 5 indexing-service imports (query.lib: check which `query.lib` the link found); GUIDs from libraries not built (DirectDraw, WIA, OLE DB, hlink): find the per-project GUID library of each, or accept them if only unused features need them.
- **ole32.dll (54):** not traced yet. Groups seen: `CRWLock`/`CMutexSem2`/`COleStaticMutexSem` (lock helpers), `InitializeCatalogIfNecessary`/`UninitializeCatalog`/`ComDllGetClassObject` (COM+ catalog), `wGUIDFromString`/`wStringFromGUID2`/`wCompareDllName`/`LoadSystemProc` (string and loader helpers), `CCOMSurrogate` statics, `IsInterfaceImplementedByProxy`, `CoGetIIDFromMarshaledInterface`, `GUID_FinalizerCID`. For each: grep the tree for the definition, see which library holds it, and why the scan did not link it.

Known failures that are **not real** (ignore): com/ole32/com/txf/callframe, ds/security/passport/passportmanager, admin/activec/designer/setup/vbsnapcleanup, shell/tools/packchk, base/win32/client, windows/core/ntgdi/client, windows/core/ntuser/client, printscan/print/spooler/spoolss/client (parents of real build directories or wrong guesses of the scanner). Real but off the path: ds/security/cryptoapi/pki/activex/xenroll, base/cluster/mgmt/cluscfg/uuid.

No image yet, needed for logon: lsass.exe (ds/security/base/lsa/server/dsexe), lsasrv.dll (.../server/dsdll, has 68 unresolved), services.exe (base/screg/sc/server), msv1_0.dll (ds/security/protocols/msv_sspi/dll), samsrv.dll (ds/ds/src/sam/server/dll), samlib.dll (ds/ds/src/sam/client), scecli.dll (ds/security/services/scerpc/client). msgina.dll exists with 15 unresolved. msvcrt.dll is PINT's NT 4.0 stand-in (pixp-build/xpcd/standin).

For the Welcome screen, none built: logonui.exe (shell/ext/logondui), shgina.dll (shell/ext/shgina), uxtheme.dll (shell/themes/uxtheme), duser.dll (windows/advcore/duser/engine/duser; only its import library exists), DirectUI (windows/advcore/duser/directui/engine/directuilib/gdi), gdiplus.dll if DirectUI or logonui import it, wlnotify.dll (mergedcomponents/wlnotify), shsvcs.dll (shell/services/dll). Luna's luna.msstyles is on the setup card from the CD (data).

## Plan for the night

1. **Finish the four DLLs above.** Then run `xpimports.pl` over every image of the chain; nothing may import a function we do not export.
2. **Scan the logon services** as a second scan (`build/xpscan.sh logon <the seven components above> ds/security/gina/msgina ds/security/gina/userinit mergedcomponents/wlnotify`), fix what the report lists, build with build-xporder.sh, then clear unresolved symbols the same way as for the ten.
3. **First boot of winlogon.** Copy the new images to xp-inst.img (system32; drivers go in system32/drivers) and boot with `$T/bootser.sh`. The installed system currently restarts GUI setup ("Setup is being restarted"). Two routes; try the first, fall back to the second:
   - let GUI setup run (winlogon starts `setup -newsetup`, which loads syssetup.dll); or
   - mark setup done in the SYSTEM hive (`HKLM\SYSTEM\Setup`: `SystemSetupInProgress`=0, `SetupType`=0, `CmdLine`="") with `$T/instreg.sh`, so winlogon goes straight to logon. Text setup has already created the SOFTWARE, SAM and SECURITY hives.
   Watch the serial console for a bug check, use `SAC> t` to see which processes exist, and the gdb stub for hangs. A process that exists but does nothing is usually a missing DLL or export: check with xpimports.pl before debugging further.
4. **Classic logon first, as a stepping stone:** winlogon → lsass and services start → msgina shows the logon dialog. Expect runtime bugs in the RPC layer: the ARM NDR port does not pass floating-point or 64-bit by-value arguments, and MIDL emits x86-style stack layouts. Suspect that first when a call across RPC returns garbage.
5. **The Welcome screen.** msgina decides between the friendly UI and the classic dialog and runs logonui.exe; winlogon's part is a set of calls into msgina's private ordinals that the Windows 2000 winlogon does not make. The CD binary's winlogon imports these from msgina by ordinal: ShellGetUserList (1), ShellIsFriendlyUIActive (2), ShellACPIPowerButtonPressed (3), ShellSwitchUser (4), ShellNotifyThemeUserChange (10), ShellStatusHostBegin (11), ShellStatusHostEnd (12), ShellIsSuspendAllowed (13), ShellIsSingleUserNoPassword (14), ShellSwitchWhenInteractiveReady (15), ShellStatusHostShuttingDown (18), ShellIsMultipleUsersEnabled (20), ShellReturnToWelcome (21), ShellStatusHostPowerEvent (22), ShellAcquireLogonMutex (24), ShellReleaseLogonMutex (25), ShellSignalShutdown (26), ShellStatusHostHide (27), ShellStatusHostShow (28). msgina's XP source (ds/security/gina/msgina) shows what each expects of its caller. Build logonui, shgina, uxtheme, duser and DirectUI; set `HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Winlogon\LogonType`=1; add the calls to winlogon where XP's makes them (status host at boot and shutdown first; a single-user Welcome screen does not need Fast User Switching, which also needs the Terminal Services session calls in winsta.dll and comes later). Full import and string listing of the CD's winlogon: pixp-build/xpcd/report/winlogon-xp-imports.txt.
6. Keep README.md's status section current, and write what you found in the memory directory when it will matter later. Send a screenshot (pixp-build/shots) at each milestone: winlogon running, logon dialog, Welcome screen.

## Things that cost time before

- Editing build/make-xplib.sh: its body is inside one single-quoted `docker ... -c '...'`, so **no apostrophes** anywhere in it, comments included. Check with `bash -n`. Use the Edit tool for anything with quotes or braces; scripted regex edits of that file and of tools/xpscan.pl failed repeatedly.
- A header under ported/public, ported/base/published or kernel/inc triggers a regeneration of generated headers on the next build. Never sync such a change while a build runs.
- Old compiler leniencies to port as they appear: member-function pointers without `&Class::`, missing `typename`, implicit `int`, a string literal glued to a macro (`"a"MACRO"b"`), `static operator new` outside a class, base classes without `public`, an undeclared type in a prototype (`LPSZ`, `PWND`).
- A platform switch with no ARM branch that ends in `#error`: add the ARM case (usually as x86 for 32-bit layout, as IA-64/AMD64 for "no x86 assembly").
- Two projects publishing a library of the same name (`unicode.lib`, `dload.lib`, `directui.lib`, `utils.lib`): check edges.txt to see which one the scanner chose.
- `find` on pixp-build/XPSP1 without a trailing slash returns nothing; `grep` treats some sources as binary (use `-a`).
