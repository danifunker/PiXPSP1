# SABRE (tenox7/sabreNT) for the ARM64 port: the branch arm64 of the local clone (repos/sabreNT: window procedures
# with WPARAM and LPARAM, to be offered to tenox7), its Makefile
DEST=NT4APPS/GAMES/SABRE
fetch() { git clone -q -b arm64 "$REPOS/sabreNT" .; }
build() { "$A64" "nmake -nologo"; }
put() { cp sabre.exe "$O/"; }
