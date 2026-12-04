#!/bin/bash
# The header pass of the XP tree, as XP's build makes its public headers (in the container):
#   1. the port's versions of the .w files of base\published (ntdef.w, nt.w, and its own
#      ntarm.w, nxarm.w) published where the PASS0_PUBLISH of base\published\sources (the
#      port's) puts them: the headers of public\sdk\inc and the others are plain copies;
#   2. winnt.h, by the recipe of base\published\makefile.inc (the port's: ntarm.w and nxarm.w
#      among its inputs), from the .w files;
#   3. the headers ntos\makefil0 (the port's: ntos\inc\arm.h and ntarm.h among the inputs)
#      makes from the ntos and SDK headers, and publishes: ntddk.h, nthal.h, miniport.h,
#      ntifs.h, ntosp.h, wmikm.h, and wdm.nt (wdm.h).
# Every input is read from the view of the tree (xptree.sh: the port's files in place); the
# outputs go to obj/xp/gen at the path of the tree they stand for, which the view then takes
# in place of the tree's (the shipped headers are exactly what these recipes make from the
# tree's sources: the ARM parts are the port's sources, and the headers follow).
# The recipes run with build/nmk.awk; hextract is a host tool (tools/host.sh), given the
# absolute paths of the view.
#   Made again when an input of the port is newer than the last pass (obj/xp/gen/.stamp): those of
#   base\published, base\ntos, public and windows (the pass takes the tree down while it runs, so not
#   for every file of the port: a build beside it would lose its headers).
# Usage (in the container): bash xpgen.sh
set -u
B=$(cd "$(dirname "$0")" && pwd)
R=/work/RASPI G=$R/obj/xp/gen
V=$(bash $B/xptree.sh) || exit 1
if [ -f $G/.stamp ] && [ -z "$(find $R/ported/base/published $R/ported/sdktools/debuggers/published $R/ported/base/ntos $R/ported/public $R/ported/windows $R/kernel/makefil0 $R/kernel/inc $B/xpgen.sh $B/xpnmk.sh $B/nmk.awk -newer $G/.stamp -print -quit 2>/dev/null)" ]; then
    exit 0
fi
echo ">> header pass (xpgen.sh)"
rm -rf $G; mkdir -p $G/obj

# The path macros of makefile.plt (srcmacro.sh: SDK_INC_PATH, PROJECT_ROOT...) as paths of the view
MACROS=$(bash $B/srcmacro.sh /work/nt/base/ntos/ke/up/sources "*" | grep -E "^[A-Z0-9_]+=/work/nt([\\\\/]|$)" | grep -vE "^(O|BASEDIR)=" |
    sed -E "s#=/work/nt#=$V#; s#\\\\#/#g")
# (inputs in the view, outputs of a publish in obj/xp/gen at the path of the view they stand for)
togen() { local p=$1; case $p in $V/*) echo $G/${p#$V/} ;; *) echo $p ;; esac; }

# the recipes, run as nmake runs them (xpnmk.sh), their work in gen's obj
W=$G/obj
# (the header pass keeps the hsplit of NT 4.0 its headers were made with)
NMK_NT4_HSPLIT=1
. $B/xpnmk.sh

# publish FILE DEST...: FILE (of the view) as each DEST (paths of the view) in gen
publish() { local f=$1 t; shift; for t; do mkdir -p $(dirname $(togen $t)); cp $f $(togen $t); done; }

# 0. The debug print filter of base\published\componentid.tab: its $(O)\dpfilter.h, which the
#    recipe of ntrtl.h appends to ntrtl.w, and dpfilter.c and dpfiltercm.h, which kd64 and config
#    include from base\published\$(O); made by XP's genlvl (tools/make-tools.sh) into $(O) of
#    the view (obj\arm) in gen.
O=$G/obj/base/published
mkdir -p $O $G/base/published/obj/${A:-arm}
$HOST genlvl -t $G/base/published/obj/${A:-arm} $V/base/published > $G/obj/genlvl.log 2>&1 &&
    [ -s $G/base/published/obj/${A:-arm}/dpfilter.h ] || { cat $G/obj/genlvl.log >&2; exit 1; }
cp $G/base/published/obj/${A:-arm}/dpfilter.h $O/
#    And the message files of its SOURCES, ntstatus.mc and winerror.mc, as build.exe compiles them
#    there with its MC_FLAGS (-b): the resource scripts ntstatus.rc and winerror.rc and the message
#    tables they name, ntstatus_msg00001.bin and winerror_msg00001.bin, which the resources of ntdll
#    and kernel32 include. The mc of the build (NT 4.0's) has no -b: its MSG00001.bin is renamed so.
for m in ntstatus winerror; do
    rm -rf $G/obj/mc; mkdir -p $G/obj/mc
    # (in Unicode, as the mc of XP writes them: winsrv takes the texts of ntdll for Unicode in its error boxes)
    $HOST mc -U -h $G/obj/mc -r $G/obj/mc $V/base/published/$m.mc > $G/obj/mc.log 2>&1 &&
        [ -s $G/obj/mc/$m.rc ] || { cat $G/obj/mc.log >&2; exit 1; }
    for b in $G/obj/mc/[Mm][Ss][Gg]*.[Bb][Ii][Nn]; do
        n=$(basename $b | tr A-Z a-z); cp $b $G/base/published/obj/${A:-arm}/${m}_$n
        sed -i "s/$(basename $b)/${m}_$n/I" $G/obj/mc/$m.rc
    done
    cp $G/obj/mc/$m.rc $G/base/published/obj/${A:-arm}/
done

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
# and wdm.nt (MUNGE of wdm.mng over its extract, tools/make-tools.sh), published as wdm.nt and, as
# public\sdk\inc and ddk\inc\wdm have it, as wdm.h
run base/ntos makefil0 $O/wdm.nt $O || exit 1
publish $O/wdm.nt $SDK/wdm.nt $SDK/wdm.h $DDK/wdm/wdm.h
bash $B/xptree.sh > /dev/null || exit 1
touch $G/.stamp
echo "   wrote $(cd $G && find . -path ./obj -prune -o -type f -print | grep -v stamp | wc -l) headers to obj/xp/gen"
