# OpenTTD (tenox7/openttdNT, the C OpenTTD of 2004) for the ARM64 port: the branch arm64 of the local clone
# (repos/openttdNT: the station window's widget swap without a 32-bit pointer, to be offered to tenox7), its
# Makefile. The data, saves and configuration are those of the 32-bit card.
DEST=NT4APPS/GAMES/OPENTTD
fetch() { git clone -q -b arm64 "$REPOS/openttdNT" .; }
build() { "$A64" "nmake -nologo"; }
put() { cp ttd.exe "$O/"; }
