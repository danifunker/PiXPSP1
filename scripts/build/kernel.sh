#!/bin/bash
# kernel.sh [up|mp] [COMPONENT...]: build libraries of the ARM64 kernel and link it.
#   kernel.sh ke mm        the uniprocessor kernel: base/ntos/ke/up and base/ntos/mm/up, then ntoskrnl.exe
#   kernel.sh mp ke        the same for the multiprocessor kernel, ntkrnlmp.exe
#   kernel.sh mp all       every library of the multiprocessor kernel, then the link
#   kernel.sh up           the link alone
# The link's log: $PIXP_LOGS/build/arm64/kernel-up.out or kernel-mp.out. Replaces kernel.sh and kernelmp.sh of
# the working directory.
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../common.sh"
k=up; case ${1:-} in up|mp) k=$1; shift ;; esac
ALL="arb cache config dbgk ex fsrtl fstub init io kd64 ke lpc mm ob perf po ps raw rtl se vdm verifier wmi"
[ "${1:-}" = all ] && set -- $ALL
for c in "$@"; do CJ=${CJ:-4} bash "$PIXP_SCRIPTS/build/lib.sh" arm64 base/ntos/$c/$k | head -3; done
pixp_sync arm64
W=$(pixp_mirror arm64); mkdir -p "$PIXP_LOGS/build/arm64"; o=$PIXP_LOGS/build/arm64/kernel-$k.out
{ echo "== $(date '+%F %T') kernel.sh $k"; cd "$W/build" && bash make-xpkernel.sh $k; } > "$o" 2>&1
tail -4 "$o" | cut -c1-220
[ $k = mp ] && ls -la "$W/obj/xp/kernel/mp/ntkrnlmp.exe"
