# scripts/hardware/arm32

The 32-bit ARM port in QEMU: a kit of scripts around numbered slots (`VM=1` to `4`), each slot one emulated machine with its own disk, monitor and logs. `env.sh` names a slot's files; every other script here sources it.

Every shell script sources `scripts/common.sh` for its paths (`$PIXP_BUILD`, `$PIXP_LOGS`, ...) and names its
usage in its first comment lines.

| Script | What it does | Why it was written |
|---|---|---|
| `a32.sh` | Keeps the installed 32-bit ARM system running beside the ARM64 work: start, screenshot, keys, stop. | Comparing behaviour with the 32-bit port. |
| `boot.sh` | Starts the emulator of a slot on its disk as it is. | Base of every 32-bit run. |
| `bootloop.sh` | Boots an installation N times, logging exceptions and process exits each time. | Faults that showed in one boot of several. |
| `cmds.sh` | Boots an installation, waits for the desktop and runs commands, each with a screenshot. | The standard pass on an installed 32-bit image. |
| `desktop.sh` | Waits until the screen of a slot shows the desktop (by its colours) or a time runs out. | Every pass on an installed image starts by knowing the desktop is there. |
| `env.sh` | The names of one emulated 32-bit machine by its slot (disk, serial log, monitor, pid). | Up to four machines side by side without stepping on each other. |
| `exlog.py` | Logs exceptions and process exits of a 32-bit guest without stopping it for long. | A fault that appeared once in several boots (used by bootloop.sh). |
| `install.sh` | A whole installation from the setup card in a slot. | Verifying a 32-bit card. |
| `ipstrace.py` | Traces the TCP/IP stack's entry points in a 32-bit guest. | The network bring-up. |
| `keys.sh` | Sends keys to the machine of a slot. | As pikey.sh. |
| `kill.sh` | Stops the emulator of a slot, and only that one, by its recorded pid. | Other emulators on the host must not be touched. |
| `look.pl` | Reduces a screen dump to a few numbers and a signature of the dialog shown. | How the wizard answerer and the watcher recognise a page without reading text. |
| `poolwatch.sh` | Watches nonpaged pool use and the worker threads of each svchost. | A pool leak in a service host. |
| `sampler.sh` | Every few seconds logs which process each processor of the emulator runs. | Seeing what a guest is busy with over minutes, without stopping it for long. |
| `sdtime.sh` | Times a shutdown of the running installation. | A shutdown that took minutes. |
| `shot.sh` | Takes a screenshot of the machine of a slot. | As above. |
| `threads.sh` | The threads of processes named by image-name prefix, on a 32-bit guest. | Same question as st.py, from the shell. |
| `type.sh` | Types a string into the machine of a slot, key by key. | Commands for the Run dialog. |
| `vread.pl` | Reads words of a process's user memory through the emulator's monitor and the page tables. | Looking at user memory when no gdb was attached. |
| `watch.sh` | Looks at the guest's screen every 15 s and returns once it shows something new or a named state. | Replaces fixed waits: a stage is noticed when it happens. |
| `wiz.sh` | Answers the pages of XP's GUI setup wizard, each recognised by its picture. | Setup's real wizard had to be driven, not bypassed. |
