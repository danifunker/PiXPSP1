#!/usr/bin/env bash
# The data files of the XP SP1 CD that text setup copies on a new install, for the setup card
# (build/make-xpsetupcard.sh): tools/xpsetupfiles.pl lists what txtsetup.sif has setup copy, and
# where each comes from (the port's builds, or the CD); this extracts the CD's data files among them
# (INFs, NLS tables, fonts, help, sounds, bitmaps: never its code, which is x86) from the ISO and
# expands the compressed ones (NAM_, cabinets of one file) under their own names, every file expanded
# as the setup card holds them.
#
# Usage:  build/make-xpcddata.sh       # -> pixp-build/xpcd/files/*, pixp-build/xpcd/report/*.txt
# Needs:  build/make-xptxtsetup.sh, the ISO (XPISO=, the NAS's by default) and 7z.
set -euo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
R="$(cd .. && pwd)"
P="$(cd ../../.. && pwd)"
ISO=${XPISO:-"/run/user/1000/gvfs/smb-share:server=daninas.local,share=software/Operating Systems/Windows/Windows XP/32-bit/Windows XP.ver.SP1.English.iso"}
C=$P/xpcd
[ -f "$ISO" ] || { echo "make-xpcddata: no $ISO (XPISO=)"; exit 1; }
mkdir -p $C/list $C/report $C/raw $C/files
[ -s $C/list/cdfiles.txt ] || 7z l -slt "$ISO" | awk -F' = ' '/^Path = /{p=$2} /^Size = /{print p"\t"$2}' > $C/list/cdfiles.txt
# (the C run-time DLL of the NT 4.0 port, PINT, stands in for that of XP, base\crts, which is not built
# yet: what the port links the components of XP against, obj/um/msvcrt.lib. NT4IMAGES: its system32;
# pixp-build/xpcd/standin, which the setup card takes after the images built here)
N4=${NT4IMAGES:-$P/../pint-build/work/RASPI/sdcard/root/WINNT/System32}
mkdir -p $C/standin; [ -f $N4/MSVCRT.DLL ] && cp -u $N4/MSVCRT.DLL $C/standin/msvcrt.dll
perl $R/tools/xpsetupfiles.pl $R/obj/xp/setup/txtsetup.sif $R/obj/xp/image $C/list/cdfiles.txt $C/report

# the files of the CD not extracted yet
# (those text setup copies, and those it leaves on the source for the components of GUI setup:
# wallpapers, cursors, sounds, help: guidata.txt)
cut -f4 $C/report/cddata.txt $C/report/guidata.txt | while read -r p; do [ -f "$C/raw/$(basename "$p")" ] || echo "$p"; done > $C/report/extract.lst
if [ -s $C/report/extract.lst ]; then
    echo ">> extracting $(wc -l < $C/report/extract.lst) files of the CD"
    7z e -y -o$C/raw "$ISO" @$C/report/extract.lst > $C/report/extract.log
fi
# each expanded under the name setup copies it from (the name txtsetup.sif gives it)
n=0
while IFS=$'\t' read -r name dir tgt src; do
    b=$(basename "$src"); o=$C/files/$(echo "$name" | tr A-Z a-z)
    [ -f "$o" ] && continue
    case $b in
    *_) rm -rf $C/x; mkdir -p $C/x; 7z e -y -o$C/x "$C/raw/$b" > /dev/null && mv "$C/x/$(ls $C/x | head -1)" "$o" ;;
    *)  cp "$C/raw/$b" "$o" ;;
    esac
    n=$((n + 1))
done < <(cat $C/report/cddata.txt $C/report/guidata.txt)
rm -rf $C/x
echo "   $n files expanded, $(ls $C/files | wc -l) in pixp-build/xpcd/files"
