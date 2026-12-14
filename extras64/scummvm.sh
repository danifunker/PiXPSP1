# ScummVM 2.9.1 with SDL 1.2.15 and zlib, for the ARM64 port: the release sources of ScummVM and SDL, the NT 4.0
# patch and the arm64/build.sh of danifunker/nt4ports (scummvm-2.9; local clone repos/nt4ports, branch arm64),
# the same engines as the 32-bit card's build. Long: some thousands of files, four compiles at a time.
DEST=NT4APPS/GAMES/SCUMMVM
fetch() {
    curl -fsSL -o scummvm-2.9.1.tar.gz https://github.com/scummvm/scummvm/archive/refs/tags/v2.9.1.tar.gz
    curl -fsSL -o sdl-1.2.15.tar.gz https://github.com/libsdl-org/SDL-1.2/archive/refs/tags/release-1.2.15.tar.gz
    printf "%s  %s\n" 934762207a78193cd7dada4947f1cebe06575db452b3cd0f247b229a7d8b4c1f scummvm-2.9.1.tar.gz \
        5172f97606100080603a48e5279a2b90213905c77e17953ce2a13cff03e10bef sdl-1.2.15.tar.gz | sha256sum -c --quiet -
    tar xzf scummvm-2.9.1.tar.gz && tar xzf sdl-1.2.15.tar.gz && mv SDL-1.2-release-1.2.15 SDL-1.2.15 && rm -f ./*.tar.gz
    git clone -q -b arm64 "$REPOS/nt4ports" nt4ports
    (cd scummvm-2.9.1 && patch -p1 --binary -s < ../nt4ports/scummvm-2.9/patches/scummvm-2.9.1-nt4.diff)
}
build() { PIXPSP1=$(dirname "$(dirname "$(dirname "$A64")")") nt4ports/scummvm-2.9/arm64/build.sh scummvm-2.9.1 SDL-1.2.15; }
put() { cp scummvm-2.9.1/obj-arm64/scummvm.exe "$O/"; }
