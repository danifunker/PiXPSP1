#!/usr/bin/env bash
# mksetupcard.sh [OUT.img]: the setup card of the ARM64 port at OUT (default pixp-build/tmp/pi4/setupcard.img).
# Kept for the rigs that call it by this name: the card is made by build/make-card.sh, the one card script.
#   PI4_UNATTENDED=1      a card that asks nothing (make-card.sh --unattended)
#   A64TXT_DISK_MB=N      the image N MB long (make-card.sh --disk-mb)
set -uo pipefail
HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
. "$HERE/../../build/local.conf"
OUT=${1:-$PIXP_BUILD/tmp/pi4/setupcard.img}
args=(--platform arm64 --no-verify --out "$OUT")
[ "${PI4_UNATTENDED:-0}" != 1 ] || args+=(--unattended)
[ -z "${A64TXT_DISK_MB:-}" ] || args+=(--disk-mb "$A64TXT_DISK_MB")
rm -f "$OUT"
bash "$HERE/../../build/make-card.sh" "${args[@]}" | sed 's/^/pi4: /'
[ "${PIPESTATUS[0]}" = 0 ] && [ -f "$OUT" ] || { echo "pi4: no card made"; exit 1; }
echo "pi4: $OUT ($(du -h "$OUT" | cut -f1) on disk, $(( $(stat -c %s "$OUT") / 1048576 )) MB as a card)"
