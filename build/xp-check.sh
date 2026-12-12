#!/usr/bin/env bash
# xp-check.sh: checks around a run of build/build-xp.sh, for the faults the full 32-bit build of 2026-12-11
# showed (a header of the port replaced in the view by the original a component published; GDI+'s pdrivers
# twice in the view, PDrivers with the sources and pdrivers empty; and the three components that no longer
# built, found only when someone looked).
#
# STAGED: this file is in staged/build, not in build, because a build was running when it was written and
# build-xp.sh must not change under a run. To put it to use: move it to build/ and call it from
# build-xp.sh, "names" before the components, "mark" before them too, "view" and "regress" after them.
# Nothing here writes to the build tree but "mark" (one small file beside the log).
#
#   xp-check.sh [-t TREE] names      every component of the lists by the names the XP tree or the port has,
#                                    in their case; a name neither has
#   xp-check.sh [-t TREE] view       every file of the port still stands in the view (obj/xp/tree) as the
#                                    link xptree.sh made; no two directories of the view differ in case only
#   xp-check.sh [-t TREE] mark       note where the log ends now: what comes after is "this run"
#   xp-check.sh [-t TREE] regress [FROM]   components that built before line FROM of the log (default: the
#                                    mark) and fail after it
#   xp-check.sh [-t TREE] all        names, view, regress
#
# TREE: the build tree (pixp-build/work/RASPI or work64/RASPI); default as build-xp.sh finds it.
# Status 0: nothing found. 1: something found (listed). 2: cannot check.
set -uo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/.." && pwd)"
# (staged/build is one level deeper than build)
[ -f "$REPO/build/xp-components.lst" ] || REPO="$(cd "$REPO/.." && pwd)"
[ -f "$REPO/build/local.conf" ] && . "$REPO/build/local.conf"
W=${PIXP_TREE:-${PIXP_BUILD:-/run/media/dani/BigDisk/pixp-build}/work/RASPI}
if [ "${1:-}" = -t ]; then W=$2; shift 2; fi
XP=$(dirname "$(dirname "$W")")/XPSP1
V=$W/obj/xp/tree
LOG=$W/obj/xp/build-xp.log
MARK=$LOG.mark
found=0

# ---- names: the lists against the tree and the port
# (the directory of the port that stands for a part of the tree, as xptree.sh places them)
portdir() {
    case $1 in
        base/ntos/*) echo "$W/kernel/${1#base/ntos/}" ;;
        base/boot/*) echo "$W/boot/${1#base/boot/}" ;;
        base/hals/*) echo "$W/hal/${1#base/hals/}" ;;
        drivers/raspi/*) echo "$W/drivers/${1#drivers/raspi/}" ;;
        *) echo "$W/ported/$1" ;;
    esac
}
check_names() {
    local f c n=0 bad=0
    [ -d "$XP" ] || { echo "names: no XP tree at $XP"; return 2; }
    for f in "$REPO/build/xp-components.lst" "$REPO/build/xp-iis-queue.lst" "$REPO/build/xp-lang-queue.lst"; do
        [ -f "$f" ] || continue
        while read -r c; do
            [ -n "$c" ] || continue
            n=$((n + 1))
            # as written: the tree has it, or the port has
            [ -d "$XP/$c" ] || [ -d "$(portdir "$c")" ] && continue
            # in another case, or nowhere
            local o= p part m; local -a parts; IFS=/ read -ra parts <<< "$c"
            for part in "${parts[@]}"; do
                m=$(ls -a "$XP/$o" 2>/dev/null | grep -ixF -- "$part" | head -1)
                [ -n "$m" ] || { p=$(portdir "$o${o:+/}x"); m=$(ls -a "$(dirname "$p")" 2>/dev/null | grep -ixF -- "$part" | head -1); }
                o=$o${o:+/}${m:-$part}
            done
            if [ -d "$XP/$o" ] || [ -d "$(portdir "$o")" ]; then
                echo "names: $(basename "$f"): $c is $o in the tree"
            else
                echo "names: $(basename "$f"): $c is in neither the tree nor the port"
            fi
            bad=$((bad + 1))
        done < <(tr -d "\r" < "$f")
    done
    echo "names: $n components, $bad to correct"
    [ "$bad" = 0 ]
}

# ---- view: the files of the port in place, no directory twice
check_view() {
    local bad=0 v t
    [ -e "$V/.port" ] || { echo "view: no list of the files of the port in $V (.port): not made yet"; return 2; }
    # (.port: the paths xptree.sh linked, as the container names them, /work/RASPI/obj/xp/tree/...)
    while read -r v; do
        v=$V/${v#/work/RASPI/obj/xp/tree/}
        if [ -L "$v" ]; then
            t=$(readlink "$v")
            case $t in /work/RASPI/obj/xp/tree/*|/work/nt/*) echo "view: ${v#$V/} links to $t, not to the port"; bad=$((bad + 1)) ;; esac
        elif [ -e "$v" ]; then
            echo "view: ${v#$V/} is a file of its own (written $(date -r "$v" "+%Y-%m-%d %H:%M")), not the link to the port"; bad=$((bad + 1))
        else
            echo "view: ${v#$V/} is gone"; bad=$((bad + 1))
        fi
    done < "$V/.port"
    local dup
    dup=$(cd "$V" && find . -type d ! -path "*/obj/*" 2>/dev/null | awk '{ l = tolower($0); if (l in s) print "view: " substr(s[l], 3) " and " substr($0, 3) " differ in case only"; else s[l] = $0 }')
    [ -z "$dup" ] || { echo "$dup"; bad=$((bad + $(echo "$dup" | wc -l))); }
    echo "view: $(wc -l < "$V/.port") files of the port, $bad faults"
    [ "$bad" = 0 ]
}

# ---- regress: built before, fails now
check_regress() {
    local from=${1:-}
    [ -f "$LOG" ] || { echo "regress: no log $LOG"; return 2; }
    [ -n "$from" ] || from=$(cat "$MARK" 2>/dev/null)
    [ -n "$from" ] || { echo "regress: no mark and no line given (xp-check.sh mark before the run, or regress LINE)"; return 2; }
    awk -F"\t" -v from="$from" '
        $2 != "OK" && $2 != "FAIL" { next }
        { k = tolower($1) }
        NR <= from { before[k] = $2; next }
        { now[k] = $2; name[k] = $1; why[k] = $3; seen++ }
        END {
            for (k in now) if (now[k] == "FAIL" && before[k] == "OK") { print "regress: " name[k] ": " substr(why[k], 1, 200); n++ }
            for (k in now) if (now[k] == "OK" && before[k] == "FAIL") fixed++
            printf "regress: %d results after line %d, %d built before and fail now, %d failed before and build now\n", seen, from, n, fixed
            exit n > 0
        }' "$LOG"
}

case ${1:-} in
    names) check_names; exit $? ;;
    view) check_view; exit $? ;;
    mark) wc -l < "$LOG" > "$MARK" 2>/dev/null || echo 0 > "$MARK"; echo "mark: line $(cat "$MARK") of $LOG"; exit 0 ;;
    regress) check_regress "${2:-}"; exit $? ;;
    all) check_names || found=1; check_view || found=1; check_regress "${2:-}" || found=1; exit $found ;;
    *) sed -n "2,22p" "$0"; exit 2 ;;
esac
