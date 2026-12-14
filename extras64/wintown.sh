# WiNTown (tenox7/wintown, with its submodule micropolis) for the ARM64 port: the branch arm64 of the local clone
# (repos/wintown: the window procedure of the preview by SetWindowLongPtr, to be offered to tenox7)
DEST=NT4APPS/GAMES/WINTOWN
fetch() { git clone -q -b arm64 "$REPOS/wintown" . && git -c protocol.file.allow=always submodule -q update --init; }
build() { "$A64" "nmake -nologo"; }
put() { cp wintown.exe "$O/"; }
