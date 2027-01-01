# Gaps

What is open in PiXPSP1, as of 2026-12-31. Remove an entry when it is closed; git keeps the history.

- What XP has that a card does not, file by file, and what was left out on purpose:
  [`MISSING-COMPONENTS.md`](MISSING-COMPONENTS.md).
- Work ready to be picked up: [`clanker/resumes`](clanker/resumes/README.md).
- Until 2026-12-28 this file was a log of 5,169 lines. Comments and documents that point to an entry of it by date or
  name mean that log: `git show 5440c1e6:GAPS.md`.

This list was made by reading that log against the code, the manifest and the built files. Nothing was run
again for it. The dates are those of the last finding.

## Faults

| Where | What is wrong | Seen |
|---|---|---|
| 32-bit HAL | The DMA scatter/gather code is the ARM64 port's since 12-31 (one file for both), which handles a chain of buffers. Not run with a chain on 32 bits, and the map registers were never forced on there: the port has no way to pass `DMABOUNCE` short of the firmware's stored variables | 12-31 |
| Pi 5 | The screen size is the one of `framebuffer_width` and `framebuffer_height` in `config.txt`, set by the ARC firmware at the start (twelve sizes, run with one monitor at 1280x1024). Display Properties still offers that one size. Not on the chip's D0 stepping. The video format packet stays the boot firmware's. [Resume prompt](clanker/resumes/pi5-scaler-handover.md) | 12-31 |
| Build | Components built four at a time read headers and libraries a neighbour is still writing: some 20 to 30 fail in each full build and have to be built again singly; `enduser/stuff/oledbdll` writes its import library over the GUID library `oledb.lib` of `build/make-xpguidlibs.sh`; `build-xp.sh unresolved` does not run on the ARM64 tree | 12-31 |
| HAL test option | `DMABOUNCE=ALL` puts map registers on adapters of 64-bit SCSI miniports too, which no HAL does and the port driver does not expect: the NVMe boot disk is not found. Use `DMABOUNCE` | 12-31 |
| Pi 5 | The processor clock reads 1500 MHz. Not looked into | 12-28 |
| x86 programs | Exceptions that differ from XP: a failed `xchg` is reported as a read, not a write (both ports); a divide overflow as divide by zero, C0000094 for C0000095 (32-bit); the address of a failed BCD store is 8 too high (ARM64) | 12-29 |
| Remote Desktop, boards | The console can come back at 640x480. `bcmvideo` now records the mode it was asked for and its answer; the next time it happens, that says why. [Map](clanker/docs/remote-desktop-map.md), section 6 | 12-29 |
| Remote Desktop, a board | A connection dropped once after about 90 s without input. No timer of XP's explains it | 12-28 |
| 32-bit, old installations | Users whose first logon was before the RPC fix of 2026-12-28 have no theme settings, and get Windows Classic at logon since 2026-12-29 (before, the Welcome screen's theme). Choosing the Windows XP theme once in Display Properties cures it (tried). New users are fine | 12-29 |
| ARM64 programs | OpenTTD ends as it starts: its MIDI driver, or the MIDI output under it. `ttd.exe -m null` starts | 12-28 |
| ARM64, Pi | The time is not kept over a power-off: the HAL has no firmware variables (`halmisc.c`) A Pi 5 has a clock that keeps running when a battery is fitted, which is optional: when this is done the clock is used if it is there and answers, and nothing waits for it or needs it (user, 2026-12-30) | 12-30 |
| ARM64 | A crash dump on the SCSI rig stops with 0xBE inside the dump driver | 12-10 |
| Review of 2026-12-30 | Findings of the whole-tree review that are not fixed yet: [`docs/review/README.md`](docs/review/README.md), the rows marked open | 12-30 |
| Static C run-time on 32 bits | `libcmt.lib` and `libc.lib` of the 32-bit tree are those of the NT 4.0 build (`obj/um`), made outside this build. Their C++ frame handler is the one from before 12-31: a program linked with them and not with `msvcrt.dll` still unwinds the frames below a catch twice on a rethrow | 12-31 |
| MMC | `mmc` with a console file that is not there says "MMC cannot open the file..." on ARM64 and "The selected file cannot be found" on 32 bits; XP says the first | 12-31 |
| Script host | `CreateObject("Shell.Application")` fails in a script (`Scripting.FileSystemObject` and the others work) | 12-31 |
| COM+ Events | The service still loads a user's hive with a row locked (`docs/review/README.md`, 5c) | 12-31 |
| RPC on 32-bit ARM | A float or double passed by value to `NdrClientCall2` by a `[call_as]` proxy or a client stub is not found (it is in a floating point register, not among the homed arguments); asynchronous calls and the call frame interceptors do not place their arguments either | 12-31 |
| XML libraries | libxml2 2.12.10 and libxslt 1.1.43 (`third_party/wine/libs`), behind `msxml3.dll`: CVE-2025-7425 (a use after free through attribute types) is not fixed; its mitigation upstream is for a newer libxml2 | 12-31 |
| GPL list | The ARM64 GPL games name a source without their ARM64 changes (`GPL-COMPONENTS.txt`; the forks and commits are to be named) | 12-31 |
| Pi 4 OpenGL | A window of 16-bit colour is drawn as 32-bit (two pixels as one, wrong colours); not seen on a board | 12-31 |
| x86 programs | The registers of another x86 thread: an x86 debugger cannot read or set them on either port (another process is refused), and on ARM64 a thread suspended inside translated code shows the registers of its last exit from it, so an x86 program that suspends its own threads and scans their stacks (a garbage collector, a profiler, a crash reporter) reads the wrong place (`wow64/box64/glue.c`, `arm32/dll/thunk.c`) | 12-31 |
| Installer | SP3 gives a product its `UserData\<SID>\Products\<code>\Patches` key, with an empty `AllPatches`, when it is published; the port when its first patch is registered. So a product that is only advertised to another user is not among those `MsiEnumProductsEx` lists for S-1-1-0 (the caller's own are, since 2026-12-30) | 12-30 |
| Setup, ARM64 | Two x86 DLLs do not register during setup, on every card since before the SP3 functions: `activeds.dll` asks the OLE DB root binder of MDAC for its provider mappings before the x86 MDAC is registered (80040154; its own keys are written, and it registers when run again later), and `iasrecst.dll` runs the upgrade of the IAS database, of which the x86 side has none (a C++ exception) | 12-30 |
| ARM64 | Interfaces that pass an address or handle as `__int3264` between two native processes cut it to 32 bits. One was corrected (`shpriv.idl`); the others were not searched for | 12-22 |
| ARM64 | Drivers that reach device registers through a plain structure pointer can be miscompiled. One was corrected (e100bex); the rest were not searched | 12-11 |
| ARM64 | COM calls through the interceptors lose `float` and `double` arguments | 12-06 |
| ARM64 emulator | Quake ends when its first demo starts (x18, the TEB, is overwritten). Not on a board | 12-22 |
| Sound | HDMI sound is about 0.2 to 0.3 s late behind the driver. Not explained | 12-22 |
| Sound | Programs with wave buffers shorter than about 40 ms run slow through the kernel mixer | 12-22 |
| Setup | Repairing an existing installation from the card failed: the upgrade lists named files the port lacks. Not tried since | 11-25 |
| Shutdown | Takes about a minute on boards: a service is not stopping. Which one is not known | 11-30 |

### Seen, not reproduced

- Explorer gone after a logon, twice (2026-11-27 and 28).
- A USB HID device with selective suspend on stopped ARM64 (0xA in KeInsertQueueApc, 2026-12-09).
- On a Pi 4: a folder's context menu drawn black below its third item, and Explorer restarting between `driver.cab`
  and a folder (2026-12-01).
- `tasklist /fi` answering that no task matches, twice (2026-11-27).

## Missing features

**Source is in a tree, not built or not finished**

- **Printers.** None of the CD's list can be installed: about 120 resource DLLs and 3,534 data files.
- **Crash reports.** No Dr. Watson, `ntsd` or `savedump`: `dbgeng.dll` needs an ARM and an ARM64 machine, a
  disassembler and a stack walk. `dbghelp.dll` reads no program database.
- SNMP, IrDA, DirectPlay, the application
  compatibility shims, smart card readers.
- **Images that link with names unresolved**, so they stay off the cards: 46 on 32-bit, 36 on ARM64
  (`grep 'gap:unresolved' build/manifest/files.tsv`), among them `bootcfg.exe`, `packager.exe`, `rasppp.dll` and the
  Connection Manager.
- **ARM64:** resume from hibernation, the kernel's boot debugger, message signalled interrupts, a kernel stack
  overflow check.

**To be written, because no tree has the source**

- **COM+**: the catalog (`clbcatq`, `comadmin`, `catsrv`), most classes of `comsvcs`, MSDTC. This also causes the VSS
  8193 errors in the event log, and no shadow copy can be made.
- **OOBE** (`msobmain`): setup makes no account but Administrator.
- **exFAT format and chkdsk.** The file system itself works.
- **TLS 1.1 and 1.2, and elliptic curve certificates.** Many HTTPS sites refuse a connection. A GPL library was
  declined for this (2026-12-19).
- **IKE** for IPsec: the service runs and permit and block filters work, but nothing is negotiated.
- **Network Location Awareness** (the service `nla`, which tells programs which network the machine is on). XP has it in
  `mswsock.dll`; the port's `mswsock.dll` has no `ServiceMain`, and neither the XP nor the 2003 tree has the source (only
  `net/inc/nlasvc.h` and programs that use it). The service is registered and was never started (1077), and `netman`
  seems to fail to register with it at each logon, without harm since 2027-01-01. Without it the group policy for the
  firewall and connection sharing does not follow the network. Left for now (user, 2027-01-01).
- **PiXP Firewall** (the port's own firewall in the shape of SP2's; `ported/net/rras/ip/nathlp/natsvc/fwpolicy.cpp`):
  - group policy (`SOFTWARE\Policies\Microsoft\WindowsFirewall`) is not read;
  - no switch per connection: on is on for every LAN connection;
  - remote administration opens TCP 135 and 445 only, not the ports RPC servers pick;
  - the security log of SP2 (`pfirewall.log` settings of the policy) is not written;
  - `netsh firewall` has the commands of SP2 except `show logging`, `set logging`, `set multicastbroadcastresponse`
    and an exception for one connection (`interface=`);
  - of the private `Icf*` exports of SP3's `hnetcfg.dll` only the five the Winsock provider needs are there, with
    arguments of the port's own;
  - a socket handed to another process keeps its opening only while the process that called `listen` has it open;
  - x86 programs on ARM64: not run, and their Winsock provider did not link in the x86 tree, so a listening x86
    program may not be known to the firewall;
  - not run on a board.
- **Disk Management** (the Logical Disk Manager). `diskpart` is ReactOS's; PiXP Disk Management is the port's own.
- WordPad's text converters, page transitions of Internet Explorer (`dxtrans`, `dxtmsft`), echo
  cancellation and the kernel DLS synthesizer, the shader assembler of D3DX 8.

**Known limits of what is there**

- Functions of Service Pack 3 ([list](docs/SP3-EXPORTS.md)): 30 are left out, most of them because the service behind
  them is missing. On the 32-bit port x86 programs have none of them: their DLLs are the files of the SP1 CD. The setting
  for data execution prevention is kept but not enforced for x86 programs, and the audit policy for single users is
  stored but not followed.
- Firewall (Internet Connection Firewall): Internet Connection Sharing and the network bridge are built with it and
  not tested. Its settings do not change with the network (Network Location Awareness, above).
- Remote Desktop: with switching of users off, a smart card logon is handed to session 0 without the card's name.
- `oleaut32` (Wine's) loads no GIF, JPEG or PNG through `OleLoadPicture`. GDI+ has no TIFF, and draws Arabic, Hebrew,
  Indic and Thai text without their shaping.
- MFC on ARM64 lacks the 64-bit ODBC lengths. DAO does not work on either port.
- USB: network adapters with a chip of their own (ASIX, Realtek) have no driver. Cameras: uncompressed video only.
- SDR50 and SDR104 with tuning are not used on the SD card.
- VMware Fusion: no guest information or `vmrun`, no file copy or drag and drop, one screen, slow shared folders.
- The SDK has no C++ threads, `<filesystem>`, `thread_local` or `/MD`.
- The kernel and HAL review left parts unread: [`docs/REVIEW-KERNEL-HAL.md`](docs/REVIEW-KERNEL-HAL.md), "Not done".

**For the owner to decide:** Indexing Service, Message Queuing, UPnP. Nothing of them is built.

## Not tried on a board

Works in an emulator, or is written and could not be tried there:

- USB network adapters and tethering (Remote NDIS)
- USB sound on a Pi 2, 3 or 4, and recording from USB
- the faster SD modes on a Pi 3 and Zero 2 W (`sd_mode=dma`, `sd_mode=fast`)
- the fast SD path of the 32-bit port on a Pi 4 or 400
- Office 2003 on the 32-bit port; its activation on either port
- NVMe drives of 4096-byte sectors, and drives behind a PCI Express switch
- the temperatures and fan speed of PiXP Hardware Sensors, against a second thermometer
- the Recovery Console with a USB keyboard
- Remote Desktop as rebuilt on 2026-12-28, Remote Assistance and the Terminal Services panels

Tried nowhere: Remote Desktop on a member of a domain; `chkdsk`, compression and encryption of NTFS on ARM64; exFAT files above 4 GB and volumes above
32 GB; IPv6 beyond `ping6 ::1`; a kernel debugger attached to either port.

## Left out on purpose

Not gaps: Windows Update, Windows Media Player, MDAC and Jet, NetMeeting, HyperTerminal, Phone Dialer, Chat, Spider
Solitaire, the Internet Connection Wizard, Outlook Express, BITS, Flash, VML, the Search Assistant, 16-bit programs, NetWare, scanners and cameras (WIA),
IEEE 1394, optical drives other than a virtual machine's, product activation. The decisions are in
[`MISSING-COMPONENTS.md`](MISSING-COMPONENTS.md) and [`sources-and-scope.md`](clanker/docs/sources-and-scope.md).
