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
    local p=$V c n
    for c in $(echo "$1" | tr / ' '); do
        n=$(ls -a "$p" 2>/dev/null | grep -ixF -- "$c" | head -1)
        p=$p/${n:-$c}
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
