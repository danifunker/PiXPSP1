#!/bin/bash
# keys.sh WAIT1 WAIT2 OUT.png KEY...: run the kernel test's QEMU again (qemu.cmd), wait WAIT1 seconds, press the
# keys (names of the monitor's sendkey: u s e r ret, shift-u, ctrl-alt-delete; "sleep:N" waits N seconds, "shot:FILE.png" takes a
# picture in between), wait WAIT2 seconds, take a picture of the screen, stop it
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../../common.sh"
T=$PIXP_BUILD/tmp/a64krn; rm -f $T/mon.sock $T/shot.ppm
w1=$1; w2=$2; out=$3; shift 3
bash $T/qemu.cmd > $T/qemu.out 2>&1 &
Q=$!; echo $Q > $T/qemu.pid
sleep $w1
perl -MIO::Socket::UNIX -e '
my ($sock, $ppm, $w2, @k) = @ARGV; my $s = IO::Socket::UNIX->new(Peer => $sock) or die "no monitor";
for my $k (@k) {
  if ($k =~ /^sleep:(\d+)$/) { sleep $1 }
  elsif ($k =~ /^shot:(.+)$/) { print $s "screendump $ppm.mid\n"; sleep 3; system("pnmtopng $ppm.mid > $1 2> /dev/null") }
  else { print $s "sendkey $k\n"; select(undef, undef, undef, 0.4) } }
sleep $w2; print $s "screendump $ppm\n"; sleep 3; print $s "quit\n"; sleep 1' $T/mon.sock $T/shot.ppm $w2 "$@" > /dev/null 2>&1
kill $Q 2> /dev/null; wait $Q 2> /dev/null
[ -f $T/shot.ppm ] && pnmtopng $T/shot.ppm > "$out" 2> /dev/null && ls -la "$out"
