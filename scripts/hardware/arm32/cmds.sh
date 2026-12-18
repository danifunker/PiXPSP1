#!/bin/bash
# cmds.sh TAG "command[@seconds]"...: boots the installation of this slot (BOOT=0: it is running), waits for the
# desktop, runs each command in a prompt of its own, waits its seconds (default 40) and takes shots/TAG-N.png;
# then shuts Windows down and stops the QEMU (KEEP=1: leaves it running)
# Each command goes through the Run dialog as "cmd /k COMMAND" (Win+R). What went wrong before, 2026-11-27:
#  - typed into one prompt opened first, the keys went to the desktop whenever that window had lost the focus,
#    and opened the Recycle Bin;
#  - typed before the dialog was there (it can take half a minute on a busy machine), they went to the window
#    before it: the dialog is now waited for, seen by its grey face at the lower left of the screen;
#  - the dialog completes what is typed from its history, and Enter ran the completed line ("cmd" became the
#    "cmd /k tasklist /m" of the last time): Delete after the text removes the completion.
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../../common.sh"
. "$(dirname "$0")/env.sh"
tag=$1; shift
if [ "${BOOT:-1}" = 1 ]; then bash $VMD/boot.sh || exit 1; bash $VMD/desktop.sh $tag 1200 || exit 1; bash $VMD/watch.sh $tag-settle 150 > /dev/null; fi
dlg() { mon "screendump $SHOTS/cmds$VM.ppm" 0.5; sleep 0.5; perl -e 'open F,"<:raw",$ARGV[0] or exit 1; local $/; $d=<F>; $d=~s/^P6\s+(\d+)\s+(\d+)\s+255\s//s or exit 1; $w=$1; ($n,$g)=(0,0); for $y (590..700) { next if $y % 10; for ($x=14;$x<330;$x+=6) { ($p,$q,$s)=unpack "C3", substr $d,($y*$w+$x)*3,3; $n++; $g++ if abs($p-236)<10&&abs($q-233)<10&&abs($s-216)<10 } } exit($g*100/$n >= 45 ? 0 : 1)' $SHOTS/cmds$VM.ppm; }
run() {  # the Run dialog, seen to be there, then the line, Delete and Enter
  local try w
  for try in 1 2 3; do
    bash $VMD/keys.sh meta_l-r
    for w in $(seq 1 20); do sleep 3; if dlg; then sleep 2; bash $VMD/type.sh "$1"; bash $VMD/keys.sh delete; sleep 1; bash $VMD/keys.sh ret; rm -f $SHOTS/cmds$VM.ppm; return 0; fi; done
    bash $VMD/keys.sh esc; sleep 5
  done
  rm -f $SHOTS/cmds$VM.ppm; return 1
}
n=0
for c in "$@"; do n=$((n + 1)); w=40; case $c in *@[0-9]*) w=${c##*@}; c=${c%@*} ;; esac
  run "cmd /k $c" || { bash $VMD/shot.sh $tag-norun > /dev/null; echo "$(date +%H:%M:%S) vm$VM no Run dialog came up: shots/$tag-norun.png"; exit 1; }
  sleep $w; bash $VMD/shot.sh $tag-$n > /dev/null; echo "$(date +%H:%M:%S) vm$VM $n: $c"
done
[ "${KEEP:-0}" = 1 ] && exit 0
run "shutdown -s -t 0" || exit 1
for i in 1 2 3 4 5 6 7 8; do r=$(bash $VMD/watch.sh $tag-shut 30); case "$r" in *"-> "[0-9]" "[0-9]" "[0-9]" "*|*"-> 0 0 0"*) break ;; esac; done
sleep 12; bash $VMD/kill.sh; echo "$(date +%H:%M:%S) vm$VM stopped"
