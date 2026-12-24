#!/usr/bin/env bash
# The display update for an installed ARM64 system on a virtual machine: efifb.sys (drivers/efifb, which sets
# the modes of VMware's SVGA device and of the boot display of QEMU and UTM), a catalog signed with the port's key (sign/),
# the video port driver that has it leave a mode for a bug check (videoprt.sys), pixpcat.exe of the build, the guest service for a VMware machine (pixpvmt.exe: the screen follows the
# window, the host's clock, clipboard text, shut down from the menu), and install.cmd beside this script.
#
# Usage:  tools/pixpvideo/make.sh [OUTDIR]      # default: <build>/pi-update/pixpvideo, pixpvideo.zip and .iso beside it
#
# Run from the repository; the build is the ARM64 mirror (work64) of build/local.conf (PIXP_BUILD). Logs to
# <build>/logs/pixpvideo.log.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"; R="$(cd "$HERE/../.." && pwd)"
. "$R/build/local.conf"
T=$PIXP_BUILD/work64/RASPI/obj; K=$R/sign
U=${1:-$PIXP_BUILD/pi-update/pixpvideo}; L=$PIXP_BUILD/logs/pixpvideo.log
{
echo "== $(date '+%F %T') pixpvideo/make.sh -> $U"
[ -s "$K/signer.key" ] || { echo "pixpvideo: no signing key in $K"; exit 1; }
rm -rf "$U"; mkdir -p "$U"
[ ! -s "$T/xp/image/efifb.unresolved" ] || { echo "pixpvideo: efifb.sys has unresolved names"; exit 1; }
cp "$T/xp/image/efifb.sys" "$U/efifb.sys"
cp "$T/xp/image/videoprt.sys" "$U/videoprt.sys"
# (and the test driver that stops the system on purpose, for a look at a bug check in a resized mode: not installed)
[ ! -f "$T/xp/image/pixpcrash.sys" ] || cp "$T/xp/image/pixpcrash.sys" "$U/pixpcrash.sys"
cp "$T/xp/image/pixpcat.exe" "$T/xp/image/pixpvmt.exe" "$U/"
sed -e 's/\r$//' -e 's/$/\r/' "$HERE/install.cmd" > "$U/install.cmd"
perl "$R/tools/xpmakecat.pl" -osattr 2:5.1 -sign "$K/signer.key" "$K/signer.cer" "$K/testroot.cer" "$U/pixpvideo.cat" "$U/efifb.sys" "$U/videoprt.sys" "$U/pixpvmt.exe" > /dev/null
(cd "$U" && sha256sum efifb.sys pixpvideo.cat)
(cd "$(dirname "$U")" && rm -f "$(basename "$U").zip" && zip -q -r "$(basename "$U").zip" "$(basename "$U")")
rm -f "$U.iso"; genisoimage -quiet -J -r -V PIXPVIDEO -o "$U.iso" "$U"
echo "pixpvideo: $U, $U.zip and $U.iso"
} 2>&1 | tee -a "$L"
