# Sources and scope

Where code comes from when the Windows XP tree lacks it, in what order the other sources are tried, and what is deliberately left out.

These notes were written while the work was done and are kept as they were, edited only to leave out the
build machine and its owner's working arrangements. Dates are those of the work. A path beginning `~/pixp-build`
is the build directory (`PIXP_BUILD`); `<archive disk>` is wherever large old images are kept.

## Missing user mode sources

*XP SP1 tree lacks some user-mode sources (winlogon, RDP client, msvcrt build); where the port takes each from*

The XP SP1 source tree is missing several user-mode components the port needs; each comes from another tree as edit scripts (`*.ntdiff`), the way kernel files are borrowed:

- **winlogon.exe**: not in XP SP1 or Server 2003 (`ds\security\gina` has only a test stub, `sunlogon`). Ported from Windows 2000 (`w2k/private/windows/gina/winlogon`) into `ported/ds/security/gina/winlogon`. `shutinit.idl` (InitShutdown RPC interface, uuid 894de0c0-0d55-11d3-a322-00c04fa321a1) is in no tree and was rewritten from its generated header.
- **RDP client and drivers**: in the Server 2003 tree, see "win2k3-source".
- **msvcrt.dll**: since 2026-11-28 built from XP's `base\crts` (components in xp-components.lst; ARM pieces and the C++ frame handler from `~/repos/PINT/crt` as ntdiffs over the NT 4.0 tree, filtered with riscgate/msvcgate/armport/msc2 seds first). PINT's binary remains only as fallback in xpcd/standin; static libs (libc, libcmt, libcntpr) are still NT 4.0's.
- **dmio/dmload/dmboot** (dynamic disks, Veritas): no source anywhere; excluded on ARM.

**Why:** the project owner agreed to reverse-engineer/compare against the SP1 CD binaries for reference (`tools/xpcompare.pl` checks exports/imports of every built module against the CD), but CD code never ships on the card.
**How to apply:** before porting a missing component, check W2K and 2003 trees; compare the result with the CD binary's imports/exports.

Cross-tree scan (2026-11-18, `tools/xpfindsource.sh`, results in `pixp-build/xpcd/report/findsource/`):
- **MFC 4.0/4.2** (mfc42.dll, mfc42u.dll, mfc40.dll): NT 4.0 tree `private\sdktools\vctools\ntmfc\src42` (has mips/ppc/intel variants). XP and 2003 trees only have MFC headers/libs.
- **mswsock.dll, msafd.dll, rnr20.dll, msxml.dll**: Windows 2000 tree (`private\net\sockets\winsock2`, `private\inet\xml`).
- **rdpdd.dll, rdpcdd.sys, tsddd.dll, schannel.dll, WMDM**: Server 2003 tree.
- **winhlp32.exe, ntbackup.exe, crtdll.dll, ftsrch.dll**: NT 4.0 tree.
- In **no** tree: vbscript/jscript/wscript/cscript, Microsoft Agent, Windows Media Player and codecs, MDAC/Jet/ODBC, VB runtimes.
the project owner wants ALL missing setup files fixed (only 16-bit/DOS and 6to4 are agreed skips); audit in `pixp-build/xpcd/report/gap-audit.txt`.
the project owner tests on real **Pi 3B and 3A+** (no Pi 2): QEMU runs use `qemu-system-aarch64 -cpu cortex-a53,aarch64=off -M raspi3b`; the card needs `bcm2710-rpi-3-b.dtb` / `-3-a-plus.dtb` (download not yet approved as of this date).

Update 2026-11-18 (RE of the CD's winlogon.exe; full import/strings report at the archive disk `pixp-build/xpcd/report/winlogon-xp-imports.txt`): XP's winlogon differs from the W2K source we build in these ways — it imports 19 private msgina ordinals (Welcome screen / Fast User Switching), 19 winsta.dll calls (session awareness), authz.dll (secure RPC + audit), WPA activation (omitted on purpose, see "no-activation"), app-compat cache init, shutdown-reason tracking, System Restore hook, credential-manager cleanup, userenv #150-152 (foreground policy sync). It does NOT import certcli.dll: the W2K `autoenrl.c` is the source of our winlogon's 15 unresolved `CA*` symbols and can be dropped/stubbed instead of building certcli. Logon components with no image yet on that date: lsass.exe, services.exe, msv1_0, samsrv, samlib, netlogon, kerberos, schannel, scecli, wlnotify, rasapi32, iphlpapi, uxtheme, shsvcs, msoobe.

- **msxml.dll** (2026-11-20): from the Windows 2000 tree `private\inet\xml` (no MSXML source in XP or 2003), at `inetcore/xml` in the build; MMC console files need it. msxml2/msxml3 have no source anywhere.

## Wine last resort

*Wine only for gaps no Microsoft tree fills; check XP, 2003, W2K, NT4 first and say so*

On 2026-11-19 the project owner asked "are we using too much WINE code?? we should only be filling in the gaps we DON'T have in other sources like 2k3 and xp" (I had just built Wine's oleaut32 without first checking the Server 2003 and Windows 2000 trees).

**Why:** the port is meant to be Microsoft's own code wherever it exists; Wine ("wine-as-source") is a fallback, not a convenience.

**How to apply:** before taking any module from Wine, search all four trees (XP SP1, Server 2003 `src/nt5src`, Windows 2000, NT 4.0) for a source XP's images can actually use, and tell the project owner what each tree has. Prefer building from XP's own sources even when harder (msvcp60 was done that way). Record each Wine module and the reason in the README's Wine section. My interpretation: this applies to any third-party source, not only Wine.

## Wine as source

*User approved using Wine (LGPL) sources to fill components with no Microsoft source; where the tree is and what it covers*

On 2026-11-18 the project owner approved using Wine "wherever possible" to fill gaps in the XP ARM port where no Microsoft source tree has the component. Wine 9.0 source is unpacked at the archive disk `src/wine` (tarball in `src/wine-dl`, from dl.winehq.org). It is LGPL; like the other trees it is never committed, only port files/edit scripts are.

Matches for files with no other source (list in `pixp-build/xpcd/report/findsource/wine-match.txt`): jscript.dll, vbscript.dll, wscript.exe, cscript.exe, wshom.ocx, msscript.ocx, msxml3.dll, rsaenh.dll, dssenh.dll, cabinet.dll, msvcp60.dll, quartz.dll, qcap.dll, d3drm.dll, d3dxof.dll, usp10.dll, dispex.dll, stdole2.tlb and others (38). Nothing usable for msvbvm50/60.

**Why:** script engines are used by XP setup's OOBE (msoobe is HTML + JScript) and registered by syssetup.inf; crypto providers and cabinet.dll have no MS source.
**How to apply:** prefer Microsoft trees (XP, then 2003, 2000, NT4) when they have the source; use Wine only for what they lack; build with the same MSVC ARM toolchain as same-export replacements and check exports with `tools/xpcompare.pl`. See "missing-user-mode-sources", "deferred-components".

Update 2026-11-18: the project owner asked for the used Wine files to be committed to the repo with proper licensing. They now live in `third_party/wine` (Wine 11.0 subset, LICENSE/COPYING.LIB/AUTHORS, README with notices, `patches/` for our changes, `MODULES` list). `build/make-winelib.sh` builds from there by default; `build/get-wine.sh` + `tools/wine-vendor.sh` refresh it from the full release at the archive disk `src/wine`. This is an agreed exception to the "never commit source trees" rule. Shims for missing newer APIs go in `tools/wine/winecompat.c`, not into Wine files.

Working with the vendored copy (learned 2026-12-17):
- A change to a Wine module is made twice: in `third_party/wine/dlls/...` (what vendored builds compile) and as a
  patch in `third_party/wine/patches` (paths `a/dlls/...`, applied in alphabetical order to the whole tree by
  `make-winelib.sh` with WINE= and by `tools/wine-vendor.sh`). A hand edit without its patch is lost at the next
  vendoring; check with: copy the modules from the Wine tree, apply all patches, `cmp` against third_party.
- `tools/wine-vendor.sh DEST` rebuilds every module of MODULES from the whole tree and writes the images into the
  build tree's obj even when DEST is a scratch directory: a module that fails to link leaves a 0-byte DLL there
  (usp10.dll on 2026-12-17). Rebuild from the vendored copy afterwards; usp10 is `dlls/usp10 dlls/gdi32/uniscribe`,
  msxml3 is `dlls/msxml3 libs/xml2 libs/xslt`, rsaenh `dlls/rsaenh libs/tomcrypt` (the lines of MODULES).
- A module not yet vendored builds only with `. build/local.conf; WINE=$WINE bash make-winelib.sh dlls/NAME`.

## Box64 as source

*Box64 (MIT) approved 2026-12-10 as a source for the ARM64 port's x86 processor (its WoW64 DLL, wowbox64.dll)*

the project owner approved Box64 as a source on 2026-12-10 ("Yes, try Box64"), in answer to my question whether to add it and try its WoW64 processor DLL on ARM64.

**Why:** Box86 of the 32-bit port ("x86-emulation-optional") runs on a 32-bit ARM host only. Wine's WoW64 keeps the x86 processor in a separate DLL behind the BTCpu* interface, and Box64 builds such a DLL (wowbox64.dll, CMake option WOW64) for ARM64.

**How to apply:** Use it as the x86 processor behind the port's own WOW64 layer (XP's base\wow64, not Wine's wow64.dll); design notes are in GAPS.md ("How Wine does it"). FEX-Emu was mentioned as the alternative but is not approved. Not started as of 2026-12-10. My reading: the approval covers Box64 for this purpose, not other new third-party sources.

## Ffmpeg as source

*User approved FFmpeg (LGPL build) for media decoders no Microsoft tree has; source at pixp-src/ffmpeg*

the project owner approved downloading and using FFmpeg for codecs (2026-11-30: asked "can we pull codecs from vlc??", I proposed FFmpeg directly since VLC's decoders are libavcodec, they answered "Yes" to an LGPL build starting with MPEG-1/2 video and MP2/MP3 audio).

**Why:** XP's MPEG decoders (`filters\mpeg1\codec`), Media Player 6.4/8 and most codecs exist only as x86 binaries; no source tree has them.

**How to apply:** FFmpeg 4.4.5 source is at `~/pixp-src/ffmpeg` (tarball + sha256 in `pixp-src/ffmpeg-dl`); a host build for making test clips is `pixp-build/ffmpeg-host/ffmpeg`; test media in `pixp-build/scratch/media`. Keep to the LGPL configuration (no GPL parts), vendor the built subset under `third_party/ffmpeg` with its licence, as Wine is. Adding further decoders from it is within this approval; other outside downloads still need asking. See "wine-as-source", "wine-last-resort".

## Win2k3 source

*Server 2003 (3790) source tree location and what it does/doesn't cover for PiXPSP1*

Windows Server 2003 (build 3790) source is extracted at the archive disk `src/nt5src/Source/Win2K3/NT`.

It has no Alpha at all (no ke/rtl/kd64 alpha, no 32-bit RISC boot code), and lacks ex\exinit.c, ex\systime.c and hivesys.inx just like XP SP1 — so it fills none of the port's gaps. Useful as a second reference: storage drivers (drivers/storage/newft = ftdisk, drivers/filters/mountmgr, scsiport), fuller AMD64 code, later bug fixes. XP SP1 stays the build's tree. Related: "alpha-nt5-reference".

Correction (2026-11-18): it does fill some user-mode gaps. The XP SP1 tree has no Remote Desktop client or RDP drivers; the 2003 tree has them: `termsrv\newclient` (mstsc = clshell, mstscax, client rdpdr; each with `win32` and `wince` builds), `termsrv\rdpclip`, `rdpsnd`, and `termsrv\drivers\rdp` (rdpwd, rdpdd, tsddd). the project owner wants the RDP client included in the port. Related: "missing-user-mode-sources".

## Mfc source vc6

*MFC 4.2 library source comes from the owner's Visual C++ 6.0 ISO on the archive disk; extracted to pixp-build/vc6*

MFC 4.2 source (what XP's mmc, mspaint, wordpad, mshearts, magnify, ntbackup are written against; the XP tree has only its headers, `public\sdk\inc\mfc42`) is on the owner's own media: `<archive disk>/nt4work/compilers/msvc60pro_en-us_alpha.iso`, `VC98/MFC/SRC` (245 .cpp, an ALPHA directory of per-processor code). Extracted 2026-11-19 to `pixp-build/work/vc6/VC98/{MFC,ATL}` (build/get-mfc.sh; /work/vc6 in the build containers; `scratch/ntroot/vc6` for port.sh).

the project owner had suggested tracking down Visual Studio .NET 2003 for it (2026-11-19); that was not needed and nothing was downloaded. Like the CD files and source trees, it is never committed: ARM changes go in as edit scripts. Also there: `msvc-4.1-ppc.iso`.

## Alpha nt5 reference

*The Windows 2000 RC2 Alpha binaries, and what they are good for in PiXPSP1*

Windows 2000 Alpha betas (5.00.2128.1 RC2 and 5.00.2072.1) exist as betas; an installed RC2 AlphaStation disk image is at hand too. RC2's ALPHA directory is extracted to the archive disk `pixp-build/alpha/rc2/ALPHA`.

RC2's osloader.exe kept its COFF symbol table (`tools/coffsyms.pl` → osloader.syms, ~1,091 functions): the model for the ARM NT 5 ARC osloader. The HALs model halarm.dll's NT 5 interface; the kernels have no symbols. Reference only, never shipped (see "reverse-engineering-ok").

## Reverse engineering ok

*User allows reverse engineering and patching the XP CD's binaries where the source trees lack something*

On PiXPSP1 the project owner said to feel free to reverse engineer whatever is needed (e.g. NT 5 boot loader pieces) and that patching the CD's original binaries, even post-compiled, is acceptable when it gets things going.

**Why:** the leaked trees have gaps (no 32-bit Alpha loader, x86-only libraries); RE and binary patches fill them faster than guessing.
**How to apply:** the CD's code is x86 and can't run on the Pi, so use it as RE reference and lift/patch its data (resources, dialogs, strings, bitmaps, NLS, fonts) where the tree lacks something. This supersedes the README's earlier "data only, never its code" stance; update the README's CD section when this is first used.

## Deferred components

*Which XP components the project owner agreed to skip or defer in the ARM port, and the plan for VB runtimes*

Decisions by the project owner on components with no usable source (as of 2026-11-18):

- **Skipped:** 16-bit/DOS support (NTVDM, WOW, DOS and Win16 files) and 6to4svc.dll. Made x86-only in the ARM layout.
- **Deferred ("skip for now"):** Windows Media Player with its codecs, and MDAC/Jet/ODBC. Leave marked do-not-copy; show as deferred in the gap audit, not as open work.
- **VB runtimes (msvbvm50/60):** no longer to be reimplemented (decided 2026-12-03): they run as the CD's x86 files under arm!32, see "x86-emulation-optional".
- **Skipped (2026-11-23):** HyperTerminal, Phone Dialer, Chat (communic.inf); Spider (games.inf, no source anywhere) is a "nice to have", not now. Terminal Services and the whole of WMI are important.
- Everything else missing is to be fixed, see "missing-user-mode-sources".

**Why:** no source in any tree we have for these; none is on the logon/desktop path.
**How to apply:** don't spend build time on these groups until the project owner reopens them; don't list them as failures.

Update 2026-11-28 (user): optical drives and IEEE 1394 are **out for good** (no such hardware). Bluetooth is **deferred**. Video playback (DirectShow/quartz) is to be done **together with DirectX**, as one item. Order of work the project owner set that day: power (shutdown done; idle loop/WFE next), then sound (WDM audio stack), with NTFS taken as a quick completion win. USB for extra devices: keep `bcmusb.sys` as it is and extend it to serve XP's client drivers (usbstor etc.) rather than replacing it with usbport; the project owner rated this "may not be important".

## Gui setup components

*What XP's GUI setup should really install on ARM vs leave out; SkipMissingFiles only for QEMU traces*

User decisions on 2026-11-22 while tracing XP's own GUI setup (setup -newsetup):

- "let's not skip too much stuff, check with me if it's something we need for the syssetup.inf": ask
  before dropping a component from what setup installs.
- **Build** so setup installs them for real: Help and Support (pchealth.inf), Internet Explorer's
  iexplore.exe and editors (ie.inf), Task Scheduler (mstask), msinfo32, troubleshooters (tshoot), System
  Restore (sr.inf).
- **Bring back for ARM** (x86-only lines of syssetup.inx/layout.inx): OOBE (msoobe; activation stays off,
  see "no-activation"), Compressed Folders (zipfldr: no source anywhere, reconstruct from the CD binary),
  the DirectInput game controller maps (dimaps data files).
- Not chosen (left out, logged in GAPS.md): Outlook Express and the Address Book; the Internet
  Connection Wizard and Flash (user: less important than IE, Flash discontinued); BITS (qmgr: mostly for
  Windows Update, see "no-windows-update"); no source and not wanted reconstructed: VML (vgx),
  Search Assistant (srchui), the Office text converter (msconv97); MDAC and WMP stay
  deferred ("deferred-components"); 16-bit stays skipped.
- `SkipMissingFiles` (winnt.sif / $winnt$.inf) is for the QEMU trace runs only, never on the card built
  for the project owner; report every file it skipped.

- Later the same day (2026-11-22): also left out on ARM: SMTP (ims), Wireless Zero Configuration and NDISUIO (wireless via firmware), and WIA / imaging (the project owner: "nobody will be using xp as a daily driver"); sti.dll and sti_ci.dll stay built.

## No windows update

*Windows Update and Automatic Updates are excluded from the port entirely*

the project owner said on 2026-11-22: "we don't need wuaucpl, we're not going to be doing windows update at all,
we should exclude all of that."

**Why:** the port will never use Windows Update; its components are dead weight.

**How to apply:** do not build or ship wuaucpl.cpl (Automatic Updates), the Automatic Updates service
(wuauserv / wuauclt), wupdmgr.exe (the Windows Update shortcut) or the rest of Windows Update; leave
them out of the setup card and the Start menu, and list them in GAPS.md as excluded on purpose (not as
missing). See "no-standins-gaps-file".

2026-11-26, the project owner again: "We should exclude the entire windows update subsystem." All of `enduser/windows.com` is off `build/xp-components.lst` and barred in `tools/xpgapcomps.pl` (`$never`), after a full rebuild had put `wupdmgr.exe` on the card. Never add those components back; check a new card for `wu*`, `cdm.dll`, `iuctl`, `iuengine`, `au.inf`.

## No netware no tecra

*NetWare support and the Toshiba Tecra 750 camera driver are excluded from the build on both ports (decided 2026-12-11)*

On 2026-12-11 the project owner said: "we can exclude Netware support as well as the toshiba laptop driver, can you exclude that from the build entirely?"

Done in commit 7cf4348: components out of `build/xp-components.lst`, files out of layout.inf/txtsetup.sif and the ADSI provider classes out of the hives (`build/make-xptxtsetup.sh`), names in `build/card-expected-gone.lst`. Covers nwapi32/nwapi16/nwc.cpl/nwcfg/nwevent/perfnw, adsnw.dll, adsnds.dll (NDS provider: my reading of "NetWare support"), nwdoc help, tsbvcap.sys/inf.

Still built (my choice, told to the project owner): the IPX routing pieces (nwlnkflt/nwlnkfwd, rtipxmib, ipxmontr, ipxpromn) and the nwclicfg/nwlnkcfg libraries that netcfgx.dll links.

**How to apply:** do not re-add these or spend time porting them; treat related missing files as expected. See "deferred-components".

## Tcpip tools bsd lineage

*TCP/IP command-line tools — keep the port's own; no rcp/rsh; consult BSD source when ftp/nslookup/finger misbehave*

Decided by the project owner on 2026-11-20: keep the from-scratch route, arp, hostname, nslookup, ftp, finger, tftp (ported/net/tcpip/commands/*) and make them work; do **not** add rcp or rsh ("I don't want rcp and rsh in Windows"). rexec was not asked for either.

XP's ftp, nslookup (`nslookup.c 5.39 (Berkeley) 6/24/90`), finger, rcp, rsh carry Regents-of-California notices (checked in the CD binaries); route, arp, hostname, tftp, ipconfig, ping, tracert, netstat do not, and the tcpip.sys driver source has none.

**How to apply:** if ftp, nslookup or finger show a problem, check the 4.3BSD-Reno / 4.4BSD-Lite source of the same program for how it behaves before guessing (user: "if we do have issues ... with any of the things that were from BSD we should check that source"). Importing BSD code wholesale was considered and not chosen.
