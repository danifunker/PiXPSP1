#!/bin/bash
# iisrepro.sh [MINUTES]: on the Pi 4 rig (tmp/pi4/sd.img as it is, no install), add the IIS parts the user
# chose on the board (common files, FTP, the snap-in) with sysocmgr, a screenshot every 30 s with Task Manager
# open, then try cmd through the Run dialog and shut down. Log: $PIXP_BUILD/logs/iisrepro-run-DATE.log;
# screenshots: tmp/board22/shots.
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../common.sh"
R=$PIXP_REPO; T=$PIXP_BUILD/tmp/pi4; A=$PIXP_SCRIPTS
S=$PIXP_BUILD/tmp/board22/shots; mkdir -p $S $PIXP_BUILD/logs
L=$PIXP_BUILD/logs/iisrepro-run-$(date +%Y%m%d-%H%M).log; M=${1:-14}
say() { echo "$(date +%H:%M:%S) $*" | tee -a $L; }
mon() { perl -MIO::Socket::UNIX -e 'my $s = IO::Socket::UNIX->new(Peer => shift) or die "no monitor\n"; for (@ARGV) { print $s "sendkey $_\n"; select(undef, undef, undef, 0.12) } sleep 1' $T/mon.sock "$@"; }
run() { mon meta_l-r; sleep 4; mon $(perl $A/runtime/ktype.pl "$1") ret; }
say "start: image $(stat -c '%s bytes, %y' $T/sd.img), wait $M minutes for sysocmgr"
bash $A/hardware/pi4/pitest.sh raspi4b 3000 \
  'run:cmd /c (echo [Components]&echo iis_common=on&echo iis_ftp=on&echo iis_inetmgr=on)>d:\iis.txt' sleep:10 \
  'run:taskmgr' sleep:15 shot:$S/00-before.png 2>&1 | tee -a $L
p=$(cat $T/qemu.pid); kill -0 $p 2>/dev/null || { say "the emulator is not running: stop"; exit 1; }
say "emulator $p; starting sysocmgr"
run 'sysocmgr /i:d:\windows\system32\sysoc.inf /u:d:\iis.txt'
for i in $(seq 1 $((M * 2))); do
  sleep 30; kill -0 $p 2>/dev/null || { say "the emulator ended"; exit 1; }
  f=$S/$(printf %02d $i)-run.png; bash $R/tools/pi4/shot.sh $f > /dev/null 2>&1; say "shot $f"
done
say "trying cmd through the Run dialog"
run 'cmd'; sleep 20; bash $R/tools/pi4/shot.sh $S/90-cmd.png > /dev/null 2>&1; say "shot $S/90-cmd.png"
mon esc; sleep 2
say "shutting down"
run 'shutdown -s -t 0'; i=0; while kill -0 $p 2>/dev/null && [ $i -lt 90 ]; do sleep 2; i=$((i+1)); done
bash $R/tools/pi4/shot.sh $S/99-end.png > /dev/null 2>&1
kill -0 $p 2>/dev/null && { say "still running after 180 s: left running, pid $p"; exit 2; }
say "emulator ended"
