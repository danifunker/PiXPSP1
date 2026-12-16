#!/usr/bin/env bash
# The x86 files of the ARM64 port's WOW64 (PLAN-ARM64.md, W6), for the setup card: the x86 files of the XP CD
# as build/make-arm32x86.sh of the 32-bit port takes them (obj/xp/x86sys of that mirror: files, asms), with the
# x86 DLLs that XP builds specially for WOW64 in place of the CD's, from the x86 mirror (work86, obj/xp/image):
# those that talk to the 64-bit side of the system and so cannot be the CD's own.
#
#   obj/xp/x86sys/files/      the files, as they come to be in %SystemRoot%\SysWOW64
#   obj/xp/x86sys/x86sys.cab  the same in one cabinet, which the card carries and a32setup.exe expands
#   obj/xp/x86sys/asms/       the x86 assemblies of the CD (a copy of the 32-bit mirror's)
# in the x86 mirror (its obj is on the big disk). Nothing of this is in the repository.
#
# Usage:  build/make-wow64x86.sh      (in the x86 mirror, pixp-build/work86/RASPI/build)
set -uo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
T="$(cd .. && pwd)"
. ./local.conf 2> /dev/null || true
B=${PIXP_BUILD:-$(cd ../../.. && pwd)}
SRC=$B/work/RASPI/obj/xp/x86sys; I=$T/obj/xp/image; O=$T/obj/xp/x86sys
[ -d "$SRC/files" ] || { echo "make-wow64x86: no $SRC/files (build/make-arm32x86.sh in the 32-bit mirror)"; exit 1; }
# the DLLs of the tree: the name in the image directory, the name in SysWOW64
OWN="ntdll.dll:ntdll.dll kernel32.dll:kernel32.dll user32.dll:user32.dll gdi32.dll:gdi32.dll imm32.dll:imm32.dll lpk.dll:lpk.dll secur32.dll:secur32.dll UxTheme.dll:uxtheme.dll"
for p in $OWN; do [ -s "$I/${p%%:*}" ] || { echo "make-wow64x86: not built: $I/${p%%:*}"; exit 1; }; done
rm -rf "$O"; mkdir -p "$O/files" || exit 1
cp -a "$SRC/files/." "$O/files/" || exit 1
for p in $OWN; do
    n=${p##*:}
    # (over the file of the CD by its name in whatever case it has there)
    old=$(ls "$O/files" | grep -ixF -- "$n" | head -1); [ -z "$old" ] || rm -f "$O/files/$old"
    cp "$I/${p%%:*}" "$O/files/$n" || exit 1
done
[ ! -d "$SRC/asms" ] || cp -a "$SRC/asms" "$O/asms"
(cd "$O/files" && find . -maxdepth 1 -type f -printf '%f\0' | sort -z | xargs -0 perl "$T/tools/xpmkcab.pl" "$O/x86sys.cab") || exit 1
echo "   wrote obj/xp/x86sys/x86sys.cab ($(( $(stat -c %s "$O/x86sys.cab") / 1048576 )) MB, $(ls "$O/files" | wc -l) files, $(echo $OWN | wc -w) of them built from the tree)"
