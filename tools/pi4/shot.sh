#!/bin/bash
# shot.sh OUT.png: a picture of the screen of the machine run.sh started (through its monitor).
. "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/../../build/local.conf"
T=$PIXP_BUILD/tmp/pi4
perl -MIO::Socket::UNIX -e 'my $s = IO::Socket::UNIX->new(Peer => shift) or die "no monitor\n"; print $s "screendump $ARGV[0]\n"; sleep 2' $T/mon.sock $T/shot.ppm > /dev/null || exit 1
pnmtopng $T/shot.ppm > "$1" 2> /dev/null && ls -la "$1" | awk '{print $5, $9}'
