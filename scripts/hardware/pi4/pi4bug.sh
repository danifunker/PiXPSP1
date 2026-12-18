#!/bin/bash
# pi4bug.sh [SECONDS]: run the Pi 4 test (tools/pi4/run.sh) under gdb up to the kernel's bug check and show its
# arguments and the return addresses on its stack, named by the kernel's map. The kernel's base is read from
# VBAR_EL1 in a first, short run.
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../../common.sh"
R=$PIXP_REPO/tools/pi4; T=$PIXP_BUILD/tmp/pi4; S=$PIXP_SCRIPTS/debug
M=${KBRK_MAP:-$PIXP_BUILD/work64/RASPI/obj/xp/kernel/up/ntoskrnl.map}; P=12461
G="gdb-multiarch -q -batch -ex 'set pagination off' -ex 'set architecture aarch64' -ex 'target remote 127.0.0.1:$P'"
(bash $R/run.sh 40 -gdb tcp:127.0.0.1:$P > /dev/null 2>&1 &); sleep 8; V=
for i in $(seq 40); do
    V=$(eval timeout 20 $G -ex "'info registers VBAR_EL1'" 2>&1 | awk '/^VBAR_EL1/ {print $2}')
    case $V in 0xffff*) break ;; "") break ;; esac; V=; sleep 0.3
done
kill $(cat $T/qemu.pid) 2> /dev/null; sleep 2
[ -n "$V" ] || { echo "no VBAR_EL1 of the kernel"; exit 1; }
A=$(perl $S/ksym.pl $M KiArm64VectorTable $V KeBugCheck2 | awk '{print $2}'); echo "vectors $V, KeBugCheck2 $A"
(bash $R/run.sh ${1:-120} -gdb tcp:127.0.0.1:$P -S > /dev/null 2>&1 &); sleep 2
eval timeout ${1:-120} $G -ex "'hbreak *$A'" -ex continue -ex "'info registers x0 x1 x2 x3 x4 x30'" -ex "'x/160gx \$sp'" ${PI4_GDB:+-x $PI4_GDB} 2>&1 | grep -v "^warning\|^Reading\|determining\|The target arch" > $T/bug.out
bash $R/shot.sh $T/bug.png; kill $(cat $T/qemu.pid) 2> /dev/null
grep "^x[0-9]" $T/bug.out
perl $S/ksym.pl $M KiArm64VectorTable $V $(grep -o "0xfffff8002c[0-9a-f]*" $T/bug.out | tr '\n' ' ') | grep -v "  ?\|ListHead+\|__imp\|+0x0$" | awk '!s[$0]++' | head -${PI4_LINES:-24}
