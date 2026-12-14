# ntfetch (tenox7/ntfetch) for the ARM64 port: its own Makefile, unchanged (it knows ARM64 already)
DEST=NT4APPS/APPS/NTFETCH
fetch() { git clone -q https://github.com/tenox7/ntfetch . && git checkout -q 1431107bb6bd8fab2ca966954a61cc5b9305d578; }
build() { "$A64" "nmake -nologo CPU=ARM64"; }
put() { cp ntfetch.exe "$O/"; }
