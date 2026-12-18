# scummvm: one recipe for both ports (build/get-apps.sh). PORTS names the ports it exists for; the section of
# the port being made ($PORT) says how it is got.
PORTS="arm32 arm64"
case $PORT in
arm32)
    # ScummVM, which plays classic adventure and role-playing games from their original data files, an unofficial port of
    # ScummVM 2.9.1 to Windows NT 4.0 on ARM, https://github.com/danifunker/nt4ports (folder scummvm-2.9): the zip for ARM
    # of the newest release that has one (built there with the PINT 4.0 SDK), a folder with ScummVM, its scummvm.ini (which
    # keeps its settings, saved games and log beside it), scummvm-nosound.bat and the licences, into \GAMES\SCUMMVM (no
    # games). The pattern takes ScummVM 2 only: the same release has 0.6.1 for ARM too. In Programs > Games
    # (syssetup.inf), started in its folder.
    REPO=danifunker/nt4ports
    GET="scummvm-2.*-nt4-arm.zip"
    DEST=GAMES/SCUMMVM
    FILES="scummvm-2.*-nt4-arm/*"
    ;;
arm64)
    # ScummVM 2.9.1 with SDL 1.2.15 and zlib, for the ARM64 port: the release sources of ScummVM and SDL, the NT 4.0
    # patch and the arm64/build.sh of danifunker/nt4ports (scummvm-2.9; github.com/danifunker/nt4ports at b002e59),
    # the same engines as the 32-bit card's build. Long: some thousands of files, four compiles at a time.
    DEST=NT4APPS/GAMES/SCUMMVM
    fetch() {
        git clone -q https://github.com/danifunker/nt4ports nt4ports && git -C nt4ports checkout -q b002e5950aacec78c73d6fc102206e4627c1a848
        curl -fsSL -o scummvm-2.9.1.tar.gz https://github.com/scummvm/scummvm/archive/refs/tags/v2.9.1.tar.gz
        curl -fsSL -o sdl-1.2.15.tar.gz https://github.com/libsdl-org/SDL-1.2/archive/refs/tags/release-1.2.15.tar.gz
        printf "%s  %s\n" 934762207a78193cd7dada4947f1cebe06575db452b3cd0f247b229a7d8b4c1f scummvm-2.9.1.tar.gz \
            5172f97606100080603a48e5279a2b90213905c77e17953ce2a13cff03e10bef sdl-1.2.15.tar.gz | sha256sum -c --quiet -
        tar xzf scummvm-2.9.1.tar.gz && tar xzf sdl-1.2.15.tar.gz && mv SDL-1.2-release-1.2.15 SDL-1.2.15 && rm -f ./*.tar.gz
        (cd scummvm-2.9.1 && patch -p1 --binary -s < ../nt4ports/scummvm-2.9/patches/scummvm-2.9.1-nt4.diff)
    }
    build() { PIXPSP1=$(dirname "$(dirname "$(dirname "$A64")")") nt4ports/scummvm-2.9/arm64/build.sh scummvm-2.9.1 SDL-1.2.15; }
    put() { cp scummvm-2.9.1/obj-arm64/scummvm.exe "$O/"; }
    ;;
esac
