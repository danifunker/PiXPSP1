#!/usr/bin/env bash
# The test of the floating point control of the C run-time (ported/base/crts/fpw32/tran/riscv64/fpctrl.c), as a
# RISC-V program for Linux in qemu-riscv64. A second. Needs build/get-clang-nt.sh and qemu-riscv64. Exit 0: passed.
set -uo pipefail
H=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd); . "$H/../../../scripts/common.sh"
B=$PIXP_BUILD/clang-nt/bin; T=$PIXP_BUILD/tmp/rv64fpctrl; F="--target=riscv64-linux-gnu -march=rv64gc -mabi=lp64d -ffreestanding -fms-extensions -w"; bad=0
mkdir -p "$T"; ln -sf "$B/lld" "$T/ld.lld"
printf '.globl _start\n_start: call main\n li a7, 93\n ecall\n' | "$B/clang" $F -c -x assembler -o "$T/start.o" - || exit 1
for o in O0 O2; do
    "$B/clang" $F -$o -frounding-math -c -o "$T/test.o" "$H/test.c" && "$B/clang" $F -$o -c -o "$T/fpctrl.o" "$PIXP_REPO/ported/base/crts/fpw32/tran/riscv64/fpctrl.c" &&
    "$T/ld.lld" -static -o "$T/test" "$T"/{start,test,fpctrl}.o && timeout 10 qemu-riscv64 "$T/test"; r=$?
    echo "fpctrl $o: $([ $r = 0 ] && echo PASSED || echo "FAILED ($r)")"; [ $r = 0 ] || bad=1
done
exit $bad
