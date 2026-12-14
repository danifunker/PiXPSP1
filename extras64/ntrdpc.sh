# ntrdpc (tenox7/ntrdpc) for the ARM64 port: its makefile, unchanged, as for PINT (TOOLS=pint) with msvcrt.dll
DEST=NT4APPS/APPS/NTRDPC
fetch() { git clone -q https://github.com/tenox7/ntrdpc . && git checkout -q f4ac539f991298781e4baa0b52ee4de1a836bb2a; }
build() { "$A64" "nmake -nologo TOOLS=pint N_CRT=msvcrt.lib"; }
put() { cp ntrdpc.exe "$O/"; }
