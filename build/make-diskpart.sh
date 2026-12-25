#!/usr/bin/env bash
# Build ReactOS's DiskPart (base/system/diskpart, GPL version 2 or later) for the port: the command line
# partitioning tool, which no Microsoft tree at hand has the source of (XP's and 2003's hold only the one of
# the EFI shell; GAPS.md, 2026-12-25). It is a program of its own on the card, listed in GPL-COMPONENTS.txt.
#
# The source is not in this repository and is not changed: a checkout of ReactOS beside the NT trees
# (build/local.conf REACTOS; sources.lock gives the commit), of which three directories are needed:
#     git clone --depth 1 --filter=blob:none --sparse https://github.com/reactos/reactos.git
#     git sparse-checkout set base/system/diskpart sdk/lib/conutils sdk/include/reactos/libs/fmifs
# To take a newer one:
#     git -C <checkout> pull --depth 1 && build/make-diskpart.sh && tools/srccheck.sh --update reactos
# (LiberNT's copy, https://github.com/LiberNT/LiberNT, is the same directory: REACTOS may name a checkout of it.)
#
# It is built as a component of the XP tree (base/fs/utils/rosdpart, make-xplib.sh): against XP's headers,
# which have the native interface, the mount manager and fmifs it uses, and XP's C run-time. This script
# copies the source into the component's directory of the build mirror (ported/base/fs/utils/rosdpart, which
# in the repository holds only the port's few files; its sources.in says which), with ReactOS's console
# library (sdk/lib/conutils, compiled in), compiles the message file, and writes the component's "sources"
# with every .c of the directory: a file upstream adds needs no change here.
#
# Usage:  build/make-diskpart.sh   -> obj/xp/image/diskpart.exe
#         DPDEBUG=1 build/make-diskpart.sh   with the debug messages of the source, to the error output
set -uo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. ./arch.sh
W="$(cd ../.. && pwd)"
[ -f ./local.conf ] && . ./local.conf
RX=${REACTOS:-$(readlink -f "$W/../reactos" 2>/dev/null)}
DP=$RX/base/system/diskpart; CU=$RX/sdk/lib/conutils; FM=$RX/sdk/include/reactos/libs/fmifs
for d in "$DP" "$CU" "$FM"; do
    [ -d "$d" ] || { echo "make-diskpart: no $d (a checkout of ReactOS, build/local.conf REACTOS; git sparse-checkout add)"; exit 1; }
done
COMMIT=$(git -C "$RX" rev-parse --short=10 HEAD 2>/dev/null || echo unknown)
DATE=$(git -C "$RX" log -1 --format=%cd --date=format:%Y,%-m,%-d 2>/dev/null || echo 0,0,0)
C=../ported/base/fs/utils/rosdpart
[ -f $C/sources.in ] || { echo "make-diskpart: no $C/sources.in"; exit 1; }
echo ">> diskpart (ReactOS $COMMIT)"
# (what an earlier run copied, by its list: a file upstream removed goes)
[ ! -f $C/.staged ] || (cd $C && xargs -d '\n' rm -f < .staged; rm -f .staged)
(cd "$DP" && find . -type f ! -name CMakeLists.txt | sed 's|^\./||') > $C/.staged.new
cp -r "$DP"/. $C/; rm -f $C/CMakeLists.txt
mkdir -p $C/conutils $C/fmifs $C/ndk
for f in "$CU"/*.[ch]; do cp "$f" $C/conutils/; echo "conutils/$(basename "$f")" >> $C/.staged.new; done
for f in "$CU"/*.c; do b=cu_$(basename "$f"); printf '#include "conutils/%s"\n' "$(basename "$f")" > $C/$b; echo $b >> $C/.staged.new; done
cp "$FM"/*.h $C/fmifs/; for f in "$FM"/*.h; do echo "fmifs/$(basename "$f")" >> $C/.staged.new; done
# (the headers of ReactOS's native interface the sources name: empty, pixpdp.h)
grep -rhoE '#include <ndk/[^>]+>' "$DP" "$CU" | sed 's|.*<ndk/||; s|>||' | sort -u | while read -r h; do : > $C/ndk/$h; echo "ndk/$h" >> $C/.staged.new; done
# (the message file: the message compiler of the SDK, which reads UTF-8; XP's does not)
docker run --rm -v "$W/../nt35/msvc":/opt/msvc -v "$(readlink -f $C)":/c --entrypoint bash tenox7/msvc-arm32 -c '
export WINEDEBUG=-all; MC=$(ls /opt/msvc/kits/bin/*/x64/mc.exe 2>/dev/null | tail -1)
cd /c && wine "$MC" -U diskpart_msg.mc > /tmp/mc.err 2>&1 && ls MSG*.bin diskpart_msg.h diskpart_msg.rc > .mcout || { echo "   MC FAIL: $(grep -m2 -iE "error|fatal" /tmp/mc.err | tr "\n" " " | cut -c1-240)"; exit 1; }
chown --reference=sources.in MSG*.bin diskpart_msg.h diskpart_msg.rc .mcout' || exit 1
cat $C/.mcout >> $C/.staged.new; rm -f $C/.mcout; echo sources >> $C/.staged.new
SRC=$(cd $C && ls *.c | grep -vx pixpdp.c | tr '\n' ' ')
LANGS=$(cd $C/lang && ls *.rc | sed 's/\.rc$//' | tr a-z- A-Z_ | sed 's/^/-DLANGUAGE_/' | tr '\n' ' ')
[ -z "${DPDEBUG:-}" ] || LANGS="$LANGS -DPIXPDP_DEBUG"   # (the messages of ReactOS's DPRINT1, debug.h)
sed "s|@SOURCES@|$SRC|; s|@LANGS@|$LANGS|" $C/sources.in > $C/sources
printf '#define PIXP_RX_COMMIT "%s"\n#define PIXP_RX_DATE %s\n' "$COMMIT" "$DATE" > $C/pixprxver.h; echo pixprxver.h >> $C/.staged.new
mv $C/.staged.new $C/.staged
echo "   $(echo $SRC | wc -w) source files in $C"
exec bash make-xplib.sh base/fs/utils/rosdpart
