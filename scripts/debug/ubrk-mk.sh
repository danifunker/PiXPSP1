# mk.sh OUT ADDR...: a gdb extra file for kbrk.sh that reports w0 at the user addresses given
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../common.sh"
M=$PIXP_BUILD/work64/RASPI/obj/xp/kernel/up/ntoskrnl.map; o=$1; shift
a=$(grep -E ' NtCreateProcessEx ' $M | head -1 | awk '{print $3}')
{ echo "break *(0x$a + \$b)"; echo commands; echo silent; for x in "$@"; do echo "hbreak *0x$x"; done; echo continue; echo end
  for i in $(seq 1 ${MK_N:-40}); do echo continue; echo 'printf "USER pc %lx w0 %x x1 %lx ttbr %lx\n", $pc, $w0, $x1, $TTBR0_EL1'; done; } > $o
