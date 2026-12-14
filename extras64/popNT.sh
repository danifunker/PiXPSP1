# Prince of Persia, SDLPoP (tenox7/popNT) with SDL 2 for NT (tenox7/SDL4NT), for the ARM64 port: the branches arm64
# of the local clones (repos/popNT: a 64-bit intptr_t; repos/SDL4NT: its NT 4.0 build 64-bit aware, and the real
# InterlockedCompareExchange in place of its stub, which is not atomic; to be offered to tenox7). The layout of
# their README: SDL beside popNT.
DEST=NT4APPS/GAMES/POP
fetch() { git clone -q -b arm64 "$REPOS/SDL4NT" SDL; git clone -q -b arm64 "$REPOS/popNT" popNT; }
build() { (cd SDL && "$A64" "nmake -nologo -f Makefile"); (cd popNT/src && "$A64" "nmake -nologo"); }
put() { cp popNT/src/prince.exe "$O/"; }
