#!/bin/bash
# obnames.sh [LINES]: the object names opened (ObOpenObjectByName) and created (ObCreateObject) in a run of the
# kernel test, up to the bug check; the last LINES (default 60) are shown.
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../common.sh"
SP=$PIXP_SCRIPTS/debug; T=$PIXP_BUILD/tmp/a64krn
M=${KBRK_MAP:-$PIXP_BUILD/work64/RASPI/obj/xp/kernel/up/ntoskrnl.map}
s() { grep -E " $1 " $M | head -1 | awk '{print $3}'; }
echo 'info registers VBAR_EL1' > $T/v.gdb
[ -n "${OB_DELTA:-}" ] || V=$(bash $SP/khang.sh 25 $T/v.gdb 2>&1 | grep VBAR_EL1 | awk "{print \$2}")
D=${OB_DELTA:-$(printf "0x%x" $(( V - 0x$(s KiArm64VectorTable) )))}
cat > $T/ob.gdb <<G
set \$b = $D
hbreak *(0x$(s KiSystemStartup) + \$b)
continue
delete
break *(0x$(s ObOpenObjectByName) + \$b)
commands
silent
if \$x0 != 0 && *(unsigned long *)(\$x0 + 0x10) != 0
  printf "open root %lx ", *(unsigned long *)(\$x0 + 8)
  x/hs *(unsigned long *)(*(unsigned long *)(\$x0 + 0x10) + 8)
end
continue
end
break *(0x$(s ObCreateObject) + \$b)
commands
silent
if \$x2 != 0 && *(unsigned long *)(\$x2 + 0x10) != 0
  printf "create root %lx ", *(unsigned long *)(\$x2 + 8)
  x/hs *(unsigned long *)(*(unsigned long *)(\$x2 + 0x10) + 8)
end
continue
end
break *(0x$(s KeBugCheck2) + \$b)
commands
silent
printf "KeBugCheck2 %lx %lx %lx\n", \$x0, \$x1, \$x2
end
continue
G
bash $SP/kgdb.sh $T/ob.gdb ${OB_SECONDS:-150} > $T/ob.out 2>&1
grep -v "^Breakpoint\|^Hardware\|^$" $T/ob.out | sed 's/0x[0-9a-f]*:\s*u/ /' | paste -sd' ' | sed 's/\(open root\|create root\|KeBugCheck2\)/\n\1/g' | tail -${1:-60}
