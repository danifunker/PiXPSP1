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
# (the CD: XPISO, else the link of the build directory, build/set-trees.sh)
ISO=${XPISO:-$P/xp-cd.iso}
C=$P/xpcd
[ -f "$ISO" ] || { echo "make-xpcddata: no $ISO (XPISO=)"; exit 1; }
mkdir -p $C/list $C/report $C/raw $C/files
[ -s $C/list/cdfiles.txt ] || 7z l -slt "$ISO" | awk -F' = ' '/^Path = /{p=$2} /^Size = /{print p"\t"$2}' > $C/list/cdfiles.txt
# (the C run-time DLL of the NT 4.0 port, PINT, stood in for that of XP until 2026-11-28; XP's is built now,
# base\crts, and the card takes it as it takes every image built here. The stand-in is still made, in
# pixp-build/xpcd/standin, which the setup card looks in only for an image the build has not got. NT4IMAGES:
# the system32 of that port)
N4=${NT4IMAGES:-$P/pint-system32}; [ -d "$N4" ] || N4=$P/../pint-build/work/RASPI/sdcard/root/WINNT/System32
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

# The data of the languages, I386\LANG of the CD (the user, 2026-11-26: languages first of what the INFs of
# the card copy and the card has not, INF-AUDIT.txt): the fonts, code page and IME tables, dictionaries and
# help that intl.inf copies when a language group is installed (Regional and Language Options: "Install
# files for East Asian languages", complex scripts). layout.inf has them on disks 7 to 10, which the port's
# [SourceDisksNames.arm] puts in \arm with the rest, so they go to xpcd/files under their own names. Data
# only: the IMEs and their programs of that directory are x86 code (those with source are built, the Korean
# IME, the word breakers, the keyboard layouts; the others, the Japanese and Chinese IMEs, have none).
grep -i "^I386/LANG/" $C/list/cdfiles.txt | cut -f1 | grep -viE "\.(dl_|ex_|sy_|ax_|dll|exe|ime|sys)$" > $C/report/langdata.lst || true
mkdir -p $C/rawlang
while read -r p; do [ -f "$C/rawlang/$(basename "$p")" ] || echo "$p"; done < $C/report/langdata.lst > $C/report/langextract.lst
if [ -s $C/report/langextract.lst ]; then
    echo ">> extracting $(wc -l < $C/report/langextract.lst) language data files of the CD"
    7z e -y -o$C/rawlang "$ISO" @$C/report/langextract.lst > $C/report/langextract.log
fi
n=0; : > $C/report/langdata.txt
while read -r p; do
    b=$(basename "$p")
    case $b in
    *_) rm -rf $C/x; mkdir -p $C/x; 7z e -y -o$C/x "$C/rawlang/$b" > /dev/null || continue; name=$(ls $C/x | head -1); [ -n "$name" ] || continue
        # (NAME.IM_ is an IME, code, or the dictionary of one, .imd: by the name inside)
        case $(echo "$name" | tr A-Z a-z) in *.ime|*.dll|*.exe|*.sys) continue ;; esac
        o=$C/files/$(echo "$name" | tr A-Z a-z); [ -f "$o" ] || { mv "$C/x/$name" "$o"; n=$((n + 1)); } ;;
    *)  name=$b; o=$C/files/$(echo "$name" | tr A-Z a-z); [ -f "$o" ] || { cp "$C/rawlang/$b" "$o"; n=$((n + 1)); } ;;
    esac
    echo "$(echo "$name" | tr A-Z a-z)	$p" >> $C/report/langdata.txt
done < $C/report/langdata.lst
rm -rf $C/x
echo "   languages: $(wc -l < $C/report/langdata.txt) data files of I386\\LANG, $n new in pixp-build/xpcd/files"

# The cabinets of the CD that layout.inf names and that hold data beside x86 code: the list above takes the
# whole of such a cabinet for code, and the card went without its data. Each is written again with its data
# alone (tools/xpcabdata.pl: an image, or a cabinet inside that holds one, is left out; the user, 2026-11-29:
# "all cab files might need to be recreated, and this should be part of the build script"). First of them
# IIS6.CAB, the content of Internet Information Services (the pages of its documentation and of the default
# site, the administration scripts, the help files of its management programs: 2,564 files, the same for every
# processor), which iis.inf copies from when a component of IIS is added; it also holds IIS_i386.cab and
# IIS_alpha.cab, the HTML Help control a browser downloads to read the documentation. Not driver.cab and
# sp1.cab, which are drivers and are made of the port's own (tools/xpdrivercab.pl). A cabinet with no data at
# all is left out (report/cabs.txt says which).
: > $C/report/cabs.txt
for cab in $(tr -d "\r" < $R/obj/xp/setup/layout.inf | sed -n "s/^\([A-Za-z0-9_]*\.cab\) *=.*/\1/p" | tr A-Z a-z | sort -u); do
    case $cab in driver.cab|sp1.cab) continue ;; esac
    [ -s $C/files/$cab ] && { echo "$cab	there" >> $C/report/cabs.txt; continue; }
    src=$(grep -i "^I386/$cab	" $C/list/cdfiles.txt | cut -f1 | head -1 || true)
    [ -n "$src" ] || { echo "$cab	not on the CD" >> $C/report/cabs.txt; continue; }
    [ -f "$C/raw/$(basename "$src")" ] || 7z e -y -o$C/raw "$ISO" "$src" > /dev/null || { echo "$cab	not extracted" >> $C/report/cabs.txt; continue; }
    if perl $R/tools/xpcabdata.pl "$C/raw/$(basename "$src")" $C/files/$cab > $C/report/cab.log 2>&1; then
        cat $C/report/cab.log; echo "$cab	$(sed "s/^ *wrote [^ ]* //" $C/report/cab.log)" >> $C/report/cabs.txt
    else
        rm -f $C/files/$cab; echo "$cab	$(tail -1 $C/report/cab.log)" >> $C/report/cabs.txt
    fi
done
