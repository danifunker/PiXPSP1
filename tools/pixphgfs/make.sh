#!/usr/bin/env bash
# The shared-folders drive for an installed ARM64 system on a VMware machine: the file system driver
# (drivers/pixphgfs), its network provider (pixphgnp.dll: names the drive for Explorer) and install.cmd beside this script. No INF: the driver is no device's, a service started
# with the system.
#
# Usage:  tools/pixphgfs/make.sh [OUTDIR]      # default: <build>/pi-update/pixphgfs, pixphgfs.zip and .iso beside it
#
# Run from the repository; the build is the ARM64 mirror (work64) of build/local.conf (PIXP_BUILD). Logs to
# <build>/logs/pixphgfs.log.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"; R="$(cd "$HERE/../.." && pwd)"
. "$R/build/local.conf"
T=$PIXP_BUILD/work64/RASPI/obj
U=${1:-$PIXP_BUILD/pi-update/pixphgfs}; L=$PIXP_BUILD/logs/pixphgfs.log
{
echo "== $(date '+%F %T') pixphgfs/make.sh -> $U"
rm -rf "$U"; mkdir -p "$U"
[ ! -s "$T/xp/image/pixphgfs.unresolved" ] || { echo "pixphgfs: pixphgfs.sys has unresolved names"; exit 1; }
cp "$T/xp/image/pixphgfs.sys" "$U/pixphgfs.sys"
cp "$T/xp/image/pixphgnp.dll" "$U/pixphgnp.dll"
sed -e 's/\r$//' -e 's/$/\r/' "$HERE/install.cmd" > "$U/install.cmd"
(cd "$U" && sha256sum pixphgfs.sys)
(cd "$(dirname "$U")" && rm -f "$(basename "$U").zip" && zip -q -r "$(basename "$U").zip" "$(basename "$U")")
rm -f "$U.iso"; genisoimage -quiet -J -r -V PIXPHGFS -o "$U.iso" "$U"
echo "pixphgfs: $U, $U.zip and $U.iso"
} 2>&1 | tee -a "$L"
