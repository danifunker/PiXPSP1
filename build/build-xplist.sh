#!/usr/bin/env bash
# Build a list of components of the XP tree with build/make-xplib.sh, one after the other, and log
# one line for each: the component, OK (its library or image written, with the count of names it
# still leaves unresolved) or FAIL (the first error). For the bulk of what text setup copies
# (tools/xpsetupfiles.pl, the components that make each file): images link with what resolves
# (ALLOW_UNRESOLVED=1, each writes its import library first), so a second run of the list links
# each against the import libraries the first run made.
#
# Usage:  build/build-xplist.sh LIST LOG     # LIST: a component of the tree on each line
set -uo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
LIST=${1:?usage: build-xplist.sh LIST LOG}
LOG=${2:?usage: build-xplist.sh LIST LOG}
n=0; ok=0
while read -r c; do
    [ -n "$c" ] || continue
    n=$((n + 1))
    out=$(ALLOW_UNRESOLVED=1 bash make-xplib.sh "$c" 2>&1)
    # (the libraries it wanted that are not built, with the component of each: build-xp.sh unresolved)
    echo "$out" | sed -n "s/^   not built yet: .*(\(.*\))$/\1/p" | sort -u | while read -r d; do printf "%s\t%s\n" "$c" "$d"; done >> "$LOG.deps"
    # (a library that was not written is a failure whatever else the build wrote: on 2026-11-26 five libraries
    # of shell\lib had failed with LNK1104 and counted as built; logonui, taskmgr and sxs linked without them)
    if echo "$out" | grep -q "LIB FAIL\|LINK FAILED"; then
        echo "$c	FAIL	$(echo "$out" | grep -m1 "LIB FAIL\|LINK FAILED" | cut -c1-220)" >> "$LOG"
    # (the name of an image in the case its sources give it, WINPY.IME; a component that makes a type library
    # alone, mshtml.tlb of mshtml\src\f3\tlb; and a component of pass 0 alone, the
    # headers of an IDL directory, is built when its targets are made)
    elif echo "$out" | grep -qi "^   wrote obj/xp/\(image\|lib\)/.*\.\(sys\|dll\|exe\|drv\|cpl\|ocx\|scr\|com\|ime\|ax\|tsp\|acm\|lib\|tlb\)$\|^   made the targets of pass 0"; then
        u=$(echo "$out" | grep -m1 "^   unresolved:" | wc -w); u=$(( u > 0 ? u - 1 : 0 ))
        echo "$c	OK	$u unresolved$(echo "$out" | grep -q "^>> .*(cached:" && echo " (cached)")" >> "$LOG"; ok=$((ok + 1))
    else
        e=$(echo "$out" | grep -m1 -E "CC FAIL|AS FAIL|RC FAIL|LINK FAILED|failed|not built yet|TARGETTYPE|no lib|error" | cut -c1-220)
        echo "$c	FAIL	${e:-$(echo "$out" | tail -1 | cut -c1-200)}" >> "$LOG"
    fi
done < "$LIST"
echo "$ok of $n built" >> "$LOG"
