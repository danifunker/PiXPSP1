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
