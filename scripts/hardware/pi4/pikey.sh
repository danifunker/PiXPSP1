#!/bin/bash
# pikey.sh KEY|sleep:N...: keys to the machine tools/pi4/run.sh started (through its monitor)
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../../common.sh"
T=$PIXP_BUILD/tmp/pi4
perl -MIO::Socket::UNIX -e 'my $s=IO::Socket::UNIX->new(Peer=>shift) or die "no monitor\n"; for (@ARGV) { if (/^sleep:(\d+)/) { sleep $1 } else { print $s "sendkey $_\n"; select(undef,undef,undef,0.4) } } sleep 1' $T/mon.sock "$@" > /dev/null
