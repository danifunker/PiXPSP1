#!/usr/bin/env bash
# The paths of build/local.conf, checked and applied: each source tree and input of the build is reached by a
# link of the build directory (PIXP_BUILD), and no build script names a place of this machine.
#
#   PIXP_BUILD/XPSP1  ws03  w2k          the trees of Windows XP SP1, Server 2003 and 2000
#   PIXP_BUILD/nt35  nt40/private  nt40/public  pint-system32      of the NT 4.0 port
#   PIXP_BUILD/wine                      the tree of Wine
#   PIXP_BUILD/xp-cd.iso                 the CD of XP SP1
#
# Usage:  build/set-trees.sh             check build/local.conf and make or move the links
#         build/set-trees.sh -n          check only: say what is there and what would change
#
# A tree is taken only if it is what it is named as (a file each must have); a link is changed only where
# it points elsewhere. Nothing is copied or removed: to keep a tree on another disk, copy it there, set its
# path in build/local.conf and run this again.
set -uo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CONF=$HERE/local.conf; DRY=; [ "${1:-}" = -n ] && DRY=1
[ -f "$CONF" ] || { echo "set-trees: no $CONF (copy build/local.conf.example to it and set the paths)"; exit 1; }
# shellcheck disable=SC1090
. "$CONF"
: "${PIXP_BUILD:?set-trees: PIXP_BUILD is not set in $CONF}"
[ -d "$PIXP_BUILD" ] || { echo "set-trees: PIXP_BUILD: no directory $PIXP_BUILD"; exit 1; }
bad=0
# one NAME LINK SENTINEL: the variable of the conf, the link of the build directory, a file or directory the
# place must have
one() {
    local name=$1 link=$PIXP_BUILD/$2 probe=$3 path=${!1:-}
    if [ -z "$path" ]; then printf "%-14s not set\n" "$name"; bad=$((bad + 1)); return; fi
    if [ ! -e "$path${probe:+/$probe}" ]; then printf "%-14s %s: NOT FOUND%s\n" "$name" "$path" "${probe:+ (no $probe in it)}"; bad=$((bad + 1)); return; fi
    local now; now=$(readlink "$link" 2>/dev/null || true)
    if [ "$now" = "$path" ]; then printf "%-14s %s\n" "$name" "$path"; return; fi
    if [ -e "$link" ] && [ ! -L "$link" ]; then printf "%-14s %s: %s is there and is no link: left as it is\n" "$name" "$path" "$link"; bad=$((bad + 1)); return; fi
    local was="new link"; [ -z "$now" ] || was="was $now"
    printf "%-14s %s   (%s)\n" "$name" "$path" "$was"
    [ -n "$DRY" ] || { mkdir -p "$(dirname "$link")" && ln -sfn "$path" "$link"; }
}
one XPSP1         XPSP1          base/ntos/ke
one WS03          ws03           base/ntos/ke
one W2K           w2k            private/ntos
one NT35          nt35           msvc
one NT40_PRIVATE  nt40/private   ntos
one NT40_PUBLIC   nt40/public    sdk/inc
one PINT_SYSTEM32 pint-system32  MSVCRT.DLL
one WINE          wine           dlls/oleaut32
one MZIMEJA       mzimeja        ime/mzimeja.def
one REACTOS       reactos        base/system/diskpart/diskpart.c
one XPISO         xp-cd.iso      ""
[ $bad = 0 ] || { echo "set-trees: $bad of the paths above are not as they should be"; exit 1; }
[ -n "$DRY" ] && echo "set-trees: checked (nothing changed: -n)" || echo "set-trees: the links of $PIXP_BUILD are as build/local.conf has them"
