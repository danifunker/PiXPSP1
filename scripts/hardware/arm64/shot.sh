#!/bin/bash
# shot.sh SECONDS OUT.png: run the kernel test's QEMU again (qemu.cmd), wait, take a picture of the screen, stop it
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../../common.sh"
T=$PIXP_BUILD/tmp/a64krn; rm -f $T/mon.sock $T/shot.ppm
bash $T/qemu.cmd > $T/qemu.out 2>&1 &
Q=$!; echo $Q > $T/qemu.pid
sleep ${1:-80}
perl -MIO::Socket::UNIX -e '$s = IO::Socket::UNIX->new(Peer => $ARGV[0]) or die "no monitor"; print $s "screendump $ARGV[1]\n"; sleep 3; print $s "info status\n"; sleep 1; while (defined(my $l = <$s>)) { print $l; last if $l =~ /status/i && $l =~ /VM/ } print $s "quit\n"; sleep 1' $T/mon.sock $T/shot.ppm 2>&1 | tail -3
kill $Q 2> /dev/null; wait $Q 2> /dev/null
[ -f $T/shot.ppm ] && pnmtopng $T/shot.ppm > "$2" 2> /dev/null && ls -la "$2"
