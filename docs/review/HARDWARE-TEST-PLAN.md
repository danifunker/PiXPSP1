# Hardware test plan for the builds of 2026-12-31

Sorted by board, in the order to test: Pi 5 first, from NVMe. Each thing is tested once, on the first board
where it can be tested. A later board gets only what is different on it.

On a board only the first card of this build has run: a Pi 5 with 8 GB stopped with it from the SD card,
which is corrected in the card named below. In the ARM64 emulator the build installed to the desktop with
6 GB of memory; the correction was checked there with the DMA test driver, not on a Pi model.

## Which card

One card: the latest build. It is the review build plus the three later changes, and since 13:20 on
2026-12-31 the correction of the stop 0xA that the first card of that build gave on a Raspberry Pi 5 with
8 GB from the SD card (the HAL's new map registers and the SCSI port driver; see the end of
`docs/review/README.md`).

In `BigDisk/pixp-cards/`, with a `.sha256` beside it. It asks setup's questions.

| Card | What it is |
|---|---|
| `TEST-NOW/PiXP-arm64-TEST-2026-12-31.img` | ARM64: **the card to test** |

| `TEST-NOW/PiXP-arm32-TEST-2026-12-31.img` | 32-bit: **the card to test** (parts C and D) |
| `xp-setup-sd.deferred2-1231.img` | 32-bit: the card of the afternoon, without the exFAT folder move; kept |
| `xp-setup-sd.review-1231.img` | 32-bit: the review build without the three changes, kept; not part of this plan |
| `xp-setup-sd.sp3-handover-1230.img` | 32-bit: the card handed over on 2026-12-30 |

A Pi 5 whose picture is not in its monitor's own size: set `framebuffer_width` and `framebuffer_height` in
`config.txt` to the monitor's size (the sizes are listed there). The ARM64 card to test has the firmware for it.

Test programs: in the same folder, `TEST-NOW/tests-arm32` and `TEST-NOW/tests-arm64`. Each holds the test
programs, `runtests.cmd` and the DMA test driver `pixpdma.sys` for its port; copy the whole folder to the Pi.

**Never put the load option `DMABOUNCE` in a board's boot options.** It is for the emulators; the Pi's SD
driver does not work with it.

## The cards to test: 2027-01-02

`TEST-NOW/PiXP-arm64-TEST-2027-01-02.img` and `TEST-NOW/PiXP-arm32-TEST-2027-01-02.img`. They are the cards of 2027-01-01
(the section below holds for them as it is) with a changed kernel and `ntdll.dll`: programs that handle exceptions or jump
out of functions no longer end without a word, a `subst` no longer stops an ARM64 system (STOP 0xF4), and no program
can stop the machine with a bad stack pointer (STOP 0x1E, both ports).

Tested in the emulators on installed systems with these files put in. **The two cards themselves were started only as far
as the first screen of Setup; no installation was made from them.** Nothing has run on a board.

Once on each port, after the installation, with `xuwtest.exe` of the tests folder:

1. `xuwtest` : the last line says `0 wrong`.
2. `xuwtest stack 1` : `status c0000005: ok`, and the machine goes on. (This stopped every build before.)
3. ARM64: `subst T: C:\`, then start a program from `T:`, five times or so. `subst T: /d` at the end.

## The cards of 2027-01-01: PiXP Firewall, Wi-Fi, regional settings

`TEST-NOW/PiXP-arm64-TEST-2027-01-01.img` and `TEST-NOW/PiXP-arm32-TEST-2027-01-01.img` replace the cards of
2026-12-31 for everything below. They add the PiXP Firewall, the Wi-Fi driver with its own WPA2 key exchange
(`wifi_key_exchange` in `config.txt`), and the corrected language setup. Both installed to the desktop in the
emulators; the firewall was checked there from outside the guest on both. Nothing of it has run on a board.

Both cards were rebuilt on 2027-01-01 with six fixes: the blue screen at shutdown with East Asian languages
installed, a kernel memory fault, the "resource section" message at logon, the missing shutdown screen, and two
crashes at logon and shutdown (netman, Explorer). Both rebuilt systems were installed to the desktop in the emulators
(ARM64 from an unattended card of the same build). Checked there: port 445 closed after Setup, opened and closed with
`netsh firewall`, `netsh firewall show state`, the PiXP Firewall panel, `rasdial /?` (32-bit), and a shutdown with a console open: the
shutdown screen shows, then ARM64 powers off and 32-bit says it is safe to turn off. East Asian languages were not
installed in these runs.

**Read this first: the firewall is on after Setup.** Remote Desktop and shared folders do not answer until
allowed. To reach a board by Remote Desktop, allow it on the board once: System Properties, Remote tab, or
Control Panel, PiXP Firewall, Exceptions, tick Remote Desktop, or `netsh firewall set service remotedesktop enable`.
Setting `fDenyTSConnections` in the registry alone no longer lets it in.

Once, on the first board of each card (A for ARM64, C for 32-bit):

1. After Setup, from another computer: `ping` the board and try to open `\\board\c$`. Neither should answer.
2. Control Panel, PiXP Firewall. Three tabs; General says On. Tick File and Printer Sharing on Exceptions, OK.
   The share now opens from a computer on the same network.
3. Run `fwlisten.exe 8080` from the tests folder. A window "PiXP Firewall" asks; before answering,
   `telnet board 8080` from the other computer gets nothing. Press Unblock: it now prints `fwlisten 8080`.
4. `netsh firewall show config` lists what you did. `netsh firewall set opmode disable`, then `enable`.
5. Share a folder (right click, Sharing) on a board where File and Printer Sharing is not ticked: it is ticked
   afterwards. Allow Remote Desktop on the Remote tab: Remote Desktop is ticked afterwards. Neither was run in
   an emulator.
6. Restart and shut down with a program open: no error.

Pi 400 and Pi 4, Wi-Fi: the network of `config.txt` connects without the test lines that were added by hand
to the Pi 400's `CONFIG.TXT`; on the Pi 400 the driver does the key exchange by itself.

Regional settings: Control Panel, Regional and Language Options, Advanced, choose another language for
non-Unicode programs: no "Setup was unable to load the master information file".

## What to send back when a step is wrong

Which board, which card, which step. A photograph of the screen; for a stop, the code with its four
numbers. For a stop before the desktop, the stage: rainbow, blue menu, "Setup is loading files", blue text
setup, GUI setup, Welcome.

---

## A. Pi 5, ARM64 card

Everything that does not depend on the board is tested here, once, for the ARM64 port.

### A1. Install from NVMe

1. Start from the NVMe drive and install to it. Right: blue menu, text setup, GUI setup with its questions,
   Welcome, desktop. The firmware's NVMe code got a transfer limit and barriers and was never run; a stop
   at "Setup is loading files" would point there.
2. At the first start from the installed system, on the blue menu: F8, then Enter on "Safe Mode". Right:
   safe mode starts. Restart normally afterwards.

### A2. The test programs

Copy the folder `tests-arm64` to the system. In a Command
Prompt as an administrator, in that folder: `runtests.cmd`. It writes `results.txt`.

Right: no line with WRONG or FAIL, and:

| Program | What it shows | Right |
|---|---|---|
| `traptest teb` | the kernel no longer trusts the program's thread register | ok |
| `traptest bkpt`, `xn`, `probe`, `clock`, `div` | breakpoints, an execute fault on the shared page, the clock (100 x `Sleep(1)` near 100 to 200 ms), divide by zero | ok each |
| `tlstest` | a DLL with thread-local data loaded after the program started | `tlstest: ok` |
| `ehtest` | C++ exceptions: rethrow, nested catch, `__finally` once | 31 lines ok |
| `estest` | COM+ Events: store, find, change, remove; refusals | `estest: ok` |
| `ctest` | the kit's C run-time | `0 failed` |

Then the DMA test driver:

    copy pixpdma.sys C:\
    sc create pixpdma type= kernel binPath= C:\pixpdma.sys
    sc start pixpdma
    reg query HKLM\SYSTEM\CurrentControlSet\Services\pixpdma

`sc start` always says the driver failed to start: it runs its tests and leaves. Right: the value `Failed`
is 0. Send `results.txt`, and the `Result` value if `Failed` is not 0.

### A3. Storage

1. **NVMe:** copy a file of a few hundred MB on the system drive and compare (`fc /b`).
2. **USB, all four ports:** a keyboard, a mouse, a stick and a hub with something behind it; one device in
   each port in turn, then all at once. Right: every device works in every port. (The second USB controller:
   a device on it could answer for the wrong device.)
3. **USB stick copy:** a few hundred MB to the stick and back, compare.
4. **exFAT stick:** copy files to it, move a folder into another. Save a large file, then a much smaller
   one over it under the same name; empty a file (`type nul > file`). Safely remove, plug in again. Right:
   the new lengths, the free space back, no "needs to be checked".
5. **exFAT, pulled out:** save a smaller file over a large one and pull the stick out at once, without safe
   removal. Right: after the check the file is the old or the new one.
6. **Two identical USB sticks** (same serial number), if you have them: both plugged in. Right: both
   appear. Before: a stop 0xCA.
7. **PiXP Disk Management:** open it, plug an empty stick in: the picture refreshes by itself. With the
   tool open, repartition the stick from `diskpart` in another window, then delete a partition in the tool
   without Refresh. Right: it says the disk has changed and does nothing.

If the Pi 5 has 8 GB, steps 1 and 3 and the network copy of A4 are also the test of the HAL's map registers
(memory above what a device can address). A wrong byte in a copy, or a stop 0x2E, 0x7A or 0x77, would point
there. With 4 GB that part is tested in B or E.

### A4. Network

1. Wired: an address by DHCP, a page in Internet Explorer.
2. Copy a large file to and from a share of another computer and compare.
3. Wireless, if config.txt names a network: an address and a page.
4. Remote Desktop into the system from another computer, and out of it.

### A5. Programs

1. WordPad, Paint (open a JPEG), Internet Explorer on a page with script, Windows Media Player with a
   file, Help and Support Center, Computer Management.
2. Open a `.zip` in Explorer, drag a file out, drag a folder in.
3. `cscript eventquery.vbs /?` in `\WINDOWS\system32`: text comes out. A script with an error in it prints
   the error with file and line.
4. An x86 program you used before, and an x86 installer that uses Windows Installer (Office 2003 setup was
   the test before).
5. From `\NT4APPS` and `\PIXPPORTS`: 7-Zip, Notepad++, FileZilla, one game.
6. A USB keyboard's Caps Lock and Num Lock lights follow the keys.

### A6. Over time

1. Log off and on again as the limited user "User".
2. Leave it running an hour with a program open, then use it: no stop, the clock is right.
3. Shut down from the Start menu: it powers off, and the next start does not check the disk.

### A7. The SD card instead of NVMe

Only this, not a second pass of A2 to A6:

1. Install from the SD card to the SD card. Right: the desktop.
2. Copy a file of a few hundred MB on the card and compare. (The SD driver's waits and its recovery after
   an error were changed.)

---

## B. Pi 4 or Pi 400, ARM64 card

What is different from the Pi 5: the processor (one change of the review did not start on a Cortex-A72
until it was corrected), the SD and Ethernet devices, and the display and sound devices.

1. Install from the SD card. Right: the desktop.
2. `traptest clock` from the test folder. Right: ok. (The only test program whose result depends on the
   board.)
3. Copy a file of a few hundred MB on the SD card and compare.
4. Wired network: an address, a page. Unplug the Ethernet cable while copying a large file from a share and
   plug it in again. Right: the copy stops with an error or goes on; the system does not hang.
5. `ddtest d3d8hal 10` from the test folder. Right: a picture, and a frame rate not clearly lower than
   before. **The number of frames in 10 seconds from this card and from the card of 2026-12-30 is what I
   need**: the Direct3D device now hands its OpenGL context over at every call, which is not measured on a
   board.
6. An OpenGL program you used before: start it twice at once, close one. Right: the other goes on.
7. Sound plays; change the volume and the output device in Control Panel while it plays.
8. Shut down: it powers off.
9. With 8 GB only, and if the Pi 5 had less: copy a few hundred MB to a USB stick and to a share and
   compare (the map registers).

---

## C. Pi 4 or Pi 400, 32-bit card

Everything that does not depend on the board, once, for the 32-bit port. Its kernel, HAL, run-time and
x86 translator are other code than ARM64's, so these are not repeats of A.

1. Install from the SD card. Right: the desktop. On the blue menu, once: F8, Enter on "Safe Mode" (Enter
   used to do nothing there on this port).
2. `runtests.cmd` from the folder `tests-arm32`, as A2, and the DMA test driver in it.
3. Copy a few hundred MB on the SD card, to a USB stick and to a share, and compare. With more than 1 GB of
   memory this is also the test of the map registers on this port.
4. exFAT stick: A3 steps 4 and 5.
5. `ddtest d3d8hal 10`, the frame count as in B5; sound plays.
6. An x86 program you used before (Box86 here), and one program each from `\NT4APPS` and `\PIXPPORTS`.
7. WordPad, Paint with a JPEG, Internet Explorer on a page with script, a `.zip` in Explorer.
8. Shut down: it says it is safe to turn off, and the next start does not check the disk.

Not repeated here: Disk Management, the script host, Remote Desktop, the two identical sticks (the same
source on both ports, tested in A).

## D. Pi 3 or Pi 2, 32-bit card

1. Install. Right: the desktop.
2. `traptest clock`. Right: ok.
3. Copy a few hundred MB on the SD card and compare.
4. Wired network (and wireless on a Pi 3): an address, a page.

## E. VMware Fusion or UTM, ARM64 (VMDK or qcow2)

1. Install with the virtual machine given 4 GB or more. Right: the desktop.
2. Copy a few hundred MB on the disk and to a share and compare. (The map registers, if no 8 GB board was
   tested.)
3. Shut down: it powers off.
