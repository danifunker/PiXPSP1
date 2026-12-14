# PuTTY 0.85 (tenox7/puttyNT) for the ARM64 port: the branch arm64 of the local clone (repos/puttyNT: the
# pointer-sized window words a 64-bit build needs, to be offered to tenox7), nmake CPU=ARM64 with the kit
DEST=NT4APPS/APPS/PUTTY
fetch() { git clone -q -b arm64 "$REPOS/puttyNT" .; }
build() { "$A64" "nmake -nologo CPU=ARM64"; }
put() { cp putty.exe puttytel.exe plink.exe pscp.exe psftp.exe psocks.exe pageant.exe puttygen.exe "$O/"; }
