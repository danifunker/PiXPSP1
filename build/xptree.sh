#!/bin/bash
# xptree.sh: the XP tree as the compiler reads it, obj/xp/tree: the directories of the tree
# (/work/nt), real, with a link to each of its files, and in place of a file the port's
# version of it (kernel/ for base\ntos, boot/ for base\boot, hal/ for base\hals, drivers/ for
# drivers\raspi (the drivers of the Pi), ported/ for
# the rest; the files the edit scripts made too), with the files and directories the port alone
# has (ke\arm). The tree is not filtered: its ARM parts are the port's versions of its files
# (*.ntdiff). Every path of the tree is one of the view, also through .. (which the compiler
# on Wine takes by its name), so a header of the tree includes the port's version of its
# neighbour (ntos.h of ntos\inc, the port's ke.h). Names keep their case: the compiler finds
# them as NT's file system does.
#   Made once (the tree does not change); each run puts the port's files in place again, and
# the tree's file back where the port no longer has one.
# Usage (in the container): bash xptree.sh      prints the view: /work/RASPI/obj/xp/tree
set -u
B=$(cd "$(dirname "$0")" && pwd)
R=/work/RASPI V=$R/obj/xp/tree
# (one run at a time: builds run side by side, and a run that reads the list of another as it is
# written would put the tree's files back in place of the port's)
mkdir -p $R/obj/xp; exec 9> $R/obj/xp/tree.lock; flock 9
# (and nothing to do when the port has the same files as at the last run: the view links to them by name,
# so it shows what they hold now. Builds of one component each, side by side, otherwise wait here a
# minute apiece for a pass over every file of the port)
# strays: a directory at the top of the view that the tree does not have, beside one of the same name in
# another case that it has (DS beside ds, Windows beside windows: made on 2026-11-25 by a component named
# in the case a sources file wrote, and by a makefile that made its own output directory). The port's files
# were then linked into the stray, where no build reads, and paths written in that case led there. What a
# stray holds goes to the real directory (nothing there is replaced), and the stray goes.
if [ -e $V/.made ]; then
    # (and under public/internal, where a makefile that writes PrintScan for printscan published its
    # headers until 2026-11-26)
    for sub in "" public/internal/; do
    for s in $(ls $V/$sub); do
        [ -d "$V/$sub$s" ] && [ ! -e "/work/nt/$sub$s" ] || continue
        r=$(ls /work/nt/$sub | grep -ixF -- "$s" | head -1); [ -n "$r" ] && [ "$r" != "$s" ] || continue
        s=$sub$s; r=$sub$r
        echo "xptree: stray $s beside $r: merged and removed" >&2
        (cd "$V/$s" && find . -type f) | while read -r f; do
            d=$(dirname "$f"); dd=$V/$r; for c in $(echo "$d" | tr / ' '); do [ "$c" = . ] && continue; n=$(ls -a "$dd" 2>/dev/null | grep -ixF -- "$c" | head -1); dd=$dd/${n:-$c}; done
            mkdir -p "$dd"; [ -e "$dd/$(basename "$f")" ] || mv "$V/$s/$f" "$dd/"
        done
        rm -rf "$V/$s"; rm -f $V/.port.sig
    done
    done
fi
SIG=$( (cd $R && find kernel boot hal drivers ported obj/xp/gen obj/xp/ks -type f ! -name "*.ntdiff" ! -name ".*" 2>/dev/null | sort) | md5sum | cut -c1-32)
if [ -e $V/.made ] && [ -e $V/.port ] && [ "$(cat $V/.port.sig 2>/dev/null)" = "$SIG" ]; then echo $V; exit 0; fi
rm -f $V/.port.sig
if [ ! -e $V/.made ]; then
    rm -rf $V; mkdir -p $(dirname $V)
    cp -as /work/nt $V.$$ && mv $V.$$ $V && : > $V/.made || { echo "xptree: cannot make $V" >&2; exit 1; }
fi
# the path in the view of a path of the tree, of its names in their case in the view (a
# name the view lacks, lower case: a directory or file the port alone has)
inview() {
    local p=$V t=/work/nt c n
    for c in $(echo "$1" | tr / ' '); do
        # (the name the tree has, before one of the view: see "strays" above)
        n=$(ls -a "$t" 2>/dev/null | grep -ixF -- "$c" | head -1)
        [ -n "$n" ] || n=$(ls -a "$p" 2>/dev/null | grep -ixF -- "$c" | head -1)
        p=$p/${n:-$c}; t=$t/${n:-$c}
    done
    echo "$p"
}
# the port's files where they stand in the tree
port() {
    local d=$1 t=$2 f r v
    [ -d "$d" ] || return 0
    (cd "$d" && find . -type f ! -name '*.ntdiff' ! -name ".*" | sed 's|^\./||') | while read -r f; do
        # (the port's obj directories are none of the tree's; those the header pass made, its
        # $(O) of a directory, base\published\obj\arm, are; its own obj is its work)
        case $f in nt4/*|obj/*) continue ;; */obj/*) [ "$d" = $R/obj/xp/gen ] || continue ;; esac
        v=$(inview "$t${t:+/}$f")
        mkdir -p "$(dirname "$v")"
        [ "$(readlink "$v")" = "$d/$f" ] || ln -sfn "$d/$f" "$v"
        echo "$v" >> $V/.port.new
    done
}
: > $V/.port.new
port $R/kernel base/ntos
port $R/boot base/boot
port $R/hal base/hals
port $R/drivers drivers/raspi
port $R/ported ""
# (and the headers of the header pass, xpgen.sh, over all)
port $R/obj/xp/gen ""
# (and ksarm.h, make-ksarm.sh)
port $R/obj/xp/ks ""
# (a file the port no longer has, of those it placed the last time: the tree's again, or none)
touch $V/.port
sort $V/.port $V/.port.new $V/.port.new | uniq -u | while read -r v; do
    [ -L "$v" ] && case $(readlink "$v") in $R/*) ;; *) false ;; esac || continue
    t=/work/nt/${v#$V/}
    if [ -e "$t" ]; then ln -sfn "$t" "$v"; else rm -f "$v"; fi
done
mv $V/.port.new $V/.port
echo $SIG > $V/.port.sig
echo $V
