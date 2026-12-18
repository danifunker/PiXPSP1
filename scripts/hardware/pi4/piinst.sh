#!/bin/bash
# piinst.sh MACHINE: install from the card image tmp/pi4/sd.img in the Pi rig: the emulator is started again after
# each restart of setup (it ends at one, -no-reboot) until the desktop shows; a picture of the screen every half
# minute in tmp/pi4/inst.png, the phases and their times on the output.
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../../common.sh"
R=$PIXP_REPO; T=$PIXP_BUILD/tmp/pi4; m=$1
desk() { python3 -c '
import sys
from PIL import Image
i = Image.open(sys.argv[1]).convert("RGB"); w, h = i.size
r, g, b = i.getpixel((30, h - 12))
sys.exit(0 if g > 110 and g > r + 40 and g > b + 40 else 1)' $1; }
cd $R; t00=$(date +%s)
for ph in 1 2 3 4 5; do
  i=0; until [ "$(pgrep -c qemu-system)" -lt 2 ]; do sleep 10; i=$((i+1)); [ $i -gt 180 ] && { echo "piinst: no emulator slot in 30 minutes"; exit 2; }; done
  (PI4_MACHINE=$m setsid bash tools/pi4/run.sh 9000 -device usb-kbd ${PT_ARGS:-} > $T/run.out 2>&1 &)
  sleep 12; [ -S $T/mon.sock ] || { echo "piinst: the emulator did not start: $(head -2 $T/run.out)"; exit 2; }
  p=$(cat $T/qemu.pid); t0=$(date +%s)
  while kill -0 $p 2>/dev/null; do
    sleep 30
    bash tools/pi4/shot.sh $T/inst.png > /dev/null 2>&1 && cp $T/inst.png $T/inst-ph$ph.png
    if desk $T/inst.png 2>/dev/null; then echo "phase $ph: desktop after $(( $(date +%s) - t0 )) s, $(( $(date +%s) - t00 )) s in all"; echo $p > $T/inst.desktop; exit 0; fi
  done
  echo "phase $ph ended after $(( $(date +%s) - t0 )) s ($(( $(date +%s) - t00 )) s in all)"
  [ $(( $(date +%s) - t0 )) -lt 40 ] && { echo "piinst: a phase of under 40 s: stopped"; exit 3; }
done
echo "piinst: no desktop in five phases"; exit 3
