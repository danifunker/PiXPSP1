# openttdNT: one recipe for both ports (build/get-apps.sh). PORTS names the ports it exists for; the section of
# the port being made ($PORT) says how it is got.
PORTS="arm32 arm64"
case $PORT in
arm32)
    # OpenTTD, https://github.com/tenox7/openttdNT: its build for PINT 4.0 and the data (release.zip, the folder release
    # with the builds for other CPUs, left out), from the newest release that has both (the exe built there with the PINT
    # 4.0 SDK), into \GAMES\OPENTTD. In Programs > Games (syssetup.inf).
    REPO=tenox7/openttdNT
    GET="ttd.exe=ttd-pint40-arm.exe release.zip"
    DEST=GAMES/OPENTTD
    FILES="ttd.exe release/*.txt release/*.lng release/*.grf release/*.cat release/*.dat release/*.cfg release/*.sav
        release/MIDI"
    ;;
arm64)
    # OpenTTD (tenox7/openttdNT, the C OpenTTD of 2004) for the ARM64 port: the branch arm64 of the local clone
    # (repos/openttdNT: the station window's widget swap without a 32-bit pointer, to be offered to tenox7), its
    # Makefile. The data, saves and configuration are those of the 32-bit card.
    DEST=NT4APPS/GAMES/OPENTTD
    fetch() { git clone -q -b arm64 "$REPOS/openttdNT" .; }
    build() { "$A64" "nmake -nologo"; }
    put() { cp ttd.exe "$O/"; }
    ;;
esac
