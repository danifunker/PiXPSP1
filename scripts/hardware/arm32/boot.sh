#!/bin/bash
# boot.sh: start the QEMU of this slot on its disk as it is (a setup card copied there, or an installation);
# returns when its monitor is there. T: seconds until it is stopped (default 8 hours: run 44 was stopped by the 3 hours of before in the middle of a test, 2026-11-27).
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../../common.sh"
. "$(dirname "$0")/env.sh"
[ -f "$IMG" ] || { echo "vm$VM: no disk $IMG"; exit 1; }
bash $VMD/kill.sh; sleep 1; rm -f $MON $SER
(setsid timeout ${T:-28800} $QEMUBIN -L /usr/local/share/qemu -cpu cortex-a53,aarch64=off -M ${MACHINE:-raspi3b} -m ${MEM:-1G} -kernel $P/work/RASPI/obj/arcfw.elf \
  -drive if=sd,format=raw,file=$IMG -serial file:$SER \
  -monitor unix:$MON,server,nowait -display none -vnc 127.0.0.1:$VNCN \
  -global bcm2835-fb.xres=1024 -global bcm2835-fb.yres=768 -gdb tcp:127.0.0.1:$GDBP -device usb-kbd -device usb-mouse \
  ${QNET--netdev user,id=n0 -device usb-net,netdev=n0} > /dev/null 2>&1 < /dev/null & echo $! > $PIDF)
for i in $(seq 1 100); do [ -S $MON ] && exit 0; sleep 0.2; done
echo "vm$VM: no monitor"; exit 1
