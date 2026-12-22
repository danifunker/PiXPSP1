PiXP update of 2026-12-22: Pi 5 memory, ARM64
==============================================

For an ARM64 system on a Raspberry Pi 4 or 5 installed from card41. Tried in the emulators (the Pi 5 machine
with 8 GB, the Pi 4 machine); on a board by nobody yet.

What it changes
  - A Pi 5 gives Windows all of its memory (it gave 512 MB): the firmware reads the board's memory from the
    device tree of the boot firmware.
  - The kernel sizes nonpaged pool as Windows Server 2003 does. Before, any ARM64 machine of 496 MB or more
    set 256 MB aside for page tables it never used (a Pi 4 of 1 GB: 268 MB available at the desktop before,
    524 MB after).
  - A Pi 5 shows "It is now safe to turn off your computer" after a shutdown, as the other boards do.
    (Not tried: the emulated Pi 5 has no keyboard to shut it down with.)

What is in it
  arm64\          ntoskrnl.exe and ntkrnlmp.exe (the same multiprocessor kernel), hal.dll
  arcfw64.bin     the firmware, for the card's first partition
  pi5upd.cat      the catalog of the files in arm64\, signed with the port's key
  update.cmd      installs; keeps what it replaces as ntoskrnl.before-1222, hal.before-1222 (system32)
                  and arcfw64.before-1222 (first partition); writes update.log beside itself
  pixpcat.exe     adds the catalog

How to install
  1. Put this folder on the card's first partition (the FAT one: any computer can write it) or on a USB stick.
  2. In Windows, as Administrator: Start, Run, C:\pi5upd\update.cmd (or where the folder is).
  3. Restart. Task Manager, Performance, shows the memory under Physical Memory, Total.
