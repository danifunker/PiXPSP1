#!/bin/bash
# runlist.sh [PLATFORM] LIST OUT [ENV=VAL...]: lib.sh over each component of LIST (one a line; words after
# the component are settings for that one), one summary line each in OUT, then "done". For a long list, run in
# the background and read OUT.
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../common.sh"
a=arm64; case ${1:-} in arm64|arm|arm32|x86) a=$1; shift ;; *) [ ! -f "$PIXP_REPO/build/platforms/${1:-}.conf" ] || { a=$1; shift; } ;; esac
[ $# -ge 2 ] || { echo "usage: runlist.sh [PLATFORM] LIST OUT [ENV=VAL...]"; exit 2; }
l=$1; o=$2; shift 2
: > "$o"
while read -r c rest; do
    [ -n "$c" ] || continue
    case $c in \#*) continue ;; esac
    KB_LINES=0 bash "$PIXP_SCRIPTS/build/lib.sh" $a "$c" "$@" $rest 2>&1 | head -1 >> "$o"
done < "$l"
echo done >> "$o"
