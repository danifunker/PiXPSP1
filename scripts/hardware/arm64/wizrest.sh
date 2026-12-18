#!/bin/bash
# wizrest.sh [SECONDS]: after wiz64.sh, press Enter on each wizard page of ARM64 GUI setup that stays unchanged
# for a minute (a page waiting for Next), until the emulator is gone or the time is up. Keeps the last picture
# of each page it answered in tmp/a64krn/out/rest-N.png.
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../../common.sh"
Q=$PIXP_SCRIPTS/hardware/arm64/qrun.sh; T=$PIXP_BUILD/tmp/a64krn; O=$T/out
face() { pngtopnm $O/r.png 2>/dev/null | ppmhist -noheader 2>/dev/null | awk '($1==236&&$2==233&&$3==216)||($1==212&&$2==208&&$3==200){s+=$NF} END{print s+0}'; }
end=$(( $(date +%s) + ${1:-5400} )); last=; same=0; n=0
while [ $(date +%s) -lt $end ]; do
  sleep 20; kill -0 $(cat $T/qemu.pid) 2>/dev/null || { echo "qemu gone"; break; }
  bash $Q shot $O/r.png > /dev/null 2>&1; h=$(md5sum < $O/r.png | cut -c1-32)
  if [ "$h" = "$last" ]; then same=$((same+1)); else same=0; last=$h; fi
  if [ $same -ge 3 ] && [ "$(face)" -gt 60000 ]; then n=$((n+1)); cp $O/r.png $O/rest-$n.png; echo "page $n answered at $(date +%H:%M:%S)"; bash $Q key ret; same=0; last=; fi
done
echo "ended $(date +%H:%M:%S), $n pages"
