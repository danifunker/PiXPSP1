#!/bin/bash
# trun.sh start | shot OUT.png | key KEY... | stop: the text setup test's QEMU (tmp/a64txt/qemu.cmd), as qrun.sh
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../../common.sh"
T=$PIXP_BUILD/tmp/a64txt
mon() { perl -MIO::Socket::UNIX -e 'my $s = IO::Socket::UNIX->new(Peer => shift) or die "no monitor\n"; for (@ARGV) { if (/^sleep:(\d+)$/) { sleep $1 } else { print $s "$_\n"; select(undef, undef, undef, 0.4) } } sleep 1' $T/mon.sock "$@"; }
case $1 in
start) shift; rm -f $T/mon.sock $T/ser.log; setsid bash $T/qemu.cmd "$@" > $T/qemu.out 2>&1 < /dev/null & echo $! > $T/qemu.pid; sleep 2; echo "started $(cat $T/qemu.pid)" ;;
shot) rm -f $T/shot.ppm; mon "screendump $T/shot.ppm" sleep:2 > /dev/null 2>&1; pnmtopng $T/shot.ppm > "$2" 2> /dev/null && ls -la "$2" | awk '{print $5, $9}' ;;
key) shift; a=(); for k in "$@"; do case $k in sleep:*) a+=("$k") ;; *) a+=("sendkey $k") ;; esac; done; mon "${a[@]}" > /dev/null 2>&1 ;;
stop) mon quit > /dev/null 2>&1; p=$(cat $T/qemu.pid 2>/dev/null); [ -n "$p" ] && kill -- -$p 2>/dev/null; [ -n "$p" ] && kill $p 2>/dev/null; echo stopped ;;
esac
