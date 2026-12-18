#!/bin/bash
# depcheck.sh DISKLIST IMAGE...: the DLLs an image imports (delay-loaded ones too), followed through what they
# import in turn, that are not in DISKLIST (the lower-case names of system32 of a test disk); and the names an
# image imports from a DLL of the build that that DLL does not export.
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../common.sh"
O=$PIXP_BUILD/work64/RASPI/obj/xp/image; L=$1; shift; declare -A seen
walk() { local m=$1 f d; f=$(ls $O | grep -ixF "$m" | head -1); [ -n "$f" ] || return
  for d in $(llvm-readobj-18 --coff-imports $O/$f 2>/dev/null | grep "^ *Name:" | awk '{print tolower($2)}' | sort -u); do
    [ -n "${seen[$d]}" ] && continue; seen[$d]=1
    grep -qx "$d" $L || echo "$m -> $d: not on the disk$(ls $O | grep -qixF "$d" && echo " (built: $(ls $O | grep -ixF "${d%.*}.unresolved" | head -1 | xargs -I{} sh -c "wc -l < $O/{}" 2>/dev/null) unresolved)")"
    walk $d
  done; }
for m; do walk $m; done
