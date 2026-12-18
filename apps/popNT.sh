# popNT: one recipe for both ports (build/get-apps.sh). PORTS names the ports it exists for; the section of
# the port being made ($PORT) says how it is got.
PORTS="arm32 arm64"
case $PORT in
arm32)
    # Prince of Persia (SDLPoP), https://github.com/tenox7/popNT: the zip for PINT 4.0 of the newest release that has one
    # (built there with the PINT 4.0 SDK and SDL4NT), a folder with the game and its data, into \GAMES\POP. In Programs >
    # Games (syssetup.inf).
    REPO=tenox7/popNT
    GET="prince-pint40-arm.zip"
    DEST=GAMES/POP
    FILES="prince-pint40-arm/*"
    ;;
arm64)
    # Prince of Persia, SDLPoP (tenox7/popNT) with SDL 2 for NT (tenox7/SDL4NT), for the ARM64 port: the branches arm64
    # of the local clones (repos/popNT: a 64-bit intptr_t; repos/SDL4NT: its NT 4.0 build 64-bit aware, and the real
    # InterlockedCompareExchange in place of its stub, which is not atomic; to be offered to tenox7). The layout of
    # their README: SDL beside popNT.
    DEST=NT4APPS/GAMES/POP
    fetch() { git clone -q -b arm64 "$REPOS/SDL4NT" SDL; git clone -q -b arm64 "$REPOS/popNT" popNT; }
    build() { (cd SDL && "$A64" "nmake -nologo -f Makefile"); (cd popNT/src && "$A64" "nmake -nologo"); }
    put() { cp popNT/src/prince.exe "$O/"; }
    ;;
esac
