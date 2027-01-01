#!/bin/bash
# lib.sh [arm64|arm|x86] COMPONENT [ENV=VAL...]: sync the repository to the build mirror of the architecture
# (default arm64) and build one component (a directory of build/xp-components.lst) with make-xplib.sh there.
# Prints one result line, then the first compiler and assembler errors (KB_LINES of them, default 14), and ends
# with the status of the build: not 0 when make-xplib.sh failed, when a source did not compile, or when the
# build wrote nothing and said nothing of a cache ("FAILED" is then in the result line, with the end of the log).
# Until 2026-12-30 it counted three strings of the log and ended with 0 whatever had happened: a build that
# stopped on its first line was "0 P0 FAIL, 0 CC FAIL, 0 AS FAIL".
# The whole log: $PIXP_LOGS/build/ARCH/COMPONENT.out (slashes as underscores).
#   CJ=N              compiler jobs (default 10; x86 6)
#   NOCACHE=1         build every source again
#   ALLOW_UNRESOLVED  default 1: link with unresolved names and list them
# The result is of the repository as it was when the sync ran: files another session was in the middle of
# editing are built as they were at that second.
# Replaces a64lib.sh, a32lib.sh and x86lib.sh of the working directory.
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../common.sh"
a=arm64; case ${1:-} in arm64|arm|arm32|x86) a=$1; shift ;; */*|"") ;; *) [ ! -f "$PIXP_REPO/build/platforms/$1.conf" ] || { a=$1; shift; } ;; esac
[ $# -ge 1 ] || { echo "usage: lib.sh [arm64|arm|x86] COMPONENT [ENV=VAL...]"; exit 2; }
c=$1; shift
# (a first word that is not a platform and not a component path is a platform this script does not know: it was
# taken for the component, and built for ARM64)
case $c in */*) ;; *) echo "lib.sh: \"$c\" is neither a platform (x86, or a file of build/platforms) nor a component (a/b/c)"; exit 2 ;; esac
# (the words after the component go to env: one that is not NAME=VALUE would be run in place of the build)
for w; do case $w in [A-Za-z_]*=*) ;; *) echo "lib.sh: \"$w\" is not NAME=VALUE"; exit 2 ;; esac; done
W=$(pixp_mirror $a) || exit 1
[ -f "$W/build/make-xplib.sh" ] || { echo "lib.sh: no build mirror at $W"; exit 1; }
# (one build in a mirror at a time, by the lock build/pixp.sh takes: a build started by hand waits for a stage
# that runs, and a stage does not start under it. PIXP_LOCKED: the caller has the lock.)
if [ -z "${PIXP_LOCKED:-}" ]; then
    exec 9> "$W/.pixp.lock"
    flock -w "${PIXP_LOCK_WAIT:-7200}" 9 || { echo "lib.sh: another build has worked on $W for ${PIXP_LOCK_WAIT:-7200} s ($W/.pixp.lock)"; exit 1; }
    export PIXP_LOCKED=1
fi
perl "$PIXP_REPO/tools/quotecheck.pl" || { echo "lib.sh: not built (tools/quotecheck.pl)"; exit 1; }
pixp_sync $a || { echo "lib.sh: the sync to $W failed"; exit 1; }
mkdir -p "$PIXP_LOGS/build/$a"; o=$PIXP_LOGS/build/$a/$(echo "$c" | tr / _).out
j=10; [ $a = x86 ] && j=6
{ echo "== $(date '+%F %T') lib.sh $a $c $*"; cd "$W/build" && env ALLOW_UNRESOLVED=${ALLOW_UNRESOLVED:-1} CJ=${CJ:-$j} "$@" bash make-xplib.sh "$c"; } > "$o" 2>&1
st=$?
p0=$(grep -c "midl .* failed\|pass 0 failed\|^   no " "$o"); cc=$(grep -c "CC FAIL\|CPP FAIL" "$o"); as=$(grep -c 'AS FAIL' "$o")
# (the resources of a library that did not compile are said and not a failure here: make-xplib.sh goes on, and
# for the one case there is, init of the kernel, the image gets its resources from make-xpkernel.sh)
rc=$(grep -c "RC FAIL" "$o")
bad=$(grep -c "LIB FAIL\|LINK FAILED\|is not built yet\|^make-xplib.sh: line\|unbound variable" "$o")
# (a build that worked says what it wrote or that it made its targets, from this run or from the cache)
grep -q "wrote obj\|made the targets\|(cached" "$o" || bad=$((bad + 1))
[ $st -eq 0 ] && [ $((p0 + cc + as + bad)) -ne 0 ] && st=1
echo "$c: $p0 P0 FAIL, $cc CC FAIL, $as AS FAIL; $([ "$rc" = 0 ] || echo "$rc RC FAIL (resources of a library); ")$([ $st -eq 0 ] || echo "FAILED (status $st) ")$(grep -E 'wrote obj|LIB FAIL|LINK FAILED|not built yet|unresolved' "$o" | tail -2 | tr '\n' ' ' | cut -c1-200)"
grep -A2 "CC FAIL\|AS FAIL\|CPP FAIL\|RC FAIL" "$o" | grep -v "^--" | sed 's/Z:[^ ]*[\\/]\([A-Za-z0-9_]*\.[a-z]*\)(/\1(/g' | cut -c1-230 | head -${KB_LINES:-14}
[ $st -eq 0 ] || [ $((cc + as)) -ne 0 ] || tail -4 "$o" | cut -c1-230
exit $st
