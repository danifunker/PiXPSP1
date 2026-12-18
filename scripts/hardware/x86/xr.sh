#!/bin/bash
# xr.sh start | shot OUT.png | key KEY... | stop: the x86 XP machine with Microsoft's own Remote Desktop
# client (BigDisk/pixp-vm/xp-x86), driven as trun.sh drives the ARM64 guest. The ARM64 guest's Remote
# Desktop is at 10.0.2.2:13389 from inside it.
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../../common.sh"
V=${PIXP_VM:-$PIXP_BUILD/vm}/xp-x86; QEMU=${QEMU_I386:-qemu-system-i386}
T=$PIXP_BUILD/tmp/xpx86; mkdir -p $T
mon() { perl -MIO::Socket::UNIX -e 'my $s = IO::Socket::UNIX->new(Peer => shift) or die "no monitor\n"; for (@ARGV) { if (/^sleep:(\d+)$/) { sleep $1 } else { print $s "$_\n"; select(undef, undef, undef, 0.15) } } sleep 1' $T/mon.sock "$@"; }
case $1 in
start) shift; rm -f $T/mon.sock
    setsid $QEMU -enable-kvm -cpu host -m 512 -M pc -rtc base=localtime \
        -drive file=$V/disk.qcow2,if=ide,format=qcow2 -drive file=$PIXP_BUILD/xp-cd.iso,media=cdrom,readonly=on \
        -drive file=$V/floppy.img,if=floppy,format=raw -boot order=cd \
        -vga cirrus -netdev user,id=n0 -device rtl8139,netdev=n0 -usb -device usb-tablet \
        -display none -monitor unix:$T/mon.sock,server,nowait "$@" > $T/qemu.out 2>&1 < /dev/null &
    echo $! > $T/qemu.pid; sleep 2; echo "started $(cat $T/qemu.pid)" ;;
shot) rm -f $T/shot.ppm; mon "screendump $T/shot.ppm" sleep:2 > /dev/null 2>&1; pnmtopng $T/shot.ppm > "$2" 2> /dev/null && ls -la "$2" | awk '{print $5, $9}' ;;
key) shift; a=(); for k in "$@"; do case $k in sleep:*) a+=("$k") ;; *) a+=("sendkey $k") ;; esac; done; mon "${a[@]}" > /dev/null 2>&1 ;;
mon) shift; mon "$@" ;;
stop) mon quit > /dev/null 2>&1; p=$(cat $T/qemu.pid 2>/dev/null); [ -n "$p" ] && kill -- -$p 2>/dev/null; [ -n "$p" ] && kill $p 2>/dev/null; echo stopped ;;
esac
