# scripts/hardware/arm64

The generic ARM64 virtual machine (QEMU `virt` with UEFI): the kernel test of `tools/a64krn` and the text setup test of `tools/a64txt`. These keep it running and drive it.

Every shell script sources `scripts/common.sh` for its paths (`$PIXP_BUILD`, `$PIXP_LOGS`, ...) and names its
usage in its first comment lines.

| Script | What it does | Why it was written |
|---|---|---|
| `gauto.sh` | Stops the guest, copies files to its disk, writes a command script the guest runs at logon. | Running a batch of commands in the guest without typing them. |
| `keys.sh` | Runs the kernel test again, waits, presses keys, waits, takes a screenshot. | One-shot checks that need a key press at a known time. |
| `pslist.sh` | Runs the machine, sends keys, then attaches a gdb file. | Looking at the guest's state after it was driven to a point. |
| `qrun.sh` | Keeps the kernel test's virtual machine running: start, screenshot, keys, wait, stop. | Interactive work with the ARM64 system on the generic virtual machine. |
| `shot.sh` | Runs the kernel test for a time and takes a screenshot. | The cheapest "does it still boot" check. |
| `trun.sh` | The same for the text setup test's machine. | Driving text setup on the virtual machine. |
| `wiz64.sh` | Drives ARM64 GUI setup through its first wizard pages. | Setup in the virtual machine without an answer file. |
| `wizrest.sh` | Presses Enter on each remaining wizard page that stays unchanged. | The rest of that wizard. |
| `x86run.sh` | Copies files to the guest, boots, attaches the x86 tracer and starts a program. | The test loop for x86 programs under WOW64. |
