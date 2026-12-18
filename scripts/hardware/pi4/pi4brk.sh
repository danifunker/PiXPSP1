#!/bin/bash
# pi4brk.sh SECONDS HITS SYMBOL...: run the Pi 4 test under gdb with breakpoints at kernel symbols (the map of
# KBRK_MAP, default the uniprocessor kernel's); at each of HITS stops print pc (named), x0-x4, x30 and the
# wide strings x1 and x2 point at. The kernel's base is read from VBAR_EL1 in a first, short run.
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../../common.sh"
R=$PIXP_REPO/tools/pi4; T=$PIXP_BUILD/tmp/pi4; S=$PIXP_SCRIPTS/debug
M=${KBRK_MAP:-$PIXP_BUILD/work64/RASPI/obj/xp/kernel/up/ntoskrnl.map}; P=12461; n=$1; hits=$2; shift 2
G="gdb-multiarch -q -batch -ex 'set pagination off' -ex 'set architecture aarch64' -ex 'target remote 127.0.0.1:$P'"
(bash $R/run.sh 40 -gdb tcp:127.0.0.1:$P > /dev/null 2>&1 &); sleep 8; V=
for i in $(seq 40); do
    V=$(eval timeout 20 $G -ex "'info registers VBAR_EL1'" 2>&1 | awk '/^VBAR_EL1/ {print $2}')
    case $V in 0xffff*) break ;; "") break ;; esac; V=; sleep 0.3
done
kill $(cat $T/qemu.pid) 2> /dev/null; sleep 2
[ -n "$V" ] || { echo "no VBAR_EL1 of the kernel"; exit 1; }
B=; for s in "$@"; do a=$(perl $S/ksym.pl $M KiArm64VectorTable $V $s | awk '{print $2}'); [ -n "$a" ] && B="$B -ex 'hbreak *$a'" || echo "no $s"; done
C=; for i in $(seq $hits); do C="$C -ex continue -ex 'printf \"STOP pc %lx x0 %lx x1 %lx x2 %lx x3 %lx x4 %lx x30 %lx\\n\", \$pc, \$x0, \$x1, \$x2, \$x3, \$x4, \$x30' -ex 'x/hs \$x1' -ex 'x/hs \$x2'"; done
(bash $R/run.sh $n -gdb tcp:127.0.0.1:$P -S > /dev/null 2>&1 &); sleep 2
eval timeout $n $G $B $C 2>&1 | grep -a "^STOP\|u\"" > $T/brk.out; kill $(cat $T/qemu.pid) 2> /dev/null
while read -r l; do case $l in STOP*) pc=$(echo "$l" | awk '{print "0x" $3}'); lr=$(echo "$l" | awk '{print "0x" $NF}'); echo "$(perl $S/ksym.pl $M KiArm64VectorTable $V $pc | awk '{print $2}') from $(perl $S/ksym.pl $M KiArm64VectorTable $V $lr | awk '{print $2}'): $(echo "$l" | cut -d' ' -f4-13)" ;; *) echo "    $l" | cut -c1-150 ;; esac; done < $T/brk.out
