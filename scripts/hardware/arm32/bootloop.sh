#!/bin/bash
# bootloop.sh TAG N: boots the installation of this slot N times; each time the exceptions and the ends of the
# processes of the logon are logged (exlog.py, scratch/TAG-NN.gdb.log), the desktop waited for, and the start
# called GOOD (the taskbar is there: the green of the Start button) or BAD (kept: shots/TAG-NN-bad.png, the log,
# the threads of Explorer). A good start is shut down through Windows; a bad one is stopped. One line each in
# scratch/TAG.log. For the starts that go wrong now and then (Explorer gone after the logon, 2026-11-27).
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../../common.sh"
. "$(dirname "$0")/env.sh"
tag=$1; n=${2:-10}; L=$PIXP_LOGS/arm32; mkdir -p $L; M=$P/work/RASPI/obj/xp/kernel/mp/ntkrnlmp.map
a() { awk -v s="$1" '$2==s{print $3; exit}' $M; }
green() { mon "screendump $SHOTS/bl$VM.ppm" 0.5; sleep 0.5; perl -e 'open F,"<:raw",$ARGV[0] or exit 1; local $/; $d=<F>; $d=~s/^P6\s+(\d+)\s+(\d+)\s+255\s//s or exit 1; $w=$1; ($n,$g)=(0,0); for $y (746..764) { for ($x=12;$x<90;$x+=3) { ($p,$q,$s)=unpack "C3", substr $d,($y*$w+$x)*3,3; $n++; $g++ if $q>$p+25&&$q>$s+25 } } exit($g*100/$n >= 40 ? 0 : 1)' $SHOTS/bl$VM.ppm; r=$?; rm -f $SHOTS/bl$VM.ppm; return $r; }
for i in $(seq 1 $n); do k=$(printf %02d $i); G=$L/$tag-$k.gdb.log
  bash $VMD/boot.sh || exit 1; t0=$(date +%s)
  (timeout -s INT 1500 gdb-multiarch -batch -ex "set architecture arm" -ex "set pagination off" -ex "target remote 127.0.0.1:$GDBP" -ex "set \$kde = 0x$(a KiDispatchException)" -ex "set \$ntp = 0x$(a NtTerminateProcess)" -ex "set \$kbc = 0x$(a KeBugCheckEx)" -ex "source $VMD/exlog.py" -ex continue > $G 2>&1 &)
  if bash $VMD/desktop.sh $tag-$k ${DESK:-1500} > /dev/null 2>&1; then d=$(( $(date +%s) - t0 )); sleep 100
    if green; then r=GOOD; else sleep 60; if green; then r=GOOD; else r=BAD; fi; fi
  else d=-; r=NODESKTOP; fi
  x=$(grep -c "EXCEPTION in Expl" $G); tm=$(grep "TERMINATE by" $G | grep -iv "by cmd\|by wmi" | tail -3 | cut -c10-80 | tr '\n' ';')
  echo "$(date +%H:%M:%S) vm$VM $tag $k: $r, the desktop after $d s; $x exceptions of Explorer; $tm" >> $L/$tag.log
  ps -eo pid,args | awk -v p="127.0.0.1:$GDBP" '$2=="gdb-multiarch" && index($0,p){print $1}' | while read g; do kill -INT $g; done; sleep 3
  # (the logger gone before anything else talks to the machine: one connection at a time)
  for w in 1 2 3 4 5 6 7 8 9 10; do ps -eo args | grep -q "^gdb-multiarch .*127.0.0.1:$GDBP" || break; sleep 2; done
  if [ $r = GOOD ]; then BOOT=0 bash $VMD/cmds.sh $tag-$k-shut > /dev/null 2>&1 || bash $VMD/kill.sh
  else bash $VMD/shot.sh $tag-$k-bad > /dev/null
    # what stands still: the threads of the processes of the logon and the services, and where the processors are
    bash $VMD/threads.sh winlogon logonui userinit explorer services lsass svchost csrss spoolsv > $L/$tag-$k.threads 2>&1
    for s in 1 2 3 4 5 6 7 8; do timeout 20 gdb-multiarch -batch -ex "set architecture arm" -ex "target remote 127.0.0.1:$GDBP" -ex "source $P/scratch/kpc.py" -ex detach 2>&1 | grep "^S "; sleep 2; done > $L/$tag-$k.cpus
    cp $SER $L/$tag-$k.serial 2>/dev/null
    if [ "${HOLD:-0}" = 1 ]; then echo "$(date +%H:%M:%S) vm$VM $tag $k: left running for a look (HOLD=1)" >> $L/$tag.log; exit 2; fi
    bash $VMD/kill.sh; fi
done
echo "$(date +%H:%M:%S) vm$VM $tag: done" >> $L/$tag.log
