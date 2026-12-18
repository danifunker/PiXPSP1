#!/bin/bash
# sdtime.sh LOG: a shutdown of the running installation of this slot, timed: "shutdown -s -t 0" through the Run
# dialog, then every 3 seconds one line with the time, the mean colour of the screen (look.pl) and, for each
# processor, the process it runs and its pc; until the QEMU has gone (the machine turned itself off) or 240 s.
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../../common.sh"
. "$(dirname "$0")/env.sh"
log=$1; G=$PIXP_TMP/sd$VM.gdb
cat > $G <<G
set architecture arm
set pagination off
target remote 127.0.0.1:$GDBP
set \$n = 1
while \$n <= 4
  thread \$n
  set \$t = \$TPIDRURO_S
  if \$t > 0x80000000
    set \$p = *(unsigned*)(\$t+0x44)
    printf "S %s:%x:%x\n", (char*)(\$p+0x17c), \$pc, \$t
  end
  set \$n = \$n + 1
end
detach
quit
G
bash $VMD/keys.sh meta_l-r; sleep 4; bash $VMD/type.sh "shutdown -s -t 0"; bash $VMD/keys.sh delete ret
t0=$(date +%s); echo "$(date +%H:%M:%S) shutdown typed" > $log
while [ $(( $(date +%s) - t0 )) -lt 240 ] && kill -0 $(pgrep -P $(cat $PIDF) | head -1) 2>/dev/null; do
  mon "screendump $SHOTS/sd$VM.ppm" 0.4; c=$(perl $VMD/look.pl $SHOTS/sd$VM.ppm 2>/dev/null | cut -d' ' -f1-4)
  echo "$(( $(date +%s) - t0 )) [$c] $(timeout 12 gdb-multiarch -q -batch -x $G 2>&1 | grep '^S ' | awk '{print $2}' | tr '\n' ' ')" >> $log
  sleep 2
done
echo "$(( $(date +%s) - t0 )) gone" >> $log
