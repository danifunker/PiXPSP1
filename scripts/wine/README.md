# scripts/wine



Every shell script sources `scripts/common.sh` for its paths (`$PIXP_BUILD`, `$PIXP_LOGS`, ...) and names its
usage in its first comment lines.

| Script | What it does | Why it was written |
|---|---|---|
| `parity-com.pl` | Step 2b of the Wine parity plan: the COM classes (CLSID, name, ProgID, threading model) and type libraries a hive registers to each module, compared between a reference hive (an installed XP) and the port's. | Wine modules can implement a class and not register it, or not implement it at all; either leaves a ProgID of XP without its object. |
| `parity-ref.sh` | Step 1 of the Wine parity plan: for each Wine module the port builds, fetches the Microsoft file it stands in for from the XP SP1 CD, an installed x86 XP and XP x64 (system32 and SysWOW64) into BigDisk/pixp-wineref, and prints a table of versions. | Two Help and Support failures (2026-12-19) came from Wine modules doing less than Microsoft's; the parity checks need Microsoft's files side by side with the port's. |
| `parity-stubs.py` | Step 2c of the Wine parity plan: the functions of a Wine module that only say FIXME and fail, and the files of the source trees that call a method of the same name. | A Wine stub is harmless until XP calls it; this sets each stub against XP's callers to find the ones that matter. |
| `peinfo.py` | Reads a PE image's machine, file version, exports (ordinal and name) and imported DLLs, without any library; for the port's ARM images and Microsoft's x86/x64 ones alike. | The Wine parity checks compare the port's Wine modules with Microsoft's files, and the host has no PE library. |
