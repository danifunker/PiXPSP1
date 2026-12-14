# The games of tenox7/ntgames for the ARM64 port: the branch arm64 of the local clone (repos/ntgames: pint.sh takes
# arm64 next to 35 and 40, with a64.sh as A64; offered to tenox7 as tenox7/ntgames#3)
DEST=NT4APPS/GAMES/NTGAMES
fetch() { git clone -q -b arm64 "$REPOS/ntgames" .; }
build() { A64=$A64 ./pint.sh arm64; }
put() { cp out/arm64/*.exe "$O/"; }
