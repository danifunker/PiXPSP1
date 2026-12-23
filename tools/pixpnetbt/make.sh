#!/usr/bin/env bash
# The fix of NetBT for an installed ARM64 system: netbt.sys (the routine that logs a duplicate computer name
# wrote past its buffer and stopped the system with 0xA), a catalog signed with the port's key (sign/),
# pixpcat.exe of the build, and install.cmd beside this script.
#
# Usage:  tools/pixpnetbt/make.sh [OUTDIR]      # default: <build>/pi-update/pixpnetbt, pixpnetbt.zip and .iso beside it
#
# Run from the repository; the build is the ARM64 mirror (work64) of build/local.conf (PIXP_BUILD). Logs to
# <build>/logs/pixpnetbt.log.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"; R="$(cd "$HERE/../.." && pwd)"
. "$R/build/local.conf"
T=$PIXP_BUILD/work64/RASPI/obj; K=$R/sign
U=${1:-$PIXP_BUILD/pi-update/pixpnetbt}; L=$PIXP_BUILD/logs/pixpnetbt.log
{
echo "== $(date '+%F %T') pixpnetbt/make.sh -> $U"
[ -s "$K/signer.key" ] || { echo "pixpnetbt: no signing key in $K"; exit 1; }
rm -rf "$U"; mkdir -p "$U"
[ ! -s "$T/xp/image/netbt.unresolved" ] || { echo "pixpnetbt: netbt.sys has unresolved names"; exit 1; }
cp "$T/xp/image/netbt.sys" "$U/netbt.sys"
cp "$T/xp/image/pixpcat.exe" "$U/"
sed -e 's/\r$//' -e 's/$/\r/' "$HERE/install.cmd" > "$U/install.cmd"
perl "$R/tools/xpmakecat.pl" -osattr 2:5.1 -sign "$K/signer.key" "$K/signer.cer" "$K/testroot.cer" "$U/pixpnetbt.cat" "$U/netbt.sys" > /dev/null
(cd "$U" && sha256sum netbt.sys pixpnetbt.cat)
(cd "$(dirname "$U")" && rm -f "$(basename "$U").zip" && zip -q -r "$(basename "$U").zip" "$(basename "$U")")
rm -f "$U.iso"; genisoimage -quiet -J -r -V PIXPNETBT -o "$U.iso" "$U"
echo "pixpnetbt: $U, $U.zip and $U.iso"
} 2>&1 | tee -a "$L"
