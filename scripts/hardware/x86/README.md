# scripts/hardware/x86

A reference x86 Windows XP machine, to compare behaviour with Microsoft's own binaries.

Every shell script sources `scripts/common.sh` for its paths (`$PIXP_BUILD`, `$PIXP_LOGS`, ...) and names its
usage in its first comment lines.

| Script | What it does | Why it was written |
|---|---|---|
| `xr.sh` | Keeps an x86 Windows XP machine with Microsoft's own Remote Desktop running: start, screenshot, keys, stop. | The reference client and server for the Terminal Services work. |
