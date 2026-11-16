#!/bin/bash
# The header pass of the XP tree, as XP's build makes its public headers (in the container):
#   1. the port's versions of the .w files of base\published (ntdef.w, nt.w, and its own
#      ntarm.w, nxarm.w) published where the PASS0_PUBLISH of base\published\sources (the
#      port's) puts them: the headers of public\sdk\inc and the others are plain copies;
#   2. winnt.h, by the recipe of base\published\makefile.inc (the port's: ntarm.w and nxarm.w
#      among its inputs), from the .w files;
#   3. the headers ntos\makefil0 (the port's: ntos\inc\arm.h and ntarm.h among the inputs)
#      makes from the ntos and SDK headers, and publishes: ntddk.h, nthal.h, miniport.h,
#      ntifs.h, ntosp.h, wmikm.h.
# Every input is read from the view of the tree (xptree.sh: the port's files in place); the
# outputs go to obj/xp/gen at the path of the tree they stand for, which the view then takes
# in place of the tree's (the shipped headers are exactly what these recipes make from the
# tree's sources: the ARM parts are the port's sources, and the headers follow).
# The recipes run with build/nmk.awk; hextract is a host tool (tools/host.sh), given the
# absolute paths of the view.
#   Made again when an input of the port is newer than the last pass (obj/xp/gen/.stamp).
# Usage (in the container): bash xpgen.sh
set -u
B=$(cd "$(dirname "$0")" && pwd)
R=/work/RASPI G=$R/obj/xp/gen
V=$(bash $B/xptree.sh) || exit 1
if [ -f $G/.stamp ] && [ -z "$(find $R/ported $R/kernel/makefil0 $R/kernel/inc $B/xpgen.sh $B/nmk.awk -newer $G/.stamp -print -quit 2>/dev/null)" ]; then
    exit 0
fi
echo ">> header pass (xpgen.sh)"
rm -rf $G; mkdir -p $G/obj
HOST="bash $R/tools/host.sh"

# The path macros of makefile.plt (srcmacro.sh: SDK_INC_PATH, PROJECT_ROOT...) as paths of the view
MACROS=$(bash $B/srcmacro.sh /work/nt/base/ntos/ke/up/sources "*" | grep -E "^[A-Z0-9_]+=/work/nt([\\\\/]|$)" | grep -vE "^(O|BASEDIR)=" |
    sed -E "s#=/work/nt#=$V#; s#\\\\#/#g")
# (inputs in the view, outputs of a publish in obj/xp/gen at the path of the view they stand for)
togen() { local p=$1; case $p in $V/*) echo $G/${p#$V/} ;; *) echo $p ;; esac; }

# nmk.awk's commands: an output (its directory made); a publish ({a=b} of PUBLISH_CMD) to gen
nmk_o() { mkdir -p "$(dirname "$1")"; echo "$1"; }
nmk_new() { cat > "$(nmk_o $1)"; }
nmk_add() { cat >> "$(nmk_o $1)"; }
nmk_cat() { cat "$1" >> "$(nmk_o $2)"; }
nmk_type() { cat "$1" > "$(nmk_o $2)"; }
nmk_copy() { cp "$1" "$(nmk_o $(togen $2))"; }
nmk_hextract() {
    local a=()
    while [ $# -gt 0 ]; do
        case $1 in
        -o) a+=(-o "$(nmk_o $2)"); shift 2 ;;
        -lt) a+=(-lt "$2"); shift 2 ;;
        -bt) a+=(-bt "$2" "$3"); shift 3 ;;
        *) a+=("$1"); shift ;;
        esac
    done
    $HOST hextract "${a[@]}" > $G/obj/hextract.log 2>&1 || { cat $G/obj/hextract.log >&2; return 1; }
    ! grep -qi "unable" $G/obj/hextract.log || { cat $G/obj/hextract.log >&2; return 1; }
}
# run DIR MAKEFILE TARGET O: TARGET in DIR of the view as nmake makes it, $(O) being O: first
# the dependents the makefile has rules for (once each), then its recipe
nmk() {
    local d=$V/$1 o=$4
    ( cd $d && NMK_KEEP=" " NMK_MACROS="$MACROS
O=$o
COPYRIGHT_STRING=Copyright (c) Microsoft Corporation. All rights reserved." NMK_TARGET="$3" awk -f $B/nmk.awk $d/$2 )
}
made=" "
run() {
    local t
    mkdir -p $4
    # (the pass starts from nothing: a target there was made by it, or put there for it)
    [ -e "$3" ] && return 0
    case $made in *" $1/$2:$3 "*) return 0 ;; esac
    made="$made$1/$2:$3 "
    NMK_RULE=1 nmk "$@" > /dev/null || return 0
    for t in $(NMK_DEPS=1 nmk "$@" | tr -s " \t" "\n\n"); do
        case $t in $4/*) run $1 $2 $t $4 || return 1 ;; esac
    done
    nmk "$@" > $G/obj/nmk.sh && ( cd $V/$1 && . $G/obj/nmk.sh ) < /dev/null || { echo "xpgen: $1/$2 $3 failed" >&2; return 1; }
}
# publish FILE DEST...: FILE (of the view) as each DEST (paths of the view) in gen
publish() { local f=$1 t; shift; for t; do mkdir -p $(dirname $(togen $t)); cp $f $(togen $t); done; }

# 0. The debug print filter of base\published\componentid.tab: its $(O)\dpfilter.h, which the
#    recipe of ntrtl.h appends to ntrtl.w, and dpfilter.c and dpfiltercm.h, which kd64 and config
#    include from base\published\$(O); made by XP's genlvl (tools/make-tools.sh) into $(O) of
#    the view (obj\arm) in gen.
O=$G/obj/base/published
mkdir -p $O $G/base/published/obj/arm
$HOST genlvl -t $G/base/published/obj/arm $V/base/published > $G/obj/genlvl.log 2>&1 &&
    [ -s $G/base/published/obj/arm/dpfilter.h ] || { cat $G/obj/genlvl.log >&2; exit 1; }
cp $G/base/published/obj/arm/dpfilter.h $O/

# 1. the .w files of the port in a published directory of the tree (base\published,
#    sdktools\debuggers\published), as the PASS0_PUBLISH of its sources puts them: the .w
#    itself ({ntdef.w=...}), or the header its makefile.inc makes of it ({$(O)\ntrtl.h=...}:
#    "type ntrtl.w > $(O)\ntrtl.h"), made by that recipe in obj/xp/gen/obj/<directory>
for d in $(cd $R/ported && find . -type d -name published | sed "s|^\./||"); do
    O=$G/obj/$d
    pub=$(bash $B/srcmacro.sh /work/nt/$d/sources PASS0_PUBLISH | tr -d " " | tr "}" "\n" | tr -d "{" | sed "s#\\\\#/#g")
    for w in $(cd $R/ported/$d && ls | grep -v "\.ntdiff$"); do
        f=$V/$d/$w
        dests=$(printf "%s\n" "$pub" | grep -i "^$w=" | cut -d= -f2 | tr ";" " ")
        if [ -z "$dests" ]; then
            h=${w%.w}.h
            dests=$(printf "%s\n" "$pub" | grep -iE "(^|/)$h=" | cut -d= -f2 | tr ";" " ")
            # (a file of the directory that is not published: its sources, makefile.inc)
            [ -n "$dests" ] || case $w in *.w) echo "xpgen: $w is published nowhere ($d/sources)" >&2; exit 1 ;; *) continue ;; esac
            run $d makefile.inc $O/$h $O || exit 1
            f=$O/$h
        fi
        publish $f $(for t in $dests; do echo $t | sed -E "s#^/work/nt#$V#"; done)
    done
done
bash $B/xptree.sh > /dev/null || exit 1

# 2. winnt.h, from the .w files ($(O)\ntstatus.h and $(O)\ntrtl.h: those of the SDK, but
#    one step 1 made)
O=$G/obj/base/published
mkdir -p $O
for h in ntstatus.h ntrtl.h; do [ -f $O/$h ] || cp $V/public/sdk/inc/$h $O/; done
run base/published makefile.inc $O/winnt.h $O || exit 1
publish $O/winnt.h $V/public/sdk/inc/winnt.h
bash $B/xptree.sh > /dev/null || exit 1

# 3. the headers of ntos\makefil0, published as its rules publish them
O=$G/obj/ntos
SDK=$V/public/sdk/inc DDK=$V/public/ddk/inc PRV=$V/public/internal/base/inc
for t in ntddk.h:$DDK/ntddk.h nthal.h:$V/public/halkit/inc/nthal.h miniport.h:$DDK/miniport.h \
         ntifs.h:$V/public/ifskit/inc/ntifs.h ntosp.h:$PRV/ntosp.h wmikm.h:$PRV/wmikm.h; do
    run base/ntos makefil0 $O/${t%%:*} $O || exit 1
    publish $O/${t%%:*} ${t#*:}
done
bash $B/xptree.sh > /dev/null || exit 1
touch $G/.stamp
echo "   wrote $(cd $G && find . -path ./obj -prune -o -type f -print | grep -v stamp | wc -l) headers to obj/xp/gen"
