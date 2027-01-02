#!/usr/bin/env bash
# Build a list of components of the XP tree with build/make-xplib.sh and log one line for each: the component,
# OK (its library or image written, with the count of names it still leaves unresolved) or FAIL (the first
# error). For the bulk of what text setup copies (tools/xpsetupfiles.pl, the components that make each file):
# images link with what resolves (ALLOW_UNRESOLVED=1, each writes its import library first), so a second run of
# the list links each against the import libraries the first run made.
#
# Several components are built at a time (PIXP_PJ, default 4 on a machine of 8 processors and more, else 1),
# each with its share of the compiler jobs: a component takes some ten seconds of which most is the start of
# its container, and one at a time left eleven of twelve processors idle, nine hours for a tree. The order of
# the list is kept as the order they are started in. A component that is linked while a library it wants is
# still being written fails or leaves names unresolved in the first run and is built in the second, as one that
# comes before its library in the list always was.
#
# Usage:  build/build-xplist.sh LIST LOG     # LIST: a component of the tree on each line
set -uo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
LIST=${1:?usage: build-xplist.sh LIST LOG}
LOG=${2:?usage: build-xplist.sh LIST LOG}
N=$(nproc 2>/dev/null || echo 1)
PJ=${PIXP_PJ:-$([ "$N" -ge 8 ] && echo 4 || echo 1)}
[ "$PJ" -le 1 ] || export CJ=$(( (N + PJ - 1) / PJ ))
touch "$LOG"; mark=$(wc -l < "$LOG")
one() {
    local c=$1 out u e h line
    # (a component wanted for its headers alone: xp-first-headers.lst)
    h=; ! grep -qixF "$c" xp-first-headers.lst 2>/dev/null || h=1
    out=$(ALLOW_UNRESOLVED=1 HEADERS_ONLY=$h bash make-xplib.sh "$c" 2>&1)
    # (the libraries it wanted that are not built, with the component of each: build-xp.sh unresolved)
    echo "$out" | sed -n "s/^   not built yet: .*(\(.*\))$/\1/p" | sort -u | while read -r d; do printf "%s\t%s\n" "$c" "$d"; done >> "$LOG.deps"
    # (a library that was not written is a failure whatever else the build wrote: on 2026-11-26 five libraries
    # of shell\lib had failed with LNK1104 and counted as built; logonui, taskmgr and sxs linked without them)
    # (and a source that does not compile: the import library is written before, and iprtrmgr.dll counted as built
    # without an image, 2027-01-02)
    if echo "$out" | grep -q "LIB FAIL\|LINK FAILED\|^   CC FAIL\|^   AS FAIL"; then
        line="$c	FAIL	$(echo "$out" | grep -m1 "LIB FAIL\|LINK FAILED\|^   CC FAIL\|^   AS FAIL" | sed "s/^ *//" | cut -c1-220)"
    # (the name of an image in the case its sources give it, WINPY.IME; a component that makes a type library
    # alone, mshtml.tlb of mshtml\src\f3\tlb; and a component of pass 0 alone, the
    # headers of an IDL directory, is built when its targets are made)
    elif echo "$out" | grep -qi "^   wrote obj/xp/\(image\|lib\)/.*\.\(sys\|dll\|exe\|drv\|cpl\|ocx\|scr\|com\|ime\|ax\|tsp\|acm\|ds\|lib\|tlb\)\( (cached)\)\?$\|^   made the targets of pass 0"; then
        u=$(echo "$out" | grep -m1 "^   unresolved:" | wc -w); u=$(( u > 0 ? u - 1 : 0 ))
        line="$c	OK	$u unresolved$(echo "$out" | grep -q "^>> .*(cached:" && echo " (cached)")"
    else
        e=$(echo "$out" | grep -m1 -E "CC FAIL|AS FAIL|RC FAIL|LINK FAILED|failed|not built yet|TARGETTYPE|no lib|error" | cut -c1-220)
        line="$c	FAIL	${e:-$(echo "$out" | tail -1 | cut -c1-200)}"
    fi
    # (one write a line: several of these run at a time)
    printf "%s\n" "$line" >> "$LOG"
}
n=0; run=0
while read -r c; do
    [ -n "$c" ] || continue
    n=$((n + 1))
    if [ "$PJ" -le 1 ]; then one "$c"; continue; fi
    one "$c" &
    run=$((run + 1))
    if [ $run -ge "$PJ" ]; then wait -n 2>/dev/null || true; run=$((run - 1)); fi
done < "$LIST"
wait
ok=$(tail -n +$((mark + 1)) "$LOG" | grep -c "	OK	")
echo "$ok of $n built" >> "$LOG"
