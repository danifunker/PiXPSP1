# np2: one recipe for both ports (build/get-apps.sh). PORTS names the ports it exists for; the section of
# the port being made ($PORT) says how it is got.
PORTS="arm32 arm64"
case $PORT in
arm32)
    # Neko Project II, the PC-9801 emulator, an unofficial port of np2_gdi 0.81a to Windows NT 4.0,
    # https://github.com/danifunker/nt4ports (folder np2_gdi): the zip for ARM of the newest release that has one (built
    # there with the PINT 4.0 SDK), the emulator and its terms of use, into \APPS\NP2 (no disk images or ROMs). In
    # Programs > Apps (syssetup.inf), started in its folder, where it keeps np2.cfg.
    REPO=danifunker/nt4ports
    GET="np2_gdi-*-nt4-arm.zip"
    DEST=APPS/NP2
    FILES="np2_gdi-*-nt4-arm/*"
    ;;
arm64)
    # Neko Project II, np2_gdi (spaztron64/np2_gdi at the commit of the 32-bit card) for the ARM64 port: with the
    # 64-bit patch and arm64/build.sh of danifunker/nt4ports (github.com/danifunker/nt4ports at b002e59)
    DEST=NT4APPS/APPS/NP2
    fetch() {
        git clone -q https://github.com/danifunker/nt4ports nt4ports && git -C nt4ports checkout -q b002e5950aacec78c73d6fc102206e4627c1a848
        git clone -q https://github.com/spaztron64/np2_gdi && git -C np2_gdi checkout -q ac36bf2195de84f21decc731e6d1d284ec4c0163
        git -C np2_gdi apply "$PWD/nt4ports/np2_gdi/patches/np2_gdi-arm64.diff"
    }
    build() { PIXPSP1=$(dirname "$(dirname "$(dirname "$A64")")") "$PWD/nt4ports/np2_gdi/arm64/build.sh" np2_gdi; }
    put() { cp np2_gdi/obj-arm64/np2.exe "$O/"; }
    ;;
esac
