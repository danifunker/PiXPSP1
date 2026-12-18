# doom: one recipe for both ports (build/get-apps.sh). PORTS names the ports it exists for; the section of
# the port being made ($PORT) says how it is got.
PORTS="arm64"
case $PORT in
arm64)
    # chocolate-doom (danifunker/pixpports) for the ARM64 port. pixpports builds with make-xplib in a PiXPSP1 build tree, which for
    # ARM64 is work64, the XP session's: so not here. The image is the one that build made (2026-12-14, local clone
    # repos/pixpports, branch arm64: PIXP_BUILD=work64/RASPI build.sh sdl12 sdl12/main sdl12/mixer sdl12/net chocdoom
    # sdlquake), kept in BigDisk/pixp-apps64/built/pixpports. To build it again: the same, in a window agreed with the
    # XP session.
    DEST=PIXPPORTS/GAMES/DOOM
    fetch() { :; }
    build() { test -s "$APPS64/built/pixpports/chocolate-doom.exe"; }
    put() { cp "$APPS64/built/pixpports/chocolate-doom.exe" "$O/"; }
    ;;
esac
