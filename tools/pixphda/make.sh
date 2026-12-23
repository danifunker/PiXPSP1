#!/usr/bin/env bash
# The High Definition Audio driver (drivers/pixphda) as a package for an installed ARM64 system: pixphda.sys,
# its INF, a catalog signed with the port's key (sign/), devcon.exe and pixpcat.exe of the build, and
# install.cmd beside this script.
#
# Usage:  tools/pixphda/make.sh [OUTDIR]      # default: <build>/pi-update/pixphda, and pixphda.zip beside it
#
# Run from the repository; the build is the ARM64 mirror (work64) of build/local.conf (PIXP_BUILD). Logs to
# <build>/logs/pixphda.log.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"; R="$(cd "$HERE/../.." && pwd)"
. "$R/build/local.conf"
T=$PIXP_BUILD/work64/RASPI/obj; K=$R/sign
U=${1:-$PIXP_BUILD/pi-update/pixphda}; L=$PIXP_BUILD/logs/pixphda.log
{
echo "== $(date '+%F %T') pixphda/make.sh -> $U"
[ -s "$K/signer.key" ] || { echo "pixphda: no signing key in $K"; exit 1; }
rm -rf "$U"; mkdir -p "$U"
[ ! -s "$T/xp/image/pixphda.unresolved" ] || { echo "pixphda: pixphda.sys has unresolved names"; exit 1; }
cp "$T/xp/image/pixphda.sys" "$U/pixphda.sys"
sed -e 's/\r$//' -e 's/$/\r/' "$HERE/pixphda.inf" > "$U/pixphda.inf"
cp "$T/xp/image/devcon.exe" "$T/xp/image/pixpcat.exe" "$U/"
# The files of ks.inf and wdmaudio.inf that the driver's INF asks for (Needs=KS.Registration,
# WDMAUDIO.Registration): for an INF outside the Windows directory setup looks for them beside that INF, in
# the directory of the platform, not in the Windows source (XP itself finds them in its driver cache first,
# which the port does not have). They are in the catalog: the build's may not be the card's.
mkdir -p "$U/arm64"
for f in ks.sys ksproxy.ax ksuser.dll drmk.sys portcls.sys stream.sys wdmaud.drv; do
    cp "$T/xp/image/$f" "$U/arm64/$f"
    [ ! -s "$T/xp/image/${f%.*}.unresolved" ] || { echo "pixphda: $f has unresolved names"; exit 1; }
done
for f in install.cmd; do sed -e 's/\r$//' -e 's/$/\r/' "$HERE/$f" > "$U/$f"; done
perl "$R/tools/xpmakecat.pl" -osattr 2:5.1 -sign "$K/signer.key" "$K/signer.cer" "$K/testroot.cer" "$U/pixphda.cat" "$U/pixphda.sys" "$U/pixphda.inf" "$U"/arm64/* > /dev/null
(cd "$U" && sha256sum pixphda.sys pixphda.inf pixphda.cat)
(cd "$(dirname "$U")" && rm -f "$(basename "$U").zip" && zip -q -r "$(basename "$U").zip" "$(basename "$U")")
echo "pixphda: $U and $U.zip ($(du -k "$U.zip" | cut -f1) KB)"
} 2>&1 | tee -a "$L"
