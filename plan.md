# Pi 5 Model B bring-up

Goal: boot the existing ARM64 ARC path from microSD through Windows setup and a repeatable desktop boot, preserving Pi 3, Pi 4 and QEMU. The next hardware test targets the Windows loader and early HAL. No debugger is required. Physical results are pending.

## Current build

- ARC now continues through the boot menu and EFI handoff. The prior HDMI-only diagnostic is at commit `697d0d60`. It put the system block at 0x1000 inside the Pi 5 trusted firmware reservation. Use the new build first.
- The active board profile targets the Model B using the Cortex-A76 part ID in the Pi firmware path. It uses the stock DT resources below. The code does not yet parse arbitrary firmware-modified trees.
- The early tables map the low GiB, the separate 2 MiB block containing the SD host and its cfg bank, and the 64 MiB SoC window. The allocator caps available RAM at 512 MiB, clips it at the framebuffer, leaves the first 512 KiB reserved, and protects up to 2 MiB at the supplied DT address. The ARC system block now lives inside the firmware image on Pi 5.
- UART10 is the ARC input and initial serial trace at 115200 8N1. The firmware also prints the board, clock, microSD and EFI checkpoints on HDMI. After the console opens the menu goes to HDMI if available. The default choice boots on a timer. USB input and Ethernet await RP1 support.
- The new ARC and NT SD paths use SDHCI PIO, a 400 kHz identification clock and a nominal 25 MHz transfer ceiling. Both select SD pins via cfg + 0x44. The base clock comes from SDHCI capabilities with the DT's 200 MHz fallback. The code relies on the EEPROM boot path to leave the card powered and routed. The device is exposed as ARC\BCM2712-SDHCI with the existing ARC\ScsiAdapter boot binding.
- The HAL uses GICv2, UART10, virtual timer ID 27 and PSCI via SMC. CPU_ON uses affinities 0x100, 0x200 and 0x300 from the DT. ARC leaves secondary cores off until HAL startup. Hardware INTID 305 uses slot 223 (NT vector 239). Hardware bitmaps keep ID 305 through masking and EOI. On Pi 5 raw INTID 223 is unavailable to other devices.

## Test results and next hardware run

- [x] Build ARM64 firmware, HAL, storage miniport, setup INFs and a setup card. Verify the packaged binaries, INF and D0 overlay byte for byte. The build stages the [Circle boot files](https://github.com/rsta2/circle/blob/20bc3101116de089a9a6deb6d5d909725cbf26be/boot/README) for Model B without forcing the D0 overlay.
- [x] Simulate ARC with a synthetic A76 ID, mailbox, SDHCI and counter. Read a real setup image through the guest FAT driver and enter BOOTAA64.EFI. The software test reaches the Windows HAL read of GICD_TYPER at 0x107fff9004. It checks ARC device descriptors and the trusted firmware reservation. The emulator supplies direct mappings and resolves additional kernel aliases with a software page-table walk. It does not validate CPU translation permissions, interrupt delivery, NT storage I/O or secondary CPU execution.
- [x] Exercise the compiled HAL vector lookup for Pi 4 and Pi 5 at IDs 0, 27, 158, 222, 223, 224, 304, 305, 306 and 1023. Run Pi 4 QEMU with a snapshot and check the interactive XP Setup welcome screen.
- [ ] Use a spare card and the matching setup image. The previous PIXP64 override still selects the old arcfw5.bin. Changing only that binary on an installed card leaves the old HAL and storage driver in Windows. Never overwrite the installed volume for this experiment.
- [ ] Boot with HDMI already attached. Record the last screen from the Pi 5 banner, SD capacity, ARC menu, loader, “Setup is starting Windows” and the first kernel screen. A visible menu without USB input is expected. If a crash occurs, capture the stop code and parameters. Use section 1 only if necessary.

Use [Circle's ARM64 startup](https://github.com/rsta2/circle/blob/20bc3101116de089a9a6deb6d5d909725cbf26be/lib/startup64.S), [register definitions](https://github.com/rsta2/circle/blob/20bc3101116de089a9a6deb6d5d909725cbf26be/include/circle/bcm2835.h), [framebuffer](https://github.com/rsta2/circle/blob/20bc3101116de089a9a6deb6d5d909725cbf26be/lib/bcmframebuffer.cpp), [SD driver](https://github.com/rsta2/circle/blob/20bc3101116de089a9a6deb6d5d909725cbf26be/addon/SDCard/emmc.cpp) and [PSCI launch](https://github.com/rsta2/circle/blob/20bc3101116de089a9a6deb6d5d909725cbf26be/lib/multicore.cpp) for bare-metal sequencing. Cross-check each resource and stepping quirk against Linux and the shipped DTBs.

## Baseline and evidence

Commit `42b454c9` stages the three [Model B DTBs](https://github.com/raspberrypi/firmware/tree/65b6a5a78b5b8e9e9f1832ade0bb8749bca72c98/boot). The existing PIXP64 card received only those files. Black HDMI cannot distinguish a firmware refusal, early exception, blocked peripheral access or a running serial-only system. Keep that binary for comparison.

I decoded all three blobs with dtc and compared them with Raspberry Pi Linux [BCM2712](https://github.com/raspberrypi/linux/blob/fefecb86ee4660ce19924b2d36c61c8e5a9e883e/arch/arm64/boot/dts/broadcom/bcm2712.dtsi) and [Model B](https://github.com/raspberrypi/linux/blob/fefecb86ee4660ce19924b2d36c61c8e5a9e883e/arch/arm64/boot/dts/broadcom/bcm2712-rpi-5-b.dts). Use the firmware-patched tree at entry for final decisions. The stock trees agree on these key resources. Translate SoC child addresses through `ranges` by adding `0x1000000000`. GIC SPI numbers start at INTID 32, PPIs at 16.

| Resource | CPU physical address or method | Interrupt or observation |
|---|---|---|
| Debug PL011 UART10 | `0x107D001000` | SPI 121 → 153. Stock clock 9,216,000 Hz. Chosen stdout is serial10,115200n8 |
| VideoCore mailbox | `0x107C013880` | SPI 33 → 65. Separate from the RP1 mailbox |
| GIC-400 distributor / CPU | `0x107FFF9000` / `0x107FFFA000` | GICv2. Virtual timer PPI 11 → 27 |
| microSD mmc0 / sdio1 | `0x1000FFF000` host, `0x1000FFF400` cfg | SPI 273 → **305**, level high |
| CPU start | PSCI via SMC in stock trees | Check live enable-method, MPIDRs and actual firmware services |
| RP1 | PCIe2 at `0x1000120000` | Discover BARs and DMA windows. Stock serial0 is on RP1 |

The earlier summary in ARM64.md groups the SD card with RP1 devices. The board's mmc0 alias resolves to the SoC controller. USB and Ethernet are on RP1. This lets us pursue the first disk read independently.

## 1. Optional diagnostics if HDMI is blank

- [ ] On the Mac identify the Debug Probe's USB CDC device with `ls /dev/cu.*` before and after USB connection. Use the probe's UART socket and the Pi 5 debug connector. Leave SWD and GPIO14/15 out of this test. The Mac's built-in debug-console is unrelated.
- [ ] Start capture before applying power. Substitute the actual device name. Keep one file per build, note board RAM/revision, EEPROM version if printed, config and binary SHA-256. Stop with Ctrl-C.

```sh
port=/dev/cu.usbmodemREPLACE
log="$HOME/pi5-$(date +%Y%m%d-%H%M%S).log"
(stty -f "$port" 115200 raw -echo cs8 -parenb -cstopb -crtscts clocal && cat) < "$port" | tee "$log"
```

- [ ] Capture the current card first. For a second run back up the test config and append the following to the active config on a test card. Keep the existing arm_64bit=1, kernel=arcfw64.bin, kernel_address=0x80000, enable_uart=1 and device_tree_address=0x2000000 initially. Inspect the actual load addresses, DTB selection and handoff in logs. Avoid forcing a DTB variant.

```ini
[pi5]
uart_2ndstage=1
[all]
```

- [ ] If silent, verify the probe and receive path with a known-good Linux card. Check Linux `/proc/device-tree/chosen/stdout-path`, `/proc/interrupts`, `/proc/iomem`, `lspci -nnvv` and `sudo dtc -I fs -O dts /sys/firmware/devicetree/base` on the same board. Record differences from the packaged trees. Linux console arguments have no effect on ARC. [BOOT_UART=1](https://www.raspberrypi.com/documentation/computers/raspberry-pi.html#BOOT_UART) enables earlier EEPROM logging and is a separate persistent change. Check its current value before considering it. [Firmware UART settings](https://www.raspberrypi.com/documentation/computers/config_txt.html#uart_2ndstage).
- [ ] If firmware reports a missing file or rejected image, fix that first. A handoff message alone only proves the bootloader reached the jump. Compare with a tiny UART-only payload at the same address if ARC stays silent.

## 2. Verify the physical board profile

- [ ] Confirm the live tree and memory reservations before enabling high RAM. Parse bounded FDT ranges, compatible strings, addresses and clock overrides before supporting boards with a different profile.
- [ ] If no initial banner appears, add a stackless UART marker before the EL transition. Check VBAR, ELR, ESR, FAR and MPIDR on early exceptions. Check the framebuffer pitch, returned size, pixel order and GOP handoff on the attached display.

## 3. Validate storage on hardware

- [ ] Compare repeated sector reads and a FAT file hash against the host. Check the real clock rate, reset, card detect, busy handling and voltage state against Linux [sdhci-brcmstb.c](https://github.com/raspberrypi/linux/blob/fefecb86ee4660ce19924b2d36c61c8e5a9e883e/drivers/mmc/host/sdhci-brcmstb.c). Keep UHS, CQE and SD Express disabled during bring-up.
- [ ] Verify the card identifier and both 64-bit memory resources survive the ARC tree and PnP handoff. Prove the NT miniport mounts the same disk. Test writes and crash dumps separately on disposable media. The simulator rejects writes. The real driver permits them.

## 4. Validate kernel startup

- [ ] Check timer ticks, interrupt affinity, mask/unmask, acknowledge and EOI on the hardware. Verify the NT disk uses vector 239 and SD interrupts reach the miniport. Check high-memory DMA restrictions before enabling acceleration.
- [ ] Check PSCI return values, per-core stacks, IPIs, idle and reset. Use a uniprocessor boot to isolate failures. Record the board stepping and EEPROM version.

## 5. Interactive setup and remaining devices

- [ ] Compare arcfw/arm/pcie.c and halpci.c with [BCM2712 PCIe setup](https://github.com/raspberrypi/linux/blob/fefecb86ee4660ce19924b2d36c61c8e5a9e883e/drivers/pci/controller/pcie-brcmstb.c). Check inherited link state, stepping quirks, outbound ranges, inbound DMA and MSI routing. Enumerate RP1, preserve BAR ownership across handoff and implement required clocks, resets and interrupt delivery.
- [ ] RP1 has two DWC3 hosts. Adapt arcfw/arm/usb.c, jxkbd.c.ntdiff and drivers/bcmusb/{usbhost,xhci,bcmusb}.c for embedded xHCI discovery and DMA. Test keyboard in ARC, then keyboard and mouse after NT takeover, disconnect and reconnect. Keep serial input available during development.
- [ ] Validate drivers/bcmvideo and efifb through setup and desktop. Treat accelerated display (bcmv3d), HDMI audio (bcmsound), SDIO Wi-Fi (bcmwlan), RTC, thermal/fan control and external PCIe/NVMe as separate follow-ups. Ethernet needs RP1 GEM/MACB and PHY handling in place of the Pi 4 GENET path. Gate unsupported probes so absent hardware cannot stall startup.
- [ ] Release test: cold and warm boots, interactive text and GUI setup, installed desktop, storage integrity and SMP stress. Record board stepping and RAM per run. Repeat existing Pi 3/4 and QEMU boot tests after each shared change. QEMU does not validate RP1 or Pi 5 firmware.

## Build and rollback

Use a normal interactive SSH login to danilnxi7. Sync the checkout into the ARM64 build mirror per ARM64.md. Run one build at a time. In the mirror's build directory run

```sh
bash make-arcfw64.sh &&
bash make-xplib.sh base/hals/halarm64 &&
bash make-xplib.sh drivers/raspi/bcmemmc &&
bash make-xptxtsetup.sh
```

From the checkout with build/local.conf configured, choose a new output path. The test image contains the owner's setup key and stays on the build machine. The smoke test requires Python with unicorn 2.1.4 and opens the image read-only.

```sh
A64TXT_DISK_MB=2048 bash tools/pi4/mksetupcard.sh "$HOME/pixp-build/tmp/pi5-test.img"
python3 tools/pi5/smoke.py "$HOME/pixp-build/work64/RASPI/obj/arcfw64.bin" \
  "$HOME/pixp-build/tmp/pi5-test.img" --frame "$HOME/pixp-build/tmp/pi5-test.bmp"
```

Keep generated images, logs, config backups and keys outside Git. On the earlier PIXP64 test card, restoring config.pre-pi5 as config.txt returns to the previous arcfw64.bin.
