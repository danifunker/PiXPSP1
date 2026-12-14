#!/usr/bin/env bash
# mkkit.sh: make (or make anew) the ARM64 kit, what a program outside the XP build is built against for the
# ARM64 port (APPS64.md, "The kit"): a copy, taken read-only from the ARM64 build mirror, of
#   inc/    XP's public SDK headers as the ARM64 build sees them (obj/xp/tree/public/sdk/inc: the XP tree with
#           the port's ported/public and the headers it generates), the links of that view followed
#   lib/    the port's ARM64 import libraries and C run-time (obj/xp/lib/*.lib, then obj/xp/lib/public/sdk/lib
#           for what the first has not: mfcs42, strmbase and the rest of the SDK's static libraries, and the few
#           static libraries of the SDK left beside their component: dxguid)
#   KIT     where and when it was taken
# A copy, not the mirror itself: the XP session builds there all the time, and a program is to build against
# libraries that do not change under it. Nothing in the mirror is written: it is mounted read-only.
#
# Usage:  tools/apps64/mkkit.sh            (APPS64 is the directory, default BigDisk/pixp-apps64)
set -euo pipefail
H=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
R=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
[ -f "$R/build/local.conf" ] && . "$R/build/local.conf"
PB=${PIXP_BUILD:-/home/dani/pixp-build}
A=${APPS64:-/run/media/dani/BigDisk/pixp-apps64}
W=$PB/work64/RASPI
[ -d "$(dirname "$A")" ] || { echo "mkkit: $(dirname "$A") is not there (BigDisk: udisksctl mount -b /dev/sda1)"; exit 1; }
[ -d "$W/obj/xp/tree/public/sdk/inc" ] || { echo "mkkit: no ARM64 build mirror at $W"; exit 1; }
K=$A/kit N=$A/kit.new
rm -rf "${N:?}"; mkdir -p "$N"
# (the view is of links that name the container paths of the build: /work/nt the XP tree, /work/RASPI the mirror)
docker run --rm --network none -v "$(readlink -f "$PB/XPSP1")":/work/nt:ro -v "$(readlink -f "$W")":/work/RASPI:ro \
    -v "$(readlink -f "$W/obj")":/work/RASPI/obj:ro -v "$N":/kit alpine:3.20 sh -c '
set -e
cp -rL /work/RASPI/obj/xp/tree/public/sdk/inc /kit/inc
mkdir -p /kit/lib
cp /work/RASPI/obj/xp/lib/*.lib /kit/lib/
for f in /work/RASPI/obj/xp/lib/public/sdk/lib/*.lib; do [ -e "/kit/lib/$(basename "$f")" ] || cp "$f" /kit/lib/; done
# (and the few static libraries of the SDK the build leaves beside their component: the GUIDs of DirectX)
for f in multimedia/directx/dxguid/dxguid.lib; do [ -e "/kit/lib/$(basename "$f")" ] || cp "/work/RASPI/obj/xp/lib/$f" /kit/lib/; done
chown -R '"$(id -u):$(id -g)"' /kit'
# (the error files a library build left beside its library are not libraries)
find "$N/lib" -name "*.err" -delete
{ echo "taken  $(date -u +%Y-%m-%dT%H:%MZ)"; echo "from   $W/obj/xp (tree/public/sdk/inc, lib)"
  echo "msvc   $(ls "$(readlink -f "$PB/nt35/msvc")/VC/Tools/MSVC" | tail -1)"
  echo "port   $(git -C "$R" rev-parse --short HEAD 2>/dev/null) (repository this script ran from)"; } > "$N/KIT"
# (the helpers of the compiler msvcrt.dll has not, tools/apps64/rt: a64rt.lib, which the kit links to every image;
# with it the imports of the interlocked routines of ntdll.dll, _InterlockedIncrement and the rest: the compiler
# calls them where the headers of XP name them, as #pragma intrinsic does not make them inline for ARM64, and the
# port's ntdll exports them (the XP build links ntdll.lib last into every image). Only those: the rest of
# ntdll.lib, its sprintf and strlen, is not to come before msvcrt.dll's.)
mkdir -p "$N/rtobj"
(cd "$N" && APPS64_KIT="$N" "$H/a64.sh" '
dumpbin -nologo -exports lib/ntdll.lib | tr -d "\r" | awk "\$1 ~ /^_Interlocked/ {print \"    \" \$1}" > rtobj/ilk.txt
[ -s rtobj/ilk.txt ] || { echo "no _Interlocked exports in ntdll.lib"; exit 1; }
{ echo "LIBRARY ntdll.dll"; echo "EXPORTS"; cat rtobj/ilk.txt; } > rtobj/ilk.def
cl -nologo -c -O2 -Zl -Fortobj/ /a64/rt/*.c && lib -nologo -machine:arm64 -def:rtobj/ilk.def -out:rtobj/ilk.lib > /dev/null &&
lib -nologo -out:lib/a64rt.lib rtobj/*.obj rtobj/ilk.lib') || { echo "mkkit: a64rt.lib not made"; exit 1; }
rm -rf "${N:?}/rtobj"
for l in msvcrt kernel32 user32 gdi32; do [ -s "$N/lib/$l.lib" ] || { echo "mkkit: no $l.lib in the mirror"; exit 1; }; done
rm -rf "${K:?}.old"; [ ! -d "$K" ] || mv "$K" "$K.old"; mv "$N" "$K"; rm -rf "${K:?}.old"
echo ">> kit at $K: $(find "$K/inc" -type f | wc -l) headers, $(ls "$K/lib" | wc -l) libraries"
