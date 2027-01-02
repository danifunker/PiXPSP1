#!/bin/bash
# The link option objects of the C run-time (setargv.obj, binmode.obj, commode.obj, newmode.obj, noarg.obj,
# noenv.obj, smalheap.obj, wsetargv.obj) where a sources file names them, in the library directory: the
# makefile.inc of base\crts\crtw32\linkopts copies each object of the directory to the SDK's library
# directory by an inference rule, which make-xplib.sh does not run; it makes linkopts.lib of them. They are
# taken out of that library here (the build of ARM64, whose run-time is XP's; the 32-bit port has those of
# NT 4.0). After: make-xplib.sh base/crts/crtw32/linkopts
#
# Usage:  build/make-xplinkopts.sh        -> obj/xp/lib/NAME.obj
set -euo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
W="$(cd ../.. && pwd)"
L=$W/RASPI/obj/xp/lib/base/crts/crtw32/linkopts/linkopts.lib
[ -f "$L" ] || { echo "make-xplinkopts: no $L (make-xplib.sh base/crts/crtw32/linkopts first)"; exit 1; }
AR=$(command -v llvm-ar || command -v llvm-ar-18 || true); [ -n "$AR" ] || { echo "make-xplinkopts: no llvm-ar on this host"; exit 1; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
(cd $T && $AR x "$L")
# (the members carry the path they were compiled at, with backslashes: the last part is the name)
for f in $T/*; do n=$(basename "$f" | tr '\\' '/'); n=${n##*/}; case $n in *.obj) [ "$f" = "$T/$n" ] || mv "$f" "$T/$n" ;; esac; done
docker run --rm -v "$W":/work -v $T:/in:ro --entrypoint bash tenox7/msvc-arm32 -c "cp /in/*.obj /work/RASPI/obj/xp/lib/"
echo "   wrote obj/xp/lib: $(cd $T && ls *.obj | tr '\n' ' ')"
