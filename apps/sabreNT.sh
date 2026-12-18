# sabreNT: one recipe for both ports (build/get-apps.sh). PORTS names the ports it exists for; the section of
# the port being made ($PORT) says how it is got.
PORTS="arm32 arm64"
case $PORT in
arm32)
    # Sabre, the Korean War jet fighter simulator, https://github.com/tenox7/sabreNT: the zip for PINT 4.0 of the newest
    # release that has one (built there with the PINT 4.0 SDK), a folder with the game and its data, into \GAMES\SABRE. In
    # Programs > Games (syssetup.inf).
    REPO=tenox7/sabreNT
    GET="sabre-pint40-arm.zip"
    DEST=GAMES/SABRE
    FILES="sabre-pint40-arm/*"
    ;;
arm64)
    # SABRE (tenox7/sabreNT) for the ARM64 port: the branch arm64 of the local clone (repos/sabreNT: window procedures
    # with WPARAM and LPARAM, to be offered to tenox7), its Makefile
    DEST=NT4APPS/GAMES/SABRE
    fetch() { git clone -q -b arm64 "$REPOS/sabreNT" .; }
    build() { "$A64" "nmake -nologo"; }
    put() { cp sabre.exe "$O/"; }
    ;;
esac
