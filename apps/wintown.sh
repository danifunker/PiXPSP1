# wintown: one recipe for both ports (build/get-apps.sh). PORTS names the ports it exists for; the section of
# the port being made ($PORT) says how it is got.
PORTS="arm32 arm64"
case $PORT in
arm32)
    # WiNTown, a port of Micropolis, https://github.com/tenox7/wintown: its build for PINT 4.0, from the newest release that
    # has it (built there with the PINT 4.0 SDK), into \GAMES\WINTOWN, with the LICENSE of that release (GPL 3.0 with
    # Electronic Arts' additional terms). In Programs > Games (syssetup.inf).
    REPO=tenox7/wintown
    GET="wintown.exe=wintown-arm-pint40.exe LICENSE=/LICENSE"
    BUILD='perl -pi -e "s/\r*\$/\r/" LICENSE'
    DEST=GAMES/WINTOWN
    FILES="wintown.exe LICENSE"
    ;;
arm64)
    # WiNTown (tenox7/wintown, with its submodule micropolis) for the ARM64 port: unchanged upstream, its Makefile.
    # (The subclassing that would cut a pointer to 32 bits is only compiled for NT 3.x, OLD_NT in gdifix.h.)
    DEST=NT4APPS/GAMES/WINTOWN
    fetch() {
        git clone -q https://github.com/tenox7/wintown . && git checkout -q 10a1452668e019f97fa398c52ccae33c10ef1964
        git submodule -q update --init
    }
    build() { "$A64" "nmake -nologo"; }
    put() { cp wintown.exe "$O/"; }
    ;;
esac
