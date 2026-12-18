#!/usr/bin/env bash
# mkmidl.sh: add (or add anew) to the ARM64 kit the interface compiler of the port, kit/host: XP's MIDL as the
# XP build runs it (build/make-xpmidl.sh: an ARM host program on the ARM Wine of the build image, whose
# 64-bit stubs name _M_ARM64, the format the port's NDR engine takes on ARM64), laid out as the build has it
# so that its tools find each other:
#   RASPI/obj/host/   XPMIDL.EXE, MIDLC.EXE (the compiler XPMIDL starts beside itself), MIDLCPP.EXE (its C
#                     preprocessor, which runs RASPI/tools/midl/midlcpp three directories above itself)
#   RASPI/tools/      host.sh (runs a host tool: NTROOT=kit/host), midl/midlcpp
#   tlb/              the type libraries an importlib names, as the ARM64 build takes them (those of ia64):
#                     stdole2.tlb
#   MIDL              where and when it was taken
# Run a tool with: NTROOT=$KIT/host bash $KIT/host/RASPI/tools/host.sh xpmidl ... (extras64/wincdemu.build/build-app.sh).
# The programs are taken read-only from the host tools of the 32-bit build mirror (work/RASPI/obj/host, which
# both builds share), the type library from XP's own tree, the scripts from here.
#
# Usage:  tools/apps64/mkmidl.sh            (APPS64 is the directory, default BigDisk/pixp-apps64)
set -euo pipefail
H=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
R=$(cd "$H/../.." && pwd)
[ -f "$R/build/local.conf" ] && . "$R/build/local.conf"
PB=${PIXP_BUILD:-/home/dani/pixp-build}
A=${APPS64:-/run/media/dani/BigDisk/pixp-apps64}
W=$PB/work64/RASPI HT=$PB/work/RASPI/obj/host
# (A64_CPU=arm: into kit32, the type library of the 32-bit machines, i386's)
K=${APPS64_KIT:-$A/kit}; TA=ia64; [ "${A64_CPU:-arm64}" != arm ] || { K=${APPS64_KIT:-$A/kit32}; TA=i386; }
[ -d "$K/lib" ] || { echo "mkmidl: no kit at $K (tools/apps64/mkkit.sh)"; exit 1; }
for f in XPMIDL.EXE MIDLC.EXE MIDLCPP.EXE; do [ -s "$HT/$f" ] || { echo "mkmidl: no $f in $HT (build/make-xpmidl.sh)"; exit 1; }; done
D=$K/host N=$K/host.new
rm -rf "${N:?}"; mkdir -p "$N/RASPI/obj/host" "$N/RASPI/tools/midl" "$N/tlb"
for f in XPMIDL.EXE MIDLC.EXE MIDLCPP.EXE; do cp "$HT/$f" "$N/RASPI/obj/host/"; done
cp "$R/tools/host.sh" "$N/RASPI/tools/"
cp "$R/tools/midl/midlcpp" "$N/RASPI/tools/midl/"
cp -L "$PB/XPSP1/public/sdk/lib/$TA/stdole2.tlb" "$N/tlb/"
{ echo "taken  $(date -u +%Y-%m-%dT%H:%MZ)"; echo "from   $HT (XPMIDL, MIDLC, MIDLCPP), $PB/XPSP1/public/sdk/lib/$TA (stdole2.tlb)"
  echo "port   $(git -C "$R" rev-parse --short HEAD 2>/dev/null) (repository this script ran from: host.sh, midl/midlcpp)"; } > "$N/MIDL"
rm -rf "${D:?}.old"; [ ! -d "$D" ] || mv "$D" "$D.old"; mv "$N" "$D"; rm -rf "${D:?}.old"
echo ">> XP MIDL at $D"
