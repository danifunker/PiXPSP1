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
# Its __C_specific_handler is made a forwarder to ntdll's (tools/xpforward.pl): the one of the NT 4.0
# build does not read the scope tables of the compiler of the port, and the DLL entry of msvcrt.lib takes
# it for every image that links the run-time DLL, so an exception unwound through a __try of such an
# image hung or killed its thread (crypt32.dll in winlogon: no logon)
# (the NT 4.0 image as it is in xpcd/nt4, which the card does not take)
mkdir -p $C/standin $C/nt4
if [ -f $N4/MSVCRT.DLL ]; then
    cp -u $N4/MSVCRT.DLL $C/nt4/msvcrt.dll
    [ $C/standin/msvcrt.dll -nt $C/nt4/msvcrt.dll ] || perl $R/tools/xpforward.pl $C/nt4/msvcrt.dll $C/standin/msvcrt.dll __C_specific_handler=NTDLL.__C_specific_handler || exit 1
fi
perl $R/tools/xpsetupfiles.pl $R/obj/xp/setup/txtsetup.sif $R/obj/xp/image $C/list/cdfiles.txt $C/report $C/raw
# (the cabinets of the CD it could not look into yet, extracted, and the list made again: a cabinet whose
# files are all data is data, pchdt_w3.cab of pchealth.inf; tools/xpdatafile.pl)
if [ -s $C/report/cabcheck.txt ]; then
    echo ">> extracting $(wc -l < $C/report/cabcheck.txt) cabinets of the CD to look into"
    7z e -y -o$C/raw "$ISO" @$C/report/cabcheck.txt > $C/report/cabcheck.log
    perl $R/tools/xpsetupfiles.pl $R/obj/xp/setup/txtsetup.sif $R/obj/xp/image $C/list/cdfiles.txt $C/report $C/raw
fi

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
