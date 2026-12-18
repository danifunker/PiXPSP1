# Build notes

What the build does that is easy to get wrong: its directory layout, its caches, its compiler flags, the rule that the repository holds patches only.

These notes were written while the work was done and are kept as they were, edited only to leave out the
build machine and its owner's working arrangements. Dates are those of the work. A path beginning `~/pixp-build`
is the build directory (`PIXP_BUILD`); `<archive disk>` is wherever large old images are kept.

## Build tree gotchas

*Mirror build tree traps: libs moved to lib.before-fe, header-pass triggers, images linked with unresolved symbols crash at load*

Things about the build mirror (the archive disk pixp-build/work/RASPI) that cost time on 2026-11-18:

- `obj/xp/lib.before-fe` holds the libraries from before the "Far East build" fix; `obj/xp/lib` was rebuilt
  from the guisetup scan only. Images older than that (user32, gdi32, imm32, kernel32...) may name libraries
  that now exist only in lib.before-fe (userrtl.lib, w32crtl.lib, conlibk.lib): rebuild the library's
  component, do not expect a relink to find it.
- An image linked with `ALLOW_UNRESOLVED=1` gets address 0 (the image base) for each unresolved symbol and
  usually dies in its DllMain (netapi32 wrote to its own PE header). Never put an image with a non-empty
  `.unresolved` on the test disk; `tools/xpimports.pl -s -r` lists what an image loads at start.
- `build/xpgen.sh` regenerates the public headers (taking the tree view down) when `build/nmk.awk`,
  `build/xpnmk.sh`, or anything under ported/public, ported/base/published, ported/windows, kernel/inc is
  newer than `obj/xp/gen/.stamp`. To change nmk.awk/xpnmk.sh while a build runs, keep the mirror file's mtime
  (`touch -r <mirror file> <repo file>` before rsync).
- `obj/` in the mirror is root-owned (written by the build containers); host-side generators must copy in
  through docker (see `build/make-xpduiparser.sh`).

More (2026-11-19):
- Perl one-liners: `s|...|...|` with `\|\|` inside inserts at the start of the file (five times now), and `^` needs `/m` under `-0`. Use `{}` delimiters or a script file fed by `sed -i "Nr file"`.
- An image that failed to link because a library was built later stays unlinked; sweep: unresolved names that some `obj/xp/lib/*.lib` now has (see GAPS.md "Images that failed to link").
- Bases come from `tools\coffbase.txt` (not `public\sdk\lib\amd64`). Nothing may overlap kernel32/user32/ntdll.
- A "System Error" box with squares for text: get the status with `scratch/he.gdb` (c0000135 = DLL missing, c0000269 = system DLL relocated).
- winlogon clears `SetupType` after each setup pass: re-merge the .reg before every setup-mode test boot.
- Never `sed -i "${n}s|...|"` with a line number from grep without checking it is not empty: an empty address rewrote every line of make-xplib.sh (2026-11-20; restored from git). Use the Edit tool for single-line changes to scripts.

Silent VC6-isms with today's compiler (found 2026-11-20 via mmc; no error, wrong code):
- `template<>` before an in-class member (comip.h `_com_ptr_t` copy ctor/assignment): the member is dropped, the implicit bitwise one is used. Fixed in ported comip.h; tree searched, no other case.
- `HashKey<ARG_KEY>(key)` / `DestructElements<TYPE>()` in afxtempl.h / mmctempl.h never pick a plain (non-template) overload: with pointer or integer keys the generic one is used silently. Fix at the overload (make it a `template<>` specialization), not in the map template (deduction drops the reference of ARG_KEY and breaks GUID keys).
- MIDL writes CR CR LF after a `\`-continued cpp_quote line: make-xplib.sh now normalises generated headers.
When an MFC/ATL program misbehaves without crashing, suspect these before the port's own code.

More (2026-11-23):
- `build/make-xplib.sh` and `build/make-xptxtsetup.sh` run their body as a single-quoted `docker ... -c '...'` script: an apostrophe in a new comment there (XP's, CD's) ends the script early, silently skips what follows. Write "of XP", "that of the CD"; check with `awk "/'/"` over the body.
- `pkill -f PATTERN` from a Bash call matches that call's own command line and kills it (exit 144): kill by pid.
- Host tools that are XP images (mofcomp + mofd + wbemcomn in obj/host, linked with tools/hostilk.c) run on the build's ARM Wine; Wine's ARM kernel32 lacks Interlocked* exports.
- C++ of today vs VC6/7 in WMI/TS code: missing `typename`, `&Class::Member` for member pointers, IDL `[in]` on C++ params, uninitialized globals in headers (no common data in C++), free `operator==` templates over nested types never deduce (make them friends), C++20-style ambiguous `==` (call the member).
- Images are linked `-force:multiple`: a duplicate symbol is only a warning (LNK4006 in `obj/xp/image/NAME.link.err`) and the FIRST definition met wins. wininet.dll (linked 2026-11-19, before "LINKLIBS first") had msvcrt's operator new/delete instead of its own LocalAlloc ones: cross-heap free, regsvr32 crashed in RtlAllocateHeap at a user's first logon. make-xplib.sh now relinks with the component's own first (`tools/xpownfirst.pl`, prints "its own before the C run-time"). An image older than a link-logic change can bind differently from one linked today: when an old image misbehaves, rebuild its component first and diff the maps. Quick scan: an image importing `??2@YAPAXI@Z` from msvcrt where the CD's image imports no operator new at all.
- `cond ? stringObject : L"..."` where the class has both a constructor from a string and an `operator LPCWSTR` and no copy constructor (CSRStr of System Restore): today's compiler builds a temporary object (shallow copy), whose destructor frees the member's buffer: double free, heap corruption found much later (rundll32 died in RtlpCoalesceFreeBlocks on OK of System Properties, 2026-11-23). The 2001 compiler converted to the pointer. Fix: cast the object `(LPCWSTR)`. Not swept across the tree; suspect it for any "RtlFreeHeap/Coalesce" crash at exit.
- Images linked before a make-xplib.sh fix can be hollow: mapistub.dll and netui2.dll of 2026-11-17 had no export table at all. A scan of obj/xp/image for DLLs with an empty export directory finds them (resource DLLs and display drivers are the legitimate ones).

## Build xp tooling

*build/build-xp.sh modes and the traps found on 2026-11-25 (variant directories, generated lists, held images)*

`build/build-xp.sh` (status, stale, list, gaps, unresolved, all, card) over `build/xp-components.lst` is the repeatable build the project owner made top priority on 2026-11-25. Traps found that day:

- Several directories of the XP tree make a file of one name (daytona / chicago / win95 / ansi / legacy / hydra). Never build a variant of another system: `tools/xpgapcomps.pl` chooses, and skips any file whose image in `obj/xp/image` is whole. The first `gaps` run built rpcrt4.dll from `chicago` and a failed `com/ole32/dll/chicago` build deleted ole32.dll.
- `SETUP-GAPS.txt` and `BUILD-STATUS.txt` are generated in the build tree (`pixp-build/work/RASPI`) and copied to the repository, never synced the other way.
- Plain files generated from `.ntdiff` (hal/halarm/*.c, boot/lib/arm/*.c, ported/...) are git-ignored and are NOT synced to the build tree: after editing one, update its `.ntdiff` (`perl tools/ntdiff.pl update <root> file.ntdiff`, root `pixp-build/nt40` for hal, boot, arcfw) or the build compiles the old source.
- `obj/xp/image` is root-owned (docker): write there through a container (`docker run -v ... debian:bookworm-slim`).
- Before a card build after any bulk build, compare the card's file list with the last good card's (dropped files = a clobbered image). Images newly made by `gaps` and not yet seen in an installation are new on the next card.
- To patch one file into a built card without rebuilding: `mcopy -o -i xp-setup-sd.img@@1M file ::arm/name` (text setup does not verify checksums).
- Component names must be in the tree's own case: a wrongly cased name (`DS/...`, `MultiMedia/...`) once created stray directories in `obj/xp/tree`, after which `xptree.sh` linked the port's files there and ds/multimedia/windows were built without the port's sources (2026-11-25, 16:36 to 22:20). `make-xplib.sh` now canonicalises the name; if a build says "no shutinit.idl" or misses a ported file, look for duplicate-case directories in the view.
- Files a component INF names itself (iis.inf: 85 IIS programs, IIS6.CAB content) are not in SETUP-GAPS.txt; `build/xp-iis-queue.lst` is the IIS queue.
- Testing a rebuilt system file on the installed disk: Windows File Protection restores a file replaced while the guest runs (over the share too). Shut the guest down and `mcopy` into `xp-inst.img@M` (system32 and dllcache).

**Why:** the project owner wants as many verified fixes as possible in each of the one or two installs a day, and said not to rush (2026-11-25): "It's okay if you are a little bit behind on the build."
**How to apply:** verify each change on the installed image first, hold the install start until verified fixes are on the card, and never let an unreviewed bulk build feed a card. See "full-installs-sparingly", "one-build-stream", "build-tree-gotchas".

- 2026-11-26: `base/win32/fusion/oleaut32/whistler` (a 13 KB forwarder oleaut32.dll) was in the list and replaced Wine's oleaut32.dll and its import library in the full rebuild; 32 images (shell32, shlwapi, userenv, advapi32...) then linked with unresolved names and the card build silently left them off ("not on the card (unresolved names)"). Removed from the list and barred in `tools/xpgapcomps.pl`. After any full rebuild: check Wine modules (`obj/xp/image/*.wine-files`) still have their sizes, run `build-xp.sh unresolved`, and diff the card list (sort with LC_ALL=C).
- Duplicate-case stray directories also occur below the top of the view (`FindFast`/`findfast`, `public/internal/PrintScan`); find them with a lower-cased `find -type d` over `obj/xp/tree`. List entries must use the tree's case (`printscan/...`, `.../ureg/src/usa`).
- 2026-11-26 additions (regression comparison and a build cache):
  - `build-xp.sh compare [OLD [NEW]]` / `tools/xpcardcmp.pl`: card vs the last good card, `pixp-build/xp-setup-sd.good.img.xz` (a symlink, currently run 41; move it by hand after an install is verified). Reports GONE / SHRUNK / EXPORTS / IMPORTS / MACHINE; `build-xp.sh card` runs it and exits 1 on regressions (`CARD_REGRESSIONS_OK=1` passes).
  - Cache in `make-xplib.sh` (`obj/xp/cache/*.stamp`, `libkey/`, per-component output in `cache/log/`): skips a component whose scripts, port files, project headers and named libraries are unchanged. `NOCACHE=1` forces; `PIXP_CACHE_SCRIPTS=0` leaves the scripts out of the key; `build-xp.sh prime` records an already-built tree without building; `unresolved` mode ignores the cache.
  - Image ownership (`obj/xp/cache/owner/<image>`): a component that would write another's image is refused (`TAKE=1` overrides). `ds/security/gina/sunlogon` (TARGETNAME winlogon, 7 KB) had replaced winlogon.exe.
  - `build-xplist.sh` now counts "LIB FAIL"/"LINK FAILED" as failure (five shell\lib libraries had failed with LNK1104 yet were logged OK).
  - In make-xplib.sh the host variable `W` is `pixp-build/work`; the build tree is `T` (`$W/RASPI`).

## Cxx eh flag

*C++ exception flag was missing from make-xplib.sh until 2026-11-25; how to test unwinding and inspect EH tables*

Until 2026-11-25 `build/make-xplib.sh` passed no C++ exception option to the compiler, so components with `USE_NATIVE_EH` were compiled with try/catch tables but **no unwind actions**: catches worked, destructors of unwound frames never ran (leaked memory/locks/COM state). It showed as setupqry.dll leaving setup's thread in the MTA, which made the ProfileItems (Start menu shortcuts) of six INFs fail with E_NOINTERFACE. Fixed: `-EHa` when `USE_NATIVE_EH` is defined (VC7's /GX also caught SEH in `catch (...)`).

Any image compiled before that date from C++ sources with USE_NATIVE_EH is suspect until rebuilt.

**How to apply:**
- Test of the port: `ported/sdktools/ehtest` (build `make-xplib.sh sdktools/ehtest`, run `C:\ehtest.exe` on the installed image; every line must end in "ok").
- To check an image offline: find FuncInfo (magic 0x19930522) and dump its unwind map; all-zero actions with maxState > 0 means it was built without unwind semantics (scratch tool `ehdump.pl EXE FUNCINFO-RVA` was in the session scratchpad; trivial to rewrite).
- msvcrt.dll on the card is XP's `base\crts` since 2026-11-28 (map `obj/xp/image/msvcrt.map`); its C++ frame handler is still PINT's (`ported/base/crts/crtw32/eh`, from `~/repos/PINT/crt/crtw32/eh`) and works. Cards before that date carry PINT's whole CRT (`xpcd/standin/msvcrt.dll`).
- gdb on QEMU: conditional hbreaks during a busy GUI setup crash gdb and leave the VM paused with stale breakpoints; detach cleanly (`target remote` + `detach`) to clear them. Prefer reproducing on the idle installed system.

See "build-xp-tooling", "build-tree-gotchas", "debug-facts-logon".

## Patches only repo

*The repo may hold no Microsoft (or other source-tree) file, only .ntdiff patches with source hashes; tools ntdiff.pl verify/stamp and srcaudit.pl; history purge pending*

The repository must contain ONLY patches over the source trees, never a file of them (user, 2026-12-16: "All Microsoft copyright files need to be removed from the repo, we need to ONLY handle patches", like PINT). This includes third-party tree files such as Digital's ARC kit sample (`arcdos.c` stays a patch, not a fork).

**Why:** the repo is public on GitHub; the trees are not redistributable.

**How to apply:**
- A new file taken from or modelled on a tree file goes in as `FILE.ntdiff` (`nd.sh new` / `ntdiff.pl make`), even if it is a verbatim copy. Each patch carries `#sha256` of its sources (written automatically); the project owner chose the hash in the patch header over a separate list, one hash (of the original file) only.
- Before committing new files: `perl tools/srcaudit.pl audit ~/pixp-build/scratch/a64/ntroot` must report 0 "SAME". The tree scan cache is `ntroot/.srcscan` (rescan only changed files).
- `perl tools/ntdiff.pl verify NTROOT arcfw boot drivers hal kernel ported` reports sources by tree in the order XP, 2003, 2000, NT4, VC6, ARC kit.
- Still open with the project owner (asked 2026-12-16): files written from binaries that carry a Microsoft copyright header (GDI+ `pdrivers`, version `.rc`, `mfc42*.def`); and purging history by rewrite + force-push, which the project owner approved once "all of the branches are merged" (other branches existed then: mesa-opengl, device-inf, device-inf-wip, apps64-ntgames-recipe). Do not force-push before that is confirmed.

## Bash rewrites nul

*The Bash tool rewrites ">nul" to ">/dev/null" in command text; write Windows scripts with the Write tool*

A Bash command that contains `>nul` (cmd.exe's null device) reaches the shell as `>/dev/null`, also inside quoted strings: a printf that wrote install.cmd on 2026-12-01 put `>/dev/null` into the script sent to the project owner, and a command typed into the QEMU guest through `cmds.sh` was changed the same way.

**Why:** the project owner got a broken install script and had to correct it by hand.

**How to apply:** write .cmd/.bat files and INF text that needs `nul` with the Write tool, not through Bash (printf, heredoc); for commands typed into the guest avoid `>nul`. Check a generated script with grep for `/dev/null` before sending it.
