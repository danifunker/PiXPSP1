#!/usr/bin/env bash
# Build a component of the XP tree and, first, the components whose libraries it links and the port
# has not built yet (make-xplib.sh names each: "not built yet: NAME.lib (component)"), and theirs, so
# a DLL made of the libraries of many directories (advapi32, rpcrt4) links whole. Each component is
# built once in a run; LOG gets one line for each (as build-xplist.sh).
#
# Usage:  build/build-xpdeps.sh LOG COMPONENT...
#         LIBINDEX=file: "name.lib<TAB>component" lines, the component of the tree that makes each
#         library (pixp-build/xpcd/report/libindex.txt by default)
#         IDLINDEX=file: "name<TAB>directory" lines, the directory of each .idl and .mc of the tree (genindex.txt there)
set -uo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
LOG=${1:?usage: build-xpdeps.sh LOG COMPONENT...}; shift
INDEX=${LIBINDEX:-$(cd ../../.. && pwd)/xpcd/report/libindex.txt}
XP=$(cd ../../.. && pwd)/XPSP1
IDLINDEX=${IDLINDEX:-$(cd ../../.. && pwd)/xpcd/report/genindex.txt}
declare -A done

# the component that makes a library: the one make-xplib.sh names where it has a sources file, else
# by the name of the library in the index, the NT build of it (daytona, winnt, usa, the client) before
# the directory of its sources.inc, never that of Windows 9x or of WOW64
pick() {
    local lib c
    lib=$(echo "$1" | tr A-Z a-z); c=$(echo "${2:-}" | tr -d "()")
    if [ -n "$c" ] && ls "$XP/$c" 2>/dev/null | grep -qix sources; then echo "$c"; return; fi
    [ -f "$INDEX" ] || return 0
    awk -F"\t" -v l="$lib" '$1 == l { print $2 }' "$INDEX" |
        grep -viE "wow6432|chicago|win9x|w95|nec_98|/win95|/fe$|/server$|/kmode$|/boot$" |
        awk '{ s = 1; if ($0 ~ /\/(daytona|winnt|usa|nt|umode|client)$/) s = 0; print s, length($0), $0 }' |
        sort -n | head -1 | cut -d" " -f3
}

build() {   # build COMPONENT DEPTH
    local c=$1 d=$2 out deps x again=0 lib comp
    [ -n "${done[$c]:-}" ] && return 0
    done[$c]=1
    out=$(ALLOW_UNRESOLVED=1 bash make-xplib.sh "$c" 2>&1)
    # (and a library it took of the NT 4.0 build for want of that of XP, "NT 4.0 library: NAME.lib", but
    # the C run-time, which XP's tree does not build here yet)
    deps=$(echo "$out" | sed -n "s/^   not built yet: //p; s/^   NT 4.0 library: //p" |
           grep -viE "^(libc[a-z]*|libcmt[a-z]*|libcntpr|msvcrt[0-9a-z]*|msvcirt|oldnames|libcp[a-z]*|nt|ntdll|hal|ntoskrnl)\.lib" |
           while read -r lib comp; do pick "$lib" "$comp"; done | sort -u)
    if [ -n "$deps" ] && [ "$d" -lt 6 ]; then
        for x in $deps; do
            [ -n "${done[$x]:-}" ] && continue
            build "$x" $((d + 1)); again=1
        done
        [ $again = 1 ] && out=$(ALLOW_UNRESOLVED=1 bash make-xplib.sh "$c" 2>&1)
    fi
    # a header or stub MIDL makes that is not there yet (drs.h, lsarpc_c.c): the directory of its
    # interface (IDLINDEX: "name<TAB>directory" of each .idl of the tree), built, and the component again
    for again in 1 2 3 4 5 6; do
        echo "$out" | grep -q "^   wrote obj/xp/\(image\|lib\)/\|^   made the targets of pass 0" && break
        x=$(echo "$out" | grep -o "Cannot open include file: '[^']*'" | head -1 | sed "s/.*'\(.*\)'/\1/; s/.*[\\\\\/]//; s/\.[a-z]*$//; s/_\(c\|s\|i\|p\|c_stub\|s_stub\)$//" | tr A-Z a-z)
        [ -n "$x" ] && [ -f "$IDLINDEX" ] || break
        # (the idl directory beside the component or above it first, where the stubs of an interface
        # published elsewhere are made: lsa\idl of lsa\uclient\public, sam\idl of sam\client; each once)
        deps=$({ echo "$(dirname "$c")/idl"; echo "$(dirname "$(dirname "$c")")/idl"
                 awk -F"\t" -v n="$x" '$1 == n { print $2 }' "$IDLINDEX"
                 p=$(dirname "$(dirname "$c")"); while [ "$p" != . ]; do p=$(dirname "$p"); echo "$p/idl"; done; } |
               while read -r comp; do
                   [ "$comp" != "$c" ] || continue
                   if ls "$XP/$comp" 2>/dev/null | grep -qix sources; then echo "$comp"
                   else
                       # (a directory that only holds the file: the directories below it that build it,
                       # appmgmt\common\server of appevt.mc)
                       for sub in "$XP/$comp"/*/; do
                           sub=${sub%/}; [ "$comp/${sub##*/}" != "$c" ] && ls "$sub" 2>/dev/null | grep -qix sources && echo "$comp/${sub##*/}"
                       done
                   fi
               done | while read -r comp; do [ -z "${done[$comp]:-}" ] && { echo "$comp"; break; }; done)
        [ -n "$deps" ] || break
        build "$deps" $((d + 1))
        out=$(ALLOW_UNRESOLVED=1 bash make-xplib.sh "$c" 2>&1)
    done
    if echo "$out" | grep -q "^   wrote obj/xp/\(image\|lib\)/\|^   made the targets of pass 0"; then
        x=$(echo "$out" | grep -m1 "^   unresolved:" | wc -w); x=$(( x > 0 ? x - 1 : 0 ))
        echo "$c	OK	$x unresolved, $(echo "$out" | grep -c "not built yet") libraries missing" >> "$LOG"
    else
        x=$(echo "$out" | grep -m1 -E "CC FAIL|AS FAIL|RC FAIL|LINK FAILED|failed|TARGETTYPE|no lib|error" | cut -c1-220)
        echo "$c	FAIL	${x:-$(echo "$out" | tail -1 | cut -c1-200)}" >> "$LOG"
    fi
}
for c; do build "$c" 0; done
