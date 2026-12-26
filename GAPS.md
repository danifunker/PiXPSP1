# Gaps: what the port skips or does differently from Windows XP SP1

Features left out, behaviour that differs from the XP binary, and things not verified against it. Each entry
says where it is and what would close it. (`SETUP-GAPS.txt` is something else: the generated list of files text
setup would copy that are not built yet.)

## State of 2026-11-25 (read this first)

The entries below this section are the record, oldest first within each part, and some describe states
that later entries changed. This section is the list of what is open now, checked that day; where it and an
older entry disagree, it is right. What is and is not built is not kept here by hand any more:
`BUILD-STATUS.txt` (`build/build-xp.sh status`) lists each component of `build/xp-components.lst` with
what it made, and the files setup copies that nothing makes yet.

**The build.** One list (`build/xp-components.lst`, 2090 components) and one command
(`build/build-xp.sh`: `status`, `stale`, `list`, `gaps`, `unresolved`, `all`, `card`). Not yet done with it: a build of
everything from nothing (`all`, many hours: images linked before a fix of the build scripts can still be
stale, as mapistub.dll, netui2.dll and main.cpl were); `gaps` to its end (running since 2026-11-25 12:04) over the 305 components that would make as many of the
660 files setup copies and the port lacks (316 more have no component in any tree); `unresolved` over the
images linked with names missing. (The count of 1190 missing files given before was of a SETUP-GAPS.txt a week
old: the copy of the repository to the build tree put it back over the one each card build makes. It is
now copied the other way.)

*The first run of `gaps` did harm, undone the same day* (2026-11-25). The list of components had been made
from the directories of libraries, so it lacked the 440 components that make an image and no library (cmd,
setupapi, rpcrt4, services ...): `gaps` took them for missing and built them again, and of several
directories that make a file of one name it took the first: rpcrt4.dll from `chicago` (Windows 95),
msi.dll from `legacy`, and a failed build of `com/ole32/dll/chicago` removed ole32.dll. A card built from
that tree lacked ole32.dll, msi.dll, adsldpc.dll, regsvc.dll and vssapi.dll; it was not used. The image
directory was put back from the files of the card of 10:16 (64 files), the 76 files that run had newly
made set aside (`obj/xp/image-held`), the list made again from the component of every whole image, and the
choice of a component for a missing file given to `tools/xpgapcomps.pl`: never for a file whose image is
whole, never a directory of another system (chicago, win95, win9x, ansi, nt4, wow6432, win2k, memphis,
legacy), and where two are left a person chooses (11 files, named in `obj/xp/build-xp-gaps.skipped`).
The sums of all images before the second run are in `pixp-build/image-sums.before-gaps2.txt`. What a
`gaps` run newly makes goes on the next card and is new there: to be looked at in that installation. The parts
that are not components of the XP tree (the firmware, the HAL, the drivers of the Pi, Wine's modules, the
host tools) are still built by their own scripts, in no list.

**Setup, open.**
- *A Pi 3A+ does not finish GUI setup with the cards of 2026-11-24/25.* Run 34: stop one minute in, the
  first form of the session space change of the kernel; taken back, setup ran to "Saving settings" and
  ended in a stop 0xD1 in the kernel's wait code, not explained. The change is reworked (tables of each
  session, the same as before with one session); *not yet on a Pi*.
- *The DLL cache*: filled in run 40 (below); 34 files not copied, 33 of them answered in the tool.
- *ProfileItems of the component INFs*: cause found in run 40 (below: C++ exceptions and destructors).
- *The PiNT groups, the volume grown to the card*: seen in run 40. *NetBT 4311 at the start of GUI setup*: still
  there in run 40.
- *The stop of setup at its last restart on a Pi* (run 31 card) and the cross-linked files after it: never
  seen again, not explained.
- setuperr.log of a clean run in QEMU: 94 entries, nearly all DLLs setup registers and nothing builds.

**Run 40** (2026-11-25, 12:00â13:26, QEMU, the card grown to 8 GB at its first start; card
`xp-setup-sd.run40.img.xz`, the installed disk `xp-inst.run40.img`). XP's own setup from text mode to the
first desktop with no box, on the kernel with the session tables of each session, the new loaders, HAL and
time service. Seen in it:
- the volume grown by the firmware (4095 MB to 8191 MB), text setup and XP content with it;
- the PiNT groups made by setup's RunOnce command: 21 shortcuts in PiNT Apps, 13 in PiNT Games;
- the DLL cache filled for the first time in QEMU, in two to three minutes: 973 files, 34 "could not be
  copied" (a Pi had about a thousand with XP's list). 33 of the 34 were entries kept by the name of the
  target where the name of the source decides (the xpsp1res.dll of 32 languages, scripto.dll of inetsrv):
  `tools/xpsfclist.pl` now takes the source name where an entry has one. Left: `system\mmtask.tsk`;
- the clock right at the first desktop (the time service asked at its start);
- setuperr.log: 95 entries, as before (DLLs setup registers and nothing builds, and the six INFs below);
- *still there*: NetBT 4311 with status C0000034 as the first entry of the system log (the start of GUI
  setup, before the network is installed): the place of NetBT in the driver order was not the cause.
  Not looked at further yet.

*setuperr.log of run 40, by cause* (95 entries; none shows a box):
- 85 are "Setup could not register the OLE Control":
  - 49 files that are not there and have no source in any tree (LoadLibrary 126): Microsoft Agent (agentctl,
    agentdp2, agentdpv, agentmpx, agentpsh, agentsr, agtintl, mslwvtts), DirectShow and Windows Media
    (quartz, qcap, qdv, qdvd, acelpdec.ax, mpg2splt.ax, mpg4ds32.ax, msadds32.ax, asfsipc, dxmasf, drmclien,
    drmstor, encdec), DirectPlay Voice (dpvacm, dpvoice, dpvvox), MDAC and Jet (msjet40, msjtes40, msorcl32,
    msrd3x40, odbcconf: left out by the user), the Visual Basic run-times (msvbvm50, msvbvm60: to be written),
    Windows Script (scrobj, scrrun, wshcon, wshext, wshom.ocx, dispex, msscript.ocx), Removable Storage
    (ntmsevt, ntmsmgr, rsmps, rsmsink, rsmui), smart card and DSS providers (sccbase, dssenh), COM+ (txflog),
    imapi.exe, csseqchk, plugin.ocx;
  - 17 that are not there and have a component to build (`build-xp.sh gaps` tries them): asctrls.ocx,
    compatui, devenum, diactfrm, dxmrtp, dxtmsft, dxtrans, gpkcsp, h323msp, qasf, rsfsaps, rsnotify.exe,
    scardssp, slbcsp, slbiop, tdc.ocx, tlntsvr.exe;
  - 5 built since that card (the gaps run of the same day): capesnpn, ddrawex, dsdmo, dx8vb, iuctl;
  - 4 that text setup does not copy (they come from a cabinet or another INF): cmdevtgprov, inetcfg,
    msjetoledb40, wmmfilt (Movie Maker);
  - 10 that are there and fail: amstream, mstime, shmedia, vbisurf.ax (126: a DLL each imports is missing);
    activeds, qedit, g711codc.ax (0x80040154: a class each needs is not registered, quartz for two of them);
    eventcls, swprv (DllInstall 0x8000FFFF: COM+ events, not there); hlink (no DllRegisterServer: 127).
- 4 of setupqry.dll (Indexing Service: error 126 registering its DLLs, then "caught an exception"): the
  throw that left COM initialized, above.
- 5 "unable to process ... DefaultInstall" of dfrg.inf, msinfo32.inf, sr.inf, shell.inf, shl_img.inf (and
  ie.inf in setupapi.log): the shortcuts, above.
- 1 of System File Protection: w32time.dll "not signed properly" (no file of the port is signed; it was the
  one file changed on the card after the list was made).

*After run 40, toward fewer entries* (2026-11-25): `build-xp.sh unresolved`, run for the first time, took the
images linked with names missing from 100 to 84 (it builds the libraries each wanted). ddraw.dll stays
without its exports: its emulation layer, `ddhel`, is in no tree (XP and Server 2003 name
`dxg\dd\ddraw\ddhel` and do not have it), so amstream, mstime and vbisurf.ax keep failing to load until it
is written or taken from Wine. The eight components of Indexing Service that stopped at one line
(`static operator delete` of ciexcpt.hxx) have it changed. Two libraries of the network configuration
no longer compiled because the build put the wrong precompiled header first (the one the makefile names
by path; XP compiles it by name along the include path): corrected in make-xplib.sh.

*The stops 0xD1 of a Pi 3A+* (two: 0x16 read in KiWaitTest on the run37-oldtb card; 0x4 written in
KiFindReadyThread+0xEC on the run 40 card, "after the network settings"; none in QEMU). Both are lists of the
dispatcher holding a null link: a thread in a ready or wait list that should not be there. One cause found
by reading (2026-11-25): the idle loop of ARM (`kernel/ke/arm/armstart.asm`) cleared the next thread of
its processor before it set the current thread, the reverse of KiIdleLoop of x86, whose comment says why
the order matters: other processors read the two fields under the dispatcher lock, which the idle loop
does not hold. Now in the order of x86, with a barrier between the stores. *Not yet on a Pi*, and not
proven to be the cause of both stops: only the hardware can say.

*A Pi 3A+ stopped dead in GUI setup with that kernel* ("Installing devices", 35 minutes left; the run 34 card
had stopped at 39). A second fault of the same kind, found by reading: an idle processor waits for an
event (HalProcessorIdle, WFE) and counts on every release of a spin lock to signal one; the queued spin
locks (`kernel/ke/arm/queuelock.c`, of AMD64) did not, and XP's dispatcher database lock is one (in the
NT 4.0 port it was a plain lock). A thread readied for a sleeping processor was not woken for. QEMU
returns from WFE at once, so it cannot stop there. The release now signals. *Not yet on a Pi.*

*Repairing an installation from the card does not work* (a Pi, 2026-11-25: text setup found the
installation an interrupted GUI setup had left and offered to repair it): "the following value in the
.SIF file used by Setup is corrupted or missing: ... winhelp.exe". The card's TXTSETUP.SIF has the files
the port lacks taken out of [SourceDisksFiles] only; the sections an upgrade or repair reads still name
them. A new installation does not read those. Open. Also seen there: an interrupted GUI setup did not
start again by itself (a black screen).

*The review of the kernel and the HAL* (2026-11-25, another session, by reading against XP's x86, AMD64
and IA64 code: `REVIEW-KERNEL-HAL.md`). It judged the two fixes above correct and neither likely to be
the cause of what the Pi showed (AMD64 clears the next thread first too; a sleeping processor is woken by
its clock tick), and found five faults, all checked in the source and fixed the same evening: A1, a packet
to more than one processor was never waited for (the packet barrier of xipi.c was never set); A2, the
interprocessor interrupt was acknowledged with no barrier before the requests were read; A3, no barrier
between blocking a thread from idle swap and readying it; A4, the DPC interrupt request was left set with
an empty list; A5, `callout.asm` read the current thread through the PCR with interrupts enabled (a thread
could be given another thread's kernel stack on every callback of win32k: the best fit for both stops).
The kernel and HAL with them start the first boot of run 42 in QEMU. *Not yet on a Pi.* Then B1 (the wrap lock is
taken for every new process id, so none is handed out while a rollover is being synchronized) and B3 (the
instruction cache is purged with the broadcast forms, ICIALLUIS and BPIALLIS). B2 (interrupt and TB miss
paths do not save d0-d7 and d16-d31) was checked against the images of that evening by disassembly: no
function of the kernel on those paths, of the HAL or of the drivers of the Pi uses them (eight functions
of the kernel do, none at interrupt level), and the exit of an interrupt saves them before it lets
another thread run: latent, to be checked again whenever those images are built. Not done: B4 to B9, and
the files the review lists as unread.

*NetBT 4311, the cause* (found after run 40): the hive of ARM still seeds IPSec, TCP/IP and NetBT as
system start drivers (from before the network was installed by setup), in the group PNP_TDI, and gave none
of them a Tag: untagged drivers of a group load in the order of their names, NetBT before Tcpip, and NetBT
cannot open \Device\Tcp (status C0000034). XP's own hive has no such services at that start (only its
remote boot section, which gives them the tags 1, 2, 3). The three now have those tags. *To see in the
next installation.* The seeded stack as a whole (352 lines of the hive: TCP/IP, Winsock, DHCP, the Server
and Workstation) is older than the installation of the network by setup and probably no longer needed;
not taken out without an installation to try it in.

*The shortcuts of six component INFs, and what is behind them: C++ exceptions do not run destructors.*
In run 40 the call that fails was caught: CoCreateInstance of the shell's shortcut object returns
E_NOINTERFACE (0x80004002) on the thread of setup that installs the component INFs: the thread is in the
multithreaded apartment, the object is of an apartment, and its interface is marshaled by actxprxy.dll,
which is not registered at that point of setup (on the finished system the same creation from a
multithreaded thread works). The thread is left multithreaded by setupqry.dll (Indexing Service): its
OC_CLEANUP runs on that thread, initializes COM with an object whose destructor uninitializes it (`XCom`),
then throws because IIS is not there. The catch runs, the destructor does not. `ported/sdktools/ehtest`
(a test of the port) shows it for any program: a C++ exception is caught, in the same function, two calls
up, or thrown again from catch (...), and in none of the three are the destructors of the objects of the
frames left run. The cause is in the build, not in the run-time: `build/make-xplib.sh` gave the compiler no C++ exception
option at all, whatever the sources asked (USE_NATIVE_EH, /GX of i386mk.inc). The compiler then still makes
the tables of try and catch, and no unwind action: every destructor an exception should have run was
skipped, in every C++ component of the XP tree built so far that asks for native exceptions. Fixed the
same day (-EHa where USE_NATIVE_EH is defined; the test then passes on the installation of run 40: all
destructors run, and a __finally of C as before). *What is left*: every component whose sources define
USE_NATIVE_EH is to be compiled again and what links their libraries linked again (the list is being made
from the sources; `build-xp.sh list`), then seen in an installation: the six INFs should then make their
shortcuts with no change to setup, and other faults that came from skipped destructors (memory, locks,
COM left initialized) go with it.

**After setup, open.**
- *Remote Desktop* works in QEMU (logon with the client's name and password, the desktop, reconnecting,
  logoff, shutdown). Not as XP Professional: a user at the console who connects as himself has two
  sessions (no hand-over of the console session), and the Welcome screen does not show a remote user.
  Nothing of it on a Pi yet.
- *SMB* works in QEMU (2026-11-25, the installation of run 36, from the host with curl): with the simple file
  sharing of a new XP (ForceGuest 1, Guest off) a logon over the network is refused, as on XP; with
  ForceGuest 0 an administrator reads C$ (8 MB read back identical to the image built) and writes to it
  (3 MB written and read back identical). Nothing on a Pi yet; no connection from this system to another
  server tried (`net use`).
- *OOBE* is not run: `msobmain.cpp` is in no tree and is to be written; no account but Administrator is
  made by setup.
- Reported from a Pi on 2026-11-21 and not there in QEMU on 2026-11-25 (the installation of run 36):
  *unknown devices in Device Manager* (none): of the hardware, to be asked again on a Pi (Internet time: the
  next entry). *The network icon of the tray*: XP shows
  none unless the connection is set to show it; not a fault unless it is set and absent. *The fourth
  processor of a Pi 3B*: not looked at.
- *Errors in the system log of the installation of run 36* (read 2026-11-25, none shows a box): Srv 2019
  twice in one session ("unable to allocate from the system nonpaged pool": an allocation of the server
  above 8 KB failed, with 126 of 128 MB of the pool free) and Browser 8007 with error 1130 before them, cause
  not found, not seen in the sessions after; Ftdisk 49 at one start (the paging file could not be set up
  for a crash dump). To look for after the next installation, the first with a connection to a share.
- *The clock of a Pi* (reported 2026-11-21 as "Internet time"): the time service asked its server once and
  then not for a week, counted on a clock that begins at 08:00 at every start (no clock chip), so from the
  second start on the time was never set. Seen in QEMU with the log of the service; w32time now asks at
  every start on ARM (`ntpprov.cpp`), seen to set the clock on the installation of run 36. Still open: the
  time between the start and the answer is the day the firmware was built, at 08:00 by the zone (nothing keeps the time of
  the last shutdown), and without a network it stays so.
- *Services that do not start*: WebClient (no mrxdav.sys), IPSEC Services (starts since 2026-11-30, without IKE: see there), Error
  Reporting (ersvc.dll not built). `nbtstat.exe` and `netsh.exe` are not built.
- *WordPad's five text converters* are not built (no source in any tree): a .doc or .wri does not open.
- *TLS 1.1/1.2 and elliptic curve certificates* are not there (schannel speaks SSL 3.0 and TLS 1.0), so most
  sites refuse a connection whatever the roots; the roots themselves are current (Mozilla's, below).
- *MFC's own strings* (mfc42.dll, mfc42u.dll: "Failed to create empty document" and the rest) are missing
  from the port's build of MFC: an MFC program that reports such an error shows an empty box.
- *Not Microsoft's code*: msvcrt.dll (the C run-time of the NT 4.0 port), oleaut32, msxml3/msxml2, usp10
  (Wine's), winlogon (Windows 2000's source with XP's behaviour written in). COM+ is built in part (comsvcs.dll,
  es.dll, colbact.dll; clbcatq.dll is not). Compressed Folders is written anew (above). No source in any tree and absent: ntlanman.dll, the DSS
  provider, VML, Search Assistant.
- *Built and never run*: GDI+, Task Scheduler, ftp, finger, tftp, a printer on the spooler.

**From the first complete installation on a Pi 3A+ (run 41 card, 2026-11-25 evening), and what QEMU showed.**
- *Turn Off and Restart from the Start menu took two minutes at a black screen* (the user, on a Pi 4,
  2026-12-01; `shutdown -s -t 0` was quick, which is why the emulator runs never showed it): **fixed, in
  QEMU.** For a restart or a power off asked from the console, XP's termsrv
  (WinStationShutdownSystemWorker) resets the console and waits 120 seconds for ConsoleLogoffEvent,
  which `_WinStationNotifyLogoff` sets. The winlogon of the port told Terminal Services of the logoff
  only in its main loop, after Logoff() had returned, and Logoff() makes that call itself when the
  machine is shut down. logoff.c now calls NotifyLogoffToTermSrv() before
  WinStationShutdownSystem. Found by winlogon's main thread standing in an LPC request with winsta's
  IcaApi stub on its stack. On the run 61 disk: 131 to 137 seconds before, 13 after. *Not seen*: on a
  Pi; Restart (the same call). The screen is still black where XP says "Windows is shutting down".
- *No copy and paste over Remote Desktop* (the user, on a Pi, 2026-12-01): rdpclip.exe was not started
  in a console session taken over by a remote client. XP's termsrv notify package (wlnotify.dll,
  TSEventReconnect) starts the StartupPrograms of the connection (rdpclip) when winlogon tells it of a
  reconnection, and the Windows 2000 winlogon has no Reconnect or Disconnect notification: both added
  (winlogon.h, strings.h, notify.c; sas.c walks the notify list at SESSION_RECONNECTED and
  SESSION_DISCONNECTED). Seen in QEMU on the run 61 disk: after rdesktop connects to the console session,
  rdpclip.exe is in its process list. *Not seen*: the state before the change, a copy and a paste
  themselves, the user's client, a Pi.
- *Remote Desktop gave the user of the console a second session; the console was not locked*: **fixed, in
  QEMU** (`ported/ds/security/gina/winlogon`, connect.c and winlogon.c). Two things of XP's winlogon were
  missing from the Windows 2000 source: it creates `Local\WinlogonTSSynchronizeEvent`, without which
  Terminal Services refuses to hand the console session to a client (WinStationConnectWorker answers
  STATUS_OBJECT_NAME_NOT_FOUND, error 2), and on a system with one session a user (VER_SUITE_SINGLEUSERTS)
  it connects a logon to the session the user already has, the console's too and connected or not, with no
  list. Seen: an RDP logon by the console's user gets session 0 (`qwinsta`: rdp-tcp#1, session 0) and the
  console shows the Welcome screen in a new session; a logon at the console takes the session back and the
  client is disconnected. *Open*: the event is set from the start and never reset (XP resets it during a
  logon or logoff); a different user at the console is not asked or told (XP's prompt); not yet on a Pi.
- *The Start menu and the taskbar drawn without their backgrounds over RDP*: a fault of the client
  (vintrdp 1.0.16), not of the port; rdesktop and FreeRDP draw the same session correctly. vintrdp asks
  for DrawNineGrid orders (rdesktop does not), XP then sends the theme's parts as nine-grid bitmaps, and
  vintrdp decodes the 32-bit stream bitmap with the RDP 6 planar codec where the server compresses it with
  the interleaved run-length code of 4-byte pixels (`BC_CompressBitmap`, CompressV2Int32): "failed to decode a
  stream bitmap / short nine-grid bitmap". With `NINE_GRID` false in vintrdp's `rdp/conn.rs` the picture is
  right (`pixp-build/rdptest/vintrdp-ninegrid-off.patch`; vintrdp's repository is not changed).
- *RDP draws slowly on the Pi*: not looked at. To be measured again once the client no longer asks for
  nine-grid orders (each failed order leaves the area to later repaints).
- *The clock is missing from the taskbar of a remote session* (the tray is only as wide as its icons), with
  every client: open, not looked at.
- *`net use` to the Pi with the administrator's name: error 1326*: XP's own default, forced guest logon
  ("simple file sharing", `Lsa\forceguest` = 1 on a workstation in a workgroup) with the Guest account not
  yet allowed from the network; the Network Setup Wizard changes it (the user's result), and with
  `forceguest` 0 the administrator's logon lists C$ at once (QEMU, smbclient). *Open*: the wizard has no
  icon in Control Panel (XP: netsetup.cpl, "Network Setup Wizard").
- *User Accounts in the classic Control Panel has an icon without a name* (seen again in QEMU; the older
  entry that calls it closed is wrong). nusrmgr.cpl has the same string table and manifest as the CD's
  (name 101 in block 7), so the shell's LoadString of it fails for another reason: open.
- *IIS from Add/Remove Windows Components fails and stays at "Installing Internet Information Services"*:
  of the 116 programs iis.inf names the card has 31; 85 are not built (w3svc.dll, the World Wide Web
  service itself, inetmgr.dll and inetmgr.exe, the management console, asp51.dll, wam51.dll, iisreset.exe
  and the rest), and none of the 2563 files of content (IIS6.CAB of the CD is not on the card; its pages
  and scripts are the same for every processor). Every one of the 85 has a component in the tree:
  `build/xp-iis-queue.lst` (64 components), built after the night's build of the whole list. The files a
  component INF names itself (iis.inf, not layout.inf) are not in SETUP-GAPS.txt, which is why this was not
  seen: the list of gaps is to read those sections too.
  The message itself, "Setup was unable to build the list of files to copy for ... The specific error code is
  0x7b" (the snap-in, the FTP service; the Pi, 2026-11-26): iis.inf on the card is the CD's, as it is, with
  `[SourceDisksNames.x86]`, `.ia64` and `.amd64` and none for ARM, so no file of it has a source. It is to be
  made for ARM as ie.inf is (`build/make-xptxtsetup.sh`): a `[SourceDisksNames.arm]` with the files loose in
  `\arm`, and the content of IIS6.CAB beside them.
- *Volume Shadow Copy Service errors in the event log, CoCreateInstance 0x80040154*: a class that is not
  registered; most likely the COM+ event system (es.dll), which VSS uses for its writers and no tree has
  (listed below under "No source in any tree"). Which class, and who calls VSS, not yet read from the log.
- *The Server service was not running after one start in QEMU* while the host was building (it started by
  hand at once): to be seen again on an idle host before it is taken for a fault.

**The build, found the same evening.** `build-xp.sh unresolved` passed component names in the case a
sources file wrote them (`DS\security\lib`, `MultiMedia\DirectX\...`); nothing was built of them, but the
view got directories `DS`, `MultiMedia` (16:36) and `Windows` (19:40) beside the real ones, and
`xptree.sh` from then on linked the port's files of ds, multimedia and windows into those, where no build
reads: components of these parts built after that time were compiled from the tree's sources without the
port's (twelve images of the 16:41 to 17:00 run, on the run 41 card: dpwsockx, gcdef, dsdmo, gpkcsp, nwapi32,
devenum, dimap, scarddlg, fips.sys, ddrawex, diactfrm, glu32; and the libraries of the first 108 components
rebuilt at 19:30). `make-xplib.sh` now takes a component by the names of the tree whatever case is given,
the stray directories are gone, and the whole list was started again at 23:00. At 23:38 `Windows` was back: the build of windows/core/umode/daytona makes an (empty) `Windows/core/umode/DAYTONA/obj/arm` in the view each time it runs (what makes it is not found), and the path lookup of `make-xplib.sh` took a name as written when it existed, so from then on "Windows\..." led into the stray (the keyboard layouts failed for want of kbd\txt; what else read from the wrong place is not known). Both lookups (`case_path` of make-xplib.sh, `inview` of xptree.sh) now take the name the tree itself has before any other, xptree.sh merges a stray directory at the top of the view into the real one at every build, and the list was started again from that component (04:00, 2026-11-26; 2274 components, then the IIS queue). Two more faults of the build scripts showed in that run and are corrected: the directories a shared precompiled header's own sources file names by a relative path now come before the include path of the component (wininet\auth and wininet\inetui took passport.h of the Passport Manager from $(DS_INC_PATH) in place of inetcore\passport's); and a source that the compiler refuses under -EHa for a `__try` beside objects with destructors (C2712: five sources of the COM+ event system, lbact.cpp of colbact) is compiled as it was before 2026-11-25, without unwinding, and the build says so. *Open from the run*: the Windows 2000 XML parser (inetcore\xml: `SkipWhiteSpace` and other names not declared; last built 2026-11-20), `ScriptingFramework.idl` of the Help Center (IXMLDOMNode), and the DirectUI parser (parse.cpp and scan.cpp, made of parse.y and scan.l, are not made: the library of 2026-11-18 stays).

**Compressed (zipped) Folders, written for the port (2026-11-26).** No tree has the source of zipfldr.dll and
Wine has none, so `ported/shell/ext/zipfldr` is new code to the registration the CD's zipfldr.dll carries (its
resources are linked whole, `PIXP_CD_RESOURCES` in the sources file, `tools/xpres.pl`: the registration script,
icons and strings): the folder a .zip is in Explorer (listing, opening a file by taking it out to a "Temporary
Directory N for name.zip", copying and dragging out, dropping files in), "Extract All...", the drop handler of a
.zip file, Send To > Compressed (zipped) Folder, RouteTheCall and RegisterSendto. Compression is zlib's
(`third_party/wine/libs/zlib`). *Not XP's*: Extract All asks for a directory with the shell's folder dialog
where XP has a wizard; no progress dialog; nothing is deleted or renamed inside an archive; no passwords
(an encrypted file is refused), no Zip64, no right-drag handler; the texts are English and in the code.
*State* (2026-12-01): in the list of components, and setup copies and registers it on ARM (the lines of
layout.inx and of [OleControlDlls] of syssetup.inx were tagged x86 only; the user found .zip files typed
but dead on a Pi: the hive had the type and no DLL). DllRegisterServer also adds the category of browsable
shell extensions to its class, which the CD's script does not carry and without which the file system
folder takes a .zip for a document (Explorer offered to download it). Seen in QEMU on the run 61 disk:
registered by regsvr32, `start c:\ztest.zip` opens the archive as a folder with its file and
sub-directory. *Not seen yet*: through a setup run; opening a file inside, Extract All, dropping files
in, Send To.

**The programs for NT 4.0 on the card, and their versions (2026-11-26).** `build/check-pintapps.sh` compares
what `pixp-build/nt4apps/VERSIONS.txt` says is under `\NT4APPS` with the latest release of each program's
repository on GitHub, and `build/make-xpsetupcard.sh` runs it at every card build (a report only). That day:
vintrdp was 1.0.16 against 1.0.19 (now 1.0.19), FileZilla 2.2.32 was added (nt4ports 1.1, its ARM build), the
rest was current, and four copies taken from the tree of tenox7/PINT have no known release (TenoxVNC, NTFetch,
WinTown, the small games: to be compared with tenoxvnc 1.3, ntfetch 3, wintown 0.7, ntgames 1.0). With a build
for PINT and not on the card: Prince of Persia (popNT), OpenTTD, SABRE, Lemmings, the RDP server ntrdps.

**The INFs of the card, checked for ARM (2026-11-26, after iis.inf).** `tools/xpinfaudit.pl` reads every INF of
the card (456) and `build/make-xpsetupcard.sh` runs it at each card build into `INF-AUDIT.txt`. Found that day:
- *No source disks for ARM* (the fault of iis.inf): iis.inf, fp40ext.inf, ntprint.inf. `tools/xpinfarm.pl`, run
  by the card build before the catalogs, gives such an INF `[SourceDisksNames.arm]` (files loose in `\arm`) and
  `[SourceDisksFiles.arm]`: not yet seen in an installation.
- *Sections only for another processor* (49, in 15 INFs): the drivers of PC sound cards and cameras
  (wdma_*.inf, camvid20.inf), which is as it should be; agtinst.inf, reminst.inf and multiprt.inf to be looked at.
- *Files an INF copies that the card has not*: 4831, in 175 INFs. Of the 30 INFs setup itself installs or
  offers as components only four have any: iis.inf (above), communic.inf (9: HyperTerminal and the others the
  user left out), tsoc.inf (1), games.inf (1). The rest is in INFs nothing installs unless asked: printers
  (ntprint.inf, 3704: the printer drivers and their data of the CD's driver.cab, of which 3307 are data, the
  same for every processor, 125 are code with source, 272 code without), languages (intl.inf, 223), FrontPage
  extensions, MDAC, and the drivers of PC hardware (SCSI, display, modems, scanners, tape), which no Pi has.
- *Languages, first (the user)*: the 146 data files of the CD's I386\LANG (fonts, tables, dictionaries, help;
  131 MB) are taken by `build/make-xpcddata.sh` and go to `\arm` with the rest, where layout.inf's ARM disks
  7 to 10 point; the 30 programs with source (the Chinese IMEs of windows\feime, the Korean IME 2000, the word
  breakers, three code page DLLs, three keyboard layouts) are `build/xp-lang-queue.lst`, built after the IIS
  queue; 47 have no source in any tree (the Japanese IME, Microsoft Pinyin and New Phonetic, handwriting, the
  IME pad, voice input). Nothing of it installed or seen yet. Printers follow.

**Closed since the older entries were written** (they may still say otherwise): NetBT is built and runs;
msftedit.dll is built and WordPad starts with it; Add or
Remove Programs and Phone and Modem Options open; the Hardware tab of Sounds lists its devices; the Remote
and Computer Name tabs of System, Add/Remove Windows Components, Local Users and Groups work; the time
zone list of setup is in one order; Mouse opens (main.cpl was an image of 2026-11-19, built again); the root certificates are current.

**Left out by the user's decision**: Windows Update, Windows Media Player, MDAC, NetMeeting, WIA and
imaging, HyperTerminal, Phone Dialer, Chat, Spider, Flash, the Internet Connection Wizard, Outlook
Express, 16-bit programs; x86 programs only later, by a separate emulator.

**To try once the full installation of 2026-11-25 (12:00) is done** (on its disk, no further installation):
the first entry of the system log (no NetBT 4311); the DLL cache filled, how long it took, setupact.log
without "could not be copied"; the PiNT groups; the volume the size of the card and chkdsk clean; WordPad,
Mouse, User Accounts; the clock set after a second start; Remote Desktop logon and a second connection; Srv 2019 in the system log after a connection to a share; the
probe's result for the shortcut object in the step of the component INFs.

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
- **GIDL** (`tools/xpgidl.pl`). The interface compiler of DirectUser exists in the tree only as an x86 program
  (`tools\x86\gidl.exe`). The port's replacement reads the same `.gidl` and `.gh` files and expands the tree's
  own template (`tools\directmt.gml`). No output of the original is in the tree to compare with; where the
  template does not decide, the port's reading is: generated classes are in no namespace, the version of a
  class is 1, an `out` parameter is a pointer to its type, the functions of a class are those of its super
  classes first (the hand-written table of `engine\core\init.cpp` agrees). Everything that uses these classes
  (duser.dll, DirectUI, logonui.exe) is generated by the same tool, so they agree with each other; a DirectUser
  client built by Microsoft's tools was not tried.
- **mofcomp, a host tool** (2026-11-23). WMI's recipes split each `.mof` into its neutral part and the
  localized `.mfl` with `mofcomp -amendment`; no such tool existed for the build. XP's own mofcomp.exe, with
  mofd.dll and wbemcomn.dll, is linked a second time into `obj/host` (`build/make-xplib.sh`, for those three
  components) and runs on the ARM Wine of the build image as MIDL does. That copy links `tools/hostilk.c`: XP's
  headers import InterlockedIncrement and the rest from kernel32 on ARM, which Wine's ARM kernel32 does not
  export (intrinsics on Windows on ARM). `copy a+b c` of a recipe now leaves out the byte order mark of every
  Unicode file after the first, as cmd does: wmitimep.mof and .mfl come out byte for byte the CD's.
- **Precompiled headers** are not used. Where a component names one that is not `stdafx.h`, an empty
  `stdafx.h` (`build/pchskip`) is last on the include path, for the lines before the header's include that
  XP's compiler skips (`/Yu`).
- **gdiplus.lib** is the import library of GDI+ (`windows\advcore\gdiplus\engine\flat\dll`); gdiplus.dll itself
  is not built. duser.dll loads it only when a client asks for GDI+ drawing (delay load); logonui does not.
  `windows\core\ntgdi\client\gdiplus` (an unrelated experimental DLL of the same name, `TARGETPATH` its own
  directory) writes the same `obj/xp/lib/gdiplus.lib` when it is built: build the real one after it.
- **A tool crash while linking programs.** Linking an EXE prints a `qemu-arm` assertion
  (`thumb_tr_translate_insn`) from one of the tools run under Wine; the image is written and runs. Which tool
  it is has not been looked at.

## Libraries

- **DESX key layout** (`ported/ds/security/rsa32/desx.c`). `rsa32.lib` is an x86 binary in the tree; the port's
  `desxkey` takes the 24 bytes as DES key, input whitening, output whitening. Not checked against Microsoft's
  library. It matters only for data exchanged with a Microsoft-built system (EFS file keys); the LSA's uses
  (secrets held in memory) are self-contained. To close: compare with a known DESX ciphertext from an x86
  system.
- **ole32** is built without the hooks of Wx86, the x86 emulator of XP's RISC ports (`WX86OLE`), which
  ARM does not have: `CoGetIIDFromMarshaledInterface` and `Wx86LoadNotification` are not exported.
- **RSA in rsa32** (`ported/ds/security/rsa32/rsapub.c`): the port's own BSafeDecPrivate (termsrv.dll),
  BSafeComputeKeySizes and BSafeMakeKeyPair (mstlsapi.dll), beside BSafeEncPublic, in the key layout
  rsaenh reads. Key pairs always take the public exponent 65537 (XP's default is not known); moduli of 64
  to 4096 bits in steps of 16, primes by a small-prime sieve and 24 rounds of Miller-Rabin over randlib's
  NewGenRandom. The private operation does not use the Chinese remainder theorem, so it is slow for long
  keys. Checked against openssl, not against Microsoft's rsa32.lib.
- **C run-time**: `msvcrt.dll` is still PINT's NT 4.0 run-time; XP's `base\crts` is not built. Its
  `__C_specific_handler` does not read the scope tables of the compiler of the port, and the DLL entry
  of msvcrt.lib takes it for every image that links the run-time DLL (255 of them): an exception unwound
  through a `__try` of such an image hung or killed its thread (crypt32.dll in winlogon, and the logon
  never came). The card's msvcrt.dll has that export forwarded to ntdll's (`tools/xpforward.pl`, in
  `build/make-xpcddata.sh`); the rest of the DLL is PINT's.

## Setup and logon

- **GUI setup and OOBE are not run** (2026-11-19). XP creates the Administrator in GUI setup and the first
  named users in OOBE (msoobe) at the first boot. The setup card has `pixpsetup.exe`
  (`ported/base/ntsetup/pixpsetup`) run in their place: `SetupCmdlinePrepend = "pixpsetup User"` in its
  `txtsetup.sif` (XP's own key) puts it in front of `setup -newsetup`, and it ends setup itself. It does, by the system's own routines and in the manner of `syssetup.dll`: the user
  profiles (`InitializeProfiles`, `CopySystemProfile` of userenv), the hive of the default user
  (`Default User\NTUSER.DAT` saved of `HKEY_USERS\.DEFAULT`), the registration of the DLLs
  `syssetup.inf` lists (`RegistrationPhase1`, `RegistrationCrypto`, `RegistrationPhase2` through
  `SetupInstallFromInfSection`), the side by side assemblies of the installation source, the names of the account domain and workgroup, one account (member of
  Users, blank password), and the end of setup (`ProductType`, `BootExecute`, the Setup values). Everything
  else GUI setup does is missing: the Administrator's password and the Guest account's state as setup leaves
  them, regional settings, device installation, security templates, `setuperr.log`, and of the INFs and
  optional components all but what is said next. The earlier
  crash of setup.exe was the empty delay-load helper (fixed); real GUI setup has not been tried again since.
- **The Start menu and the optional components** (2026-11-19). `pixpsetup` makes the Start menu from the
  three places GUI setup makes it from: the groups and items of `syssetup.inf` (`CreateStartMenuItems` of
  `syssetup\strtmenu.c`, by `CreateGroupEx` and `CreateLinkFileEx` of userenv); the `ProfileItems` of
  the INFs of `[Infs.Always]`; and the components of `sysoc.inf` that `ocgen.dll` installs (accessories,
  games, multimedia, communications ...), each section of a typical installation: its files copied from
  the source through a file queue, its `ProfileItems`, its registry and .ini lines. Not as XP's:
  - an item is made only if its program is on the disk (XP has them all), by installing a section of a
    small INF that names the items left and has the component's INF appended; each item left out is
    named in `pixpsetup.log`;
  - of an `[Infs.Always]` INF the files are copied and the `ProfileItems` done, not its registry or DLL
    registrations (XP installs the whole section);
  - the registry of a component is installed only if one of its programs is there; the OC Manager itself
    (`sysocmgr`, the components with DLLs of their own: IIS, fax, the network components, Terminal
    Services, Messenger) is not run;
  - groups whose programs are all missing stay empty, as `syssetup.inf` makes every group.
  The card carries the built images that text setup leaves to GUI setup (`gui.txt` of
  `tools/xpsetupfiles.pl`) and the data files of the CD among them (`guidata.txt`: 1,038
  wallpapers, cursors, sounds, help files, fonts).
  In the menu after an installation in QEMU: Accessories (Calculator, Command Prompt, Notepad, Windows
  Explorer, the Program Compatibility Wizard, which needs the Help Center), Games (FreeCell, Minesweeper,
  Solitaire), Windows Catalog; FreeCell and Solitaire seen running from it. Left out for want of the
  program (2026-11-19): Paint, WordPad, Hearts and Magnifier (MFC); Spider and Pinball (no tree has their
  source: Spider is left to x86 in games.inf, a nice-to-have of the user's, 2026-11-23); Sound Recorder and
  Volume Control (ksuser and the audio libraries are not built); HyperTerminal, Phone Dialer and Chat (left
  out by the user, 2026-11-23: x86 only in communic.inf, so the optional components never ask for them); Synchronize, Windows Update, Add or Remove Programs' defaults
  page (helper libraries missing at the link); Backup, ODBC, Narrator (speech), Remote Assistance, System
  Restore, the Files and Settings Transfer Wizard, Movie Maker. `Program Files` is not made by the
  installation.
- **An installation from the setup card, start to end** (2026-11-19, QEMU): text setup (Enter, F8, Enter,
  Enter at the keyboard), then nothing touched: the restart, the setup pass (`pixpsetup`), the restart, the
  Welcome screen within 15 minutes of the keys, logon as the limited user, Explorer. Not tried on a
  Pi. In the setup pass 28 of the 317 entries (2026-11-20) `syssetup.inf` registers succeed; most of the rest name files not
  built yet. Still
  failing: oleaut32, jscript and vbscript (`DllRegisterServer`: 0x80004002), userenv (`DllInstall`),
  hlink (no `DllRegisterServer`).
- **Images that failed to link for an import library made later** stay unlinked until their component is
  built again; nothing looks for them. A sweep on 2026-11-19 (unresolved names that some import library
  now has) linked 24 more: linkinfo, modemui, uniplat, dllhost, dllhst3g, expand, fsutil, icmp,
  inetmib1, iprop, lmhsvc, mgmtapi, mpnotify, rassapi, security, sensapi, senscfg, setupdll, svcpack,
  tcmsetup, tcpmib, traffic, wdigest, wship6.
- **"Preparing network connections"** at each start is winlogon waiting for Netlogon, RpcSs, the MUP
  (the event of the Workstation service) and the directory service. Of the network there is so far
  mup.sys alone: no NDIS, TCP/IP, Workstation or Netlogon. The start to the Welcome screen took 49 s in
  QEMU with mup.sys on the disk; not measured without it, nor on a Pi.
- **Side by side assemblies** are installed as XP installs them: the build lays out the `asms` tree
  (`build/make-xpasms.sh`), the setup pass hands it to `sxs.dll` (`SxsBeginAssemblyInstall`, `SxsInstallW`,
  `SxsEndAssemblyInstall` with syssetup's flags), and `sxs.dll` makes `WinSxS`. So far Common-Controls
  6.0.10.0, its policy (6.0.0.0-6.0.10.0) and Common-Controls 6.0.0.0; `system32\comctl32.dll` is version
  5.82. What differs from XP:
  - *Common-Controls 6.0.0.0 is the DLL of 6.0.10.0* under the older version. On XP SP1 it is the DLL of
    the first release (`asms\6000` of the CD), which the SP1 tree does not build. It has to be there:
    while setup is in progress sxs applies no policy, so the manifests of the system, which ask for
    6.0.0.0, are not taken to 6.0.10.0, and a DLL with such a manifest did not load when setup
    registered it (mmcndmgr.dll; modemui.dll with an error box that held setup for a minute).
  - *The catalogs are unsigned* (`tools/xpmakecat.pl`; XP's `makecat` needs catalog functions the Wine of
    the build host only stubs). The installer copies a catalog without checking it while setup is in
    progress, which is how these install. An assembly installed outside setup (an application's own), and
    a Windows File Protection scan of `WinSxS`, check the signature and the strong name against the
    public key token: neither can pass for the port's assemblies. The structure was checked with
    `openssl asn1parse`, not by a reader of Windows.
  - *The file hashes* of the manifests are computed by the port (`tools/xpsxsman.pl`: the PE digest stream
    of imagehlp, re-implemented from `dice.cxx`). `sxs.dll` verified the one of comctl32.dll at install; a
    64-bit image, or one with a `.debug` section, has not been through it.
  - *Not built yet:* GDI+ (gdiplus.dll itself is not built), the C run-time assemblies of `base\crts\asms`
    (they wait for XP's own msvcrt).
  - *Manifests in the resources of images* (`SXS_MANIFEST_IN_RESOURCES`: 250 components of the tree name one)
    are put there by the build (`build/make-xplib.sh`). Of the 253 components, 50 have an image so far; 40
    were relinked with theirs (2026-11-19: explorer, shell32, browseui, shdocvw, shlwapi, setupapi, cryptui,
    winver, the control panels and accessories that are built). Seen working: Explorer, and winver with
    its SysLink control, as the limited user. Left as they were: syssetup.dll and keymgr, whose manifests
    name GDI+ (not installed: they would not load); rasdlg.dll, rasphone.exe (do not link). The 203
    components not built yet get theirs when they are.
- **Blank passwords at the console.** winlogon sets the MSV1_0 process options (allow blank password, no
  admin lockout, no forced guest) after the services are up, as XP's winlogon is understood to; where exactly
  the XP binary does it was not checked.
- **The profile server.** winlogon calls `InitializeUserProfile` (userenv ordinal 118) where the XP binary
  does (between the smart card and system process steps of `WinMain`). The other userenv ordinals XP's
  winlogon imports (117, 130, 131, 150, 151, 152: policy processing) are used as Windows 2000's winlogon
  used their predecessors; not compared call by call.
- **Fast User Switching and Terminal Services logons.** winlogon is Windows 2000's with XP's additions written
  in. `WlxQueryConsoleSwitchCredentials` (dispatch table 1.4) answers that there are no credentials: winlogon
  takes no part in connecting another session to the console. The msgina exports for switching users, the
  logon mutex and the power button (ordinals 3, 4, 13, 20, 21, 22, 24, 25, 26) are not called.

## Display

- **32-bit screens with red in the low byte.** GDI's sprites (the pointer with its shadow, layered windows)
  take a sprite to be in the screen's format when the depth and `red mask | blue mask` agree
  (`gre\sprite.cxx`), which is the same value for BGR and RGB 32-bit layouts. On an RGB screen the
  alpha-blended pointer was then read through the screen's palette and drawn opaque (a black box behind
  the arrow). XP is not changed: the ARC firmware asks the Pi for BGR order (`arcfw/arm/jxdisp.c`), the
  layout of PC adapters. Seen fixed in QEMU; if a board's firmware refuses BGR and keeps RGB (the order
  granted is read back and used), the box comes back there. Not tried on a board.

## Wine modules and the C++ run-time

- **msxml3.dll and msxml2.dll are Wine's** (2026-11-23): no Microsoft tree has MSXML 3.0 or 2.6 (XP has the
  interface library of `enduser\stuff\msxml2` alone). msxml3 is Wine's with its libxml2 and libxslt compiled in;
  msxml2 is Wine's forward to it. Differences known: the URL objects of IE 7 (IUri), which msxml3 resolves every
  URL through and XP's urlmon lacks, are the port's (`tools/wine/winecompat-uri.c`, over CoInternetCombineUrl and
  shlwapi): an IUri is its string and its absolute form, the display URI is not canonicalized as IE 7's is, the
  less common parts of a URI (port, query, fragment, user) are not answered, and an XMLHTTP request's user name
  and password are not put into its URL (no IUriBuilder). Private ordinals 6-12 of the CD's msxml3.dll are not
  exported (nothing of the port imports msxml3). Its resource DLLs (msxml3r.dll, msxml2r.dll) are not built:
  Wine's has its texts in itself. msxml.dll (MSXML 2.5, `private\inet\xml` of Windows 2000, the one Microsoft
  tree that has an MSXML) is not built yet. Not yet tried at run time.
- **The script engines did not register at GUI setup** (0x80004002, through run 23): jscript.dll, vbscript.dll and
  oleaut32.dll were built before Wine's registration was made to go through XP's own atl.dll
  (`patches/winecrt0-xp-registrar.patch`, 2026-11-22). Rebuilt with it (2026-11-23); not yet seen at setup.
- **usp10.dll is Wine's Uniscribe** (2026-11-19), built as a DLL of its own from the sources Wine has inside
  gdi32. Six exports are stubs there as in Wine (`LpkPresent`, `ScriptPositionSingleGlyph`,
  `ScriptSubstituteSingleGlyph`, `UspAllocCache`, `UspAllocTemp`, `UspFreeMem`). Its shaping is Wine's, not
  Microsoft's: complex scripts may break and shape differently. Not exercised yet.
- **oleaut32.dll is Wine's** (no Microsoft tree has a usable source: README, "Wine"). Differences known:
  pictures other than bitmaps, icons and metafiles (GIF, JPEG, PNG) do not load, as Wine decodes them
  through the Windows Imaging Component, which XP does not have (`OleLoadPicture` fails with E_NOTIMPL);
  `GetFinalPathNameByHandleW`, `RegDeleteKeyExW` and `GdiGetCharDimensions` are supplied beside it
  (`tools/wine/winecompat.c`).  Whether XP's `stdole2.tlb` and type library registration work with it has
  not been tried.
- **msvcp60.dll** is built of XP's sources of the C++ library, but against NT 4.0's `msvcrt.dll`, which
  does not export the locale state the library reads. That state is linked into msvcp60.dll itself
  (`crtstate.cpp`): its locale is always "C" (a `setlocale` in msvcrt does not reach it), and the
  collation, case mapping and time formatting it needs are XP's sources compiled as for one thread
  (`crtstr.c`, `crtmap.c`, `crttime.c`). Only `std::_Lockit` is known to be exercised (oleacc). Closes
  with XP's own msvcrt.dll.
- **Explorer** runs as the shell once the setup pass has registered the shell's DLLs (shell32, browseui,
  shdocvw must be on the disk when it runs; explorer.exe in the Windows directory). Seen: taskbar, Start
  menu, Recycle Bin, as Administrator and as the limited user. Nothing in it was exercised beyond that.
- **The Welcome screen as the default.** shgina sets `LogonType` when it is registered (`DllInstall`), in XP
  for x86 alone; the port has it for ARM too (`dllreg.cpp`). logonui runs with the manifest shgina writes
  for it, against the Common-Controls assembly of `WinSxS`. No seed and nothing by hand any more.
- **credui.dll** lacks `SCardUIInit`/`SCardUIExit`: `scuisupp.lib` is written with MFC, which is not built
  for ARM. It is kept off the disk. comdlg32.dll links whole (its `ntcpp` library was not built before).

## Programs

- **WordPad's text converters** (2026-11-23, to build: the user). `ie.inf` ([TextConverter.CopyFile]) puts five
  files in `Common Files\Microsoft Shared\TextConv`: `mswrd632.wpc` (Word 6), `mswrd832.cnv` (Word 97) with its
  support library `msconv97.dll`, `write32.wpc` (Windows Write), `html32.cnv` (HTML). They are DLLs of Office,
  no tree has their source. The card carried four of them as the CD's own files: x86 images (machine 014c), which
  WordPad for ARM cannot load, so a .doc or .wri does not open; the fifth, `msconv97.dll`, is not on the card and
  is the Copy Error of GUI setup in run 32 (the first run in which the [Infs.Always] list of syssetup.inf was
  processed). To do: the five converters for ARM, written out against the converter interface WordPad calls
  (`InitConverter32`, `IsFormatCorrect32`, `ForeignToRtf32`, `RtfToForeign32`), compared with the CD's binaries;
  until then the x86 files should not be on the card under those names.
- **MFC** (2026-11-20). No Windows tree has the source of the MFC library (XP's has its headers,
  `public\sdk\inc\mfc42`, and x86 `.lib` files). It is that of Visual C++ 6.0 (`VC98\MFC\SRC` of its CD,
  `build/get-mfc.sh`; never in the repository: `ported/enduser/mfc42/src` are edit scripts over it), built
  as its own makefiles build the release DLLs: `mfc42u.dll`, `mfc42.dll`, and the static parts
  `mfcs42u.lib`, `mfcs42.lib`. Built with it so far: mmc.exe, mmcbase.dll, mmcndmgr.dll, cic.dll,
  mspaint.exe, wordpad.exe, mshearts.exe. What differs from XP's own mfc42:
  - *The sources are of 1998, the headers of the XP tree newer* (a later 4.2 with mirroring and 64-bit
    types). Where they disagreed the source follows the header (`CFileDialog::m_ofn`, the cookie
    functions of `CInternetSession`, `ScreenToClient(LPRECT)` inline). A member the newer headers
    declare and the old source lacks would show as an unresolved name when a program uses it; none
    met yet. XP's DLL is version 6.2; this one has the version resource of 6.0.
  - *The export lists* are those of the Alpha release (`PLATFORM\MFC42.DEF`, the only RISC lists there
    are), by ordinal, with the names the ARM compiler gives (`tools/mfcdef.pl`). Left out, 15 of 7,700:
    six functions that exist only as objects of the Alpha release (`_AfxOleCreateFontIndirect` ...), and
    inline helpers of the headers that release happened to export (`IsEqualGUID`, `operator==` of
    GUIDs, `ocslen`, `TestStyle` ...). The ordinals are not those of the x86 DLL: an x86 list is not on
    that CD, and nothing built for ARM depends on them.
  - *Automation calls* (`_AfxDispatchCall`, the argument layout of `PushStackArgs`) are the port's, for
    the ARM calling convention with VFP registers (`ported/enduser/mfc42/arm/olecall_.asm`,
    `oledisp1.cpp`). Compiled, not exercised: nothing has called an MFC automation object yet.
  - *DAO* (the database classes): compiled against the DAO headers of the same CD; the DAO engine
    itself (Jet) is not part of the port, so they fail at run time as on a system without it.
  - *The static library* (`nafxcw.lib`, `uafxcw.lib`: USE_STATIC_MFC) is not built yet; nor the
    debug variants. Still MFC and not built: magnify (its hook DLL), ntbackup.
- **mmc.exe and its snap-ins** (2026-11-20). mmc.exe opens a console, and Event Viewer (els.dll),
  Services (filemgmt.dll) and the Device Manager (devmgr.dll with its tree control dmocx.dll) work in
  it, added by hand (File, Add/Remove Snap-in) and seen in QEMU: the logs with their events, the list
  of services, the tree of devices. Computer Management (mycomput.dll) is built and registers, not
  looked at further. What is missing:
  - *Console files* (`eventvwr.msc` ...) are XML, read through `CLSID_DOMDocument`: that is msxml.dll
    now, built from the tree of Windows 2000 (`private\inet\xml`, at `inetcore\xml` here: no source of
    MSXML in the XP or 2003 trees). `eventvwr.msc` opens with it. On XP that class is msxml3.dll's
    (MSXML 3.0); msxml2.dll and msxml3.dll are not built, so what asks for the newer classes
    (`DOMDocument30`, the SAX reader, XSLT 1.0) finds none. The debug support of the parser
    (`debug\src`, of a checked build) is left out.
  - *The Extended view* of Services is blank: an HTML page in the web browser control (mshtml,
    shdocvw: Internet Explorer is not built). The Standard view is the list.
  - *The devices* show under "Unknown" or "Other devices" where their setup class is not installed:
    the port's setup step now installs the classes of `[DeviceInfsToInstall]` as GUI setup does
    (pixpsetup, `InstallDeviceClasses`); the devices themselves are not installed from their INFs
    (no device installation pass: the drivers are those text setup put in the registry).
  - Add/Remove Programs (appwiz.cpl) builds and registers, and shows no window (it returns without an error; not looked into).
  Two faults of the compiler change were behind what did not work, both silent: VC6's `template<>`
  before the copy constructor and assignment of `_com_ptr_t` (comip.h) makes today's compiler leave
  them out, so a copied smart pointer took no reference (the snap-in of the console root was freed
  while in use); and a call `HashKey<ARG_KEY>(key)` never takes a plain overload, as it did then, so
  the icons a snap-in gave the list view were never found (imagemap.h). The tree was searched for more
  of the first kind: none. Of the second kind only the cases that fail to compile, or show, are found.
- **comsupp.lib** (the COM support library of the compiler, which comdef.h names) is the tree's
  vccomsup.lib (`enduser\vccomsupport`), linked under that name.
- **msdbi60l.dll** (the reader of program databases) is the stub of the XP tree
  (`enduser\stuff\msdbi60l`: no source of the real one); imagehlp.dll of the port imports it where
  XP's has the library linked in, so the setup card installs it. Symbols of `.pdb` files are not read.
- **Programs of NT 4.0 for ARM** (PINT's applications and games, ports for it, two RDP clients) can
  be put on the setup card to try (`EXTRA` of `build/make-xpsetupcard.sh`, with Start menu groups
  made at installation: `tools/xpstartmenu.pl` writes an INF of `ProfileItems` and the
  `$OEM$\CMDLINES.TXT` that installs it; "PiNT Apps" and "PiNT Games", 24 shortcuts, seen in the Start
  menu of the limited user after an installation in QEMU). They are other people's builds, not in this
  repository, and nothing in the port is there for them. Seen running: 2048 (from its shortcut), 7zFM, vintrdp and ntrdpc (their windows; ntrdpc reports that
  Windows Sockets do not work: there is no TCP/IP yet). Not tried: the rest.
- **A delay-loaded DLL that is not on the disk** is a call through a null pointer wherever the tree has
  no failure stub for it (`dload.lib` of each project; XP is believed to do the same, not checked); with half of the system's DLLs not
  built yet this is met more often than there. Found so: shell32 saving a shortcut whose target exists
  (`CreateLinkInfoW` of linkinfo.dll, which is built now).
- **Base addresses.** The images are linked at the bases of `tools\coffbase.txt`, as XP links them; XP
  then rebases and binds the product (shell32.dll of the CD is at 0x773d0000, not the 0x69800000 of the
  file), which the port does not. Many ARM images are larger than their slots or have no entry (base
  0x10000) and are relocated when loaded, which costs time and shared pages but is allowed, except for
  kernel32, user32 and ntdll. shell32 (8.4 MB in a 3 MB slot) reached into user32: a program that loaded
  shell32 first stopped with "illegal system DLL relocation" (calc). It has the free slot before its own
  too (`ported/tools/coffbase.txt.ntdiff`). To close: a rebase of the built images.
- **The text of a hard error box** (the "System Error" of a DLL not found, c0000135) shows as empty
  squares: the message is there, its characters are not what the box draws. Not looked into.
- **Seen running** (QEMU, as the limited user): taskmgr, notepad, winver, fontview (Arial), freecell, sol, rundll32, calc, winmine, cmd (`ver`, `dir`), regedit, mspaint and mshearts (MFC), the control panels desk.cpl (all five tabs), sysdm.cpl, timedate.cpl and the Control Panel folder (control.exe)
  (`shell32.dll,ShellAboutW`; desk.cpl is not built). `sockutil.mc` of wsock32.dll is NT 4.0's (the XP tree lacks the file).
- **The SDK for programs built with Visual C++ of today** (`sdk/`, `build/make-xpsdk.sh`,
  2026-11-20): the port's libraries and a bridge (`xpcrt.lib`) from the headers of the Universal
  CRT to the `msvcrt.dll` of the system. Its tests pass on the port in QEMU, built with the cross
  compiler (`sdk/xpcc.sh`), the C++ standard library of the compiler included (static). Missing,
  listed in `sdk/README.md`: its threads and file system,
  thread-safe statics, whatever of the Universal CRT is not bridged yet, and a trial of the
  Visual Studio 2017 toolset files (`sdk/vs2017`), which no Visual Studio has loaded.
- **Control panels built on 2026-11-20**: powercfg.cpl, inetcpl.cpl (four of its pages) and
  hdwwiz.cpl open; ncpa.cpl builds (the folder it opens, netshell.dll, is not built); appwiz.cpl
  shows no window; nusrmgr.cpl (User Accounts) is an HTML application and waits for mshtml.
- **The files of the device classes** are not copied by the port's setup step (the commit of their
  file queue ends with error 800B0003, the check of a signature): the classes themselves are
  installed (41 of 45).
- **Sound** (2026-11-20): PINT's sound driver builds for XP and is installed: bcmsound.sys
  (`drivers\raspi\bcmsound`, a legacy driver on the sound library of NT 4.0, which the XP tree lacks:
  carried unchanged to `drivers\sound\soundlib`) and its multimedia driver bcmsnd32.dll (on drvlib
  and synthlib of the XP tree, with the FM patches of NT 4.0's sndsys32), with the service Bcmsound
  and the `wave`, `midi`, `aux`, `mixer` entries of Drivers32 in the hives. The driver is seen
  loaded in QEMU; nothing has played through it (QEMU has no audio device of the Pi it drives): to
  be tried on a Pi. Also built, not tried: msacm32.dll and msacm32.drv, ksuser.dll, wdmaud.drv,
  sndvol32.exe, SndRec32.exe, MPlay32.exe, mmsys.cpl. Not there: the Windows Audio service
  (audiosrv) and the WDM audio stack (portcls, kmixer, sysaudio, wdmaud.sys), so DirectSound
  hardware and the kernel mixer wait for a portcls driver. Whether XP's winmm loads a Drivers32
  driver without audiosrv is not checked.
- **The network** (2026-11-20). Built: ndis.sys, tdi.sys, tcpip.sys (its checksum for ARM in C,
  `tcp\nt\arm\xsum.c`), ipsec.sys (TCP/IP does not start without it), afd.sys, msgpc.sys; PINT's
  bcmeth.sys and bcmwlan.sys against the NDIS of XP; mswsock.dll (below), the DHCP and DNS client
  services, netstat, net, telnet. In QEMU (a USB network function on its user network; the QEMU for
  this is built with libslirp, privately, `pixp-build/qemu-slirp`) on a fresh installation: the
  Ethernet miniport starts, DHCP gives the address, ping to the gateway answers, and telnet connects
  over TCP to a listener on the host. Not on a Pi yet. What is not as on XP, or missing:
  - Names resolve (`ping example.com` answers; nslookup). The name space provider is that of
    Windows 2000 in mswsock.dll, which hands ws2_32 the table of that release (no `NSPIoctl`).
  - *No network configuration engine* (netcfgx.dll and netshell.dll: no Network
    Connections folder; import libraries only). What the class
    installer and the engine write is in the hive instead (`hivesys.inx` of the port): the two
    adapters as devices with their class instances, bound to TCP/IP with DHCP, as XP's own hive
    has an adapter for an installation over the network; the services as nettcpip.inx sets them;
    and the port's setup step makes the Winsock catalog (pixpsetup, `InstallWinsockCatalog`).
  - *The adapters' devices* are those the HAL enumerates of the configuration tree
    (`ARC\NetworkController\0` Ethernet, `\1` wireless), with the interrupt and registers NDIS takes
    from a device's resources. The USB host driver is a boot driver for this: bcmeth.sys imports
    it, and Plug and Play starts the miniport before the drivers of the system start group (text
    setup gives a keyboard port the system start: the port's setup step changes it, pixpsetup). The
    proper cure is an interface between the two drivers that needs no import.
  - *The wireless network is that of config.txt*, as on the NT 4.0 port, and stays so (decided
    2026-11-20): bcmwlan.sys joins the network `wifi_ssid`, `wifi_password`, `wifi_security`,
    `wifi_country` of C:\CONFIG.TXT name (`debug_wifi=1`: C:\WLAN.LOG) and shows the system an
    Ethernet adapter (802.3: no wireless OIDs, nothing for Wireless Zero Configuration to do, no
    list of networks in Windows). The firmware files of the chips are not in the repository: the
    setup card takes them from `WLANFW` (by default those of pint-build) and text setup copies
    them to system32\drivers\BCMWLAN.
  - *bcmwlan* (the wireless adapter) is installed the same way and has never run: QEMU has no
    such device. It is an 802.3 miniport with the supplicant in the chip (the network name and key
    in `CONFIG.TXT`, as on PINT): no Wireless Zero Configuration.
  - *NetBT* (netbt.sys) was not built when this was written (its sources include trace headers the WPP
    preprocessor makes); it is since (the state of 2026-11-25, above).
  - *Winsock's providers*: mswsock.dll is built from the Winsock sources of Windows 2000
    (`wsp\msafd`, `wsock32\mswsock`, `wsock32\rnrprov`: neither the XP nor the 2003 tree has them),
    as one DLL the way XP has it, with msafd.dll and rnr20.dll forwarding to it; sockutil and
    libuemul under it are those of NT 4.0. Missing of XP's: the provider for system area networks
    and the Network Location Awareness service (no source).
  - *route, arp, hostname, nslookup, ftp, finger, tftp* have no source in any tree (XP, 2003,
    Windows 2000, NT 4.0): `ported/net/tcpip/commands/*` are the port's own, written to the
    behaviour of the XP SP1 binaries (their switches and output, studied in the binaries), with
    the texts of their message tables. route print, arp -a, hostname and nslookup of a name are
    seen working in QEMU; ftp, finger and tftp are built and not run. Not in them: route: network
    names of the NETWORKS file; nslookup: `ls` (zone transfer), `view`, `finger`, the search list
    (the default domain alone), `d2`, the question and record sections under `set debug`, WKS,
    MINFO and RP bodies, IPv6 servers; ftp: IPv6 (`EPRT`), the `-T` switches, wildcards in the
    local name of put/send/append, packet tracing, and, as in XP, no passive mode (so no transfer
    through NAT or the user network of QEMU); arp reads the tables of iphlpapi, not the SNMP agent
    XP's arp loads. rcp, rsh and rexec are left out (not wanted). XP's ftp, nslookup and finger are
    ports of Berkeley programs (their notices are in the binaries): the BSD sources are where to
    look when one of these misbehaves. netsh.exe is not built
    (`TARGETTYPE=PROGLIB`); net1.exe imports netrap.dll, which is not built.
  - *ipconfig.exe* runs (`ipconfig /all` in QEMU: the connection by its name, the lease). It and
    iphlpapi.dll call netman.dll for the name of a connection; netman.dll, mprapi.dll, rasapi32.dll,
    rasman.dll, tapi32.dll, wzcsvc.dll and esent.dll build from the XP tree. Of the DLLs netman
    loads on first call, netcfgx.dll is not built and rasdlg.dll has unresolved symbols. ESE
    (esent.dll) is compiled on its portable paths; nothing has opened a database with it on ARM.
    esentutl.exe has not been relinked against it. finger and tftp (binary GET) were run against
    servers on the host; ftp transfers and tftp PUT were not.
- **Device installation.** In the boot that is a setup pass the Plug and Play service installs
  nothing itself: it hands each device to setup over a named pipe, and setup, a program with a
  window station, installs it (syssetup, `InstallPnpDevices`). The port's setup step had no such
  end of the pipe, so the devices waited for the next boot, where the service, which may ask
  nobody, refuses whatever is not signed ("blocked (server install)", setupapi.log): the class
  installers themselves (syssetup.dll), the port having no signed catalog of its files. pixpsetup
  now is that end of the pipe (`InstallPnpDevices`: both passes of the service, each device with
  the best compatible driver) and sets the policy for unsigned files, of
  drivers and of the rest, to Ignore, as an answer file with `DriverSigningPolicy=Ignore` does
  (`SetCodeSigningPolicy`). **Run once and switched off** (install in22, 2026-11-20): the
  keyboard device of the hive (`Root\*PNP030b`) matches the PS/2 keyboard of keyboard.inf, whose
  installation fails half way (no i8042prt.sys) and left the keyboard dead on the desktop; four
  devices (the system device, ftdisk, the Ethernet adapter, the disk) did not end their
  installation within five minutes; the volume was installed. The call is under `#if 0` until the
  devices of the port have an INF of their own; the policy is still set. What stays as it is:
  - Nothing is signed: no nt5.cat, and the catalog service (cryptsvc.dll), mscat32.dll and the
    RSA provider (rsaenh.dll: the hash setupapi keeps of the policy is not made) are not built.
    A device found after setup (a USB device plugged in later) is still refused by the service,
    and installed when an administrator logs on (the client side, newdev), as XP does with an
    unsigned driver; a limited user cannot install it.
  - Class installers and property page providers that are not built: storprop.dll (disk drives
    and CD-ROMs: their installation stops at "could not load the installer"),
    netcfgx.dll, usbui.dll, printui.dll, batt.dll, mdminst.dll, irclass.dll,
    winscard.dll.
  - The port's own devices (SD host, Ethernet, wireless LAN, sound, USB, video) have no INF: the
    hive names their services. pixpsetup leaves a device no INF describes as it is, where GUI
    setup gives it the null driver: that takes the service from a device the root does not
    enumerate, and the SD host has its service from the critical device database, which the
    kernel consults again only while the installation is marked failed. So these devices stay
    marked so (a warning in the Device Manager) though their drivers run.
- **sti_ci.dll**, the class installer of imaging devices, builds (printscan\wia\inc, core\rpc,
  common\stirt\winnt, setup\clsinst\winnt; nothing unresolved). Without it the setup pass
  showed a RUNDLL box, "Error loading sti_ci.dll", since the device classes are installed: sti.inf
  has the class run `sti_ci.dll,InstallWiaService` once. **Not run yet**: what
  `InstallWiaService` does without the WIA service (wiaservc.dll is not built) has not been seen.
- **Multiprocessor** (2026-11-20). ntkrnlmp.exe links and starts the four processors of QEMU's
  raspi3b, to the Welcome screen and the desktop (`NUMBER_OF_PROCESSORS=4`, the console of Device
  Manager opens). What it took: `KeTestSpinLock`; the node of a processor and the queued spin
  locks of its block in `KiInitializeKernel`; the release of a queued spin lock clears the link of
  its entry (the C version of amd64 in the tree does not; x86 does); the HAL built with `NT_UP=0`
  (it was a uniprocessor HAL: `HalStartNextProcessor` empty); `MAX_RESOURCES` of init\bootvid.c 18
  (init.c loads 18 into a list of 15: the last three went over the lock of the boot driver and the
  error log port, in the uniprocessor kernel too); and `RegisteredProcessors` and
  `LicensedProcessors` of the session manager, which pixpsetup now sets as GUI setup does (the
  kernel bug checks 0x9A when the second is not the number of `SystemPrefix`). Not done: text
  the uniprocessor kernel with the multiprocessor HAL reaches the desktop in QEMU (install in23); **nothing of this has run on
  a Pi**, and QEMU does not model the caches or the memory ordering of real processors.
- **Start menu, Log Off and Turn Off Computer:** the flat olive and dark red pictures are the
  bitmaps explorer.exe uses when no visual style is loaded (`desktop2\logoff.cpp`,
  `IDB_LOGOFF_NORMAL`), as on XP with the classic look; the coloured ones come with the Luna
  theme, which is not installed.
- **Hangs on the Pi** (2026-11-20): on the user's boards the image with the network, wireless and
  sound drivers did not reach the Welcome screen: with a wireless network in config.txt it stayed
  at the text of the kernel (Zero 2 W, 3A, 3B, uniprocessor kernel), and without one a 3B stayed
  at the black screen with the pointer, which stopped moving. Not reproduced in QEMU (its USB
  network adapter is not the LAN9514 of the board, and it has no wireless chip or sound) and
  **not explained**. The drivers are those of the NT 4.0 port, which run on these boards; only
  bcmeth differs (it waits up to ten seconds for its USB function). For the next run the HAL has
  status lights (`debug_lights=1` of config.txt, `hal\halarm\lights.c`): what each processor's
  clock interrupted, and a bug check 0xEA with the address when a processor stays at
  DISPATCH_LEVEL for ten seconds or one thread in kernel mode for a minute.
- **The black screen before the Welcome screen** is the system loading from the card, not a wait:
  sampled in QEMU, no processor is idle and some 40% of the time is the SD card driver reading the
  data register word by word in its interrupt routine (`SdhostMoveBlock`); logonui.exe, started
  where XP starts it (the status host, before the services), paints its first screen some twelve
  seconds later. A read on the SDHOST now moves through a channel of the BCM2835 DMA controller (DREQ 13, as
  Linux's bcm2835.c), all but its last 128 bytes; the chain itself enables the data interrupt of the
  SDHOST, the miniport having no interrupt of the channel under XP's scsiport. Used in QEMU (the
  firmware marks the audio device as emulated), where the Welcome screen comes 5 to 10 seconds
  sooner and files read back identical; on a board only with the load option SDDMA, never with
  SDPIO: **it has not run on a board**, and QEMU's DMA does not pace by DREQ. Writes, buffers that
  are not word aligned and the crash dump copy move by programmed I/O; config.txt has no key for
  it yet. Most of the black phase is processor work, not the card.
- **STOP c000021a, the logon process ended with 0xC0000008** (found 2026-11-21; seen on the user's Pi
  and now and then in QEMU, with either kernel). UxTheme.dll had the `swscanf` of libcntpr.lib, the
  helper library of the kernel that the port appends to every link, and the `ungetwc` that library
  lacks of msvcrt.dll: a reference from a library linked after the C run-time (ThemeLdr.lib) is
  looked for from there on, and libcntpr.lib came before the search went round to msvcrt.lib.
  `ungetwc` of the DLL locks its stream as a file; the stream of swscanf is a structure on the
  stack, what follows it was taken for a critical section, and `RtlpWaitForCriticalSection` raised
  STATUS_INVALID_HANDLE in winlogon whenever the theme code put a character back. The link now
  names the run-time DLL again before libcntpr.lib (`build/make-xplib.sh`); UxTheme.dll and
  powercfg.cpl, the two images with that mix, are relinked and import swscanf as XP's do. Images
  linked before this keep what they took of libcntpr.lib (sixteen have its sprintf or sscanf, whole,
  which is harmless) until they are built again.
- **A bug check of the multiprocessor kernel hung** instead of stopping: ke\bugcheck.c increments
  `KiHardwareTrigger` as a 64-bit value on every machine but x86, the multiprocessor kernel with an
  exclusive load of a doubleword, and the port had it as one word on a word boundary: the load
  trapped inside the bug check, again and again. So every stop of that kernel was a black screen,
  the one above among them. Two words on a doubleword boundary now (`ex\arm\hifreqlk.asm`).
- **Three of four processors** on the user's Pi 3B (the status lights: three cells, the fourth never
  drawn): the system runs on them, as QEMU does with the fourth start refused. Why the fourth does
  not start on the board is **not known**: the HAL names a processor the firmware never made ready,
  and the kernel one whose memory is not in KSEG0, on the text screen of the next run.
- **Setup installs the multiprocessor kernel**: text setup runs on it and copies ntkrnlmp.exe as
  ntoskrnl.exe for a computer whose name ends in _mp, as XP has it (the Pi is `raspi_mp`). A clean
  install in QEMU (in26) logs on with four processors.
- **The multiprocessor kernel stood still at the first logon**: `KeFlushSingleTb` and
  `KeFlushMultipleTb` of the port, of NT 4.0, expected DISPATCH_LEVEL; the memory manager of NT 5
  calls them lower, a thread was switched from with the process id wrap lock held, and the next
  processor to flush waited for it with the PFN lock held. They raise IRQL themselves now.
- **The Ethernet cable** (2026-11-21, from the user's Pi 3B): bcmeth followed its link and never told
  NDIS: with no cable at the start TCP/IP stayed on its automatic address when one was put in, and
  kept the DHCP address when it was taken out. It now indicates media connect and disconnect (and
  answers OID_GEN_MEDIA_CONNECT_STATUS). Checked in QEMU only that the adapter still comes up: its
  USB adapter has no link to take away. The wireless driver, working, keeps one processor at the
  level of its interrupt (seen on the status lights): **not looked into yet**.
- **Task Manager** did not start: taskmgr.exe imports vdmdbg.dll, which the layout left out with the
  16-bit files (it builds, and is installed now). **The error boxes of the system showed squares**:
  winsrv takes the texts of ntdll's message table for Unicode, as XP's mc writes them (XP's
  ntdll.dll and kernel32.dll: every entry flagged Unicode), and the port made ntstatus and winerror
  with the mc of NT 4.0 in ANSI; `-U` now (`build/xpgen.sh`). With the texts right autochk does its
  work on a volume left dirty, which takes minutes in QEMU **with a black screen** (its text is
  not shown: not looked into); the images are to be taken after a shutdown.
- **Printers and Faxes** took Explorer down: shell32 loads printui.dll when first called, it was not
  built, and the call went to address zero. printui.dll builds (`printscan\ui\printui`, with
  psutil.lib: `::CSimpleArray` named so in cntutils.h, where ATL's is in scope too) and the folder
  opens, empty. No printer has been added; the spooler's drivers are not looked into.
- **Event Viewer, the details of an event** (2026-11-21): the page is a dialog with a RichEdit control,
  and riched20.dll was not built: the property sheet came up with no page ("No properties are
  available on this object", and nothing on a double click after the first). riched20.dll builds
  from `windows\richedit\re30` (a friend declared as the class where the tree names a private member
  function; two pointers to members written `&CTxtSelection::End`, `&CTxtSelection::Home`), and
  riched32.dll, the wrapper of XP, links against it. Seen in QEMU: the properties of an event of the
  System log, with its description and data. bcmeth and bcmwlan are sources of the System log with
  the texts of netevent.dll. Events left at every logon: Userenv 1090 (no WMI for the RSoP log).
  msftedit.dll (`re41`) builds since 2026-11-25 (the same three changes as re30, and the delay load
  descriptors of ARM in reinit.cpp): WordPad, which creates the RICHEDIT50W control, did not start without it.
- **Reported from the Pi and open** (2026-11-21): Add or Remove Programs shows no window; Phone and
  Modem Options ends with "a problem starting the telephony service" after minutes; Internet time
  says the computer is not connected; the Hardware tabs of Mouse and of Sounds list nothing; the
  keyboard device has code 19 and three devices are unknown (the devices of the port have no INF);
  Local Security Policy and Performance are missing of Administrative Tools; no Server service
  (Shared Folders, Storage of Computer Management empty); HKEY_CURRENT_CONFIG nearly empty; the
  themes of Display; windows redraw slowly at 1920x1080 (the display driver draws in the frame
  buffer with no acceleration); the wireless driver keeps a processor busy; an error sound at the
  start with nothing on the screen.
- **Services that start with the system and had no DLL** (found 2026-11-21: the error sound at every
  start): Windows Audio, Cryptographic Services, Error Reporting, Remote Registry, Distributed Link
  Tracking Client, Secondary Logon, Windows Time. audiosrv.dll (with wdmguid.lib, made of the
  tree's library as the other identifier libraries), regsvc.dll, seclogon.dll, cryptsvc.dll and
  w32time.dll build with nothing unresolved; **none has run yet**. trkwks.dll (its .rc) and
  ersvc.dll (6 unresolved) are left. w32tm.exe has one compile error.
- **Reported from the Pi, open**: no network icon in the tray (netshell.dll: it needs
  `SyncMgrRasProc` of mobsync.dll, whose type library pass does not run yet); the sound of Pinball
  plays slightly slow (not looked into: the wireless thread held a processor at the time); key
  names in the menus of Pinball ("Key 0x71" for F2: GetKeyNameText or MapVirtualKey).
- **State of 2026-11-21, afternoon** (seen in QEMU on a disk updated by hand; a clean install with
  all of it is the next check):
  - *Luna*: the visual style of XP (luna.msstyles from the tree's theme sources, shellstyle.dll for
    the three colours, `build/make-xpthemes.sh`), the Welcome screen, the two-column Start menu,
    Tahoma and the task panes of Explorer. Themes of Display were not tried beyond the default.
  - *Network Connections*: netshell.dll, netman.dll, ncpa.cpl, mobsync.dll and credui.dll build; the
    folder lists the connection with its labels. The properties of a connection need netcfgx.dll
    (it wants clusapi.dll), so does the option that shows the icon in the tray: XP shows none for a
    connected LAN unless that option is set.
  - *Services*: Windows Audio, Remote Registry, Secondary Logon, Windows Time and Themes run.
    Cryptographic Services fails with error 126 (certcli.dll is not built). Windows Time has not
    been asked to synchronise against a server yet; the Internet Time tab is untested.
  - *FTP server* (IIS 5.1: iisadmin, the metabase, ftpsvc2 and their closure, 20 images, and
    pixpftp.exe, the port's program that makes the metabase entries iis.inf would): built, the
    services registered for manual start, **never run**.
  - *Program Files and the files of the shell* (wallpapers, sample pictures and music of
    shl_img.inf): the setup step sets ProgramFilesDir and CommonFilesDir before the INFs run; not
    yet seen on an install. The default wallpaper, Bliss, is a JPEG that webvw.dll converts through
    shimgvw.dll and gdiplus.dll: none of the three builds yet (GDI+: path case of pdrivers headers,
    pointers to members without `&Class::` in render and imaging, the nested codec libraries).
  - *Signing policy*: the setup step makes the seed of the installation (System\WPA\PnP) as setup
    does; without it the "Ignore" policy did not hold once a cryptographic provider was there
    (rsaenh.dll, the module of Wine), and a class install asked about an unsigned class.
  - *Devices*: the INFs of the port's devices, the HAL's reporting of them and their installation
    in the setup step are unfinished on the branch `device-inf-wip` (text setup fails to start the
    video with it). Until then: Found New Hardware at logon for devices without an INF, code 19
    and 39 in Device Manager, empty Hardware tabs.
  - *PiBGInfo* (in nt4ports, `pibginfo/`, since 2026-12-15; it was `apps/pibginfo`): the port's own program, not part of XP; seen working in QEMU. Not
    on the setup card yet.
  - *Not started*: Server, Workstation and NetBT (their trace headers: `build/make-xpwpp.sh`),
    telephony, Local Security Policy, Performance, Add or Remove Programs, the text of autochk on
    the screen, key names in Pinball.
- **Clean install of 2026-11-21, evening** (in29, QEMU): setup runs through without a question (the
  seed of the signing policy), the Welcome screen, both accounts log on to a desktop in the Luna
  style with the two-column Start menu. What it showed:
  - *First logon is slow and asks for an administrator*: "Found New Hardware" with a prompt for a
    name and password comes up for each device of the port that has no INF (credui.dll is there
    now, so the prompt works), and the per-user set-up of the theme waits behind it. Cancel each
    one; they return at every logon until the devices have their INFs (`device-inf-wip`).
  - *Internet time*: `w32tm /resync` synchronised the clock in QEMU once the time service was
    allowed any correction (the setup step sets MaxPosPhaseCorrection and MaxNegPhaseCorrection to
    "any", as on a domain member: the Pi has no clock that runs while it is off). The Internet
    Time tab of Date and Time was not tried.
  - *FTP server, not working*: pixpftp registers the DLLs (iislog.dll fails, 8000ffff) and makes
    the anonymous account, then hangs creating the admin base object, which starts IISADMIN for
    the first time; `net start msftpsvc` then fails with 1068.
  - *Wallpapers and samples, not installed*: shl_img.inf copies the account pictures, then fails
    as a whole ("Installation failed", the same by hand with rundll32) at its next section, with
    nothing in setupapi.log but "Install failed"; Web\Wallpaper is not made.
  - *reg.exe* prints nothing and changes nothing (seen with `reg add` and `reg query`).
  - The disk check at the start after an unclean stop now shows its text.
- **Clean install in30** (2026-11-21, QEMU): what in29 left open, closed or explained.
  - *Wallpapers and samples, installed*: the setup step gives the installation its security as
    setup does (SceSetupSystemByInfName with defltwk.inf: the security database and the default
    security of files and registry keys). Without the database the setup API could not set the
    security shl_img.inf gives the picture of the guest account, and failed the whole INF. Now:
    20 wallpapers in Web\Wallpaper, the sample pictures and music, the sounds of Media; no INF
    reports a copy error any more. The default wallpaper is still none: Bliss is a JPEG, and
    shimgvw.dll and gdiplus.dll, which draw and convert it, are not built.
  - *First logon without questions*: the devices the kernel starts without an installation (SD
    host and disk, volume, HAL, keyboard, the two root devices: seven) carried the mark
    "installation to be finished", and the Plug and Play service asked for it at every logon.
    The setup step takes the mark off devices that have no driver installed. They are still not
    installed (no class, no name in Device Manager): that is the device INF work (`device-inf`).
    Only an installation in QEMU was checked; a board that reports another device would ask again.
  - *reg.exe works* (add, query, delete seen). The earlier report was a test script named reg.cmd
    in the root of the test disk, which the prompt ran in its place.
  - First logon still takes minutes in QEMU on a loaded host (the per-user set-up of the theme).
- **2026-11-21, night: GDI+, Bliss, ESENT, the Wi-Fi interrupt** (built; GDI+ not yet run):
  - *GDI+ builds*: gdiplus.dll 1.0.10.0 links with nothing unresolved, in the asms tree as
    Microsoft.Windows.GdiPlus 1.0.10.0 and (the same DLL) 1.0.0.0, with its SP1 policy and the System
    Compatible assembly that gives every process GDI+ (`build/make-xpasms.sh`). shimgvw.dll and webvw.dll
    build; webvw's registration converts default.jpg to Bliss.bmp through them. Two parts of GDI+ are in
    neither the XP nor the 2003 tree and were written from the x86 gdiplus.dll of the SP1 CD:
    `engine\pdrivers` (the screen, metafile and printer drivers and the ConvertToGdi classes; DriverPrint
    from the older `gdiplus\archive\widen\driverprint.cpp`) and `engine\text\uniscribe` (GDI+'s own
    Uniscribe: shaping cache, simple-script engines, the OpenType pass over OTLS, font fallback, line and
    Thai word breaking). Where the binary reads uninitialized memory or overruns a buffer the code does
    not; those places are said in the files. Line Services is RichEdit's (`text\lssrc` of the port).
  - *GDI+, not there*: the TIFF codec (its MSFF layer over libtiff is in neither tree; TIFF files do not
    open, no TIFF encoder); the complex-script engines of GDI+'s Uniscribe (Arabic and Syriac joining,
    Hebrew and Thaana marks, Indic reordering, Thai clusters, Hangul jamo: those scripts are drawn with
    nominal glyphs and the required OpenType features only); the legacy Arabic/Hebrew fonts of Windows
    3.1 (charsets 0xB1-0xB4). The printer drivers and the Direct3D driver have never run (no printer, no
    Direct3D device).
  - *xpsp1res.dll*: the resources SP1 added (no source in any tree): made of the CD image's resources
    (`tools/xpres.pl`, `mergedcomponents\xpsp1res` of the port). Add or Remove Programs loads it first and
    returned with no window without it.
  - *ESENT*: read the shadow header of a database into a heap block; unbuffered I/O on ARM needs the
    alignment of a cache line (the HAL's DMA alignment), so the read failed with error 87: events 481 and
    472 on secedit.sdb. The block is a page now; esentutl /mh reads both headers in QEMU.
  - *Wi-Fi*: the card interrupt was re-signalled at once each time the thread enabled it (32000 a second,
    WLAN.LOG of the Pi): the controller latches it until its status enable is cleared, which the driver
    now does with the signal enable. **Not yet tried on a Pi.**
  - *Cryptographic Services*: certcli.dll builds (with certlib, certif, certprxy, certclib, the CA IDL);
    certadm.dll does not (its type library certadm.tlb: no MIDL type libraries on the host, and the CD has
    no certadm.dll to take it from). Not yet seen running.
  - *Server, Workstation, NetBT*: netbt.sys, srvsvc.dll and browser.dll build (the trace headers of srv
    and netbt by `build/make-xpwpp.sh`); srv.sys, wkssvc.dll and mrxsmb.sys (Client Side Caching and the
    kernel security calls) not yet; none is in the hive yet (the network configuration engine that would
    install them is not built).
  - *COM+, no source in any tree*: comsvcs, clbcatq (the COM+ catalog), comadmin, es.dll (the Event
    System), txflog, colbact, catsrv are in neither the XP, the 2003 nor the 2000 tree (com\mts is
    empty), and Wine has only pieces. So the event class and the software provider of Volume Shadow
    Copy (eventcls.dll, swprv.dll) do not register (DllInstall: E_UNEXPECTED): vssvc.exe registers and
    runs as a service, but no shadow copy can be made, and writers (IIS's metabase writer) can still log
    VSS errors.
    *Being reconstructed from the CD's x86 binaries* (2026-11-22, `ported/com/complus`; method and
    notes in pixp-build/scratch/complus-re, PLAN in its README). Link for ARM, nothing unresolved, not
    yet run: comres.dll (whole), colbact.dll (whole), es.dll (whole: the Event System, its store in
    HKLM\SOFTWARE\Microsoft\EventSystem; it does not use the catalog), catsrvps.dll (whole), MfcSubs.dll
    (whole), comsvcs.dll (its module and four exports only: none of its 54 classes, its proxies or ten
    exports), complusutil.lib; clbcatq's storage engine (complib.lib, regdbapi.lib, from the
    IIS configuration code of the XP tree, its descendant). Not started: the rest of clbcatq (the
    Simple Tables v1 layer, which no tree has), catsrv, catsrvut, clbcatex, comadmin, txflog and
    comsetup.dll, whose catalog writes setup needs. EsEnU.dll, the message file the hive names for
    the Event System, is not on the CD.
  - *The network provider of the Workstation, ntlanman.dll*, has no source in any tree (its NP*
    functions): Explorer's Entire Network and mapped drives through MPR do not work; `net use` and
    `net view` (netapi32 to the Workstation service) do not need it. Not in the hive.
  - *Performance*: pdh.dll, sysmon.ocx, smlogcfg.dll and smlogsvc.exe build (in31 lacked pdh.dll:
    sysmon.ocx and smlogcfg.dll did not load).
  - *Seen in QEMU (in32, 2026-11-22)*: on an installed disk, `regsvr32 shimgvw.dll` then `regsvr32
    webvw.dll` make WINDOWS\Web\Wallpaper\Bliss.bmp (800x600, 24 bits) out of default.jpg through GDI+;
    Explorer's Filmstrip view shows the JPEG thumbnails and Bliss as the desktop background draws.
    At setup the same registration had failed (shimgvw.dll: error 126) because pixpsetup's process
    predates the assemblies; the setup context (pixpsetup.manifest) fixes that, its first try failed
    (error 14001: the comment heading the manifest, which xpsxsman.pl now strips as XP's manifest
    preprocessor does). A clean install with both fixes is the next check.
  - *Add or Remove Programs* opens (its four panes; the list is empty on a fresh disk).
  - *Administrative Tools* list Local Security Policy and Performance. Local Security Policy stops at
    "Snap-in failed to initialize" for the Group Policy snap-in, gpedit.dll, which links only once WMI's
    provider framework (framedyn.dll, CHString of stdlibrary) is built; wsecedit.dll registers by hand.
    Not there: Component Services (COM+), Data Sources (ODBC).
  - *Server*: `net start server` starts it (srv.sys, NetBT, srvsvc.dll); `net share` lists ADMIN$, C$
    and IPC$. Not yet seen from another computer. *Workstation*: does not start: rdbss.sys fails in its
    DriverEntry with error 2 (not looked into: needs the kernel debugger), so MRxSmb and the
    Workstation service do not start (1068).
- **Clean install in34** (2026-11-22, QEMU): the first logon of User shows **Bliss**, made at setup by
  webvw.dll through GDI+ (pixpsetup: the setup context, then RegistrationPhase2 after [Infs.Always] as
  GUI setup orders them); the account pictures draw. At boot, with XP's start types: NetBT, MRxSmb,
  the Server, the Workstation and the Computer Browser run (one NetBT 4311 per boot: the binding to the
  wireless adapter, which QEMU lacks; not yet seen on a Pi). A share of the Server lists over the
  Workstation (`dir \\127.0.0.1\share`, in32). Local Security Policy opens (Account Policies, Local
  Policies) once gpedit.dll is registered; at setup it does not load (error 126: framedyn.dll is in
  System32\Wbem; pixpsetup now logs its PATH to tell why), by hand it registers. Its other extensions
  (Public Key, Software Restriction, IP Security policies) are not built. logoff.exe is not built.
  Images: in34 kept as `*.in34.img.xz`; in30 as
  `*.in30.img.xz`).
- **Devices (clean install in35, 2026-11-22, QEMU)**: the branch `device-inf` is in the main line. Setup
  installs the devices of the Pi from their INFs (`drivers/inf`): the computer (Raspberry Pi, ARM
  multiprocessor), the four processors, the SD host and the card's disk, the USB keyboard and mouse
  (bcmusb as their function driver under kbdclass and mouclass; typed and clicked through in QEMU), the
  audio, the volume; Device Manager shows no unknown device and no warning. Left as they are: the
  network adapters (their class installer, netcfgx.dll, is not built; the Ethernet adapter is listed by
  its hive entries) and the display (not a Plug and Play driver yet: `device-inf-wip`'s conversion
  stops text setup). Not yet tried on a Pi: a board reports devices QEMU does not (the wireless chip).
  The computer is named MACHINENAME (the setup step's fallback when it cannot read the name; not looked
  into).
  Images: `xp-pi-installed-luna.img.xz` and `xp-setup-sd.img.xz` are in35 (in34 and in30 kept as
  `*.in34.img.xz`, `*.in30.img.xz`).
- **XP's own GUI setup, tried again** (2026-11-22, QEMU, on copies of the disk as text setup leaves
  it, `setup -newsetup` without pixpsetup, each fix put on the disk and the setup run again). In the
  order setup met them:
  - *The assemblies*: setup asked for "the file asms" at `C:\`: syssetup names no platform for ARM
    (`cmdline.c`, `PlatformName` ""), so it looked for `asms` at the root of the source instead of
    `\arm\asms`, and every other file of the source in `C:\` too. The port's cmdline.c has ARM
    (`arm`, printer platform `w32arm`). Then: "SXS Installation Succeed for C:\arm\asms".
  - *The cryptographic providers*: of `[RegistrationCrypto]`, rsaenh.dll returned 80004002: every
    module of Wine registers through `AtlCreateRegistrar` of atl100.dll, which XP does not have;
    winecrt0 now takes the same registrar from XP's atl.dll (`third_party/wine/patches/winecrt0-xp-registrar.patch`).
    initpki.dll (which registers the trust providers of wintrust and installs the root certificates)
    and mssign32.dll were not built: they are now, from the XP tree. **dssenh.dll** (the DSS and
    Diffie-Hellman provider) has no source in any Microsoft tree (the XP tree has `ds\win32\ntcrypto\dssinc`,
    headers only), and Wine's is written over bcrypt.dll, which XP does not have: not built, its
    registration fails (an error setup logs and goes on).
  - *The product catalogs*: setup stopped at "Setup failed to install the product catalogs" (the
    signature of the setup INF invalid, 800b0001, no trust provider). With the providers registered it
    would still fail: syssetup verifies syssetup.inf against nt5inf.cat, and the CD's catalogs are of its
    own x86 files. The card now has catalogs of its own files signed under a test root of the port,
    as a test-signed build of the lab had them: `testroot.cer` in the layout, which syssetup installs as a
    root (`SetupAddOrRemoveTestCertificate`), and nt5inf.cat (the INFs), nt5.cat (every file of the
    source, with what driver.cab holds), ntprint.cat and nt5iis.cat (the same members as nt5.cat: the CD's
    list printing's and IIS's files only), each with the OSAttr 2:5.1 (`tools/xpmakecat.pl`; key and
    certificates in obj/xp/sign, made by `build/make-xpsetupcard.sh`, RSA 2048 and SHA-1, valid 2000 to
    2049). The hash of a PE image is catadmin's (the Authenticode digest); checked against the CD's
    nt5.cat, whose hashes of the x86 images it reproduces. A system with these catalogs trusts whatever
    the port's key signs: the key stays on the build machine.
  - *x86 catalogs*: with the port's catalogs installed, setup asked for MAPIMIG.CAT: syssetup.inf was
    the CD's, the x86 one, whose [ProductCatalogsToInstall] names the catalogs of x86 components
    (Java, MSN Messenger, MAPI migration ...). syssetup.inf is now made for ARM from syssetup.inx
    (`build/make-xptxtsetup.sh`, the platform r), as layout.inf is; made for i the same way it is the
    CD's, line for line. What ARM's leaves out besides the catalogs is x86 code the port does not
    build: OOBE and activation (msoobe), the Files and Settings Transfer Wizard, Java, the DVD and MP3
    codecs, DirectPlay, the Jet drivers of MDAC, Search Assistant (srchui), Compressed Folders
    (zipfldr), the fax component, osuninst, and the INFs of PC devices (battery, APM, IrDA, SCSI).
    When one of them is built its lines go into ARM's through a syssetup.inx.ntdiff. The other INFs of
    the CD on the card are still the x86 ones.
  - *16-bit files*: then AUTOEXEC.NT: syssetup.inx copies the DOS configuration and the 16-bit DLLs
    for every 32-bit platform (@3), and the port leaves the 16-bit subsystem out: for x86 only in the
    port's syssetup.inx (its ntdiff).
  - *Files of components not built*: the INFs setup installs ([Infs.Always]) name 188 files the card
    does not have: MDAC (49), the DirectInput maps of dimaps.inf (41: data files the layout
    has for x86 only, @i), Help and Support (20), the Internet Connection Wizard (17),
    Outlook Express and the Address Book (19), System Restore (6), Internet Explorer's iexplore.exe
    and editors (6), troubleshooters (5), Windows Media Player, its tour and Movie Maker (17), Task
    Scheduler (3), BITS (2), VML, Flash, msinfo32. Each would hold setup at "Files Needed". XP's SkipMissingFiles ([SetupParams] of
    $winnt$.inf) is set only on the disks of the QEMU traces, which then log each file skipped; the
    card has none of it. What becomes of each component (the user, 2026-11-22): built so setup installs
    it: Help and Support, iexplore.exe and the editors, Task Scheduler, msinfo32, the
    troubleshooters, System Restore; and back for ARM from the x86-only lines: OOBE (without
    activation), Compressed Folders (no source in any tree: to be reconstructed from the CD's binary),
    the DirectInput maps. No source in any tree, and left out: VML (vgx.dll), Search Assistant
    (srchui.dll), the Office text converter (msconv97.dll). Left
    out: Outlook Express and the Address Book, the Internet Connection Wizard, Flash (discontinued),
    BITS (mostly for Windows Update); MDAC and Windows Media Player deferred. The optional components of
    `sysoc.inf` (made for ARM from sysoc.inx, `build/make-xptxtsetup.sh`) left x86-only (`@i`): Windows
    Update's (AutoUpdate, RootAutoUpdate); those with no source in any tree (Tablet PC, the FrontPage
    server extensions, DTC, Pinball, Media Center and Freestyle); Outlook Express' (OEAccess) and Windows
    Media Player's (WMPOCM); Message Queuing (msmq, whose setup needs much of MSMQ's own build, and which
    nothing requires); IIS's SMTP service (ims, imsinsnt.dll: nothing else needs it, and CDO sends mail
    through another server; the user, 2026-11-22); and COM+ (com, comsetup.dll) until its catalog is
    rebuilt. Indexing (IndexSrv_System) stays, as long as it builds.
- **Install from the card, run 25** (2026-11-23, QEMU, nothing dismissed automatically): text setup, the setup
  pass and the Welcome screen without an error box (run 24 had stopped at text setup's "msvcrt.dll was not
  copied correctly ... not a valid Windows XP system image": `tools/xpforward.pl` left the checksum of the
  stand-in msvcrt.dll as it was; it now writes it again). Open:
  - *The theme's per-user setup crashed at the first logon of User* (found and corrected 2026-11-23): Active
    Setup runs `regsvr32 /s /n /i:/UserInstall themeui.dll`, and regsvr32 stopped in RtlAllocateHeap, then again
    as it ended: two "regsvr32.exe - Application Error" boxes, and the desktop of User in the classic style.
    Two causes, one on top of the other:
    - *wininet.dll freed with the wrong heap.* wininet defines operator new and delete itself (`common\util.cxx`:
      LocalAlloc and LocalFree) and frees strings `NewString` made with LocalAlloc by `delete`. The port's
      wininet.dll had the operators of msvcrt.dll instead ("LNK4006 ... already defined in msvcrt.lib; second
      definition ignored": the link is `-force:multiple`), so the string went to the heap of the run-time,
      which put a block of the process heap on its own free lists; the process heap then took one of its list
      heads for a free block (gdb: watchpoints on the free list bitmap, then on the header of the block). The
      image was of 2026-11-19, linked before the order of the libraries was set right (LINKLIBS first for a
      DLL); linked today it has its own operators. `build/make-xplib.sh` now also looks after each link
      (`tools/xpownfirst.pl`): an object of a library of the component whose definition lost to the run-time
      DLL is linked as an object, and operator new or delete of a library linked before the run-time is named
      to the linker. Rebuilt: wininet.dll, mobsync.exe and mobsync.dll (`mobutil.lib`, alloc.obj), wintrust.dll
      (`pkiutil.lib`, new.obj: never loaded, no warning). Looked for in every image by the link logs and by
      the imports of the CD's images (an image that imports operator new or delete of msvcrt.dll where the
      CD's imports none): those four and atl.dll, which has no operators of its own. *Not done*: 241 images
      are older than that change of the link order and were not all linked again; a symbol other than those
      operators that a library and the run-time both define would show only in the link log (none does).
    - *No cache configuration for the machine.* The failure path that freed those strings was taken because
      `HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Internet Settings\5.0\Cache` was not there: wininet
      makes it at its first use by an administrator or the system, which GUI setup brings about (run 23 had
      it) and the setup pass of the card, pixpsetup, did not; User, no administrator, cannot make it, and
      wininet fell back to a cache under the directory of temporary files. (Administrator's first logon
      made the key, which is why it had no error.) pixpsetup now has wininet set up its cache once
      (`InitializeInternetCache`).
    With the four images on the disk of run 25 and the profile of User removed, the first logon of User has no
    error and Luna (QEMU).
  - *The setup pass showed a blue screen and nothing else* for 9 to 15 minutes (registering components) before
    the restart to the Welcome screen, and looked as if it had stopped (the user, during run 26). pixpsetup
    now shows a window for the pass (2026-11-23): "Please wait while Setup finishes installing Windows XP",
    the step, what the step is at (the file it registers or copies, the device it installs) and a bar, drawn
    by pixpsetup itself (the common controls are among the things the pass installs). The parts of the bar
    are estimates by step; `pixpsetup.log` now has the seconds of each line, to set them by. Still not there:
    pages for the computer name and the password of Administrator (the card names the user "User").
- **Install from the card, run 26** (2026-11-23, QEMU, nothing dismissed automatically; the card with the
  images above): text setup, the setup pass (9 minutes), the Welcome screen and the first logon of User, on the
  new installation, with no error box: Luna and Bliss. `pixpsetup.log`: "the cache of wininet.dll is set up
  for the machine", and the key is in the hive as GUI setup leaves it; no cache under the temporary files of
  User. The log still names 93 files that do not register, none of it on the screen: 81 that are not
  there (DirectShow, the script hosts and VB run-times, Jet, Agent, Removable Storage), six that are there and
  do not load, a DLL they import missing (amstream, appmgr, dgnet, gpedit, mstime, shmedia), and six whose
  registration fails (eventcls and swprv 0x8000FFFF, presumably for want of the COM+ catalog; userenv, activeds and
  qedit 0x80040154; hlink has no DllRegisterServer). *Open.*
- **Install from the card, run 27** (2026-11-23, QEMU, nothing dismissed automatically; the card of run 26 with
  the window of the setup pass): the same, the pass with its window from the first step to the restart (8
  minutes: the security 30 s, the devices 68 s, the registrations of phase 2 nearly four minutes, the optional
  components over a minute), then the first logon of User and, after logging off, of Administrator: no
  error box, Luna and Bliss for both. `obj/xp/xp-setup-sd.img` is that card. Changed after the run, in the
  tree and not on that card: the parts of the bar set by those times, and the seconds of the first log line.
- **The card runs XP's own GUI setup again** (2026-11-23, evening; the user: errors of the real setup are to
  be corrected, not avoided by another setup). The cards of runs 24 to 27 had gone back to pixpsetup, and
  "no error box" there said nothing of GUI setup. `build/make-xptxtsetup.sh` now leaves
  `SetupCmdlinePrepend = "pixpsetup User"` out of txtsetup.sif (`PIXPSETUP=1` keeps it, for a look at the
  system without setup). What the real setup has shown since, in order:
  - *No billboard*: winntbbu.dll (`base\ntsetup\billbrd`) was never built, and syssetup then shows its
    wizard on a plain background, as runs 22 and 23 had it. Built; the texts of the 32-bit editions for
    ARM (`billbrd.c` chose the 64-bit ones for every machine but x86).
  - *"Internal Setup data structures are corrupted (phase 0)"* (run 28), at once: the winnt.sif of the card
    (the product key, [GuiUnattended]) had no `[Data] MsDosInitiated = "0"`, which GUI setup reads first of
    all; text setup adds it only where there is no winnt.sif. The disks of runs 22 and 23 had their
    `$winnt$.inf` written by a script, with it. `build/make-xpsetupcard.sh` writes it now.
  - *Input dead after "Installing Devices"* (run 29): the INFs of the devices of the Pi (`drivers/inf`) were
    on the source and in no list of files, so not in `%windir%\inf`; setup found no driver for the keyboard and
    pointer controllers, installed them with none, and neither answered again. pixpsetup had read them from
    the source itself. In layout.inx now (the inf directory), and text setup copies them.
  - *A second licence page, no Regional Settings page* (run 29): the winnt.sif had a [GuiUnattended] section
    for the sake of the product key, and GUI setup, unattended (DefaultHide), hides the pages it has no
    question on and asks for the licence itself. syssetup takes the key of the answer file in an attended
    setup too (pid.c, KeyPresent): the file is now [Data] MsDosInitiated and [UserData] ProductKey alone,
    and the wizard is the attended one, without the Product Key page.
  - *No Date and Time Settings page* (run 30): ntoc.dll shows it in every mode, which it tests as
    `OperationFlags & -1`, and the flags of an attended new installation are the "files available" bits
    alone, which `syssetup\ocm.c` sets for x86, IA-64 and AMD64. ARM now has the bit a RISC machine of NT
    had (SETUPOP_OBSOLETE1_FILES_AVAIL), in ocm.c and in sysocmgr's setupdat.c. *Run 31 checks it.*
  - Run 30 (the three above corrected): Regional and Language Options, Personalize Your Software, Computer
    Name and Administrator Password, then Installing Network, Copying files, Completing installation,
    Registering components, Saving settings, the restart and the desktop of Administrator, with no prompt
    for a file and no error box. *Open, in the order of the screen*: no Networking Settings and Workgroup
    pages (not looked into: the adapter is not installed by Plug and Play); no OOBE after the restart
    (`PrepareForOOBE` is x86 code in syssetup.c, the OOBE files are x86 lines of layout.inx, and of OOBE
    itself msobmain.dll is not built and msobcomm, msobshel and msobweb do not link), so no account but
    Administrator, who is logged on at once; no wallpaper; the visual style is gone after the next restart
    (ThemeActive is 1; the logon comes while the services are still starting, which takes over a minute,
    and six of them fail: WebClient for want of its redirector, IPSEC, Protected Storage, Error Reporting,
    Messenger and Distributed Link Tracking for want of their DLLs, error 126); `setuperr.log` has 98 entries,
    79 of them a file to register that is not there.
  - Run 31 (2026-11-23, QEMU; the card `xp-setup-sd.run31.img.xz`, which the user took for the Pi): as run 30,
    with the Date and Time Settings page (the zone Pacific by default) after Computer Name, and the restart at
    its end. System has its Computer Name and Remote tabs. The visual style is there after a restart from the
    Start menu and after a power-off without one; the loss seen on the disk of run 30 (the machine powered
    off in the first session after setup) did not come again and is not explained.
  - **[Infs.Always] is not installed at all** (found 2026-11-23 through the missing wallpaper: no
    `Web\Wallpaper` directory). syssetup opens every INF of the list before it copies anything, and gives the
    whole list up at the first it cannot open (`external.c`, "failed to open inf file ... goto e5";
    setuperr.log: "unable to process some components because the information file msnetmtg.inf ... is
    missing"). msnetmtg.inf, NetMeeting's, is not on the card (nor in the extracted CD data). So none of
    shell.inf, shl_img.inf (wallpapers, account pictures), ie.inf, pchealth.inf and the rest was installed in
    runs 28 to 31, nor in runs 22 and 23 on their disks, and that is also why those runs had no prompt for a
    file: the INFs of components not built never reached the copy queue (runs 22 and 23 had
    SkipMissingFiles besides). In the ARM syssetup.inf the INFs of the components already left out or
    deferred are now x86 lines: mdac.inf, icwnt5.inf, msoe50.inf, wab50.inf, qmgr.inf, mplayer2.inf,
    moviemk.inf, skins.inf, wmp.inf, wmtour.inf, mymusic.inf, swflash.inf, vgx.inf. NetMeeting is left out for now (the user, 2026-11-23): msnetmtg.inf an x86 line too. *Open*: whatever
    file the INFs that stay ask for (wsh.inf, ie.inf, mstask.inf, tshoot.inf, dfrg.inf, msinfo32.inf, axant5.inf, sr.inf, icminst.inf,
    apcompat.inf, shell.inf, shl_img.inf, devxprop.inf, pchealth.inf, sapi5.inf, dimaps.inf).
  - *No network after GUI setup* (the user, a Pi 3A+: no Wi-Fi, and no way to install it; the same in QEMU
    for the Ethernet adapter, setupapi.log of run 30): "Installing Devices" finds no INF for the network
    controllers the HAL enumerates, removes the device the hive had made an adapter of (DIF_REMOVE) and
    installs it again with no driver. pixpsetup had left them as the hive (hivesys.inx) has them. Now
    `drivers/inf/raspinet.inf`, class Net: ARC\LAN9500, ARC\LAN7800, ARC\GENET and ARC\CDC-ETHERNET for
    bcmeth, ARC\BCM43XX-WLAN for bcmwlan, each with the controller number its miniport reads; in layout.inx,
    so text setup copies it to the inf directory (what `$OEM$` and OemPnPDriversPath would do, without
    making setup a preinstallation). *Run 32 checks it* in QEMU (Ethernet); the wireless adapter only a
    Pi can. The entries of the hive for the two adapters are still there, for pixpsetup.
  - *On the Pi* (the user, 2026-11-23, the card of run 31): setup seemed to hang on the blue screen at its
    end, at the restart; QEMU restarts there. After the power-off the card had cross-linked `.PNF` files.
    The SD driver, the FAT driver, scsiport and the firmware of the setup source are the build's, byte for
    byte, and the same as the installed ones; the driver ends each write on the card before it completes
    the request. *Open*, with what the user can tell of the hang (the pointer, the state after the
    power-off, the serial port). Also from the Pi: the time zone list of the page looked short (the registry
    has the 142 zones, each with what the page reads; the list of the page is five rows high in XP's own
    dialog: to be looked at in the next run).
  - *OOBE*: beyond what is said above, `msobmain.cpp`, the source of CObMain (the object the pages of OOBE
    call, some 60 methods and its dispatch table), is in no tree, XP's or Server 2003's: to be written
    from msobmain.h, the other sources of msobmain (12,000 lines, all there) and the pages.
  - *Files setup registers and does not find* (setuperr.log of run 30, 93 files): built since and on the next
    card: psbase.dll and pstorsvc.dll (Protected Storage), msgsvc.dll (Messenger), trkwks.dll (Distributed
    Link Tracking), davclnt.dll, g711codc.ax, scredir.dll, vbisurf.ax. Tried and not yet building: compatui
    (the C++ library of XP's msvcrt), devenum, dxtrans and dxtmsft, dxmrtp, gpkcsp, h323msp, qasf,
    scardssp, slbcsp and slbiop, tdc, tlntsvr, asctrls, ddrawex, diactfrm, dpvacm, dpvoice, dsdmo, dx8vb,
    rsnotify, webclnt (the reflector library), ipsecsvc (oakley.dll, IKE, is in no tree). 49 more have no
    component in the trees by their name (Agent, the Media Player's codecs and DRM, DirectShow's
    quartz, Jet, the VB run-times, Removable Storage, the script hosts).
  - Run 32 (2026-11-23, QEMU): the first run in which GUI setup installs the network itself and processes
    [Infs.Always]. With `raspinet.inf` the adapter is installed at "Installing Devices", so the Networking
    Settings page (Typical) and the Workgroup page appear, the network configuration engine installs the client,
    the server, the packet scheduler and TCP/IP, and the installed system has an address by DHCP, the Server,
    Workstation and Browser services, the administrative shares, and answers an SMB negotiate on 445 and 139
    from the host. (On the installation of run 31 the adapter had been added by hand afterwards, with the
    protocols of the hive bound to nothing: NetBT could not create its device, no SMB.) The desktop has its
    wallpaper. What it showed, each to be gone from the next card:
    - *Copy Error, msconv97.dll*: the text converters of WordPad (Programs, above); the lines of ie.inx and
      layout.inx that name the five are x86-only now, as XP has them for the 64-bit machines (`@3`: they exist
      for no other processor), until they are built.
    - *RUNDLL, "Error loading msnsspc.dll"* and the same for *msapsspc.dll*: the MSN and DPA security packages
      ie.inf registers by RunOnce, binaries of MSN with no source in any tree, for sign-in services that are
      gone; `@3` lines too. x86-only on ARM (ie.inx), not built.
      (The ie.inf of the card had been the x86 file of the CD: `build/make-xptxtsetup.sh` now makes it of ie.inx as
      makefile.inc does, with the version tokens of Internet Explorer; it differs from the CD's by these lines
      and the DriverVer stamp alone.)
    - *MAPI Repair Tool, "GetProcAddress: GetLastError = 127"*: fixmapi.exe did not find FixMAPI in
      mapistub.dll, an image of 2026-11-17 linked without its export list (before make-xplib.sh made a .def of a
      .src with macros). Built again: 239 exports. The same of netui2.dll, which had no export either: its
      three libraries (blt, bltcc, applib) built, 391 KB now. The other 42 DLLs with no export table are
      resource DLLs and display drivers.
    - *One NetBT event 4311* ("the driver device could not be created", c0000034 opening \Device\Tcp) in the
      system log, of the start in which GUI setup runs, five seconds in: the hive starts NetBT before TCP/IP
      there. None in the starts after it. *Open* (the order of the two in the hive setup starts from).
    - `nbtstat.exe` is not built. Services that do not start: WebClient (no mrxdav.sys), IPSEC Services
      (ipsecsvc.dll: oakley is in no tree), Error Reporting (ersvc.dll). MsiInstaller logs error 1711 for Web
      Folders at the first logon (no box). WMI logs that it could not load perfts.dll for its counters.
      setuperr.log: 95 entries (98 in run 30).
  - *Remote Desktop* (the user, 2026-11-23: no connection, nothing in the logs). Two causes.
    Nothing started Terminal Services: on XP the service is a manual start one and winlogon starts it, a minute
    after the start of a workstation (a thread that waits for an event named "winlogon: user logon event",
    then `StartService` and a wait for SERVICE_RUNNING), and tells it of the logon at the console once the
    service has set `Global\TermSrvReadyEvent` (and of the logoff); the W2K source the port has winlogon from
    does neither. Both written into winlogon.c and wlx.c from the code of the CD's winlogon.exe.
    And pressing OK in System Properties ended in "rundll32.exe - Application Error" (RtlpCoalesceFreeBlocks,
    a write to 0): the page of System Restore, srrstr.dll, freed a string twice.
    `return (m_strMount.Length() > 0) ? m_strMount : s_cszEmpty;` (drvtable.cpp, three of them) has a class
    with a constructor from a string and a conversion to one on one side and a string on the other: the
    compiler of 2001 converted the object to the pointer, today's makes a temporary object of it, a copy
    that shares the buffer (CSRStr has no copy constructor) and frees it at the end of the statement. Cast
    to LPCWSTR as it was compiled then. *Not searched for in the rest of the tree*: any `c ? object : pointer`
    of such a class is the same fault.
    Four more causes followed, each found on the installation of run 32 with an RDP client (FreeRDP) on the
    host: (1) *the suite mask*: the kernel of the CD sets VER_SUITE_TERMINAL with VER_SUITE_SINGLEUSERTS where
    TSEnabled is set; the port's ExpSetSuiteMask set the second alone, so winlogon (which tests the first, as
    XP's does) took the system for one without Terminal Services, and winsta.dll answered every caller
    ERROR_APP_WRONG_OS. (2) *The stack modules were not signed*: Terminal Services loads rdpwsx.dll,
    rdpwd.sys, tdtcp.sys and the display drivers of a connection only with the signature the post build step
    of XP gives them (tscert.cmd, tscrtadd.exe; event 1014, "Cannot load illegal module", and the listener
    "Down"). `build/make-xptscert.sh` does that step, with XP's two tools built as host tools and XP's
    imagehlp.dll beside them (Wine's computes another digest of an image), and the card build runs it.
    (3) *Session space in the hardware tables*: the ARM translation buffer (ke\arm\tbarm.c) cached the
    translations of everything above the per-process system region in tables every process shares, session
    space among it. The first Remote Desktop connection creates the second session the port ever had: it was
    given the win32k pages of the first, read its own variables as the other session had them, and the
    system stopped (0xC in RawInputThread: the wait block array NULL; 0xA in KeSetTimer). Session space is now
    cached per process, as user space, and a flush of a session address purges it from every process's
    tables. (4) `qwinsta` and the other session tools needed utildll.dll, which had two names unresolved from a
    library built later (utilsub); built.
    *Where it stands*: Terminal Services starts a minute after the start, `qwinsta` shows the console session
    with its user and "rdp-tcp ... Listen", 3389 answers, a client gets through the connection sequence, the
    security exchange, the channels and the licence, and the session (csrss and winlogon of session 1) is
    created with no stop. Then the connection ends before the server's Demand Active: the winlogon of the
    session exits with EXIT_PRIMARY_TERMINAL_ERROR (0x407: its wait for the connection, the window station or
    the desktop failed), or, with a user name in the connection, runs its main loop and leaves 45 seconds later
    (0x405). *Open*: what fails in the connect of the session (win32k's remote connect with rdpdd.dll, which is
    loaded; winlogon's W2K code against XP's Terminal Services). After such attempts the shutdown of the
    console did not complete (the shell gone, the system still up after three minutes). Fast User Switching
    needs the same.
  - *Remote Desktop works* (2026-11-24, the installation of run 33 in QEMU, FreeRDP on the host): the logon
    dialog of XP in the session, the logon with the name and password the client sent, the desktop with its
    theme, a second connection back to the session after the client dropped, `qwinsta` with the console, the
    listener and the session. What the "session ends before the first screen" above had been: nothing of the
    server. The client had been started without a user name and cancelled the connection itself, or with a
    blank password, which XP refuses over Remote Desktop ("Unable to log you on because of an account
    restriction"), the dialog then leaving after its time. The one fault left was the logon with the password
    of the client ("The system could not log you on"): XP's winlogon asks Terminal Services for the logon
    information of the client by WinStationQueryLogonCredentialsW, the W2K code read it from the configuration
    of the WinStation, which no longer has the password; `WlxQueryTsLogonCredentials` now calls XP's.
    *Differs from XP Professional*: a user at the console who connects as himself gets a session of his own
    beside the console's (XP hands the console session to the client and locks the console; the reverse at the
    console): winlogon takes no part in connecting a session to the console. The Welcome screen does not show
    a user as logged on remotely. *Seen once, not reproduced*: a restart of the system at a console logon after
    two remote connections. Tested again 2026-11-25 on a fresh start, with the
    bugcheck trap set: `logoff 1` from the console ends the remote session, three connections given up before a
    logon leave the console and the listener as they were (the listener does not answer while a session given up
    is being ended, some tens of seconds), and a logon after them reaches the desktop; the shutdown asks "Other
    people are logged on to this computer" as XP does and completes. The hang of the listener and of the
    shutdown seen on 2026-11-23 followed connections made seconds apart and did not come again. The card with
    this: `xp-setup-sd.run34.img.xz` (run 33 and the winlogon change; not installed from again).
  - Run 33 (2026-11-23, QEMU; the card `xp-setup-sd.run33.img.xz`): the pages of the wizard as XP has them (Regional,
    Personalize, Computer Name, Date and Time with the 142 zones in one list by offset, Networking Settings,
    Workgroup), no prompt for an unsigned driver (DriverSigningPolicy = Ignore in the answer file), and from there
    to the desktop of the first start not one dialog: no Copy Error, no RUNDLL or MAPI box. setuperr.log: 94
    entries. The system log as in run 32 (the one NetBT event of the setup start; WebClient, IPSEC Services and
    Error Reporting do not start). The console shuts down normally.
  - *ProfileItems of the component INFs are not made* (2026-11-25, setupapi.log and userenv.log of runs 35
    and 36). In the step of the component INFs ([Infs.Always], the FinishThread of syssetup) every INF with
    a ProfileItems section fails at its first item: "CreateLinkFileEx: Could not create instance of
    IShellLink" (userenv), logged by setupapi as error 14000 (a stale last error) and by setup in
    setuperr.log: ie.inf, dfrg.inf, msinfo32.inf, shell.inf, shl_img.inf, sr.inf. No dialog. So the Start
    menu after setup has 21 shortcuts (those setup's own Start menu step makes: Accessories, Games,
    Administrative Tools) and lacks those of these INFs: Notepad, Command Prompt and Windows Explorer
    (shell.inf), Disk Defragmenter, System Restore, System Information, Internet Explorer's. The same call
    in setup.exe succeeds minutes before (the Start menu step, another thread) and minutes after (seen with a
    breakpoint on CoCreateInstance), and the INFs install with their shortcuts on the finished system.
    *Open*: the result of CoCreateInstance in that step was not caught (the probe of run 36 had spent its
    count before the step); to be read at the next full installation, which are now few (the user: one
    or two a day).
  - *The PiNT groups of the Start menu* (the user, 2026-11-25: never made by the real setup). They were a
    command of `$OEM$\CMDLINES.TXT`, which setup runs only in an OEM preinstallation; the attended wizard is
    not one. pintapps.inf is now installed with the component INFs, and because of the fault above not by
    its ProfileItems there: its [SetupInstall] writes a RunOnce command that installs them
    (`InstallHinfSection DefaultInstall`), which runs in a process of its own. Tested on the installation of
    run 36 by installing [SetupInstall] by hand: 21 shortcuts in PiNT Apps and 13 in PiNT Games. Not yet
    seen in a full installation (that the RunOnce commands of the end of setup include it). A change of an
    INF of the card must come before the catalogs are made: after them, setup stopped with "Setup failed to
    install the product catalogs" (run 35, first attempt).
  - *The volume of the card grows to the card* (the user, 2026-11-25). The image is 4 GB; its FAT32 volume
    is made with 16 KB clusters and with file allocation tables for a card of 256 GB (128 MB of the card;
    `build/make-xpsetupcard.sh`, `tools/xpfatfit.pl`), and the firmware gives the partition and the volume
    the size of the card at the first start (`arcfw/arm/sdcard.c`, SdGrowVolume): no file moves. In QEMU:
    an 8 GB and a 64 GB card grown (fsck.fat finds nothing), nothing done at the second start, text setup
    starts on the grown card. *Not yet seen*: a full installation on a grown card, XP with a FAT32 volume
    of more than 32 GB, a real card. A card of more than 256 GB is grown to 256 GB.
  - *On a Pi 3A+* (the user, 2026-11-25, the card of run 34): GUI setup stops about a minute in, at "Setup
    will complete in approximately 39 minutes", after it copied the catalogs and before the device classes
    (setupact.log and setupapi.log of the card, in pixp-build/pi-logs). Setup is alive: Shift+F10 is logged
    seven times ("Setup invoked the external program ... cmd.exe"), no window appears. QEMU passes that
    point. *Open*: test cards `xp-setup-sd.run37-oldtb.img.xz` (the session space change of tbarm.c taken
    back) with the user; next suspect winlogon's Terminal Services start.
  - *On the Pi 3A+, second card* (2026-11-25, `xp-setup-sd.run37-oldtb.img.xz`: the session space change of
    tbarm.c taken back): setup passes the point where the card of run 34 stopped and runs to "Saving
    settings", so the change is what the hardware does not take (QEMU does): *to be reworked* before
    Remote Desktop can be on a card for a Pi. Then, with about 6 minutes left, a stop 0xD1 (0x16, 2, 0,
    0x80408B20): a read 0x16 into a NULL wait block in the kernel's wait code (KiWaitTest by the layout of
    that kernel, whose map was not kept): an event or timer signalled after it was cleared or freed. Not
    explained. Logs in pixp-build/pi-logs/oldtb.
  - *The DLL cache at "Saving settings"* (the same logs). System File Protection fills dllcache from the
    setup source when the volume has more free space than the paging file and 600 MB (sfc\dll\validate.c).
    The Pi, with 512 MB of memory and a small paging file, has; QEMU's machine with 1 GB did not, so no run
    here ever did it. It took the Pi more than nine minutes and was not done at the stop: of the protected
    files of the list (sfcfiles.dll, XP's own list) 981 were logged "could not be copied into the DLL cache",
    586 of them after a NEEDMEDIA for a file the card does not have. *To do*: the list of protected files
    for ARM, of what the card has; a full installation on a larger (grown) card, where QEMU fills the cache
    too.
- **Reported by the user, 2026-11-23** (on the installation of the pixpsetup card), and what each was:
  - *No Remote tab in System*: remotepg.dll shows its page only where the product suite has the single user
    Terminal Server, VER_SUITE_SINGLEUSERTS, which XP Professional always has; the kernel sets the suite
    mask in exinit.c, which no tree has, and the port's never did. `kernel/ex/exinit.c` (ExpSetSuiteMask)
    now sets it from ProductSuite, TSEnabled and TSAppCompat. The Computer Name tab was missing too:
    netid.dll was not built (its .def exports a C++ function by its plain name, which the librarian of XP
    found among two overloads; named in the port's netid.def).
  - *Add/Remove Windows Components does not open*: sysocmgr.exe was not built (`ocmanage\sysocmgr`: no ARM
    in its "which files are available"). Built; the wizard opens and lists IIS (run 30). *Not tried*:
    installing a component through it.
  - *Local Users and Groups: "Unable to access the computer . The error was: Invalid Syntax"*: the WinNT
    provider of ADSI, adsnt.dll, was not built, nor the LDAP one, adsldp.dll (their pass 0 makes a type
    library with `$(TLB_SWITCHES)`, which the nmake of the port did not define, and imports activeds.tlb,
    which MIDL did not find; adsldp links the C++ classes adsldpc.dll exports by `__declspec`, which the
    import library made of ldapc.def lacked: `tools/xpimplibmore.pl`). Then "Error loading type library/DLL":
    the hive registers `%SystemRoot%\system32\activeds.tlb`, never expanded, and Microsoft's LoadRegTypeLib
    looks for the file name alone when the path fails (NT 4.0 `clutil.cxx`); Wine's did not
    (`third_party/wine/patches/oleaut32-regtypelib-filename.patch`). Works on the disk of run 30: Users and
    Groups listed. activeds.dll still does not register (0x80040154): its DllRegisterServer registers the
    OLE DB binder with the root binder of MDAC, which is deferred.
  - *User Accounts: an icon without a name, and it does not start*: *open*. On the installation of run 30
    nusrmgr.cpl starts `mshta res://nusrmgr.cpl/nusrmgr.hta` and no window comes, with no exception in
    mshta (`mshta about:blank` shows a window): to be traced in the script of the page.
- **The Print Spooler** (2026-11-23): spoolsv.exe was not built, so GUI setup could not start the Spooler
  (StartService error 2, setuperr.log) and nothing could print. Built now with its router and providers
  (`printscan\print\spooler`: spoolss.dll, localspl.dll, win32spl.dll, winspool.drv, the port monitors
  localui, pjlmon, TCPMON/TCPMonUI/TCPMIB and UsbMon, ntprint.dll, inetpp/inetppui, oleprn, bidispl,
  wpnpinst.exe); spoolsv.exe is a PROGLIB, a program with an import library of its exports, which
  `build/make-xplib.sh` now builds. No printer or printer driver has been tried; not yet seen running.
- **Copy Error prompts at Installing Components** (2026-11-23): run 22 stopped at 99 "Copy Error" prompts and
  one "Files Needed" although SkipMissingFiles was set (it covers missing media, not a file a queue fails to
  copy, error 2). Every one was a file not built: the core of WMI (winmgmt, wbemcore, fastprox, repdrvfs, the
  provider host wmiprvse, cimwin32 and the other providers: wbemoc.inf), the tools and drivers of Terminal
  Services (tsoc.inf), the accessories of communic.inf and games.inf, and `shared~1.ini` of netrasa.inf (a
  MISCFILES of `net\ras\ini`). Now built: all of WMI's (the `.mof` files with XP's own mofcomp as a host tool,
  below), all of Terminal Services', `shared~1.ini`. Left out: HyperTerminal, Phone Dialer and Chat (the user)
  and Spider (no source), x86 only in the ARM `communic.inf` and `games.inf` that `build/make-xptxtsetup.sh`
  now makes from their INX. Run 23 (2026-11-23, QEMU): no Copy Error, to the desktop; one Files Needed left,
  licwmi.dll (the licensing provider of WMI, no source in any tree), which the CD's wbemoc.inf names and XP's
  own wbemoc.inx installs on x86 only: `wbemoc.inf` is now made for ARM from it too (without the CD's
  `DriverVer` stamp, which an optional component's INF does not use). Not yet run with it.
- **Terminal Services: the RDP server and Remote Assistance** (2026-11-23). The XP SP1 tree lacks the RDP
  server (`termsrv\drivers\rdp`: rdpwd.sys, rdpdd.dll, tsddd.dll, rdpcdd.sys; `termsrv\rdpwsx`; rdpclip.exe and
  rdpsnd.dll), the server side of device redirection (`base\fs\rdr2\rdpdr`, rdpdr.sys), tscupgrd.exe and the
  remote desktop interfaces (`termsrv\common\remdskidl`). The first ones are Server 2003's, imported and made to
  fit XP's termsrv.dll, termdd.sys and win32k rather than the other way round: XP's WINSTATIONCLIENT has no
  ActiveInputLocale (rdpwd does not set it), XP's termdd never sends IOCTL_ICA_STACK_QUERY_LOCALADDRESS, XP's
  EngFreeSectionMem returns nothing, rdpdr uses XP's RDBSS (RxNewMapUserBuffer, the CACHEING flags), rdpwsx
  XP's random bits (TSRNG_GenerateRandomBits); what was added to XP's own headers changes no layout XP uses
  (bUseSmartcardLogon, a bit of an existing word of TS_LOAD_BALANCE_INFO; TS_PERF_DEFAULT_NONPERFCLIENT_SETTING),
  and `termsrv\inc\tgcc.h`, which nothing of XP includes, is 2003's. The interfaces of Remote Assistance are
  XP's own: Server 2003's IDL has other interface ids, so `remdskidl` is the port's sources file over the
  `*_i.c` XP published (`public\internal\termsrv\inc`), and RDCHost.tlb is the type library of the CD's
  rdchost.dll. Everything links with all its imports there; *not tried yet*: a Remote Desktop connection to
  the Pi or QEMU, Remote Assistance.
- **QEMU's USB host and the freed receive buffer** (2026-11-23): GUI setup stopped with 0xC5/0xA in the pool
  code (a free list link of 0x02000004 or 0x0060DD86) some minutes after "Installing Devices", seen whenever
  audstub.sys was installed. The bytes were an Ethernet frame: setup restarts the network adapter, bcmeth
  closes its pipes and frees its receive buffer, and QEMU's DWC2 (`hw/usb/hcd-dwc2.c`, through 11.1.1) went on
  polling the bulk IN endpoint of the channel it was told to disable, then wrote slirp's next frame (an IPv6
  router advertisement) to the freed page. Corrected in QEMU (`build/qemu/hcd-dwc2-chdis.patch`, which
  `build/portable-qemu-image.sh` applies to the QEMUs it builds) and guarded in bcmusb.sys (`UsbClosePipe` leaves
  the halted channel a transfer of no length), for the QEMUs without the correction: Homebrew's, which the
  macOS package bundles, and a distribution's. Not sent to the QEMU project. A Pi's core stops a disabled
  channel, so the fault was the emulator's alone. Why it showed only with audstub.sys installed was not established (the
  frame comes minutes apart and harms only a page the pool has reused).
- **Root certificates and SHA-2**: XP's own third-party roots (initpki's `certs\authroots.sst`, of
  2002) have mostly expired, and with Windows Update left out nothing would replace them (XP's root
  update, the RootAutoUpdate component, fetches them from Windows Update). Setup instead installs those
  of Mozilla's root program today (curl's cacert.pem of 2026-11-05, `third_party/mozilla-roots`,
  `tools/xpsst.pl` in initpki's makefile.inc) into the local machine's AuthRoot store, each trusted for
  server authentication. Microsoft's own roots (`certs\roots.sst`) are XP's, unchanged. crypt32 knows
  SHA-256, SHA-384 and SHA-512 and RSA signatures with them (`oidinfo.cpp`, as Server 2003 SP1 and XP
  SP3 have them), verified in rsaenh's provider of type PROV_RSA_AES. Not done: **elliptic curves**
  (ECDSA, the 39 roots of an EC key in the bundle are left out: XP has no ECC provider, and Wine's
  is written over bcrypt.dll), **TLS 1.1 and 1.2** (schannel.dll, XP's own code linked by the build file of Server 2003, whose `lsa\domestic` XP's tree lacks, speaks SSL 3.0 and TLS 1.0, so
  most sites of today still refuse Internet Explorer's connection whatever the roots), SHA-2 in
  Authenticode (wintrust) and in the legacy CryptVerifyCertificateSignature (the Ex form, which chains
  use, has it). The disallowed store is XP's.
- **Left out on purpose**: Windows Update and Automatic Updates (wuaucpl.cpl, wuauserv/wuauclt,
  wupdmgr.exe), which the port will not use (the user, 2026-11-22). NetWare support and the camera driver of the
  Toshiba Tecra 750, an x86 laptop (the user, 2026-12-11), on both ports: nwapi32.dll, nwapi16.dll, nwc.cpl, nwcfg.dll,
  nwevent.dll, perfnw.dll, the two NetWare providers of ADSI (adsnw.dll, adsnds.dll), nwdoc.chm/hlp, tsbvcap.sys and
  tsbvcap.inf. Their components are out of `build/xp-components.lst`, their lines out of layout.inf and txtsetup.sif
  and the classes of the two providers out of the hives (`build/make-xptxtsetup.sh`). The redirector and the service
  of the client were x86 only in XP itself, so none of it could reach a server. Still built: the IPX pieces of
  routing (nwlnkflt.sys, nwlnkfwd.sys, rtipxmib.dll, ipxmontr.dll, ipxpromn.dll) and the two NetWare libraries
  inside netcfgx.dll (nwclicfg, nwlnkcfg), which its link needs. Wireless Zero Configuration (WZCSVC) and its
  NDISUIO protocol, which network setup installs on XP as mandatory defaults (`netsetup\edc.cpp`): the Pi's
  wireless is set up by its firmware (config.txt) and shown to XP as an Ethernet adapter (the user, 2026-11-22). Not control panels of SP1, so not
  missing: netsetup.cpl (the Network Setup Wizard's, SP2; SP1 starts the wizard as hnetwiz.dll),
  firewall.cpl, wscui.cpl and bthprops.cpl (SP2). Control panels of SP1 not built yet: joy.cpl (Game
  Controllers), nusrmgr.cpl (User Accounts: an HTML application, needs mshtml.dll, whose source,
  inetcore\mshtml, is in the tree but not built), sapi.cpl (Speech); irprops.cpl (infrared: the Pi
  has none); keymgr.cpl is the server's.
- **Resource-only DLLs of the CD with no source in any tree** (`build/make-xpcdresdlls.sh`, the list
  `build/cdresdlls.txt`): rebuilt for ARM with the CD's resources and no code, as xpsp1res.dll is; so
  far Microsoft Agent's 24 language DLLs (agt*.dll), which intl.inf installs. Of the files the card
  lacks, 239 are resource-only on the CD: 128 have their source in the tree (to be built from it),
  111 do not (Agent's, the languages of xpsp1res, spra*.dll, stdole2.tlb and stdole32.tlb, and those of
  MDAC, Windows Media Player, msxml and the Connection Wizard).
- **Task Scheduler** builds (mstask.dll, schedsvc.dll, mstask.exe, mstinit.exe; admin\services\sched);
  not yet run.
- **logoff.exe** builds (termsrv\admtools\logoff with utilsub.lib); not yet run.
- **Raspberry Pi 4: STOP 0x0000007B** (0xF4B0B678, 0xC0000034; the user, 2026-11-22), **fixed** (af64f1a,
  seen booting on the user's Pi 4B 1 GB): on a BCM2711 the EMMC2, which holds the card, and the EMMC,
  which holds the wireless chip, interrupt on one line of the GIC (SPI 126). The firmware described
  both devices with it as exclusive, and the HAL made every resource exclusive, so XP's arbiter gave
  the line to the wireless controller and never started the SD card's adapter (NT 4.0, which has
  no arbiter, PiNT, boots with the same description; QEMU's Pi 4 has no wireless chip). The firmware
  now calls the interrupt shared on a BCM2711 and the HAL keeps it so; bcmemmc and bcmwlan take a
  shared line. Found with `sd_trace=1` of config.txt: the firmware adds the load options SOS and
  SDTRACE, and bcmemmc writes its steps to the PL011 (the serial port) directly.
  With this firmware and HAL the user's Pi 4B, Pi 3, Pi 3A+ and Pi Zero 2 W boot (2026-11-22). One boot of
  the Pi 3A+ with them stopped once at STOP 0x1E (a breakpoint, DbgBreakPoint, of a caller the stop did
  not name) after the splash screen and did not again; the kernel now records the caller of such a
  breakpoint in the fourth parameter (trapc.c), should it come back. The Pi Zero W and the Pi 1 cannot
  run the port: ARMv6 (ARM1176), and the port is ARMv7.
- **Windows Time** sets no limit to the correction of the clock for a computer not in a domain
  (`MaxPosPhaseCorrection`, `MaxNegPhaseCorrection` 0xFFFFFFFF, w32time register.cpp; XP: 54000 s,
  15 hours, which domain members and controllers have unlimited already): a Pi keeps no time while
  it is off and boots far from the time of its server, which XP's limit made w32time refuse.
  The two values are in the hive from text setup on as well (hivesys.inx), before the service first
  runs.
- **Time zones of today** (the user, 2026-11-22: "update ALL of the timezones ... 25+ years of time zone
  changes"; a change to Windows' own data, made on purpose). XP SP1's 74 zones are of 2002: more than
  half of their rules have changed since (the US and Canada in 2007; Russia, Mexico, Brazil, Iran, Iraq,
  Turkey, Belarus, Kazakhstan no longer keep daylight time; Samoa crossed the date line; Sri Lanka,
  Novosibirsk, Chile, Egypt, Israel, Australia, New Zealand, the EU's eastern zones, Greenland), and
  Windows has 142. `hivesft.inx` now has all 142 (`tools/xptimezones.pl`): the zones of Windows today
  (Unicode CLDR `windowsZones.xml`), each one's rule computed from the IANA tz database 2026f for the
  years 2028 to 2047. Among them Canada's of 2026: British Columbia Standard Time (UTC-7), Alberta
  Standard Time (UTC-6, Alberta and the Northwest Territories), Manitoba Standard Time (UTC-5), all
  without daylight time, and Yukon Standard Time (UTC-7 since 2020). XP's own 74 keys are kept, with
  their Index (setup's IndexMapping) and MapID (timedate.cpl's map), and take today's rules and display
  names; the three Windows renamed take their successors' (Mexico Standard Time, Mexico Standard Time 2,
  Mid-Atlantic Standard Time). Display names keep XP's "(GMT+hh:mm)". What XP cannot say: one rule a
  zone for every year (Windows' "dynamic" rules came with Vista), so a zone whose rule is not "the n-th
  weekday" misses a few years of the twenty: Greenland and the West Bank 4, Israel 3 (the report of the
  tool lists them); and a system already installed keeps the rule of its own zone in
  `Control\TimeZoneInformation` until the zone is chosen again in Date and Time. The same tool makes a
  .reg for an installed XP, and for NT 4.0 and 3.5 (PiNT) their timezone.ini (regini) or a .reg of NT
  4.0's 51 keys, mapped the same way (GMT, Lisbon Warsaw, Czech, GFT, Sydney, Bangkok, Saudi Arabia
  Standard Time to today's).
- **Components of GUI setup's registration not built or not complete** (2026-11-22, the shell, IE,
  printing and imaging part of what setup could not register):
  - *dxtrans.dll and dxtmsft.dll* (Trident's DirectX Transforms, `inetcore\mshtml\src\dxt`): the core
    library of dxtrans, `dxt\core\src` (`dxtsrc.lib`), is in neither the XP nor the Server 2003 tree;
    dxtmsft.dll imports dxtrans.dll. Neither is built; filters and transitions of web pages
    (`filter:` styles, HTML+TIME transitions) are not there. Only the import library of dxtrans is
    made (`IMPLIB=1`, of its .def).
  - *compatui.dll* (the Program Compatibility Wizard's page control, `windows\appcompat\compatui`) links
    the static C and C++ run-time (USE_STL without USE_MSVCRT: `libcp.lib`, `libc.lib`); the port has
    only NT 4.0's static libc, which lacks what XP's C++ library takes of it (`_Getctype`, `_Tolower`,
    `btowc`, `wctob`, `std::_Locinfo`), and no ARM `libcp.lib`. It needs XP's static C++ library
    (`base\crts\crtw32\stdcpp\stp` with `libw32\lib\stp`) built for ARM against that state, as
    msvcp60.dll was. Not built.
  - *rsfsaps.dll* (Remote Storage's file-system proxy, `base\fs\hsm\idl\fsaps`): MIDL of the Remote
    Storage interfaces (`base\fs\hsm\types`) stops at the `USN` of `winioctl.h`, which `rmsint.idl`
    imports as a C header. Not built; Remote Storage is not part of XP Professional's use.
  - *mstime.dll* (HTML+TIME) is built, but imports `DirectDrawCreate` of ddraw.dll, which is not built
    (only an empty image of a failed link). *appmgr.dll* (Group Policy's Software Installation snap-in)
    imports msi.dll, which is built now (below).
  - *Windows Installer* (`admin\darwin\src`, 2026-11-23): msi.dll, msihnd.dll (with its JPEG library),
    msiexec.exe and msisip.dll are built, Unicode only, with every import there. Not built:
    *msimsg.dll*, the message strings of every language (`msitools\msimsg`, resources alone): its
    recipe writes into a `$(MSG_OBJDIR)` that nmk resolves without the `unicode` of `MSI_SUBDIR`, so
    genmsgrc.prl finds no directory to write in. The CD's x86 copy is not taken. Also not built:
    *msiauto.dll*, the internal automation DLL, which XP does not ship (its `auto.res` needs makeodl, a
    host tool of `buildtools`); and the ANSI, legacy and Windows 9x builds, which XP does not use.
    On ARM, Windows Installer accepts a package of any platform, as on Alpha (`engine.cpp`), and writes
    its scripts as ARM ones (`PROCESSOR_ARCHITECTURE_ARM`); its allocator aligns to 8 bytes, as on
    Alpha. Not run yet.
- **Components of GUI setup's registration not built: DirectX, DirectShow, TAPI** (2026-11-23, the
  multimedia and networking part of what setup could not register; the other 59 of that list are built,
  DirectSound, DirectMusic, DirectPlay 8, DirectInput, DirectAnimation, TAPI 3, IAS, the MMC snap-ins
  among them). Each lacks a source no tree has; none has a stand-in:
  - *ddraw.dll* (DirectDraw): its software blitter, the HEL (`dd\ddraw\ddhel`, which the dirs file names:
    `junction.h`, `InitializeJunctions`, the `g_rgjunc` tables), is in neither the XP, the Server 2003 nor
    the Windows 2000 tree; the rest of `dd\ddraw\main` compiles. Not built. amstream.dll (DirectShow's
    multimedia streams) is built but imports `DirectDrawCreate` of it, as mstime.dll does.
    ddrawex.dll (`multimedia\directx\ddrawex\daytona`) compiles, but its link stops at
    `AcquireDDThreadLock` and `ReleaseDDThreadLock` of ddraw.dll's `ddrawp.lib`: not built until
    ddraw.dll is.
  - *dsdmo.dll* (DirectSound's effects) links but for the I3DL2 reverb, Creative's `eaxreverb.lib`
    (`multimedia\oem\binary_release\creative\I3DL2`), a binary library in no tree. Not built.
  - *diactfrm.dll* (DirectInput's action mapper UI) and *dx8vb.dll* (DirectX 8 for Visual Basic) link
    D3DX 8 (`d3dx8.lib`, which the trees have only for x86 and IA-64); dx8vb also imports d3dxof.dll,
    whose source is in no tree. Not built. dx7vb.dll is.
  - *dxmrtp.dll* (the RTP filters of TAPI 3, `net\tapi\skywalker\filters\dxmrtp`): its audio filters
    and codecs (G.723.1, Siren, `tpaudcap`, `tpauddec`, `tpaudenc`, `tpaudren`, `tpaudmix`, `enchdler`,
    of a `skywalker\filters\audio` the dirs file names) are in no tree. Not built; TAPI 3's conferencing
    has no media streams.
  - *h323msp.dll*: XP builds it of `net\tapi\skywalker\h323\msp`, which neither the XP nor the Server
    2003 tree has. `skywalker\h323msp` in the tree is an older one, over the RTP filters of
    `net\tapi\litesabr` (`amrtpss.h`), not XP's; not built either.
  - *qasf.dll* (DirectShow's ASF reader and writer) works over the Windows Media Format run-time,
    wmvcore.dll, deferred with Windows Media Player: not built. *iuctl.dll* is Windows Update's control:
    left out with it.
  - Built, but not as XP's in a detail: msvcirt.dll (the old iostream library, for sdpblb.dll) does not
    export the deleting destructors (`??_E`, `??_G`) that XP's compiler exported from its classes; the
    ARM images that link it do not import them. snmpsnap.dll and IpsmSnap.dll export the classes of their
    `tfscore` library besides XP's four entries.
- **WIA and imaging left out** (the user, 2026-11-22: nobody will use this XP as a daily driver). GUI
  setup neither copies nor registers Windows Image Acquisition on ARM: its files (wiaservc, wiascr,
  wiadefui, wiashext, camocx, wiavusd, wiasf.ax, wiavideo, photowiz, wiaacmgr, wiadss, wiafbdrv,
  wiamsmud, wiatwain.ds, fsusd, ptpusb, ptpusd) and registrations are x86-only (`@i`) in the port's
  layout.inx and syssetup.inx, and sti.inf is made for ARM (`build/make-xptxtsetup.sh`, sti.inx.ntdiff)
  without the WIA service (stisvc and its RunOnce installation by sti_ci.dll), its event source, the
  AutoPlay handler for pictures, the WIA video and file-system drivers and the wizard's events. The Still
  Image class itself stays (sti.dll, sti_ci.dll, the Image device class). Some WIA DLLs were built
  before the decision (obj/xp/image) and are simply not on the card. The made sti.inf has no DriverVer
  stamp, like the port's other generated INFs.

## State of 2026-11-26 (after the full rebuild; run 42)

- **A full rebuild lost 32 files of the card** (advapi32, shell32, logonui, sxs among them) and put stubs in
  place of oleaut32.dll and winlogon.exe; found by comparing the card with run 41 (`tools/xpcardcmp.pl`,
  `build/build-xp.sh compare`), which the card step now does itself, and stops. The causes, each corrected:
  two components that write an image of another (the fusion `oleaut32` forwarder, `sunlogon` whose target
  is winlogon: off the list, and `make-xplib.sh` now refuses a component that would write the image of
  another); `ntlib` fed a library to itself where a rule copies it (five libraries of shell\lib never
  written, counted as built); a library of OBJLIBFILES taken by its name alone, the first `common.lib`
  found (appmgmt.lib without its own, advapi32 unresolved); the import library of Wine's msxml2 in place of
  XP's msxml2.lib of GUIDs (wmic); a type name sxsinstall.cpp alone defined, which the compiler of today
  drops from its object (now in sxsinstall.h). Run 42 (QEMU, the card `xp-setup-sd.run42.img.xz`): XP's
  GUI setup to the desktop with no dialog; setuperr.log 87 entries (94 in run 33).
- **Windows Update is out entirely** (the user, again): all of `enduser\windows.com` off the list and barred
  in `tools/xpgapcomps.pl`; layout.inx has setup copy none of cdm.dll, iuctl.dll, iuengine.dll, wupdmgr.exe,
  au.inf, wuau.adm, wuauhelp.chm; no Start menu shortcut, no registration of iuctl.dll (syssetup.inx).
  *Not verified by an installation yet.* `newdev.dll` loads cdm.dll by name when it looks for a driver (LoadLibrary,
  miscutil.c); what the Found New Hardware wizard does without it has not been tried.
- **cmdline.lib is the source of Windows Server 2003** (`ported/admin/cmdline/lib`): XP has the library only
  built for x86. Its structures are XP's and of the 211 functions of XP's library it lacks six, written in
  `xpcompat.c` from XP's header and the x86 objects (GetAsUnicodeString, GetAsMultiByteStringEx,
  LoadResString, GetResStringEx, StringCompare, WNetShowLastError). The programs of XP that link it
  (tasklist, taskkill, systeminfo, schtasks, getmac, gpresult, openfiles, driverquery, bootcfg,
  eventcreate, eventtriggers) take the string resources of 2003 (`public\internal\admin\inc\cmdline.rc`:
  XP's and nine more). XP's programs did not work with it: its parser (VerifyParserOptions) refuses option tables
  XP's library took, three options with CP_USAGE in getmac ("The parameter is incorrect"). **The programs are
  those of Windows Server 2003 as well** (the user, 2026-11-26): tasklist, taskkill, systeminfo, schtasks,
  getmac, gpresult, openfiles, driverquery, eventcreate, eventtriggers and the event trigger provider,
  `ported\admin\cmdline\*`, `base\fs\utils\openfiles`, `driverquery`, `sdktools\cmdline\*` (taskkill in XP's
  directory `kill`), with 2003's cmdline.h in `public\internal\admin\inc`. On the installation of run 42
  (QEMU): tasklist, systeminfo, getmac (slow: most of a minute), schtasks and eventcreate work; openfiles after its test for "x86" in the
  processor name also takes ARM lists local files and ends "The specified module could not be found" for
  the remote ones (not traced); driverquery, gpresult,
  eventtriggers, taskkill and `tasklist /m` not tried since WMI works. **bootcfg is left out**: 2003's uses
  the driver entry services of its kernel (EFI), and it edits boot.ini, which a system started by the ARC
  firmware does not have.
- **Korean IME 2000, the Chinese IMEs, the Japanese and Korean keyboard layouts** build and are on the card
  (the images of I386\LANG the port builds, `build/make-xpsetupcard.sh`). *Not installed or tried*: intl.inf
  is the CD's, and it also names the Japanese IME, MS Pinyin and New Phonetic, which no tree has the source
  of (deferred by the user), so "Install files for East Asian languages" will ask for files.
- **IIS**: asp51, the W3 server, comprop, the WAM registration and its proxy, w3ctrs, the log scripting
  object and the ASP components compile and link; asp51 (CreateActivityInMTA, MTSCreateActivity), w3svc
  (CLSID_MSAdminBase_W and C++ names), certwiz, httpext and a few more still have unresolved names and are
  not on the card. The IIS 6 variant of wamreg is built only for the files its MIDL pass makes.
- **The emulator of the build's ARM tools stops now and then** on an assertion of its own
  (`thumb_tr_translate_insn`, about one build in fourteen): `ntver` and MIDL are run again when it does.
- **Still with unresolved names, as before the rebuild** (65 images left off the card): the DirectX 7
  rasterizer and ddraw, opengl32, kerberos (smart card helpers), IPsec's oakley, rasppp, the NetWare client,
  netsh's helpers (ifmon, ipmontr, rasmontr, dhcpmon), tcpip6, cmdial32, ntfs.sys of this tree and others:
  `obj/xp/image/*.unresolved`, `build/build-xp.sh unresolved`.
- **WMI answers queries** (wmic, tasklist, systeminfo), after three faults found on 2026-11-26:
  - *Arguments of an interpreted RPC call on ARM.* MIDL writes stack offsets for x86; ARM aligns a 64-bit
    argument, or a structure by value that holds one, to eight bytes, so it and every argument after it were
    read four bytes off: `_IWmiProviderFactory::GetProvider` (a structure with a 64-bit handle first) wrote
    through a wrong [out] pointer, 0xC0000005 in NdrClientZeroOut, for every query. `com\rpc\ndr20\arm\armargs.cxx`
    places the arguments between the two layouts, for the stubless client (stblsclt.cxx) and before Invoke
    in NdrStubCall2 (srvcall.cxx). *Not done*: float and double arguments by value (ARM passes them in the
    floating point registers): a procedure with one is left as before; the old interpreter (NdrClientCall,
    NdrServerCall), the asynchronous calls and the call frames of COM+ (ole32 txf\callframe) are not
    covered; a union by value is taken as aligned to four.
  - *The order of the C++ constructors of an image.* XP's linker gets the objects of a component in the order
    of SOURCES, and that is the order its global objects are constructed in; the build here packed them by
    name. cimwin32.dll (MainDLL.cpp first: the resource manager the 200 providers use as they are
    constructed) faulted in LoadLibrary and was never registered, without a line in setuperr.log: "Provider
    load failure". `make-xplib.sh` now gives the objects in the order of SOURCES. **Every C++ image linked
    before 2026-11-26 23:00 still has the old order** until it is linked again: a full relink is due, and may
    change the behaviour of others.
  - cimwin32.dll was registered by hand on the test disk (regsvr32); *whether GUI setup registers it now is
    for the next installation to show*.
  - wmic prints "compilation error: element stylesheet / xsltParseStylesheetProcess: document is not a
    stylesheet" after its output: its XSL formatting, through msxml3 of Wine. Not looked into.
- **dbghelp.dll** is built (XP's source, `sdktools\debuggers\imagehlp\dbghelp`, with the minidump library):
  tasklist and taskkill import EnumerateLoadedModules from it. **No program database is read** (nodia.c:
  the DIA libraries exist for x86, ia64 and amd64 alone; also our .pdb files are written by a linker twenty
  years newer than that reader): symbols come from export tables and the older formats. CompareRE, the name
  mask comparison of msdia20, is written anew from the documented syntax (not compared with the original).
  **No stack walker for this port's code**: StackWalk has none for machine 0x1c4; the walkarm.c of Windows
  Server 2003 is for Windows CE's ARM code and unwind data and was not taken. Dr. Watson, ntsd and savedump
  still need dbgeng.dll. Minidumps for ARM: compiled (the ARM of XP's source is Windows CE's), never written
  or read; dynamic function tables are not put in one.
- **The relink for the order of the constructors is a command** (2026-11-27): `build/build-xp.sh srcorder` finds
  the images whose C++ initializers come from more than one of their own objects (`tools/xpsrcorder.pl`, from the
  maps) and builds the component of each that has no mark in `obj/xp/cache/srcorder` (left by every build since
  the order of SOURCES is kept): 112 components, built; a second run finds none. mfc42.dll, mfc42u.dll and
  msvcp60.dll are such images too and are made by scripts of their own, which were not changed: *their order
  is still that of those scripts*.
- **The cache key** holds a recipe date (`XPLIB_RECIPE` of make-xplib.sh) in place of the text of the build
  scripts, which made every stamp stale at each correction of a script; a build with NOCACHE=1 is recorded;
  `all`, `prime` and `srcorder` take the IIS and language queues with the list. 2157 of 2440 components are in
  the cache after the prime of 2026-11-27.
- **On a real Pi the first start after GUI setup hung twice and was reset by force** (reported by the user,
  2026-11-27): once at "Applying computer settings" and once at the plain blue screen that follows it, before
  the first logon. In QEMU both pass by themselves (the blue screen about two minutes, runs 42 and 43). *Not
  yet known*: which card it was, how long it stood before the reset, whether the same start hung at both or
  two different starts did, and what the serial console said. Both screens are winlogon before a user is
  logged on: services starting and the machine policy, then the profile of the first user and the RunOnce
  commands of setup (the Start menu groups among them). Nothing here separates a start that is very slow on
  an SD card from one that never ends; the open stop in KiFindReadyThread (the diagnostic kernel) and the
  faults only real processors show are the other candidates. To do: a serial log of such a start on the Pi
  (tools/serialterm.pl), with the time each screen stands.
- **Run 43** (2026-11-27, QEMU, the card after the relink for the order of SOURCES, with ScummVM and without
  Windows Update; `xp-setup-sd.run43.img.xz`): XP's GUI setup from the card to the desktop with no dialog and
  no key pressed by hand (the six pages of the wizard answered by `pixp-build/scratch/wiz2.sh`, which knows
  each by its title band and stops at any other window). setuperr.log 85 entries (87 in run 42: iuctl.dll and
  CmdEvTgProv.dll no longer fail). On the installation: tasklist works with nothing registered by hand (setup
  registers cimwin32.dll now); the PiNT Games group has scummvm; no file of Windows Update in system32 or inf.
  - *The blue screen before the first logon stood six minutes* (a little over one in run 42), with regsvr32,
    msiexec, Explorer and a svchost at work: the RunOnce commands of setup at the first logon. Longer on an
    SD card: see the hang reported on a real Pi above.
  - *wmic's first run took seventeen minutes* ("Please wait while WMIC is being installed"; three the day
    before on the disk of run 42), the WMI service busy throughout, and it then printed only "compilation
    error: element stylesheet / xsltParseStylesheetProcess: document is not a stylesheet": the query answers
    (no error code) and its XSL formatting, through msxml3 of Wine, prints nothing. Neither looked into.
  - Not tried in run 43: the limited account User, the network, the other programs.
- **After run 43, on its installation** (2026-11-27): driverquery, gpresult (90 s), tasklist, getmac and, it seems,
  taskkill work. **`tasklist /m` hangs**: the modules of smss, csrss and winlogon are listed, then nothing for
  services.exe, the processors idle. dbghelp's EnumerateLoadedModules asks ntdll (RtlQueryProcessDebugInformation,
  sympriv.c), which starts a thread in the process asked about and waits for it: that thread does not come back
  from services.exe. Not traced: whether it is services.exe alone, and where its new thread stands.
- **wmic prints again** for its usual formats: XP's stylesheets for TABLE, LIST and VALUE are in the XSL of
  Internet Explorer 5 with VBScript (xmlns:xsl="http://www.w3.org/TR/WD-xsl"), which Wine's msxml3 does not
  transform. `ported\admin\wmi\wbem\tools\wmic\wmiclitableformat.xsl`, `wmiclitableformatnosys.xsl`,
  `wmiclivalueformat.xsl`, `texttablewsys.xsl`, `textvaluelist.xsl` are XSLT 1.0 that write what the scripts wrote
  (tried with xsltproc on the host). *Still XP's and still failing*: `mof.xsl`, `wmiclimofformat.xsl`
  (/format:mof), `xml.xsl`, `texttable.xsl` (which also sets numbers right and writes them with separators).
- **sfmapi.dll** (the client of File Services for Macintosh, which openfiles loads for the files opened from a
  Macintosh) is built, with the interface and the server it takes an object of (`net\sfm\afp\service`).
- A component may place a data file of MISCFILES over the one it placed before (`obj/xp/cache/owner`); until
  2026-11-27 a changed stylesheet or INF of a component never reached obj/xp/image again. TAKE=1 for the first time.
- **eventtriggers** said `"CmdTriggerConsumer" class is not registered with WMI` (run 43): obj/xp/image held
  XP's `evtgprov.mof` beside the provider and the tool of Server 2003, whose class has the methods
  CreateETriggerEx, DeleteETriggerEx and QueryETriggerEx the tool asks for (WBEM_E_NOT_FOUND, which the tool
  words that way). The same MISCFILES fault as the stylesheets. `build/build-xp.sh misc`
  (`tools/xpmiscaudit.pl`) names every component with such a file and builds it again; it found this one alone.
  On the installation of run 43 with the MOF compiled again: /create, /query (the trigger listed) and /delete work.
- **wmic, the other stylesheets**: `mof.xsl`, `wmiclimofformat.xsl` and `xml.xsl` are XP's with their tests in
  XSLT 1.0; `texttable.xsl` is written anew (numbers with separators, set to the right). Tried under Wine on the
  host. In all of them a line end comes from a variable (`select="'&#10;'"`): MSXML and Wine's msxml3 load a
  stylesheet without the text nodes that are white space alone, so `<xsl:text>&#10;</xsl:text>` wrote nothing
  and a table came out as one line. And WMIC prints nothing at all of a result without a line end in it
  (DisplayLargeString takes the length of the first line as zero): that was the empty output of 2026-11-27, and
  why the HTML of mof.xsl and xml.xsl has a line end after each DIV. On the installation: TABLE, VALUE, the
  default of `get`, and texttable print as on XP.
- **`tasklist /m` took twelve minutes because the machine was "Unknown"** (found 2026-11-27 after the user asked
  why it should take so long at all). cimwin32 had no name for the ARM processor in Win32_ComputerSystem.SystemType
  ("Unknown"); tasklist and taskkill of Server 2003 take every machine that is not "X86" for another platform and
  ask WMI for the modules of each process (ASSOCIATORS OF {process} WHERE ResultClass = CIM_DataFile) where they
  would call dbghelp. The provider says "ARM-based PC" now (`providers\computersystem.cpp`), the two tools take
  that for their own 32-bit platform (`wmi.cpp` of each). On run 45's installation with the three files put
  there: two minutes where it was twelve; SystemType reads ARM-based PC. *What follows was written before that
  and blamed the kernel alone.*
- **Slow, not hung: `tasklist /m`, the first run of wmic, gpresult** (2026-11-27, run 44 and the installation of
  run 43). `tasklist /m` ends after some ten minutes; "at services.exe it stops" was impatience. Sampled through
  gdb, two thirds of what the four processors do at such a time is the acquiring of kernel spin locks: KiTbLock
  from KiFillTb, KiInstallTbEntry, KiSwapAddressSpace (`kernel\ke\arm\tbarm.c`: one lock for every miss of the
  software-filled tables, on every processor), and the queued locks of the dispatcher. The host ran at a load of
  11 on 6 cores that afternoon (two of these emulators and other work), so a processor that holds the lock is
  often not running at all while the others spin (the loops do `yield`). *Not measured on a quiet host or on a
  real Pi; whether KiTbLock needs to be finer is open.* The times of that day (28 minutes from the restart after
  setup to the desktop, wmic's first run over 7 minutes) are of that load.
  - `tasklist /fi "imagename eq services.exe"` (with /m or without) answered "No tasks are running which match"
    twice: on run 43's installation while another tasklist ran, and as the first query four minutes after a boot
    of run 45. Six in a row a little later all list it. The WMI query ends without a row now and then (tasklist
    asks Next with a second of patience and takes WBEM_S_FALSE for the end); where the early end comes from is
    not traced.
  - The tools for such a state: `scratch/vm/threads.sh NAME...` (the threads of a process from the kernel's
    lists, what each waits for; a kernel stack that is swapped out cannot be read), `scratch/kpc.py` (where each
    processor is). Breakpoints of gdb with conditions slow the machine so much that nothing is seen.
- The billboard of GUI setup still says "Stay up to date / Windows Update" (XP's text; Windows Update is left out).
- **Run 44** (2026-11-27, slot 2, unattended through the six pages of the wizard): no dialog, the desktop 28
  minutes after the restart that ends setup (host loaded, see above; "Applying computer settings" ten minutes
  with svchost, winlogon and WMI at work, the first logon eleven with ie4uinit, regsvr32, msiexec, Explorer).
  On it: systeminfo, ipconfig /all, openfiles (sfmapi.dll), schtasks, gpresult work.
- **The card had XP's data files where the port builds its own**: make-xpsetupcard.sh copied every data file of
  the CD and nothing over it, so the stylesheets of wmic and the MOF of the event trigger provider on the card
  of run 44 were XP's (the corrections above were tried on the disk of run 43, copied there by hand). It now
  takes from obj/xp/image the data files a component placed there (obj/xp/cache/owner) and says how many.
  **Run 45** (2026-11-27, slot 2, from that card, a quieter host): no dialog, the desktop one hour after the
  start and nine minutes after the restart that ends setup. On it, nothing copied by hand: `eventtriggers
  /query`, wmic in its first run (within ten minutes) as a table, `/value`, `/format:mof`, and `tasklist /m` of
  one process. *Seen once and not explained*: an Internet Properties sheet on the desktop at the first command
  typed after the first logon (the keys of the test, or the system).
- **Internet Explorer on run 45** starts from the Run dialog and loads the home page over the network of the
  emulator (the Administrator, second logon); no Internet Connection Wizard, no dialog: browseui asks
  inetcfg.dll, which is not there, and goes on. The Internet Properties sheet of the first logon did not come
  back at the second logon, with or without Internet Explorer: the first logon of run 46 is to be watched
  before any key is sent.
- **Explorer gone after a logon, once** (2026-11-27, run 45's installation, its third boot): the wallpaper and
  no taskbar, no icons, Win+R without effect; the kernel's list has Explorer.EXE without a thread (it ended),
  the processors idle. The boot after it was right. *Not explained; nothing was captured of how it ended* (a
  breakpoint on the unhandled exception of Explorer is the next thing to set, memory `debug-facts-logon`).
- **No invalidation where a miss fills an empty descriptor** (`kernel\ke\arm\tbarm.c`, KiInstallTbEntry,
  2026-11-27). Every fill invalidated the address on all processors (TLBIMVAAIS) under KiTbLock; a descriptor
  that is zero is in no TB, so only a fill that replaces a descriptor invalidates now. Under one load (a loop of
  `dir /s` and wmic queries, the processors sampled forty times, host at a load of 9): before, 42 of 100
  samples in KiInstallTbEntry, the spin locks and the vectors, none in user mode; after, 8, and 6 in user mode.
  Three boots of run 45's installation on that kernel, the desktop after 124 to 158 seconds, Explorer there
  each time. *Not timed against the clock on a quiet host, not run on a real Pi, no installation made with it
  yet.* (The kernel is linked of ke.lib: `make-xpkernel.sh` alone does not compile ke again; build
  `base/ntos/ke/mp` and `up` first. A first comparison was of two identical kernels for that reason.)
- **tasklist in seconds** (2026-11-27, the installation of run 43 with the kernel of that day, the tasklist that
  knows the machine and cimwin32 that names it; a build running on the host): `tasklist` 13 s the first time and
  4 s the second, `tasklist /m` 11.6 s, `wmic process get name` 12 s (`echo !time!` around each). They were a
  minute and twelve minutes.
- **Starts that look stuck, the night of 2026-11-27/28** (the installation of run 43, a boot loop that logs the
  exceptions and the ends of the processes of the logon, `scratch/vm/bootloop.sh`, `exlog.py`): two starts in two
  had no desktop after fifteen minutes, one at "Applying computer settings", one in autochk after its report.
  The second, left running, went on by itself: the host was at a load of 15 to 28 (a build pass, two emulators,
  other work). Neither is a finding yet; the loop is to run again on a quiet host.
  - Seen while it stood: autochk's processor in `SdhostInterrupt` -> `SdhostMoveWords` -> ScsiPortStallExecution
    of `drivers\bcmemmc`, a write of many blocks (CMD25) and CMD12 after it, again and again. To look at with
    the model of QEMU in hand (`hw/sd/bcm2835_sdhost.c`): its FIFO is emptied by a write only while its count of
    data is not zero, and nothing but a reset or reads of SDDATA takes words out of it; a transfer the driver
    gives up (BLOCK_TIMEOUT_US, counted in stalls of a microsecond that the emulator makes far longer) may leave
    words there for the next one. Not shown to happen.
- **The 65 images with unresolved names, gone through again** (2026-11-28, `build-xp.sh unresolved`): the pass
  builds each again and then the 26 components of libraries they name; all 26 fail (the rasterizers of Direct3D 7
  among them, x86 assembly) and nothing changed. By hand since:
  - `mf.sys` links: `base/ntos/arb/lib` (arbiter.lib of the DDK) was not in the list.
  - `kerberos.dll` from ten names to one: `ds/security/common/sclgnrpc` and
    `ds/security/services/smartcrd/sclogon2` were not in the list. *Left*: NtCurrentTeb, which sclogon2.cpp
    (GetTSSessionID, NtCurrentPeb) has as a function though ntarm.w defines the macro; not found why.
  - `lpk.dll` cannot be made of these trees: the functions it wants (UspAllocCache, UspAllocTemp, UspFreeMem,
    LpkPresent) are of usp10.dll, Uniscribe, whose source is in neither XP's tree nor Server 2003's (only the
    copy inside GDI+ is). Complex scripts (Arabic, Hebrew, Thai) are without their shaping until then.
  - Not for this machine: `vga.sys` (bank switching in x86 assembly), `raspti.sys` (the parallel port link).
  - Wait for dbgeng: `ntsd.exe`, `savedump.exe` (DebugCreate).
  - The largest still: opengl32 (452 names), dx8vb (76), tcpip6 (68), cmdial32 (58), miglibnt (55), url (45).
- **Float and double arguments of an interpreted RPC or COM call** (`com\rpc\ndr20\arm\armargs.cxx`,
  `stubless.asm`, 2026-11-28): taken from d0 - d7 on the client and loaded into them on the server, by the rules
  of the calling convention. rpcrt4 built and the system boots on it. *No call with such an argument has been
  made yet.* A float or double that a routine returns needs nothing here (looked at 2026-11-28): MIDL does
  not let the interpreter return one. For a procedure that returns floating point or a structure it writes
  a thunk that stores the value through a pointer (`OutputComplexReturnThunks`, midl\codegen\misccls.cxx;
  HasComplexReturn in the procedure header, which NdrStubCall2 honours), and on the client the stub takes
  it out of the union NdrClientCall2 fills. No stub of the build returns one.
- **Run 46** (2026-11-28, 00:02 to 01:35, slot 2, the card with the kernel of 2026-11-27, the tasklist that
  knows the machine and cimwin32 that names it; the host at a load of 15 and more throughout): no dialog, the
  desktop 93 minutes after the start. On it:
  - *The Start menu is open at the first logon*, with no key sent (shots/n46-first4.png): XP shows it to a new
    user. That is where the keys of run 45's first test went, and what opened Internet Properties there: not a
    fault of the system. A test must close it (Esc) before its first Win+R.
  - `tasklist /m` within the minute (152 lines of modules), taskkill ends a Notepad, eventtriggers, systeminfo,
    gpresult, the filter for services.exe. The first command of the test lost a "/" on its way to the Run dialog
    ("time t"), so wmic's first run was not timed; it was still "being installed" two minutes into the next one.
  - Four more starts: the desktop after 101 to 112 seconds, Explorer there each time.
  - **A language group does not install**: `rundll32 shell32,Control_RunDLL intl.cpl,,/f:` with LanguageGroup=8
    (Korean) and the layouts 0407 and 0412 stops at "Files Needed: cplexe.exe on Windows XP Professional Service
    Pack 1 CD". Of the 369 files intl.inf names, 51 are not on the card: the Japanese IME (left for later),
    the Chinese IMEs (pintlgnt.ime, cintlgnt.ime, tintlgnt.ime and their tools), the IME pad and handwriting
    (imepadsm.dll, imepadsv.exe, multibox.dll, hwx*.dll, padrs*.dll), softkey.dll, voicepad.dll, imlang.dll,
    cplexe.exe, imkrinst.inf, mscreate.dir, thawbrkr.dll, ftlx041e.dll, msir3jp.dll. After the stop the layouts
    were not added (Preload has 00000409 alone) and imekr61.ime was not in system32. To build, by
    `build/xp-lang-queue.lst`; not to be hidden by leaving the files out of the INF (the user, 2026-11-22).
- **Twelve starts in a row, logged** (`bootloop.sh bl3`, the installation of run 43 with the kernel, tools and
  rpcrt4 of the night, the host loaded): all good, the desktop after 145 to 235 seconds, no exception in
  Explorer, logonui and userinit ending with status 0. The Explorer that was gone once (2026-11-27, the older
  kernel) has not come back in 12 + 4 + 3 starts on the new one. *That is not proof it is gone.*
- **Unresolved images filled, 2026-11-28 (morning)**: `kerberos.dll` (the last name: three sources of the smart
  card code define `_X86_` where the machine is none they know, sclogon2.cpp, sclogon.cpp, waitsam.cpp; ARM
  added), `cryptnet.dll` (`ds/security/cryptoapi/pki/rpor` was not in the list), `wlnotify.dll` (certprop of
  the smart card controls, and `termsrv\notify`, which XP's tree does not have: Server 2003's, with the fixed
  name of the pipe of XP's exec server, `ported/termsrv/notify`), `gpkcsp.dll` (gemcomp), `sdbinst.exe`
  (sdbapi/win32u), `thawbrkr.dll` (`inetsrv/intlwb/thai2/sth` was not in the queue), `mf.sys`. None of the
  first three was on a card before: On the installation of run 46 with the three put there: two logged starts good (the desktop after 145 and
  170 seconds); winlogon now raises a C++ exception and catches it (the certificate propagation of wlnotify,
  no smart card service asked).
  - Cannot be finished from these trees: `ipsecsvc.dll` (the IKE functions are of oakley.dll, in no tree),
    `fips.sys` (desparityonkey and two more of the RSA library that came as a binary), `setupdd.sys` (the
    MSZIP and Quantum compressors; the port's text setup is its own).
  - **The C run-time is still NT 4.0's** (PiNT's MSVCRT.DLL): CompatUI wants btowc, wctob, _Getctype, _Tolower,
    _Toupper; msvcrt40 wants __pioinfo and __badioinfo; wowfaxui wcstok; tsvmap printf by import. XP's
    `base\crts` built for ARM, with the machine-dependent files of the NT 4.0 port, is the piece that ends
    these and is not begun.
- **The language groups, by what the card lacks** (intl.inf, the copy sections of each LG_INSTALL): groups 1 to 6
  (Western Europe, Central Europe, Baltic, Greek, Cyrillic, Turkic) lack nothing. Groups 11 to 17 (Thai, Hebrew,
  Arabic, Vietnamese, Indic, Georgian, Armenian) lack ftlx041e.dll, in no tree (thawbrkr.dll is built now). Groups
  7 to 10 (Japanese, Korean, the two Chinese) share one list and lack 47 files, of which the trees have source
  for none but what the queue builds already: the IMEs of Office (imjp81, pintlgnt, cintlgnt, tintlgnt), the
  IME pad, handwriting, the soft keyboard, voice, cplexe.exe. *The user is to say* whether intl.inf of the card
  may leave out what cannot be built, so that Korean with the IME that is built (imekr61.ime) installs.
- **More images that link, 2026-11-28**: `url.dll` (its library `shell/ext/url/srcc` was in no list; cfmacros.h
  took the address of member functions without `&`), `icm32.dll` (lh_core and lh_open of mscmm), `faultrep.dll`
  and `ersvc.dll` (fhclicfg/lite, pfcommon, pftn of PC Health's client). In the lists now, with
  `inetsrv/query/cifrmwrk/indexing` (cidaemon still wants two names).
  - `ddraw.dll` cannot be finished: `ddraw/main` (not in the list; 34 of its 35 sources compile) includes
    junction.h and calls InitializeJunctions for g_rgjunc8, the blit tables of the software layer of DirectDraw
    (ddhel), and that layer is in no tree: XP's, Server 2003's, Windows 2000's. Without ddraw.dll: DirectDraw
    programs, and what of DirectShow and the screen savers draws through it.
- **A Japanese IME from outside: MZ-IME** (2026-11-28; the user: "import another IME so we are able to build
  them", then "Yes, import it"). No Microsoft tree has the source of a Japanese IME (XP's is the IME of
  Office, binaries); Chinese and Korean have theirs in XP's tree and the port builds them. MZ-IME Japanese
  Input (mzimeja, Katayama Hirofumi MZ, https://github.com/katahiromz/mzimeja, **GPL version 3**; its README
  names Windows 2000, XP and Server 2003) is an IMM32 IME with dictionaries, an IME pad and a dictionary
  compiler. Its tree is beside the NT trees (`build/local.conf` MZIMEJA, a clone; commit f6d1633 of
  2026-11-27), never in this repository; the card carries its licence as mzimeja.txt.
  - `build/make-mzimeja.sh`: mzimeja.ime, imepad.exe, ime_setup32.exe, dict_compile.exe for ARM, from its
    sources unchanged, with the compiler's own headers and static run-time as its own build has them, and
    the import libraries of the port. `build/xpcompat.c` gives that run-time what it takes from Windows and XP
    lacks (FlsAlloc and its kin on thread local storage, EncodePointer, InitializeCriticalSectionEx, the slim
    reader/writer lock and the condition variable, RtlUnwindEx). *Its C++ exception handling is that of
    Windows on ARM and is not served by this system: MZ-IME has no try or catch of its own, a throw of the
    library would end the program it is loaded in.* Thread safe initialization of statics is off (an IME is
    loaded while the program runs; XP gives such a DLL no thread local storage of its own).
  - `tools/xpintl.pl`, `build/intl-nosource.lst`: the intl.inf of the card. The layout E0010411 names
    mzimeja.ime (system32), its dictionaries, tables, pad and licence go to %ProgramFiles%\mzimeja, where it
    looks for them. Eighty names of files no tree has the source of are named nowhere any more (the IMEs of
    Office for Japanese and Chinese, the IME pad, handwriting, the soft keyboard and voice of Office, their
    help, the Thai line breaker), with 35 registry lines and the three layouts of the Chinese IMEs of Office
    (E0080404, E0090404, E00E0804), also taken out of the input lists of the Chinese locales. What a language
    group still copies is on the card.
  - **Seen to work** on the installation of run 43 (the files and the intl.inf put into its setup source by
    hand): `rundll32 shell32,Control_RunDLL intl.cpl,,/f:` with LanguageGroup=7 and InputLocale=0411:E0010411
    installs the Japanese group with no question (some twelve minutes), the files where they belong, Preload
    e0010411 first. In that session no program had the IME loaded; after a restart Notepad has it: Alt+` opens
    it, "nihongo" is にほんご, the space bar converts to 日本語 with the list of candidates, the status
    window shows IME ON. *Not yet*: from a card (run 48), the pad, the limited account, Korean and Chinese
    with the same intl.inf.
  - **Committed text shows as boxes in Notepad.** The composition and the candidates are drawn by the IME in
    its own font and are right; the characters Notepad then holds are drawn in Notepad's font (Lucida Console),
    which has none of them, as empty boxes. XP draws them through the language pack, lpk.dll and Uniscribe
    (usp10.dll), which looks for a font that has the glyph; the port has neither (above: no source of usp10
    in XP's tree or Server 2003's). A font with the glyphs chosen in the program (MS Gothic, MS UI Gothic) is
    expected to show them; *not tried*. This is the next piece for East Asian text, not the IME.
  - A sentence converts, not always well ("kyouhaiitenkidesu": the first two clauses right, the particle
    taken for a word): MZ-IME's own readme says as much.
  - **The language pack, 2026-11-28: lpk.dll of XP on the Uniscribe of Wine.** XP's lpk.dll (its source is in
    the tree, `windows/core/cslpk/lpk`) is loaded by GDI into every program with a window once a language
    group is installed, and draws their text through usp10.dll. It does not keep to the documented calls: it
    reads the string analysis that ScriptStringAnalyse returns as a structure of its own (usp10p.h), and asks
    for things Wine's ScriptStringAnalyse leaves out. Linked against Wine's usp10 as it was, the Welcome
    screen and Explorer ended with an access violation as soon as a group was there. Now in
    `third_party/wine/dlls/gdi32/uniscribe/usp10.c` (recorded in `patches/usp10-standalone.patch`):
    the analysis starts with the members lpk.dll reads, at its offsets (the string, items, order of the
    items, break attributes, the glyphs, widths and attributes of the whole line left to right, counts, the
    size); strings in a code page (iCharset); SSA_HOTKEY, SSA_HIDEHOTKEY and SSA_HOTKEYONLY (the mark taken
    out, the underline drawn by ScriptStringOut); SSA_RTL; the widths of the caller (piDx); SSA_CLIP by
    analysing the characters that fit, and the internal SSA_FULLMEASURE and SSA_LPKANSIFALLBACK.
    `pixp_lpk.c` has the four private exports (LpkPresent, UspAllocCache, UspAllocTemp, UspFreeMem).
    **Seen** on the installation of run 47 with the groups 7, 12 and 13: the Welcome screen, the logon and
    Explorer as before; Notepad in Lucida Console shows Japanese and Chinese (a font that has the glyphs is
    found), Hebrew from right to left, Arabic joined, with the digits after it where the bidirectional rules
    put them; the menus with their underlines. The "boxes" of the entry above are gone with it.
    Hebrew typed into Notepad (layout switched with Alt+Shift) goes in from right to left and a part of it
    selected is highlighted in its own width (Wine's ScriptStringOut painted the highlight to the right end
    of the line, and each item its background from its left edge on; the background is now painted once).
    Korean was boxes at first: Wine's table of fallback fonts has none for Hangul (its GDI links fonts).
    Now Gulim for Hangul, MS Gothic for kana, MingLiU for Bopomofo, and for Han characters the font of the
    system's code page (932 MS Gothic, 949 Gulim, 950 MingLiU), else SimSun; seen: the Korean line shows.
    **Later the same day**: ScriptJustify is written (Wine copied the widths): the difference goes to the
    kashida places of the best class in whole kashidas, then to the blanks, else between the characters;
    out of the blanks, then the characters, when the line is to shrink. SSA_FIT gives the language pack the
    justified widths of the line (it puts the kashidas in itself), the width of the kashida of a font is
    measured (was 0), and SSA_METAFILE writes the characters of each run as text. *Built, not exercised*: no
    program here calls GetCharacterPlacement with GCP_JUSTIFY or draws such text into a metafile.
    **Seen**: Arabic typed into Notepad with the Arabic layout, the reading order switched with Ctrl and
    the right Shift: the lines stand at the right, joined, digits in their place; a part of a line selected
    with Shift and the arrows (Right goes back in such a line) is highlighted in its place; a click of the
    mouse between two words puts the caret there and the next letter goes in at that place.
    *Not done*: SSA_GCP and SSA_DZWG conventions, clipping at a cluster rather than a character, a string
    in a double-byte code page (the places are those of the Unicode string). *Not tried*: a mirrored dialog
    (WS_EX_LAYOUTRTL), an installation from a card with it.
- **The C run-time of XP, 2026-11-28: msvcrt.dll built of `base\crts` for ARM.** Until now the msvcrt.dll of
  the card was the one of the port of NT 4.0 (PINT). XP's is now built the way XP builds it: the seventeen
  component libraries (`crtw32\*\dll`, `fpw32\conv\dll`, `fpw32\tran\dll`), `libw32\lib\dll` (msvcrt.dll,
  the exports of `libw32\msvcrt.src`), the eight of the client (`*\dlllib`) and `libw32\lib\dlllib`
  (msvcrt.lib: the import library with the startup code and the helpers a program links into itself, which
  is published and from then on is the run-time every link of the build takes). All are in
  `build/xp-components.lst`.
  - What ARM needs beside XP's sources comes from the port of NT 4.0 (`~/repos/PINT/crt`), as edit scripts
    over the NT 4.0 tree where it is Microsoft's code: setjmp and longjmp (`misc\arm`), the helpers the
    compiler calls for division, shifts and conversions (`helper\arm`), the stack probe (`startup\arm`),
    `_fltused` (`dllstuff\arm`), the floating point control and exception filter (`fpw32\tran\arm`), with the
    transcendentals and the string routines in the portable C of the run-time (as AMD64 has them).
  - **C++ exception handling is the frame handler of that port** (`eh\frame.cpp`, `throw.cpp`, the vector
    constructors, `eh\arm`, `h\ehstate.h`, `h\trnsctrl.h`, `langapi\include\ehdata.h`: those of NT 4.0 with
    its ARM part, in place of XP's): it is the one that reads the tables of the compiler of the port and
    unwinds with the RtlUnwind of this system, and is proven. XP's own frame.cpp has ARM in none of its
    forms. Added to it: `__DestructExceptionObject` and `__uncaught_exception` (counted around the unwind of
    a frame, as XP counts). *Not there*: `__CxxExceptionFilter`, `__CxxRegisterExceptionObject` and the four
    with them, which XP exports on x86 alone (not on ia64 or amd64 either).
  - `__C_specific_handler` is forwarded to ntdll's in the export list (it reads the scope tables of the
    compiler of the port; the one of NT 4.0 did not, see above): no patched export on the card any more.
  - The NT 4.0 sources taken are filtered as that port's build filters every source (riscgate, msvcgate,
    armport, msc2: the tests of the RISC machines take ARM) before the edit script is made.
  - make-xplib.sh compiles `base/crts` with `-Oi-` (the run-time defines what the compiler has as
    intrinsics). `closeall.c`: an implicit int. `cv.h`, `trans.h`: the ARM branches. `libw32\lib\sources.nt`:
    without `-DDLLNAME="..."` (a quoted define the build cannot hand to RC).
  - **Seen**: every image of the build finds its imports in the new DLL (tools/xpimports.pl over
    obj/xp/image: none lacks a name of msvcrt.dll).
  - *Still of NT 4.0*: the static libraries (libc.lib, libcmt.lib, libcntpr.lib of the kernel and ntdll),
    oldnames.lib, msvcrt40.dll's forwarders. msvcp60.dll is still built with its own copy of the locale state
    (`crtstate.cpp`), which it no longer needs.
  - **Seen on the installation of run 47** with the new msvcrt.dll in place of the old (every image still as
    it was linked, against the client library of NT 4.0): six starts to the desktop; `tasklist /m msvcrt.dll`
    through WMI lists it in every process; the exception test (`sdktools\ehtest`) passes on every line, as it
    was and linked again against the new msvcrt.lib; Paint and WordPad (mfc42u.dll) start.
  - msvcp60.dll links against it with nothing unresolved; the float forms of the math functions (sinf, sqrtf
    and the rest, which math.h of ARM declares as functions) are exported by the DLL, as XP's of ia64 does
    (`fpw32\tran\arm\fltmath.c`), no longer linked into each image from `base\crtsup`.
  - *Not done*: a link of every image against the new msvcrt.lib (they are linked again as they are built
    again); `write.exe` typed alone in the Run dialog once showed no window (WordPad started by its own name
    does): not looked into.
- **mfc42.dll, mfc42u.dll and msvcp60.dll were not in the component list** and so were never built again:
  their images were of 2026-11-19 and 20, from before the order of SOURCES was kept (2026-11-26) and before
  C++ exceptions were compiled with unwinding (2026-11-25). In `build/xp-components.lst` now and built: each a
  quarter larger, the unwind code.
- **A start that looks hung for a quarter of an hour with a black screen is the disk check** (seen three
  times on 2026-11-28 after the emulator was stopped without a shutdown): autochk runs, shows nothing on
  this display, the SD driver moves blocks the whole time (SdhostMoveWords under the timer of SCSIPORT), and
  the start goes on to the desktop by itself. *The check should show its progress*; and a card pulled or a
  Pi switched off without a shutdown will do the same on the next start, which may be what "hung" there.
- **Explorer gone once more** (2026-11-28, the second start with the new msvcrt.dll, of some ten that day):
  the wallpaper, no taskbar, the process left with no thread. The exit status was not caught (no logger on
  that start). Seen before on the old kernel and the old run-time; still not explained.
- **After a shutdown the machine goes on running at full speed** (seen 2026-11-28): the installation of slot 1
  was shut down from Windows by the user, the screen went black, and its emulator then used more than two
  host processors for hours. The system neither powers the machine off nor stops its processors (no wait for
  interrupt in the final halt). A real Pi would stay hot until the plug is pulled. *To do*: the halt of the HAL
  (and whether the idle loop of a running system waits for an interrupt as it should).
- **Run 48** (2026-11-28, 14:47 to 16:48, slot 2, the card of that afternoon: XP's own msvcrt.dll, lpk.dll on
  the Uniscribe of the port, mfc42, mfc42u and msvcp60 built again, MZ-IME and the intl.inf made for it):
  text setup, the six pages of the wizard, the rest of GUI setup and the first start to the desktop with no
  dialog. Two hours, most of it the text mode copy (33 minutes to 77 %: the host was loaded, a look-around
  machine of this project left running after its shutdown among the load). The wizard driver stopped once
  without a key: the mouse pointer stood in the title band of the Regional page (moved in a VNC viewer), by
  which it knows a page; moved away, the driver went on. setuperr.log ends with the three DLLs of DirectPlay
  Voice that are not built (dpvoice, dpvvox, dpvacm: "module could not be found"), as before; *the rest of it
  was not read*. `tasklist /m msvcrt.dll` lists every process. *Not done on it yet*: a language group from this
  card, the limited account, the checks of the earlier runs (run47-checks).
  The card's comparison names one regression, by design: msvcrt.dll has 13 names fewer than the stand-in had
  (move constructors of the exception classes and a logic_error, which the compiler of today gave the
  run-time of NT 4.0 and XP's export list does not have); no image imports one.
  **Fixed the same day** (`hal/halarm/jxreturn.c`, `jxusage.c`): a shutdown that is not a restart never came
  to HalReturnToFirmware. The power manager calls the handler of the state "shutdown, off" on every
  processor, and its own (PopShutdownHandler) shows "It is now safe to turn off your computer" (here: the
  blue rectangle without its two pictures) and lets them spin. The HAL now gives it its own handler, as the
  power manager lets a HAL do (SystemPowerStateHandler): processor 0 resets the machine through the watchdog
  with the halt mark in the reset status (partition 63, as Linux turns a Raspberry Pi off; the firmware of
  the board then does not start again), the others wait with interrupts off. A restart is the same reset
  without the mark. **Seen in QEMU**: the emulator ends by itself some 15 seconds after `shutdown -s`, the
  next start needs no disk check, `shutdown -r` starts the system again. *Not seen*: on a board.
  *Still*: the idle loop of the multiprocessor kernel waits for an event (WFE), which the emulator does not
  sleep on: an idle desktop uses three and a half host processors.
- **There is no USB stack, 2026-11-28** (asked by the user: what happens to a USB key? Nothing). USB is one
  driver of the port's own, `bcmusb.sys` (`drivers\bcmusb`: the DesignWare host of the BCM2835 in `usbhost.c`,
  the xHCI of the Pi 4 in `xhci.c`), which finds hubs, keyboards and pointers of the HID class and hands their
  keys and motion to kbdclass and mouclass as i8042prt would, from a thread that polls; `bcmeth.sys` uses the
  same host for the Ethernet function of the board (LAN9514, LAN7515, or a CDC Ethernet function). **None of
  XP's own USB drivers is built**: usbport, usbd, usbhub, usbccgp, usbstor, hidusb, hidclass, usbprint, usbaudio.
  So no USB storage, printer, audio, camera, serial adapter or game controller, and no Plug and Play of a USB
  device: one that is plugged in and is not a hub, keyboard or pointer is not seen at all.
  *What it takes*: XP has host controller miniports for UHCI, OHCI and EHCI alone. A miniport of usbport for
  the DesignWare core (and the xHCI) from the hardware code of `usbhost.c` and `xhci.c`, then XP's usbhub,
  usbstor (with disk.sys, which is built), hidusb and hidclass above it; the keyboard, pointer and Ethernet
  then go to XP's drivers or stay as they are beside it, which two drivers on one controller cannot. Not
  scoped in detail; larger than the C run-time was.
- **exFAT** (asked the same day): XP SP1 has none. Microsoft added it to XP later as a binary update
  (exfat.sys, uexfat.dll); no tree here has its source. To have it: a file system driver written from XP's
  `fastfat` (which exFAT's own driver descends from) with the on-disk format of the specification Microsoft
  published in 2019 (allocation bitmap, up-case table, directory entry sets, 64-bit sizes), its recognizer
  entry in fs_rec, and the format and check library for `format` and `chkdsk` (the place of ufat.dll). Without
  USB storage it would only serve a second partition of the SD card. Not started.
- **Also not built, of the drivers** (the same survey): the WDM audio stack (portcls, kmixer, sysaudio,
  wdmaud.sys; sound is the legacy bcmsound), cdrom.sys, redbook, imapi (no optical drive on the machine),
  1394 and Bluetooth (no such hardware), ntfs.sys (three names unresolved, off the card: the disk is FAT).
- **ntfs.sys links, 2026-11-28** (nothing unresolved; it lacked three names and was off the card). The log
  file service (`base\fs\lfs\mp`) and the encrypting file system library (`base\fs\efs`) were not in the
  component list, nor `base\fs\ntfs\mp` itself; they are now. EFS takes `aeskey`, `aes256` and
  `desexpand128to192` of rsa32k.lib, which the port's did not have: `ds\security\rsa32\aes.c` is AES written
  from FIPS 197 (checked against its appendix C for 128, 192 and 256 bits, on the host), and the key
  expansion in `desx.c` is the derivation of the rsa32k.lib of x86, read from its code (two MD5 digests of
  the key, each with a constant after it). *Not run*: no NTFS volume has been mounted, formatted or checked
  on the port yet; EFS itself needs more than the driver (lsasrv's part, fips.sys).
- **Decided by the user, 2026-11-28**: optical drives and 1394 are out for good; Bluetooth is deferred; video
  playback (DirectShow) goes with DirectX as one piece of work; NTFS for completeness since it was close;
  USB for other devices by keeping the port's driver and letting it serve XP's client drivers (below); sound
  (the WDM audio stack) is next after the power work (the idle loop).
- **USB for other devices: started 2026-12-02, a USB disk works in the emulator** (`drivers\bcmusb\usbbus.c`;
  the last entry of this file has the state). The plan it follows:
- **USB for other devices without replacing what works** (the plan the user asked about): `bcmusb.sys` stays
  the owner of the host controller and of the hubs, keyboards, pointers and the Ethernet function. For any
  other device it finds it makes a device object of its own with XP's hardware and compatible identifiers
  (`USB\Vid_xxxx&Pid_xxxx`, `USB\Class_08&SubClass_06&Prot_50`), and answers the requests XP's client drivers
  send down (IOCTL_INTERNAL_USB_SUBMIT_URB: descriptors, select configuration, control, bulk and interrupt
  transfers, reset and abort of a pipe) with its own transfer code. XP's usbstor.sys (with disk.sys), usbprint
  and the like then load above it unchanged, with usbd.sys for their helper calls. No usbport, no miniport,
  no usbhub. Isochronous transfers (audio, cameras) would be a later step. Not started.
- **Run 49** (2026-11-28, 19:07 to 19:49, slot 2): a full installation on the card image made 64 GB, as the
  user's card is. The firmware grew the volume at the first start ("grown from 2047 MB to 65535 MB"), text
  setup, the wizard and GUI setup ran to the desktop with no dialog (42 minutes: the host was free of the
  other emulator), the machine turned itself off at the shutdown, and `fsck.fat -n` of the volume finds
  nothing: 10359 files, 171123 of 4186049 clusters. So a grown FAT32 volume of 64 GB carries an installation
  in the emulator; what "not yet seen" is left of the entry on the growing is the real card.
- **On the user's Pi 3A+, the card of this day (run48hal), 64 GB, Wi-Fi set in config.txt** (2026-11-28):
  - The first GUI setup stood on a blue screen with nothing on it, about 24 minutes before its end (after
    the network pages), for minutes, and did not restart; the power was cycled. The same had been seen at
    about the same place before, and each time the second attempt ran through. A STOP of this system
    restarts the machine at once (seen with `myfault now` in the emulator), so this was a hang behind the
    background of setup, not a STOP: as on 2026-11-23.
  - After it the disk check found cross-linked `.PNF` files, as on 2026-11-23 (that was before the volume
    was grown at all: the cut of the power in the middle of writes, not the growing).
  - The second attempt finished. On that installation the wireless adapter had no TCP/IP bound (the routing
    service and PPPoE only; TCP/IP is not in the list to add), the shutdown stood two to five minutes at a
    black screen with the pointer, and then **the board turned itself off**: the HAL's halt works on a board.
    The adapter's INF binds as the Ethernet one's does (ndis5, ethernet); TCP/IP not installed is taken for a
    consequence of the first attempt (networking half installed, the compiled INFs cross-linked), not looked
    into on that card.
  - *Open*: what hangs in the first GUI setup on the board. Next: `debug_lights=1` (a processor that stands
    still becomes a STOP 0xEA) with a crash dump that outlives the restart (`crash_dump=1`, `total_mem=`,
    which the firmware and bcmemmc carry from the port of NT 4.0; *not tried under XP*).
- **myfault** (`ported/sdktools/myfault`, its driver in `driver`): the user's tool of the port of NT 3.5 and
  4.0 (PINT), built for XP: `myfault now` stops the system with STOP 0xDEADDEAD. Seen in the emulator: the
  system restarts by itself within the minute (the STOP screen was not caught). Not on the card yet.
  - **The hang of the first GUI setup on the Pi 3A+ is in the scheduler** (the user's photograph, 2026-11-28,
    the card run48hal with `debug_lights=2`): STOP 0x000000EA (0x8040638E, 0x00006A63, 0, 0x00000002):
    processor 0 at DISPATCH_LEVEL for ten seconds at KiFindReadyThread + 0xDE (ke\thredsup.c, the kernel of
    17:20 that day; the second number is the link register, a scratch value there). With `debug_lights=1`
    the run before showed two processors red and two idle, no device interrupts. The address is in the
    second scan of a ready list (a thread fit for the processor is found, and the list is searched on for one
    that prefers it): `Entry = Entry->Flink` until the list head, which never comes. So a ready list has a
    cycle that does not pass its head (a thread linked twice, or an entry that points at itself), the
    processor loops there holding the dispatcher lock, and the second red processor waits for that lock.
    The setup logs of the card end each time at the same place (setuplog.txt "Completing installation...",
    the WMI repository being written: `INDEX.MAP.NEW`, `ROLL_FORWARD` the last files, 37 seconds in), a time
    of many threads made ready on four processors at once.
    *The same kind*: the STOP 0xD1 in the wait code of 2026-11-25 on the same board (a wait block that was
    NULL). Both say the dispatcher's lists are changed by two processors at once, or by a path of the port
    that does not hold the lock; the emulator has not shown either. Not the SD driver, not the wireless
    driver, not the grown volume (run 49). *To do*: the dispatcher lock and what the port wrote around it
    (`ke\arm\queuelock.c`, `spinlock.asm`, `ctxsw.asm`, the idle loop, `interlock.asm`, `mpipi`) read for a
    path without the lock and for the order of memory accesses a real Cortex-A53 allows and the emulator
    does not show; a load option to run on one processor, to tell the two apart on the board.
  - **The same evening**: the lock code of the port read against XP's (plain and queued spin locks, IRQL,
    the context switch, the idle loop, the dispatch interrupt, the lock-free lists): no error found by
    reading; it is XP's x86 design with barriers where x86 counts on its store order. Three rules of the
    dispatcher are now checked in the multiprocessor kernel where they can first be broken
    (`ke\thredsup.c`, `ke\arm\armstart.asm`): STOP 0xC0DE0003 (a thread readied that is a processor's
    current thread, with the caller), 0xC0DE0004 (an idle processor takes a next thread not in the standby
    state), 0xC0DE0005 (a thread found in a ready queue not in the ready state).
  - **Run 50** (21:28 to 22:03, slot 2): that kernel on QEMU's Raspberry Pi 3A+ (`-M raspi3ap -m 512M`:
    `MACHINE=` and `MEM=` of vm/boot.sh), to see whether the 512 MB of the board are what it takes (kernel
    stacks swapped out and in use the same list links; every run before had 1 GB). It is not: a full
    installation ran to the desktop, "Completing installation" in eleven minutes, no check fired, the
    machine turned itself off. The emulator ran two processors there (three on its 3B); the board runs four.
    So the fault needs the board: four processors at once, its memory ordering, its timing.
    The card with the checks: `pixp-build/xp-setup-sd.diag1.img.xz`, for the board with `debug_lights=2`.
  - **The board, the same night**: STOP 0xC0DE0004 (thread 0x9BAA4248, 0x103, 0x804E0E90, 0x804E0E90) before
    text setup began. The second number is the state read for the stop, and it is 3, standby, on processor
    1: the check had just read it as something else. So the state arrived after the next thread was seen.
    KiReadyThread stores the standby state and then, some sixty instructions on, the idle processor's next
    thread, under the dispatcher lock; the idle loop takes the next thread under the context swap lock only
    and sets it running. Two stores to two cache lines of another processor have no order on ARM without a
    barrier, so the standby state can land after the idle loop's "running": the thread then runs marked
    standby until it next waits. A change of its priority meanwhile (the quantum end of a busy thread) goes
    the standby way of KiSetPriorityThread: it gives the processor another next thread and readies the
    running one, which is then in a ready queue while it runs, the cycle of the STOP 0xEA above. x86 keeps
    the order of stores, so XP needs nothing there; QEMU on an x86 host keeps it too.
    *The change* (`ke\arm\armstart.asm`): the idle loop takes the thread only once it reads the standby
    state under the context swap lock, and goes round again (as for a blocked swap) until then;
    KiPixpCheckIdleNext counts the rounds (`KiPixpIdleEarly`) and stops with 0xC0DE0004 only when a thread
    never gets there (four million rounds). The dispatch interrupt takes the next thread under the
    dispatcher lock and needs nothing. The checks 0xC0DE0003 and 0xC0DE0005 stay.
  - **Two faults of that change, both mine, both found by the board only** (the emulator never reads the
    state early, so the new path did not run there). (1) The first count ran on from one time to the next
    and stopped a working board after the disk check of text setup (0xC0DE0004 again, state 3): it now
    counts rounds in a row, and stops after 64 million. (2) The second version kept the state in r5, the
    idle loop's DPC list head: STOP 0xD1 (5, 2, 0, 0x800FA114) while text setup loaded, KiIdleLoop + 0xE
    reading the list at "5". (Text setup's loader puts the kernel at 0x800F9000, not 0x80400000: an address
    of a stop there is the map's plus 0x800F9000 - 0x80400000.) That 5 is the state the idle loop had read:
    *waiting*. So the next thread was seen while the thread still showed the state it had before it was
    readied, at the first hand-over of the boot: the late state is the common case on the board, not a
    rare one.
    *Tested this time*: a build with `PIXP_IDLE_INJECT` (thredsup.c) takes two times in three for early;
    it went to the desktop and shut down with 42,000 forced rounds. The real kernel (`pixp-build/
    ntkrnlmp.fix3.exe`, .map) boots there too, and is on the user's card (arm\ntkrnlmp.exe, 2026-11-29
    00:05) and in `xp-setup-sd.fix3.img.xz`. *Open*: the board has to confirm it through a whole GUI setup.
    *Read again for the same kind* (stores in an order another processor reads without the lock): the
    queued and plain spin locks (barrier before the release and after the grant), the hand-over the other
    way (current thread, running, barrier, next thread cleared), the swap block, the IPI request: nothing
    more found.
  - **The first whole installation on the Pi 3A+ with the changed idle loop** (the user, 2026-11-29 morning):
    GUI setup ran to the desktop, the first time on that board since the hang appeared. The kernel on that
    card was by mistake the test build (`PIXP_IDLE_INJECT`: the plain thredsup.c of the build tree is
    ignored by git, so the sync does not carry it, and the copy made for the test stayed there newer than
    its script). The kernel without it is built since (`pixp-build/ntkrnlmp.fix4.exe`); the board has not
    run that one yet. *To do*: the sync to carry the generated plain files, or ntdiff apply to compare
    contents and not times.
  - **No TCP/IP on the adapter after that installation, and after the one of 2026-11-28** (the user: the
    wireless connection lists "Steelhead" twice and PPPoE, the protocols to add do not offer TCP/IP, the
    packet scheduler and WAN miniports have warning marks). The system hive of the card
    (`pixp-build/pi-logs/3a-2026-11-29/SYSTEM`): under `Control\Network` every class has **one** instance,
    `{00000000-0000-4000-8000-000000000000}`: the client, then the server, the packet scheduler and
    Steelhead written over one another, TCP/IP, NetBT and PPPoE over one another. The instance ID of a
    network component is a UuidCreate, which is sixteen bytes of RC4 over what the caller passed
    (rpc\runtime\mtrt\dceuuid.cxx, rc4_safe of randlib), and the RC4 did nothing: rpcrt4.dll had `rc4` and
    `rc4_key` from `RSA32:rsa32.obj`, which is `base\stublibs\rsa32` of the XP tree, the empty functions
    Microsoft linked where it had no rsa32.lib (AMD64). The list of all components (commit 036fd19,
    2026-11-26) took that directory in, it published `public\internal\ds\lib\amd64\RSA32.lib`, and
    make-xplib.sh finds a library it has no path for by its name anywhere in the library tree, first match.
    Linked with the stub since: rpcrt4.dll (2026-11-28 00:18), winlogon.exe (MD5), cryptnet.dll. The
    emulator's installations since then have the same hive (run 48: seen 2026-11-29); nobody looked at the
    network there after run 47. Not the adapters the hive carries ready-made, which I took for the cause
    first (the user: "it shouldn't collide, it doesn't usually"): that change is taken back.
    *Done*: `base/stublibs/rsa32` and `public/internal/ds/lib/amd64` off xp-components.lst, their libraries
    out of the library tree (`obj/xp/.stub-rsa32-removed`), the three images linked again (the maps name
    `rsa32:rc4.obj`, `rsa32:md5.obj`). *Run 51* (2026-11-29, 08:06 to 08:39, slot 2, raspi3ap 512 MB, the
    kernel without the test build: its count of early rounds stays 0 there): twenty-one distinct instance
    IDs under `Control\Network`, the adapter with TCP/IP and an address by DHCP, the workstation bound to
    NetBT, Device Manager without a warning mark, shut down and off in under a minute. Card:
    `pixp-build/xp-setup-sd.run51.img.xz`. The board has not run it yet. *Also to do*: the search by name in make-xplib.sh
    to refuse a library under a directory of another processor, and a check of the card for instance IDs.
    The slow shutdown of the same installations (minutes on a black screen) is to be looked at again on an
    installation with a working RPC run-time before anything else is thought about it.
  - **The programs of \NT4APPS by recipes, as PINT has them now** (the user, 2026-11-29: "the upstream project is
    now using a PR system to take application requests, I want to adopt that and copy their list"):
    `extras/NAME.sh` (PINT's 19 recipes without ntrdps: Terminal Services has that port),
    `build/release.pl` (PINT's), `build/get-apps.sh arm32` (the download half of PINT's build-extras.sh, with a
    report-only mode the card build runs); README, "Apps and games". All 18 fetched at their newest release
    (vintrdp v1.0.27; new here: Archaic, OpenTTD, Prince of Persia, Sabre; Neko Project II and ScummVM now
    from releases), in PINT's directories (`APPS\NAME`, `GAMES\NAME`); 48 Start menu items. The directories
    of before and VERSIONS.txt are in `pixp-build/nt4apps/old-layout-2026-11-29`; check-pintapps.sh is gone.
    *Not run*: none of the newly added programs has been started under XP yet.
  - **Idle processors halt** (the user, 2026-11-29: "ready to continue on the idle thing"). An idle system kept
    every processor busy: QEMU at 400% of the host for four processors. XP takes a processor of a
    multiprocessor out of its polling idle function (po\pidle.c, PopIdle0, which never halts on MP) only when
    idle handlers are registered with the power manager, as the processor driver does on an ACPI PC; none
    were, so the promotion limit stayed at its maximum. `hal\halarm\initsys.c`: HalpIdleHandler (start time,
    `wfi` with interrupts disabled, enable, end time) registered by HalpRegisterIdleHandler
    (ProcessorStateHandler2, one handler), called from HalReportResourceUsage. A processor idle for a while is
    then put in PoSleepingSummary and halts, and the kernel sends it IPI_DPC with a thread (KiReadyThread) or
    a DPC. HalProcessorIdle halts the same way on MP now (it waited for an event with interrupts enabled:
    an interrupt between the two was slept through until some lock was released). *Seen in QEMU*: the
    desktop of run 51 idle at 17% of the host; boots, applets, shutdown as before. *Not seen on a board yet*:
    there the wake-up by interrupt is what has to hold (each processor also has its own clock tick, 15 ms,
    behind it). The `sev` of the lock releases is still there and wakes nothing now.
  - **User Accounts in the classic Control Panel has its name** (the entry of the icon without a name, above,
    is closed). `sdktools\cpltest` (a test of the port) asked the applet what the shell asks: nusrmgr.cpl
    answered icon 100, name 1704: the answers of keymgr.dll. Its export CPlApplet was a delay-load thunk
    into KEYMGR.DLL: cpl.cpp defines the function in C++ without extern "C", the .def exports the bare
    name, and on ARM, where names carry no decoration, keymgr.lib (linked for another function) has that
    name exactly; on x86 it is `_CPlApplet@16` there and the linker takes the C++ function. make-xplib.sh
    now gives an export that only a C++ function of the component can be its decorated name
    (`CPlApplet=?CPlApplet@@YAJPAUHWND__@@IJJ@Z`). No other of the 980 linked images had an export that
    resolved into another DLL. (User Accounts still does not open: it waits for mshtml.)
  - **"Setup cannot copy the file infoctrs.h2"** (the user, adding IIS for FTP): eleven counter header files
    of the CD were never taken (axctrnm.h2, ftpctrs.h2, infoctrs.h2, w3ctrs51.h2, msdtcprf.h, pcnfgmin.h,
    perfci.h, perffilt.h, perfwci.h, pschdcnt.h, rsvpcnts.h). tools/xpsetupfiles.pl made the compressed name
    of a file by replacing its last character with "_"; that is the rule for an extension of three
    characters only: a shorter one gets the "_" added (PERFCI.H_, INFOCTRS.H2_). All eleven are on the card.
    *Then*: the unattended install of iis_common, iis_inetmgr and iis_ftp (sysocmgr /u) copies the counter
    headers and stops at **davcdata.exe**: built, but with unresolved names, and the card takes no image that
    has any. Its five libraries of inetsrv\iis\svcs\cmp\webdav were never built (_dbg, _except, _shlkcache,
    _shmem, _synchro; only _crc was): built now, with `inc\singlton.h` as an edit script (the new and delete
    of Singleton<_X> written out: the compiler of the port takes the operators by the access of _X, C2247),
    and davcdata.exe links whole. *Still missing of what those three components copy* (the file sections of
    iis.inf against the card): iisclex4.dll (six cluster interface IDs unresolved), iisext51.dll
    (CSiteCreator), httpext.dll (more of the WebDAV libraries), certmap.ocx, certwiz.ocx and inetmgr.exe
    (not built), iis_inetmgr.hlp and iis_keyring.hlp (data of the CD). Until they are there the FTP server
    cannot be added from Windows Components.
  - **The files of the FTP server, the common part and the management console of IIS** (the user,
    2026-11-29: "Finish up the iis files"): all nine of the entry above are on the card.
    - *httpext.dll*: the other thirteen libraries of `svcs\cmp\webdav` (_davprs, _evntlog, _exo, _idlethd,
      _langid, _locks, _pclib, _pipeline, _rgiter, _thrdpl, _vroot, _xml, _xmllib). _davprs wanted three edit
      scripts for the compiler of the port: `inc\vrenum.h` (the operators of Singleton named in
      CChildVRCache, C2247), `_davprs\request.cpp` and `response.cpp` (a member function assigned by its bare
      name, `m_pfnState = STransmit`: C3867; written `&CTransmitter::STransmit`).
    - *certmap.ocx*: `ui\admin\wrapmb` (ansi, unicode). *certwiz.ocx*: the CA functions it calls are PRIVATE
      exports of certcli.dll, in certclip.lib; its sources name certcli.lib only (an edit script adds the
      private library). *iisext51.dll*: `admin\sitecreator`. *iisclex4.dll*: the interface IDs of
      `base\cluster\admin\types` (idl, then uuid). *inetmgr.exe*: `setup\inetmgr`, never on a list.
    - *iis_inetmgr.hlp, iis_keyring.hlp* are in IIS6.CAB of the CD with the other 2,562 files of IIS's content.
      The card never had the cabinet: it also holds IIS_i386.cab and IIS_alpha.cab, x86 and Alpha code (the
      HTML Help control a browser downloads). `tools/xpcabdata.pl` writes a cabinet again with its data alone
      (one folder, stored: 15 MB); build/make-xpcddata.sh makes `iis6.cab` so. *Open*: the documentation
      component (iis_doc) names the two cabinets and will ask for them; its lines are to be made x86-only.
    The components are on `build/xp-iis-queue.lst`. Run 52 installs the card and adds the FTP server.
  - **IIS on the user's Pi 3A+, the card of that morning (card55), over Remote Desktop** (so the wireless adapter
    has TCP/IP there: the fix of the instance IDs holds on the board). Three things it showed:
    - *"Setup cannot copy the file IIS_adsutil.vbs"*: a member of iis6.cab, which was on the card. The
      [SourceDisksNames.arm] that tools/xpinfarm.pl adds to an INF of the CD had every disk loose in \arm; the
      x86 line of disk 1 names the cabinet. The tool now keeps a cabinet the card has beside the INF.
    - *"Error writing encrypted data to the Web Server's configuration database (Metabase). 0x80090015"*:
      IIS imports its session key with no key handle (iiscrypt\lib\key.c), which CryptImportKey defines as the
      key exchange key pair of the container; rsaenh of Wine refused it (NTE_BAD_PUBLIC_KEY).
      `third_party/wine/dlls/rsaenh/rsaenh.c`, `patches/rsaenh-import-simpleblob-container-key.patch`.
    - *"No ISM service configuration modules have been installed"* from Internet Information Services: the
      snap-in was the one of IIS 5.0. **The queue had built `inetsrv\iis\ui\admin`, a tree XP's build does not
      enter** (`ui\dirs` names itools only, `ui\admin\dirs` wrapmb only); XP's is `inetsrv\iis\admin`
      (`admin\dirs`), and the CD's inetmgr.dll has its classes (CAppPoolNode, CIISMachine) and iisui.dll its
      InitCommonDll. Built from there now, in the order of its dirs: common2, appconfig, w3ext, certobj,
      common (iisui.dll), ssltools, certmap, certwiz, cnfgprts, logui, dummy\fscfg, dummy\w3scfg, snapin
      (inetmgr.dll); the queue names them. Edit scripts for the compiler of the port: `common\strfn.h` (the
      copy assignment of CStringListEx written out, C2280), `snapin\inetprop.cpp` ((LONG)0 for a CIPAddress,
      C2668), `snapin\pwiz.cpp` (the file begins "fs/*++": text before the precompiled header, which the
      compiler of 2001 skipped), nine files of certmap, certwiz, cnfgprts and logui (a CException caught by
      value, C2316; an empty character constant, C2137). The certclip edit script of `ui\admin\certwiz` is
      gone with that tree.
  - **Every cabinet of the CD that layout.inf names is written again with its data** (the user: "all cab files
    might need to be recreated, and this should be part of the build script"): build/make-xpcddata.sh, a loop
    over them (report/cabs.txt): fp40ext, hscmui, hscxpsp1, iis6, ims, manager, modem, pchdt_w3, tshoot;
    win.cab, winsys.cab and winsys32.cab are code alone and stay out; not driver.cab and sp1.cab.
  - **The card image sizes itself, 1 GB at the least** (the user: "the minimum size should be 1GB and it should
    auto size"; a 2 GB card holds less than the 2 GiB the image was). build/make-xpsetupcard.sh: the sectors
    the volume takes up to its last cluster (`tools/xpfatfit.pl VOLUME need`), the megabyte of the partition
    table, 16 MB, to the next 32 MB, no less than MIN_MB=1024; SIZE_MB still gives a size by hand. Today the
    files take 795 MB. scratch/vm/install.sh makes the emulator's disk 2 GB (QEMU wants a power of two, and
    an installed system with its source left 175 MB free of 2 GB). **Run 53** (13:13 to 13:48): the 1 GB
    card installs to the desktop in the emulator.
  - README: a section "Status" at its head: what is taken from which project, what is missing, what is
    deferred or left out (the user asked for the three lists).
  - *Open from the board that day*: a shutdown stays about a minute on the black screen; Explorer started
    again by itself after the IIS setup.
  - **No C++ global object of an image linked with XP's msvcrt.lib was ever constructed** (found behind
    "DllRegisterServer in inetmgr.dll failed, 0xc0000005": CWinApp never made, so the ATL module had no
    object map; and behind an IIS setup that ended without a word in the middle of
    `register_iis_ftp_writemeta_dlls`, registering logui.ocx: no FTP root, the service not started).
    The run-time declares its tables of initializers (`__xc_a` ... `__xc_z`) with data_seg alone, writable;
    the compiler of the port puts the initializers themselves in `.CRT$XCU` read-only; the linker kept the
    two kinds apart (LNK4078), and the table was empty. `crtw32\h\sect_attribs.h` has ARM with IA64 and
    AMD64 now (read-only sections, `__declspec(allocate)`); the whole run-time built again, and the fourteen
    images that had the warning linked again (the eleven of IIS's admin tree, msvcp60, msvcirt, taskmgr).
    Images linked with the older import library of obj/um were never affected. **Run 54** (15:00 to 15:35,
    the card with it): to the desktop; then the unattended IIS setup runs to its end, the FTP service is
    running, `C:\Inetpub\ftproot` is there, an anonymous login is taken ("230"), and Internet Information
    Services opens with XP's snap-in. The user's Pi: IIS works.
  - **A Pi 3B and a Zero 2 W did not start from the card at all** (the user: no green light, no rainbow
    screen; a 3A+ started). Two things, both in the card's volume:
    - the 1 GB image of that afternoon had 57,281 clusters, and a FAT volume under 65,525 clusters is FAT16
      to a reader that goes by the rule: tools/xpfatfit.pl refuses such a size now, and "need" is never less
      than 66,000 clusters;
    - but the 2 GB image before it did not start those boards either (the user), with clusters of 16 KB and
      tables for 256 GB. With **clusters of 4 KB** both cards the user tried started them: one with tables
      of its own size, one with tables for 32 GB. Why the old boot ROM (BCM2837A1; the Zero 2 W has the same
      die) refuses the other is not known; the tables alone are not it. The card is now 4 KB and 32 GB
      (CLUSTER_KB, GROW_GB of make-xpsetupcard.sh): an image of 1 GB, the volume grown to the card up to
      32 GB, the rest of a larger card left for a second partition.
  - **Text setup could not format a partition NTFS** ("Setup was unable to format the partition"; the user,
    a second partition on the card; only NTFS was offered there because XP offers FAT up to 32 GB only).
    autofmt.exe formatted it and failed at the end, where the new volume is mounted: text setup did not
    load ntfs.sys (`[FileSystems.Load]` of txtsetup.inx had ntfs and ksecdd for every processor but ARM,
    from before they were built). Both are loaded now; the format goes through in the emulator (a 32 GB
    partition on a 64 GB disk, slot 3). FAT formatted all along, and an installation onto a second FAT
    partition copies and starts GUI setup (slot 2). *Open*: the installation onto the NTFS partition to its
    end; the loader reading NTFS; NTFS in the installed system.
  - **format.com, more.com, mode.com, tree.com, chcp.com, diskcomp.com, diskcopy.com** were built as .exe and
    never on the card: make-xplib.sh takes TARGETEXT for a program too.
  - **Windows on a second partition, FAT or NTFS** (emulator, 2026-11-29): the card's first partition holds
    what the Pi starts from (its firmware, the ARC firmware, the loader) and the setup source; text setup
    makes a partition of the rest of the card (C on the unpartitioned space), formats it and installs
    there. On a second FAT partition (slot 2, a 2 GB partition of a 4 GB disk) and on a second **NTFS**
    partition (slot 3, 32 GB of a 64 GB disk): text setup, the loader starting GUI setup from that
    partition, the wizard, the restart, the desktop (17:21 for NTFS). So the loader reads NTFS and
    ntfs.sys mounts the system volume, the first time either ran on ARM. Not looked at yet: chkdsk and
    format.com on NTFS in the installed system, compression, EFS, a real card.
  - **The first partition has a fixed size; `grow_volume=1` of config.txt grows it** (the user, 2026-11-29:
    "1. fixed-sized first partition; 2. no second partition made by the firmware (instructions, or
    unattended setup if it can); 3. an optional flag in config.txt to size the partition automatically, 32 GB
    at most"). arcfw: `FwGrowVolumeRequested` (config.c), `FwSdGrowVolume` (sdcard.c, as SdGrowVolume was,
    no longer called at every start), called in jxboot.c when a system is started. The card keeps its
    tables for 32 GB (64 MB of it), so the flag needs nothing else. In the emulator: without the flag a
    4 GB disk keeps a volume of 1023 MB and 3 GB unpartitioned. *Unattended*: XP's AutoPartition takes
    an existing partition with room and makes none; Repartition deletes every partition of the disk, the
    first one with the firmware among them. So a second partition is made by hand in text setup (four
    keys), and config.txt says how.
  - **The wireless adapter did not start with Windows on a second partition** (the user's Pi 3B, 2026-11-29:
    Code 10 on "Raspberry Pi Wireless LAN", the network set in config.txt from the start, and no
    C:\WLAN.LOG even with debug_wifi=1). bcmwlan read its settings from `\DosDevices\C:\CONFIG.TXT` when it
    started and from nowhere else; with Windows on D: the card's first partition cannot be opened at that
    moment, so it took itself for unconfigured (NDIS_STATUS_ADAPTER_NOT_FOUND) and could not log either.
    Now the firmware hands the `wifi_` and `debug_wifi` lines of config.txt to the driver with the
    description of the controller (bcmwlanhw.h: BCMWLAN_SETTINGS_SIZE bytes of text after
    CM_BCMWLAN_DEVICE_DATA; arcfw config.c fills them as it reads config.txt), and the driver parses those
    first, then the file when it can read it. *Confirmed on the board*: the adapter starts and the network
    works. (My first firmware for it left the length of the configuration data as it was, and the text was
    cut off before Windows saw it: the same Code 10 once more.) Put on the installed card without a new
    installation: arcfw.bin by the Mac, bcmwlan.sys onto the NTFS partition with rb-cli (the user's tool;
    its release of that day overwrites a file on NTFS, on /dev/diskN, not /dev/rdiskN; XP's second
    partition is a logical drive, its index 3).
    *The log*: still none there. The driver now opens it later when it cannot at its start (WlanLog tries
    once a second, by C: and by the ARC name of the first partition) and holds the lines of before in
    memory (16 KB). Built; not on a board yet.
  - **From the Pi 3B that evening** (Windows on a second partition, NTFS):
    - *SOUND.LOG and the sound settings*: bcmsound named the root of the Windows drive, which has no
      CONFIG.TXT there; it now names the card's first partition by its ARC name (init.c). Built, not run.
    - *A run of 40 to 100 Enter in a command prompt while the system starts*: taken for a lost report of
      the keyboard (it reports changes only; the release lost, the held key is repeated until another
      report). bcmusb.c no longer repeats a key after a read of the keyboard that failed. A guess, not
      reproduced.
    - *The clock*: w32time polls at each start, and when the server's name does not resolve (the
      network not up yet) it tries again after ResolvePeerBackoffMinutes, 15, doubling: "only on a
      schedule" (the user). 1 minute now (register.cpp, and in hivesys). Built, not run.
    - *A shutdown still takes about a minute.* Not found. See the next entry: it may be the same thing.
  - **OPEN, serious: the nonpaged pool fills up in a few hours.** The NTFS installation of slot 3, left at
    its desktop for 3.5 hours (512 MB): "cmd is not a valid Win32 application", "D:\WINDOWS\system32 is not
    accessible. Insufficient system resources". MmAllocatedNonPagedPool 44,718 pages of 44,720 (175 MB).
    The files are whole (cmd.exe read off the volume is the build's). The pool is 96% blocks of 40 bytes
    billed to **svchost.exe, pid 616**: I/O completion packets of the quota kind (PacketType 2) whose key is
    ntdll's RtlpExecuteWorkerRequest: work items queued to the thread pool of ntdll (RtlQueueWorkItem) and
    never taken off, some four million of them (about 300 a second). So in that svchost something queues
    work without end, or its worker threads do not run. Not known yet: which service, whether it is there
    on a FAT installation too (nothing says it is NTFS's), and since when (the emulator's installations
    are seldom left running for hours). To do first: the services of that svchost (tasklist /svc), the
    count of its worker threads, the function and context of the queued items (the packets' ApcContext
    and Information: 0x113bdxxx stepping by 0x18, 0x153a68).
  - **FOUND and fixed: the nonpaged pool fills up (the entry above).** It is pchsvc.dll, the Help and
    Support service of netsvcs, and any change in \WINDOWS\PCHealth\HelpCtr\Batch sets it off; FAT or
    NTFS alike (three files copied there: 521,000 work items queued in two minutes on the FAT
    installation of run 48, the pool at 27,000 pages and rising).
    - *What happens* (read off the stopped machine: `pixp-build/scratch/vm/vread.pl`, counters by `poolwatch.sh`, a process's memory by the
      memory manager's page tables through QEMU's `xp`): the service waits for the directory's change
      notification with RegisterWaitForSingleObject **without WT_EXECUTEONLYONCE**. The handle stays
      signaled until the callback (BatchCallback) reaches FindNextChangeNotification, and for all that
      time ntdll's wait thread queues the callback again, as fast as it runs. The callback first sets
      a timer of 5 s (m_batch_Timer.Set), which waits for a running timer callback: BatchCallback2,
      which starts HelpSvc.exe and waits up to 30 s for it (CComRedirectorFactory::StartServer). So
      one start of HelpSvc.exe is 30 s of queueing. On a PC that is a second and a few thousand items;
      here it is hundreds of thousands, each an I/O completion packet of 40 bytes of nonpaged pool,
      and each one, when it runs at last, a FindNextChangeNotification of its own: another pending
      IRP on the directory.
    - *The machine of 3.5 hours was worse, a deadlock*: the pool of ntdll had its 30 threads (after
      30 the next comes after 30 << 13 ms), one in RtlDeleteTimer waiting for a timer that had fired
      (State fedcb21d: fired, deleted, RefCount 1) and whose callback sat in the queue behind the
      others; 29 in MPC::Pooling::Base::AddRef waiting for the first. 168 items run, 4.5 million
      queued, HelpSvc.exe never started.
    - *Fix* (helpsvc.cpp of core\pchsvc): the wait is WT_EXECUTEONLYONCE and BatchCallback makes it
      again after FindNextChangeNotification, as the same file does with its pair of idle events. A
      deviation from XP's source, where the same race is, only short. Same test after: 60 items run,
      none queued, the pool at 450 pages, HelpSvc.exe started. On the card as card66 (pchsvc.dll put
      into the image of card65; no installation run).
    - *Not on the Pi so far* (the user): it needs a change in that directory, which setup's own two
      cabinets (hscxpsp1.cab, hscmui.cab, still there on run 48) are before the service watches.
      Whether HelpSvc.exe ever takes those cabinets in is not looked at.
  - **autochk hung on the NTFS volume of slot 3 (fixed, below)** ("CHKDSK is verifying indexes (stage 2 of 3)...
    88 percent completed", for good, twice): its one thread sleeps in MESSAGE::DisplayMsg's
    `while (InterlockedCompareExchange(&_inuse, 1, 0)) NtDelayExecution`, called from
    NTFS_SA::VerifyAndFix: the message object was left in use by a message before (a Set without its
    Display, or a Display that returned early: a message text autochk's table does not have?). The
    volume was dirty from a reset with the pool full and from rb-cli's writes; what chkdsk found at
    88% is not known. Keys do not skip the check (no keyboard in autochk with a USB keyboard?).
    The disk is kept: /run/media/dani/BigDisk/pixp-vm/xp-inst3.img.
    - **FOUND and fixed, and it is not autochk's: `va_arg` on ARM.** chkdsk did find something in an
      index at 88% and logged it (MESSAGE::LogMsg, which locks the message object);
      BASE_SYSTEM::QueryResourceStringV faulted formatting the line (a read at 0xC: WSTRING::QueryWSTR
      of a null `%W` argument); VOL_LIODPDRV::ChkDsk's `__except` caught it and called DisplayMsg, which
      waits for the lock the log call still held. The null was a word of padding: XP's stdarg.h
      (public\sdk\inc\crt and base\crts\crtw32\h) has no ARM and ends in "a guess at the proper
      definitions for other platforms", `ap += _INTSIZEOF(t)`. The compiler puts an argument of 8 byte
      alignment (__int64, double, LARGE_INTEGER) at the next multiple of 8, so after an odd number of
      words the guess reads it one word early (`ldrd r2, r3, [r8], #8` in the image, no rounding) and
      every argument after it too. Both headers now have an ARM branch (`_APALIGN`, as the compiler's
      own header), ported\...\stdarg.h.ntdiff.
      Who reads such arguments (46 files of the tree, `scratchpad/va64.txt`'s search): **msvcrt.dll's
      printf family** (output.c: `%f`, `%I64d` first or after an even count of words were wrong),
      user32's and shlwapi's wsprintf (`%I64`), ulib/autochk's messages, ole32's and urlmon's debug
      output, lsasrv's audit marshalling, ADSI's and comsupp's IDispatch helpers, hhctrl. The static
      run-time of the port (sdk\crt, in ntdll and the kernel) has its own stdarg.h with ARM and was right.
      Rebuilt: ulib.dll, autochk.exe (ntlib), msvcrt.dll, user32.dll, shlwapi.dll; then ole32, lsasrv,
      urlmon, ADSI, comsupp, hhctrl. Run on the kept disk: the check goes through, the desktop comes,
      `chkntfs d:` says "D: is not dirty". Not rebuilt: components that only *call* such functions need
      nothing; any other reader the search's list of type names missed is not found yet (the sweep of
      2026-11-29 for architecture conditionals without ARM looks for them).
  - **The other places without an ARM case (2026-11-29, after the stdarg finding).** Two read-only sweeps
    (ARM-SWEEP.md: headers and the core components; ARM-SWEEP-DX-IIS.md: DirectX and IIS) and what was
    done about them are in **ARCH-CASES.md**, the list to go through again for ARM64. Patched and built:
    RtlFormatMessage's 64-bit inserts from a va_list; smss's PROCESSOR_ARCHITECTURE ("ARM", was
    "Unknown"); shell32's IsX86 (Control Panel's Network Setup Wizard and System Restore tasks, the
    User Accounts of Home Edition); syssetup's ARCH_DIR; setupapi's alternate platform switches; the
    SYSTEM hive limit (a quarter of memory, 200 MB at most; was 32 MB); the run-time's UNALIGNED; x86's
    alignment rule for the probes of the I/O manager and win32k; the Fast User Switching Compatibility
    service (registered on ARM all along, its ServiceMain compiled for x86 only); PMCCNTR and CNTVCT in
    the random number generator's seed (kernel mode); DirectMusic's interleaved mixers (they dropped
    every sample); the read barrier of IIS's date cache. Left as it is: IMAPI (no CD burning on a Pi).
    Run on the FAT installation of slot 2 with the kernel, win32k, ntdll, smss, shell32, setupapi,
    syssetup, ksecdd, msvcrt, shsvcs put in: desktop; `set processor` shows ARM;
    `net start FastUserSwitchingCompatibility` leaves it RUNNING. Not exercised: FormatMessage with a
    64-bit insert, a hive over 32 MB, a misaligned probe, the mixers (no sound device in QEMU), the
    Control Panel tasks. On the card as card68.
  - **IPSEC Services starts (2026-11-30).** It ended with error 126 at every start ("IPSEC Services |
    %%126" in the System log, the user: "it keeps throwing errors in the eventlog"). Three things:
    - *ipsecsvc.dll was not linked*: the policy agent links oakley.lib, Microsoft's IKE, which is in
      no tree (XP SP1, Server 2003, Windows 2000; searched again). `ported\net\ipsec\oakley` is the
      port's own module behind net\ipsec\inc\oakdll.h: it lets the agent run (policy database, its
      RPC interface, the filters in ipsec.sys; permit and block filters need no negotiation) and
      answers truthfully that there are no associations. **It does not negotiate**: a request for a
      negotiation fails with ERROR_NOT_SUPPORTED, and traffic of a filter with a negotiate action
      does not flow. A real IKE (RFC 2407 to 2409, Kerberos/certificate/preshared key) is still to
      be written; this is a part of the component, not the component.
    - *fips.sys was not linked* (ipsec.sys takes its ciphers from it and answers every request with
      STATUS_CRYPTO_SYSTEM_INVALID, 0x80090337, without it): Add, Sub, Compare (the RSA library's
      arithmetic of N DWORDs) and desparityonkey, in `ported\ds\security\rsa32\bignum.c`.
    - *fips.sys did not load* ("A device attached to the system is not functioning"): the driver
      checks a DES MAC of its own file when it starts, which XP's build writes into the image after
      the link with macutil.exe. `tools/xpfipsmac.pl` is that step (make-xplib.sh runs it for the
      component; its DES is checked against the standard's example, its MAC against OpenSSL's).
      The driver's known answer tests (SHA-1, DES, 3DES with two and three keys) pass with the
      port's rsa32 (run on the host with the driver's own vectors).
    How it was found: the trace of the service's start in lsass (`scratchpad/ipstrace.py`: the base of
    the DLL from the return address of RegisterServiceCtrlHandlerW, then each step's return value).
    Run 48's disk with the three files: `sc query policyagent` RUNNING. ipseccmd.exe is a Support
    Tool and not installed; the IP Security snap-ins are not tried.
  - **DirectDraw (2026-11-30): ddraw.dll links and draws.** Its software layer, the HEL (`dd\ddraw\ddhel`),
    is in no tree; `ported\multimedia\directx\dxg\dd\ddraw\ddhel` is the port's own (ddhel.c, helblt.c,
    junction.c: some 2,900 lines, written by a sub-agent from what `ddraw\main` calls and expects, then
    built and run here). With it `ddraw\main` compiles whole (35 of 35) and ddraw.dll has nothing
    unresolved; ddrawex.dll links too (ddrawp.lib: make-xplib.sh now knows the rule "ddrawp.def:" written
    without $(O)).
    - *What it is*: DirectDraw in emulation only (no HAL in the display driver yet): surfaces in system
      memory; the primary a shadow of the screen in the display's format, read back from the screen before
      a Lock or a Blt that needs what is there, put on screen with SetDIBitsToDevice after an Unlock or a
      Blt, through the clip list; colour and depth fills, SRCCOPY/BLACKNESS/WHITENESS, source and
      destination colour keys, stretching and mirroring (nearest neighbour), conversion between RGB
      formats and from 8-bit palettes; flipping chains; palettes.
    - *What it is not*: overlays, alpha blits, other ROPs, colour key ranges, sprites, FOURCC surfaces
      (each returns DirectDraw's own "no hardware"/unsupported error). `RegisterSpecialCase`, a private
      export in no tree, returns E_NOTIMPL (nothing on the CD imports it).
    - *Run* (`ported\sdktools\ddtest`, run 48's disk): every call succeeds; the stretched gradient, the
      colour keyed sprite and the square written into the locked primary are on the screen as they
      should be. **Not tried yet**: full screen with mode changes and Flip, 8 and 24 bits, GetDC on
      surfaces, a mode change under a running program, more than one window over the clip list.
    - d3dim700.dll (Direct3D 7) still lacks its software rasterizers and geometry front end: d3dtnl,
      rcspan, rspanini, rsetup, rd3dif, x3d and the libraries of x86 (rmmxspan, ikpsgp700, iwpsgp700).
  - **Direct3D in software (2026-11-30).** d3dim700.dll (Direct3D 7), d3dim.dll (the interfaces before
    it), d3d8.dll and the reference rasterizer d3dref8.dll link whole. The rasterizers had not failed for
    x86 assembly, as written above: their sources are made by m4 in pass 0, which never ran (GENTGT as
    obj\arm in rastrule.mk, a ";" in m4's include path). The C spans and the C triangle setup are what
    ARM has; the MMX spans and the geometry libraries of Intel and AMD are x86's. `ddtest d3d` (emulator):
    Direct3D 7 enumerates "RGB Emulation", creates the device on a system memory surface, clears and
    draws a Gouraud shaded triangle, on the screen as it should be. `ddtest full`: exclusive full
    screen, sixty frames with Flip, the back buffer holds the frame before each time.
    - *Direct3D 8* (`ddtest d3d8`, emulator): Direct3DCreate8, a windowed device of D3DDEVTYPE_REF
      (d3dref8.dll, which is not on XP's CD: the port puts it there), a clear and a shaded triangle
      read back from the back buffer and presented: every call succeeds. HAL needs a driver, SW a
      registered rasterizer. *Not run*: d3dim.dll, textures, the z-buffer.
    - *dxdiag.exe* links but for five functions of D3DX 8 (its Direct3D 8 test), which the trees have as
      binaries of x86 only: not on the card.
    - *One display mode*: the display driver offers 1024 x 768 at 32 bits and nothing else, so
      SetDisplayMode(640, 480, 16) is refused (E_NOTIMPL) and full screen programs keep the desktop's.
    - *The build*, found on the way and not changed: nmk.awk does not map rule targets written as
      obj\arm onto $(O) and does not quote ";" in a command; srcmacro.sh does not read
      `$(TARGET_DIRECTORY)_SOURCES`; make-xplib.sh finds a library by its bare name even where the
      sources name it by a path (d3dim.dll would have taken Direct3D 7's rcspan.lib) and does not model
      /Yu for C sources; in the list Direct3D's lines come before ddraw's, whose ddrawp.lib they link.
  - **DirectShow (2026-11-30): quartz.dll links and plays.** The tree has DirectShow's filter libraries
    but not the directory that links them into quartz.dll (`dshow\compdlls\quartz`, named by dshow\dirs).
    `ported\multimedia\dshow\compdlls\quartz` is the port's: the class table as XP's quartz.dll has it
    (51 of its 57 entries, read off the CD's image), its nine exports, its registration (file type check
    bytes, protocols, proxy, type library), and the identifiers no library defines (qzguids.c, values
    from the tree's headers). 45 filter libraries in the list; devenum.dll whole. `ported\sdktools\dsplay`
    (emulator): RenderFile of an uncompressed AVI builds file source, AVI Splitter, Video Renderer and
    runs to EC_COMPLETE, the picture in its window.
    - *In no tree*: the MPEG-1 audio and video decoders and their property pages, the QuickTime parser,
      quartz's icons; mciqtz32.dll (the MCI driver over DirectShow: **Wine's**, `dlls/mciqtz32`,
      vendored, since nothing else has it; built, not tried); Media Player 6.4 (mplayer2.exe is a stub
      over msdxm.ocx) and Media Player 8, x86 binaries. mplay32.exe (Media Player 5.1) is the player the
      port has: it plays the same AVI through mciavi32 already.
    - quartz.dll must be registered after devenum.dll (the first registration in the test failed for
      that and left no file types: "cannot render"). Whether setup's order (syssetup.inf) does so is to
      be seen in an installation.
    - An AVI compressed with Microsoft RLE (scratch/vm/mkavirle.pl) plays too, through the AVI
      Decompressor and msrle32.dll.
    - *Not tried*: sound (no device in the emulator), Video 1 and MJPEG, WAV, MIDI,
      the Video Mixing Renderer over the port's DirectDraw, the MCI path.
    - tools/wine-vendor.sh, run for mciqtz32, also changed files of other modules (usp10's pixp_lpk.c
      deleted, generated parsers different): those were put back; the tool no longer reproduces the
      vendored tree as it is.
  - **Display modes (2026-11-30).** The miniport offered the firmware's one mode. Now: that mode (0) and
    640x480, 800x600, 1024x768, 1152x864, 1280x720, 1280x960, 1280x1024, 1600x1200, 1920x1080 where the
    monitor holds them, each at 16 and 32 bits; a mode is set by having the VideoCore allocate another
    frame buffer through the mailbox (bcmvideo.c: BcmSetMode; mailbox.c, a file with the kernel's
    services, which a miniport's own includes do not have). The VideoCore scales to the monitor.
    - *The default*: the hardware profile's key, which the window manager reads first, has setup's
      size without a depth; with one mode it did not matter. The miniport writes the monitor's own
      mode there and in its own key wherever the settings are not whole (run 56, below).
      Seen: an installed disk (run 48) came up in 640x480 with the first version, in 1024x768 with this.
    - *Run* (emulator, slot 4): DirectDraw enumerates six modes; `ddtest full` sets 640x480 at 16 bits,
      flips sixty frames, restores the desktop's mode; all calls succeed.
    - *Not known*: the board (the scan line the real VideoCore gives for these widths is taken to be
      width times bytes: a mode that comes out otherwise is refused and the one before set again);
      a bug check while another mode is set (BcmResetHw asks for mode 0 again; if the VideoCore gives
      its buffer at another address than the HAL has mapped, the text is not seen); a fresh
      installation with this miniport (run 55 has the one of before on its card, on purpose).
  - **dxdiag.exe runs** (2026-11-30): the five functions of D3DX 8 it calls are the port's own
    (`ported\multimedia\directx\dxg\d3dx8`: three matrices, and a texture loader for uncompressed DIB
    resources; checked on the host against values measured on Microsoft's D3DX). It shows DirectX 8.1,
    "ARM-CortexA53 (4 CPUs)". Its Direct3D test needs a HAL and stays unavailable; dplayx.dll
    (DirectPlay 4, three components) is not built and its page will say so.
  - **A mistake of the night, and what it showed**: tools/wine-vendor.sh, run to add mciqtz32, builds every
    Wine module from the whole tree of Wine, without the port's own files in third_party\wine (usp10's
    pixp_lpk.c): usp10.dll came out empty, the card had none, and GUI setup of run 55 stopped with
    "usp10.dll was not found". All modules of MODULES built again from third_party\wine; the card made
    again. The tool should build into a place of its own, or not at all.
  - **Run 55 (2026-11-30, emulator, the card of the night with the miniport of before): the desktop in
    37 minutes**, no dialog. On it: IPSEC Services and fips RUNNING, no IPSEC line in the System log (the
    errors left there: Setup 60055, DCOM 10005 for netman, VSS 8193, MsiInstaller 1711 for WebFldrs, all
    known); the adapter with its DHCP address; PROCESSOR_ARCHITECTURE=ARM; dxdiag starts; setup's own
    registration of quartz.dll is good (dsplay renders the RLE AVI without any regsvr32); `ddtest d3d`
    draws. `ddtest d3d8` draws nothing there: d3dref8.dll is in no list of setup (it is not on XP's CD);
    layout.inx has it now, to be seen in the next installation. The first start of this run stopped at
    the list of partitions (the card's fixed first partition: scratch/vm/install.sh now sets
    grow_volume=1 on its copy), the second at "usp10.dll was not found" (the entry above).
  - **Run 56 (2026-11-30, emulator, with the miniport of modes): the desktop in 35 minutes at 1024x768**;
    d3dref8.dll installed. After the next start the desktop was 640x480: the first logon had written
    800x600 without a depth into the hardware profile's key (which was not there when the miniport
    wrote its default once), the window manager could not match that and took 640x480. The rule now:
    at every start, where the profile's settings have no DefaultSettings.BitsPerPel they are not a
    choice of Display Properties (which writes all of them) and the monitor's own mode is written; no
    marker value. With that miniport put on run 56's disk: 1024x768 again, `ddtest d3d8` draws its
    triangle through the installed d3dref8.dll, `ddtest full` as before. The card as card72 has it;
    a whole installation with this last version of the miniport has not been run.
  - **Run 57 (2026-11-30, emulator, card72, the card as it is given out): the desktop in 36 minutes; after
    a restart 1024x768 still**; `ddtest full` (six modes, 640x480 at 16 bits, sixty flips), `ddtest d3d8`
    and `dsplay` of the RLE AVI all as they should be, with nothing registered or copied by hand but the
    two test programs. The watcher of scratch/vm/cmds.sh no longer sees the end of a shutdown (the
    watch.sh written again that night prints differently): the machine does turn itself off.
  - **Run 58 (2026-11-30, emulator, card73: card72 plus mpgcodec.ax): the desktop in 35 minutes, and setup
    registers the MPEG decoder itself.** After a restart, with only `dsplay` and the two clips copied on
    and nothing registered by hand: `dsplay` of the MPEG-1 video shows its pattern and frame counter;
    the graph of the clip with sound (Source, MPEG-I Stream Splitter, MPEG Video Decoder, MPEG Audio
    Codec) runs to EC_COMPLETE in 6.4 s, 150 pictures and 264,960 samples of the 439 Hz tone.
  - **MPEG through DirectShow (2026-11-30): FFmpeg's libavcodec behind two filters of the port.** The user:
    "can we pull codecs from vlc??", then yes to FFmpeg itself (VLC's decoders are libavcodec), an LGPL
    build. XP's two decoders (`filters\mpeg1\codec`: MPEG Video Codec, MPEG Audio Codec) are in no tree.
    - `third_party\ffmpeg`: FFmpeg 4.4.5 (ffmpeg.org; sha256 of the archive in its README), the 85 sources
      and the headers of mpeg1video, mpeg2video, mp1/mp2/mp3 (fixed point) and their parsers, configured
      LGPL, plain C (no assembler), no threads; no file of it changed. `tools/ffmpeg-config.sh` makes the
      configuration, `build/make-ffmpeglib.sh` the library, `tools/ffmpeg-vendor.sh` the vendored subset.
    - `ported\multimedia\dshow\filters\mpeg1\codec`: **mpgcodec.ax**, the two filters with XP's CLSIDs,
      pin types and merits (read off the CD's quartz.dll), their own YUV to RGB and sample conversion.
      In setup's layout and its list of DLLs to register (run 58).
    - *Run* (emulator, slot 4, run 57's disk; written and tested by a sub-agent, the picture looked at
      here): the 6 second MPEG-1 clip plays in 6.4 s with its pattern and frame counter right; the audio
      (MP2) decodes to 264,960 samples of a 439 Hz tone (the clip's is 440). About 5 ms a picture of
      352x240 to decode and 3 ms to convert, in QEMU, which says little about a board.
    - *Open*: RenderFile of a file with sound ends early in the emulator (2.7 s of 6): the DirectSound
      renderer connects with no sound device there and its clock runs away; to be looked at where there
      is sound. Nothing audible verified; stereo, layers I and III and MP3 not tried; MPEG-2 video has
      no splitter to deliver it (the tree's is MPEG-1 only); seeking not tried.
  - **card75 (2026-11-30): card74 with opengl32.dll and glu32.dll, and \PIXPPORTS\GAMES on it** (Chocolate Doom with
    Freedoom Phase 1, SDL Quake with LibreQuake lite; 78 MB, 272 MB left free on the 1 GB volume; staged in
    pixp-build/nt4apps/disk beside NT4APPS, their Start menu entries by tools/xpstartmenu.pl). **Run 60 (emulator, the
    evening of 2026-11-30): installs in 34 minutes**; chocolate-doom.lnk and sdlquake.lnk are in the Start menu
    (PiNT Games), `glinfo generic` draws on "GDI Generic" 1.1.0, and Doom and Quake start from C:\PIXPPORTS. The games are
    GPL: the card may be passed on once the pixpports repository is public.
  - **Ports (2026-11-30): a second repository, pixpports** (the user: "start a new repo called pixpports"), built with this
    tree's make-xplib.sh from `ported\pixpports` of the build tree: Irrlicht 1.8.5, SDL 1.2.15 with SDL_mixer and
    SDL_net, Chocolate Doom 2.3.0, SDL Quake 1.0.9. For them here:
    - `multimedia\directx\dxguid` (dxguid.lib, the identifiers of DirectX as data: the trees have an x86 binary
      only; the headers define them under INITGUID). The port's own.
    - D3DX 8 (`dxg\d3dx8`): `D3DXFilterTexture` written (the mipmap levels of a 2D texture, from teximage.cpp);
      `D3DXAssembleShader` returns E_NOTIMPL: **no shader assembler** (vertex and pixel shader materials fail);
      since 2026-12-02 with the reason as text in an ID3DXBuffer (`D3DXCreateBuffer` written), because Irrlicht
      takes "no text" for success and read code that was not there once pixpd3d8.dll had pixel shaders.
    - *Run* (emulator, run 59's disk): Irrlicht's software renderer draws a textured, lit cube and a sphere
      through it; Chocolate Doom plays Freedoom's demo in a window (no sound asked for).
    - **OpenGL (2026-11-30; the user: "Can we get opengl working next?"): opengl32.dll and glu32.dll link whole and
      draw.** The entry points of the API from the C of the tree (`client\arm\sources`: glapi.c, noopapir.c;
      x86 and IA64 have them in assembler), the generic server (`server\generic`, glgen.lib) built for the
      first time (an ARM branch in its makefile.inc for the header of assembler constants: nmk has no
      recursive nmake), and the NURBS libraries `glu\nurbs\core` and `nt` added to the list. *Run*
      (emulator): Irrlicht's OpenGL driver on "GDI Generic, OpenGL 1.1.0": the textured, lit cube and the
      sphere through it, 35 frames a second at 320x240. Software only; a hardware driver would be an ICD
      for the VideoCore (Mesa's vc4 and v3d as the source), not started. Not yet on a card (the next
      build of one takes them, the files being whole now); XP's own OpenGL programs (the 3D screen savers)
      not tried.
    - *Open*: Irrlicht on Direct3D 8 (the reference device)
      ends without a word after naming the display driver: not looked at yet; dinput8.lib is found by its
      bare name as the static dilib (make-xplib.sh), so DirectInput8Create did not resolve.
  - **Run 59 (2026-11-30, emulator, card74: the Recovery Console, the firmware entry for it, rsaenh writing a
    generated key at once): the desktop in 36 minutes.** On it, with only `cptest` copied on: `cptest make`,
    a restart, the console from the firmware menu (finds C:\WINDOWS, logon, FIXBOOT), EXIT, Windows starts,
    `cptest check` passes.
  - **XP Recovery Console on the card (2026-11-30; the user: "let's try to also get the command console onto that").**
    `spcmdcon.sys` (`base\ntsetup\textmode\cmdcons`, with `ds\ds\src\sam\lib\recovery`) builds for ARM as it is; three things
    of the port around it:
    - its sources end with `link -edit -section:.rsrc,!d` (the messages are read from the resources all the
      time it runs); without that the first message was STOP 0x50. `tools/pekeepsection.pl`, run by
      make-xplib.sh after the link (a cached build does not run it: NOCACHE=1 once).
    - started three ways: R on the Welcome screen of text setup; F10 while the setup loader starts; and the
      entry "Windows XP Recovery Console (Text-only)" (the user's name for it) of the firmware menu, which runs
      `arm\setupldr ImageType=cmdcons`. SETUPLDR on ARM takes the console from the directory it was started
      from, not `\cmdcons`: nothing is copied by an installation, every card has it.
    - FIXBOOT on the boards copies the system loader again (`\arm\osloader.exe` to `\OS\WINNT50`); FIXMBR is
      off, as XP has it on ARC machines. The boot selection is not rewritten (a damaged environment falls
      back to the one built into the firmware, which is that of a normal installation).
    - *Run* (emulator): from the setup card with R: prompt, MAP, DIR, HELP. On an installation (run 58's
      disk), from the firmware menu: finds C:\WINDOWS, logon with the blank Administrator password, COPY,
      DISABLE and ENABLE of a service, DISKPART's list; osloader.exe deleted from the host, FIXBOOT, EXIT,
      and Windows starts again.
    - *Open*: not tried on a board (USB keyboard in the console, a card with a second partition); FORMAT,
      CHKDSK, EXPAND and deleting a partition in DISKPART not run; the console lives on the card it repairs,
      so it is no help when the firmware files or the FAT volume themselves are damaged.
  - **IIS Admin did not start after a restart: NTE_BAD_SIGNATURE (a board, the user, 2026-11-30).** Wine's rsaenh
    wrote a generated key pair to the registry only when the container was released; inetinfo holds its
    machine container until it is killed at shutdown, so the keys the metabase's session key was signed
    with were never saved. `CryptGenKey` now writes the container at once
    (`third_party\wine\patches\rsaenh-genkey-persist.patch`). `sdktools\cptest` (make, restart, check):
    before, CryptGetUserKey fails with NTE_NO_KEY after the restart; after, both key pairs are there and the
    signature verifies. An IIS installed before the fix stays broken (its metabase is signed with a lost
    key): IIS has to be installed again. Not tried with IIS itself in the emulator (its installation there
    has no IIS set up).
  - **Hardware MPEG-2/VC-1 decode through the firmware: shelved (the user, 2026-11-30).** The firmware of the
    boards up to the Pi 3 decodes them only with a per-board licence key (`decode_MPG2=`, `decode_WVC1=` in
    config.txt); the Pi 4 and 5 have no such decoder at all. MPEG stays in software (mpgcodec.ax).
  - **The slow shutdown of the boards (about a minute at a black screen), looked at in the emulator**
    (scratch/vm/sdtime.sh: a shutdown timed, the screen's colour and what each processor runs every three
    seconds): 18 seconds there from the command to the machine off; the screen is black from second 12, and
    at that moment services.exe, svchost, lsass and csrss are still running: **the black screen is the
    time the services are stopped in**, not the kernel's own shutdown (3 seconds after it). So on the
    boards a service, or several, is not stopping and is waited for (WaitToKillServiceTimeout is 20
    seconds for each): something the emulator does not have, the wireless adapter and what depends on
    the network over it first of all. Not reproduced, so not found: to be narrowed on a board (the same
    shutdown with the wireless settings taken out of config.txt; `net stop` of dhcp, w32time,
    lanmanworkstation, termservice one at a time, timed).

**Reported from the card78 installation on a Pi 4 (the user, 2026-12-01).**
- *No PiNT groups in the Start menu*: the RunOnce command that finds the drive of the programs was longer
  than the 260 characters a RunOnce command may have, and never ran. Shortened (tools/xpstartmenu.pl, 183
  characters); in QEMU the command makes both groups and their shortcuts (absolute paths, directory id -1,
  work). Card79. *Not seen*: through a setup run; with Windows on a partition of its own.
- *The context menu of a folder comes up black below its third item* (1920 by 1080, HDMI): not
  reproduced in QEMU at 1024 by 768, by the keyboard. Open.
- *Explorer restarts silently when going between driver.cab and a folder*: not reproduced in QEMU
  (explorer on the cabinet, up, back, up). Open: the user's steps are needed.
- *MsiInstaller 11711, "WebFldrs XP -- Error 1711", and VSS 8193, CoCreateInstance 0x80040154 (19 times
  during setup)*: both are in the application log of the run 61 installation in QEMU as well, so older
  than card78. Not looked into.

## Mesa's v3d driver in pixpgl.dll (2026-12-01)

- *The dump of control lists as text (V3D_DEBUG=cl, clif)*: Mesa's packet decoder reads its packet
  descriptions with expat and zlib, neither built here; `clif_dump*` in
  `third_party/mesa/overlay/src/gallium/winsys/v3d/pixp/pixp_v3d_drm.c` do nothing.
- *Sharing buffers between processes (PRIME, FLINK), compute shaders (SUBMIT_CSD), performance
  monitors, the shader cache on disk*: not in bcmv3d.sys or refused by the layer; Mesa is told so by
  GET_PARAM and runs without them.
- *Fences*: a job of bcmv3d.sys is over when its request returns, so every fence and synchronisation
  object is a number that has always been signalled. Right while the driver runs one job at a time.
- *Presentation*: the back buffer is read back through a transfer (out of the tiled order, from
  memory that is not cached) and goes to the window by GDI. Slow; the way out is a raster target the
  frame buffer driver shows, or the texture unit copying into it.
  *2026-12-02*: the buffers of a window are in raster order now (v3d_resource.c: GDI copies from the
  mapping of the buffer, no buffer made for each frame). Built, not run on a Pi 4. The copy by GDI stays.
- *bcmv3d.sys is not installed or started by setup*: started by hand (`net start bcmv3d`) for tests.
  Without it Mesa uses softpipe as before.

## Screen savers (2026-12-01)

No installation had a screen saver: none was in the component list (SETUP-GAPS.txt named all eleven).

- *Built now, XP's own, tried in the emulator*: scrnsave.scr, logon.scr, ssbezier.scr, ssmarque.scr,
  ssmyst.scr, ssstars.scr (`shell\osshell\control\scrnsave`, with its library `common`). make-xplib.sh
  did not know their kind of program (UMAPPL_NOLIB: the resources are the .rc of SOURCES, the extension
  UMAPPLEXT); before that Marquee and the logon saver were black and Blank showed an empty message box.
- *ss3dfo, ssflwbox, sspipes, sstext3d of XP are Direct3D 8 programs* and want d3dx8.lib (and
  d3d8rgb.lib), of which the tree has the headers only. Not built.
- *The OpenGL ones of the same tree* (`multimedia\opengl\scrsave`: 3dfo, flwbox, pipes, text3d, maze;
  what Windows 2000 shipped under the same names; XP's `dirs` no longer builds them) build whole.
  **The user, 2026-12-01: "Yes, ship them"**: in build/xp-components.lst, on the card under XP's names
  until the Direct3D 8 ones can be built, with ssmaze.scr (a line of its own in layout.inx).
- *ssmypics.scr* (printscan): not looked at.
- *The OpenGL savers in the emulator, on softpipe (2026-12-01)*: Flower Box, Flying Objects, 3D Text
  and 3D Maze (which sets 640 by 480) draw right; **3D Pipes showed a black screen for the minute it
  was given**: softpipe being slow at 1024 by 768, or a fault; not looked into. None run on a Pi 4.
- *3D Pipes black in the emulator*: it is the one saver that draws without a back buffer. `glinfo
  single` (a format without one, the triangle, glFlush, then the window read by GDI) shows that path
  right on softpipe, so the cause is elsewhere; open. card81 has all eleven savers; it was not put
  through an installation (card80 was; the savers themselves were tried on that installation).

## USB devices for XP's own drivers (2026-12-02; the user: game controllers, mass storage, webcams)

`drivers\bcmusb\usbbus.c`, in bcmusb.sys, as planned on 2026-11-28: every function the host finds that is
not a hub, keyboard, pointer or the Ethernet of bcmeth.sys becomes a device object, a child of the keyboard
controller the HAL enumerates (ARC\KeyboardController, whose function device is bcmusb's port: it answers the
query of bus relations), with the identifiers the hub driver of Windows gives (USB\Vid_xxxx&Pid_xxxx&Rev_xxxx,
USB\Class_xx&SubClass_xx&Prot_xx, the serial number as the instance), and answers
IOCTL_INTERNAL_USB_SUBMIT_URB with the transfers of the host: descriptors, SELECT_CONFIGURATION and
SELECT_INTERFACE, control transfers (the class and vendor requests, status, features), bulk transfers through a
64 KB buffer of the host adapter, the reset of a pipe. A child has a thread that runs its requests one at a time
and looks at the channel of a bulk pipe until it halts. XP's `usbd.sys` and `usbstor.sys`
(`drivers\wdm\usb\usbd`, `drivers\wdm\usb\driver\usbmass`) build unchanged and are in the component list;
layout.inf had their lines.

- **In the emulator (Pi 3, QEMU's usb-storage behind its hub)**: "USB Mass Storage Device" found, usbstor
  started, "QEMU QEMU HARDDISK USB Device" on disk.sys, the FAT16 volume mounted as D:, its directory listed
  and its file read.
- **Drivers of the port install without the Found New Hardware wizard (2026-12-02, emulator).** The wizard
  came up for the first USB stick, and what was written here about it ("the port has no signed catalog")
  was wrong. The port has had its own signing since the product catalogs (above): a test root that setup
  installs, and nt5.cat and nt5inf.cat signed under it, of every file of a card. On the installed system
  `disk.sys` verifies against NT5.CAT with the driver policy (the catalogs in CatRoot have the system
  attribute: `dir` and `mdir` do not list them without /a, -a). The stick asked because of how the
  drivers got there: copied from a zip onto a system installed from a card that did not have them, so
  usbstor.sys was first not in the Windows source at all (NEEDMEDIA, which a server side installation
  cannot ask for) and then in no catalog (blocked: XP's setupapi refuses an unverified file in a
  non-interactive installation whatever the policy says). Three things, each tried:
  - *An update brings its catalog*: `pixpcat.exe` (`ported\sdktools\pixpcat`, the port's own: `add FILE.cat`,
    `verify FILE`, `list`) adds a catalog of the update's files, made by `tools/xpmakecat.pl` with the
    port's key as the card's are (the key stays on the build machine, obj/xp/sign). With pixpusb.cat added,
    usbstor.sys and bcmusb.sys verify ("trusted"), and a stick with a serial number the system had never
    seen was installed by services.exe with no question: setupapi.log has the two installations
    ("finished successfully"), no line about a signature, no newdev.
  - *A card has them anyway*: a file in the component list and layout.inf is in the card's nt5.cat. A device
    whose driver came with the card never asks.
  - *Policy Ignore holds in a non-interactive installation too* (`setupapi\fileutil.c`
    pSetupGetCurrentDriverSigningPolicy, `fileq4.c` _HandleFailedVerification): XP returned "block" there
    whatever was set. The port's policy is Ignore, set by the answer file of every card
    (`DriverSigningPolicy = Ignore`, make-xpsetupcard.sh; HKLM\SOFTWARE\Microsoft\Driver Signing\Policy
    is 0 on the installed system), and with it, and only with it, an unverified file is now installed
    and logged as in an interactive installation. A driver the compatibility database blocks stays
    blocked. This is the port's own change to XP's behaviour, asked for by the user ("the port should
    treat its own driver files as trusted", "how can we always bypass this"); a file tested by hand
    (copied over an installed one) needs no catalog with it.
- *Not there*: interrupt transfers (HID: game controllers; hidusb, hidclass, hidparse are not built),
  isochronous transfers (cameras, sound; XP SP1 has no USB video class driver), a device behind the
  transaction translator of a high speed hub (a full or low speed device on a Pi 3's ports: the host has no
  bulk pipes there),
  composite devices (usbccgp.sys not built), cancelling a request, power management, the reset of the port
  (answered with success, nothing done).
- **Writing (emulator)**: an 8.7 MB file copied to the stick (how long it took was not measured: both
  time stamps of the test were taken when the line was read), `fc /b` finds no difference, a text file written; after
  the shutdown the image of the stick has both, the big one with the checksum of its source.
- *Interrupt endpoints read* (2026-12-02, built, **run nowhere**): a read of an interrupt IN endpoint waits in
  a list of the child, whose thread reads the endpoints that have one every 8 ms with the host's own
  interrupt transfer (the one the keyboards use, split transactions included), cancellable, ended by
  ABORT_PIPE. XP's hidparse.sys, hidclass.sys and hidusb.sys build unchanged and are in the component list;
  the emulator has no game controller to try them with.
- **Unplugged and plugged in again while the system ran (emulator)**: D: listed; after the removal D: and the
  icon of the tray gone, no fault; after the stick came back (same serial number) D: again and its file
  read, with no wizard.
- *Not tried*: removal through the tray icon, two devices at once, a real board.
- (A first try reported a bus device of its own with IoReportDetectedDevice: Windows asked for a driver for
  it, never started it without one, and the driver reported another at each start.)
- **The xHCI of the Pi 4 (2026-12-02, built, run nowhere: the emulator has no such controller)**: xhci.c
  configures a bulk endpoint in the slot of its device with a ring (`XhciConfigureBulk`), starts a transfer as
  one normal TRB and is asked after it (`XhciBulkStart`, `XhciBulkResult`; given up after 20 s: the endpoint
  stopped, its ring set past the transfer); usbbus.c uses these where the host is an xHCI, through a part of
  the child's buffer that lies within one 64 KB block. An interrupt endpoint of a child joins the slot at its
  first read. The children are enumerated on a Pi 4 now. Reads of interrupt endpoints give 64 bytes at most
  there (the ring's own buffer).
- *The Game Controllers control panel* (2026-12-02): joy.cpl (`multimedia\directx\gamectrl\client\daytona`,
  with MFC) and gcdef.dll (`...\default\daytona`) build whole and are in the component list. They wanted
  DirectInputCreateW of dinput.lib, which the build made of the identifiers alone: make-xplib.sh now puts
  the library HEADEROBJNAME names (the import library of dinput.dll) at the head of it, as XP's build does.
  Not run. (shell\osshell\control\joy is the control panel of Windows 95, not XP's.)

## The two errors every installation logs (looked at 2026-12-02)

- *VSS 8193, "CoCreateInstance", 0x80040154* (a burst of a dozen within three seconds of GUI setup, and once
  or twice later): the shadow copy components register a COM+ application and their event classes through
  the COM+ catalog (`volsnap\vss\server\modules\comadmin`: COMAdminCatalog), and comadmin.dll, clbcatq.dll and
  the event system are the COM+ pieces no tree has source for (above, "COM+, no source in any tree"; the
  reconstruction is under way in `ported/com/complus`). So this is that gap showing, not a fault of its own.
- *MsiInstaller 11711, "Product: WebFldrs XP -- Error 1711", then 11708 "Installation operation failed"*
  (once, in GUI setup): the Windows Installer could not write the installation information of Web Folders.
  Not looked into further: the next step is the same installation by hand with a verbose log
  (`msiexec /i webfldrs.msi /l*v`).
- **card83 (2026-12-02, built, through no installation)**: card82 with the USB work: bcmusb.sys with the
  children, usbd.sys, usbstor.sys, hidparse.sys, hidclass.sys, hidusb.sys, joy.cpl, gcdef.dll. The bcmusb.sys
  on it passed the emulator once more (the stick listed, the 8.7 MB file compared, the network up). Delta:
  pixp-build/delta/card76-to-card83.zst (2.1 MB). For an installation that is there: pi4-test/pi-usb-test1.zip
  (install-usb.cmd keeps the old bcmusb.sys; restore-usb.cmd puts it back over Remote Desktop).
- **card84 (2026-12-02, built, through no installation)**: card83 with setupapi.dll taking the policy Ignore
  in a non-interactive installation and pixpcat.exe. Delta: pixp-build/delta/card76-to-card84.zst (2.1 MB).
  For an installation that is there: pi4-test/pi-usb-test2.zip, which is pi-usb-test1.zip with pixpusb.cat
  and pixpcat.exe (install-usb.cmd adds the catalog and writes what three of the drivers verify as).
  In the emulator, on the installation of card81 with the files of the zip: a stick with a new serial
  number installed by services.exe with no wizard, once with the catalog and the old setupapi.dll, once
  with the new setupapi.dll and the catalog taken away ("will be installed (Policy=Ignore)"), D: listed
  both times.
- **Direct3D 8 on OpenGL: pixpd3d8.dll (2026-12-02, emulator; the user chose option A of
  D3D-GPU-OPTIONS.md, where it is written up).** A device DLL of the port's own that d3d8.dll gives to a
  program asking for the HAL device; `ddtest d3d8hal` finds every pixel it looks for and Irrlicht's
  Direct3D 8 driver draws its scene, both on softpipe. *Not yet on a board* (pi4-test/pi4-d3d-test1.zip).
  *Not there*: pixel shaders, cube and volume textures, DXT formats, bump mapping, point sprites;
  Direct3D 7 and earlier still draw in software.
- **card85 (2026-12-02, built, through no installation)**: card84 with pixpd3d8.dll and the d3d8.dll that
  gives it to who asks for the HAL. Delta: pixp-build/delta/card76-to-card85.zst (2.2 MB).
- **Direct3D 7, 6 and before on the same device (2026-12-02, emulator)**: d3dim700.dll and d3dim.dll give
  pixpd3d8.dll for the HAL device (D3D-GPU-OPTIONS.md, the last section); `ddtest d3dhal` and
  `ddtest d3d3hal` find their pixels. *Not there*: colour keyed and palettized textures; surfaces asked
  of DirectDraw in video memory (it has no driver). On the 3D core of a Pi 4 (the user, the same day) all three find their pixels; Direct3D 7 at 67 frames a second with a blit each.
- **card86 (2026-12-02, built, through no installation)**: card85 with the device for all of Direct3D
  (DXT and cube textures; d3dim700.dll and d3dim.dll giving it for the HAL device). Delta:
  pixp-build/delta/card76-to-card86.zst.
- **Colour keyed textures, and surfaces asked of DirectDraw in video memory (2026-12-02, emulator)**: both
  there now (D3D-GPU-OPTIONS.md); pi4-test/pi4-d3d-test4.zip brings ddraw.dll with the rest. Not on a card yet.
- **Frames shown without reading them back, and pixel shaders 1.0 to 1.3 (2026-12-02, emulator;
  D3D-GPU-OPTIONS.md, the last section)**: pixpd3d8.dll shows a frame in the window itself by OpenGL where
  OpenGL has a 3D core (d3d8.dll and ddraw.dll ask it and tell it: `ddgdi32.c`, `ddsacc.c` DDPixpRegister,
  `ddsblt.c`, `ddsurf.c`, `alphablt.c`), and translates pixel shaders to GLSL (`pshader.cpp`).
  `ddtest` reads the window after the presentation and draws with two shaders: right in the emulator,
  where the path by OpenGL is switched on by PIXPD3D_PRESENT=1 (softpipe keeps the old one: it is ten
  times slower there). **Not on a Pi 4 yet** (pi4-test/pi4-d3d-test5.zip, which runs both ways and
  compares). *Not there*: the shader assembler of D3DX 8; pixel shaders 1.4 (six textures; the device has
  four stages); a part of a window, or a flip in the exclusive mode, by OpenGL; volume textures, bump
  mapping in the fixed stages, point sprites, palettized textures.
- **DirectDraw showed nothing once OpenGL was loaded (found and corrected 2026-12-02)**: opengl32.dll makes a
  second primary surface in the process, `ddcsurf.c` then gives the shared surface the pitch of the mode
  (1024 for 1024 pixels of 32 bits), and `ddhel` refuses to show a primary with a pitch that is not a
  DIB's. Every window of Direct3D 7 and before stayed grey since pixpd3d8.dll serves them (the checks read
  the target's memory, not the window; the user's test3 and test4 on the Pi 4 will have shown grey windows).
  `ddhel.c` keeps the pitch of a DIB now. `ddtest` reads the window in all three Direct3D tests.
  *Open*: `vmiData.lDisplayPitch` of the emulated driver object is the width in pixels (ddfake.c, GetCurrentMode),
  wrong for anything else that reads it.
- **card87 (2026-12-02, built, through no installation)**: card86 with the colour keys, the ddraw.dll of this
  day (video memory requests, the device told of locks and blits, the pitch of the primary), frames shown by
  OpenGL, pixel shaders, and the pixpgl.dll with window buffers in raster order. Delta:
  pixp-build/delta/card76-to-card87.zst (2.4 MB).

## exFAT (2026-12-02; the user: "start exfat first")

`ported\base\fs\exfat` is **exfat.sys, the port's own driver** (XP SP1 has none, no tree has Microsoft's): some
5,100 lines written from the specification Microsoft published in 2019, in the manner of fastfat and cdfs for
what is not the format (cache manager, byte range locks, change notification, the volume parameter block), not
a fork of fastfat as first planned: sizes of 64 bits and the other directory entries reach into nearly every
file of it. `ported\base\fsrec\exfat_rec.c` and three edit scripts add exFAT to XP's recognizer (fs_rec.sys),
which loads the driver when a volume has the boot sector; layout.inf and the system hive name it; in the
component list.

- *What it does*: mount (boot sector, FAT, allocation bitmap, up-case table, label), files of any size with
  their valid data length kept on the disk, files in one piece without a chain (NoFatChain) and the chain
  written when one stops being so, directories (entry sets with checksum and name hash, grown by a cluster
  when full), create, overwrite, delete, rename and move (over an existing file too), attributes and times
  (local time with the offset, as Windows writes them), the label, directory change notification, locking
  and dismounting a volume, the device removed while mounted, write protection, the VolumeDirty flag set at
  the first change and cleared when nothing is open.
- **Seen in the emulator** (a 256 MB stick made by Linux's mkfs.exfat and filled there: a file of 20 MB, 600
  files with long names, names with accents): everything read back identical; then written by XP: files
  copied and compared, directories made, a file renamed, moved, deleted, appended to, a tree of 529 files
  removed, a file moved over another, the label set. Linux reads all of it with the right checksums and
  `fsck.exfat` calls the volume clean after each of three runs. The stick taken away while mounted
  (QEMU's device_del): "the path was not found", the system runs on and shuts down.
- *Not there*: **format and chkdsk** (uexfat.dll, the library `format` and `chkdsk` load: "CHKDSK is not
  available for RAW drives" is what chkdsk says of such a volume now; it asks for the name of the file
  system by reading the boot sector itself: ifsutil now knows the name and chkdsk and format say "use another
  computer"); oplocks (refused, which the server and Explorer take); writing to a TexFAT volume (two FATs, of
  Windows CE: mounted read-only by its active FAT, never tried for want of one); the allocation and move
  requests of a defragmenter; file IDs. (Sectors above 4 KB are not a gap: the format has none.)
  A volume that was dirty when mounted stays marked dirty (nothing here repairs it).
- *Not tried*: a file above 4 GB, a volume above 32 GB, clusters above 32 KB, a full disk, a card reader
  whose medium is changed (the verify path), removal through the tray icon, a board, an installation from a
  card that has it (card88).

## Windows Installer and Web Folders on ARM (2026-12-02; the error every installation logged)

*MsiInstaller 11711, "WebFldrs XP -- Error 1711"*: the script writer of the installer
(`admin\darwin\src\engine\script.cpp`, InitializeScript) knows Alpha, x86 and IA64 as the processor of a
script and fails for any other, which the installer words as "error writing installation information to
disk". No package could be installed at all. It takes ARM now (script.cpp, inc\script.h; ARCH-CASES.md);
seen in the emulator: webfldrs.msi installs and is removed again, both ending with 0.
*And the package itself is not for this machine*: webfldrs.msi is the Web Folders of Office, x86 code, no
source in any tree. shell32 (dll.cpp, INSTALL_MSI) no longer installs it on ARM: no Web Folders in My
Network Places until the system runs x86 code (arm!32). The installer still takes a package for x86 on ARM
(the rule of Alpha, which had FX!32): until then such a package installs files that cannot run.
*VSS 8193* is as it was: the COM+ catalog.

*DirectDraw's display pitch* (the open point of the entry on the grey windows above): not a fault of the
port. `ddfake.c` of XP gives the emulated driver's mode the width in pixels as its pitch on x86 too; the
HEL has to keep its own, which the port's now does. Closed.

## The OpenGL screen savers ran on the generic renderer; 3D Pipes black (found 2026-12-02)

The user: 3D Pipes still shows nothing on a Pi 4. `glinfo pipes` (a window opened as the savers' library opens
one, SSU_ChoosePixelFormat: the colour bits of the screen, no alpha) showed why: pixpgl.dll described its
formats without alpha as 24 colour bits (Mesa adds up red, green and blue), so on a 32 bit screen none of
them matched and every saver of `multimedia\opengl\scrsave` got a format of XP's generic software renderer,
never the 3D core. 3D Pipes, the one that draws without a back buffer, stayed black on it (why the generic
renderer shows nothing there was not looked into). `stw_pixelformat.c` of the overlay gives such a format
the bits of its pixel (32 for B8G8R8X8), as display drivers of Windows do. In the emulator, on softpipe:
`glinfo pipes` gets format 1 of the driver and every piece is in the window; 3D Pipes draws its pipes.
*Not seen*: on a Pi 4 (card88); the other savers on the new format; the Settings button of Display
Properties for 3D Pipes, which the user found dead (`sspipes.scr /c` typed by hand opens the dialog).
*The ports' Start menu entries* are in groups of their own now, "PiXP Games" and "PiXP Apps"
(tools/xpstartmenu.pl): they were in "PiNT Games", where the user did not find them.
- **card88 (2026-12-02, built, through no installation)**: card87 with exfat.sys and the recognizer that
  loads it, the installer that writes a script on ARM, shell32 without the Web Folders package, pixpgl.dll
  with 32 colour bits for its formats without alpha, and the ports in "PiXP Games". Delta:
  pixp-build/delta/card76-to-card88.zst (2.6 MB). card87 itself went through a whole installation on the
  user's Pi 4 that day ("working well").
- *Reported from that installation, open*: after a Remote Desktop session at another size the console came
  back at the size of the remote session, stretched to the monitor (Display Properties listed the modes and
  set the old one again). XP's xxxRemoteReconnect asks for the mode of the registry there; what the
  registry holds at that moment is to be read in the emulator with the RDP rig.
- *The console's size after Remote Desktop, in the emulator (2026-12-02, night)*: **not reproduced.** A
  session begun at the console and taken over by rdesktop at 800 by 600, and a session begun by rdesktop
  and taken over at the console: both come back at the console in 1024 by 768, the size of the registry
  (the hardware profile's key holds it whole before and after). So it needs the board: the monitor's own
  mode there is mode 0 of bcmvideo, which is not set through the VideoCore, and the same size is in the
  list a second time as a mode that is; which of the two the window manager asks for on the way back, and
  what the VideoCore answers then, the emulator does not tell. `pi4-test\rdp-mode\collect.cmd` writes down
  what the registry holds at the three moments, for the user to run.

## ARM64: what the loader leaves out (2026-12-04)

Branch `arm64`; `ARM64.md` has the design. Skipped in the ARM64 loader, each on purpose and each to be done:

- **Firmware at exception level 2: done, not tried on a board.** The loader takes itself and the firmware
  to level 1 at its entry (`ARM64.md`, "Firmware that runs at exception level 2"). It passes in QEMU with
  EDK2 at level 2; a Raspberry Pi's firmware has not run it. What may differ there: the firmware's page
  tables (the loader clears the user bit in them, which QEMU's firmware does not set), its timer and its
  interrupt controller as seen from level 1, and whatever the firmware's run-time services do at level 1
  after the kernel has started.
- **The loader's disks: what was not tried.** A GUID partition table, NTFS, USB, NVMe and SCSI disks and a
  firmware boot entry pass in QEMU. An SD card's controller could not be tried there (QEMU's EDK2 has no
  driver for it); the Pi's firmware has its own. Compressed and sparse files on NTFS were not tried. The
  test's hive is the one of setup, so of the file system drivers only the boot volume's is loaded.
- **The boot debugger** (`base\boot\bd`): not ported; `BdDebuggerEnabled` is FALSE in
  `boot\efi\arm64\stubs.c`.
- **Resume from hibernation** (`bldr\hiber.c` is built, `BlHiberRestore` is not called; the machine part,
  IA64's `wake.c`, has no ARM64 counterpart).
- **Advanced boot after a failed start** (the automatic menu the PC's BlStartup shows when the last boot
  did not finish): IA64's BlStartup does not have it either. F8 in the BOOT.INI menu is parsboot.c's own code and
  has not been tried.
- **The floating point part of the kernel's C run-time** (`base\crts\fpw32\tran\nt`: the control word
  definitions in trans.h have no ARM64 case). libcntpr.lib for ARM64 is therefore not made;
  `build/make-xposloader.sh` links the libraries it is made of without that one.
- **SETUPLDR** (`base\boot\setup`) for ARM64: not started; `build/make-xpsetupldr.sh` still writes `arm`.
- **A CD as the boot device**: `efi\entry.c` names it by the ATAPI or SCSI address of IA64's device paths.
- **`varargs.h`** (the old style of variable arguments): no ARM64 case; stdarg.h has one.

## ARM64: the kernel, what is left out or not done (2026-12-04)

`ARM64.md`, stage 3, has what exists. Not done, each to be done:

- **It runs to the start of csrss.exe and no further** (`tools/a64krn/run.sh`): smss.exe runs in user
  mode and loads win32k.sys (built 2026-12-06, with watchdog.sys, dxapi.sys and videoprt.sys), whose
  initialization returns; csrss.exe and what it loads (winsrv and the Win32 DLLs under it) are not
  on the test disk. Nothing of win32k has been called from user mode, and it has no display driver.
- **kdcom has not talked to a debugger.** The real kdcom is built (2026-12-06) and with `/DEBUG` its
  packets are on the serial port (the load-symbols state changes of the boot); nothing has answered
  them: there is no host debugger here, so the receive side, break-in and the protocol as a whole are
  not tried. The 32-bit port's kdcom has the same PL011 package and was not tried either; a fault of
  it found now (it sent nothing while the debugger had the port, `PORT_SAVED` read backwards) is
  corrected for both. The rate of the line is the firmware's (`/BAUDRATE` does nothing on ARM64).
  The stand-ins (`tools/a64krn/stand.c`) stay for a trace on the serial port: `A64KRN_STANDIN_KD`,
  `A64KRN_STANDIN_VID`, `A64KRN_STANDIN_HAL`.
- **The display is the firmware's frame buffer as the firmware left it** (2026-12-06): the HAL's text
  and bootvid draw on it; a machine whose firmware gives no frame buffer (QEMU's virtio-gpu: its
  graphics output protocol only copies) has the serial port alone. Frame buffers above 60 MB are not
  mapped. There is no display driver for win32k yet (stage 4). With the real bootvid nothing of the
  boot screen or of a bug check is on the serial port (the headless terminal is not ported, below).
- **The HAL (`hals\halarm64`)**: it has the interrupt controller (GIC version 2), the clock, the stall,
  the performance counter, the caches, idle, power off and reset through PSCI, the display, the other
  processors, and the real time clock. Missing, each returning "nothing" until written: the firmware's
  environment variables, the flush of I/O buffers for a device that does not see the processor's
  cache, the report of the HAL's resources, the profile interrupt, a GIC of version 3 (QEMU's virt
  machine with `gic-version=3`, VMware Fusion, the Qualcomm machines: the Pi 4 and 5 have version 2),
  and everything the 32-bit HAL has for the Pi's own devices. Tried in QEMU's virt machine only.
- **The real time clock is the firmware's GetTime and SetTime** (2026-12-06), called at the firmware's
  physical addresses on a table of the HAL's own, with interrupts disabled for the time of the call.
  It reads right in QEMU (the boot time of the kernel was the time of day). Not tried: SetTime; a
  firmware that was left at exception level 2 (the loader goes to level 1; EDK2's services ran so);
  a firmware whose services need the virtual address map set. The time the firmware tells is taken
  as the registry says (`RealTimeIsUniversal`): QEMU's and a Pi's clock are universal time, and the
  hive does not say so yet.
- **Multiprocessor** (2026-12-06): ntkrnlmp.exe starts the four processors of QEMU's virt machine and
  reaches the same stop as the uniprocessor kernel, with the firmware at exception level 1 and at
  level 2 (`A64KRN_MP=4`, `A64KRN_MACHINE=,virtualization=on`). Not done or not tried: every device
  interrupt goes to the first processor; the processors are started by PSCI only (no parking
  protocol); **nothing has run on a board**, and QEMU does not model the caches or the memory
  ordering of real processors, where the 32-bit port's multiprocessor faults all were; it has run
  as far as the session manager only, so with little load; the test's registry gives it the
  processor counts GUI setup writes (`RegisteredProcessors`, `LicensedProcessors`).
- **RPC on ARM64 is written and not run** (2026-12-06, `com\rpc\ndr20\arm64`): no interface has been
  called through it. Not done in it: a structure of more than sixteen bytes passed by value (ARM64
  passes a pointer, the stub format has the structure in place: `VARIANT` by value is one), a
  structure of floats by value, a float or double after the eighth argument, a float or double as
  the return value of a server routine.
- **No display driver has run on ARM64**: the miniport of the firmware's frame buffer (`drivers/efifb`,
  one mode, for XP's framebuf) and the kernel's description of the frame buffer in the hardware
  registry are written; the test's registry does not install them yet.
- **The version stamp of an ARM64 image**: the tool that sets it (pe2img) does not know the 64-bit image
  format; images are linked without the stamp.
- **Kernel stack overflow**: no check at a trap and no switch to the panic stack; an exception on a bad
  kernel stack pointer faults without end.
- **PCI in the ARM64 HAL knows one machine.** The windows of the root bus and the interrupt of each
  slot come from a table keyed by the ACPI OEM identifier, with QEMU's virt machine its only entry: the
  truth is in the firmware's AML (`_CRS`, `_PRT`), and there is no interpreter for it (acpi.sys is not
  built for ARM64). Another machine has no PCI until it has an entry. Only the first sixteen buses of
  the configuration window are mapped, there is no memory window above 4 GB, no MSI, and interrupt
  lines are fixed (the arbiter cannot move a device).
- **DMA in the ARM64 HAL has no map registers**: the bus address is the physical address. A device
  that addresses 32 bits (the 53C810) is right only while memory ends below 4 GB (QEMU's virt machine
  up to 3 GB of RAM); beyond that it needs bounce buffers, which are not written. Common buffers are
  cached memory below 4 GB, right for a device that sees the processor's caches only.
- **The SCSI miniport of the kernel test is NT 4.0's `symc810`** (drivers/symc810), for QEMU's
  `lsi53c810`: XP's tree has no source for its Symbios miniports. Not an inbox driver of the port yet
  (no INF, not on the card); tried with one disk, reads at boot only.
- **The hive of the ARM64 system** is the 32-bit one so far: what hivesys.inf has for a 64-bit system
  only (the 32-bit known DLL directory `DllDirectory32`, which a 64-bit session manager requires) is
  added by the kernel test's registry file, not by the hive's build.
- **The kernel test's registry** (tools/a64krn/disk.reg) makes pci and symc810 boot drivers and binds
  them in the critical device database, as text setup would; KSecDD, Mup, Ndis and VolSnap are turned
  off there because they are not built for ARM64 yet.
- **A bug check before the boot video driver is up** is written by the HAL (its own text on the frame
  buffer, and the serial port) from the HAL's phase 0 on; before that there is nowhere to show it.
  With no debugger its break instruction used to be taken as an unhandled exception again and again
  in phase 0; not seen again since, not looked into either.
- **System errors (SError) stay masked**, fast interrupts are not used, exceptions from a 32-bit state
  stop the system (WOW64 is stage 5).
- **Address space identifiers**: none; every change of address space flushes the translation buffer.
- **Large pages**: none, in the loader or the kernel.
- **Alignment**: unaligned data is read and written by the processor; nothing is emulated or counted.
- **The serial port of the headless terminal** (`init\port.c` has the 32-bit port's PL011 under `_ARM_`).
- **A user-mode write to a page of its own that is executable in the kernel**: user pages are never
  executable by the kernel (PXN), kernel pages never by user mode (UXN); nothing else of execute
  protection is enforced.
- **The interlocked functions for images other than the kernel**: drivers get them from the kernel's
  exports; user-mode images need a library of them.
- **`arm64.h` still declares a working set index in `HARDWARE_PTE`** (bits 59 to 62, which a table
  descriptor gives the processor): nothing sets it, since memory management uses its own entry type.

## ARM64: the COM interceptors and floating point arguments (2026-12-06)

`com\ole32\com\txf\callframe` on ARM64 carries the general registers and the stack of a call, as the
32-bit port and AMD64 do. An interface method that takes a `float` or `double` argument (in d0 - d7)
or returns one is not intercepted or invoked right: the frame is laid out by MIDL's stack offsets,
one quadword for each argument, and nothing here moves a value between that layout and the floating
point registers (the NDR engine does, with the float mask of the procedure: `ndr20\arm64\arm64args.cxx`;
the same mask is in the interceptor's method data and IA64's code uses it). Not run at all yet.

## ARM64: selective suspend of USB HID devices stops the system (2026-12-09)

With XP's own USB stack on ARM64 (usbport, usbohci, usbhub, hidusb, hidclass) a HID device whose device key
has `SelectiveSuspendEnabled` = 1 brings the system down within minutes: stop 0xA in KeInsertQueueApc, from
`USBH_HubCompletePortIdleIrps` (usbhub) completing an idle notification request a second time. QEMU's
`usb-kbd` and `usb-tablet` ask for it themselves (a Microsoft OS descriptor, which usbhub writes to the device
key). What was traced: hidclass cancels its idle request (`HidpIdleNotificationCallback`, cancelling), the
hub's cancel routine does not complete it at once because the hub is not in D0 (it queues
`USBH_IdleCancelPowerHubWorker`), and hidclass, which went back to `IdleWaiting` when it called IoCancelIrp,
initializes and sends the same IRP again before that completion arrives. On x86 the same code runs; whether
the order differs there because the hub comes back to D0 at once (and here something only ends on a
timeout: a root hub resume, a power IRP) is not known. Not fixed. The kernel test's devices have
`msos-desc=off` (`tools/a64krn/run.sh`), as most real HID devices have no such value; a real machine with a
device whose INF sets it would stop the same way.

Looked for again on 2026-12-09, late, on the disk real setup installs (devices installed by their INFs, the
kernel and the USB drivers built again in the sweep of that day): not reproduced. Setup run with QEMU's
descriptor left on (`A64KRN_MSOS=1 tools/a64krn/run.sh`) did not write `SelectiveSuspendEnabled` this time
(only `ExtPropDescSemaphore`); with the value set by hand (a DWORD 1 in both device keys) the system ran 20
minutes idle and 4 minutes with a key every 12 seconds, a debugger on KeBugCheck2, and did not stop. Whether
the idle request was sent at all in those runs was not checked (the value may have to be the REG_BINARY an
INF writes), so this is not a fix and the fault above stands as described; the rig's devices keep
`msos-desc=off` unless A64KRN_MSOS is set.

## ARM64: MFC 4.2 (2026-12-10)

mfc42.dll and mfc42u.dll are built for ARM64 from the same Visual C++ 6.0 sources as on the 32-bit port,
brought to the 64-bit declarations of the tree's headers. What that leaves:

- **The ODBC classes** (`CDatabase`, `CRecordset`, the RFX functions) keep their lengths in `LONG`, as the
  tree's `afxdb.h` declares them for every machine, and hand them to ODBC as `SQLLEN *`. With a real ODBC
  driver a length written there would be eight bytes into four. The port has only the stub odbc32.dll of
  the tree (MDAC is deferred), so nothing writes them; when MDAC comes the header and the classes need the
  64-bit lengths.
- **The DAO classes** compile and cannot work, as on the 32-bit port (no Jet engine); their callbacks carry
  a pointer in a `DWORD` of DAO's own interface.
- **Automation calls** (`_AfxDispatchCall`, `PushStackArgs` for ARM64: `arm64\olecall_.asm`, `oledisp1.cpp`)
  are written to the ARM64 calling convention (x0-x7, d0-d7 counted separately, a returned `CY` by x1, a
  returned `VARIANT` by x8) and are compiled, not exercised: nothing has called an MFC automation object.
- **The OLE dialogs** name an item by a number on a 64-bit machine (`_AfxOleItemToCookie`); the table of
  numbers only grows.
- **The export list** is the ARM list with the names the ARM64 compiler gives (`tools/mfcdef64.pl`); 39 of
  7,716 entries have no counterpart: the CTL3D support and `GetLength64`, which the headers omit on a
  64-bit machine, and the aliases kept for binaries of older x86 releases. Members the headers declare for
  64-bit only (`CFileFind::GetLength` as a 64-bit value) are not exported until a program needs them.

## ARM64: four images of the 32-bit list that are not ported (2026-12-10)

- **dx7vb.dll** (DirectX 7 for Visual Basic): its interfaces hand window handles, device contexts and
  interface pointers to Visual Basic 6 as `long`, which is the definition of the type library, not a
  slip of the source: 60 pointer casts fail on ARM64. There is no 64-bit Visual Basic 6 run-time (the
  port reimplements none), so nothing on ARM64 could call it; it is left out there. An x86 program under
  emulation would use the x86 DLL.
- **tsbvcap.sys** (the capture driver of the Toshiba Tecra 750's video chip): register addresses kept in
  `ULONG` throughout; hardware no ARM64 machine has. Left out.
- **msxml.dll** (2026-12-10; the first XML parser, built from the Windows 2000 tree): XP marks it for its
  32-bit platforms only (`@@:@3:` in layout.inx), and its own 64-bit editions do without it. The source
  shows why: its own small block heap keeps page addresses in 32-bit numbers (core\crt\sbheap.cxx), the
  script site and script engine classes lack the 64-bit methods of activscp.h, and more of the kind. On
  ARM64 it is not built into the system; `msxml3.dll` (Wine) has the classes (DOMDocument, XMLDocument).
  **Not verified yet**: that MMC opens its console files through msxml3 on ARM64; on the 32-bit port MMC
  reads them with this msxml.dll.
- **iasrecst.dll** (2026-12-10; the record set of IAS over Jet): "32 bits only" in layout.inx. The ARM64
  build of it throws a C++ exception in DllRegisterServer; not looked into, left out as XP's 64-bit
  editions leave it out.

All four are taken out of layout.inf, txtsetup.sif and the registrations of syssetup.inf for ARM64
(build/make-xptxtsetup.sh), so setup neither asks for them nor logs them.

## ARM64: a stop in the cache manager under the registry (2026-12-10; the cause found and removed the same day)

During "Installing Devices" of XP's GUI setup, on the first run whose setup source had every driver of the
build (108): STOP 0xA (0x24, 2, 0, ntoskrnl!MmMapViewInSystemCache+0x130), a read at 0x24 of a null pointer
at DISPATCH_LEVEL. The stack below it is the registry writing a key (CmpAddToLeaf, HvpFindFreeCellInThisViewWindow,
CmpMapCmView, CcMapData, CcGetVirtualAddress, CcGetVacbMiss), so the view asked for is of a hive file; the
likely reading, not checked against the source yet, is a view past the last subsection of the hive's
section after the file grew. Seen once; four earlier runs of the same stage with fewer drivers did not
stop. The named stack is in `scratch/a64/out/stop-cm-2026-12-10.txt` (build machine). A second stop follows
inside the first: 0xBE, the crash dump copy of the SCSI miniport (dump_symc810.sys) writing to memory
mapped read only, while `IoWriteCrashDump` runs; so no dump is written either. Neither is fixed.

The run after it stopped the same way at another minute (28 instead of 11): STOP 0xA (8, 2, 1,
ntoskrnl!CcGetVirtualAddress+0x124), a write at 8 of a null pointer, again under CmpMapCmView and
CcMapData while the registry looks for a free cell (`scratch/a64/out/stop-b-2026-12-10.txt`). So it
repeats, in two forms that both look like a view of a hive at an offset the cache map of the file has no
entry for (a null VACB, a null subsection). Where to look first: what the registry does when a mapped hive
file grows (CmpFileSetSize, CcSetFileSizes) and the extension of the VACB array (cache\vacbsup.c), on the
FAT volume the test disk has. Setup cannot be run to its end on ARM64 until this is found; it did not
show while the setup source lacked most drivers, which kept the hives smaller.

**The cause (2026-12-10), not in the kernel**: the hives of the test rig were version 1.3 hives (REGINI makes
them so) edited by hivexregedit, which writes every subkey list as an "lh" leaf (cell and name hash), the form
of version 1.5. The kernel goes by the version of the hive (`UseHashIndex`): when such a leaf filled up,
CmpSplitLeaf split it as an "lf" leaf, by the four characters of the name each entry would hold, read hashes
as names, and left an index whose count did not match its cells; the next walk took a cell number out of it
that lay far past the end of the hive (a view at 0x91e00000 of a 4 MB SOFTWARE hive), and the cache manager
stopped on the missing VACB or subsection. Found with two temporary checks in the registry (removed again).
`tools/hivelf.pl` rewrites the "lh" leaves of a version 1.3 hive as "lf" in place, sorted as the kernel sorts
them; the rig runs it over its hives, and build/make-xphive.sh and build/make-xpcard.sh over those of a card,
which were edited the same way (not run on the 32-bit build yet: its hives never grew a leaf that far, or
it would have shown). With that, XP's GUI setup runs to "GUI mode Setup has finished" on ARM64. Still open
of this entry: the crash dump driver's own fault (0xBE in dump_symc810.sys).

## ARM64: no 32-bit layer; the component arm!32 is not offered (2026-12-10)

arm!32 of the 32-bit port runs x86 programs with Box86, which is written for a 32-bit ARM host. The ARM64
port has neither it nor a WOW64 for 32-bit ARM programs: `sysoc.inf` of ARM64 does not name `arm32.inf`
(build/make-xptxtsetup.sh takes the line out; setup logged that it could not open the INF), and GUI setup
starts `SysWOW64\RUNONCE.EXE -r` only where that file exists (base\ntsetup\syssetup\external.c; XP starts
it on every 64-bit system). What it would take: the WOW64 of the tree for a 32-bit ARM guest (wow64.dll,
wow64win.dll and a wow64cpu that switches to AArch32, which the Pi's cores still have at EL0), and then
arm!32 inside that, or Box64 in place of Box86.

## ARM64: the test rig does text setup's work (2026-12-10)

Text-mode setup does not run on ARM64 yet. `tools/a64krn/run.sh` makes the disk, the hives and the answer
file itself and starts GUI setup; since 2026-12-10 it places the files of the source by the lists of
TXTSETUP.SIF as text setup would (`tools/a64krn/txtcopy.pl`: wbem, ime, Help, the INFs of system32).
Of the files TXTSETUP.SIF of ARM64 lists, some 600 are not in the source: about 70 that the 32-bit card
has (the Pi's own drivers and firmware, pixpgl.dll, the images still unresolved) and about 530 that the
32-bit card lacks as well and that its text setup evidently passes over. A strict run (no
SkipMissingFiles) will name each.

**How Wine does it (looked at 2026-12-10, Wine 11.0 in BigDisk src/wine; the user asked).** Wine's "new
WoW64", complete in 11.0, is the shape of Windows' own: the 32-bit program runs with 32-bit PE DLLs and a
32-bit ntdll whose system calls go to a 64-bit `wow64.dll` (converts the arguments and structures,
dlls/wow64, 28 exports) and `wow64win.dll` (the win32k calls), and the processor is a separate DLL behind
a fixed interface, the `BTCpu*` functions (BTCpuProcessInit, BTCpuThreadInit, BTCpuSimulate,
BTCpuGetContext/SetContext, BTCpuGetBopCode, the BTCpuNotify* calls for memory and mapped images). Which
DLL is read from the default value of `HKLM\Software\Microsoft\Wow64\x86` (else `xtajit.dll` on ARM64,
`wow64cpu.dll` on x64) and of `...\Wow64\arm` (else `wowarmhw.dll`) for a 32-bit ARM guest. Wine ships no
x86 processor for ARM64: FEX-Emu builds one as `libwow64fex.dll` and Box64 one as `wowbox64.dll`, both
ARM64 PE DLLs made for exactly this interface (the Hangover project packages them); Wine's own
`xtajit64` is a stub. What that means here: (1) Wine's wow64.dll itself is not usable, it converts Wine's
system call table and reaches Wine's Unix side; XP's tree has its own (base\wow64: wow64, wow64win, the
generated whnt32 thunks, wow64cpu for IA64 and AMD64, with `CpuSimulate` and friends, the same interface
under its older names), which matches XP's system calls. (2) The reusable part is the processor DLL: if
the port's wow64 offers the BTCpu interface and the registry key, Box64's or FEX's DLL could be the x86
processor instead of a port of Box86, and it is maintained by others. Unknown until tried: which ntdll
functions those DLLs import that XP's ntdll lacks. FEX and Box64 are MIT licensed; neither is an approved
source of the port yet. (3) A 32-bit ARM guest (the port's own 32-bit programs, NT 4.0 ARM programs)
wants no translator but a `wowarmhw`-style DLL that enters AArch32 at EL0, and kernel support for it
(trap frames, system calls and exceptions from AArch32); Wine has nothing to take there.

## ARM64: visual styles, and what the first installed system lacks (2026-12-10)

- **Luna.** XP's source leaves visual styles out of every 64-bit build, for IA64 ("they aren't supported on
  ia64 (yet)", themeui\priv.h): shsvcs.dll removes the Themes service when it registers (`#ifdef _WIN64`,
  shell\services\themesrv\themeservice.cpp, which also takes it out of the netsvcs list), and themeui.dll
  sets up no theme (`#ifndef _WIN64`, dllreg.cpp). The three places are now for IA64 alone; with them, on the
  installed disk, the service installs and runs, `regsvr32 /n /i themeui.dll` (what setup runs) names Luna for
  the machine and the per-user step applies it: seen 2026-12-10, wallpaper, task bar and Start panel. Not yet
  seen through a fresh install.
- **Restart** (fixed 2026-12-10). A restart from the desktop never came back. Two things: the rig starts QEMU
  with -no-reboot, so the reset request only paused the machine (the black screen); and without that
  option the system came up to the loader, started the kernel and stopped in phase 0, again and again:
  STOP 0x50 / 0x1E under MiInitMachineDependent. Cause: MxPopulatePageDirectories (kernel\mm\arm64\
  initarm64.c, as the AMD64 original of the tree) does not clear a new page table page, and the code after
  it asks each PTE of such a page whether it is valid before mapping one. Memory is all zero in an emulator
  started cold and is not after a restart, **nor on a board**. Shown by a cold start on memory filled with
  a pattern (`A64KRN_RAMFILL=1` of the rig, new): the same stop; with the page cleared it reaches the
  Welcome screen, and a restart from the Start menu is back there in 57 seconds. The loader and the rest
  of the kernel have not been read for the same assumption; the pattern start is the test for it.
- **WMI** (the cause found 2026-12-10: the test rig, not WMI). The repository was never created and every MOF
  of setup failed with 0x80041006. The rig staged every image flat in system32 and then placed the files of
  wbem a second time by TXTSETUP.SIF; wbemcore.dll imports fastprox.dll by name and got the copy of system32,
  while COM loaded and initialized the registered one of system32\wbem: the first object of the unprepared
  copy read a null pointer (ObjectCreated, g_pLifeControl), and the catch (...) of
  CCoreServices::GetSystemObjects reports any exception as "out of memory". Found with temporary trace lines
  (removed) and the debugger attached from the boot. With the duplicates gone the repository is made (3 MB)
  and rsop.mof compiles; `tools/a64krn/txtcopy.pl` now takes a file it places elsewhere out of system32.
  Not yet seen through a fresh install (the MOFs of setup, userenv.dll).
- **Welcome screen** (seen 2026-12-10): with two more accounts made (`net user`) a cold start shows XP's
  Welcome screen with the three tiles, a logon from it as the limited User reaches the desktop, and the new
  profile gets Luna by itself. With Administrator alone and a blank password XP logs on without showing it,
  as on any XP. **OOBE is not run on either port** (msobmain.cpp is in no tree, see above), so setup leaves
  no account but Administrator; the 32-bit test images got their User by hand as well.
- **Icons of the Start menu** (fixed 2026-12-10). user32 reads icons out of a program file by its headers
  itself and took only an IA64 image for a 64-bit one ("if we have more 64-bit platforms, we need to check
  for their image types here", ntuser\client\extract.c): the resources of every ARM64 image were looked for
  at the 32-bit place, and no icon came out of any program. Now by the magic of the optional header. The
  same test in win32k for keyboard layout DLLs (ntuser\kernel\kbdlyout.c, IA64 and AMD64 only), which is
  probably why setup showed the keyboard as "<unknown>": changed the same way, not verified yet.

## ARM64: the DLLs setup registers that neither port had (2026-12-10)

Of the six the second setup run named as built and not loading: **qasf.dll** links (the DMO wrapper library was
not built); **compatui.dll** links with a static single-thread C++ library made of the sources of msvcp60.dll
(`base\crts\crtw32\stdcpp64\st`, libcp.lib; the newer library of crtw32\stdcpp does not compile with this
compiler). Not to be had from source:
- **dxtrans.dll** (DirectX Transform core): dxtrans.cpp includes TranFact.h of `dxt\core\src`, a directory
  neither XP's nor Server 2003's tree has. **dxtmsft.dll**, the transforms themselves, is of no use without it.
- **dsdmo.dll**: links eaxreverb.lib of Creative (`multimedia\oem\binary_release`), a binary for x86 only.
- **diactfrm.dll** (DirectInput's mapper dialog): links D3DX, of which the tree has only x86 libraries.
- **dpvacm.dll** (DirectPlay Voice over ACM): its identifiers come from a library that includes the header
  of the Voxware codec, which is not in the tree.

## ARM64: the first network adapter, and what it found (2026-12-10/11)

**e100bex.sys**, Microsoft's sample miniport for the Intel 8255x (drivers\net\ms\e100bex), is the adapter of the
emulator: QEMU has the chip (`-device i82559c`), and the tree has no other adapter with source that QEMU has.
With it the installed ARM64 system takes its address by DHCP and answers a ping (seen 2026-12-11, QEMU with
slirp). rndismp.sys and usb8023.sys (network over USB) build as well and are untried. What stood in the way,
each a fault of its own:
- **The build**: the drivers make a header of their WMI data with `wmimofck`, which the port never had:
  base\wmi\mofcheck, a host tool like mofcomp (built in the 32-bit mirror, obj/host/WMIMOFCK.EXE), and the
  three steps of makefile.def for a driver's .mof (build/make-xplib.sh, build/nmk.awk).
- **The HAL, I/O ports**: a PCI device's ports are memory on this machine, and Plug and Play was told so by no
  one: NDIS took the port number for an address. halpnp.c now gives the PCI bus a translator for ports.
- **The HAL, scatter/gather**: HalpBuildScatterGatherList mapped the whole length of a transfer from the first
  MDL of a chain; a packet of several buffers went out as its first 14 bytes and whatever lay behind them.
  **hal\halarm\armdma.c of the 32-bit port has the same lines** (not changed on this branch; no driver of
  the 32-bit card uses scatter/gather DMA with chained buffers, as far as is known).
- **The compiler**: the driver acknowledges interrupts with "Status = Csr->ScbStatus & mask; Csr->ScbStatus =
  Status" through a pointer that is not volatile, which the ARM64 compiler turned into a store of zero to
  the low byte: nothing was acknowledged and the interrupt never ended. The registers are volatile now
  (mp_def.h). **Any driver of the tree that reaches device registers through a plain structure pointer can be
  miscompiled the same way**; those that use READ_REGISTER_x and WRITE_REGISTER_x are not affected. Not swept.
- **The emulator, twice**: its model sets the MDI bit of the status after every PHY access, which the driver
  never acknowledged (the mask now covers every cause, e100_557.h), and it wrote a received frame's count
  without the EOF and F bits the chip sets and the driver insists on: `build/qemu/eepro100-rfd-eof.patch`,
  applied to the private QEMU (pixp-build/qemu-slirp); the system QEMU is unpatched.
- Not done: the driver and its INF are on the test disk by hand (net557ex.inf names no source disk, so the
  first install asks for one and a cancelled install takes the file away again): a port INF with the
  layout, and the catalog, are still to do. `netsh.exe` is not built on either port.

Found on the way, and fixed: **dynamic_cast** (the run-time read the RTTI records as IA64 does only on IA64;
every ARM64 program that used it faulted), **MFC** (the vtable placeholders and other pointers through DWORD),
**msxml.dll** on ARM64 is Wine's dlls/msxml (it registers the classes MMC asks for and hands them to msxml3;
the Windows 2000 parser of the 32-bit port does not compile for 64 bits), and the GUID libraries
(oledb.lib had been overwritten by the import library of a DLL of the same name). With these, Device
Manager opens. It shows without a driver: the virtio disk controller of the rig (none exists), the floppy
controller (code 10), `ROOT\SYSTEM\0001` and `ROOT\LEGACY_SERIAL` (not looked into). Window titles are not
drawn under Luna in the windows seen (Explorer, Device Manager): not looked into.

## ARM64: the drivers of the Pi build; what a board still needs (2026-12-11)

bcmemmc, bcmeth, bcmusb, bcmvideo, bcmv3d, bcmwlan and bcmsound (with bcmsnd32.dll and soundlib) compile and link
for ARM64 with nothing unresolved: a handful of pointer casts, `drivers\bcmsound\piarm64.h` for what the 64-bit
headers leave out (the legacy routines of the HAL, which the HAL of ARM64 exports), V3D's cache flush through a
new HAL export (HalFlushDcacheRange). None of it has run: QEMU's `virt` has none of these devices. Before a
board:
- **The hardware description.** Each driver reads where its device is (the revision of the board, the base of
  the peripherals, DMA channels, flags: CM_BCMSOUND_DEVICE_DATA and its like) from the ARC configuration tree,
  which the 32-bit port's own firmware builds (arcfw\arm\config.c, by asking the VideoCore through the mailbox)
  and the loader hands to the kernel. The ARM64 loader is a UEFI program and builds no such entries: it has to,
  on a Pi (to be told by the ACPI tables' OEM identifier or the SMBIOS strings of the Pi's UEFI firmware), with
  the same data. Without them every one of the seven finds no device and unloads.
- **Interrupts.** The drivers ask the HAL for a vector by the numbers of the 32-bit HAL's Internal bus. Whether
  those are the GIC's numbers on a Pi 4 with the ARM64 HAL (which takes the GIC from the MADT) is not checked.
  The Pi 5's peripherals are behind the RP1 on PCIe and are another machine for most of these drivers.
- **Caches and DMA.** HalFlushIoBuffers did nothing on ARM64 (right for a virtual machine); it now flushes the
  buffer of a DMA transfer or page read by its address (halmisc.c, halasm.asm), written without a board to run
  it on. The 32-bit HAL's bounce buffers and its 1 GB limit for the DMA of the Pi 4's older devices have no
  counterpart in the ARM64 HAL (HalAllocateCommonBuffer takes any memory below 4 GB).
- **Memory that is not zero**: `A64KRN_RAMFILL=1` (above) before any board test.
- The INFs of the Pi (drivers\inf\raspi*.inf) and the lines of TXTSETUP.SIF are still the 32-bit ones and name
  the directory `arm`; text setup does not run on ARM64 yet.

## ARM64: the files setup registers that were not built, sorted (2026-12-11)

Of the 73 names the second setup run could not register (setuperr.log), after this round:
- **Built now and linking with nothing unresolved** (none is on the 32-bit card): qasf.dll, compatui.dll,
  asctrls.ocx (the build takes the header name of an .odl from MKTYPLIB_FLAGS), tdc.ocx, tlntsvr.exe with
  tlntsess.exe (compiled with the language level its using-declarations need), scardssp.dll, slbiop.dll; and
  netsh.exe and devcon.exe, which setup does not register but the system lacked. slbcsp.dll, the Cryptoflex smart
  card provider, with its library slbcci (2026-12-11: the templates of 1999 written out for this compiler, typename,
  pointers to members with their class, friends by class), built and linked, not run. certobj.dll (IIS) and vadsimpl.sys (the
  virtual audio device of the DDK, the test device of the 32-bit port) build as they are (2026-12-11).
- **Source there, not building**: dxmrtp.dll and h323msp.dll (amrtpss.h, an interface header, is in no tree, and dxmrtp carries an STL
  of its own that does not compile); dxtrans.dll, dsdmo.dll, diactfrm.dll, dpvacm.dll (above); mpgcodec.ax is
  the FFmpeg filter of the 32-bit port, and FFmpeg is not built for ARM64 yet.
- **Left out on purpose**: msxml.dll is Wine's on ARM64; NetWare and the Tecra camera driver are out of both ports (above, 2026-12-11); iasrecst.dll, dx7vb.dll and dx8vb.dll (Visual Basic);
  inetcfg.dll (the Internet Connection Wizard, excluded by the user); rsfsaps.dll and rsnotify.exe (Remote
  Storage, a server feature).
- **No source in any tree** (50): the Agent DLLs, the Jet and Oracle drivers of MDAC (deferred), the Visual
  Basic run-times, the script host's DLLs (scrrun, scrobj, dispex, msscript, wshom, wshext, wshcon: Wine has
  some of them, not taken), Windows Media and DRM (wmmfilt, drmstor, drmclien, asfsipc, dxmasf, encdec, the
  MPEG-4 and ACELP codecs), DirectShow's qcap, qdvd and qdv, DirectPlay Voice, Removable Storage (ntmsmgr and
  its programs), imapi.exe, dssenh.dll, txflog.dll, odbcconf.dll, sccbase.dll, plugin.ocx, csseqchk.dll.
  The 32-bit card has none of these either.

## The WDM audio stack builds for ARM64; DRM in the kernel (2026-12-11)

Neither port built XP's WDM audio: the 32-bit port plays through its own legacy driver (bcmsound.sys with
bcmsnd32.dll). The user asked for the WDM drivers on ARM64 and then on the 32-bit port. Built and linking
with nothing unresolved on ARM64: portcls.sys (with its port and miniport libraries and stdunk), drmk.sys,
drmkaud.sys, sysaudio.sys, kmixer.sys, splitter.sys, swmidi.sys, wdmaud.sys and wdmaud.drv, usbaudio.sys,
the AC97 sample of the DDK (ac97smpl.sys: QEMU's AC97 is the Intel ICH it is written for), and of the
kernel streaming filters mskssrv, mspclock, mspqm, mstee and swenum beside ks.sys and stream.sys.
What it took: `&Class::Member` at 21 places of sysaudio; a forward declaration in kmixer's flocal.h; wdm.lib
with the identifiers of wdmguid.lib, as XP's base\wdmdrv makes it (build/make-xpkernel.sh); DDK_TARGET_OS for
the makefiles of DDK samples (build/srcmacro.sh).
- **DRM in the kernel.** drmk.sys links `krm\lib\*\pkcryptk.lib`, the elliptic curve library of Microsoft's
  DRM, which the XP and 2003 trees hold as binaries for i386, amd64 and ia64 and of which there is no source
  anywhere. The port's `ported/drivers/wdm/audio/drm/krm/lib/pkcryptk.cpp` has the class and none of the
  arithmetic: every operation fails. KRMStubs::initStream now looks at the result of PKdecrypt (the tree's
  own comment notes it did not) and refuses the connection. Effect: DRM-protected audio is not played; the
  user mode side of it (drmclien.dll, drmstor.dll) has no source either and is not on the port. Everything
  else of drmk (content rights passed down the filter graph, which portcls calls for every stream) is XP's
  code. To have it for real the library would have to be reverse engineered from the i386 binary.
- **Not done yet:** nothing of this is installed or has made a sound. Still to do: the INFs (wdmaudio.inf,
  ks.inf, wdma_usb.inf and one for the AC97 of QEMU) with layout lines, the user mode side checked
  (wdmaud.drv is built; ksuser.dll, the audio service and mmsys.cpl exist), a test in QEMU (`-device AC97`
  with `-audiodev wav`), a WDM miniport for the Pi's audio in place of bcmsound.sys or beside it, and the
  same components on the 32-bit port.

## WDM audio in the emulator: where the first test stands (2026-12-11)

QEMU virt with `-audiodev wav,id=a0,path=... -device AC97,audiodev=a0` (the private QEMU; command line kept
in pixp-build/scratch/a64/qemu.cmd.ac97). What works on the patched test disk:
- `drivers/inf/arm64/wdma_a97.inf` (made of the DDK sample's ac97smpl.inf, NT sections only) installs
  ac97smpl.sys by itself at boot, signed, with ks.inf and wdmaudio.inf pulled in: "Driver is running", eight
  files. The sample went through a null pointer first (STOP 0x7E in CAdapterCommon::Init): it looks for
  translated *ports* only, and the ARM64 HAL translates the I/O ports of a PCI device to memory. The driver
  now maps the two ranges when they arrive as memory (common.cpp.ntdiff).
- ksproxy.ax builds (with its six handler libraries of dshow\filters.ks).
- `drivers/inf/arm64/virtnone.inf` installs the VirtIO disk the firmware boots from with no driver. Until then
  a Found New Hardware wizard for it stood open at every logon and, device installations being one queue,
  nothing after it was installed: the software devices of the audio stack waited behind it.
- With that out of the way wdmaud, sysaudio, splitter and swmidi install (SW\{...} devices of wdmaudio.inf).
**Sound plays (2026-12-11, later).** A five second tone played by Sound Recorder arrives at QEMU's AC97
complete (the wav file QEMU writes, compared with the source: equal or one step apart in every sample), the
volume icon is in the tray, kmixer and the other software devices load on demand. Three faults were in the way:
- **The logon that hung** waited for aec.sys and dmusic.sys. Neither has source in any tree (the acoustic echo
  canceller and the kernel DLS synthesizer), wdmaudio.inf registers both as software devices, their
  installation failed for the missing file, and their device interfaces stayed registered: sysaudio opens
  every audio interface when it starts, swenum holds the create of a device that is not installed, and
  sysaudio held its global mutex meanwhile, with wdmaud (and winlogon behind it, in winmm) waiting for that.
  The port's wdmaudio.inf is the CD's without the two model lines and their RunOnce lines
  (tools/a64krn/run.sh for the rig; **the card of the 32-bit port needs the same in
  build/make-xpsetupcard.sh when the stack goes there**). Effect: no echo cancellation (DirectSound's
  full duplex effects) and no kernel DLS synthesizer (DirectMusic has a user mode synthesizer to fall
  back to; not tried. swmidi, the GS wavetable synthesizer for MIDI, is there).
- **kmixer was in no graph**, and every waveOutOpen came back as "another application is playing audio".
  kmixer's device.c names its create items with `DEFINE_KSCREATE_ITEM(..., &FilterTypeName, ...)`, and the
  macro takes the length with sizeof: the compiler of 2001 took sizeof(&array) for the size of the array,
  today it is the size of a pointer, the item was called "{9B" and ks.sys found none for the filter
  (STATUS_OBJECT_NAME_NOT_FOUND). Fixed in the overlay (the names without "&"). A compiler case, not a
  processor case: **the 32-bit port will have it too**. No other DEFINE_KSCREATE_ITEM of drivers\ has it,
  and drivers\ and base\ntos have no other sizeof(&...).
- **Playback stopped after some milliseconds.** The AC97 sample sets the run bit of the bus master again for
  every batch of buffers it queues (its test `DMAEngineState & DMA_ENGINE_NEED_START` is true while the
  engine runs). An ICH ignores that; QEMU's model (hw/audio/ac97.c) takes every write of the control
  register with the bit set for a start and steps to its next buffer descriptor, skipped buffers, ran past
  the last valid index into what the table held before, and stayed there. ResumeDMA now writes the bit only
  when it is clear (ichwave.cpp.ntdiff); the emulator is not patched for this one.
How it was found, worth keeping (pixp-build/scratch/a64): `irp.py`, a gdb breakpoint on IofCompleteRequest that
logs every request the audio modules complete (status, control code, the property set and id of a KS
property, the name of a create) without stopping; `cnt.py`, call counts of chosen functions of one driver;
`st.py`, a driver's own state and its device registers at the moment of a stall; `runt*.sh`, which run a
batch file in the guest with one of them attached. **The kernel on the test disk was older than the map
of the build** (the kernel had been relinked for wdm.lib): breakpoints by the map's addresses never fired,
and names of kernel functions in earlier stack dumps were off. The scripts take the displacement from VBAR
now; the map has to be the one of the kernel that runs.
**The rest of it, tried with `sndtest` (2026-12-11; ported/sdktools/sndtest, the port's own test: wave, mixer,
midi, rec, ds, dscap).** On the AC97 of QEMU, no failure in any part:
- wave output through the mapper at 22050 Hz mono (kmixer converts), the position read while it plays, the
  buffer done after 1010 ms of 1000;
- the mixer: "AC'97 Sound Card" with the destinations Volume Control (Wave, SW Synth, CD Audio, Line In,
  Microphone) and Recording Control, every volume and mute read; sndvol32 and mmsys.cpl show them (the volume
  icon of the tray, the three default devices of the Audio page);
- MIDI: "Microsoft GS Wavetable SW Synth" (swmidi.sys with gm.dls), three notes through the MIDI mapper, heard
  in the wav file QEMU writes;
- DirectSound: not an emulated driver (dsound's own kernel streaming path), primary and secondary buffer, a
  2 second tone played to its end, the play cursor moving;
- recording, wave and DirectSoundCapture: 352800 bytes in 2000 ms. **Only with an audio backend of QEMU that
  has an input** (`-audiodev none`; scratch/a64/qemu.cmd.ac97none): with `-audiodev wav` the model's capture
  stream never moves and no buffer comes back, which is the emulator and not the system.
**USB audio** (`-device usb-audio` on the OHCI controller; scratch/a64/qemu.cmd.usbaudio): the device is a
composite one, and **usbccgp.sys**, the generic parent of USB composite devices, had been built on neither
port (drivers\wdm\usb\usbccgp; it compiles and links as it is). With it and usbaudio.sys in the source and
in a catalog, the device installs by itself (USB Composite Device, then "Audio Device" from wdma_usb.inf),
and wave output, its mixer (Speaker: Wave, SW Synth, CD Player) and DirectSound play through isochronous
transfers of usbohci without a gap in the 3 seconds recorded. QEMU's device has no microphone.
A second visit of the echo canceller: the test disk still had the CD's wdmaudio.inf, the installation of
the USB device ran its registration section again, and the wizard for aec.sys stood in the queue before
the audio function (problem code 1). With the INF of the rig (above) it does not come back.
**Still open:** the 32-bit port (the stack, usbccgp, the INF, the kmixer fix), a WDM miniport for the Pi's
own audio, a fresh install that gets all of this from the layout (usbccgp.sys and usbaudio.sys have layout
lines of XP; they only had not been built), MIDI files through mplay32 and the sounds of the logon scheme
(not listened for), USB audio recording (a real device), DRM (refused, the user's decision of 2026-12-11).
**The 32-bit port has the stack too (2026-12-11, the user's order: ARM64 first, then the backport).** The same
components build and link for 32-bit ARM with nothing unresolved, and are in build/xp-components.lst now (the
layout of XP had their lines all along): portcls, drmk, drmkaud, sysaudio, kmixer, splitter, swmidi,
wdmaud.sys, usbaudio, usbccgp, audstub, mskssrv, mspclock, mspqm, mstee, and ksproxy.ax with its six
libraries. What the 32-bit build needed of its own:
- `KeGetCurrentThread` in wdm.h: kernel\inc\arm.h did not mark it for the driver headers (arm64.h did);
  portcls and kmixer call it.
- wdm.lib with the identifiers of wdmguid.lib, as on ARM64 (the library was rebuilt by hand from
  ntoskrnl.lib, hal.lib and wdmguid.lib, obj/xp/lib/wdm.lib.before-guid is the one of before;
  build/make-xpkernel.sh does it at the next link of the kernel).
- log10f, powf and sinf for swmidi: the compiler calls the float functions by name on ARM and the C run-time
  of the 32-bit kernel (NT 4.0's libcntpr) has the double ones only: `arm\fltmath.c` beside swmidi's sources,
  through ARM_SOURCES.
- The card: `tools/xpwdmaudio.pl` takes aec.sys and dmusic.sys out of wdmaudio.inf (build/make-xpsetupcard.sh;
  the ARM64 rig uses the same tool now).
**Tried in the emulator (Pi 3, the installed disk of slot 2, files and two catalogs added by hand).** The
32-bit machine has no WDM sound hardware: the Pi's own sound is the legacy driver bcmsound.sys, and bcmusb
has no isochronous transfers (below). The device of the test is the DDK's virtual one, msvad\simple
(vadsimpl.sys with `ported/sdktools/sndtest/pixpvad.inf`, installed with `devcon install`; it writes what is
played to it into C:\STREAM_n.wav). With it: the device and the software devices run (sysaudio, wdmaud,
kmixer, splitter, swmidi), "MSVAD (Simple)" is a wave output, a wave input and a mixer beside the Pi's
legacy devices, the GS wavetable synthesizer is the default MIDI device and its three notes are in the file
the device wrote (1.97 s, peak 8898), recording gives 352800 bytes in 2010 ms.
Wave output named to the WDM device (`sndtest wave 1`): the 1 second buffer done after 1030 ms, the position
right at half time. DirectSound on it (`sndtest ds 2`): not an emulated driver, the 2 second buffer played
in 2000 ms. The device wrote 4.8 seconds of sound to its file in that run (looked at for being sound, not
compared with the source as on ARM64). Through the default devices the same tests go to the legacy driver
("Raspberry Pi Audio (silent)" in the emulator, which takes a buffer in half its time), which is why
`sndtest wave N` and `sndtest ds N` choose the device. A first try stopped at "Files Needed: ksproxy.ax", which ks.inf copies and the 32-bit port had not
built; and the files of the INFs a driver's INF includes are looked for below the directory of that INF
(c:\vad\arm), which the test fills.
**What the 32-bit port still lacks for a real WDM sound device:**
- **USB audio**: done for the DesignWare host without a transaction translator (below, "USB audio on the
  32-bit port"); a full speed device behind the hub of a Pi 2 or 3, and the xHCI of a Pi 4, are open.
- **The Pi's own audio** as a WDM miniport (wavecyclic over the DMA of the PWM or the VCHIQ audio service) in
  place of the legacy bcmsound.sys: not started; msvad is the model.
- A fresh 32-bit card and installation with these files (none made; the user holds full installs).
**USB audio on the 32-bit port (2026-12-11): isochronous transfers in bcmusb.sys.** In the emulator (Pi 3,
`-device usb-audio`, slot 2) QEMU's device is found, "USB Composite Device" (usbccgp.sys) and "USB Audio
Device" (usbaudio.sys) run, the device is the first wave output, and a 1 second tone played to it arrives at
the device whole (the wav file QEMU writes: 440 Hz for a second, no gap and no step in it; the buffer was
done after 1100 ms of 1000). What it took, all in drivers\bcmusb:
- **Isochronous pipes on the DesignWare core** (usbhost.c: UsbOpenIsoPipe, UsbStartIsoPipe, the frame number,
  the start-of-frame interrupt while such a pipe is open) and **an engine for them in usbbus.c**, the first
  thing of this driver that runs from the interrupt of the host: a request's packets go out one a frame from
  the interrupt service routine (the halt of the channel starts the next packet; the start of a frame
  starts one that could not go at a halt), a deferred routine hands requests to it four at a time and
  completes them, requests that wait can be cancelled, a pipe is aborted, and closed when its interface
  goes back to the setting without endpoints. The interrupt is the one of the hardware description
  (KeyboardController, level 3 vector 9), shared with bcmeth.sys, connected at the first scan.
  **QEMU's core moves a packet the moment its channel is started, whatever the frame**: without a count of
  frames of its own the driver would have sent a second of sound in some milliseconds.
- **The bus interface** XP's audio driver asks its device for (USB_BUS_INTERFACE_USBDI, IRP_MN_QUERY_INTERFACE)
  and does not start without: the frame of the bus (QueryBusTime), as URB_FUNCTION_GET_CURRENT_FRAME_NUMBER
  gives it now too.
- **usbd.sys copied by text setup** (build/make-xptxtsetup.sh): the composite parent was installed and did
  not load (problem code 39) because usbd.sys, which it imports, comes with a host controller's INF on a PC
  and was on this system only after a USB disk had been installed.
- SET_INTERFACE is sent for the setting 0 of an interface that has others (it was sent for the others only).
**Not done, and what a Pi needs (none of it can be tried in the emulator):**
- **A full speed device behind a high speed hub**, which is every sound device on a Pi 2 or 3 (the hub is on
  the board): **written, never run on a board** (2026-12-11). Its packets go through the hub's transaction
  translator as split transactions, from the same interrupt engine (usbhost.c UsbStartIsoSplit and
  UsbIsoSplitResult; usbbus.c BusSplitNext and BusSplitDone): a packet begins in the first microframe of a
  frame; going out it is sent in start splits of up to 188 bytes, one a microframe (all of it, or its
  beginning, middle parts and end); coming in, a start split, then complete splits from the second
  microframe on until its last part is here or the hub keeps it no longer. The core interrupts at every
  microframe while such a pipe is open (8000 times a second, as the driver of Linux for this core does).
  **Tried in the emulator with the core told to split for QEMU's device** (a line of test code, not in the
  tree; QEMU's core ignores the split register and sends each part as a packet): the request of a second
  completes in 1050 ms with packets in two parts, and with the part as long as a packet (QEMU's
  device takes no packet of another length, so nothing of the two-part run reached its wav file) the sounds
  of a logon, a tone of a second and the sound of the shutdown arrive without a gap or a step.
  What no emulator shows: a real hub's answers (a start split that misses its microframe, a complete split
  with nothing yet), the timing of eight interrupts a millisecond on a board, and recording (complete
  splits). bcmusb still gives a device behind a translator no bulk pipes: a full speed disk there does not
  work, as before.
  **A fault of this work, found by that test:** the pipe structure (USB_PIPE) had been given a field; bcmeth.sys
  has two such structures inside its own, was not rebuilt, and bcmusb cleared four bytes behind each: STOP
  0x0000000A in bcmeth at every start. The structure is as it was; what the split path needs is kept in
  usbbus.c. **USB_PIPE and the exports of bcmusb.sys are an interface between two drivers that are updated
  separately.**
- **The xHCI of a Pi 4: written, never run** (2026-12-11; no emulator has the controller behind this
  driver). xhci.c: an isochronous endpoint in the slot of its device (XhciIsoConfigure: the endpoint
  context, a ring of 64 TRBs that is the caller's memory), a packet as one isochronous TRB that goes as
  soon as the schedule has room (SIA), the transfer events of such a ring kept by the TRB they name.
  usbbus.c, "Isochronous transfers on the xHCI": the controller interrupts nothing in this driver, so the
  packets of a request are queued all at once, each from a buffer of its own (48 under way at most), and
  the thread of the child, at a real-time priority, looks every 4 ms (as the clock allows), completes the
  requests whose last packet is over and queues the next. A device behind a hub needs nothing more there:
  the controller does the transaction translator. **What a board has to show:** that the endpoint is
  accepted (Configure Endpoint), that sound comes and is whole (the stream holds only while the client keeps
  more queued ahead than the time between two looks), that stopping and starting again works (Stop
  Endpoint, Set TR Dequeue, the dropped endpoint with the slot's count of contexts left as it was), and
  that the keyboard and a disk still work beside it (the event ring has 64 entries for all of them).
  The DesignWare path was run again with this code in (emulator: wave, DirectSound on the USB device,
  MIDI, 13 seconds of sound without a gap).
- Recording through an isochronous IN endpoint is written and untried (QEMU's device has no microphone).
- Nothing of this has run on a board: the interrupt of the host on real hardware, a real device's timing.
**The update "pixpaud" (2026-12-11): the WDM audio stack and USB audio for an installed 32-bit system**, for the
user's boards (`tools/pixpaud/make.sh` makes it of the build: the drivers and wdmaudio.inf in arm\, their
catalog, update.cmd, test.cmd, sndtest, devcon, pixpcat). Tried in the emulator on the installation of
2026-12-03 as it was before any of this: update.cmd (the catalog added and trusted, the files to C:\arm,
bcmusb.sys and usbd.sys to drivers), a restart, QEMU's sound device plugged in when the desktop was up: no
wizard, "USB Composite Device" and "USB Audio Device" run, the device is the first wave output, and
test.cmd passes on it (wave, the mixer, MIDI, DirectSound not emulated).
- **Open: the device already there at the first start after the update.** Then the composite device is
  installed and runs, and no audio function appears under it until the next restart (seen once, in the
  emulator; with the device plugged in later it did not happen). Not looked into: usbccgp makes its
  functions when it starts, and the first start right after its own installation is where they were missing.
- The update's files are not on any card yet; a card built from this tree has them through the layout.
- **A design question of the HAL.** Port resources translated to memory are what the DDK allows and what NDIS
  handles, but x86-minded WDM drivers (this sample was one) take the translated resource for a port and
  call READ_PORT_UCHAR on it. IA64 keeps the port number and lets the HAL's port routines add the base of the
  I/O window; here READ_PORT_x are macros that dereference their argument. Changing that would make such
  drivers work unmodified but touches every driver compiled so far; left as it is, each such driver is fixed
  as the sample was.

## ARM64 on the Raspberry Pi 4: reached the Welcome screen in QEMU; what is not done (2026-12-12)

`ARM64.md`, "The Raspberry Pi 4", has what exists: the port's own firmware (`arcfw64.bin`) starts the EFI
loader, hands it the ARC configuration tree, and a system installed in QEMU's `virt` starts from the SD
card of QEMU's `raspi4b` to the Welcome screen (`tools/pi4`). This settles two points of "the drivers of
the Pi build" above: the hardware description reaches the kernel (the firmware's tree, through the
loader), and the interrupt numbers of the tree are the GIC's (the SD card's 158 works). Not done:
- **Nothing has run on a board.** In QEMU the card is on the old EMMC controller, not the EMMC2 a board
  uses; QEMU has no xHCI (no keyboard or mouse: nobody has logged on), and the firmware finds no network
  controller there.
- **Four processors: one run of three ended early.** The other processors are started through the
  firmware's restart blocks (`HalpRaspberryPiStartProcessor`) and the multiprocessor kernel reaches the
  Welcome screen (`PI4_MP=1 tools/pi4/mkcard.sh files`). The first such run ended after two minutes,
  in graphics mode before the Welcome screen, by a reset with no bug check seen; two later runs (one of
  them under gdb) stayed up four and five minutes. Not explained.
- **Uncached memory for the VideoCore: written, not provable in an emulator.** A common buffer asked
  for uncached is given as a second, uncached view of its pages on the Pi (`HalAllocateCommonBuffer`,
  jxhwsup.c: the SD card miniport's mailbox buffer is one). Buffers a driver shares with the VideoCore
  in any other way (the display, sound and V3D drivers) are to be looked at when those drivers run.
- **The time is not kept.** The HAL's clock in memory starts at the firmware's time (its build date and
  the time since power on) and is lost with the power; the 32-bit HAL saves the time the system set in
  the firmware's environment, and reads a clock chip if there is one. Neither on ARM64.
- **Winlogon ends with an access violation when the year is 1601** (no time at all: the state before the
  clock in memory): bug check C000021A some seconds after "Applying computer settings". Where in
  winlogon is not looked at; with a time it does not happen.
- **The card is a fixture** (`tools/pi4/mkcard.sh`, `card.reg`): bcmemmc is put in the hive by hand.
  SETUPLDR and text setup do not run on ARM64; the Pi's INFs still name `arm`.
- **The firmware's EFI face** has what the loader calls and nothing else (`arcfw\arm64\fwefi.c`). Not
  tried: the loader's menu and its keys, `Exit` back to the firmware's menu, a display on a board.
  Memory is the first gigabyte's, as on the 32-bit port.
- **The drivers of the board on the test card (the user, 2026-12-12: all the main drivers before a
  board).** bcmusb (on the keyboard and the pointer the HAL enumerates, with kbdclass and mouclass),
  bcmvideo with framebuf (the Welcome screen is drawn through it), Bcmsound and bcmv3d load and stay
  loaded on four processors; the card's registry entries are `tools/pi4/card.reg` and `cardsft.reg`.
  What that does not show: **bcmusb has no host controller in QEMU's raspi4b** (no xHCI), so no key and
  no pointer movement has gone through it on ARM64; **no sound has been played** (bcmsnd32.dll is in
  Drivers32 beside wdmaud.drv, as wave2, midi2, aux1, mixer2: which device a program gets by default is
  not looked at); bcmv3d does nothing until OpenGL is used; **bcmeth and bcmwlan** are on the card with
  raspinet.inf but QEMU's firmware tree has no network controller, so nothing binds them, and whether
  Plug and Play installs them from the INF on a board is not known (the 32-bit port has their adapter
  entries in the hive; the installed ARM64 system already uses those class instance numbers).
- **The devices of the board are base drivers of the installation (the user, 2026-12-12: baked in by
  setup, signed as on the 32-bit port, never installed by hand).** Done for what QEMU has: the Pi's
  drivers and INFs are in the ARM64 setup source and so in its signed catalogs; the registry of a new
  system gets the boot-start entries of the Pi and of a PCI machine from the ARM64 hive INF
  (`drivers\inf\arm64\hivesys.add`; the kernel test's disk.reg has only the test's own entries now,
  and the Pi card's registry files are gone). A system GUI setup installed in `virt`, copied to a Pi
  card as it is, installs ARC\ScsiAdapter, the keyboard, the pointer and the sound from their INFs at
  its first start on QEMU's Pi 4, with nothing blocked and no question but "restart now?" (the SD
  controller is a boot device). The catalog database needed nothing: setup's catalogs are in CatRoot,
  hidden. Not shown: the network adapters (QEMU has none on the Pi), and an installation made on the
  Pi itself, where setup installs the devices and nothing is left for a first start.
- **Nothing of the registry is kept before the first logon**: XP holds the lazy flush until the boot
  is accepted (ntapi.c, CmpHoldLazyFlush), and device installation with nobody logged on starts about
  five minutes after the start. A test that looks at the card's hives after a run without a logon sees
  the hives as the card was made. (Not a fault; it cost an afternoon.)

## ARM64: text-mode setup runs (2026-12-12; the user: "build text mode setup")

`ARM64.md` has what exists. The setup loader is an EFI program (`setupldr.efi`, `boot\setup\arm64`),
`tools/a64txt/mkdisk.sh` makes a disk that starts it in QEMU `virt`, and text setup goes from "Welcome to
Setup" through the licence, the partition list, the file copy and the hives to "Restarting computer".
Open:
- **Done in `virt` (2026-12-13)**: text setup, GUI setup and the first logon of one disk, with no key
  pressed (the answer file of `tools/a64txt/mkdisk.sh`): text setup 170 s, GUI setup 16 minutes, the
  desktop of Administrator. 44 device installs, none blocked; the Pi's two network adapters and the
  Intel adapter of the PCI machine are in the network class, one interface has an address.
- **GUI setup needs more than 660 MB of commitment** on ARM64: with XP's paging file of text setup
  (100 to 250 MB) and 1 GB of memory it stood still in its WMI step ("Virtual Memory Minimum Too Low").
  The ARM64 list gives 512 to 1024 MB (`tools/xptxt64.pl`). Who takes the memory was not looked at; a
  board of 1 GB installs only with the paging file.
- **The boot entry is BOOT.INI** on the system partition (`SpArm64WriteBootIni`, spboot.c): one line per
  selection the boot variables hold, no signature() names, no merge with a BOOT.INI that was there
  (ARM64 has no firmware variables for it, and nothing reads the old file as the x86 code does).
- **441 files of the lists are not in the source** (unbuilt or with names unresolved): left out of the
  copy and listed, `tmp/a64txt/SETUP-GAPS.txt`, as the 32-bit card's are.
- **setupdd.sys has four names unresolved**, the cabinet writer (FCICreate, FCIAddFile, FCIFlushCabinet,
  FCIDestroy; spcab.c, for a backup image of an upgrade): no Microsoft tree has its source, the 32-bit
  port's has other names open. Not called by a new installation.
- **No terminal on the serial port in text setup**: the kernel's side of it (headless) writes to a PC's
  UART; with it on, text setup stopped in its first byte on a PL011. The setup loader of ARM64 does not
  start it.
- **The system partition is the partition setup was started from** (sppart3.c): right for a card or a
  disk that carries its own setup source; a setup from other media onto another disk is not thought of.
- **Done on QEMU's Pi 4 (2026-12-13)**: the text setup disk as an SD card (8 GB), the firmware starting
  `setupldr.efi`, bcmvideo and bcmemmc in text setup (351 s to the restart), GUI setup (38 minutes),
  the desktop of Administrator; the SD controller, keyboard, pointer and sound installed by setup, 26
  installs, none blocked, no question at the first logon. Not shown there: any key or pointer (QEMU
  has no USB controller of the Pi, so only the unattended way), the network adapters, and a board.
  The card is made by hand from `tools/a64txt/mkdisk.sh`'s disk; a card for a board also needs the
  GPU firmware files and config.txt (`tools/pi4/mkcard.sh` has them for the pre-installed card).

## ARM64: the USB of the Pi 4, and what the virtualization target lacks (2026-12-13)

- **The USB 3 host of the Pi 4 runs, in an emulator of our own making.** QEMU's raspi4b has the OTG core
  (the USB-C socket) and not the PCI Express bridge with the VL805 of the USB-A sockets. Both are tried:
  - the OTG core: `tools/pi4/run.sh N -device usb-kbd -device usb-mouse` (the rig had never attached a
    device; "no controller in QEMU" in older notes was wrong). Keyboard and pointer in Windows, text setup
    and the wizard of GUI setup from the keyboard.
  - the xHCI: `build/qemu/bcm2711_pcie.c` and `raspi4b-pcie.patch` add the root complex of the BCM2711 and
    an xHCI behind it to the project's QEMU (`build/qemu/README`); `-device usb-kbd,bus=vl805.0`. With it
    the 64-bit firmware took the window at its 32-bit address (an exception; pcie.c gives the address of
    the processor now), and the ARM64 HAL had no PCI on the Pi at all: halpci.c has the bridge's
    configuration space (bus 0 its own registers, the link through the index), the translation of the
    window and HalAssignSlotResources for the port driver, as the 32-bit HAL. Keyboard and pointer in
    Windows through xhci.c.
  Not shown by this: the VL805 itself (the model's controller is NEC's: the firmware load through the
  mailbox, the VL805's quirks), spread spectrum and link training, and the 32-bit port on this model.
- **The virtualization target is the rig's machine only (the user, 2026-12-13: Pi 4 and ARM64
  virtualization with standard UTM / QEMU are the two targets).** What `tools/a64krn` and `tools/a64txt`
  run is QEMU `virt` with an LSI 53C810 (and a second, VirtIO copy of the disk for the firmware to start
  from: EDK2 has no driver of the 53C810), OHCI, an i8255x that receives only in the patched QEMU, AC97,
  ramfb, a GICv2, and an emulated processor. A standard machine has none of the first three. Open: a
  boot disk the firmware and XP both read (NVMe first), xHCI on `virt` (xhci.c is there), a network
  adapter of unpatched QEMU, a GICv3 in the HAL, a run under a hypervisor (KVM or Apple's; neither can
  run on the build machine), virtio-gpu without ramfb.
- **An NVM Express driver (2026-12-13; the user: NVMe first for the standard virtual machine).**
  `drivers/pixpnvme`, a SCSI miniport of the port's own (XP has none and no other storage port for one):
  one namespace as a disk at target 0, one I/O queue pair, the interrupt pin with a timer beside it (XP's
  PCI driver has no message signalled interrupts; a controller with MSI-X alone is polled). A base driver:
  the hive INF, text setup's lists and its database of hardware IDs (by class, PCI\CC_010802),
  `pixpnvme.inf`. `A64TXT_DISK=nvme tools/a64txt/mkdisk.sh` gives the machine the NVMe disk alone: the
  firmware starts from it and text setup runs to its restart on it. Not there: more than one namespace or
  queue, a crash dump through it, power states, disks beyond 2 TB (READ CAPACITY (10)), and the hive of
  text setup is the 32-bit port's with `drivers\inf\arm64\setupreg.reg` merged by mkdisk, not built.
- **A GIC of version 3 in the ARM64 HAL (2026-12-13).** halint.c, halacpi.c: the redistributors from the
  MADT, the interface in system registers, routing and software interrupts by affinity. An installed
  system starts to the desktop on four processors in QEMU `virt,gic-version=3` (emulated). Not there:
  LPIs and the ITS (no message signalled interrupts on either version), a second range of
  redistributors, a GIC whose non-secure view shifts the priorities (a board with EL3; a guest sees
  none), and a run under a hypervisor.
- **The network adapter receives in an unchanged QEMU**: e100bex took a received frame only with the
  end-of-frame and fetch bits beside its count, which QEMU's i8255x does not write
  (`build/qemu/eepro100-rfd-eof.patch` made it); mp_def.h takes the count without them now, and the
  patch is out of the project's QEMU source (to be rebuilt and shown).
- **XP's UHCI driver is built and a base driver** (usbuhci.sys: what UTM's "USB 2.0" gives a keyboard
  beside the EHCI); hccoin.dll, the co-installer text setup copies with an EHCI, is built too (text
  setup stopped for want of it).
- **USB 3 on `virt`: the keyboard port driver takes the xHCI there as on the Pi 4**, by the HAL's bus
  data and HalAssignSlotResources (which answers for any PCI bus now), not as the Plug and Play driver
  of the controller: a keyboard on QEMU's qemu-xhci types in Windows. The PCI driver still lists the
  controller; `pixpxhci.inf` names it and installs no driver, so that nothing asks for one. Open:
  bcmusb as the function driver of the device (its resources from the start request, removal,
  power), USB devices other than keyboards, pointers, hubs and what usbbus.c hands to XP's drivers.
- **A setup card for the Pi 4 board (2026-12-13)**: `tools/pi4/mksetupcard.sh` (the disk of text setup
  with start4.elf, fixup4.dat, config.txt for the 64-bit firmware, arcfw64.bin). Its image starts in
  QEMU's Pi 4 with the keyboard on the USB 3 host and reaches the partition list. On a board nothing of
  ARM64 has run yet: the firmware at EL2 from the GPU's loader, the VL805 (its firmware load, the link),
  the SD controller's real timing, the network adapters, sound, the watchdog reset between the setup
  phases, more than 2 GB of memory.
- A full installation on a machine nearer a standard one (`A64TXT_DISK=nvme A64TXT_MACHINE=standard`:
  NVMe alone, GICv3, four processors, EHCI with UHCI companions, the i8255x in a QEMU without the
  receive patch) ran to the desktop: 47 installs, none blocked, an address by DHCP, the keyboard typing.
  (A slip on the way: the acknowledge value of a GIC of version 2 lost its mask in the version 3
  change, and interprocessor interrupts from any processor but the first were dropped.)
- **The setup card is 1 GB, and Windows goes on a second partition text setup makes (the user,
  2026-12-13: as on the 32-bit port).** `tools/pi4/mksetupcard.sh` makes a FAT32 partition of 1022 MB
  (the firmware, the loader, the setup source: 427 MB free) and leaves the rest of the card. In text
  setup: the unpartitioned space, C, Enter, then the new partition, Enter, and the file system. Seen in
  QEMU `virt` (NVMe) and on QEMU's Pi 4 (the SD card, the firmware starting the loader): the partition
  made (XP makes it a logical drive of an extended partition), formatted NTFS (quick), the copy,
  BOOT.INI on the first partition naming partition(2), the loader reading NTFS, ntfs.sys mounting the
  system volume, GUI setup started from it. Not run to its end there: the wizard was not driven on the
  NTFS installation, and chkdsk, format.com, compression and EFS on ARM64 are not looked at. Unattended
  setup makes no second partition (AutoPartition takes an existing one with room; the first one has
  none now, so an unattended card needs the larger first partition: PI4_CARD_MB).
- **The first start on a Pi 4 board showed the rainbow of the GPU firmware and nothing after it (the
  user, 2026-12-13).** The GPU firmware ran; the ARM64 firmware never made its display. Not known where it
  stops: nothing in a reading of its start (the image holds its zeroed data, the step from EL2, the
  tables). The firmware says where it is by the green light now (arcfw\arm64\main.c, start.asm: on
  at its first instruction, two short flashes before the display, five long ones if the display fails,
  fast flicker for an exception), and config.txt of the card names the load address
  (kernel_address=0x80000). Waiting for what the light does on the board.
- **The Pi 4 board, second and third try (the user, 2026-12-13/14).** With the device trees of the BCM2711
  boards on the card (and kernel_address, initial_turbo=0) the GPU firmware starts arcfw64.bin: the
  setup loader ran and the kernel started. Then STOP 7B in text setup: no disk. Cause found by reading,
  not shown on a board yet: the ARM64 HAL gave common buffers below 4 GB where the 32-bit HAL gives them
  below 1 GB, and on a board with more memory than that the property buffer of the SD miniport (and of
  every other driver that asks the VideoCore) lay where the VideoCore does not see it; no clock rate, no
  controller. jxhwsup.c has the limit of the 32-bit HAL on the Pi now. QEMU's Pi 4 gives the processor
  under a gigabyte and cannot show this. `PI4_EMMC2=1 tools/pi4/run.sh` puts QEMU's card on the EMMC2,
  where a board has it (text setup runs there). Still open on a board with more than 1 GB: buffers of
  transfers that are not common buffers (the network drivers' NdisAllocateMemory, scsiport's and the
  USB drivers' data) against bus masters that reach only the first gigabyte: the ARM64 HAL has no map
  registers to copy through.
- **The board has 1 GB (the user, 2026-12-14): the common buffer limit above was not the cause of its
  STOP 7B** (everything is within the gigabyte there; the limit stays, it is right for larger boards).
  Not found by reading. bcmemmc stops the system itself on ARM64 when it cannot start, with what it
  knows on the screen: STOP 0xBC2711EC (stage, command, interrupt register, status register), crashdmp.c
  has the stages. If the 7B stays, the driver started and the disk was lost after it (the ARC name, a
  read). Suspected and not shown: what only a board has, the caches (the uncached view of the property
  buffer, device memory through MmMapIoSpace) and real timing.
- **The cause of the board's STOP 7B (2026-12-14): no uncached common buffer on ARM64.** bcmemmc's own
  stop said it: STOP 0xBC2711EC (0x10, 0xD2ABA000, 0xC, 0), no clock rate from the VideoCore, the
  response word of the property buffer untouched. The ARM64 HAL makes the uncached view of a common
  buffer with MmMapIoSpace(MmWriteCombined) (memory that is not cached; MmNonCached is device memory
  there, which faults on an unaligned access), and XP's MmMapIoSpace refuses a write-combined mapping
  of memory pages unless MiWriteCombiningPtes is set, which only the x86 code set. The HAL then gave
  the cached buffer, and the VideoCore read memory the processor's writes had not reached. The 32-bit
  HAL maps MmNonCached, which is why the 32-bit port has run on this board. Now: MiWriteCombiningPtes
  set in MiInitMachineDependent of ARM64, and the HAL returns no buffer where it can make no uncached
  view. Seen in QEMU's Pi 4 only that the view is made (text setup finds its disk); the board will
  say whether the VideoCore answers. Every driver of the Pi that speaks to the VideoCore was affected
  (bcmvideo, the sound, bcmusb's power, bcmv3d).
- **The same stop with the card after (the user, 2026-12-14): 0xBC2711EC (0x10, 0xD2ABA000, 0xC, 0)
  again.** Either the card was not written anew (the stop had nothing to tell the builds apart), or the
  uncached view was not all of it. bcmemmc now: the stop's first number carries the driver's diagnostic
  state (BCMEMMC_DIAGNOSTIC, 8) and what went wrong with the mailbox; the mailbox is emptied before a
  request and the answer is the message that names the request's buffer (an answer nobody read would
  put every later one a request late; nothing known leaves one, the firmware and the driver wait for
  theirs); and the EMMC2 goes on with 100 MHz where the VideoCore gives no rate, so that the board
  shows what comes after. Why the VideoCore does not answer the kernel's driver on the board, when it
  answers the firmware a moment before, is open if the card was the new one.
- **The board reaches "Welcome to Setup" (card8, the user, 2026-12-14), and has no keyboard there.** The
  card before it was written anew too, so the uncached view alone did not make the VideoCore answer
  bcmemmc; which of card8's changes did (the mailbox emptied and the answer matched, or only the clock
  assumed) the board does not say. The keyboard works in the firmware and in the setup loader, on the
  USB 2 and the USB 3 sockets, and not in text setup: the same controller and the same xhci.c, under the
  kernel. Not found by reading. bcmusb stops the system on ARM64 with what it knows (STOP 0xBC2711B5,
  bcmusb.c UsbDiagnosticStop: the controller not started, or started and no keyboard in 25 s on a
  VL805, with USBSTS, the root ports and two measurements of the clock). A diagnosis, to come out again.
  The firmware calls itself "ARC Firmware for the Raspberry Pi (ARM64)" now (the user asked).
- **Why no device of the board saw a driver's common buffer (2026-12-14, from bcmusb's stop on the
  user's Pi 4).** STOP 0xBC2711B5 (0x020F149909000904, 0x0000000100000010, 0x000002A040000EE1,
  0x000002A0000002A0): stage 4, the clock right (0x1499 and 0x020F for a counter of 54 MHz), the
  controller running with no event pending, root port 1 connected (the hub of the board) and not
  enabled, and the last failure Enable Slot without a completion: the controller ran no command, it
  read a command ring the driver's writes were not in. The uncached view of a common buffer was cached
  after all: MmMapIoSpace gives a view of memory pages the attribute the pages have, "already mapped
  cached by someone else", whatever is asked, and the HAL had allocated the pages cached. jxhwsup.c
  allocates the buffer with MmAllocateContiguousMemorySpecifyCache(MmWriteCombined) now (the pages are
  then known as such and mapped so; it needs MiWriteCombiningPtes, set since the change before). This
  is the cause of the VideoCore not answering bcmemmc too. Not shown on a board yet. Still cached and
  so still wrong on a board: what a network driver gets from NdisMAllocateSharedMemory when it asks
  for it cached, and any transfer straight into a caller's pages (the ARM64 HAL flushes nothing for
  those).
- **Card10 on the board (the user, 2026-12-14): the keyboard works, text setup runs to its end, GUI setup
  starts**; so the uncached common buffer was the cause of both. Then STOP 0xA (0x180033000, 2, 0,
  0xFFFFF8002B84B19C) about three minutes into GUI setup, twice. The address is in the HAL (QEMU's Pi 4
  with the board's share of memory, `-global bcm2838.vcram-size=79691776`, loads it at the same place):
  HalFlushDcacheRange+0x24, on a page of a DLL at its preferred base. HalFlushIoBuffers flushed the
  buffer of a page read by its address in the current process, where the page is not there yet; a
  cache operation on an address without a translation faults on a processor, and QEMU ignores it. Now a
  page at a time, only where MmIsAddressValid, the rest by a sweep of the whole cache (the sweep is by
  set and way, on the processor it runs on: enough for what that processor's driver wrote, not looked
  at further for four of them). bcmusb's diagnostic stop is off (BCMUSB_DIAGNOSE). Not shown on a
  board yet.
- **ARM64 installs on a Pi 4 board (card11, the user, 2026-12-14): text setup, GUI setup, the desktop.**
  Reported from it: "Raspberry Pi Wireless LAN" with a yellow mark; a "Standard floppy disk controller"
  with one; no programs on the Start menu ("no apps installed"); compmgmt.msc refused, the console said
  to be of another version of MMC; and the user did not find Manitoba in the wizard's time zone list
  (it is there in QEMU, at GMT-05:00 where the zone is since 2026, after Bogota: sorted by offset).
  - The wireless adapter: the firmware, NVRAM and CLM files of the chip were not in the ARM64 setup
    source (tools/a64txt/mkdisk.sh took no WLANFW as build/make-xpsetupcard.sh does), so
    system32\drivers\BCMWLAN was empty. In the source now. Not shown on a board; the adapter also does
    not start without a network in config.txt (wifi_ssid), by design, and says so in C:\WLAN.LOG.
  - The floppy controller: the EFI loader's configuration tree (boot\efi\arctree.c, from the Itanium
    loader) has two floppy disk peripherals for the firmware mapper to find. Not built on ARM64 now.
  - The programs and the MMC console: not looked at yet.
- **The end of a shutdown on a Raspberry Pi is "It is now safe to turn off your computer", on both ports
  (the user, 2026-12-14).** The ARM64 HAL never had a handler of "shutdown, off" and showed it on the
  board; the user liked it and asked for the same on the 32-bit port, whose HAL halted the board there
  (jxreturn.c, since 2026-11). hal\halarm\jxusage.c no longer registers that handler: **changed in the
  source, not built** (the user: no build now). The ARM64 HAL has a handler for machines with PSCI (a
  virtual machine is turned off), halmisc.c, written the same day and **not built either**. No standby
  on a Pi: the board has no sleep state the firmware could put it in or wake it from, and nothing of
  ACPI.
- **A Remote Desktop client connecting stopped the board (STOP 0x50, the user's Pi 4, 2026-12-14).**
  (0xFFFFF8002B82D350, 0, 0xFFFFF8002B629F7C): wcslen reading "\Registry\Machine\System\
  CurrentControlSet\Control\Lsa" of se\token.c (NtImpersonateAnonymousToken) out of INITCONST, freed
  after the start. The compiler of today puts the string literals of every function after a
  "#pragma const_seg" into that section; XP's put only const variables there. The kernel's link merges
  INITCONST, PAGECONST, PAGELKCONST and PAGEVRFY_CONST into .rdata now (both ports' kernels: the
  32-bit one is not linked again yet), and every driver's link merges INITCONST and PAGECONST into
  .rdata (make-xplib.sh); the 17 ARM64 drivers that had such a section are linked again (drmk.sys
  still shows one, not looked at). The event "Cannot load illegal module ...rdpwsx.DLL": the modules
  of Terminal Services were never signed on ARM64; build/make-xptscert.sh takes TSCERT_DIR and
  tools/a64txt/mkdisk.sh runs it. mkdisk also takes every image of the build that is newer than the
  source of the kernel test (28 at the first run). A full installation of this in QEMU `virt` (NVMe,
  GICv3, four processors) reached the desktop; Remote Desktop itself was not tried there.
- The Start menu of an ARM64 installation has Windows' own programs (Accessories, Games,
  Administrative Tools: 36 entries); what the user missed are the programs of \NT4APPS and \PIXPPORTS,
  32-bit ARM programs, which another session rebuilds for ARM64 (branch claude/apps-arm64-...).
- **STOP 0x4E (0x99, 0, 1, 0) at a Remote Desktop connection (the user's Pi 4, card13, 2026-12-14).**
  Seen again in QEMU `virt` (there STOP 0xA in MiDereferenceSessionFinal, the same thing: the PFN
  database begins at KSEG0 and frame 0 has no entry mapped): a connection makes a session and its end
  frees the session's page table pages, the page above the page directory among them, which it takes
  from the PFN entry of the page directory; mm\session.c left that entry without a parent on every
  processor but IA64 ("the top level parent page ... belongs to SMSS", which is true of the page above
  that one). With four levels the page is the session's own: the page directory is initialized with it
  on ARM64 now (and AMD64). Session 0 never ends, so nothing showed until a second session did. With
  the kernel linked again QEMU's guest survives connections: X.224 requests are answered and FreeRDP
  gets through the negotiation. **Remote Desktop itself does not work yet on ARM64**: FreeRDP is
  disconnected as the session starts ("Network disconnect!"), nothing in the event logs but 1006 for
  my half connections. Not looked into: what the 32-bit port needed for sessions beyond this (GAPS
  "Remote Desktop": session space for each process, the hand-over to the console) has no ARM64 check.
  Test: tools/a64txt disk with fDenyTSConnections 0 in its hive and hostfwd 13389, the client in the
  container pixp-rdptest (Xvfb, xfreerdp /sec:rdp).
- **Remote Desktop on ARM64, in QEMU (2026-12-14, kernel with the session fix).** A logon with vintrdp
  and the test account reaches the desktop and stays (96 s watched); the console goes to the Welcome
  screen with the account "Logged on", as XP does. What is wrong: **drawing after the first picture**.
  The desktop arrives whole; what is drawn later does not: Start pressed and the Run dialog opened
  through the session leave the task bar gone, the Start button discoloured and an empty beige
  rectangle where the menu or the dialog is. rdesktop showed the same kind of gaps at the logon dialog,
  so it is the server (rdpdd.dll's orders, or what win32k hands it) and not the client. Not looked into.
  Other findings: FreeRDP 2 refuses XP's device channel ("CapabilityLength expected 36, got 32": the
  client's strictness, the structure is packed and the same on both ports); with a wrong password the
  session ends after some 40 s and TermDD logs event 50 (not followed up: with the right password it
  stays). Test: the password set by a one-time script on the disk (typing it into Run did not take),
  the container pixp-rdptest-u with vt.sh, xdotool for input.
- **Add or Remove Programs did not open on ARM64 (the user, 2026-12-14, wanting the FTP server of IIS)**:
  xpsp1res.dll was not in the ARM64 build. Its component was compiled and never linked: the rule of
  make-xplib.sh that leaves an image "of no source of its own" unlinked (made for sapi\include, whose
  SOURCES are all interfaces) also took an image with no SOURCES at all. The rule now wants at least one
  interface. Checked in QEMU (the DLL copied to the installed disk): Add or Remove Programs opens, the
  Windows Components wizard lists IIS, the FTP service installs to "successfully completed", msftpsvc and
  iisadmin run, port 21 listens and answers "220 Microsoft FTP Service". For an installed Pi:
  pi4-test/pixp64-pi4-fix2.zip (the DLL and a script).
  The anonymous logon: see "FTP on ARM64" of 2026-12-14 below.
- **Remote Desktop drawing on ARM64: fixed (2026-12-14).** The solid fills (OpaqueRect, PatBlt and their
  multi-clip forms) went out with x = 0 and y rounded down to 256 or 512: a traced client showed it.
  rdpdd's noeint.c has `*pFieldFlags |= OEDirectEncodeRect(..., &pBuffer, ...)` with pFieldFlags a
  32-bit unaligned pointer at the flag byte, so the word covers the next three bytes, which the call
  writes (the coordinates, or the bounds). C leaves the order open; the ARM64 compiler reads the word
  before the call and stores it back after, zeros over the call's output. Four places now call first
  and OR after (ARCH-CASES: not a processor case, a compiler one). Checked in QEMU with a vintrdp
  built with nine-grid off: Start menu, Run, Add or Remove Programs, Explorer (with the client's
  redirected drive) all drawn right. Open: the notification area of the task bar was not drawn in
  the session after the restart (not looked into). With nine-grid on, vintrdp (the copy of 2026-11-25)
  still says "failed to decode a stream bitmap" / "short nine-grid bitmap": the server sends them
  compressed, 32 bpp, the width rounded up to 4 (8 for 5, 52 for 49), as noted for the 32-bit port:
  the client's decoding, not the port. The trace is VINTRDP_TRACE_ORDERS in pixp-build/rdptest/vt-src
  (the private copy; vt-target2 nine-grid off, vt-target3 on).
- **FTP on ARM64, what was wrong (2026-12-14); none of it is the processor's.**
  - *The service was down after every restart*: hivesys.inx still made the service keys of IISADMIN and
    MSFTPSVC (from the time before iis.dll was built), started on demand. iis.dll found the services
    there, set only their dependencies and never its SERVICE_AUTO_START. The two keys are gone from the
    hive source (their Parameters and event sources stay). Checked on the installed guest by removing
    and adding IIS (sysocmgr /u): both services come out AUTO_START and run after a restart. *A card
    built before this needs the next build; not rebuilt for the 32-bit port.*
  - *The service hung at the first logged command (USER, then PASS never answered; stopping it hung
    too)*: one thread of inetinfo looped in ReadFile with STATUS_END_OF_FILE, under
    USER_DATA::WriteLogRecord. ILOG_FILE::PositionToEOF (infocomm\log\plugin\ilogfile.cxx) looks for the
    last zero byte of a log that was not closed, by halving; its bounds are unsigned, and with a zero
    at offset 0 (a log made and never written: the machine was switched off) lHigh becomes 0 - 1 and
    the search never ends. That is XP's own code and would do the same on x86; here every test ends
    with the emulator killed, and a Pi gets its plug pulled. The search now ends at offset 0
    (ported overlay, iislog51.dll). Checked with the zero-filled log left in place: anonymous "230",
    Administrator "230", from the host through a forwarded port (tmp/a64txt/qemu.cmd forwards 12121 to
    21; the guest's own ftp.exe stalls at "Password:" in a script when the server does not answer).
    How it was found: the thread list of the process from the kernel debugger (KPROCESS+0x80,
    KTHREAD list entry +0x310, state 2 = running), the processor's registers, the stack read through
    the monitor's gva2gpa and xp.
  - *The "530" of the first test* (right after the first install, no restart; event 100, 0x52E) did
    not come back after a second remove and add, where the account already existed: not explained.
    To be looked at on the next fresh install.
  - cscript.exe/wscript.exe are not built on either port (adsutil.vbs cannot run).
- **card14 for the Pi 4 (ARM64), 2026-12-14** (`pixp-build/pixp64-pi4-setup-card14.img.xz`, 274 MB; SHA-256
  ae22e706da175d8acdc78ef76b78a3b0b1f38075a2eb8753eb311b23adf5c4b1). What is new against card13: the kernel
  with the session fix (STOP 0x4E at a Remote Desktop connection), RDPDD.dll (fills), xpsp1res.dll (Add or
  Remove Programs; mkdisk.sh names it, the source of the kernel test never had it), the IIS services made by
  iis.dll, iislog51.dll (the end of a log), and **the programs beside Windows built for ARM64** (APPS64.md:
  \NT4APPS and \PIXPPORTS at the root of the card from BigDisk/pixp-apps64/disk, EXTRA64=; 47 shortcuts in
  PiNT Apps, PiNT Games and PiXP Games by pintapps.inf, as on the 32-bit card).
  **The card is sized to what is on it** (the user: "right-size it, leave an extra 100-200mb"):
  A64TXT_MB=fit / PI4_CARD_MB=fit (the default of mksetupcard.sh), 762 MB of files, a partition of 939 MB,
  179 MB free; the image is 941 MB.
  Checked: one full unattended install of the same source in the standard virtual machine (text setup, the
  graphical part 2193 s, the desktop); the three groups in All Programs, 7-Zip File Manager started from
  its shortcut; Add or Remove Programs opens; the first installation of the FTP service (sysocmgr /u) gives
  both services AUTO_START and running, and an anonymous logon "230" at once, with no restart (the "530" of
  the first test does not come with this build); the adapter has its address and the gateway answers.
  The card itself: "Welcome to Setup" in QEMU's Pi 4 with the card on the EMMC2 and a USB 3 keyboard.
  Not checked: the programs one by one (the apps session's list says none was run before; one runs),
  the Start menu groups with Windows on a second partition (the drive search of pintapps.inf, as the
  32-bit card has it), a board.


## ARM64 after card14: more boards, Sysprep, the first pieces of the plan (2026-12-15; PLAN-ARM64.md)

- **Raspberry Pi 3A+, 3B, 3B+ and Zero 2 W (BCM2837) on ARM64: in QEMU only.** The firmware needed nothing.
  The HAL knows the board by its Cortex-A53 and drives the BCM2835 controller and the cores' own blocks
  (`hal\halarm64\halbcm.c`, from the 32-bit HAL's sysint.c): the sources of the controller are vectors 0-63,
  as the firmware numbers them in the configuration tree; a processor's mailbox 0 (the interprocessor
  interrupt) is 64 and its virtual timer (the clock of every processor) 65. Shown in `raspi3b` and `raspi3ap`
  (`PI4_MACHINE=raspi3b tools/pi4/run.sh`): text setup to the partition list with a USB keyboard on the older
  controller, the SD card on the SDHOST, and a system installed in `virt` to the desktop on four processors
  with 512 MB. Not shown: a whole installation on these machines, the pointer, a restart or shutdown (the
  watchdog's address is the BCM2837's now, not run), sound, the wireless adapter, the 3B's Ethernet behind
  USB, and any board. The card has `bootcode.bin`, `start.elf` and `fixup.dat`; **the device trees of these
  boards are not in `sdcard/firmware`** (a Pi 4 did not start a 64-bit kernel without its tree).
- **The processor clock.** Neither the firmware nor a HAL ever asked the VideoCore for more than the rate it
  starts the cores at. `arcfw` asks for the highest now and prints both rates (mailbox.c,
  MailboxSetArmClockMaximum; shared with the 32-bit firmware, which is not rebuilt). QEMU answers 700 MHz for
  both: what a board says is not known, and so whether this is why the Pi 4 felt slow.
- **Sysprep.** `sysprep.exe` and `setupcl.exe` build for ARM64 (`base\ntsetup\opktools`); the call of
  `CleanDRM` is left out on ARM (cleandrm.lib is an x86 library without source for the licenses of Windows
  Media Player). `sysprep -reseal -mini` ran in QEMU, shut down, and the next start showed the first page of
  mini-setup. It showed "Your grace period limit has been reached and will not be reset" on the way:
  SetupOobeBnk of syssetup loads licdll.dll, which the port does not have; it returns success on ARM now
  (source; built 2026-12-15, not run again). Not done: mini-setup to its end, an answer file, `factory.exe`
  (pid.c wants licdll.h), the tools on the card, and the check that a prepared image holds no product key.
- **`compmgmt.msc`** opens on the card14 build in QEMU; "created by another version of MMC" (the user's
  board, card11) is not reproduced. That message is MMC's for any console file it cannot load.
- **The Japanese IME does not link for ARM64 yet.** mzimeja is compiled against the compiler's own C++
  run-time, statically, and the Windows SDK the build has holds that run-time (ucrt) for 32-bit ARM only.
  `build/make-mzimeja.sh` and `make-ffmpeglib.sh` used the 32-bit compiler in the ARM64 mirror (they did not
  take msvc.sh's tools); they do now. FFmpeg's library is built for ARM64.
- **`ssflwbox.scr` on ARM64 was the Direct3D program of the same name** (six names of d3dx8 unresolved),
  built over the OpenGL one a minute later on 2026-12-10; the OpenGL one is what the 32-bit port ships.
- **`spcmdcon.sys`** (the Recovery Console) builds for ARM64; not in text setup's lists yet, not run.
- **`dynamic_cast` on ARM64 went wrong for a class with a construction displacement (found with ScummVM,
  2026-12-15).** `FindCompleteObject` (crtw32\eh\rtti.cpp, in msvcrt.dll and the static libraries) read the
  displacement the compiler puts before a virtual base (vtordisp) as a ptrdiff_t; it is an int on every
  machine, and on a 64-bit one the upper half came from the pointer after it. The cast then read through a
  wild address and threw "Access violation - no RTTI data!", which nothing catches: "This application has
  requested the Runtime to terminate it in an unusual way." It reads an int now. `rttitest`
  (pixp-apps64/src/rttitest) has the case; with the new msvcrt.dll it passes and ScummVM shows its launcher
  in QEMU. XP's own sum of the displacement (added, where later run-times subtract it) is left as it is:
  it is zero outside a constructor or destructor, and the sign was not checked against anything.
- **The Japanese IME, the MPEG codecs and the Flower Box screen saver build for ARM64** (mzimeja with the
  SDK's static run-time for ARM64, build/get-ucrt-arm64.sh; the compiler's libraries for ARM64 have no
  oldnames.lib, and the IME needs none of its names). None is on a card or has run.
- **A container of the programs build (tools/apps64/a64.sh) has been running since 2026-12-14**; it was
  not started in this session's work of 2026-12-15 and is left alone. Scripts that wait for "no container"
  wait for ever while it is there.
- **Remote Desktop, the two reports from the user's Pi 4 (2026-12-15): not reproduced in QEMU.** The console at
  640 by 480 after a connection: tried on the 32-bit system (raspi3b) and on the ARM64 system with bcmvideo
  (raspi3b, with a USB network adapter, which bcmeth drives on ARM64 too), console logged on, a session of
  another size taking it over, then a logon at the console: the console keeps its mode throughout. The drop
  after about 90 seconds without input ("only once"): mstsc of the 32-bit port stayed connected to the ARM64
  guest for four minutes idle. Both are left for the board (`pi4-test/diag/rdpdiag.cmd`). The rig for this:
  `scratch/a64/a32.sh` (the 32-bit system as a client or server), `rdptest/seq1.sh` (commands through the Run
  dialog of a session), `scratch/a64/ktype.pl` (a string as the monitor's key names).
- **A display size the firmware reported once stays the default.** bcmvideo writes the firmware's mode as the
  default where the stored settings are not whole; a system first started on a 640 by 480 frame buffer
  (QEMU without a size) keeps 640 by 480 on a larger monitor until Display Properties changes it. By design
  (a choice is kept), but a card moved from a small monitor to a large one shows it.
- **card15 (2026-12-15)**: `pixp-build/pixp64-pi4-setup-card15.img.xz`, 951 MB as a card. Over card14: the
  HAL for the BCM2837 boards with their GPU firmware and device trees, the firmware's clock request, the
  run-time's dynamic_cast, syssetup's rearm, mpgcodec.ax, spcmdcon.sys, the OpenGL ssflwbox.scr, the Japanese
  IME with its dictionaries and an intl.inf that names it (tools/xpintl.pl, 80 names without source taken out,
  as on the 32-bit card), and Sysprep in SUPPORT\TOOLS\SYSPREP. Shown: "Welcome to Setup" on QEMU's Pi 3B
  (SDHOST) and Pi 4 (EMMC2). Not shown: an installation from this card on any machine; the pieces were
  tried one by one on an installed disk, the IME, the codecs, the screen saver and the Recovery Console not
  at all.
- **The Extended view of the Services console was empty on both ports (the user, 2026-12-15, who suspected
  MDAC; it uses none).** The view is a page of mmcndmgr.dll (nodemgr\viewext\views.htm) run by MSHTML with the
  script engine of the port, Wine's jscript. Three things, found with MMC's stderr (`cmd /c mmc ... 2> file`
  shows the errors of the Wine modules) and a probe page run by mshta:
  - `stdole2.tlb` and `stdole32.tlb` were on no card: 74 failed loads to open the console. In the ARM64 setup
    source now (tools/a64txt/mkdisk.sh, from the CD's files); **not in the 32-bit card's yet**.
  - `function document.onselectstart() { }`: JScript's declaration of a function as a member of an object.
    Wine's grammar has `function a::b()` only; the page's whole script block was a syntax error, silently.
    Added (parser.y, compile.c, engine.c: the function is put as that member when the code is entered) and
    the vendored parsers regenerated (third_party/wine/gen/mod and mod64; the build does not run bison on
    vendored sources, which cost one wrong test).
  - SCRIPTPROC_ISEXPRESSION of ParseProcedureText was ignored; the procedure returns the expression now.
  With these the view lists the services, follows the selection, shows the description and the links
  (QEMU, ARM64). **Open:** the header of the page is drawn some 190 pixels high: the `expression()` values
  of its style sheet are not applied, for a reason not found (the third change did not do it).
- **What a script cannot create (probe of 2026-12-15, ARM64):** `Scripting.FileSystemObject` and
  `WScript.Shell` (scrrun.dll and wshom.ocx are not built: no source but Wine's), `ADODB.Connection` (no
  MDAC), `InternetExplorer.Application` and `MMC20.Application` (local servers, not looked at);
  `Shell.Application` works but its `Windows()` faults with c0000005. `Msxml2.DOMDocument`,
  `Microsoft.XMLDOM` and `WbemScripting.SWbemLocator` are created.
- **card15 on the user's boards (2026-12-15).** The Pi 4 installs; the VideoCore had started its cores at
  600 MHz of 1500 (the firmware's new request is what raised it: every card before ran at 600 MHz). No sound
  on the Pi 4, no USB keyboard on the Pi 3B and the Zero 2 W: bcmsound and bcmusb (the BCM2835's USB
  controller) gave their devices the physical address of their DMA buffers, where the VideoCore's bus wants
  its uncached alias (0xC0000000); the 32-bit HAL adds it for every such device, the ARM64 HAL for none, and
  an emulator has all aliases alike. Added in the two drivers under `_ARM64_` (bcmemmc had it); adding it in
  the HAL stopped the SD miniport (bug check 0x2E in ScsiPortMoveMemory, QEMU's Pi 3B, not understood).
  **Not confirmed on a board**: `pi4-test/pixp64-pi4-fix3.zip`. The floppy disk controller Device Manager
  shows is the firmware mapper's reading of the loader's `DiskController` entry: open.
- **Boards with fix 3 (the user, 2026-12-15):** the Pi Zero 2 W, 3A+ and 3B have keyboard and sound; their
  cores run at 1000, 1400 and 1200 MHz after the firmware's request. **The Pi 4 plays nothing over HDMI.**
- **No floppy disk controller on the ARM ports**: the firmware mapper (io\pnpmgr\mapper.c) gives a
  `DiskController` of the configuration tree no device ID there. Shown in QEMU's virt machine (devcon lists
  none after the change). The kernels are relinked; on no card yet. The 32-bit kernel is not rebuilt.
- **Notepad++ (ARM64) ends with an access violation as it starts**, without a message; open.
- **Programs with an x86 manifest**: build/get-apps.sh arm64 rewrites the manifests of the sources (arm64 for
  the program, any architecture for what it depends on). FileZilla and CoolPlayer start with it. A program
  from elsewhere, compiled for ARM64 with such a manifest, still fails: by design of side by side.

## No crash record on either port: Dr. Watson is not on the card (2026-12-18)

- **drwtsn32.exe is built but left off both cards**: it links with `DebugCreate` unresolved (dbgeng.dll is not
  built for either port; see dbghelp above), and the card leaves out images with unresolved names. dwwin.exe
  is not built either. So a program that faults leaves no Dr. Watson log and no dump; Winlogon's event 1002
  ("The shell stopped unexpectedly") was the only trace of an Explorer fault on card 27. For x86 programs
  under WOW64, AeDebug in Wow6432Node names `drwtsn32` too, which resolves to the x86 copy in SysWOW64 (with
  the CD's x86 dbgeng.dll); whether it can attach to a WOW64 process is not verified, and an x86 Notepad that
  vanished on File > Open on card 27 left no log. What would close it: dbgeng.dll for the port (XP's `sdktools\debuggers\ntsd64`,
  which has machine code for x86, IA64 and AMD64 only: an ARM and ARM64 machine, disassembler and stack walk
  are to be written). Until then, faults are caught with gdb on the emulator (clanker/docs/debugging.md).

## ARM64: the x86 side measured against XP x64 (2026-12-18)

Compared with an installed XP x64 (BigDisk winxp-x64, read with rb-cli; it is built from Server 2003 SP1, so
files newer than XP SP1 are not counted as missing). Fixed for card 28:
- **x86 DLLs registered**: build/make-xptxtsetup.sh runs XP's wowlist (x86, built in the x86 mirror, on the host's
  Wine with the CD's x86 setupapi.dll) as setupinfs\makefile.inc does on WIN64, and syssetup.inf gets 250 x86
  registrations; setupapi makes them through SysWOW64\wowreg32.exe, now built and shipped. Before, the 32-bit
  view had 183 classes against 2,319 on XP x64 (x86 file dialogs without "My Documents"). All of them run in
  RegistrationPhase2, after the component arm32 has put the x86 files in place.
- **SysWOW64\wbem**: the x86 WMI client files where XP x64 has them, and their 7 registrations (wowlist -as of
  wbemoc.inf). a32setup.exe now keeps the directories of the cabinet.
- **Code page and locale tables** (*.nls, *.uce of the CD) in SysWOW64.
Still not done: the other subdirectories XP x64 has in SysWOW64 (usmt, com\comexp.msc, ias\*.mdb, the ime
dictionaries, inetsrv\iisadmpwd, drivers\hfile.txt, the empty language and mui directories); the x86 copies of the
other component INFs' files (wowlist -as of intl, accessor, communic, games, apcompat, vgx, icwnt5 ...); and the
x86 registrations they carry. Not registered for x86 on purpose: ntvdm64.dll (16-bit, skipped), msjetoledb40.dll
(MDAC, deferred), mpgcodec.ax (not on the x86 CD). The x86 copies of the console tools XP x64 has
(schtasks, systeminfo, driverquery, gpresult, eventcreate ...) are not on the x86 CD the card is made from.

## ARM64: Help and Support closed without a window (2026-12-18, fixed 2026-12-19)

Traced with gdb on the card 29 rig (scratchpad ftrace.py: entries and returns of HelpCtr, pchshell/Mars, mshtml and
oleaut32). HelpCtr starts, the service is running, the critical hcp:// files are there, Mars creates its window
and panels; then OnHostNotify(MARSHOST_ON_WIN_READY) fails and Mars destroys the window, and HelpCtr exits with
code 0 and no message (RunUI's error is not reported).
- Fixed: the first page missed HelpHost::Main::WaitUntilLoaded's 5 seconds, because mshtml registered MSHTML.TLB
  at every download thread (64-bit only code; commit 480d8798). Every wait now succeeds.
- Fixed: ChangeContext(HSCCONTEXT_STARTUP) -> CallFunctionOnPanel(NAVBAR, "onClick_ChangeView") returned
  DISP_E_MEMBERNOTFOUND. The function ran; its first line, pchealth.UI_NavBar, failed: get_UI_Panel's
  INTERNETSECURITY__CHECK_SYSTEM refused, because SetTLSAndInvoke could not learn the calling page.
  It asks the caller's IServiceProvider (JScript's, passed through mshtml's InvokeEx) for
  SID_SContainerDispatch; Wine's JSCaller_QueryService answered only three services of its own.
  It now hands the rest to the script site, as Microsoft's JScript does (third_party/wine/dlls/jscript/jsutils.c).
  Both ports use that JScript. Verified on card 29 from the Start menu: the window is up within 60 s.
- Fixed 2026-12-19: the "Pick a Help topic" column was empty. HomePage__DESKTOP.htm fills it in
  "function window::onload()". Wine's JScript bound such a function only through IBindEventHandler, which
  XP's MSHTML does not have. The failed binding then aborted the whole script block.
  It now binds through the object's default source interface and connection point, as Microsoft's JScript does
  (engine.c bind_event_cp; sinks unadvised when the script is reset); a binding it cannot make is
  logged and no longer an error. Compared with XP x64: its help data (database, package store,
  hcupdate.log) has the same shape as card 29's, with no errors in either log.
Also seen: rb-cli wrote a 659-byte file onto the NTFS volume that Windows (and rb-cli) could not read ("corrupt
and unreadable, run Chkdsk"); files of 167 and 421 bytes and of 4 KB and more were fine. To be reported to rb-cli;
pad small test files to more than 4 KB meanwhile.
Resolved 2026-12-19: rb-cli rebuilt from rusty-backup main (full NTFS support); a 659-byte and a 300-byte file
written to an installed volume read back identical and its fsck passes. The padding is no longer needed.

## ARM64: Office 2003 setup (2026-12-19, open)

Office Professional Enterprise 2003 from its ISO (mounted with WinCDEmu, card 29): SETUP.EXE runs, starts the x86
msiexec, and stops with "The Windows Installer Service could not be accessed" (exit 1601). Verbose logs:
- x86 msiexec (SysWOW64): `Failed to connect to server. Error: 0x800706BA` (RPC server unavailable), with or without
  the MSIServer service running. COM activation itself is not the failure (the service starts when the native client
  asks); the x86 client does not get through to the 64-bit server's endpoint. WOW64's thunking of local RPC/LPC is
  the place to look.
- native msiexec: the service starts and runs the install, which fails in the custom action SetOfficeProps with
  Error 1719. Office's custom actions are x86 DLLs, run in an x86 process that calls back to the 64-bit service:
  the same failure.
- x86 cscript.exe (SysWOW64, XP SP1's) exits without any output, before the first line of its script; 64-bit cscript
  runs the same script, WMI included. To be traced.
Fixed on the way: the COM+ Event System (event 4609 / 7023 error 193) and the services the x86 registrations took
over (36c23283, c428d7f6; scripts/runtime/pixp-fix-wow64-services.cmd repairs cards 28-30).

Update, same day: fixed on the way to the product key page.
- x86 programs reach 64-bit COM servers: SysWOW64\rpcrt4.dll is now XP's WOW6432 build (37a2032a).
- msi treats an Intel package as x86, as XP's 64-bit Installer does (0b52d363). Before, every install failed at its
  first script operation with 1711. Office 2003 Web Components (native msiexec) and Office XP Web Components
  (x86 msiexec) now install from the Office ISO.
- Office 2003 setup accepts the product key (on the second try: the rig's keyboard path dropped the first keystroke),
  then shows "the installation source has been corrupted". Its log: ValidatePID passes (PIDRET 0), SKURED fails
  (SkuredFailed 1). SKURED is SetSKUProp of the package's CADLL (x86, Office 11.0.5606): it reads skured.xml and
  checks the XML's signature with its own code on CryptoAPI (LicCryptCreateHash, LicCryptDecryptSignedData).
  The same ISO and key pass on XP x64 (Microsoft's WOW64), and the ISO on the card is identical to the NAS copy.
  So the x86 XML or crypto path under the port's WOW64 fails; to be traced.
- x86 cscript runs now, and says "There is no script engine for file extension .vbs": the x86 view lacks the .vbs
  file type registration.
- Traced further (2026-12-19): SKURED runs in the x86 msiexec client, writes nothing to the verbose log, and uses
  COM (CLSIDFromProgID, CoCreateInstance: MSXML for skured.xml). The 32-bit view of HKCR on card 29 holds 512 of the
  2182 x86 COM classes XP x64 has (1718 missing; 867 of them have a 64-bit class of the same CLSID), and lacks the
  file types and ProgIDs x86 programs look up (`.vbs` → VBSFile → VBScript: x86 cscript "no script engine").
  An x86 registration made by hand (SysWOW64\regsvr32 vbscript.dll) lands and survives two restarts.
  Causes found in XP SP1's WOW64 registry (the IA64 design the port has):
  HKCR is redirected as a whole for 32-bit programs, and only the reflector copies keys across. The reflector is
  off during setup, so setup-time registrations of file types and ProgIDs never reach the 32-bit view.
  The check that keeps classes with an InprocServer32 out of reflection is commented out in wowhndl.c, so a later
  64-bit registration of a class overwrites or deletes the x86 one.
  XP x64 (Server 2003 SP1's WOW64) shares file types and ProgIDs between the views, and does not reflect in-process
  classes. To decide: make the port's WOW64 registry behave as XP x64's, or keep XP SP1's and patch both holes.
- Correction, same day (two installs of card 31 in the rig, the second with the software hive kept after each phase,
  `PIINST_KEEP=1`): the 32-bit view held 1473 x86 classes after GUI setup and still 1473 at the desktop of the
  install that showed no "Registry Recovery" notice, against 506 in the install that did show it. The x86
  registrations are not deleted by the reflector: the recovery at the first boot rolls the software hive back from
  its log to a state before the late x86 registrations of GUI setup. Cards 26 and 29 showed the notice too.
  The defect to fix is the hive left mid-write at the end of GUI setup (seen on the board as well).
  **Found 2026-12-22 (c1c462e4):** not a hive left mid-write. XP SP1's 64-bit `sysptes.c` kept the TB flush
  time stamp of freed system PTEs in a signed 16-bit field (Server 2003 has it unsigned): after 32768 flushes of
  the whole translation buffer, system PTEs were given out again without a flush for half of the time, and a
  driver's mapping of a transfer read or wrote the pages of an earlier one. In QEMU's Pi 5 machine (512 MB)
  the SOFTWARE hive that GUI setup saves had pages holding copies of other pages (`scratch/pi5/hivechk.py`
  walks a hive file and says so), csrss exited with c0000034 at the next boot and the screen stayed black.
  Fixed in both ARM64 kernels; whether the Pi 4 notice is gone is to be seen on the next installs there. It happens in
  some installs, not all, and the header check of piinst.sh found every hive clean after phase 2 of the first
  install. The rest of the gap to XP x64 (1473 against 2319 classes) is to be listed per DLL; much of it is left-out
  components (Media Player, COM+ catalog).
- **ARM64 memory (2026-12-22).** Two things. (1) *The kernel took 256 MB for page tables it never used*, on
  every ARM64 machine of 496 MB or more: XP SP1's sizing of nonpaged pool (`mm\arm64\initarm64.c`, from
  the AMD64 file) has a second formula for such machines that raises the maximum to 128 GB where it is
  *below* that, and the page tables of the whole range are made at boot. Server 2003 has one formula; the
  port has it now (and the Pi 5's limit by processor model at that place is gone). QEMU's Pi 4 (1 GB) at the
  desktop, Task Manager: 267,972 K available and a commit limit of 1,127,416 K before, 523,720 K and
  1,389,300 K after. (2) *A Pi 5 gave Windows 512 MB*: its firmware took the VideoCore's answer, at most
  512 MB, and mapped one gigabyte. It reads the `/memory` node of the boot firmware's device tree now
  (`arcfw/arm/jxmemory.c`) and maps 4 GB (the loader allocates below 4 GB, from the top). QEMU's Pi 5 with
  8 GB: 2,095,122 pages, desktop. Common buffers stay in the first gigabyte (the HAL, as before). *Not
  tried*: a board; memory above 4 GB under load (the emulated Pi 5 has no keyboard to start anything
  with); a Pi 5 of 16 GB. *Still open*: a Pi 4 of 2 GB or more gets the first gigabyte only.
  The update for an installed system: `tools/pi5upd` (kernel, HAL, firmware, their catalog; run in QEMU's
  Pi 4, then booted on the Pi 5 machine). The Pi 5 also keeps the kernel's "safe to turn off" screen now
  (`halmisc.c`; not tried, for the same lack of a keyboard).
- **Pi 5 Ethernet (2026-12-22).** `drivers/bcmeth/gem.c`: the Cadence GEM of the RP1 with the BCM54213PE,
  beside the Pi 4's GENET in bcmeth.sys; the firmware releases the PHY's reset (RP1 GPIO 32) and describes
  the controller as `RP1-GEM` (raspinet.inf: `ARC\RP1-GEM`), with the station address of the VideoCore or of
  the device tree. In the Pi 5 emulator with the RP1 model of `build/qemu/rpi5`: installed by Plug and Play
  after the update, DHCP lease, ping, DNS, time. *Interrupt* (later that day): the firmware gives the RP1's MSI-X
  vector 6 the MIP's address (an inbound window of the root complex leads there) and the MIP raises GIC
  interrupt 166, an edge; the miniport enables the vector and acknowledges it after each pass (the RP1
  sends no second message before that). A ping of the gateway: 9 to 12 ms polled, under 1 ms with the
  interrupt. The timer of 10 ms stays, and re-arms the vector when a tick saw no interrupt. Three things
  cost a run each: the wrapper maps nothing outside the device's resources (the vector page is inside the
  node's registers now); the mode of the interrupt comes from the firmware's descriptor (latched), not
  from what the miniport asks; and `make-arcfw64.sh` run by itself builds the mirror as it is (`lib.sh`
  syncs it). Reading a GIC register through QEMU's monitor (`xp`) ends that QEMU. *Not tried*: a board (the
  emulator's PHY is not the Broadcom one: the RGMII delays and the lamps are written for that only; the
  PHY reset pin; the clock change with the speed, which the RP1 is said to do by itself); 10 and 100 Mbit;
  throughput; the interrupt on a board. *A fresh install* (two on 2026-12-22, the emulated Pi 5 with the RP1
  model): the first left the adapter without a driver, the card had raspinet.inf from `obj/xp/setup` as
  `make-xptxtsetup.sh` last made it, before the new device name; made again, the second installed the
  adapter in GUI setup (20 minutes, hives clean both times) with sound and wireless devices installed too.
- **On the user's Pi 5 (8 GB, revision d04170), 2026-12-22, installed from card42's files:** the system
  installed and boots; Task Manager shows 8,372,292 K of physical memory; the wireless adapter joined the
  user's network and the Internet works over it (with no network in config.txt it shows the yellow mark,
  as on every board); Ethernet got an address (later that day; no ping time yet, so the interrupt is not
  shown); sound plays over HDMI but "really choppy" (SOUND.LOG asked for); the fan runs with the firmware
  of that day.
- **Explorer ended when a disc arrived (the user's Pi 5, 2026-12-22: the Office 2003 image mounted with
  WinCDEmu).** The shell gives the hardware detection service (shsvcs) the routine the service queues as an
  APC to Explorer's thread, `CMountPoint::_EventAPCProc`, as a `ULONG_PTR` of `IHardwareDevices::Advise`. A
  `ULONG_PTR` (`__int3264`) is 32 bits on the wire of the stubs the port has (NDR, not NDR64), and the port's
  native DLLs are above 4 GB: the service queued 0x6964dbc8 for 0x16964dbc8 and Explorer jumped there on the
  first disc with something to announce. The parameter is an `unsigned hyper` now (shpriv.idl; shell32,
  shsvcs and actxprxy.dll, which has the proxy and stub, rebuilt). Emulated Pi 5: the image mounts, Explorer
  stays, Office setup starts by itself. *Open, and wider than this*: every interface that carries an address
  or a handle above 4 GB as `__int3264` between two native processes is cut the same way; they were not
  looked for. (Found with `scratch/pi5/ex5.py`: gdb at KiDispatchException, the modules of the process.)
- **Pi 5 HDMI sound on the board (2026-12-22): choppy on one start, none on the next.** SOUND.LOG of the
  second: the core in HDMI mode with packets (scheduler 000CB00B, packet RAM 00010014), but the firmware's
  "pixel BVB" clock 0 Hz, and the driver gives HDMI up without a pixel clock. That clock is not the pixel
  clock on a BCM2712 (my reading: a bus clock in steps, 150 MHz for a 148.5 MHz mode, which would make the
  clock recovery 1 % wrong: the choppy start). The driver now takes the rate from the totals of the mode
  the core is in, believing a firmware rate only where it gives them a usual refresh rate, else 60 Hz.
  Not heard yet. The firmware answers the DMA channel mask with 0 there (channel 10 is taken anyway).
  **On the board with this (the user, later that day): "sound is working again".** The fan by the PWM: "is
  quiet". The disc image mounted with WinCDEmu: autorun, no Explorer crash.
  *Also from the user, older and maybe on the 32-bit port too*: sound about a second late in every game.
  Measured in the emulator (`sndtest lat`: buffers written two at a time as games write them): the wave
  output keeps nothing back, a program is 0 ms ahead of the sound at 22050 and 44100 Hz, and the position
  follows the clock. DirectSound on this driver is emulated (over waveOut; `sndtest ds`: a 2 second buffer
  takes 2410 ms to end), and SDL 1.2 as built takes DirectSound first: the delay is above the driver, in
  that emulation and what a game's library queues into it. Not fixed. To try: `SDL_AUDIODRIVER=waveout`
  for the SDL games; the cure for all of them is a WDM miniport for the Pi's audio (DirectSound then
  streams in the kernel, as it does on the AC97 of QEMU).
- **How late the sound is, on the user's Pi 5 over HDMI (2026-12-22).** `sndtest lat` there: the wave output
  takes sound in real time (a program at most 4 ms ahead, at 11025, 22050 and 44100 Hz). `sndtest sync`
  filmed by the user (a beep put into a running stream at the moment a line is printed; 60 frames a
  second, the sound track against the frames): the line appears at 3.25 to 3.30 s and the beep starts at
  3.56 s, and so for the others (2.5 s apart); with the device opened for each beep, line at about 18.9 s,
  beep at 19.24 s. About 0.3 s either way, nothing more for a cold start, no beep cut short. Of that the
  test's two buffers and the driver's ring and buffer are about 0.08 s; the rest is behind the driver (the
  HDMI path or the display; not told apart). DirectSound, emulated on this driver, adds about 0.5 s (a 2 s
  buffer ends after 2.5 s): what a game on DirectSound has, about 0.8 s, is the "second" the user hears.
  Open: the emulation (a WDM miniport would end it), and the 0.2 s behind the driver.
- **VMware Fusion on Apple silicon (the user's try, card29, 2026-12-19; work of 2026-12-22).** Its log: with
  the disk on NVMe the firmware starts the loader ("About to do EFI boot: EFI VMware Virtual NVME Namespace",
  "Firmware has transitioned to runtime") and the screen stays black; on SATA or SCSI the firmware finds no
  media. Its machine: a GIC of version 3, NVMe, xHCI (and UHCI, EHCI), an e1000e, HD Audio, SVGA, no serial
  port unless one is added, 512 MB as the user set it. What the HAL had against it: a PCI bus only on a
  machine of its table (QEMU's "BOCHS "), and the redistributors of the GIC only as a range of the MADT.
  Done in the HAL (halacpi.c, halpci.c), for any machine with ACPI tables and no table entry:
  - the redistributors from the processors' entries of the MADT where it has no range of them;
  - the windows of the root bus: what holds the memory the firmware gave the devices (base registers and
    bridge windows, below 4 GB and above: a second memory resource of the root), widened to the address
    space descriptors of the DSDT that hold it; the I/O space from the DSDT's descriptor with a translation;
  - the routing of the pins from the DSDT without an interpreter: the _PRT with the most entries, as a
    package or a variable package written out, interrupts in it or by link devices whose _CRS or _PRS is
    written out. A _PRT that is computed is not read: no interrupts then.
  - Text setup had no keyboard on a machine whose keyboard is on an xHCI (QEMU's qemu-xhci; VMware Fusion
    has its keyboard there): three causes, found in QEMU. (1) The HAL offered the keyboard and pointer
    devices on a Raspberry Pi alone, and text setup starts a keyboard driver for a device only: now
    offered where the PCI bus has an xHCI, with no component of the configuration tree behind them.
    (2) HalAssignSlotResources took a 64-bit range with a low half of zero (the firmware's first one, at
    0x80_0000_0000) for no memory. (3) The PCI driver turns the decodes of a device nothing claims off:
    not those of an xHCI now (ported/base/busdrv/pci/utils.c). F3 answers at "Welcome to Setup" from
    card43 on NVMe with 512 MB (scratch/vmw/run.sh, DISK=nvme USB=xhci).
  - The display: the HAL turns the memory of the PCI function on that holds the firmware's frame buffer
    (HalpPciKeepDisplay), and the PCI driver leaves a display controller that is not VGA on as it leaves
    VGA. Run nowhere: this firmware of QEMU has no frame buffer in a PCI range (no driver for the standard
    VGA: "Connect: PciRoot(0x0)/Pci(0x3,0x0): Not Found"; ramfb and VirtIO are not PCI memory). Why the
    screen stayed black in VMware with card29 is not known: the HAL of that card would have refused
    VMware's MADT if it has no range of redistributors, and would have had no PCI bus; neither was seen.
  - Text setup also starts with QEMU's `-cpu max` (features a Cortex-A72 has not), on NVMe, 512 MB.
  - Network: drivers/pixpe1k, an NDIS miniport of the port's own for the Intel 82574 (PCI 8086:10D3, the
    "e1000e" of VMware, QEMU and UTM): legacy descriptor rings, copied frames, the pin's interrupt, the
    address from the receive address register. On the card (layout lines, drivers/inf/arm64/pixpe1k.inf).
    Written for a virtual machine's adapter: no PHY handling, no offloads, no wake-up; not run on hardware.
  - Text setup stopped at "Setup cannot continue until it knows the type of your keyboard": it takes the
    type from a keyboard peripheral of the hardware description where no driver of XP's reports one. The
    EFI loader now puts a USB keyboard and a USB mouse into its tree on a machine whose firmware hands
    over none (boot/efi/arm64/fwtree.c), by the names the Pi's firmware uses.
  - **A whole install on that machine (2026-12-23, the first of the day's two):** card43's files, unattended
    but for the partition (unpartitioned space, quick NTFS), QEMU virt as "VMWARE" with a GIC of version 3,
    NVMe alone, qemu-xhci keyboard and tablet, e1000e, 1 GB: text setup, a restart, GUI setup, a restart,
    the desktop; "Intel 82574 Gigabit Ethernet" with 10.0.2.15 by DHCP and three pings answered. The image:
    BigDisk pixp-vm/vmw-inst.img.
  - For the user: BigDisk fusion-card43 (card43 as a 16 GB VMDK, README.txt with the serial port lines).
    card43 is the Pi card too (sha256 in pixp-build; delta against card42 beside it).
  - The HAL says on the serial port what it read (the GIC, the windows, the pins, a driver taking a
    device by the bus data) and writes the whole DSDT there in hexadecimal when it read no routing.
  Tried in QEMU's virt machine under another maker's name (`-M virt,gic-version=3,x-oem-id=VMWARE`,
  scratch/vmw/run.sh on the saved guest of 12-15): the HAL reports memory 10000000-3EFEFFFF, I/O at
  3EFF0000 and 128 pins (35 to 38 as the table entry has them), and the guest reaches the desktop on its
  LSI disk, with the mouse. Not run in VMware. Open there: VMware's own tables (never seen: the
  redistributor layout, how its _PRT is written), the display after the PCI driver has the SVGA device,
  no driver for the e1000e or for HD Audio, text setup on that machine.
- **The Pi's sound is the WDM driver on both ports, installed by setup (2026-12-25; cards 98 and 66).**
  bcmaudio.sys builds for 32-bit ARM as it is; `raspisnd.inf` is the WDM INF now (it gave the device no driver
  before), layout has the file, and the older driver stays on the system unused: service Bcmsound Start 4,
  no bcmsnd32.dll in Drivers32 (to go back: Start 2 and wave, midi, aux, mixer = bcmsnd32.dll, bcmaudio
  disabled). Fresh installs in the emulators (Pi 3 machine for 32-bit, Pi 5 for ARM64, silent output): no
  wizard, bcmaudio running, `sndtest ds` names "Raspberry Pi Audio", "emulated driver: no", 2 s in 2040 and
  2150 ms, `sndtest wave` passes on 32-bit. Not heard on a board in this form; on a Pi 2 and 3 the 32-bit
  driver has never run on hardware. The owner asked for the 32-bit port; ARM64 was changed with it so the
  two cards are alike.
- **WDM audio driver for the Pi (drivers/bcmaudio, 2026-12-22; ARM64 only so far).** bcmaudio.sys: an adapter
  driver of PortCls on ARC\AudioController, a WaveCyclic miniport (one render stream, 48 kHz 16-bit stereo,
  the stream itself the DMA channel: a pool buffer of 85 ms the engine reads) and a topology miniport (wave
  and master volume and mute, 0 to -48 dB, applied as the gains of the engine). The engine is output.c,
  hdmi.c and init.c of drivers/bcmsound built with BCMSOUND_WDM (no soundlib, no OPL3, no soundlib mixer).
  Installed by hand on an installed system: tools/piaudio (install.cmd: catalog, the older service disabled,
  wave9..mixer9 of Drivers32 removed, devcon update; remove.cmd goes back). In the emulated Pi 5 (silent
  output): "Driver is running", sysaudio, kmixer, wdmaud, swmidi and splitter install, DirectSound says
  "emulated driver: no" and a 2 s buffer ends after 2100 ms (2410 to 2500 emulated), the mixer has the four
  controls, MIDI plays through the GS Wavetable synthesizer.
  - Setup looked for the files of Needs=KS.Registration, WDMAUDIO.Registration beside the INF
    (c:\piaudio\arm64, tag driver.cab), not in the Windows source: an INF outside %windir%\inf is an OEM
    location for all it copies, and the port has no driver cache, where XP finds them first. The package
    carries the seven files in arm64\ and its catalog names them. The software devices (ksfilter.inf,
    wdmaudio.inf) come from the Windows source as before.
  - Open: `sndtest lat` in the emulator with two small wave buffers runs slow through the kernel mixer (23 ms
    buffers: one each 32 ms; 10 ms buffers: one each 20 ms; 46 and 100 ms buffers in time). The silent output
    moves in bursts of a clock tick there; not measured on a board, where a half of the ring is 5 ms. A
    program with two small waveOut buffers would break up; DirectSound is not affected.
  - On the user's Pi 5 (2026-12-22, HDMI): installed by install.cmd with no prompt, bcmaudio running and
    bcmsound stopped after the restart, both tones of `sndtest ds` and `sndtest wave` heard, DirectSound
    "emulated driver: no", 2 s in 2100 ms. `sndtest lat 23 44100` there: 201 buffers in 6030 ms (262 with the
    older driver), so the slow small wave buffers are the board's too; 46 ms buffers in time, 40 ms ahead.
    Doom unchanged to the user's ear: the ports' SDL has played through the wave output, not DirectSound,
    since pixpports b808697 (2026-12-15), so the emulation was never in Doom's or Quake's path; what was said
    of its half second for games was wrong. With this driver SDL should prefer DirectSound again.
  - Chocolate Doom filmed on that Pi 5 with bcmaudio (60 frames a second, muzzle flash against the shot in
    the sound track): through the wave output (SDL's choice then) 0.57 and 0.70 s, menu sounds 1.0 s;
    started with SDL_AUDIODRIVER=dsound 0.31 and 0.31 s, menu 0.33 s: what a beep of `sndtest sync` takes.
    pixpports d33532d: SDL takes DirectSound first unless GetCaps says DSCAPS_EMULDRIVER, then the wave
    output. Built into Doom and Quake and put on the Pi; not heard yet. The 0.3 s that stay: about 0.2 s
    behind the driver, not told apart between the Pi's HDMI and the display.
  - The slow small wave buffers, more sizes in the emulator: a buffer takes its length or about 32 ms,
    whichever is more (23 and 30 ms: 32 ms each; 40, 46, 100 ms: in time; 10 ms: 20 ms), at any rate
    (11025 to 48000 Hz). The older driver (soundlib, no kernel mixer) has none of it, so it is in wdmaud
    and the kernel mixer, XP's own; SDL's source says the same of NT ("higher latencies than the audio
    buffers used by many SDL applications, so there are gaps"). Not compared with an XP machine.
  - The output is stopped at shutdown (IRP_MJ_SHUTDOWN, registered for the device; built, not run yet).
  - The same TV from a Windows 11 machine (Doom filmed, 2026-12-22): shot 0.12 to 0.15 s after the flash,
    against 0.31 s from the Pi. The display is then 0.07 s at most, and about 0.1 s of the Pi's is not
    accounted for by the buffers known (SDL 0.05, kernel mixer 0.03, port 0.04, ring 0.01); the beep of
    `sndtest sync` on the older driver had as much left over, so the engine and HDMI are suspected.
    `sndtest gate` (a tone played all the time, let through by the mute of the destination line, which is
    the engine's gain, as a line is printed) times what is behind every buffer of Windows; on the Pi, to
    be filmed.
  - `sndtest gate` filmed on the Pi 5: the tone 0.30 s after its line, twice. So what is late is behind
    the engine's gain (ring, HDMI, display), on a TV that plays a Windows 11 machine's Doom 0.13 s after
    its flash. Tried: sound_cts=HARDWARE of CONFIG.TXT (the transmitter counts the CTS; hdmi.c) — but the
    WDM driver had not read CONFIG.TXT at all: its device starts before the file systems, and neither
    the setting nor debug_sound took (no SOUND.LOG since it was installed). It now reads the file again
    from a thread, each second, and initializes the output again with what it says
    (BcmSoundSettingsThread). Not run anywhere: in the emulated Pi 5 neither driver finds CONFIG.TXT (no
    SOUND.LOG there with the older driver either; not looked into). On the Pi the package is uploaded,
    not installed. The delay stands unexplained.
  - Remote Desktop to the Pi 5 from here (rdesktop, account without a password): the desktop comes, and
    at 16 bits a pixel red and blue are exchanged (right at 24). Not looked into.
  - Open: not on a card (the older driver is what setup installs); not on the 32-bit port; no FM
    synthesizer device (the older driver's OPL3); no power management; sample rates other than 48 kHz are the kernel mixer's.
- **Quake silent (the user, 2026-12-22; pixpports 3fe13b7).** Since the mixer of sdlquake got a ring of its
  own (2026-12-16) nothing painted into it: `S_Update_` is inside `#ifndef SDL`. Put back; the image for
  cards (`pixp-apps64/built/pixpports`) replaced. The first build of it ended at the first sound on the
  user's board: `S_Update_` calls `SNDDMA_Submit`, which the SDL build had not, and the program linked
  with the name unresolved (the call goes to the image's base). Added (pixpports 8550fbb). Not heard yet.
  *On the emulated Pi 5 both builds, the one of 2026-12-16 too, end when the first demo starts*: an access
  violation in TlsGetValue with x18, the TEB, holding a return address inside msvcrt's `_read`. Not on the
  board, where the old build plays its demos. Open; not looked into further.
- **Remote Desktop from the user's Pi 5 (2026-12-22): "sets itself back to 640x480", "a user needs to have
  logged in before".** Not reproduced on the emulated Pi 5 (`scratch/pi5/rdp5.sh`, `vt5.sh`): rdesktop and
  vintrdp 1.0.33 (Linux x64, the release of 2026-12-16) connect with nobody logged on since the start, and
  get 1024x768, 1280x1024 and 1920x1080, taking a console session over as well. Open: which build of the
  client the user runs, and what it shows.
- **Pi 5 fan (2026-12-22).** Nothing drove it: Linux runs it from the RP1's second PWM (GPIO 45, polarity
  inverted) by the chip's temperature, the boot firmware does not, and the port had nothing (the user:
  "it smells kind of hot"). The firmware now makes GPIO 45 an output driven low, the active level of that
  PWM: the fan full on from the start. *Not seen on a board yet*, and the level is read out of Linux's
  driver and device tree, not measured. On the user's board the fan then ran, at full
  speed. *By temperature* (`hal/halarm64/halfan.c`, later that day): the HAL turns the clock of the RP1's
  second PWM on, gives the pin to it and sets Linux's levels at Linux's trips every two seconds from the
  AVS monitor's temperature; from 75 degrees, and with no reading, it takes the pin back and drives it low,
  the way seen to work. The emulator has no PWM and no fan: there it starts and the system runs. *Not seen
  on a board*: that the PWM drives the fan at all, and the levels.
- **Pi 5 HDMI sound and wireless (2026-12-22), written without a machine to try them on.** *Sound*:
  bcmsound.sys drives HDMI audio of the BCM2712 as it does the BCM2711's (the registers of the core are
  moved by 8, `hdmi.c`), fed by a 40-bit DMA channel (10, interrupt 80 + channel), whose control blocks
  have another layout (`output.c`, as Circle's dma4channel sets them); request lines and FIFO thresholds
  of the D0 stepping from Linux's device tree and Circle. No jack on the board. *Wireless*: bcmwlan.sys on
  the second SDHCI controller of the BCM2712; the firmware makes GPIO 28 (WL_ON) an output and high and
  gives GPIO 30 to 35 to the controller (pin controller layouts of C1 and D0 from Linux), the driver
  forces the controller's card detect; no interrupt (SPI 274 has no vector in the HAL), the chip is
  polled. The signalling voltage is not switched (Linux asks the chip for 1.8 V signalling there). In the
  emulator both drivers start: the sound driver on its silent output, the wireless one as far as CMD5
  with no card. *To be seen on a board*: everything else; `debug_sound=1` and `debug_wifi=1` in config.txt
  give C:\SOUND.LOG and C:\WLAN.LOG. The Pi 4 emulator of the rig has no Ethernet controller and no
  wireless chip, so the Pi 4 paths of bcmeth and bcmwlan were not run again after these changes (the
  sound driver was: unchanged there).
- Office 2003 installs (2026-12-19, card 31 in the rig, the install without the recovery notice): the key passes
  SKURED, Typical into D:\Program Files (x86)\Microsoft Office, "Microsoft Office 2003 Setup has completed
  successfully" (MsiInstaller 11707).
  - Error 1919 ×5 (ODBC data sources MS Access Database, Excel Files, Visual FoxPro Database and Tables, dBASE
    Files: "ODBC error 6: Component not found in the registry"), answered Ignore: the x86 ODBC drivers of
    MDAC/Jet are not on the port (deferred-components). Only those data sources are missing.
  - The first attempt sat 30 minutes on "Waiting for cabinets to be cached to local installation source"
    (O1561415.CAB) before the rig's time limit ended it; resumed, setup went on without the cache. The caching
    goes through Office's x86 Source Engine service (ose.exe): to be traced, the board would meet it too.
  - Fixed (2026-12-19): WINWORD.EXE and EXCEL.EXE ended at once with exit code 128, no window and no message.
    A write from code Box64 translated (to a page Box64 had made read-only because it held translated code)
    faulted, and the fault was never handled: the ARM64 KiUserExceptionDispatcher did not call
    Wow64PrepareForException (AMD64's does), and ours was an empty stub, so the dispatcher had to unwind from
    the translated code, which has no unwind data, and the kernel ended the process. Now the dispatcher calls
    it (kernel/rtl/arm64/trampoln.asm), and it resets the CPU as Wine's WOW64 does, for a fault outside any
    image while the CPU runs (wow64.c): the write is done again, or the dispatcher unwinds from the CPU's
    entry. The glue retries only writes to pages Box64 protected itself (PROT_DYNAREC), as its Linux signal
    handler does; any other write goes to the x86 handlers. Word and Excel 2003 open, take typing and run
    the spell checker on the rig (card 31 with ntdll.dll, wow64.dll and wow64cpu.dll replaced).
  - Fixed in setup (2026-12-19, from the next card): Office's x86 ODBC data sources (error 1919 x5 during setup)
    failed because the x86 ODBC drivers were never registered. XP x64 runs mdacwx86.inf (odbcconf
    @%16425%\odbcconf.rsp, from RunOnce); the port now ships the CD's odbcconf.rsp in SysWOW64
    (make-wow64x86.sh) and runs SysWOW64\odbcconf.exe over it last among the x86 registrations of GUI setup
    (make-xptxtsetup.sh). By hand on card 31 it gave the 22 drivers of XP x64. Not yet seen in a full install.
  - For installed cards (31 and before): pixp-build/pi-update/officefix-arm64.zip, INSTALL.CMD (the three DLLs
    by PendingFileRenameOperations at the next restart, ntdll also into dllcache) and ODBCX86.CMD; both tried on
    the rig: the files replaced at the restart, the drivers registered, Word started.
  The user's board with card 31 showed no Registry Recovery notice.

## The SD card on the Pi 4: High Speed, DMA, larger transfers (2026-12-20)

The user's card (>30 MB/s writes, 90 MB/s reads on a PC) gave 2-3 MB/s under XP: bcmemmc ran the EMMC2 at
25 MHz and moved every 512-byte block by the processor on its own interrupt, 64 KB per command. Now, ARM64
only (BCMEMMC_FAST), on the EMMC2, not in the crash dump copy:
  - High Speed: CMD6 asks for and switches to function 1 of group 1, then the controller's high speed timing
    and 50 MHz. Load option /SDNOHS keeps 25 MHz; a failed transfer at 50 MHz drops the boot to 25 MHz.
  - ADMA2: a descriptor table in the uncached extension, page runs from MmGetPhysicalAddress, the buffer
    written back (HalFlushDcacheRange) before and, for a read, taken out of the caches again after
    (IoFlushAdapterBuffers of the HAL does nothing). Only buffers aligned to a cache line, below 1 GB.
    Bus address by the board revision: Pi 4B 1.1/1.2 (B0) +0xC0000000, Pi 4B 1.4+, 400, CM4 (C0) 1:1;
    another board, no DMA. A check at start-up reads sector 0 by programmed I/O and by DMA and compares;
    a transfer that fails turns DMA off for the boot. Load option /SDPIO turns it off.
  - 256 KB per command, ACMD23 before a write of several blocks.
  - The mode chosen goes to Services\bcmemmc (SdClockMHz, SdDmaState, SdBoardRevision, SdBusBase).
  - A read left half done (the controller holds the card's clock with a block in its buffer) is drained
    before giving up: without it a failed DMA check in QEMU left every later read failing (STOP 0x7B).
Tried in QEMU's raspi4b with the card on the EMMC2 (PI4_EMMC2=1): the failed check (as the model was: no
DMA) boots; with DMA (build/qemu/raspi4b-emmc2-adma.patch: the model now reports ADMA2 and SDMA, as the
BCM2711 does) 50 MHz and ADMA2, a 410 MB copy and compare without a difference. Not on a board yet: the
speed, the B0 bus address and the cache maintenance only show there. Update for an installed card:
pixp-build/pi-update/sdfast-arm64 (INSTALL.CMD, SPEEDTEST.CMD). Not done: UHS-I (1.8 V, tuning), and the
32-bit port.

## The x86 files in XP x64's places; x86 Agent and MDAC (2026-12-20)

Office 2003's Assistant asked for Microsoft Agent 2.0 on the user's Pi: the x86 Agent was registered from
%SystemRoot%\msagent, whose files were the native ones, while the x86 files lay in SysWOW64; and every x86
file of the CD was flat in SysWOW64, where XP x64 keeps many elsewhere (a comparison of its installed system).
Now as XP's 64-bit setup has it: the native Agent in msagent64 (layout and text setup folders 52 and 24,
tools/xptxt64.pl; its registrations; the protected list arm64_wks.h / arm64_per.h, from arm_*.h by
build/build-xp.sh), the x86 Agent in msagent; and 143 x86 files at XP x64's places (build/wow64-x86places.txt:
msagent, ime (x86), srchasst\x86, Program Files (x86)\Common Files\System\ado, msadc, Ole DB, DAO, VGX, Triedit,
Speech, Outlook Express, NetMeeting, Internet Explorer, Accessories, Pinball ...), in x86sys.cab under @WINDIR\
and @PFX86\, which a32setup expands (and /remove deletes). The x86 MDAC registered as XP's mdacwx86.inf does
(27 of its 28 DLLs; oledb32x.dll is not in the x86 set). 145 data files XP x64 has there are not in the x86
set (Pinball's sounds, stationery, ICW data, ADO include files). Not installed and checked yet.

## UHS-I on the Pi 4B (2026-12-20)

bcmemmc (ARM64, EMMC2, Pi 4B only: board type 0x11): ACMD41 asks for 1.8 V (S18R); with S18A, CMD11, the clock
stopped, DAT0-3 checked low, the board's VDD_SD_IO_SEL (expander line 4, firmware GPIO 132, mailbox
SET_GPIO_STATE) and the controller's 1.8 V signalling, 5 ms, the clock again, DAT0-3 high; then CMD6 to SDR104
or SDR50 (what the card and Capabilities 2 have), Host Control 2's UHS mode, the clock (208 or 100 MHz, at most
the base clock: divisor 0) and tuning (CMD19, Execute Tuning / Sampling Clock Select); SDR25 at 50 MHz when
tuning fails. A failed switch powers the card down (SD_PWR_ON, line 6) and sets it up again at 3.3 V. Both
copies of the driver power the card down and up as they start (a card left at 1.8 V answers again, the crash
dump's too), and SRB_FUNCTION_SHUTDOWN (disk.sys sends it at every shutdown and restart) sets the card up again
at 3.3 V for the boot ROM. A failed transfer above 50 MHz goes to 50 MHz. /SDNOUHS (or /SDNOHS) leaves it out.
Registry: SdUhsMode (1-3 the mode, 0x1N why not), SdBaseClockMHz, SdClockMHz the clock in use.
Not tried anywhere: QEMU has no UHS (its EMMC2 reports no SDR50/SDR104; the start-up power cycle and the rest of
the path ran there). Known gap: a restart after a crash without a crash dump leaves the card at 1.8 V, and the
board may not start until it is unplugged (unless its EEPROM bootloader powers the card down, as Linux relies on).
- **Card 34 on the board (the user's trace, 2026-12-20): UHS hung text setup.** The switch to 1.8 V worked (base
  clock 500 MHz); SDR50's tuning stopped after two CMD19 with Execute Tuning still set, and SDR25 ran on with the
  tuning bits left in Host Control 2: data CRC errors after a few reads, then nothing read. Now (card 35): DDR50
  at 50 MHz, as the Pi 4's Linux setup has it (sd-uhs-ddr50), no tuning, SDR25 without DDR50; Host Control 2
  written with the tuning bits cleared; and a failure at 25 MHz at 1.8 V sets the card up again at 3.3 V on
  the next request (EmmcBackTo33, as at SRB_FUNCTION_SHUTDOWN). SdUhsMode 4 is DDR50. SDR50/SDR104 with tuning
  are left for the Pi 5.
- **Card 35 on the board: x86 programs found no user32.dll** (Office 2003's setup; then x86 msi.dll stopped on an
  access violation). The first file the cabinet places outside SysWOW64 is in Program Files (x86)\Common
  Files\..., and a32setup made the directories below Program Files (x86) only: very likely that folder was not
  there yet, the file failed, SetupIterateCabinet stopped, and the 885 files after it (user32.dll among them)
  were never expanded (not confirmed from the board's arm32setup.log). a32setup now makes the whole path from
  the drive's root and leaves out, logged, a file whose directory it cannot make, so that one never stops the
  rest (card 36, not installed in the rig).

## A VMware Fusion machine: its devices and guest features (2026-12-23)

The same card as the Pi's installs in VMware Fusion on Apple silicon; what was added for it, and what
each still lacks. Seen on Fusion 26H2 by the session on the owner's Mac unless said otherwise.

- **Sound** (`drivers/pixphda`, High Definition Audio): one render stream, 48 kHz stereo, volume and mute.
  No recording, no second stream, no jack sensing, no power management.
- **CD drive** (`drivers/pixpahci`): the ATAPI devices of an AHCI controller. No disks on AHCI.
- **Display** (`drivers/efifb`): the SVGA device's modes up to its maximum and one free size; the guest
  service makes the screen follow the window. No acceleration, no cursor of the device, one screen.
  A stop 0xEA was seen once at an odd width, before widths were rounded to 8; not seen since, cause unknown.
- **Guest service** (`sdktools/pixpvmt`): screen size, the host's clock (every 30 s and on the host's
  word), shut down and restart from the machine's menu, clipboard text both ways. Not done: the clock
  after the Mac has slept with the service running was not tried; no clipboard formats but text; `vmrun`
  does not see "tools running" (the version and state reports of VMware Tools are not sent); no scripts at
  power events; no drag and drop of files; no unity or guest information for the host.
- **Shared folders** (`drivers/pixphgfs`, `pixphgnp.dll`): drive Z:, the first version of the host-guest
  file system protocol: about 4 MB/s, no change notifications (Explorer shows a file made on the host
  after F5), no file locks, no links, no long requests. The address `\\vmware-host\Shared Folders` that
  the drive is said to be connected to cannot be opened (there is no UNC provider behind it): "network
  path not found" after the usual search of half a minute. The label in My Computer was seen in QEMU only.
- **Camera** (`drivers/pixpuvc`, Camera Settings): a USB video class camera's uncompressed stream as
  YUY2, 640x480; brightness, contrast and saturation in software. No MJPEG or other compressed formats,
  no other sizes offered than the camera's default, no still pin, none of the camera's own controls, no
  kswdmcap.ax (the property pages of a capture filter). On the 32-bit port the driver is on the card;
  whether the DesignWare host carries a camera's high-bandwidth isochronous endpoint is not tried.
- **Devices with no driver, hidden** (`virtnone.inf`): VMCI, the paravirtual SCSI adapter, the SVGA
  device as a PCI function, the UHCI companions.
- A second machine of the same computer name on the network: the kernel stop is fixed (netbt); that the
  duplicate-name message then shows was not tried.

## An SDK made from its own sources, for ARM64 (2026-12-24)

`sdk` builds on a hosted runner of GitHub Actions (README there). What it does not have: thread-safe
statics and `thread_local`, the threads and `<filesystem>` of the C++ standard library, locales other
than "C", functions of the Universal CRT that `sdk/crt` does not bridge (an unresolved name at link
time), structured exception handling around `main` (an unhandled exception goes to the system's handler
without the run-time's message), wildcard expansion of arguments, `/MD`. No CMake or MSBuild
integration; no import library for the `ws2_32` constants (`in6addr_any`) or for C++ exports of system
DLLs. The 32-bit SDK is still made from the port's build (its startup code is that of the system's
libraries), and is not made on a runner: hosted runners have no ARM32 compiler.

## The guest side measured against open-vm-tools (2026-12-24; the owner: "compare with open-vm-tools")

What open-vm-tools gives a Linux guest, feature by feature, and where the port stands. From memory of
its plugins and tools, not from its source (which is GPL: nothing of it is in the port; the interfaces
were read for the wire formats only). "Has" means seen on Fusion unless said otherwise.

| open-vm-tools | The port |
| --- | --- |
| Time synchronisation (`timeSync`) | Has (pixpvmt): at start, on the host's word, and a comparison every 30 s. No slewing: the clock is set. |
| Power operations (`powerOps`): shut down, restart, suspend scripts | Has shut down and restart from the menu. No scripts at power on, resume or suspend; suspend is the host's alone. |
| Screen follows the window (`resolutionSet`, `resolutionKMS`) | Has, one screen. No multiple monitors (topology of more than one display is ignored). |
| Copy and paste (`dndcp`): text, rich text, images, files | Text only, both ways, over the old backdoor calls. No RTF, no images, no files. |
| Drag and drop (`dndcp`) | None. The owner asked for files dragged into the machine: next. |
| Shared folders (`vmhgfs-fuse`) | Has (pixphgfs): protocol version 1; see the section on the VMware machine for what it lacks (speed, notifications, locks). |
| Guest information (`guestInfo`): addresses, host name, system name, disk space, uptime | None: the host shows no IP address or "tools running" for the machine, and `vmrun getGuestIPAddress` waits for ever. |
| Tools state and version (the `tools.set.version` and capability reports) | Only what the display resize needs. `vmrun` and the Fusion window say the tools are not installed. |
| Guest operations (`vix`): run a program, copy files, list processes, with a login, from `vmrun` | None. This is what would let the Mac session install packages without the virtual CD. |
| The host reading the guest's files (`hgfsServer`), used by guest operations and drag and drop | None. |
| Quiesced snapshots (`vmbackup`) | None (XP has no volume shadow copy writers here either). |
| Guest customisation (`deployPkg`), guest store, application and container lists, service discovery | None; of no use to a single desktop machine. |
| Memory balloon (`vmmemctl`) | None; the device is hidden (virtnone.inf). |
| Paravirtual devices: vmxnet3, PVSCSI, VMCI and sockets | None: the machine is set up with the e1000e adapter and NVMe, which have drivers; the others are hidden. |
| SVGA with acceleration (`vmwgfx`) | Frame buffer only (efifb). |
| Absolute pointer (`vmmouse`) | Not needed: the machine's USB tablet gives absolute positions. |
| `vmware-toolbox-cmd`: disk shrink, device connect, statistics, time sync switch | `pixpvmt probe` and its test commands only. |
| `vmware-rpctool`, `vmware-checkvm` | `pixpvmt` sends no free message yet (a small addition). |

In order of use to the owner, as I see it: guest information and the tools state (the host then
shows the address, and `vmrun` works with the machine), guest operations (run and copy from the Mac),
files in copy and paste and drag and drop (they share one transport, built on the host reading guest
files), then shared-folder speed and notifications.

## Temperatures and fan speed (2026-12-24)

`pixptherm.sys` (drivers/pixptherm), `pixptemp.exe` ("Sensors", ported/sdktools/pixptemp) and `pixpperf.dll`
(ported/sdktools/pixpperf) are on both ports. What is there and what is not:

- **Read by the driver**: the chip temperature of every board (BCM2836/7 TSENS, BCM2711 and BCM2712 AVS monitor),
  on a Pi 5 also the temperature sensor of the RP1 (its converter, channel 4) and the speed of the fan (the word at
  0x3C of the RP1's second PWM block, which holds revolutions a minute).
- **Three ways out**: a device control (`pixptherm.h`), WMI (`MSAcpi_ThermalZoneTemperature` of `root\wmi`, an
  instance for each temperature, tenths of a kelvin), and the performance object "Sensors" (an instance for each
  sensor; temperature in whole degrees, fan speed in RPM).
- **Tried**: on the ARM64 guest in QEMU with made-up values (the driver's `Parameters\Simulate` = 1, never set by
  setup): the program draws a graph for each sensor, `wmic` returns the temperatures, `typeperf -qx Sensors` lists
  the instances. **None of the register reads has run on a board.**
- **Not read**: the temperature of the power chip (Pi 4: MxL7704; Pi 5: DA9091). Only the firmware of the
  VideoCore knows it (the mailbox), and bcmvideo, bcmsound and bcmv3d each talk to that mailbox by themselves
  with no lock between them; a fourth caller every two seconds is left out until they share one.
- **Open on a Pi 5**: whether the converter of the RP1 answers without its clock being set up first (the driver
  reports "no reading" if it does not), and whether the fan speed word counts when the HAL has taken the fan pin
  back from the PWM (hal/halarm64/halfan.c does so from 75 degrees).
- **The conversion constants** of the BCM283x and BCM2711 sensors (407000/412000 with -538 a count; 410040 with
  -487) are those of the Linux device trees as remembered, not read again: to be checked against a second
  thermometer or `vcgencmd measure_temp` under Linux on the same board.
- **No fan speed in WMI**: XP has no class in `root\wmi` for it; it is in the device control and the performance
  object.
- **History**: the program keeps up to a week of readings in memory. Since 2026-12-25 it can also write them
  to `Sensors.csv` in My Documents: off until chosen in the window's system menu ("Log readings to a file"),
  remembered for the user (the owner: "only if it's enabled, should be off by default").

## .NET programs (2026-12-24, not started)

The port has no .NET runtime. Looked at with the user: the runtime of the .NET Framework of XP's time was never
published; Rotor (SSCLI) has a non-commercial licence and no ARM code generator; .NET Core needs Windows 7
throughout. **Mono 6.12** (MIT) is the candidate: its libraries are largely Microsoft's reference source and do not
depend on the system's version, its runtime is C, and it has an interpreter beside its ARM and ARM64 code
generators. To find out first: which newer Windows calls its runtime makes (XP support ended around Mono 4), how
its 32-bit ARM code generator sits with a Thumb-2 system, and how complete its Windows ARM64 support is. WPF is
not in Mono. A sub-project of its own; nobody has started it.

## Partitioning: diskpart.exe is ReactOS's; Disk Management still missing (2026-12-25)

Found 2026-12-24: `diskpart.exe` and Disk Management (`dmadmin.exe`, `dmdskmgr.dll`, `dmserver.dll`, `dmio.sys`,
`dmboot.sys`, `dmload.sys` and the rest of the Logical Disk Manager) are not built on either port, and no tree
has their source: XP SP1, Server 2003 and Windows 2000 hold only the EFI shell's diskpart
(`base\efiutil\diskpart`), and the Logical Disk Manager was Veritas's.

**diskpart.exe** is now ReactOS DiskPart (GPL 2 or later; the owner's decision of 2026-12-25, over the Disk
Administrator of NT 4.0 and a program of the port's own; `GPL-COMPONENTS.txt`). Its source is not in this
repository and is not changed: `build/make-diskpart.sh` takes it from a checkout of ReactOS (`REACTOS` of
`build/local.conf`, the commit in `sources.lock`) and builds it as the tree component
`base/fs/utils/rosdpart` against XP's headers. The repository holds what the port adds
(`ported/base/fs/utils/rosdpart`: `pixpdp.h`, `pixpdp.c`, stand-ins for three headers of ReactOS's build). A
newer ReactOS is taken by `git pull` in the checkout and a build; LiberNT's copy is the same directory.
What the port had to supply, all outside the source:

- names XP's headers lack (annotations, a few constants, the mount manager's automount requests);
- memory of the heap aligned to 256 bytes: the program reads sectors into heap memory, and on the ARM ports a
  transfer through a handle of a disk needs the device's alignment (`ARCH-CASES.md`). Without it no disk was
  listed;
- `format`: the program looks a file system's DLL up in ReactOS's registry and calls its `Format` with
  ReactOS's arguments. The lookup is answered inside the program and formats through XP's `fmifs.dll`;
- `usbstor.sys` answers `IOCTL_SCSI_GET_ADDRESS` (`drivers\wdm\usb\driver\usbmass\scsi.c`; XP's returned
  "not supported", later Windows answers): the program lists only disks that give a SCSI address, so USB
  disks were missing.

Tested in the emulators on installed systems (32-bit: emulated Pi 3, SD card and a blank USB disk; ARM64: the
VM rig with a blank NVMe disk; `pixp-build/scratch/dp32.sh`, `dp64.sh`, logs in `pixp-build/logs/dp`): `list
disk|partition|volume`, `select`, `detail`, `create partition primary`, `delete partition`, `active`,
`rescan`, `filesystems`, `format fs=fat quick label=`, `assign letter=`, `uniqueid disk`, `clean`; the
formatted volume took a file. Not on a board. What to know when using it:

- it prints "This program is incomplete" at its start, which is ReactOS's own statement; several commands of
  the real diskpart are stubs upstream (`extend`, `shrink`, `convert`, `import`, dynamic disks);
- a new partition's volume appears a few seconds after `create` (the system makes it); `rescan`, then
  `select volume`, before `format`. In one script without a pause the volume is not there yet. `list volume`
  shows the file system of before a `format` until the next `rescan`;
- `clean` on a disk that never had a partition table says it failed: XP's kernel answers so for a disk without
  the signature of a boot sector (`fstub`, the same on x86). The disk is empty as it was;
- `automount` fails: XP's mount manager has no such setting (Server 2003 on);
- GPT disks: XP reads and writes GPT only on 64-bit systems (IA64 in XP's own terms). Not tried on either port.

**Disk Management** (`diskmgmt.msc`) is on the cards and still opens nothing; no source of a graphical tool
was found (ReactOS has none either). `format.com`, `chkdsk` and `mountvol` are there as before.

## Office 2003 on the 32-bit port; the x86 Agent there (2026-12-25)

On a fresh install of card 97 in QEMU, Office 2003's Complete Install runs through without one error prompt,
Word starts, and the Office Assistant (Clippy) shows, with nothing set up by hand. What was wrong, in the order
it showed:

- **Every package install ended "Windows Installer terminated prematurely".** `CMsiEngine::ProcessPlatform`
  takes its caller's platform string into a string object without a reference of its own; the Intel path makes
  that good, the path the port shares with Alpha did not, and the string was freed under the caller
  (`DoInitialize` faulted on it). One line. The service's exception report gave no address when the fault was
  in no module; it now logs the registers and the stack words on ARM.
- **The x86 Installer found no package (2318) for any file.** `NtQueryFullAttributesFile` probed its buffer
  with 8-byte alignment on every machine but x86; an x86 program's buffer is on a stack of 4-byte alignment,
  and `GetFileAttributesEx` failed by where the caller's stack happened to be (STATUS_DATATYPE_MISALIGNMENT).
  The other I/O probes had x86's rule on ARM already (ARM-SWEEP.md); this one was missed. Any x86 program
  could meet it.
- **x86 code in the Installer service.** As XP's 64-bit Installer sends 32-bit custom actions, self-registration
  and ODBC configuration to the msiexec.exe of SysWOW64, the 32-bit port's sends those of x86 code to the
  msiexec.exe of `%windir%\sysx86` (the CD's, with the CD's msi.dll), and an x86 package's `SystemFolder` is
  `%windir%\sysx86`. Before, Office asked to replace this machine's own `msvcp60.dll` in system32 (error 1931;
  Windows File Protection refused) and its five ODBC data sources failed (1919).
- **"The Office Assistant requires Microsoft Agent 2.0 or later."** No tree has Agent's source and the port has
  none of its own. The x86 Agent of the CD is the system's Agent: its 11 files in `%SystemRoot%\msagent`
  (x86sys.cab, `@WINDIR\msagent`, build/make-arm32x86.sh), registered during setup by the x86 regsvr32 and
  `agentsvr.exe /regserver` (build/make-xptxtsetup.sh), with the x86 ODBC drivers after them (odbcconf over the
  CD's response file, as on the 64-bit port).
- **Still open**: Office's setup must be started without `/qb` (the retail edition refuses quiet mode itself);
  activation was not tried; only Word was started; nothing of this has run on a board. (Agent's registration
  was read from the installed system's registry afterwards: the control's class points at
  `C:\WINDOWS\msagent\agentctl.dll`.) An x86 package's files for the system folder
  that have no x86 file of the name in sysx86 yet are found by x86 programs there only if arm!32's redirection
  sees new names (redir.c, `A32HaveName`): not checked beyond Office's own.

## NVMe on the Pi 5: where it stands (2026-12-25)

All of it in the emulated Pi 5 only; nothing has run on a board.

- **A data disk**: a fresh install of card 63 shows the drive with no hardware wizard; a FAT32 volume read,
  written and compared.
- **Windows on the drive** (card 64): text setup lists the drive beside the card ("Disk 0 ... on pixpnvme"),
  makes and formats a partition on it and copies Windows there; the firmware (`arcfw/arm/nvme.c`: a second disk,
  `scsi(0)disk(1)rdisk(0)`, and a second EFI disk for the loader) starts Windows from it; GUI setup and the
  desktop followed, the network up. The card stays in: it carries the Pi's own firmware files, the port's
  firmware and the loader, and is drive C:.
- **Before card 64, a drive on the connector stopped text setup**: "Setup cannot find the End User Licensing
  Agreement". txtsetup.sif names `\device\harddisk0\partition1` as the source; the drive's driver starts before
  the card's and the card was disk 1. Text setup now takes the disk it was started from (spsetup.c; both ports,
  where a USB disk could do the same). **Card 63 has this fault**: install it with no drive on the connector.
- **Without the card** (card 65): when no card answers, the firmware takes the drive as its one disk, disk 0
  (`FwNvmeAlone`, arcfw/arm/sdcard.c), so a card copied onto the drive sector by sector starts from it
  unchanged; `bcmemmc.sys` no longer stops the system (0xBC2711EC) when a Pi 5 has no card in its slot.
  **The copy needs no enclosure**: `copy_to_nvme=1` in config.txt makes the firmware ask at the next start
  (Y within 30 seconds) and copy the card up to the end of its last partition onto the drive, with nothing of
  either disk in use; it then tells the user to take the card out and does not go on to start Windows (two
  disks of one signature). In the emulator: 8181 MB copied and compared equal, and the board without a card
  reached the desktop from the copy. Windows meets the drive as a new disk on that first start and offers a
  restart once.
- **Open here**: the Pi 5's own boot ROM must have NVMe in its boot order to read the firmware from the drive
  (the emulator hands the firmware over directly, so this is untried); the copy leaves the drive's space beyond
  the card's size unused, and nothing in Windows can partition it (above); a drive of 4096-byte blocks is not
  used by the firmware; with no card, a leftover `copy_to_nvme=1` on the drive prints one line at each start.
  A Pi 5 whose card answered the firmware and then fails in Windows now ends in INACCESSIBLE_BOOT_DEVICE
  rather than the driver's own stop code.
- **A switch on the connector** (after card 65; 2026-12-25): a HAT with a PCI Express switch (a drive and a
  network chip behind its ports) had the firmware find a bridge and stop there, and Windows XP numbers no bus
  the firmware has not. The firmware now sets up every bridge and function behind the connector (bus numbers,
  memory out of the 64 MB window, interrupt lines by the pin as it arrives at the connector), and the HAL has
  places for the link's four pins (GIC 251-254 at 219-222; pin A was at 222 before) and takes the last bus
  from the root bridge. Emulated Pi 5 with a TI X3130 switch, an NVMe drive behind one port and an e1000
  behind the other: the firmware reads the drive, Windows reads its volume (pin D); the drive alone on the
  connector as before. The e1000 there gets the hardware wizard (the port has no driver for the 82540), as a
  HAT's own network chip would: no XP driver exists for the RTL8125 either. The user's own HAT (52Pi) shows
  the drive directly on the connector under Linux, with no switch.

## The Extended view of Services was empty again (found and fixed 2026-12-25)

The owner, 2026-12-25: "Extended view was working earlier ... the fix needs to be working on both arm32 and
arm64". It was the fault of 2026-12-15 back: `function document.onselectstart()` of MMC's page is a form the
port added to jscript's grammar (`third_party/wine/dlls/jscript/parser.y`), and the generated parsers vendored
the day after (`third_party/wine/gen/mod` and `mod64`) were made of the grammar without it. The build does not
run bison on vendored sources, so every card since 2026-12-16 had a jscript.dll that took the page's script
for a syntax error (seen with `set WINEDEBUG=warn+jscript` before `mmc ... 2> file`: "parser failed around").
The other two parts of the fix of 2026-12-15 were in place.

- Both parsers made again; `tools/wine-parsers.sh [check]` compares every vendored parser with its grammar and
  makes again what differs (of the eight, only jscript's two differed).
- `build/make-winelib.sh` makes the same comparison for the module it builds and replaces a parser that is
  not of its grammar, saying so.
- Checked in the emulators with the new jscript.dll put on installed systems (ARM64: the card 45 system in
  the VM rig; 32-bit: the card 98 system): the view lists the services on both. On no card yet.

## Flower Box; OpenGL on ARM64 was broken by the printf wrapper (2026-12-25)

- **Flower Box** (`ssflwbox.scr`): on both ports the four 3D savers are the OpenGL ones of the tree under XP's
  names (the owner, 2026-12-01; XP's own are Direct3D 8 programs on d3dx8, which has no source). The 32-bit
  list had got `shell/osshell/control/scrnsave/flowerbox`, the Direct3D one, on 2026-12-24: it built over the
  OpenGL image and left six names unresolved. Taken out of `build/xp-components.lst`; the manifest names the
  OpenGL components for the four on both ports. Runs in the emulator on both (softpipe).
- **Every OpenGL program on ARM64 failed** on the software renderer: `glinfo` faulted in msvcrt's `_output`,
  the savers ended at once. `ported/multimedia/opengl/mesa/compat/xpprintf.c` and `xpcrt.c`, which stand in
  front of msvcrt's printf family for Mesa, took the arguments of `sprintf`, `snprintf`, `fprintf`, `printf`
  and `asprintf` to follow the last named argument in memory. Now by the compiler's `__va_start`; `size_t` is
  64 bits there and "%zu" becomes "%I64u" on a 64-bit machine. After it: version "3.3 (Compatibility Profile)
  Mesa 24.0.9", glinfo's triangle right, 151 frames in 5 seconds (VM rig); the 32-bit library built with the
  same change gives what it gave. **Not known:** whether OpenGL on a Pi 4 under ARM64 (the v3d driver in the
  same DLL) was affected the same way; it goes through the same routines. On no card yet.

## The eleven components that failed on 32-bit (2026-12-25)

Added to the list on 2026-12-24 with 56 others; ten had made no image on either port before, on ARM64 either.
The owner: "Have either of these ever built? Go through them and let me know what they are related to."

Built on both ports now (compiled and linked; **none has run**):

- `ndisuio.sys` (NDIS user-mode I/O, which Wireless Zero Configuration and 802.1X use): `NdisMoveMappedMemory`
  has no definition in ndis.h for ARM. Defined in the driver's own precomp.h, the x86 form; not in ndis.h, a
  change of which builds every network component again. To be moved there with the next full build.
- `tunmp.sys` (the tunnel adapter of IPv6): globals.c lacks the opener of its first comment. XP's compiler never
  saw it: with a precompiled header everything before the #include of that header is skipped.
- `tcpip6.sys` (the IPv6 driver): its four libraries (tpipv6\tcpip6\algrthms, ip6, udp, tcp) were not in the
  list, and the link took the IPv4 driver's tcp.lib by its name. `TCP_TA_SIZE` as for IPv4 (no
  "Address->Address" in a constant). The checksum is assembly per processor: the port's C one, as for IPv4
  (sys\arm\xsum.c). `TransformMD5`, which Microsoft's rsa32k.lib has and the port's did not: added
  (ds\security\rsa32\md5.c). `ipv6.exe`, `ping6`, `tracert6`, `wship6.dll` were built before; "ipv6 install"
  is the test to make on a card.
- `msw3prt.dll` (Internet printing, for IIS): the index of the server's processor in its platform table was
  left unset for a processor the table does not have; now no index (PROCESSOR_ARCHITECTURE_UNKNOWN).
- `tlntadmn.exe` (administration of the Telnet server, which is built): its header sfucom.h comes of
  telnet\common\activex, which was not in the list.
- `wiatwain.ds` (the TWAIN source of WIA): built all along; the 32-bit row of the manifest said it was not in
  that platform's lists.

Not built, and out of the list again, each a part of a feature of which nothing else is built:

- `ciadmin.dll`, `cisvc.exe`: the Indexing Service. `query.dll`, `ciodm.dll`, `ixsso.dll` are not built
  (`cidaemon.exe` links with names unresolved). The service by itself would start nothing.
- `mqperf.dll`: the performance counters of Message Queuing; no part of MSMQ is built (mqqm, mqrt, mqsvc,
  mqutil). `rmcast.sys` (reliable multicast, PGM, which MSMQ uses): **no source**, `Fec.c` is in neither XP's
  tree nor Server 2003's.
- `upnp.dll`: the control point API of UPnP; needs ssdp.h of net\upnp\inc and the discovery service, neither
  built.

The Indexing Service, Message Queuing and UPnP are three open features, not three files: for the owner to say
whether any is wanted.

## Every "not built" row of the manifest has its reason (2026-12-25)

The owner: every gap row explained. 4,612 rows of `build/manifest/files.tsv` said only "gap:not built".
`tools/gapclass.py` gives each its reason from which INF of the CD installs the file and that INF's device
class, from whether a directory of XP's or Server 2003's tree builds a file of that name (TARGETNAME of every
`sources`), and from the owner's decisions on whole groups. The reason starts with one of five phrases:

| rows | phrase | what it is |
|---|---|---|
| 3,534 | printer data | the .gpd, .ppd and colour profiles of the CD's inbox printers (ntprint.inf), and makers' x86 driver files with no source |
| 432 | no source | nothing in either tree builds the file: makers' drivers for scanners, cameras and the like, data files |
| 204 | cannot be attached | drivers for PCI, AGP, ISA and PC Card hardware (display and SCSI adapters, sound cards, serial cards, tape) |
| 143 | out by decision | MDAC and Jet, Media Player and Movie Maker, Windows Update, the Connection Wizard, HyperTerminal and Dialer, IEEE 1394, optical drives, NetWare |
| 299 | source not in the list | a directory of a tree builds it and `build/xp-components.lst` does not have it: **open work** |

The 299, by where their source is (`python3 tools/gapclass.py --list` names each): 118 are the resource DLLs
of the inbox printer drivers (printscan\print\drivers\usermode\gpdres), which with the 3,534 data files are
one feature, **the inbox printers**: no printer of the CD's list can be installed today. Then Outlook Express
and the address book (18), WDM capture and tuner minidrivers (18), Message Queuing (15), smart card readers
(10), WMI providers (9), Terminal Services command line tools (8), TAPI (8), SNMP (8), Connection Manager (8),
IrDA (7), application compatibility shims (5), and ones and twos of thirty other directories.

Not checked by this pass: that each of those directories would build; whether a file "no source" has source
under another name; rows whose reason was written by hand before (242 on 32-bit say "not in the lists of this
platform", 47 "unresolved": those are counted and named by `manifest.py check`).

## NVMe on the Pi 5: the copy is a choice of the firmware's menu; drives of 4096 byte sectors (2026-12-25)

The owner: "Yes add 4096 byte sectors. Can we make an option to 'copy disk to nvme' in the menu instead of
making it an obscure config.txt option?"

- **"Copy this card to the NVMe drive"** is a choice of the firmware's menu (the screen with the countdown),
  shown when the board was started from a card and has a drive (`arcfw\arm\jxboot.c`, `sdcard.c`). It asks for
  a Y, without a time limit, and comes back to the menu when nothing is copied. `copy_to_nvme=1` of config.txt
  still asks the same at every start, for 30 seconds. Emulated Pi 5: the choice is there, the copy starts and
  its first 400 MB are those of the card (stopped there: the emulator copies 8 GB in hours); the whole copy
  was compared on 2026-12-25 morning with the code it still is.
- **A drive of 4096 byte sectors** (rare among M.2 drives; the owner's is 512):
  - Windows: `pixpnvme.sys` had the block size all along. diskpart made a partition, NTFS was formatted with
    4096 bytes a sector, a file written, chkdsk clean.
  - The firmware reads and writes any 512 byte sector of such a drive (a part of a block goes through a read
    of the block, `nvme.c`), and takes its partition table in the drive's own sectors (`sdcard.c`, FwDiskScale;
    `arm64\fwefi.c` for the block devices of the partitions).
  - The loader (XP's EFI loader, `boot\efi`) takes 512 bytes a sector throughout and reads the partition table
    itself. It asks the firmware, through a protocol of the port's own, what the table counts in
    (`PixpTableSectorScale`, biosdrv.c; arcemul.c HardDiskPartitionOpen); other firmware does not answer and
    nothing changes there. Its NTFS and FAT readers refused a boot sector that says 4096 (`boot\lib\
    ntfsboot.c`, `fatboot.c`).
  - Emulated Pi 5, a blank drive of 4096 byte sectors: Windows XP Setup of the menu partitions it (text setup
    places the partition at sector 63, as XP does), formats NTFS, copies, and **Windows starts from it** into
    GUI setup. Text setup makes that drive the system partition too: the loader is on it.
  - The card cannot be copied onto such a drive (its table and file systems count in 512): the menu choice
    says so and copies nothing.
  - **Not done:** a drive of 4096 byte sectors under the firmware of a virtual machine (UTM, QEMU's own UEFI):
    there the firmware gives blocks of 4096 and XP's loader, which reads 512 at a time, cannot use them.
    GPT on such a drive. None of this on a board.
- A trap met on the way: after text setup the loader is `\EFI\BOOT\BOOTAA64.EFI` on the *system partition
  setup chose*, which may be the drive and not the card; replacing `\arm64\osloader.efi` on the card changes
  nothing that runs.

## Cards 99 (32-bit) and 67 (ARM64) (2026-12-25 evening)

What they add over 98 and 66: `diskpart.exe` (ReactOS's) and "Disks" (`pixpdisk.exe`); the Extended view of
Services; OpenGL on ARM64; the IPv6 driver with its tunnel adapter, `ndisuio.sys`, Internet printing, Telnet
administration, the Terminal Services command line tools; `usbstor.sys` with a SCSI address; the firmware's
"Copy this card to the NVMe drive" and drives of 4096 byte sectors (ARM64); Flower Box as the OpenGL saver
again on 32-bit. `build/make-card.sh` makes a card of either platform; `--strip-key` a copy to pass on.

Installed in the emulators without a prompt (card 99: emulated Pi 3; card 67: the VM rig, and a build of two
hours before on the emulated Pi 5 onto an NVMe drive of 4096 byte sectors), then on each: `ipv6 install` and
`ping6 ::1`, tcpip6 and the sound driver running, diskpart's list, glinfo (softpipe, Mesa 24.0.9), the Extended
view, Disks and its Start menu entry. The Terminal Services tools were added after those installs (the cards
were made again, and checked against the manifest); the tools themselves ran on the installed systems
(`query session`, `quser`, `change logon /query`, `query process`, `chgusr`, `flattemp`, `cprofile`).
**Not done:** any of it on a board; card 67 from start to end on the emulated Pi 5 (inst5); Office on card 99;
Disks' partition changes on ARM64 (seen there: its map; made, formatted, saved and restored on 32-bit).

## One card script (2026-12-25, night)

The owner: "consolidate the actual build to a single script as well ... review it and make sure it works well
and is written well". `build/make-card.sh --platform arm|arm64` is now the script that puts a card together;
`build/make-xpsetupcard.sh` and `tools/a64txt/mkdisk.sh` are gone, `tools/pi4/mksetupcard.sh` is a few lines
that call it (the rigs know that name). What the review found:

- The two did not only differ in style. The 32-bit one made its setup source from lists each time (what
  TXTSETUP.SIF has text setup copy, what the INFs of the optional components have GUI setup copy, the CD's data
  files). The ARM64 one took a source directory a test rig had made on 2026-12-12 (`tools/a64krn/run.sh`, "every
  file of the system once more, flat") and copied newer images over it: not reproducible on another machine,
  and what the build stopped making stayed.
- Both are made the 32-bit way now. `tools/xpsetupfiles.pl` read `[SourceDisksFiles.arm]` only, and would have
  left out what the ARM64 TXTSETUP.SIF has in `.arm64` (the Pi's drivers, Disks, Sensors: 23 files): it reads
  both.
- **32-bit, old script against new: 5,954 files, the same but `cdrom.inf`** (and the five catalogs, which hold
  its hash): the build makes a cdrom.inf for the platform, the old script never took it and the card had the
  CD's; the ARM64 card always had the built one.
- **ARM64: every file of the new card is the old card's, and 247 of the old card's are not on the new one**:
  SDK headers, test programs, self-registration INFs, colour profiles, WIA, the Windows Update INF. No list of
  setup names them. Checked by installing both in the VM rig: the two installed systems have the same 6,184
  files (logs, caches and profiles aside) and the same setuperr.log; the new one has `pibginfo.exe` and its
  .ini besides, which the old script built after it had written TXTSETUP.SIF with "not on the source". The
  manifest marks the 247.
- So WIA was never installed on ARM64 either (`MISSING-COMPONENTS.md` said the ARM64 port had it: its files
  were on the card, nothing more).
- The card is put together in `PIXP_CARD_TMP` (build/local.conf) or the build tree, not in obj, which on
  ARM64 belongs to the container's user.

Open: a card of the new script has installed on the VM rig (ARM64); the 32-bit install was running when this
was written; not on the emulated Pi 5, not on a board.

## One orchestrator (2026-12-25, night)

Second half of the same review: `build/pixp.sh` was the entry point, and `build/build-xp.sh` beside it still
had its own "all" and "card" for the 32-bit tree. They were not the same build:

- **Steps only the old one ran.** The list of protected files (sfcfiles.dll) was made in "build-xp.sh card",
  which `pixp.sh` never called: the list had stood still since the builds went through `pixp.sh`, and 42 files
  the cards have got since (the Script Host, the Telnet server, the Terminal Services tools) were not
  protected. It is `build/make-xpsfclist.sh` now, first in the 32-bit "lists" stage; both lists are current.
  The checks around the components (names of the lists, the view, what built before and fails now) and the
  comparison with the last good card ran in "build-xp.sh all" only: they are in the "components" stage and a
  "compare" stage of `pixp.sh` (card 99 against the new card: 4,011 files each, no regression).
- **The "components" stage could not run on ARM64**: it wrote its list and its log into obj/xp, which the
  build container's user (root) owns there. They are in `build-state` of the build tree now.
- **The ARM64 tree had no build cache**, for the same reason (make-xplib.sh could not make obj/xp/cache and
  went on without): every component was built again each time it was asked for. make-xplib.sh has the
  directory made through the container; the cache was primed from what the tree holds (`build-xp.sh prime`).
- `build-xp.sh` is what is left when the orchestration is taken out: the commands that work on the component
  list, for either platform (`-p`), with the sync of scripts/common.sh instead of its own copy of it. A run of
  `pixp.sh` brings the tree up to date once; the scripts it calls no longer do it again each.
- BUILD-STATUS.txt is written in the build tree (one for each platform), not in the repository, where the two
  platforms overwrote each other's and "srcorder" read a copy nothing updated.

- **No platform switch on `build-xp.sh`** (2026-12-26, the owner: one orchestrator, one place a platform is
  named). It takes the platform from `pixp.sh` and refuses to run by hand; its list commands are
  `build/pixp.sh -p PLATFORM tool COMMAND` (list FILE, stale, status, gaps, unresolved, prime, srcorder, misc).
- **ARM64 has a last good card** (2026-12-26): `GOOD_CARD` of arm64.conf, a link to card 67. `tools/xpcardcmp.pl`
  read only `\arm` and PE32 headers, so it could not have compared an ARM64 card at all; it reads `\arm64` and
  PE32+ now, and the compare stage tells it which files the manifest has as a gap of the platform. Card 67
  against the card of the new script: 4,300 and 4,053 files, the 247 of the manifest gone, no regression.
- `build-xp.sh prime` made its stamps without ALLOW_UNRESOLVED=1, which is a part of the cache key and which
  the list's builds set: a primed tree was built again whole by the next run. Found when the first ARM64
  "components" run through `pixp.sh` compiled everything; fixed, the tree primed again (2,177 of 2,746).

Known and left: a component whose library is also published under public/internal is never taken from the
cache (the published copy is keyed by its date, which each build changes): it costs its compile time in each
pass, nothing else.

