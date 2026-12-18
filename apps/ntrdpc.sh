# ntrdpc: one recipe for both ports (build/get-apps.sh). PORTS names the ports it exists for; the section of
# the port being made ($PORT) says how it is got.
PORTS="arm32 arm64"
case $PORT in
arm32)
    # ntrdpc, an RDP client, https://github.com/tenox7/ntrdpc: its build for PINT 4.0, from the newest release that has it
    # (built there with the PINT 4.0 SDK), into \APPS\NTRDPC. In Programs > Apps and on the desktop (syssetup.inf).
    REPO=tenox7/ntrdpc
    GET="ntrdpc.exe=ntrdpc-pint40.exe"
    DEST=APPS/NTRDPC
    FILES=ntrdpc.exe
    ;;
arm64)
    # ntrdpc (tenox7/ntrdpc) for the ARM64 port: its makefile, unchanged, as for PINT (TOOLS=pint) with msvcrt.dll
    DEST=NT4APPS/APPS/NTRDPC
    fetch() { git clone -q https://github.com/tenox7/ntrdpc . && git checkout -q f4ac539f991298781e4baa0b52ee4de1a836bb2a; }
    build() { "$A64" "nmake -nologo TOOLS=pint N_CRT=msvcrt.lib"; }
    put() { cp ntrdpc.exe "$O/"; }
    ;;
esac
