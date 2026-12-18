#!/bin/bash
# pihang.sh MACHINE SECONDS [N]: run the Pi rig for SECONDS, then stop it N times (default 6), a second apart, and
# show where each processor is (the kernel's names by its map), and the return addresses on its stack.
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../../common.sh"
R=$PIXP_REPO/tools/pi4; T=$PIXP_BUILD/tmp/pi4; S=$PIXP_SCRIPTS/debug
M=${KBRK_MAP:-$PIXP_BUILD/work64/RASPI/obj/xp/kernel/mp/ntkrnlmp.map}; P=12477; m=$1; n=$2; k=${3:-6}
i=0; until [ "$(pgrep -c qemu-system)" -lt 2 ]; do sleep 10; i=$((i+1)); [ $i -gt 90 ] && { echo "no emulator slot"; exit 2; }; done
(PI4_MACHINE=$m setsid bash $R/run.sh $((n + 120)) -device usb-kbd -gdb tcp:127.0.0.1:$P > /dev/null 2>&1 &)
sleep $n; bash $R/shot.sh $T/hang.png > /dev/null 2>&1
G="gdb-multiarch -q -batch -ex 'set pagination off' -ex 'set architecture aarch64' -ex 'target remote 127.0.0.1:$P'"
: > $T/hang.out
for j in $(seq $k); do
  eval timeout 40 $G -ex "'info registers VBAR_EL1'" -ex "'thread apply all info registers pc x30 sp'" -ex "'thread apply all x/24gx \$sp'" 2>&1 | grep -v "^warning\|^Reading\|determining\|The target arch" >> $T/hang.out
  echo "== sample $j" >> $T/hang.out; sleep 1
done
kill $(cat $T/qemu.pid) 2>/dev/null
V=$(awk '/^VBAR_EL1/ {print $2; exit}' $T/hang.out); echo "vectors $V"
grep -E "^(pc|x30) " $T/hang.out | awk '{print $2}' | sort | uniq -c | sort -rn | head -30 > $T/hang.pcs
perl $S/ksym.pl $M KiArm64VectorTable $V $(awk '{print $2}' $T/hang.pcs | tr '\n' ' ') 2>/dev/null | paste - <(awk '{print $1}' $T/hang.pcs) | head -30
