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
# hives N: the state of every registry hive on the Windows partition while the emulator is stopped between phases
# (sequence numbers of the header: different = the hive was left mid-write and will be recovered from its .LOG at
# the next boot, "Windows - Registry Recovery"; card 26 and card 29 showed that notice after GUI setup, card 28 not;
# a plain restart and a restart right after 450 registry writes left every hive clean, 2026-12-18). Kept in
# tmp/pi4/hives-phN.txt; a line on the output for each dirty hive.
hives() {
  local n=$1 f o; : > $T/hives-ph$n.txt
  for f in WINDOWS/system32/config/system WINDOWS/system32/config/software WINDOWS/system32/config/SAM \
           WINDOWS/system32/config/SECURITY WINDOWS/system32/config/default WINDOWS/system32/config/userdiff \
           "Documents and Settings/Default User/NTUSER.DAT" "Documents and Settings/Administrator/NTUSER.DAT"; do
    o=$T/hive.tmp; rm -f $o; rb-cli get "$T/sd.img@${PI4_WINPART:-3}" "/$f" $o > /dev/null 2>&1 || { echo "$f absent" >> $T/hives-ph$n.txt; continue; }
    python3 -c '
import struct, sys
b = open(sys.argv[1], "rb").read(512)
if b[:4] != b"regf": print(sys.argv[2], "not a hive"); sys.exit()
s1, s2 = struct.unpack_from("<II", b, 4)
print(sys.argv[2], "seq", s1, s2, "DIRTY" if s1 != s2 else "clean")' $o "$f" >> $T/hives-ph$n.txt
    # (PIINST_KEEP=1: the software hive of each phase kept as tmp/pi4/software-phN, to follow a key through setup:
    # the x86 registrations of the 32-bit view were gone at the desktop of card 31, 2026-12-19)
    case $f in */software) [ "${PIINST_KEEP:-0}" = 1 ] && cp $o $T/software-ph$n ;; esac
  done
  rm -f $T/hive.tmp; grep DIRTY $T/hives-ph$n.txt | sed "s/^/piinst: after phase $n: /"
}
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
  hives $ph
  [ $(( $(date +%s) - t0 )) -lt 40 ] && { echo "piinst: a phase of under 40 s: stopped"; exit 3; }
done
echo "piinst: no desktop in five phases"; exit 3
