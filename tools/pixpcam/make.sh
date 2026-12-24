#!/usr/bin/env bash
# The camera update for an installed ARM64 system: the video capture driver for a USB video class camera
# (drivers/pixpuvc, with its INF), the USB driver with isochronous transfers of a high-speed camera
# (bcmusb.sys), camset.exe (Camera Settings: the picture with sliders; a Start menu entry), camtest.exe, a catalog signed with the port's key
# (sign/), devcon.exe and pixpcat.exe of the build, and install.cmd beside this script.
#
# Usage:  tools/pixpcam/make.sh [OUTDIR]      # default: <build>/pi-update/pixpcam, pixpcam.zip and .iso beside it
#
# Run from the repository; the build is the ARM64 mirror (work64) of build/local.conf (PIXP_BUILD). Logs to
# <build>/logs/pixpcam.log.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"; R="$(cd "$HERE/../.." && pwd)"
. "$R/build/local.conf"
T=$PIXP_BUILD/work64/RASPI/obj; K=$R/sign
U=${1:-$PIXP_BUILD/pi-update/pixpcam}; L=$PIXP_BUILD/logs/pixpcam.log
{
echo "== $(date '+%F %T') pixpcam/make.sh -> $U"
[ -s "$K/signer.key" ] || { echo "pixpcam: no signing key in $K"; exit 1; }
rm -rf "$U"; mkdir -p "$U/arm64"
for f in pixpuvc bcmusb; do
    [ ! -s "$T/xp/image/$f.unresolved" ] || { echo "pixpcam: $f.sys has unresolved names"; exit 1; }
    cp "$T/xp/image/$f.sys" "$U/$f.sys"
done
sed -e 's/\r$//' -e 's/$/\r/' "$HERE/pixpuvc.inf" > "$U/pixpuvc.inf"
cp "$T/xp/image/devcon.exe" "$T/xp/image/pixpcat.exe" "$T/xp/image/camtest.exe" "$T/xp/image/camset.exe" "$U/"
sed -e 's/\r$//' -e 's/$/\r/' "$HERE/shortcut.vbs" > "$U/shortcut.vbs"
# The files of ks.inf the driver's INF asks for (Needs=KS.Registration, Stream.Registration): beside the INF,
# in the directory of the platform (tools/piaudio/make.sh says why).
for f in ks.sys ksproxy.ax ksuser.dll stream.sys; do cp "$T/xp/image/$f" "$U/arm64/$f"; done
sed -e 's/\r$//' -e 's/$/\r/' "$HERE/install.cmd" > "$U/install.cmd"
perl "$R/tools/xpmakecat.pl" -osattr 2:5.1 -sign "$K/signer.key" "$K/signer.cer" "$K/testroot.cer" "$U/pixpuvc.cat" "$U/pixpuvc.sys" "$U/pixpuvc.inf" "$U/bcmusb.sys" "$U"/arm64/* > /dev/null
(cd "$U" && sha256sum pixpuvc.sys bcmusb.sys pixpuvc.cat)
(cd "$(dirname "$U")" && rm -f "$(basename "$U").zip" && zip -q -r "$(basename "$U").zip" "$(basename "$U")")
rm -f "$U.iso"; genisoimage -quiet -J -r -V PIXPCAM -o "$U.iso" "$U"
echo "pixpcam: $U, $U.zip and $U.iso"
} 2>&1 | tee -a "$L"
