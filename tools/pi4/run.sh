#!/bin/bash
# run.sh SECONDS [qemu args]: the ARM64 firmware (obj/arcfw64.bin) in QEMU raspi4b with the card of mkcard.sh
# (tmp/pi4/sd.img); the serial port in tmp/pi4/ser.log, the monitor on tmp/pi4/mon.sock; stopped after SECONDS.
. "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/../../build/local.conf"
T=$PIXP_BUILD/tmp/pi4; n=$1; shift
[ "$(pgrep -c qemu-system)" -ge 2 ] && { echo "two emulators already run"; exit 1; }
rm -f $T/ser.log $T/mon.sock
# the card on the EMMC, where QEMU puts it, or with PI4_EMMC2=1 on the EMMC2, where a Pi 4 board has it
CARD="-drive if=sd,format=raw,file=$T/sd.img"
[ "${PI4_EMMC2:-0}" = 1 ] && CARD="-drive if=none,id=card0,format=raw,file=$T/sd.img -device sd-card,drive=card0,bus=/generic-sdhci/sd-bus"
# the project's own QEMU where it is built (build/qemu/README: it has the PCI Express bridge of the board and a USB 3
# host behind it, bus vl805.0), else the system's; PI4_QEMU names another
QEMU=${PI4_QEMU:-$PIXP_BUILD/qemu-slirp/build/qemu-system-aarch64}
[ -x "$QEMU" ] && QEMU="$QEMU -L /usr/local/share/qemu" || QEMU=qemu-system-aarch64
$QEMU -M ${PI4_MACHINE:-raspi4b} -kernel $PIXP_BUILD/work64/RASPI/obj/arcfw64.bin \
  $CARD -serial file:$T/ser.log -display none \
  -monitor unix:$T/mon.sock,server,nowait -no-reboot "$@" > $T/qemu.out 2>&1 &
p=$!; echo $p > $T/qemu.pid
for i in $(seq $n); do sleep 1; kill -0 $p 2>/dev/null || break; done
kill $p 2>/dev/null; wait $p 2>/dev/null
