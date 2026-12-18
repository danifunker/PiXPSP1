#!/bin/bash
# wiz64.sh OUT.png: drive the ARM64 GUI setup that qrun.sh started through the first wizard pages (regional: Next;
# name "User": Next; computer name, blank password: Next), then watch until the next dialog, a blue screen or the
# end of the emulator, and leave a picture. Known boxes (sapi.dll, the printer installer) are answered on the way.
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../../common.sh"
Q=$PIXP_SCRIPTS/hardware/arm64/qrun.sh; T=$PIXP_BUILD/tmp/a64krn; S=$(dirname "$1"); out=$1
shot() { bash $Q shot $S/w.png > /dev/null 2>&1; }
face() { pngtopnm $S/w.png 2>/dev/null | ppmhist -noheader 2>/dev/null | awk '($1==236&&$2==233&&$3==216)||($1==212&&$2==208&&$3==200){s+=$NF} END{print s+0}'; }
blue() { pngtopnm $S/w.png 2>/dev/null | ppmhist -noheader 2>/dev/null | awk '($1==0&&$2==0&&($3==128||$3==129)){s+=$NF} END{print s+0}'; }
cropA() { pngtopnm $S/w.png 2>/dev/null | pnmcut -left 110 -top 115 -width 270 -height 40 2>/dev/null | md5sum | cut -c1-32; }
refA=${WIZ_SAPI:-}; stage=0; end=$(( $(date +%s) + ${WIZ_SECONDS:-3000} ))
while [ $(date +%s) -lt $end ]; do
  sleep 15; kill -0 $(cat $T/qemu.pid) 2>/dev/null || { echo "qemu gone"; break; }
  shot; n=$(face); b=$(blue)
  [ "$b" -gt 200000 ] && { echo "blue screen"; break; }
  [ "$n" -gt 20000 ] || continue
  if [ "$n" -lt 100000 ]; then                      # a message or Files Needed box
    if [ -n "$refA" ] && [ "$(cropA)" = "$refA" ]; then bash $Q key esc; sleep 3; continue; fi
    echo "box (face $n)"; break
  fi
  case $stage in                                     # a wizard page
    0) bash $Q key ret; stage=1; sleep 8 ;;
    1) bash $Q key shift-u s e r sleep:1 ret; stage=2; sleep 10 ;;
    2) bash $Q key ret; stage=3; sleep 5; [ -z "${WIZ_HOOK:-}" ] || { bash $WIZ_HOOK > $S/hook.out 2>&1 & }; sleep 15 ;;
    *) echo "wizard page after the first three"; break ;;
  esac
done
shot; cp $S/w.png "$out"; echo "stage $stage; elapsed $(ps -o etime= -p $(cat $T/qemu.pid) 2>/dev/null)"
