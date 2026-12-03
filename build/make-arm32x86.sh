#!/usr/bin/env bash
# The x86 files of arm!32 (ARM32.md), from the image of the x86 XP SP1 CD (XPISO of build/local.conf): the
# x86 DLLs and programs of Windows that an x86 program runs with, and the x86 side by side assemblies.
#
#   obj/xp/x86sys/files/      the files, as setup would install them in system32
#   obj/xp/x86sys/x86sys.cab  the same in one cabinet (tools/xpmkcab.pl), which the setup card carries and
#                             a32setup.exe expands into %SystemRoot%\SysX86 (ported/base/arm32/setup/arm32.inf)
#   obj/xp/x86sys/asms/       I386\ASMS of the CD, expanded: the card's asms\x86, installed with the port's own
#
# Which files: every image the CD has loose in I386 (DLLs, programs, control panels, codecs, type
# libraries ...), and from its driver cabinets (DRIVER.CAB, then SP1.CAB over it) those that LAYOUT.INF has
# text setup copy to system32. Not the kernel, the HAL, the loaders and the setup programs, which nothing
# of an x86 process uses; drivers (.sys) are not taken at all. The files that the CD's component INFs put
# into directories below system32 (wbem ...) are not sorted out yet: they are here, in the one directory.
#   Nothing of this is in the repository: the files are Microsoft's, of the user's own CD.
#
# Needs 7z (p7zip) on the host, as the other steps that read the CD image.
set -uo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
T="$(cd .. && pwd)"
. ./local.conf 2> /dev/null || true
ISO=${XPISO:-}; [ -f "$ISO" ] || ISO=$T/../../xp-cd.iso
[ -f "$ISO" ] || { echo "make-arm32x86: no image of the XP CD (XPISO of build/local.conf)"; exit 1; }
O=$T/obj/xp/x86sys
if [ "${FORCE:-0}" != 1 ] && [ -s $O/x86sys.cab ] && [ $O/x86sys.cab -nt "$ISO" ] && [ $O/x86sys.cab -nt "$0" ]; then
    echo ">> x86 files (cached: obj/xp/x86sys/x86sys.cab)"; exit 0
fi
rm -rf $O; mkdir -p $O/raw $O/files $O/cab $O/inf $O/asmsraw
EXT="DL_ DLL EX_ EXE OC_ OCX CP_ CPL AX_ AX AC_ ACM DR_ DRV TL_ TLB SC_ SCR CO_ COM TS_ TSP IM_ IME RL_ OL_ OLB"
(cd $O/raw && 7z e -y "$ISO" $(for e in $EXT; do echo "I386/*.$e"; done) > /dev/null 2>&1)
(cd $O/inf && 7z e -y "$ISO" I386/LAYOUT.INF I386/DRIVER.CAB I386/SP1.CAB > /dev/null 2>&1)
for f in $O/raw/*; do
    case $f in *_) 7z e -y -o$O/files "$f" > /dev/null 2>&1 || echo "   cannot expand $(basename $f)" ;; *) cp -p "$f" $O/files/ ;; esac
done
# the cabinets: what text setup copies to system32 (the eighth field of LAYOUT.INF is 2) and is not there loose
perl -ne 's/\r//; if(/^\[(.*)\]/){$s=lc $1} elsif($s=~/^sourcedisksfiles/ && /^\s*(\S+)\s*=\s*(.*)/){@f=split /,/,$2; $f[7]=~s/\s//g; print lc($1),"\n" if $f[7] eq "2"}' $O/inf/LAYOUT.INF | sort -u > $O/inf/system32.txt
for c in DRIVER.CAB SP1.CAB; do 7z e -y -o$O/cab $O/inf/$c "*.dll" "*.exe" "*.ocx" "*.cpl" "*.ax" "*.acm" "*.drv" "*.tlb" > /dev/null 2>&1; done
ls $O/files | tr A-Z a-z | sort -u > $O/inf/loose.txt
n=0; for f in $O/cab/*; do
    b=$(basename "$f" | tr A-Z a-z)
    if grep -qx -F "$b" $O/inf/system32.txt && ! grep -qx -F "$b" $O/inf/loose.txt; then cp -p "$f" $O/files/; n=$((n + 1)); fi
done
for f in $O/files/*; do
    case $(basename "$f" | tr A-Z a-z) in
        ntoskrnl.exe|ntkrnl*.exe|hal*.dll|kd*.dll|bootvid.dll|setupldr*|ntldr*|osloader*|ntdetect*|winnt32*|winnt.exe) rm -f "$f" ;;
    esac
done
rm -rf $O/raw $O/cab $O/inf/DRIVER.CAB $O/inf/SP1.CAB
echo "   $(ls $O/files | wc -l) x86 files ($n of them from the driver cabinets), $(du -sm $O/files | cut -f1) MB"
(cd $O/files && find . -maxdepth 1 -type f -printf '%f\0' | sort -z | xargs -0 perl $T/tools/xpmkcab.pl $O/x86sys.cab) || exit 1
# the assemblies: I386\ASMS, its compressed files expanded
(cd $O/asmsraw && 7z x -y "$ISO" "I386/ASMS" > /dev/null 2>&1)
(cd $O/asmsraw/I386/ASMS && find . -type f -name "*_" | while read -r f; do (cd "$(dirname "$f")" && 7z e -y "$(basename "$f")" > /dev/null 2>&1 && rm -f "$(basename "$f")"); done)
mv $O/asmsraw/I386/ASMS $O/asms; rm -rf $O/asmsraw
echo "   $(find $O/asms -type f | wc -l) files of x86 assemblies"
