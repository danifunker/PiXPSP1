# puttyNT: one recipe for both ports (build/get-apps.sh). PORTS names the ports it exists for; the section of
# the port being made ($PORT) says how it is got.
PORTS="arm32 arm64"
case $PORT in
arm32)
    # PuTTY, the SSH and Telnet client, https://github.com/tenox7/puttyNT: the zip for PINT 4.0 of the newest release that
    # has one (built there with the PINT 4.0 SDK), a folder with PuTTY, PuTTYtel, Plink, PSCP, PSFTP, PSOCKS, Pageant,
    # PuTTYgen and the licence, into \APPS\PUTTY. PuTTY is in Programs > Apps and on the desktop (syssetup.inf).
    REPO=tenox7/puttyNT
    GET="puttynt-*-pint40-arm.zip"
    DEST=APPS/PUTTY
    FILES="puttynt-*-pint40-arm/*"
    ;;
arm64)
    # PuTTY 0.85 (tenox7/puttyNT) for the ARM64 port: the branch arm64 of the local clone (repos/puttyNT: the
    # pointer-sized window words a 64-bit build needs, to be offered to tenox7), nmake CPU=ARM64 with the kit
    DEST=NT4APPS/APPS/PUTTY
    fetch() { git clone -q -b arm64 "$REPOS/puttyNT" .; }
    build() { "$A64" "nmake -nologo CPU=ARM64"; }
    put() { cp putty.exe puttytel.exe plink.exe pscp.exe psftp.exe psocks.exe pageant.exe puttygen.exe "$O/"; }
    ;;
esac
