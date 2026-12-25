#!/usr/bin/env bash
# The one card script: build/make-card.sh --platform NAME [options]
#
# Makes the setup card of a platform (build/platforms/NAME.conf) from what its build tree holds, the same way
# for every platform as far as the person running it is concerned: the same switches, the same checks after.
#   --out FILE        a copy of the card image at FILE (the image itself stays where the platform keeps it,
#                     CARD_IMAGE of its .conf)
#   --unattended      a card that asks nothing (a test card for the emulators; the default asks XP's questions)
#   --strip-key       the copy at FILE has no product key (tools/strip-product-key.sh): a card to pass on.
#                     Needs --out; the platform's own image keeps the key
#   --no-verify       do not compare the card with the manifest afterwards
# "build/pixp.sh --platform NAME card" is this script with no option.
#
# The body that puts a card together is still the platform's own (CARD of its .conf: build/make-xpsetupcard.sh
# for arm, tools/pi4/mksetupcard.sh for arm64), run here with the switches turned into what that body takes.
# The two bodies become one when one of them has made the other's card file for file (manifest.py verify) and
# that card has installed: until then each stays as it was tested (GAPS.md, the build plan of 2026-12-24).
set -uo pipefail
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../scripts/common.sh"
P=; OUT=; UNATTENDED=0; STRIP=0; VERIFY=1
while [ $# -gt 0 ]; do
    case $1 in
    --platform|-p) P=${2:-}; shift 2 ;;
    --platform=*) P=${1#*=}; shift ;;
    --out) OUT=${2:-}; shift 2 ;;
    --unattended) UNATTENDED=1; shift ;;
    --strip-key) STRIP=1; shift ;;
    --no-verify) VERIFY=0; shift ;;
    -h|--help) sed -n '2,17p' "$0"; exit 0 ;;
    *) echo "make-card: no option $1"; exit 2 ;;
    esac
done
[ -n "$P" ] && [ -f "$PIXP_REPO/build/platforms/$P.conf" ] || { echo "make-card: --platform NAME, one of: $(ls "$PIXP_REPO/build/platforms" | sed -n 's/\.conf$//p' | tr '\n' ' ')"; exit 2; }
[ $STRIP = 0 ] || [ -n "$OUT" ] || { echo "make-card: --strip-key needs --out FILE (the platform's own image keeps its key)"; exit 2; }
. "$PIXP_REPO/build/platforms/$P.conf"
L=$PIXP_LOGS/pixp/$P; mkdir -p "$L"; LOG=$L/make-card-$(date +%Y%m%d-%H%M%S).log
say() { echo "$*" | tee -a "$LOG"; }
say ">> make-card: $P ($TITLE)$([ $UNATTENDED = 1 ] && echo ', unattended')"
pixp_sync "$PIXP_ARCH" || { say "make-card: the build tree could not be brought up to date"; exit 1; }
[ -f "$PIXP_REPO/GPL-COMPONENTS.txt" ] && [ -d "$PIXP_REPO/licenses" ] || { say "make-card: no GPL-COMPONENTS.txt or licenses/: a card is not made without them"; exit 1; }

# the switches as each body takes them
case $P in
arm)
    [ $UNATTENDED = 0 ] || { say "make-card: the 32-bit body has no unattended card with a key (its test rig answers the wizard, scratch/vm/install.sh)"; exit 2; } ;;
arm64)
    export PI4_UNATTENDED=$UNATTENDED ;;
esac
( cd "$MIRROR/build" && eval "$CARD" ) >> "$LOG" 2>&1 || { tail -5 "$LOG" | cut -c1-220; say ">> make-card: the card was not made ($LOG)"; exit 1; }
[ -f "$CARD_IMAGE" ] || { say ">> make-card: no image at $CARD_IMAGE ($LOG)"; exit 1; }
tail -3 "$LOG" | cut -c1-220 | sed 's/^/   /'
if [ $VERIFY = 1 ]; then
    python3 "$PIXP_REPO/tools/manifest.py" verify "$P" "$CARD_IMAGE" 2>&1 | tee -a "$LOG" | tail -3 | cut -c1-220 || true
    [ "${PIPESTATUS[0]}" = 0 ] || { say ">> make-card: the card is not what the manifest says ($LOG)"; exit 1; }
fi
if [ -n "$OUT" ]; then
    cp --sparse=always "$CARD_IMAGE" "$OUT" || exit 1
    if [ $STRIP = 1 ]; then bash "$PIXP_REPO/tools/strip-product-key.sh" "$OUT" | tee -a "$LOG" | tail -2 || exit 1; [ "${PIPESTATUS[0]}" = 0 ] || exit 1; fi
    say "   $OUT: $(sha256sum "$OUT" | cut -c1-64)"
fi
say ">> make-card: done ($CARD_IMAGE; log $LOG)"
