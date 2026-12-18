#!/usr/bin/env bash
# get-apps.sh PORT [NAME...]: the programs that go on a setup card beside Windows (\NT4APPS, \PIXPPORTS), for one
# port: arm32 (the 32-bit ARM port) or arm64. Each program has one recipe, apps/NAME.sh (apps/README.md):
#
#   PORTS="arm32 arm64"      the ports it exists for
#   case $PORT in            and for each of them, how it is got:
#   arm32) REPO=... GET=... DEST=... FILES=... ;;          taken ready-made from a GitHub release (apps-release.sh)
#   arm64) DEST=...; fetch() ...; build() ...; put() ... ;; built from source with the kit (apps-source.sh)
#   esac
#
# A recipe of either kind can serve either port. This script only sorts the recipes of the port by kind and runs
# the two engines; a recipe that does not name the port is left out.
#
#   build/get-apps.sh arm64                 every program of the ARM64 card
#   build/get-apps.sh arm32 puttyNT 7zip    two of the 32-bit card's
#   build/get-apps.sh list                  a table: each recipe, its ports and how each port gets it
#   CHECK=1 build/get-apps.sh arm32         only report programs with a newer release (nothing is downloaded)
#   FORCE=1                                 fetch and build source recipes again
#
# Programs of others, without a recipe here (as PINT has it): name their GitHub repositories in APPS.
#   APPS="OWNER/NAME OWNER/NAME2" build/get-apps.sh arm64
# Of each, the newest release (no draft, no pre-release) that has one file with "pixp-arm64" (or "pixp-arm32")
# in its name is taken, checked against the SHA-256 GitHub has of it: a .zip is unpacked into \NT4APPS\APPS\NAME,
# a .exe goes there as it is. tools/xpstartmenu.pl gives every program a Start menu item when the card is built.
#
# Where the programs go: arm32, $NT4APPS/disk (default $PIXP_BUILD/nt4apps/disk); arm64, $DISK64 (default
# $APPS64/disk). The card builds copy those trees to the root of the card.
# Log: $PIXP_BUILD/logs/get-apps-PORT-DATE.log
set -uo pipefail
R=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
[ -f "$R/build/local.conf" ] && . "$R/build/local.conf"
PB=${PIXP_BUILD:-$HOME/pixp-build}
E=$R/apps
kind() {        # NAME PORT -> release | source | - (not of the port)
    ( PORT=$2; PORTS= REPO=; unset -f fetch; . "$E/$1.sh" > /dev/null 2>&1 || { echo "?"; exit; }
      case " $PORTS " in *" $PORT "*) ;; *) echo -; exit ;; esac
      if declare -F fetch > /dev/null; then echo source; elif [ -n "$REPO" ]; then echo release; else echo "?"; fi )
}
all=$(cd "$E" && ls *.sh | sed 's/\.sh$//')
if [ "${1:-}" = list ]; then
    printf '%-12s %-8s %-8s\n' recipe arm32 arm64
    for n in $all; do printf '%-12s %-8s %-8s\n' "$n" "$(kind "$n" arm32)" "$(kind "$n" arm64)"; done
    exit 0
fi
PORT=${1:-}; case $PORT in arm32|arm64) shift ;; *) echo "usage: get-apps.sh arm32|arm64 [NAME...]   (or: get-apps.sh list)"; exit 2 ;; esac
export PORT
mkdir -p "$PB/logs"; LOG=$PB/logs/get-apps-$PORT-$(date +%Y%m%d-%H%M%S).log
[ $# -gt 0 ] && names="$*" || names=$all
rel= src= st=0
for n in $names; do
    [ -f "$E/$n.sh" ] || { echo "!! no recipe apps/$n.sh" | tee -a "$LOG"; st=1; continue; }
    case $(kind "$n" $PORT) in
    release) rel="$rel $n" ;;
    source) src="$src $n" ;;
    -) [ $# -eq 0 ] || echo "   apps/$n is not of $PORT" | tee -a "$LOG" ;;
    *) echo "!! apps/$n.sh ($PORT): neither a REPO nor fetch()" | tee -a "$LOG"; st=1 ;;
    esac
done
APPS64=${APPS64:-/run/media/dani/BigDisk/pixp-apps64}
# (where each engine writes, by port: the 32-bit tree under $NT4APPS, the ARM64 one under $APPS64)
if [ $PORT = arm64 ]; then RELROOT=$APPS64; SRCENV=(); else RELROOT=${NT4APPS:-$PB/nt4apps}; SRCENV=(A64_CPU=arm DISK64="${NT4APPS:-$PB/nt4apps}/disk"); fi
if [ -n "$rel" ]; then NT4APPS=$RELROOT bash "$R/build/apps-release.sh" $rel 2>&1 | tee -a "$LOG"; [ ${PIPESTATUS[0]} = 0 ] || st=1; fi
if [ -n "$src" ] && [ "${CHECK:-0}" != 1 ]; then env "${SRCENV[@]}" APPS64="$APPS64" bash "$R/build/apps-source.sh" $src 2>&1 | tee -a "$LOG"; [ ${PIPESTATUS[0]} = 0 ] || st=1; fi
# the programs of others
if [ -n "${APPS:-}" ]; then
    T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
    for r in $APPS; do
        case $r in */*) ;; *) echo "!! APPS: $r is not OWNER/NAME" | tee -a "$LOG"; st=1; continue ;; esac
        n=$(basename "$r"); u=$(echo "$n" | tr a-z A-Z | tr -c 'A-Z0-9\n' _)
        [ ! -f "$E/$n.sh" ] || { echo "   APPS: $n has a recipe here already: left out" | tee -a "$LOG"; continue; }
        ok=0
        for get in "*pixp-$PORT*.zip" "$n.exe=*pixp-$PORT*.exe"; do
            f='*'; case $get in *=*) f="$n.exe" ;; esac
            printf 'PORTS="%s"\nREPO=%s\nGET="%s"\nDEST=APPS/%s\nFILES="%s"\n' "$PORT" "$r" "$get" "$u" "$f" > "$T/$n.sh"
            if APPS_RECIPES=$T NT4APPS=$RELROOT bash "$R/build/apps-release.sh" "$n" > "$T/out" 2>&1; then ok=1; cat "$T/out" | tee -a "$LOG"; break; fi
        done
        [ $ok = 1 ] || { echo "!! APPS: $r has no release with a pixp-$PORT .zip or .exe ($(grep -m1 '^!!' "$T/out" | cut -c1-160))" | tee -a "$LOG"; st=1; }
    done
fi
exit $st
