# env.sh: the names of one emulated machine, by its slot VM (1 to 4; default 1). Sourced by the scripts here.
#   slots 1 and 2: the disk on the SSD (pixp-build/xp-inst.img, xp-inst2.img)
#   slots 3 and 4: the disk in $PIXP_VM (a second, larger place for disk images; default $PIXP_BUILD/vm)
# Slot 1 has plain names (mon.sock, my-qemu.pid, gdb 1235, VNC :1), the others carry their number.
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../../common.sh"
P=$PIXP_BUILD
VM=${VM:-1}
case $VM in 1|2|3|4) ;; *) echo "vm: VM=$VM: a slot is 1, 2, 3 or 4" >&2; exit 2 ;; esac
sfx=$VM; [ "$VM" = 1 ] && sfx=
case $VM in 1|2) IMG=$P/xp-inst$sfx.img ;; *) IMG=${PIXP_VM:-$PIXP_BUILD/vm}/xp-inst$VM.img ;; esac
MON=$P/mon$sfx.sock; PIDF=$P/my-qemu$sfx.pid; SER=$P/xpser$sfx.log
GDBP=$((1234 + VM)); VNCN=$VM
SHOTS=$P/shots; mkdir -p $SHOTS
QEMUBIN=$P/qemu-slirp/build/qemu-system-aarch64
VMD=$PIXP_SCRIPTS/hardware/arm32
mon() { (echo "$1"; sleep ${2:-0.3}) | socat - UNIX-CONNECT:$MON > /dev/null 2>&1; }
