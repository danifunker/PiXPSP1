# The games of tenox7/ntgames for the ARM64 port: the branch arm64 of the local clone (repos/ntgames: arm64.sh,
# as pint.sh builds them for PINT, to be offered to tenox7)
DEST=NT4APPS/GAMES/NTGAMES
fetch() { git clone -q -b arm64 "$REPOS/ntgames" .; }
build() { A64=$A64 ./arm64.sh; }
put() { cp out/arm64/*.exe "$O/"; }
