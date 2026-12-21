# Pi 5 Model B bring-up

Goal: boot the existing ARM64 ARC path from microSD through Windows setup and a repeatable desktop boot, preserving Pi 3, Pi 4 and QEMU. The first hardware milestone is a visible HDMI checkpoint. No debugger is required. Physical results are pending.

## Current test and next decision

- [x] Stage the three Model B trees and `overlays/bcm2712d0.dtbo` from the same firmware revision. [Circle's boot notes](https://github.com/rsta2/circle/blob/20bc3101116de089a9a6deb6d5d909725cbf26be/boot/README) list the overlay. Let the boot firmware choose the stepping. Its absence has not been established as the cause of the black screen.
- [x] Add a Pi-targeted A76 path in ARC. It maps the low GiB and the SoC window, uses bounded mailbox polling, and calls the existing 32-bit framebuffer console on the boot CPU. UART10 output is opportunistic if TX is already enabled. No Pi 4 GPIO, spin-table release, SD, PCIe or USB initialization runs in this test.
- [x] Build on danilnxi7 and check the Pi 4 path in QEMU through SD detection. Check the overlay with fdtoverlay and test FAT staging twice. A synthetic A76 ID and mock property replies in Unicorn reached the success path and changed framebuffer pixels using virtual address translation bypass. The generated descriptors were checked separately. Unicorn's native translation stopped at MMU enable. A forced Pi 5 branch in Pi 4 QEMU passed MMU enable and faulted at the absent UART10. Neither emulator verifies the hardware.
- [ ] Boot PIXP64 with HDMI connected before power-on. The test card uses a [pi5] override for arcfw5.bin. The original arcfw64.bin is unchanged. Restore config.pre-pi5 as config.txt to undo the override. Fresh images use the standard arcfw64.bin with the new path built in.
- [ ] Record the MIDR and firmware revision from **ARC display test passed**. The intentional stop after that message is success. Next implement read-only SD, mapping the separate host and cfg region first. If HDMI remains blank, compare the saved config with the overlay alone, then use the optional diagnostics below to distinguish handoff, MMU and mailbox failures.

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

## 2. Prove ARC entry and translation

- [ ] In arcfw/arm64/start.asm preserve the image header and x0. Gate a stackless marker on the test target before EL changes, then mark EL1 and cmain. Use 32-bit PL011 register accesses at a 64-bit address, bounded TXFF polling and inherited UART state first. Verify clock before programming divisors (5 + 0/64 at the stock clock). Never let debug output block boot.
- [ ] In arcfw/arm64/main.c and fwtrap.asm log CurrentEL, MIDR, MPIDR, DT pointer, exception class, ESR, FAR, ELR and last stage. Use a minimal nested-fault guard. Mark both sides of MMU enable, system block, secondary release, serial, display, card discovery and loader entry. On older boards SerialBootSetup runs after the spin table and LED path. A black screen does not locate the failure.
- [ ] Replace the initial A76-only Pi 5 identification in arcfw/arm64/mmu.c before broadening hardware access. Introduce explicit board resources keyed by validated FDT compatible and revision, with MIDR as an early hint. Bound tree parsing and preserve the live blob. Replace ULONG FwPeripheralBase arithmetic with per-device 64-bit physical resources and pointer-sized VAs. Audit shared ARM headers, jxserial.c.ntdiff and boot/kdcom/armkdcom.c for narrowing, fixed clocks and GPIO mux writes.
- [ ] FW_TCR already selects 40-bit PA. The test tables cover only low RAM and the 64 MiB window at 0x107C000000. Map required MMIO as Device, execute-never, with no normal-memory alias. Preserve low image, stack, DTB and handoff mappings. Check RAM extents and exclusions from memory and reserved-memory against fwblmem.c, jxmemory.c.ntdiff, fwefi.c and loader tables. Start with a bounded low allocation pool, then test high RAM, holes, cache maintenance and DMA separately.
- [ ] First run one CPU throughout ARC, loader and HAL. Skip spin-table writes, Pi 4 LED, PCIe and USB on Pi 5. Use the architectural counter for deadlines. Pass when identical markers survive translation and a deliberately triggered diagnostic exception reports its PC on a test build.

## 3. Reach the loader

- [ ] Display and mailbox: the legacy path in arcfw/arm/mailbox.c adds 0xB880. The Pi 5 path uses offset 0x13880 and retains a 0xC0000000 bus alias. Verify buffer alignment, low address reachability, bus translation, barriers and per-tag responses with a bounded firmware revision query first. Check live simple-framebuffer availability before requesting allocation. In jxdisp.c.ntdiff and arm64/fwefi.c validate base, size, stride, format, reservation and GOP exposure. The current graphics path requires 32 bpp. Trace serial-only failure paths if GOP is absent. Pass with a test pattern and persistent loader output.
- [ ] Storage: port arcfw/arm/sdcard.c.ntdiff using Linux [sdhci-brcmstb.c](https://github.com/raspberrypi/linux/blob/fefecb86ee4660ce19924b2d36c61c8e5a9e883e/drivers/mmc/host/sdhci-brcmstb.c) cfginit_2712 and set_clock. Check both register banks, SD pin selection, reset, source clock, card detect, power and voltage state, busy handling and access widths. Begin with polled PIO at identification speed, no UHS, CQE or SD Express. Compare repeated sector reads and a FAT file hash against the host. Keep writes disabled until verified on a spare card.
- [ ] Update arcfw/arm/config.c (processor table, machine ID, storage resources and interrupt), init.c and arm64/fwefi.c. Check 64-bit resource serialization, ARC paths, EFI memory map, Block I/O and loader selection. Prove BOOTAA64.EFI reads the hive, kernel, HAL and boot drivers. Verify handoff preserves board identity, RAM, framebuffer and serial. Check boot/lib/arm/armmach.c where built.

## 4. Boot Windows and retain the disk

- [ ] hal/halarm64/halrpi.c rejects CPUs outside A72/A53 on this path. Add Pi 5 identification, UART10, GICv2 and timer resources. Review halclock.c, haldisp.c, halfw.c and KD mappings. Keep Pi 3 interrupt and Pi 4 power paths isolated. Verify counter frequency, periodic ticks and exception output before enabling device IRQs.
- [ ] **Interrupt blocker**: halp.h caps GIC IDs at 223 with seven banks. halint.c rejects 305 and indexes PCR routines by DEVICE_VECTORS + ID. Map hardware IDs to allocated NT vectors and back. Separate hardware bank bounds from NT dispatch bounds. Cover resource translation, IRQL, mask/unmask, affinity, acknowledge and EOI with the original ID. Test 223, 224, 305, spurious and unmapped IDs. Simply raising the limit risks overrunning the PCR.
- [ ] Reconcile halpnp.c, armdma.c, drivers/inf/raspisd.inf, setup hardware IDs, boot-start registry entries and drivers/bcmemmc/{bcmemmc,crashdmp}.c. Carry both SD register banks and translated IRQ. Recheck bus-master address limits, bounce buffers and coherency before DMA. Prove the NT miniport takes over from firmware, mounts the same volume and survives read stress. Test writes, reboot and dump separately on disposable media.
- [ ] For SMP inspect live PSCI support before choosing CPU_ON or a documented spin table. Review start.asm low MPIDR bits, FwStartProcessors, ARC restart blocks, halmp.c and halint.c. Verify per-core stacks, timer, IPI, idle and reboot. Test reset/off through supported firmware services before using any watchdog address.

## 5. Interactive setup and remaining devices

- [ ] Compare arcfw/arm/pcie.c and halpci.c with [BCM2712 PCIe setup](https://github.com/raspberrypi/linux/blob/fefecb86ee4660ce19924b2d36c61c8e5a9e883e/drivers/pci/controller/pcie-brcmstb.c). Check inherited link state, stepping quirks, outbound ranges, inbound DMA and MSI routing. Enumerate RP1, preserve BAR ownership across handoff and implement required clocks, resets and interrupt delivery.
- [ ] RP1 has two DWC3 hosts. Adapt arcfw/arm/usb.c, jxkbd.c.ntdiff and drivers/bcmusb/{usbhost,xhci,bcmusb}.c for embedded xHCI discovery and DMA. Test keyboard in ARC, then keyboard and mouse after NT takeover, disconnect and reconnect. Keep serial input available during development.
- [ ] Validate drivers/bcmvideo and efifb through setup and desktop. Treat accelerated display (bcmv3d), HDMI audio (bcmsound), SDIO Wi-Fi (bcmwlan), RTC, thermal/fan control and external PCIe/NVMe as separate follow-ups. Ethernet needs RP1 GEM/MACB and PHY handling in place of the Pi 4 GENET path. Gate unsupported probes so absent hardware cannot stall startup.
- [ ] Release test: cold and warm boots, interactive text and GUI setup, installed desktop, storage integrity and SMP stress. Record board stepping and RAM per run. Repeat existing Pi 3/4 and QEMU boot tests after each shared change. QEMU does not validate RP1 or Pi 5 firmware.

## Build and rollback

Use the Mac for GitHub, probe logs and card copies. Open an interactive login with `ssh danilnxi7` so the login scripts run before Git and build commands. Verify the source revision in ~/repos/PiXPSP1, then sync changed sources into ~/pixp-build/work64/RASPI following ARM64.md. The checkout and build mirror are separate. Run one build at a time. From the configured ARM64 mirror's build directory run `bash make-arcfw64.sh` and hash ../obj/arcfw64.bin. Use tools/pi4/mksetupcard.sh only for a fresh image. For diagnostics back up config.txt and arcfw64.bin off-card, copy a separately named test binary, select it under [pi5], verify hashes, sync and eject. Restore the saved config to roll back. Keep logs and card backups outside Git.
