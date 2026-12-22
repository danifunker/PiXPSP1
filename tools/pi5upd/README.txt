PiXP update of 2026-12-22 for the Raspberry Pi 5, ARM64
=======================================================

For an ARM64 system on a Raspberry Pi 4 or 5 installed from card41. What the emulators can show was tried
there (the Pi 5 machine with 8 GB and an RP1 model, the Pi 4 machine); nothing of it has run on a board.

What it changes
  - Memory: a Pi 5 gives Windows all of its memory (it gave 512 MB). The kernel sizes nonpaged pool as
    Windows Server 2003 does: before, every ARM64 machine of 496 MB or more set 256 MB aside for page
    tables it never used (a Pi 4 of 1 GB had 268 MB available at the desktop, now 524 MB).
  - Shutdown: a Pi 5 shows "It is now safe to turn off your computer", as the other boards do. Tried.
  - Ethernet on a Pi 5 (the RP1's controller). Tried in the emulator: address by DHCP, ping, names.
    With its interrupt (through the RP1's MSI-X and the Pi 5's MSI controller): a ping of the gateway
    answers in under 1 ms there. A timer looks at the controller each 10 ms as well, so the adapter
    works, slower, should the interrupt not arrive on a board.
  - HDMI sound on a Pi 5. Not tried: the emulator has no HDMI audio. The driver starts there.
  - Wireless on a Pi 5 (the same chip as the Pi 4's, on another controller). Not tried: the emulator has
    no chip. The driver reaches the controller there. The network is set in config.txt as on a Pi 4:
        wifi_ssid=MyNetwork
        wifi_password=my passphrase

What is in it
  arm64\          ntoskrnl.exe and ntkrnlmp.exe (the same multiprocessor kernel), hal.dll,
                  bcmeth.sys, bcmsound.sys, bcmwlan.sys, raspinet.inf
  arcfw64.bin     the firmware, for the card's first partition
  pi5upd.cat      the catalog of the files in arm64\, signed with the port's key
  update.cmd      installs; keeps what it replaces as ntoskrnl.before-1222, hal.before-1222 (system32)
                  and arcfw64.before-1222 (first partition); writes update.log beside itself
  pixpcat.exe     adds the catalog

How to install
  1. Put this folder on the card's first partition (the FAT one: any computer can write it) or on a USB stick.
  2. In Windows, as Administrator: Start, Run, C:\pi5upd\update.cmd (or where the folder is).
  3. Restart. Windows finds the new devices by itself after the restart (give it a minute).

What to look at, and what to send back if something does not work
  - Task Manager, Performance: Physical Memory, Total (about 8 GB on an 8 GB board).
  - ipconfig /all in a command prompt: "Raspberry Pi Ethernet" with an address.
  - Sound: with debug_sound=1 in config.txt the driver writes C:\SOUND.LOG.
  - Wireless: with debug_wifi=1 in config.txt the driver writes C:\WLAN.LOG (a failed join is noted
    there without it too).
  - The serial output of the firmware (UART) has a line each for the RP1, the Ethernet address, the
    audio channel and the wireless pins.
