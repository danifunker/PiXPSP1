# scripts/hardware/pi4

The Raspberry Pi 4 rig: QEMU's `raspi4b` machine started by `tools/pi4/run.sh` with a card image in `$PIXP_BUILD/tmp/pi4/sd.img`. These drive it.

Every shell script sources `scripts/common.sh` for its paths (`$PIXP_BUILD`, `$PIXP_LOGS`, ...) and names its
usage in its first comment lines.

| Script | What it does | Why it was written |
|---|---|---|
| `pi4brk.sh` | Runs the Pi 4 test with breakpoints at kernel symbols. | Board-only kernel paths, forced in the emulator before a hardware test. |
| `pi4bug.sh` | Runs the Pi 4 test under gdb up to the kernel's bug check and shows it. | The Pi's screen shows no stop code early in boot. |
| `pihang.sh` | Runs the Pi rig, then stops it several times a second apart and shows where each processor is. | A hang on the Pi machine model. |
| `piinst.sh` | A full install from a card image in the Pi rig, restarting the emulator between the stages of setup. | Verifying a card by installing it, unattended. |
| `pikey.sh` | Sends keys to the running Pi rig. | Answering a prompt by hand in the middle of a run. |
| `pitest.sh` | Starts the Pi rig, waits for the desktop by looking at the screen, then runs steps: commands, sleeps, screenshots, shutdown. | The standard emulator pass on an installed Pi image. |
