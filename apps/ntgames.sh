# ntgames: one recipe for both ports (build/get-apps.sh). PORTS names the ports it exists for; the section of
# the port being made ($PORT) says how it is got.
PORTS="arm32 arm64"
case $PORT in
arm32)
    # The games of NT Games, https://github.com/tenox7/ntgames: 2048, Breakout, Bubble Breaker, Moon Lander, Missile
    # Command, NT Rigue, RISCoban, RISCque, Snake, Sokoban and Tankz, from the zip for PINT 4.0 of the newest release that
    # has one (built there with the PINT 4.0 SDK), into \GAMES\NTGAMES. In Programs > Games (syssetup.inf).
    REPO=tenox7/ntgames
    GET="ntgames-pint40.zip"
    DEST=GAMES/NTGAMES
    FILES="*.exe"
    ;;
arm64)
    # The games of tenox7/ntgames for the ARM64 port: the branch arm64 of the local clone (repos/ntgames: pint.sh takes
    # arm64 next to 35 and 40, with a64.sh as A64; offered to tenox7 as tenox7/ntgames#3)
    DEST=NT4APPS/GAMES/NTGAMES
    fetch() { git clone -q -b arm64 "$REPOS/ntgames" .; }
    build() { A64=$A64 ./pint.sh arm64; }
    put() { cp out/arm64/*.exe "$O/"; }
    ;;
esac
