#!/bin/bash
# pitest.sh MACHINE SECONDS [STEP...]: start the Pi rig (tools/pi4/run.sh) on MACHINE once an emulator slot
# is free (at most two run on this host), wait for the desktop (the green of the Start button), then do the
# STEPs: "run:COMMAND" (through the Run dialog), "sleep:N", "shot:FILE.png", "cpu" (host CPU of the
# emulator over 10 s), "off" (shut Windows down and wait for the emulator to end).
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../../common.sh"
R=$PIXP_REPO; T=$PIXP_BUILD/tmp/pi4; K="perl $PIXP_SCRIPTS/runtime/ktype.pl"
m=$1; n=$2; shift 2
mon() { perl -MIO::Socket::UNIX -e 'my $s = IO::Socket::UNIX->new(Peer => shift) or die "no monitor\n"; for (@ARGV) { print $s "sendkey $_\n"; select(undef, undef, undef, 0.4) } sleep 1' $T/mon.sock "$@"; }
desk() { python3 -c '
import sys
from PIL import Image
i = Image.open(sys.argv[1]).convert("RGB"); w, h = i.size
r, g, b = i.getpixel((30, h - 12))
R, G, B = i.getpixel((300, h - 12))
# (the green of the themed Start button, or the grey taskbar of the classic look)
sys.exit(0 if (g > 110 and g > r + 40 and g > b + 40) or (abs(R - 236) < 14 and abs(G - 233) < 14 and abs(B - 216) < 14) else 1)' $1; }
i=0; until [ "$(pgrep -c qemu-system)" -lt 2 ]; do sleep 10; i=$((i+1)); [ $i -gt 90 ] && { echo "pitest: no emulator slot in 15 minutes"; exit 2; }; done
cd $R; (PI4_MACHINE=$m setsid bash tools/pi4/run.sh $n -device usb-kbd ${PT_ARGS:-} > $T/run.out 2>&1 &)
sleep 1; [ -n "${PT_MON0:-}" ] && perl -MIO::Socket::UNIX -e 'my $s = IO::Socket::UNIX->new(Peer => shift) or die "no monitor\n"; print $s "$ARGV[0]\n"; sleep 1' $T/mon.sock "$PT_MON0"
sleep 4; [ -n "${PT_EARLY:-}" ] && bash tools/pi4/shot.sh $PT_EARLY > /dev/null 2>&1; sleep 10; [ -S $T/mon.sock ] || { echo "pitest: the emulator did not start: $(cat $T/run.out | head -2)"; exit 2; }
p=$(cat $T/qemu.pid); t0=$(date +%s)
until bash tools/pi4/shot.sh $T/pt.png > /dev/null 2>&1 && desk $T/pt.png; do
  sleep 10; kill -0 $p 2>/dev/null || { echo "pitest: the emulator ended before the desktop"; exit 3; }
  [ $(( $(date +%s) - t0 )) -gt 700 ] && { echo "pitest: no desktop in 700 s"; cp $T/pt.png $T/pt-nodesk.png; kill $p; exit 3; }
done
echo "desktop after $(( $(date +%s) - t0 )) s"; sleep 25
for s; do case $s in
  run:*) mon meta_l-r; sleep 4; mon $($K "${s#run:}") ret ;;
  sleep:*) sleep ${s#sleep:} ;;
  shot:*) bash tools/pi4/shot.sh ${s#shot:} > /dev/null ;;
  mon:*) perl -MIO::Socket::UNIX -e 'my $s = IO::Socket::UNIX->new(Peer => shift) or die "no monitor\n"; print $s "$ARGV[0]\n"; sleep 1' $T/mon.sock "${s#mon:}" ;;
  cpu) top -b -d 10 -n 2 -p $p | awk -v p=$p '$1 == p { c = $9 } END { print "host cpu " c }' ;;
  off) mon meta_l-r; sleep 4; mon $($K 'shutdown -s -t 0') ret; i=0; while kill -0 $p 2>/dev/null && [ $i -lt 100 ]; do sleep 2; i=$((i+1)); done; kill $p 2>/dev/null ;;
esac; done
kill -0 $p 2>/dev/null && echo "pitest: emulator $p still runs"
exit 0
