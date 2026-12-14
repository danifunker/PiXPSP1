# FileZilla 2.2.32 for the ARM64 port: the source and port of danifunker/nt4ports (filezilla/, local clone
# repos/nt4ports, branch arm64), built by its nt4/build-arm64.sh against XP's own mfc42.dll
DEST=NT4APPS/APPS/FILEZILLA
fetch() { git clone -q -b arm64 "$REPOS/nt4ports" .; }
build() { PIXPSP1=$(dirname "$(dirname "$(dirname "$A64")")") filezilla/nt4/build-arm64.sh; }
put() { cp filezilla/out/arm64/FileZilla.exe filezilla/out/arm64/FzSFtp.exe filezilla/out/arm64/FileZilla.map "$O/"; }
