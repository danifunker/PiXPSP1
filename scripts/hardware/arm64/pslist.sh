#!/bin/bash
# pslist.sh WAIT1 WAIT2 GDBFILE KEY...: the kernel test's QEMU run freely WAIT1 seconds, the keys sent (as keys.sh), WAIT2 seconds
# more, then gdb attached with GDBFILE (tmp/a64krn/pl.gdb lists the processes); a picture is in tmp/a64krn/ps.png
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../../common.sh"
T=$PIXP_BUILD/tmp/a64krn; P=${KGDB_PORT:-12451}; rm -f $T/mon.sock
w1=$1; w2=$2; g=$3; shift 3
bash $T/qemu.cmd -gdb tcp:127.0.0.1:$P > $T/qemu.out 2>&1 &
Q=$!; echo $Q > $T/qemu.pid
sleep $w1
perl -MIO::Socket::UNIX -e 'my ($sock, $ppm, $w2, @k) = @ARGV; my $s = IO::Socket::UNIX->new(Peer => $sock) or die "no monitor";
for my $k (@k) { if ($k =~ /^sleep:(\d+)$/) { sleep $1 } else { print $s "sendkey $k\n"; select(undef, undef, undef, 0.4) } }
sleep $w2; print $s "screendump $ppm\n"; sleep 3' $T/mon.sock $T/ps.ppm $w2 "$@" > /dev/null 2>&1
pnmtopng $T/ps.ppm > $T/ps.png 2> /dev/null
timeout 100 gdb-multiarch -q -batch -ex "set pagination off" -ex "set architecture aarch64" -ex "target remote 127.0.0.1:$P" -x "$g" 2>&1 | grep -v "^warning\|^Reading\|^\[Inferior\|determining exec\|The target arch" | tail -${KGDB_LINES:-80}
kill $Q 2> /dev/null; wait $Q 2> /dev/null
