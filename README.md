# PiXPSP1: Windows XP SP1 on the Raspberry Pi

Windows XP SP1 ported to ARM and built from source. XP's own Setup installs it from an SD card, and you
end up at the Welcome screen and the XP desktop.

There are two ports:

| Port | Runs on |
|---|---|
| **ARM64** | Raspberry Pi 4, 400 and 5; QEMU/UTM virtual machines; VMware Fusion on Apple Silicon |
| **32-bit ARM** | Raspberry Pi 2, 3, Zero 2 W, 4 and 400 |

It is the sibling of [PINT](https://github.com/tenox7/PINT) (NT 3.5 and NT 4.0 on the Pi), whose ARC
firmware, HAL and board drivers it began from.

## What works

- Ethernet, and Wi-Fi set up in `config.txt`
- Sound, USB keyboards, mice, hubs and storage, the SD card at full speed
- Remote Desktop, file sharing, Internet Explorer 6
- PiXP Firewall, on from the first start: [what it does and how to switch it off](#pixp-firewall)
- OpenGL (Mesa) and Direct3D 8
- x86 programs: Office 2003 installs and runs
- Raspberry Pi 5: NVMe drives (install onto one, start from one, copy the card to one), fan control
- Bundled tools in the **PiXP Apps** menu: PiXP Disk Management, PiXP Hardware Sensors, PiBGInfo, WinCDEmu
- Other programs and games in the Start menu, among them 7-Zip, Notepad++, PuTTY, FileZilla, Doom and Quake:
  [the list, with pictures](docs/INSTALL-GUIDE.md#5-the-programs-that-come-with-it)

Product activation is not part of the port. Windows Update is not included.

## Installing on a Raspberry Pi

You need an SD card of 8 GB or more, a Raspberry Pi from the table above with a keyboard, mouse and
HDMI monitor, and your own Windows XP Professional product key.

**Boards used for development.** The Pi 5 work, NVMe included, is done on a **Raspberry Pi 5 Model B,
8 GB (board revision 1.0, code `d04170`)**, with an M.2 drive on a 52Pi adapter board. The port has also run
on a Pi 4 Model B (1 GB), Pi 3, 3 A+ and Zero 2 W. Other memory sizes and adapter boards should work but
have had less testing.

### 1. Write the SD card

Take the installer image for your board: the file ending `-nokey.img`, `pixp64-...` for ARM64 or
`xp-setup-sd...` for 32-bit. Write it to the card with Raspberry Pi Imager ("Use custom"; skip its
customisation settings), balenaEtcher, or `dd`. There is no need to expand the image: Setup uses the rest
of the card.

### 2. Optional: settings before the first start

The card's first partition opens on any computer. Two files there are worth a look:

- **`config.txt`**: screen size, Wi-Fi name and password, sound output. Each setting has a comment.
- **`PRODUCT-KEY.TXT`**: how to put your key into the answer file so Setup does not ask for it.
  If you skip this, Setup asks for the key on its "Your Product Key" page.

### 3. Start the Pi and run Setup

A blue menu appears and starts **Windows XP Setup** by itself after 10 seconds.

1. **Text part.** Press Enter at the welcome page and F8 to accept the licence. Setup then lists the
   disks. Pick the **unpartitioned space** on the card, press Enter, and choose **NTFS (Quick)**
   (the first line, not the one highlighted). Leave the existing first partition alone: it holds the
   setup files. Setup copies its files and restarts.
2. **Graphical part.** Answer the wizard: region, your name, product key, computer name, administrator
   password, time zone, network.
3. The Pi restarts into Windows.

[`docs/INSTALL-GUIDE.md`](docs/INSTALL-GUIDE.md) goes through every screen, with pictures of the partitioning.

Leave the card in: Windows runs from it.

### Raspberry Pi 5: installing on an NVMe drive

Write an SD card as above, connect the drive with the power off, and start from the card. The blue menu
has two lines, `PCIe1` and `NVMe`, that show whether the drive was found. Then choose one of these:

**A. Windows on the drive, card stays in.** Let Setup start. In its list of disks pick the unpartitioned
space of the NVMe drive instead of the card. The Pi still starts from the card, so leave it in.

**B. No card at all.** This erases the whole drive.

1. On the blue menu choose **Copy this card to the NVMe drive** and answer `Y`. Do this before you install
   Windows.
2. When the copy is done, switch off, take the card out, and start again. Setup now runs from the drive.
3. Install into the drive's unpartitioned space, as in step 3 above.

**Making the Pi 5 start from NVMe.** Route B needs a boot loader that tries the drive. The recommended way to set it
is Raspberry Pi Imager:

1. Put a **spare** SD card in your computer; it will be erased. Do not use the PiXPSP1 card.
2. In Imager choose the Raspberry Pi 5, then **Misc utility images > Bootloader (Pi 5 family) > NVMe/USB Boot**
   ("Boot from NVMe before trying USB and then SD Card"), and write it to the spare card.
3. Start the Pi from that card and wait until the green light blinks steadily (a connected screen turns green).
   Switch off and take the card out.

Do this after the copy: from then on a drive that already holds a bootable system starts before the SD card.

If the drive is still not found on an adapter board that is not a HAT+, also add `PCIE_PROBE=1` with
`sudo rpi-eeprom-config --edit` in Raspberry Pi OS.

Drives with 4096-byte sectors work with A but not with B.

## Virtual machines

The ARM64 image (`pixp64-...-nokey.img`) is also the installer for virtual machines. Make it into a larger
virtual disk, attach that disk, and Setup installs Windows into the added space.

The virtual machine is always an **ARM64** one. On an Apple silicon Mac or an ARM64 Linux machine it can run at
near full speed. On an x64 PC, QEMU translates every instruction, so it works but is slow.

### 1. Make the disk

You need `qemu-img`. It comes with QEMU (`brew install qemu` on a Mac, `qemu-utils` on Debian and Ubuntu, the
QEMU installer on Windows). Work on a copy, because the first command changes the file:

```
cp pixp64-pi-setup-nokey.img pixp.img
qemu-img resize -f raw pixp.img 32G
```

Use 16G or more. The new space must stay unpartitioned; the disk file grows only as it is used. Then convert it:

| For | Command | Makes |
|---|---|---|
| QEMU (x64 or ARM64 host), UTM | `qemu-img convert -f raw -O qcow2 pixp.img pixp.qcow2` | `pixp.qcow2` |
| VMware Fusion | `qemu-img convert -f raw -O vmdk pixp.img pixp.vmdk` | `pixp.vmdk` |

`pixp.img` can be deleted afterwards.

### 2. Settings for every hypervisor

| Setting | Use |
|---|---|
| Machine | ARM64 (aarch64) with UEFI firmware |
| Disk | the converted file, on **NVMe** (not VirtIO, SCSI or SATA) |
| Memory, processors | 2 GB and 2 to 4 cores; 1 GB is enough |
| Network | Intel **e1000e** (82574L); there is no VirtIO network driver |
| Keyboard, mouse | USB 3 (xHCI) |
| Display | `ramfb` in QEMU, `virtio-ramfb` in UTM, the default in Fusion |

### QEMU on an x64 computer

```
qemu-system-aarch64 -M virt -cpu cortex-a72 -smp 4 -m 2048 \
    -bios edk2-aarch64-code.fd \
    -drive if=none,id=hd,format=qcow2,file=pixp.qcow2 -device nvme,drive=hd,serial=pixp \
    -device ramfb -device qemu-xhci -device usb-kbd -device usb-tablet \
    -nic user,model=e1000e
```

`edk2-aarch64-code.fd` is the UEFI firmware that comes with QEMU. On Debian and Ubuntu install
`qemu-efi-aarch64` and use `-bios /usr/share/qemu-efi-aarch64/QEMU_EFI.fd`.

### QEMU on an ARM64 computer

Use the same command with the host's own processor. Replace `-M virt -cpu cortex-a72` with:

| Host | Options |
|---|---|
| Linux with KVM | `-M virt,gic-version=host -accel kvm -cpu host` |
| Apple silicon Mac | `-M virt -accel hvf -cpu host` |

These two have not been tested with the port. If one stops, go back to the x64 command, which also works on
ARM64 hosts.

### UTM

1. **Create a New Virtual Machine > Virtualize > Other**, and skip the ISO (boot device "None"). Set the
   memory and cores, accept any disk size, and tick **Open VM Settings** at the end.
2. **System:** architecture ARM64 (aarch64), system `virt`; **QEMU:** UEFI Boot on.
3. **Drives:** delete the drive UTM made. Choose **New > Import**, pick `pixp.qcow2`, and set the interface to
   **NVMe**.
4. **Display:** `virtio-ramfb`. **Network:** card "Intel 82574L Gigabit Ethernet" (`e1000e`). **Input:** USB 3.0
   (XHCI).
5. Save and start. If it stops under "Virtualize", make the machine with **Emulate** instead: slower, but nearer
   to what was tested.

### VMware Fusion

For Apple silicon Macs. Developed on an M4.

1. **File > New > Create a custom virtual machine**, and choose **Other > Other 64-bit Arm**.
2. At the disk step choose **Use an existing virtual disk** and pick `pixp.vmdk`. If Fusion does not offer it, let
   it make a disk, then in **Settings** remove that one and add `pixp.vmdk` as an existing disk.
3. Before the first start open **Settings**, select the hard disk, and under Advanced options set the bus type to
   **NVMe**. On SATA or SCSI the firmware finds nothing to start.
4. Set 2 processors and 2 GB of memory, and start.

### 3. Run Setup

Setup starts by itself and runs as on a Pi ([step 3 above](#3-start-the-pi-and-run-setup)): pick the
**unpartitioned space**, choose NTFS (Quick), and let it restart by itself.
[`docs/INSTALL-GUIDE.md`](docs/INSTALL-GUIDE.md) shows every screen of an installation in QEMU.

### The 32-bit card in QEMU

QEMU's Pi machines do not run the Pi's own start-up from the card, so the firmware is given to QEMU
directly. The card has it for this purpose as `arcfw.elf`. Copy that file off the card's first partition,
grow a copy of the image to a power of two (`truncate -s 4G`), and run a QEMU built with the patches in
[`build/qemu`](build/qemu):

```
qemu-system-aarch64 -M raspi3b -cpu cortex-a53,aarch64=off -m 1G \
    -kernel arcfw.elf -drive if=sd,format=raw,file=card.img \
    -device usb-kbd -device usb-tablet -serial stdio
```

## Good to know

- **Screen size.** `framebuffer_width` and `framebuffer_height` in `config.txt` set the size for the
  menu and Setup. After that, change it in Display Properties.
- **Drive letters.** C: is the card's small first partition with the setup files; Windows installs
  to D:. On the 32-bit card, `grow_volume=1` in `config.txt` grows C: to the whole card so Windows can
  be installed on C: itself.
- **Either HDMI port** of a Pi 4 or 400 works. Plug the monitor in before power.
- **Troubleshooting.** `fw_log=1` in `config.txt` writes the firmware's start-up messages to `FWLOG.TXT`
  on the card. Other switches (`sd_mode`, `usb_trace`, `debug_wifi`) are described in the file.

## PiXP Firewall

Windows XP SP1 has a firewall that is off unless you switch it on for one connection at a time. PiXP
replaces it with its own firewall, made to work like the Windows Firewall of Service Pack 2. It is
not Microsoft's, which is why it has its own name.

- **It is on after Setup**, for every network connection. Programs on the Pi reach the network as
  before. Other computers cannot reach the Pi unless you allow it.
- **What this blocks until you allow it:** shared folders and printers, Remote Desktop, and any
  program on the Pi that waits for connections, such as a game server or an FTP server.
- **Allowing something:** open **PiXP Firewall** in Control Panel and tick it on the Exceptions tab
  (File and Printer Sharing, Remote Desktop), or add a program or a port there. Each exception can be
  limited to your own network or to a list of addresses.
- **Two things allow themselves:** sharing a folder ticks File and Printer Sharing (for your own
  network only), and allowing Remote Desktop on the Remote tab of System Properties ticks Remote
  Desktop. Switching Remote Desktop on another way, such as in the registry, does not.
- **When a program starts to wait for connections** and is not in the list, a window asks whether to
  keep blocking it or unblock it. Only an administrator can unblock.
- **Switching it off:** Control Panel, PiXP Firewall, **Off**. This needs an administrator. From a
  command prompt or a script, with the commands Service Pack 2 has for its firewall:

  ```
  netsh firewall set opmode disable
  netsh firewall set opmode enable
  netsh firewall set service remotedesktop enable
  netsh firewall add allowedprogram C:\Games\server.exe "Game server" enable
  netsh firewall show config
  ```

- **For programs:** the firewall has the programming interface of Service Pack 2 (`HNetCfg.FwMgr`,
  `INetFwMgr`), so an installer that adds itself to the Windows Firewall exceptions does so here too.

Not included: group policy settings, the security log, and a setting per connection. They are listed
in [`GAPS.md`](GAPS.md).

## Known issues

- **Raspberry Pi 5 screen size.** Set it with `framebuffer_width` and `framebuffer_height` in
  `config.txt`, as the file describes. Display Properties offers no other size on a Pi 5.
- **Not tested:** USB network adapters and phone USB tethering (Remote NDIS).
- [`MISSING-COMPONENTS.md`](MISSING-COMPONENTS.md) lists what XP has that a card does not.

## Building it yourself

**This repository holds no Windows source and no Windows binaries.** It holds the port's own code and
edit scripts (`.ntdiff`) that are applied to source trees you supply.

You need Linux with Docker, about 100 GB of disk, and:

- the source trees named in [`build/local.conf.example`](build/local.conf.example) (XP SP1, Server 2003,
  Windows 2000, NT 4.0), the XP SP1 CD as an ISO, and checkouts of Wine, MZ-IME and ReactOS (Mesa, FFmpeg, Box64 and Box86 are in `third_party`);
- a product key in a file of your own (never in the repository).

```
cp build/local.conf.example build/local.conf      # then set the paths
tools/srccheck.sh                                 # the trees match what the patches expect
build/pixp.sh --platform arm64 all                # or: --platform arm
build/make-card.sh --platform arm64 --out card.img --strip-key
```

`--strip-key` gives a card without your product key, the kind described under [Installing](#installing-on-a-raspberry-pi).
[`build/README.md`](build/README.md) has every stage. The four commands above are for a build tree that exists:
what a first build needs before them, and in which order, is in [`build/FIRST-BUILD.md`](build/FIRST-BUILD.md)
(the inputs include a built tree of the NT 4.0 port this one grew from).

## More to read

| Read | For |
|---|---|
| [`docs/INSTALL-GUIDE.md`](docs/INSTALL-GUIDE.md) | installing Windows, screen by screen |
| [`GAPS.md`](GAPS.md) | what is open: faults, missing features, what no board has tried |
| [`ARM64.md`](ARM64.md), [`ARM32.md`](ARM32.md) | the design of the 64-bit port; x86 programs on the 32-bit port |
| [`GPL-COMPONENTS.txt`](GPL-COMPONENTS.txt) | what on a card is GPL or LGPL, and where its source is |
| [`sdk/README.md`](sdk/README.md) | building your own programs and drivers for the port |
| [`docs/`](docs) | plans and notes on parts; [`docs/GENKEY.md`](docs/GENKEY.md) for `tools/genkey.pl` |

## Where the code comes from

| From | What |
|---|---|
| Windows XP SP1, Server 2003, Windows 2000, NT 4.0 source trees (yours) | the system itself |
| The XP SP1 CD (yours) | data: INFs, fonts, help, sounds; the x86 system files for x86 programs |
| [PINT](https://github.com/tenox7/PINT) | the ARC firmware, the HAL it grew from, the Pi's drivers |
| [Wine](https://www.winehq.org) (LGPL) | modules with no Microsoft source: script engines, `oleaut32`, `msxml3` and others |
| [Mesa](https://www.mesa3d.org), [FFmpeg](https://ffmpeg.org) (LGPL build), Box86/Box64 | OpenGL, media decoders, the x86 processor |
| [ReactOS](https://reactos.org) (GPL) | `diskpart.exe`, built unchanged as a separate program |
| [MZ-IME](https://github.com/katahiromz/mzimeja) (GPL) | the Japanese input method |

## Licence

The port's own code is under the MIT licence ([`LICENSE`](LICENSE)). Parts taken from other projects
keep theirs ([`GPL-COMPONENTS.txt`](GPL-COMPONENTS.txt), `licenses/`, `third_party/`). Windows is
Microsoft's: nothing here gives a right to it, and a card built with this repository contains Windows
built from Microsoft's source and files of Microsoft's CD.
