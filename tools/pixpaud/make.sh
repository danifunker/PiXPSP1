#!/usr/bin/env bash
# The update "WDM audio and USB audio" for an installed 32-bit system, made of the build: the drivers and
# the setup information in arm\, their catalog signed with the key of the build machine (obj/xp/sign, as the
# catalogs of a card are), the scripts beside this one and the test programs. For a system that was
# installed from a card without them; a card built after 2026-12-11 has all of it.
#
# Usage:  tools/pixpaud/make.sh [OUTDIR]      # default: <build>/pi-update/pixpaud, and pixpaud.zip beside it
#
# Run from the repository; the build is the 32-bit mirror named by build/local.conf (PIXP_BUILD).
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"; R="$(cd "$HERE/../.." && pwd)"
. "$R/build/local.conf"
T=$PIXP_BUILD/work/RASPI; O=$T/obj/xp/image; K=$T/obj/xp/sign
U=${1:-$PIXP_BUILD/pi-update/pixpaud}
[ -s "$K/signer.key" ] || { echo "pixpaud: no signing key in $K (build/make-xpsetupcard.sh makes it)"; exit 1; }
rm -rf "$U"; mkdir -p "$U/arm"
for f in bcmusb.sys usbd.sys usbccgp.sys usbaudio.sys portcls.sys drmk.sys DrmkAud.sys sysaudio.sys kmixer.sys splitter.sys \
         swmidi.sys wdmaud.sys mskssrv.sys mspclock.sys mspqm.sys mstee.sys ksproxy.ax ksuser.dll wdmaud.drv; do
    [ -f "$O/$f" ] || { echo "pixpaud: $f is not built"; exit 1; }
    [ ! -s "$O/${f%.*}.unresolved" ] || { echo "pixpaud: $f has unresolved names"; exit 1; }
    cp "$O/$f" "$U/arm/$(echo "$f" | tr A-Z a-z)"
done
# (wdmaudio.inf of the CD, without the two drivers no tree has the source of: tools/xpwdmaudio.pl)
cp "$PIXP_BUILD/xpcd/files/wdmaudio.inf" "$U/arm/wdmaudio.inf"
perl "$R/tools/xpwdmaudio.pl" "$U/arm/wdmaudio.inf" > /dev/null
for f in sndtest.exe devcon.exe pixpcat.exe; do cp "$O/$f" "$U/"; done
for f in update.cmd test.cmd README.txt; do sed -e 's/\r$//' -e 's/$/\r/' "$HERE/$f" > "$U/$f"; done
perl "$R/tools/xpmakecat.pl" -osattr 2:5.1 -sign "$K/signer.key" "$K/signer.cer" "$K/testroot.cer" "$U/pixpaud.cat" "$U"/arm/* > /dev/null
(cd "$(dirname "$U")" && rm -f "$(basename "$U").zip" && zip -q -r "$(basename "$U").zip" "$(basename "$U")")
echo "pixpaud: $U and $U.zip ($(du -k "$U.zip" | cut -f1) KB)"
