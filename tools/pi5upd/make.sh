#!/usr/bin/env bash
# The update "Pi 5 memory" for an installed ARM64 system (a Pi 4 or Pi 5 installed from card41 or later), made of
# the ARM64 build: the multiprocessor kernel (under both of its names, as the Pi cards have it), the HAL and the
# ARC firmware, a catalog of them signed with the port's key (sign/, as the catalogs of a card are), update.cmd
# and README.txt beside this script, pixpcat.exe.
#
# Usage:  tools/pi5upd/make.sh [OUTDIR]      # default: <build>/pi-update/pi5upd, and pi5upd.zip beside it
#
# Run from the repository; the build is the ARM64 mirror (work64) of build/local.conf (PIXP_BUILD). Logs to
# <build>/logs/pi5upd.log.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"; R="$(cd "$HERE/../.." && pwd)"
. "$R/build/local.conf"
T=$PIXP_BUILD/work64/RASPI/obj; K=$R/sign
U=${1:-$PIXP_BUILD/pi-update/pi5upd}; L=$PIXP_BUILD/logs/pi5upd.log
{
echo "== $(date '+%F %T') pi5upd/make.sh -> $U"
[ -s "$K/signer.key" ] || { echo "pi5upd: no signing key in $K"; exit 1; }
rm -rf "$U"; mkdir -p "$U/arm64"
cp "$T/xp/kernel/mp/ntkrnlmp.exe" "$U/arm64/ntkrnlmp.exe"
cp "$T/xp/kernel/mp/ntkrnlmp.exe" "$U/arm64/ntoskrnl.exe"
cp "$T/xp/image/hal.dll" "$U/arm64/hal.dll"
# the Ethernet, sound and wireless drivers with their Pi 5 parts, and the setup information that names
# the RP1's Ethernet controller
for d in bcmeth bcmsound bcmwlan; do
    cp "$T/xp/image/$d.sys" "$U/arm64/$d.sys"
    [ ! -s "$T/xp/image/$d.unresolved" ] || { echo "pi5upd: $d.sys has unresolved names"; exit 1; }
done
sed -e 's/\r$//' -e 's/$/\r/' "$R/drivers/inf/raspinet.inf" > "$U/arm64/raspinet.inf"
cp "$T/arcfw64.bin" "$U/arcfw64.bin"
for f in ntkrnlmp.exe hal.dll; do
    n=$(dirname "$T/xp/kernel/mp/$f"); [ $f = hal.dll ] && n=$T/xp/image
    [ ! -s "$n/${f%.*}.unresolved" ] || { echo "pi5upd: $f has unresolved names"; exit 1; }
done
# system DLLs replaced while they are in use (update.cmd renames the old one away first): the shell and the
# hardware detection service, whose interface carries the mount point callback as 64 bits (2026-12-22)
for d in shell32.dll shsvcs.dll ActXPrxy.dll; do
    cp "$T/xp/image/$d" "$U/arm64/$(echo $d | tr A-Z a-z)"
    [ ! -s "$T/xp/image/${d%.*}.unresolved" ] || { echo "pi5upd: $d has unresolved names"; exit 1; }
done
cp "$T/xp/image/pixpcat.exe" "$U/pixpcat.exe"
for f in update.cmd README.txt; do sed -e 's/\r$//' -e 's/$/\r/' "$HERE/$f" > "$U/$f"; done
perl "$R/tools/xpmakecat.pl" -osattr 2:5.1 -sign "$K/signer.key" "$K/signer.cer" "$K/testroot.cer" "$U/pi5upd.cat" "$U"/arm64/* > /dev/null
(cd "$U" && sha256sum arm64/* arcfw64.bin pi5upd.cat)
(cd "$(dirname "$U")" && rm -f "$(basename "$U").zip" && zip -q -r "$(basename "$U").zip" "$(basename "$U")")
echo "pi5upd: $U and $U.zip ($(du -k "$U.zip" | cut -f1) KB)"
} 2>&1 | tee -a "$L"
