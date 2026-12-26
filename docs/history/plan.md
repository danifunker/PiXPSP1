# Pi 5 Model B bring-up

Goal: boot the existing ARM64 ARC path from microSD through Windows setup and a repeatable desktop boot, preserving Pi 3, Pi 4 and QEMU. Capture UART10 at 115200 8N1 with the existing debug probe.

## Card40 critical process stop

- [x] After a brief onscreen error and restart, all three Setup logs were unchanged from the previous capture. ControlSet001 was current with AutoReboot and CrashDumpEnabled both zero. SetupType remained zero and SystemSetupInProgress and RestartSetup remained one. No dump was available. The reset cause is still open.
- [x] Both display simulations passed through page table allocation with RP1 and PI5TRACE active. Exercised the new kernel messages with synthetic arguments. Backed up and replaced pi5f4.bin, EFI/BOOT/PI5KERN.EXE and BOOT.INI on the FAT partition. Verified after remount. Windows files and config.txt were unchanged.
- [x] Hardware rebooted repeatedly and was stopped manually. No critical termination was visible in the retained UART buffer. The final framebuffer line alone does not identify a hang. Added an opt-in `/PI5TRACE` diagnostic switch on the Pi 5 CPU path. It announces itself, logs NtShutdownSystem requests and bugcheck arguments, and suppresses the normal post-dump automatic reboot. It does not prevent a requested shutdown, firmware reset or power loss.
- [ ] Boot the alternate kernel with `/PI5KERNEL /PI5TRACE`. Check the UART marker, then distinguish a shutdown request, a stop code, or a reset without either. Compare Setup state on disk before changing restart flags.
- [x] The next UART capture uses the original "initializing HDMI" banner and ends at loader entry. On reinsertion the card contained the updated firmware and diagnostic default. SetupAPI logged another setup -newsetup invocation. SetupType was 0, SystemSetupInProgress and RestartSetup were 1. These observations do not establish which kernel ran. The dssenh.dll registration failure was also present on the first pass.
- [x] For this test card only, added `kernel=pi5f4.bin` under [pi5] and verified the file is identical to the Enter and display build. Look for the filename and "reading display settings from SD" on a fresh capture. Remove this override when returning to normal firmware updates.
- [x] The normal menu entry reported restarting Setup. Both entries use the same Windows partition. In syssetup, FinishThread calls RemoveRestartability before reporting events 60055 (nonfatal errors) and 60054 (clean install success). Both events are present. The later ShutdownSetup message "GUI mode Setup has finished." is missing from the saved setupact.log. The events alone cannot establish that the registry updates persisted.
- [x] The second capture adds 24 lines to setupact.log and ends with "GUI mode Setup has finished." followed by "GUI mode Setup has started." SetupAPI and Setup error logs are unchanged. The previous application and system event records are gone. SYSTEM\Setup now has SystemSetupInProgress, SetupType and RestartSetup all set to 1 and CmdLine set to "setup -newsetup". These match system.sav. This capture was taken after re-entry and cannot establish when those values were set. The dllcache kernel now reads successfully and matches the installed MP kernel.
- [x] Backed up the original firmware and menu. Installed the Enter and framebuffer fixes and moved the diagnostic entry to first place with a five-second timeout. Verified both after remounting, along with the unchanged loader, diagnostic kernel and 1280×1024 configuration. Left Windows and registry files untouched.
- [x] Translate ARC LF to CR in the ARM64 EFI input routine for the Windows boot menu. Verified the compiled routine with LF, CR, up, down and ordinary text in simulation. Hardware test pending.
- [x] The hardware log shows the original 1920×1080 firmware, successful memory initialization, all three secondary CPUs online and the SD driver reporting 122142720 sectors. The earlier memory abort returned to initialization. The capture ends at SD readiness.
- [x] STOP 0xF4 with parameter 1 equal to 3 indicates a critical process. The name pointer is 0x2a0 bytes into the process object. Using KiAbortException from UART and the card40 MP map gives a kernel base of 0xfffff800101e2000. Parameter 4 maps to RVA 0x8f068, 64 KiB above the termination message at 0x7f068. Verify both records came from the same boot and check the installed kernel before relying on the address.
- [x] Built a diagnostic MP kernel on danilnxi7. Both termination routines call the trace before the critical break. Tested the compiled formatter with synthetic records in Unicorn, including a full 16-byte name, and verified silence on Pi 3 and Pi 4 CPU IDs. The card40 firmware and loader with the alternate kernel reached system page table setup with both RP1 hosts in simulation. This test stops before user processes start.
- [x] On card40, System32/ntoskrnl.exe matches both ARM64 source kernels (SHA-256 050047affd79d9a40ccbdf7358f542b6ef345a65055a677a973fed3759c0cd54). No dump or event identified the process. Setup logged component registration and RunOnce errors. macOS returned I/O errors on several dllcache reads, including ntoskrnl.exe. Verify the cache independently before drawing conclusions about storage.
- [x] Backed up BOOT.INI and logs. Appended a second diagnostic entry on PIXP64, leaving the original first entry and five-second timeout intact. Verified BOOT.INI and PI5KERN.EXE after remounting. No changes to installed Windows, setup source, firmware or config.txt.
- [ ] If needed, use a separate `/PI5KERNEL` menu entry with the diagnostic MP kernel. Record the target, caller and requested status from the last `Pi 5 NT:` lines. Recheck normal boot without the override after a fix.

## Pi 5 display settings after card40

- [x] The user reported partial screen coverage. Reproduced the original 1920×1080 layout with the smaller requested size in the Pi 5 simulator using `--retain-frame`. Retry the original full size when the original pitch and allocation both persist on a narrower request. This preserves full coverage at the original resolution. Actual HDMI mode switching remains open.
- [x] Hardware loaded pi5f4.bin and read the 1280×1024 request. ARC received 1280×1024 at 32 bits per pixel with a 7680-byte pitch and 8294400-byte allocation. HDMI initially selected 1920×1080. Verify the monitor's actual timing separately. The captured Windows messages precede the BOOTSYS restart, and the later boot ends in the capture after the framebuffer report. No critical-process trace appeared.
- [x] The Pi 5 now starts HDMI output in ARC after SD initialization and before the menu. Read framebuffer_width and framebuffer_height from the global, [all] and [pi5] sections of config.txt. Use the firmware size if the pair is incomplete or invalid. Earlier boards keep their original startup order.
- [x] Log the firmware, configured and granted dimensions on UART. Use the returned framebuffer and stride for the ARC display, memory map and EFI graphics output. The Pi firmware chooses the HDMI signal timing separately.
- [x] Simulated the card40 setup path at 1280×1024 with both RP1 hosts and at 1920×1080 without RP1. Both reached system page table setup. Inspected the EFI mode at loader entry for global, per-board, malformed, commented and incomplete settings. Pi 4 QEMU reached the Setup welcome screen.
- [ ] On a 1280×1024 monitor, compare the requested size with "Pi 5: FB" and the monitor's reported input timing. Verify readability in ARC and installed Windows. Card40 itself predates this firmware change.

## Card39 installed Windows boot recovery

- [x] GUI Setup finished according to WINDOWS/setupact.log. SetupAPI copied ntkrnlmp.exe to System32/ntoskrnl.exe. File protection later reported restoring that file. Both System32 and dllcache now contain the older uniprocessor kernel (SHA-256 prefix de385dd8), identical to arm64/ntoskrnl.exe. The installed HAL, bcmemmc and bcmusb match the card. The UART trace restarts after "virtual timer armed" without any of the new NT checkpoints.
- [x] Added the ARM64 loader option `/PI5KERNEL`. It loads only the kernel from `\EFI\BOOT\PI5KERN.EXE` on the system partition. Windows, HAL, drivers and registry still come from the selected OS partition. The first BOOT.INI entry uses the option. The second entry omits it and will use the old kernel until the installation is repaired. The recovery file is the same MP build used for successful GUI Setup (050047af).
- [x] Tested with two FAT partitions in memory, the Windows kernel absent on partition 2, and the same HAL as on hardware. The Pi 5 simulation loaded the recovery kernel from partition 1 and completed system page table allocation. The normal path passed the same check with the kernel only on partition 2 and no recovery option. The physical Windows partition is NTFS and was left untouched. Remounted and verified all three FAT files before ejecting.
- [ ] Boot the first entry and capture UART through the last line. Expect "Pi 5 NT: HAL returned" and "Pi 5 MM: system tables ready". Check for desktop, USB input, storage and repeated restarts. Remove the option only after verifying that System32 and dllcache contain the corrected kernel.
## Future Pi setup builds

- [x] The Pi card wrapper enables `A64TXT_MP_ONLY=1`. Text Setup gets the MP build as `arm64/ntkrnlmp.exe`. Windows File Protection gets the exact same bytes as `arm64/ntoskrnl.exe`. Exclude both names from driver.cab so it cannot supply a stale third copy. Generic ARM64 builds retain separate UP and MP kernels.
- [x] Compare both names against the MP build before signing, generate a fresh nt5.cat and verify its signature against the project test root. Pi builds fail if signing files are missing. Check both kernels and nt5.cat on the FAT volume after copying. Keep file protection enabled.
- [x] Staged the source on danilnxi7 and independently checked the signed catalog for the MP member. Tested the readback check on an in-memory copy of card39. It rejected old media and accepted matching files. No new image was issued.
- [ ] On the next fresh Pi install, boot without `/PI5KERNEL`, check Setup logs and compare System32/ntoskrnl.exe and any dllcache copy with the MP build. A manual post-signing kernel swap leaves the source catalog stale. Regenerate the catalog when changing install media. The existing NTFS install still uses the recovery entry.

## Card39 in-place kernel test

- [x] Hardware confirmed the keyboard works in ARC. UART showed timer CTL=5, pending bit 27 and HPPIR=27 with IRQs masked. HAL returned to NT and the last line was "enter MmInitSystem". This is a progress marker. Hardware IRQ delivery and Windows keyboard input still need testing.
- [x] Reproduced allocation failure in an extended simulation with X0 pointing to the DT at 0x02000000 as on the board. With 130,069 visible pages, the inherited sizing rule crossed the 0x1f000 threshold and requested a 128 GiB nonpaged pool reservation. Populating the system range needed 69,601 leaf tables. The largest free run contained 62,436 pages. MxGetNextPage exhausted it.
- [x] On the A76 path cap automatic nonpaged pool sizing to visible RAM before the existing minimum and PFN checks. Synchronize new page table descriptors before accessing their recursive mappings. With the same layout, the request fell to 4,319 tables and 58,107 pages remained in the run. The smoke test now passes the DT address and checks system table completion with RP1 present and absent.
- [x] An extended simulation with batched page mappings reached "paged pool ready" and stopped on the first write at the paged pool base 0xfffffa8000000000. The test harness does not deliver page faults to NT. A first abort on hardware may be resolved normally. Look for subsequent progress before diagnosing it as fatal.
- [x] Rebuilt the MP kernel on danilnxi7. Verified the PE checksum, all 20 embedded resources against card39 and Pi 4 QEMU Setup including F3. Replaced only arm64/ntkrnlmp.exe on PIXP64, verified after remount and ejected. Test SHA-256 is `050047affd79d9a40ccbdf7358f542b6ef345a65055a677a973fed3759c0cd54`. The published card39 image still contains the original kernel.
- [ ] Cold boot and record UART through the last line. Check the largest run, system table count, pool progress, first abort if any, NT memory ready, first timer IRQ, SMP, phase 1 and storage. Keep using the existing card for kernel iterations until Setup works.

## Card37 observations and card38 diagnostics

- Model B revision d04170, 8 GiB, EEPROM 1accd665. The EEPROM loaded the base Model B DTB at 0x02000000 and 903168 bytes of ARC at 0x80000. BL31 printed normally. Missing cmdline.txt and armstub8-2712.bin messages did not prevent this handoff.
- The user saw purple-tinted whites and Setup stopped at “Setup is starting Windows”. Serial became unreadable immediately after BL31. Reaching that screen confirms the loader ran. It leaves the EFI exit, interrupt delivery, SMP and NT disk access unconfirmed.
- [LiberNT's Pi 5 configuration](https://github.com/LiberNT/LiberNT/blob/0a60d992239c2887cda8e24b0c310f4c4addd2d9/media/boot/rpi/config.txt) uses RPI5_EFI.fd, a 32-bit framebuffer and one display. We keep ARC and the EEPROM-selected DTB. The EEPROM reported 1920×1080 with a 3840-byte stride before ARC reallocated the framebuffer. Check the ARC depth and pitch after allocation (at least 7680 bytes for 1920 pixels). Red/blue order cannot explain tinted whites by itself.
- [LiberNT's serial driver](https://github.com/LiberNT/LiberNT/blob/0a60d992239c2887cda8e24b0c310f4c4addd2d9/ntos/kd/arm64/kdserial.c) keeps the firmware baud. Preserve the live PL011 divisors and log them. Only use mailbox clock ID 2 and the stock DT fallback when unprogrammed. [Circle](https://github.com/rsta2/circle/blob/20bc3101116de089a9a6deb6d5d909725cbf26be/lib/machineinfo.cpp) also queries the clock.
- [LiberNT's generic timer](https://github.com/LiberNT/LiberNT/blob/0a60d992239c2887cda8e24b0c310f4c4addd2d9/ntos/hal/armcommon/timer.c) uses virtual PPI 27. Keep that choice. Synchronize the CPU interface after initialization as in [its GICv2 driver](https://github.com/LiberNT/LiberNT/blob/0a60d992239c2887cda8e24b0c310f4c4addd2d9/ntos/hal/armcommon/gic/gicv2.c). Avoid copying group masks from a different firmware environment.
- [x] Compared the Pi 5 boot settings to LiberNT, rebuilt ARC, the HAL and the storage driver and added card38 diagnostics. The virtual timer checkpoint confirms programming only. Delivery of the first timer IRQ needs hardware.
- [x] Card38 on revision d04170 restored correct whites and readable serial with UART10 divisors 24/0. ARC reported 1920×1080, 32 bpp, pitch 7680 and both RP1 controllers with three ports each. The loader stopped USB and closed the disk. GICv2 reported ten banks. Setup cleared the startup message to blue and UART ended at "virtual timer armed". No stop code or first timer IRQ was recorded.

## Card39 interrupt and kernel checks

- ARC and config.txt are unchanged from card38. Both boards use the same ARC menu and select a 10×20 font at widths of 800 or more, 8×12 below that. USB status starts two rows below the countdown and Pi 5 can list two hosts. Check for clipping or overlapping text in a photo if the menu looks wrong.
- [x] Compared timer ordering and aligned GIC priority accesses with LiberNT at the revision above. Kept PPI 27 and the existing nonsecure CPU interface setup. ARM64 starts with IRQs masked. The enable immediately after HalInitSystem in the common kernel source is x86 only. A missing tick at this point alone cannot diagnose timer failure.
- [x] Fixed deferred interrupt unmasking to include bank 9 for SD ID 305. This is a separate issue from PPI 27 in bank 0. Tested the compiled HAL with 20 vector lookups and four unmask cases covering the bank count, CPU number and IRQL mask.
- [x] Rebuilt the HAL, MP initialization library and kernel on danilnxi7. The init library build reported missing bugcodes.rc during its resource step. The kernel link generated its resources separately and all 20 resource payloads matched card38. Verified 6,418 FAT paths, the packaged binaries, XZ round trip and SHA-256. Pi 4 QEMU reached XP Setup and accepted F3.
- [x] An extended Unicorn run entered MmInitSystem. I stopped the run after two minutes without observing its return. The simulation maps kernel pages on demand and does not inject IRQs. Use hardware UART to establish whether this is also where the board stops.
- [x] Cold boot card39 and save UART through the last line. With IRQs masked the HAL waits up to two million polls for one 10 ms deadline. Compare CNTVCT with CVAL and check CTL bit 2 for expiry. Check bit 27 in en0 and pend0, plus HPPIR, priority and PMR. Group readback alone can be misleading from nonsecure code. The first GIC acknowledgement comes from normal dispatch. The probe never reads IAR or forces IRQs on.
- [x] Locate the last "Pi 5 NT" line. Markers cover HAL return, entry and return of MmInitSystem, object manager entry and completion of early process and PnP initialization. These diagnostics use the A76 part ID and print to both UART and the HAL display. Capture first timer IRQ, CPU_ON, secondary startup, phase 1 and storage messages if reached.

## Current build

- ARC now continues through the boot menu and EFI handoff. The prior HDMI-only diagnostic is at commit `697d0d60`. It put the system block at 0x1000 inside the Pi 5 trusted firmware reservation. Use the new build first.
- The active board profile targets the Model B using the Cortex-A76 part ID in the Pi firmware path. It uses the stock DT resources below. The code does not yet parse arbitrary firmware-modified trees.
- The early tables map the low GiB, SD host and cfg bank, PCIe2 and reset blocks, the first 8 MiB of RP1 space and the 64 MiB SoC window. The allocator caps available RAM at 512 MiB, clips it at the framebuffer, leaves the first 512 KiB reserved, and protects up to 2 MiB at the supplied DT address. The ARC system block now lives inside the firmware image on Pi 5.
- UART10 is the fallback input and initial serial trace at 115200 8N1. The firmware also prints the board, clock, microSD and EFI checkpoints on HDMI. After the console opens the menu goes to HDMI if available. The default choice boots on a timer. ARC uses USB input with HDMI when at least one RP1 host starts. Ethernet is deferred.
- The new ARC and NT SD paths use SDHCI PIO, a 400 kHz identification clock and a nominal 25 MHz transfer ceiling. Both select SD pins via cfg + 0x44. The base clock comes from SDHCI capabilities with the DT's 200 MHz fallback. The code relies on the EEPROM boot path to leave the card powered and routed. The device is exposed as ARC\BCM2712-SDHCI with the existing ARC\ScsiAdapter boot binding.
- The HAL uses GICv2, UART10, virtual timer ID 27 and PSCI via SMC. CPU_ON uses affinities 0x100, 0x200 and 0x300 from the DT. ARC leaves secondary cores off until HAL startup. Hardware INTID 305 uses slot 223 (NT vector 239). Hardware bitmaps keep ID 305 through masking and EOI. On Pi 5 raw INTID 223 is unavailable to other devices.

## Test results and next hardware run

- [x] Build ARM64 firmware, HAL, storage miniport, setup INFs and a setup card. Verify the packaged binaries, INF and D0 overlay byte for byte. The build stages the [Circle boot files](https://github.com/rsta2/circle/blob/20bc3101116de089a9a6deb6d5d909725cbf26be/boot/README) for Model B without forcing the D0 overlay.
- [x] Simulate ARC with a synthetic A76 ID, mailbox, SDHCI and counter. Read a real setup image through the guest FAT driver and enter BOOTAA64.EFI. The card39 software test supplies a synthetic 320-line GICv2, checks virtual timer expiry and PPI 27 enable and runs through HAL return to NT with and without RP1. It checks both inherited and fallback UART divisors. It checks ARC device descriptors and the trusted firmware reservation. The emulator supplies direct mappings and resolves additional kernel aliases with a software page-table walk. It does not validate CPU translation permissions, interrupt delivery, NT storage I/O or secondary CPU execution.
- [x] Exercise the compiled HAL vector lookup for Pi 4 and Pi 5 at IDs 0, 27, 158, 222, 223, 224, 304, 305, 306 and 1023. Run Pi 4 QEMU with a snapshot and check the interactive XP Setup welcome screen.
- [x] Built the RP1 image on danilnxi7 in `~/pixp-build/tmp/pi5/rp1-test/pi5.img`. Verified the packaged ARC, HAL, storage driver and bcmusb against the builds. Retained the earlier image in `loader-test`.
- [x] Ran ARC with simulated PCIe2 disconnected and with two synthetic xHCI hosts. Both paths reached the first Windows HAL GIC distributor read on card37. The dual-host check verifies PCIe windows, DMA pointers, HID report consumption and halt at handoff.
- [x] Ran the ARM64 bcmusb.sys entry point and polling thread with mock NT services and two simulated boot HIDs. Checked the keyboard A scan code, left button and signed X/Y motion in the class queues. Repeated with each host unavailable. Pi 4 QEMU accepted F3 at XP text Setup. These are separate tests. End-to-end Pi 5 Setup remains unverified.
- [ ] Use a spare card and the matching setup image. The previous PIXP64 override still selects the old arcfw5.bin. Changing only that binary on an installed card leaves the old HAL and storage driver in Windows. Never overwrite the installed volume for this experiment.
- [ ] Boot with HDMI already attached. Record the last screen from the Pi 5 banner, SD capacity, ARC menu, loader, “Setup is starting Windows” and the first kernel screen. Look for the RP1 endpoint, USB0 and USB1 status, then test the menu before the timeout. If a crash occurs, capture the stop code and parameters. Use section 1 only if necessary.

Use [Circle's ARM64 startup](https://github.com/rsta2/circle/blob/20bc3101116de089a9a6deb6d5d909725cbf26be/lib/startup64.S), [register definitions](https://github.com/rsta2/circle/blob/20bc3101116de089a9a6deb6d5d909725cbf26be/include/circle/bcm2835.h), [framebuffer](https://github.com/rsta2/circle/blob/20bc3101116de089a9a6deb6d5d909725cbf26be/lib/bcmframebuffer.cpp), [SD driver](https://github.com/rsta2/circle/blob/20bc3101116de089a9a6deb6d5d909725cbf26be/addon/SDCard/emmc.cpp) and [PSCI launch](https://github.com/rsta2/circle/blob/20bc3101116de089a9a6deb6d5d909725cbf26be/lib/multicore.cpp) for bare-metal sequencing. Cross-check each resource and stepping quirk against Linux and the shipped DTBs.

## Baseline and evidence

Commit `42b454c9` stages the three [Model B DTBs](https://github.com/raspberrypi/firmware/tree/65b6a5a78b5b8e9e9f1832ade0bb8749bca72c98/boot). The existing PIXP64 card received only those files. Black HDMI cannot distinguish a firmware refusal, early exception, blocked peripheral access or a running serial-only system. Keep that binary for comparison.

I decoded all three blobs with dtc and compared them with Raspberry Pi Linux [BCM2712](https://github.com/raspberrypi/linux/blob/fefecb86ee4660ce19924b2d36c61c8e5a9e883e/arch/arm64/boot/dts/broadcom/bcm2712.dtsi) and [Model B](https://github.com/raspberrypi/linux/blob/fefecb86ee4660ce19924b2d36c61c8e5a9e883e/arch/arm64/boot/dts/broadcom/bcm2712-rpi-5-b.dts). Use the firmware-patched tree at entry for final decisions. The stock trees agree on these key resources. Translate SoC child addresses through `ranges` by adding `0x1000000000`. GIC SPI numbers start at INTID 32, PPIs at 16.

| Resource | CPU physical address or method | Interrupt or observation |
|---|---|---|
| Debug PL011 UART10 | `0x107D001000` | SPI 121 → 153. Stock DT clock 9,216,000 Hz, live clock unconfirmed. Chosen stdout is serial10,115200n8 |
| VideoCore mailbox | `0x107C013880` | SPI 33 → 65. Separate from the RP1 mailbox |
| GIC-400 distributor / CPU | `0x107FFF9000` / `0x107FFFA000` | GICv2. Virtual timer PPI 11 → 27 |
| microSD mmc0 / sdio1 | `0x1000FFF000` host, `0x1000FFF400` cfg | SPI 273 → **305**, level high |
| CPU start | PSCI via SMC in stock trees | Check live enable-method, MPIDRs and actual firmware services |
| RP1 | PCIe2 at `0x1000120000` | BAR1 peripherals at `0x1f00000000`, BAR2 SRAM at +4 MiB, BAR0 configuration at +0x410000 |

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

First RP1 pass targets both USB-A port pairs with polled xHCI events. ARC owns PCIe2 and hands the mapped hosts to bcmusb through internal input resources. Keep MSI and Ethernet separate. Map mouse movement and buttons to ARC menu keys and deliver native class input in Setup.

- [x] Built ARC PCIe2 bring-up, RESCAL, PHY, inbound DMA, outbound BARs and D0 AXI settings using [Circle](https://github.com/rsta2/circle/blob/20bc3101116de089a9a6deb6d5d909725cbf26be/lib/bcmpciehostbridge.cpp) and [Linux](https://github.com/raspberrypi/linux/blob/fefecb86ee4660ce19924b2d36c61c8e5a9e883e/drivers/pci/controller/pcie-brcmstb.c). ARC reinitializes PCIe2, checks 1de4:0001 and the [RP1 SYSINFO chip ID](https://github.com/raspberrypi/linux/blob/fefecb86ee4660ce19924b2d36c61c8e5a9e883e/drivers/mfd/rp1.c) and leaves the BARs in place for NT. Assumes stock RP1 clocks and DWC3 host mode.
- [x] Built the shared xHCI path with separate DMA pools for USB0 and USB1 at 0x1f00200000 and 0x1f00300000. The bus sees low RAM at 0x1000000000 per [Circle's xHCI DMA translation](https://github.com/rsta2/circle/blob/20bc3101116de089a9a6deb6d5d909725cbf26be/include/circle/usb/xhci.h) and the second PCIe2 dma-ranges entry. ARC stops DMA at ExitBootServices. Windows bcmusb reinitializes each host and combines both sets of HID interfaces. Other USB function drivers use the primary host only.
- [ ] Check each USB-A port including a keyboard and mouse on different controllers. In ARC move vertically to navigate, left click for Enter and right click for Escape. Test disconnect, replug and held keys. In Windows test keyboard at text Setup and pointer movement and clicks at graphical Setup. Verify a warm restart.
- [ ] Add RP1 interrupt routing and additional device clocks and resets when bringing up Ethernet.
- [ ] Validate drivers/bcmvideo and efifb through setup and desktop. Treat accelerated display (bcmv3d), HDMI audio (bcmsound), SDIO Wi-Fi (bcmwlan), RTC, thermal/fan control and external PCIe/NVMe as separate follow-ups. Ethernet needs RP1 GEM/MACB and PHY handling in place of the Pi 4 GENET path. Gate unsupported probes so absent hardware cannot stall startup.
- [ ] Release test: cold and warm boots, interactive text and GUI setup, installed desktop, storage integrity and SMP stress. Record board stepping and RAM per run. Repeat existing Pi 3/4 and QEMU boot tests after each shared change. QEMU does not validate RP1 or Pi 5 firmware.

## Build and rollback

Use a normal interactive SSH login to danilnxi7. Sync the checkout into the ARM64 build mirror per ARM64.md. Run one build at a time. In the mirror's build directory run

```sh
bash make-arcfw64.sh &&
bash make-xplib.sh base/hals/halarm64 &&
bash make-xplib.sh base/boot/bldr/daytona &&
bash make-xposloader.sh &&
bash make-xplib.sh base/ntos/mm/mp &&
bash make-xplib.sh base/ntos/ke/mp &&
bash make-xplib.sh base/ntos/init/mp &&
bash make-xpkernel.sh mp &&
bash make-xplib.sh drivers/raspi/bcmemmc &&
bash make-xplib.sh drivers/raspi/bcmusb &&
bash make-xptxtsetup.sh
```

From the checkout with build/local.conf configured, choose a new output path. The test image contains the owner's setup key and stays on the build machine. The tests require Python with unicorn 2.1.4 and pefile. The boot test opens the image read-only.

```sh
A64TXT_DISK_MB=2048 bash tools/pi4/mksetupcard.sh "$HOME/pixp-build/tmp/pi5-test.img"
python3 tools/pi5/smoke.py "$HOME/pixp-build/work64/RASPI/obj/arcfw64.bin" \
  "$HOME/pixp-build/tmp/pi5-test.img" --rp1 --frame "$HOME/pixp-build/tmp/pi5-test.bmp"
python3 tools/pi5/smoke.py "$HOME/pixp-build/work64/RASPI/obj/arcfw64.bin" \
  "$HOME/pixp-build/tmp/pi5-test.img"
python3 tools/pi5/input_test.py "$HOME/pixp-build/work64/RASPI/obj/xp/image/bcmusb.sys"
```

Issue disk images as .img.xz with a matching .sha256 file. Verify the decompressed bytes against the original before release. Keep generated images, logs, config backups and keys outside Git. On the earlier PIXP64 test card, restoring config.pre-pi5 as config.txt returns to the previous arcfw64.bin.
