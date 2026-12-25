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
# Since card 28 also, as XP x64 has them: SysWOW64\wowreg32.exe, through which setupapi registers x86 DLLs (from
# the tree, base\pnp\setupapi\wowreg32); the x86 files of the subdirectories of system32 in those of SysWOW64
# (wbem: the places wowlist gives in obj/xp/setup/wow/x86dirs.txt of the ARM64 mirror, build/make-xptxtsetup.sh),
# moved there, or copied when the x86 LAYOUT.INF puts the file in system32 as well; and the code page and locale
# tables of the CD (*.nls, *.uce), which x86 programs open in their system32, that is SysWOW64.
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
# Since 2026-12-19 also rpcrt4.dll, XP's WOW6432 build (BUILD_WOW6432, USE_LPC6432: local RPC messages in the 64-bit
# layout): the CD's wrote them for a 32-bit system, and an x86 program got 0x800706BA (RPC server unavailable) from
# every 64-bit COM server it called (Windows Installer: Office 2003 setup failed with 1601). In the x86 mirror, in order
# (lib.sh x86 ...): com/rpc/runtime/rtifs (its MIDL writes DbgIdl_s.c into ../epmap/obj/i386, which must exist:
# mkdir -p obj/xp/tree/com/rpc/runtime/epmap/obj/i386), com/rpc/ndrlib/daytona, com/rpc/ndr20/daytona,
# com/rpc/runtime/charconv/daytona, com/rpc/runtime/mtrt/wow6432, com/rpc/runtime/dbglib/wow6432,
# com/rpc/runtime/trans/common/wow6432, com/rpc/runtime/dll/wow6432. XP builds two more things for WOW64 that are
# still the CD's here: comctl32 v6 with its policy (an assembly of its own version; no source of it reads
# BUILD_WOW6432) and the keyboard layouts (GAPS.md).
OWN="ntdll.dll:ntdll.dll kernel32.dll:kernel32.dll user32.dll:user32.dll gdi32.dll:gdi32.dll imm32.dll:imm32.dll lpk.dll:lpk.dll secur32.dll:secur32.dll rpcrt4.dll:rpcrt4.dll UxTheme.dll:uxtheme.dll wowreg32.exe:wowreg32.exe"
for p in $OWN; do [ -s "$I/${p%%:*}" ] || { echo "make-wow64x86: not built: $I/${p%%:*}"; exit 1; }; done
rm -rf "$O"; mkdir -p "$O/files" || exit 1
cp -a "$SRC/files/." "$O/files/" || exit 1
for p in $OWN; do
    n=${p##*:}
    # (over the file of the CD by its name in whatever case it has there)
    old=$(ls "$O/files" | grep -ixF -- "$n" | head -1); [ -z "$old" ] || rm -f "$O/files/$old"
    cp "$I/${p%%:*}" "$O/files/$n" || exit 1
done
# the subdirectories (wbem ...): the places of the x86 files that wowlist gives for SysWOW64
M=$B/work64/RASPI/obj/xp/setup/wow/x86dirs.txt; S32=$SRC/inf/system32.txt
[ -f "$M" ] || { echo "make-wow64x86: no $M (build/make-xptxtsetup.sh in the ARM64 mirror)"; exit 1; }
nd=0
while IFS=$'\t' read -r f d; do
    old=$(ls "$O/files" | grep -ixF -- "$f" | head -1); [ -n "$old" ] || continue
    mkdir -p "$O/files/$d" || exit 1
    if [ -f "$S32" ] && grep -qixF -- "$f" "$S32"; then cp -p "$O/files/$old" "$O/files/$d/$old"; else mv "$O/files/$old" "$O/files/$d/$old"; fi || exit 1
    nd=$((nd + 1))
done < "$M"
# the x86 files XP x64 has outside SysWOW64 (build/wow64-x86places.txt: %SystemRoot%\msagent, ime (x86),
# srchasst\x86; Program Files (x86)\Common Files\System\ado, msadc, Ole DB, Outlook Express, NetMeeting ...),
# in the cabinet under @WINDIR\ and @PFX86\, which a32setup expands there. Until 2026-12-20 they were all in
# SysWOW64, where nothing looked for them: the x86 Agent was registered from %SystemRoot%\msagent, whose files
# were the native ones (Office 2003 asked for Microsoft Agent 2.0), and x86 MDAC not at all. A file XP x64 has in
# SysWOW64 too is copied. The names it has that the x86 set lacks: obj/xp/x86sys/placed-missing.txt.
np=$(python3 - "$T/build/wow64-x86places.txt" "$O/files" "$O/placed-missing.txt" <<'PY'
import os, shutil, sys
places, files, missing = sys.argv[1:]
flat = {n.lower(): n for n in os.listdir(files) if os.path.isfile(os.path.join(files, n))}
moved, keep, lack, n = set(), set(), [], 0
for line in open(places):
    if line.startswith('#') or not line.strip():
        continue
    root, rel, name, both = line.rstrip('\n').split('\t')
    src = flat.get(name.lower())
    dest = os.path.join(files, root, *rel.split('/'))
    if src is None:
        # (the x86 Agent comes placed from the 32-bit set, whose Agent it is too: build/make-arm32x86.sh)
        if os.path.isdir(dest) and name.lower() in [x.lower() for x in os.listdir(dest)]:
            n += 1
        else:
            lack.append(root + '\\' + rel + '\\' + name)
        continue
    os.makedirs(dest, exist_ok=True)
    shutil.copy2(os.path.join(files, src), os.path.join(dest, src))
    (keep if both == '1' else moved).add(src)
    n += 1
for src in moved - keep:
    os.remove(os.path.join(files, src))
open(missing, 'w').write('\n'.join(lack) + ('\n' if lack else ''))
print(n)
PY
) || exit 1
# the code page and locale tables of the CD (I386\*.NL_, *.UC_ expanded)
ISO=${XPISO:-}; [ -f "$ISO" ] || ISO=$B/xp-cd.iso
[ -f "$ISO" ] || { echo "make-wow64x86: no image of the XP CD (XPISO of build/local.conf)"; exit 1; }
mkdir -p "$O/nls" && (cd "$O/nls" && 7z e -y "$ISO" "I386/*.NL_" "I386/*.NLS" "I386/*.UC_" "I386/*.UCE" > /dev/null 2>&1)
nn=0
for f in "$O/nls"/*; do
    [ -f "$f" ] || continue
    case $f in *_) 7z e -y -o"$O/files" "$f" > /dev/null 2>&1 || { echo "make-wow64x86: cannot expand $(basename "$f")"; exit 1; } ;; *) cp -p "$f" "$O/files/" ;; esac
    nn=$((nn + 1))
done
rm -rf "$O/nls"
[ "$nn" -gt 50 ] || { echo "make-wow64x86: only $nn code page and locale tables on the CD"; exit 1; }
# the response file of the x86 ODBC drivers (I386\ODBCCONF.RS_), which GUI setup gives SysWOW64\odbcconf.exe, as XP x64's
# mdacwx86.inf does (build/make-xptxtsetup.sh): without it the x86 side had one ODBC driver against XP x64's 22, and
# Office 2003 setup failed to make its data sources (error 1919, five times; card 31, 2026-12-19)
mkdir -p "$O/rsp" && (cd "$O/rsp" && 7z e -y "$ISO" "I386/ODBCCONF.RS_" > /dev/null 2>&1) && 7z e -y -o"$O/files" "$O/rsp/ODBCCONF.RS_" > /dev/null 2>&1
rm -rf "$O/rsp"
[ -f "$O/files/odbcconf.rsp" ] || { echo "make-wow64x86: no I386\ODBCCONF.RS_ on the CD"; exit 1; }
[ ! -d "$SRC/asms" ] || cp -a "$SRC/asms" "$O/asms"
(cd "$O/files" && find . -type f -printf '%P\0' | sort -z | xargs -0 perl "$T/tools/xpmkcab.pl" "$O/x86sys.cab") || exit 1
echo "   wrote obj/xp/x86sys/x86sys.cab ($(( $(stat -c %s "$O/x86sys.cab") / 1048576 )) MB, $(find "$O/files" -type f | wc -l) files, $(echo $OWN | wc -w) of them built from the tree, $nd in subdirectories, $np outside SysWOW64 ($(wc -l < "$O/placed-missing.txt") of XP x64's not in the set), $nn code page and locale tables)"
