# CoolPlayer 2.19 (tenox7/coolplayer) for the ARM64 port: the branch arm64 of the local clone (repos/coolplayer:
# pointer-sized window words, to be offered to tenox7), its Makefile with msvcrt.dll in place of -MT
DEST=NT4APPS/APPS/COOLPLAYER
fetch() { git clone -q -b arm64 "$REPOS/coolplayer" .; }
build() { "$A64" 'nmake -nologo "CFLAGS=-nologo -c -MD -Ox -DWIN32 -DNDEBUG"'; }
put() { cp coolplayer.exe "$O/"; }
