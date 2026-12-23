#!/usr/bin/env bash
# The AHCI CD/DVD driver (drivers/pixpahci) as a package for an installed system: pixpahci.sys, its INF, a
# signed catalog, devcon and pixpcat, and install.cmd.
# Usage:  tools/pixpahci/make.sh [OUTDIR]      # default: <build>/pi-update/pixpahci, and pixpahci.zip beside it
# Run from the repository; the build is the ARM64 mirror (work64) of build/local.conf (PIXP_BUILD). Logs to
# <build>/logs/pixpahci.log.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"; R="$(cd "$HERE/../.." && pwd)"
. "$R/build/local.conf"
T=$PIXP_BUILD/work64/RASPI/obj; K=$R/sign
U=${1:-$PIXP_BUILD/pi-update/pixpahci}; L=$PIXP_BUILD/logs/pixpahci.log
{
echo "== $(date '+%F %T') pixpahci/make.sh -> $U"
[ -s "$K/signer.key" ] || { echo "pixpahci: no signing key in $K"; exit 1; }
rm -rf "$U"; mkdir -p "$U"
[ ! -s "$T/xp/image/pixpahci.unresolved" ] || { echo "pixpahci: pixpahci.sys has unresolved names"; exit 1; }
cp "$T/xp/image/pixpahci.sys" "$U/pixpahci.sys"
sed -e 's/\r$//' -e 's/$/\r/' "$HERE/pixpahci.inf" > "$U/pixpahci.inf"
cp "$T/xp/image/devcon.exe" "$T/xp/image/pixpcat.exe" "$U/"
sed -e 's/\r$//' -e 's/$/\r/' "$HERE/install.cmd" > "$U/install.cmd"
perl "$R/tools/xpmakecat.pl" -osattr 2:5.1 -sign "$K/signer.key" "$K/signer.cer" "$K/testroot.cer" "$U/pixpahci.cat" "$U/pixpahci.sys" "$U/pixpahci.inf" > /dev/null
(cd "$U" && sha256sum pixpahci.sys pixpahci.inf pixpahci.cat)
(cd "$(dirname "$U")" && rm -f "$(basename "$U").zip" && zip -q -r "$(basename "$U").zip" "$(basename "$U")")
echo "pixpahci: $U and $U.zip ($(du -k "$U.zip" | cut -f1) KB)"
} 2>&1 | tee -a "$L"
