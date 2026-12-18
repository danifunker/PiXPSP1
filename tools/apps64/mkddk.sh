#!/usr/bin/env bash
# mkddk.sh: add (or add anew) to the ARM64 kit what a driver outside the XP build is built against: kit/ddk,
#   inc/    XP's DDK headers as the ARM64 build sees them (obj/xp/tree/public/ddk/inc, its wdm/ beneath it), the
#           links of that view followed
#   lib/    the port's kernel import libraries (ntoskrnl, hal, ksecdd), its kernel C run-time (libcntpr) and
#           a64krt.lib: the interlocked routines the compiler calls for ARMv8.0 (rt/ilkgen.pl), nothing of
#           msvcrt.dll in it, so a driver can take it
#   DDK     where and when it was taken
# Apart from the kit's own KIT stamp: a new ddk does not make every program of the card build again.
# Nothing in the mirror is written: it is mounted read-only.
#
# Usage:  tools/apps64/mkddk.sh            (APPS64 is the directory, default BigDisk/pixp-apps64)
set -euo pipefail
H=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
R=$(cd "$H/../.." && pwd)
[ -f "$R/build/local.conf" ] && . "$R/build/local.conf"
PB=${PIXP_BUILD:-/home/dani/pixp-build}
A=${APPS64:-/run/media/dani/BigDisk/pixp-apps64}
W=$PB/work64/RASPI
# (A64_CPU=arm: the ddk of kit32, from the 32-bit mirror; no a64krt.lib, Microsoft C for ARM makes the interlocked
# routines inline; and no libcntpr.lib, which that mirror has not: its ntoskrnl.exe exports the C run-time a driver takes)
[ "${A64_CPU:-arm64}" != arm ] || W=$PB/work/RASPI
K=${APPS64_KIT:-$A/kit}; [ "${A64_CPU:-arm64}" != arm ] || K=${APPS64_KIT:-$A/kit32}
[ -d "$K/lib" ] || { echo "mkddk: no kit at $K (tools/apps64/mkkit.sh)"; exit 1; }
[ -d "$W/obj/xp/tree/public/ddk/inc" ] || { echo "mkddk: no build mirror at $W"; exit 1; }
D=$K/ddk N=$K/ddk.new
rm -rf "${N:?}"; mkdir -p "$N"
docker run --rm --network none -v "$(readlink -f "$PB/XPSP1")":/work/nt:ro -v "$(readlink -f "$W")":/work/RASPI:ro \
    -v "$(readlink -f "$W/obj")":/work/RASPI/obj:ro -v "$N":/ddk alpine:3.20 sh -c '
set -e
cp -rL /work/RASPI/obj/xp/tree/public/ddk/inc /ddk/inc
mkdir -p /ddk/lib
for l in ntoskrnl hal ksecdd libcntpr; do [ ! -e /work/RASPI/obj/xp/lib/$l.lib ] || cp /work/RASPI/obj/xp/lib/$l.lib /ddk/lib/; done
chown -R '"$(id -u):$(id -g)"' /ddk'
if [ "${A64_CPU:-arm64}" != arm ]; then
mkdir -p "$N/rtobj"
perl "$H/rt/ilkgen.pl" > "$N/rtobj/ilk.asm" 2> /dev/null
(cd "$N" && APPS64_KIT="$K" "$H/a64.sh" 'armasm64 -nologo rtobj/ilk.asm rtobj/ilk.obj && lib -nologo -out:lib/a64krt.lib rtobj/ilk.obj') ||
    { echo "mkddk: a64krt.lib not made"; exit 1; }
rm -rf "${N:?}/rtobj"
fi
for f in inc/ntddk.h inc/wdm/wdm.h lib/ntoskrnl.lib; do [ -s "$N/$f" ] || { echo "mkddk: no $f"; exit 1; }; done
{ echo "taken  $(date -u +%Y-%m-%dT%H:%MZ)"; echo "from   $W/obj/xp (tree/public/ddk/inc, lib)"
  echo "port   $(git -C "$R" rev-parse --short HEAD 2>/dev/null) (repository this script ran from)"; } > "$N/DDK"
rm -rf "${D:?}.old"; [ ! -d "$D" ] || mv "$D" "$D.old"; mv "$N" "$D"; rm -rf "${D:?}.old"
echo ">> ddk at $D: $(find "$D/inc" -type f | wc -l) headers, $(ls "$D/lib" | wc -l) libraries"
