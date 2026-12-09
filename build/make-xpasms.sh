#!/usr/bin/env bash
# The side by side assemblies of the system as XP's build places them for setup: the "asms" tree
# of the installation source (makefile.def: SXS_BINPLACE_DIR3, asms\<version>\<short name>), which
# setup hands to the side by side installer (sxs.dll: syssetup, and pixpsetup on a test disk) to
# make WinSxS of. For each component named, of its sources file (the macros as makefile.def
# computes them, srcmacro.sh):
#   <basename>.man   its manifest (SXS_MANIFEST), preprocessed with SXS_MANIFEST_DEFINES and with
#                    the hashes of its files (tools/xpsxsman.pl)
#   the image        of a DLL or program (obj/xp/image), beside it
#   <basename>.cat   the catalog of the manifest (tools/xpmakecat.pl): unsigned (GAPS.md)
# into obj/xp/asms/<version>/<short name>. A component is built first (make-xplib.sh).
#
# Usage:  build/make-xpasms.sh [COMPONENT...]     default: those of the list below
set -euo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. ./arch.sh
W="$(cd ../.. && pwd)"
# the assemblies the port builds so far
[ $# -gt 0 ] || set -- shell/comctl32/v6/multilingual shell/comctl32/policy_6.0/xpsp1/regular \
    windows/advcore/gdiplus/engine/flat/dll windows/advcore/gdiplus/engine/sp1_policy_1.0 base/win32/fusion/syscompact
docker run --rm -e COMPS="$*" -v "$W":/work -v "$W/../XPSP1":/work/nt:ro -w /work/RASPI/build --entrypoint bash tenox7/msvc-arm32 -c '
set -u
V=$(bash xptree.sh) || exit 1
IMG=/work/RASPI/obj/xp/image A=/work/RASPI/obj/xp/asms
for c in $COMPS; do
    s=$(ls $V/$c | grep -ix sources | head -1); [ -n "$s" ] || { echo "   no sources file: $c"; exit 1; }
    # (srcmacro.sh takes the processor from A, as make-xplib.sh sets it: the manifest of an ARM64 assembly says arm64)
    macro() { A=${PIXP_ARCH:-arm} bash srcmacro.sh /work/nt/$c/$s $1 2>/dev/null; }
    man=$(macro SXS_MANIFEST | tr -d " " | tr "\\\\" /); d3=$(macro SXS_BINPLACE_DIR3 | tr -d " " | tr "\\\\" /)
    [ -n "$man" ] && [ -n "$d3" ] || { echo "   not a side by side assembly: $c"; exit 1; }
    # (the source by its name in any case: from the directory of the component, or of those above
    # it, as the rules of makefile.def find it: comctl.Manifest of the policy, beside its sources.inc)
    mf=; for up in . .. ../..; do md=$(cd $V/$c/$(dirname $man)/$up && pwd); mf=$(ls $md | grep -ixF "$(basename $man)" | head -1); [ -z "$mf" ] || break; done
    [ -n "$mf" ] || { echo "   no manifest $man: $c"; exit 1; }
    base=$(basename "$man" | sed -E "s/\.(manifest|man)(-src)?$//I")
    out=$A/$(echo ${d3#asms/} | tr A-Z a-z); rm -rf $out; mkdir -p $out
    name=$(macro TARGETNAME | tr -d " ")
    # (the image where make-xplib.sh links that of an assembly: obj/xp/image/asms/...)
    IMGA=$IMG/$(echo $d3 | tr A-Z a-z)
    case $(macro TARGETTYPE | tr -d " ") in
    DYNLINK) f=$(ls $IMGA 2>/dev/null | grep -ix "$name.dll" | head -1) ;;
    PROGRAM) f=$(ls $IMGA 2>/dev/null | grep -ix "$name.exe" | head -1) ;;
    *) f= ;;
    esac
    if [ -n "$f" ]; then
        [ ! -s $IMGA/${f%.*}.unresolved ] || { echo "   $f has unresolved symbols: $c"; exit 1; }
        cp $IMGA/$f $out/$(echo $f | tr A-Z a-z)
    elif [ -n "$name" ]; then echo "   not built yet: $name ($c)"; exit 1; fi
    macro SXS_MANIFEST_DEFINES | perl /work/RASPI/tools/xpsxsman.pl $md/$mf $out/$base.man $out || exit 1
    perl /work/RASPI/tools/xpmakecat.pl $out/$base.cat $out/$base.man || exit 1
    echo "   obj/xp/asms/${out#$A/}: $(ls $out | tr "\n" " ")"
done
# The common controls as version 6.0.0.0 as well (asms\6000 of the XP SP1 CD: the DLL of the first
# release of XP, which SP1 keeps beside its own 6.0.10.0). The manifests of the system ask for
# 6.0.0.0, and the policy that takes them to 6.0.10.0 is not applied while setup is in progress
# (sxs: probedassemblyinformation.cpp), when setup registers the DLLs that have such manifests. The
# tree builds the DLL of SP1 alone, so the assembly of 6.0.0.0 here is that same DLL under the older
# version: its manifest with the version changed, and a catalog of it.
s6=$A/60100/msft/windows/common/controls; o6=$A/6000/msft/windows/common/controls
if [ -d $s6 ]; then
    rm -rf $o6; mkdir -p $o6; cp $s6/*.dll $o6/
    for m in $s6/*.man; do
        sed "s/version=\"6\.0\.10\.0\"/version=\"6.0.0.0\"/" $m > $o6/$(basename $m)
        perl /work/RASPI/tools/xpmakecat.pl $o6/$(basename ${m%.man}).cat $o6/$(basename $m) || exit 1
    done
    echo "   obj/xp/asms/${o6#$A/}: $(ls $o6 | tr "\n" " ")"
fi
# GDI+ as version 1.0.0.0 as well, for the same reason (asms\1000 of the CD: the DLL of the first release):
# the System Compatible assembly (base\win32\fusion\syscompact), by which every process finds gdiplus.dll
# (shimgvw.dll imports it with no manifest of its own for it), names 1.0.0.0, and webvw.dll converts
# the default wallpaper through it while setup is in progress
s1=$A/10100/msft/windows/gdiplus; o1=$A/1000/msft/windows/gdiplus
if [ -d $s1 ]; then
    rm -rf $o1; mkdir -p $o1; cp $s1/*.dll $o1/
    for m in $s1/*.man; do
        sed "s/version=\"1\.0\.10\.0\"/version=\"1.0.0.0\"/" $m > $o1/$(basename $m)
        perl /work/RASPI/tools/xpmakecat.pl $o1/$(basename ${m%.man}).cat $o1/$(basename $m) || exit 1
    done
    echo "   obj/xp/asms/${o1#$A/}: $(ls $o1 | tr "\n" " ")"
fi
'
