# scripts/runtime

Working with a guest or its disk image whatever machine it runs on: typing into it, reading its logs and registry offline, reproducing a reported fault.

Every shell script sources `scripts/common.sh` for its paths (`$PIXP_BUILD`, `$PIXP_LOGS`, ...) and names its
usage in its first comment lines.

| Script | What it does | Why it was written |
|---|---|---|
| `evt.pl` | Prints the records of an NT 5 event log file taken off a disk, optionally filtered by source. | The guest's event logs are the first thing to read after a failed run; no Windows needed. |
| `iisrepro.sh` | On an installed rig image, adds the IIS components with `sysocmgr`, screenshots every 30 s, then tries `cmd` and shuts down. | Reproduced the lost file types and the stall a user saw when installing IIS (card 22). |
| `instreg.sh` | Merges a `.reg` file into the SYSTEM hive of an installed disk image, offline. | Changing a service or driver setting on a test image without booting it. |
| `ktype.pl` | Turns text into the key names of the QEMU monitor's `sendkey` (US keyboard). | Every rig types commands into the guest through the monitor. |
| `mkavirle.pl` | Writes a small AVI with Microsoft RLE frames. | Test media for the multimedia stack that contains nothing copyrighted. |
| `rbpull.sh` | Copies files out of (or one file into) the Windows partition of a card image with `rb-cli`: hives, event logs, setup logs by default. | Reading results after a run without loop devices or mounts. |
| `typ.pl` | Types text into a guest through its monitor socket; can take the text from an environment file. | Typing a value (a product key) without it appearing in a command line or a log. |
