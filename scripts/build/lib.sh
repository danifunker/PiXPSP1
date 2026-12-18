#!/bin/bash
# lib.sh [arm64|arm|x86] COMPONENT [ENV=VAL...]: sync the repository to the build mirror of the architecture
# (default arm64) and build one component (a directory of build/xp-components.lst) with make-xplib.sh there.
# Prints one result line, then the first compiler and assembler errors (KB_LINES of them, default 14).
# The whole log: $PIXP_LOGS/build/ARCH/COMPONENT.out (slashes as underscores).
#   CJ=N              compiler jobs (default 10; x86 6)
#   NOCACHE=1         build every source again (the cache keys on sources, not on sources.inc or scripts)
#   ALLOW_UNRESOLVED  default 1: link with unresolved names and list them
# Replaces a64lib.sh, a32lib.sh and x86lib.sh of the working directory.
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../common.sh"
a=arm64; case ${1:-} in arm64|arm|arm32|x86) a=$1; shift ;; esac
[ $# -ge 1 ] || { echo "usage: lib.sh [arm64|arm|x86] COMPONENT [ENV=VAL...]"; exit 2; }
c=$1; shift
W=$(pixp_mirror $a) || exit 1
[ -f "$W/build/make-xplib.sh" ] || { echo "lib.sh: no build mirror at $W"; exit 1; }
pixp_sync $a
mkdir -p "$PIXP_LOGS/build/$a"; o=$PIXP_LOGS/build/$a/$(echo "$c" | tr / _).out
j=10; [ $a = x86 ] && j=6
{ echo "== $(date '+%F %T') lib.sh $a $c $*"; cd "$W/build" && env ALLOW_UNRESOLVED=${ALLOW_UNRESOLVED:-1} CJ=${CJ:-$j} "$@" bash make-xplib.sh "$c"; } > "$o" 2>&1
echo "$c: $(grep -c "midl .* failed\|pass 0 failed\|^   no " $o) P0 FAIL, $(grep -c "CC FAIL" $o) CC FAIL, $(grep -c 'AS FAIL' $o) AS FAIL; $(grep -E 'wrote obj|LIB FAIL|LINK FAILED|not built yet|unresolved' $o | tail -2 | tr '\n' ' ' | cut -c1-200)"
grep -A2 "CC FAIL\|AS FAIL" $o | grep -v "^--" | sed 's/Z:[^ ]*[\\/]\([A-Za-z0-9_]*\.[a-z]*\)(/\1(/g' | cut -c1-230 | head -${KB_LINES:-14}
