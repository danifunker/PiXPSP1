# ntfetch: one recipe for both ports (build/get-apps.sh). PORTS names the ports it exists for; the section of
# the port being made ($PORT) says how it is got.
PORTS="arm32 arm64"
case $PORT in
arm32)
    # ntfetch, the system at a glance in the style of WinMSD, https://github.com/tenox7/ntfetch: its build for PINT 4.0,
    # from the newest release that has it (built there with the PINT 4.0 SDK), into \APPS\NTFETCH. In Programs > Apps and
    # on the desktop (syssetup.inf).
    REPO=tenox7/ntfetch
    GET="ntfetch.exe=ntfetch-arm-pint40.exe"
    DEST=APPS/NTFETCH
    FILES=ntfetch.exe
    ;;
arm64)
    # ntfetch (tenox7/ntfetch) for the ARM64 port: its own Makefile, unchanged (it knows ARM64 already)
    DEST=NT4APPS/APPS/NTFETCH
    fetch() { git clone -q https://github.com/tenox7/ntfetch . && git checkout -q 1431107bb6bd8fab2ca966954a61cc5b9305d578; }
    build() { "$A64" "nmake -nologo CPU=ARM64"; }
    put() { cp ntfetch.exe "$O/"; }
    ;;
esac
