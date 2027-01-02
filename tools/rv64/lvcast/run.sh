#!/usr/bin/env bash
# The test of the compiler's casts of variables (test.c) and of what it takes of old C and C++ (old.c, test.cpp), as a RISC-V program for Linux in qemu-riscv64. A second.
# Needs build/get-clang-nt.sh and qemu-riscv64. Exit 0: passed.
set -uo pipefail
H=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd); . "$H/../../../scripts/common.sh"
B=${1:-$PIXP_BUILD/clang-nt/bin}; T=$PIXP_BUILD/tmp/rv64lvcast; F="--target=riscv64-linux-gnu -march=rv64gc -mabi=lp64d"; bad=0
mkdir -p "$T"; ln -sf "$B/lld" "$T/ld.lld"
printf '.globl _start\n_start: call main\n li a7, 93\n ecall\n' | "$B/clang" $F -c -x assembler -o "$T/start.o" - || exit 1
for o in O0 O2; do
    "$B/clang" $F -$o -ffreestanding -fno-strict-aliasing -fms-compatibility -fms-extensions -w -c -o "$T/test.o" "$H/test.c" &&
    "$T/ld.lld" -static -o "$T/test" "$T/start.o" "$T/test.o" && timeout 10 qemu-riscv64 "$T/test"; r=$?
    echo "lvcast $o: $([ $r = 0 ] && echo PASSED || echo "FAILED ($r)")"; [ $r = 0 ] || bad=1
done
"$B/clang++" $F -O2 -ffreestanding -fno-exceptions -fms-compatibility -fms-extensions -w -c -o "$T/vararg.o" "$H/vararg.cpp" &&
"$T/ld.lld" -static -o "$T/vararg" "$T/start.o" "$T/vararg.o" && timeout 10 qemu-riscv64 "$T/vararg"; r=$?
echo "vararg.cpp: $([ $r = 0 ] && echo PASSED || echo "FAILED ($r)")"; [ $r = 0 ] || bad=1
for n in old.c test.cpp; do
"$B/clang-cl" --target=riscv64-pc-windows-msvc -march=rv64gc -mabi=lp64d -fms-compatibility-version=13.10 -Wno-everything -Xclang -fno-operator-names -EHs -Zc:wchar_t- -I"$H" -c -Fo"$T/old.obj" -- "$H/$n"; r=$?
echo "$n: $([ $r = 0 ] && echo PASSED || echo FAILED)"; [ $r = 0 ] || bad=1; done
exit $bad
