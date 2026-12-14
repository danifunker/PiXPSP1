# FileZilla 2.2.32 for the ARM64 port: the source and port of danifunker/nt4ports (filezilla/, github.com at
# b002e59), built by its nt4/build-arm64.sh against XP's own mfc42.dll
DEST=NT4APPS/APPS/FILEZILLA
fetch() { git clone -q https://github.com/danifunker/nt4ports nt4ports && git -C nt4ports checkout -q b002e5950aacec78c73d6fc102206e4627c1a848; }
build() { PIXPSP1=$(dirname "$(dirname "$(dirname "$A64")")") nt4ports/filezilla/nt4/build-arm64.sh; }
put() { local o=nt4ports/filezilla/out/arm64; cp $o/FileZilla.exe $o/FzSFtp.exe $o/FileZilla.map "$O/"; }
