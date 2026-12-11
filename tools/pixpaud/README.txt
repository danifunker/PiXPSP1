PiXP update of 2026-12-11: WDM audio and USB audio, 32-bit ARM
================================================================

For an installed 32-bit system. Tried in the emulator (Pi 3, QEMU's USB sound device) on the installation of
2026-12-03: update.cmd, a restart, the device plugged in, test.cmd; sound came whole. None of the USB audio
code has run on a board yet.

What is in it
  arm\            the WDM audio stack of XP built for the port (portcls, sysaudio, kmixer, wdmaud, swmidi,
                  splitter, drmk, the KS filters, ksproxy.ax), usbaudio.sys, usbccgp.sys (the parent of a
                  composite USB device), usbd.sys, bcmusb.sys (the port's USB driver, now with isochronous
                  transfers) and wdmaudio.inf without the two drivers that have no source (aec.sys, dmusic.sys)
  pixpaud.cat     the catalog of these files, signed with the port's key
  update.cmd      installs: adds the catalog, copies the files to the Windows source (C:\arm) and the USB
                  driver to system32\drivers. It keeps the old USB driver as bcmusb.before-audio.sys.
  test.cmd        the test, after the restart: writes test.log
  sndtest.exe, devcon.exe, pixpcat.exe   the test programs

How to install
  1. Copy this folder to the Pi (a USB stick, the network) and open a command prompt as Administrator.
  2. Run update.cmd. It ends with "Done."; update.log has the details.
  3. Restart.
  4. When Windows is up, plug in a USB sound device. It should install by itself, with no wizard: "USB
     Composite Device" and "USB Audio Device" in Device Manager. (Known: if the device is already plugged in
     while Windows starts for the first time after the update, only "USB Composite Device" appears; after one
     more restart, or after pulling the device and plugging it in again, the audio device is there too.)
  5. Run test.cmd and send back test.log (and update.log), with what was heard. test.cmd tries more device
     numbers than a machine may have: "FAILED (2)" at waveOutOpen and "no DirectSound device" for a number
     that is not there are expected. What is to be heard:
       a tone of one second (twice or three times, once for each sound device),
       three piano notes,
       a tone of two seconds.

What to look for
  - Does the device install without a question?
  - Is the sound whole, or does it stutter, crackle or stop?
  - Play something longer (a .wav in Sound Recorder, a few minutes): does it stay whole?
  - Stop and start again several times.
  - Do keyboard, mouse, network and a USB stick still work while sound plays?
  - With a USB microphone or headset: does "sndtest rec" in test.log say ok, and does Sound Recorder record?

The three kinds of board use three different pieces of code, so each is worth a test:
  Pi Zero, A+           the device on the board's one port          (this path ran in the emulator)
  Pi 2, Pi 3            the device behind the hub of the board      (never run on a board)
  Pi 4                  the xHCI controller                         (never run at all)

If the system does not start after the update
  The USB driver is also the keyboard's. Put the card into another computer and copy
  WINDOWS\system32\drivers\bcmusb.before-audio.sys over WINDOWS\system32\drivers\bcmusb.sys.
