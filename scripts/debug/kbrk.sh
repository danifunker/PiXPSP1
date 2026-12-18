#!/bin/bash
# kbrk.sh SYMBOL...: run the kernel test's QEMU under gdb and report every call of the named kernel functions
# (x0..x3 and the caller), up to the bug check. The kernel is not at its linked base: its place is taken from
# the vector base of a first free run (KBRK_DELTA=0x... skips that run). KBRK_SECONDS (default 100), KBRK_EXTRA, KBRK_ATSTOP (a gdb file run at the bug check)
# (a gdb file run when the kernel's entry is reached, with $b set to the displacement).
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../common.sh"
T=$PIXP_BUILD/tmp/a64krn; P=${KGDB_PORT:-12451}; SP=$PIXP_SCRIPTS/debug
M=${KBRK_MAP:-$PIXP_BUILD/work64/RASPI/obj/xp/kernel/up/ntoskrnl.map}
sym() { grep -E " $1 " $M | head -1 | awk '{print $3}'; }
D=${KBRK_DELTA:-}
if [ -z "$D" ]; then
  echo 'info registers VBAR_EL1' > $T/v.gdb
  V=$(bash $SP/khang.sh 25 $T/v.gdb 2>&1 | grep VBAR_EL1 | awk '{print $2}')
  D=$(printf '0x%x' $(( V - 0x$(sym KiArm64VectorTable) )))
fi
echo "displacement $D"
{ echo "set \$b = $D"; echo "hbreak *(0x$(sym KiSystemStartup) + \$b)"; echo "continue"; echo "delete"
  for s in "$@" KeBugCheck2; do a=$(sym $s); [ -z "$a" ] && { echo "echo no symbol $s\\n"; continue; }
    echo "break *(0x$a + \$b)"; echo "commands"; echo "silent"
    echo "printf \"$s %lx %lx %lx %lx from %lx\\n\", \$x0, \$x1, \$x2, \$x3, \$x30 - \$b"; [ -n "${KBRK_DUMP:-}" ] && echo "x/4gx \$x0"
    if [ $s = KeBugCheck2 ]; then [ -n "${KBRK_ATSTOP:-}" ] && cat "$KBRK_ATSTOP" || echo "bt 30"; else echo "continue"; fi; echo "end"; done
  [ -n "${KBRK_EXTRA:-}" ] && cat "$KBRK_EXTRA"
  echo "continue"; } > $T/brk.gdb
bash $SP/kgdb.sh $T/brk.gdb ${KBRK_SECONDS:-100} > $T/brk.out 2>&1
grep -v "^Breakpoint\|^Hardware\|^$" $T/brk.out | tail -${KBRK_LINES:-80}
