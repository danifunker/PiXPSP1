#!/bin/bash
# a32.sh start | shot OUT.png | key KEY... | stop: the installed 32-bit ARM system (pixp-build/xp-inst2.img) in QEMU
# raspi3b with a network (slirp), as a Remote Desktop client (its mstsc.exe) for the ARM64 guest: from inside
# it the host's 127.0.0.1:13389 is 10.0.2.2:13389. Monitor tmp/a32/mon.sock, pid tmp/a32/qemu.pid.
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../../common.sh"
P=$PIXP_BUILD; T=$P/tmp/a32; mkdir -p $T
mon() { perl -MIO::Socket::UNIX -e 'my $s = IO::Socket::UNIX->new(Peer => shift) or die "no monitor\n"; for (@ARGV) { if (/^sleep:(\d+)$/) { sleep $1 } else { print $s "$_\n"; select(undef, undef, undef, 0.4) } } sleep 1' $T/mon.sock "$@"; }
case $1 in
start) [ "$(pgrep -c qemu-system)" -ge 2 ] && { echo "two emulators already run"; exit 1; }
  rm -f $T/mon.sock $T/ser.log
  setsid $P/qemu-slirp/build/qemu-system-aarch64 -L /usr/local/share/qemu -cpu cortex-a53,aarch64=off -M raspi3b -m 1G \
    -kernel $P/work/RASPI/obj/arcfw.elf -drive if=sd,format=raw,file=$P/xp-inst2.img -serial file:$T/ser.log \
    -monitor unix:$T/mon.sock,server,nowait -display none -global bcm2835-fb.xres=1024 -global bcm2835-fb.yres=768 \
    -device usb-kbd -device usb-mouse -netdev user,id=n0,hostfwd=tcp:127.0.0.1:13390-:3389 -device usb-net,netdev=n0 > $T/qemu.out 2>&1 < /dev/null &
  echo $! > $T/qemu.pid; sleep 2; echo "started $(cat $T/qemu.pid)" ;;
shot) rm -f $T/shot.ppm; mon "screendump $T/shot.ppm" sleep:2 > /dev/null 2>&1; pnmtopng $T/shot.ppm > "$2" 2> /dev/null && ls -la "$2" | awk '{print $5, $9}' ;;
key) shift; a=(); for k in "$@"; do case $k in sleep:*) a+=("$k") ;; *) a+=("sendkey $k") ;; esac; done; mon "${a[@]}" > /dev/null 2>&1 ;;
stop) mon quit > /dev/null 2>&1; p=$(cat $T/qemu.pid 2>/dev/null); [ -n "$p" ] && kill -- -$p 2>/dev/null; [ -n "$p" ] && kill $p 2>/dev/null; echo stopped ;;
esac
