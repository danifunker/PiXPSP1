#!/bin/bash
# kernel.sh [PLATFORM] [up|mp] [COMPONENT...]: build libraries of the kernel of a 64-bit platform (ARM64 if none is
# named, or riscv64) and link it. ALLOW_UNRESOLVED=1: link with what is missing, and list it.
#   kernel.sh ke mm        the uniprocessor kernel: base/ntos/ke/up and base/ntos/mm/up, then ntoskrnl.exe
#   kernel.sh mp ke        the same for the multiprocessor kernel, ntkrnlmp.exe
#   kernel.sh mp all       every library of the multiprocessor kernel, then the link
#   kernel.sh up           the link alone
# The link's log: $PIXP_LOGS/build/PLATFORM/kernel-up.out or kernel-mp.out. Replaces kernel.sh and kernelmp.sh of
# the working directory.
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../common.sh"
a=arm64; case ${1:-} in arm64|riscv64) a=$1; shift ;; esac
k=up; case ${1:-} in up|mp) k=$1; shift ;; esac
ALL="arb cache config dbgk ex fsrtl fstub init io io/iomgr io/pnpmgr kd64 ke lpc mm ob perf po ps raw rtl se vdm verifier wmi"
[ "${1:-}" = all ] && set -- $ALL
# (a library that fails stops this before the link: its old library was linked, and the stage passed)
bad=
for c in "$@"; do CJ=${CJ:-4} bash "$PIXP_SCRIPTS/build/lib.sh" $a base/ntos/$c/$k | head -${KB_LINES:-3}; [ ${PIPESTATUS[0]} -eq 0 ] || bad="$bad $c"; done
[ -z "$bad" ] || { echo "kernel.sh: not linked, these libraries failed:$bad"; exit 1; }
pixp_sync $a || exit 1
W=$(pixp_mirror $a); mkdir -p "$PIXP_LOGS/build/$a"; o=$PIXP_LOGS/build/$a/kernel-$k.out
{ echo "== $(date '+%F %T') kernel.sh $k"; cd "$W/build" && bash make-xpkernel.sh $k; } > "$o" 2>&1
tail -4 "$o" | cut -c1-220
# (the status is the link's: the line of the listing was the last command, and "kernel.sh up" ended with 1 after a
# good link, which stopped the kernels stage of build/pixp.sh, 2026-12-27)
grep -q "^   wrote obj/xp/kernel/" "$o" || exit 1
[ $k != mp ] || ls -la "$W/obj/xp/kernel/mp/ntkrnlmp.exe"
