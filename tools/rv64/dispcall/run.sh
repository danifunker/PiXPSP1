#!/bin/bash
# The test of DispCallFunc (oleaut32, Wine's) and its call_method on RISC-V 64 (test.c), as a RISC-V program for Linux in
# qemu-riscv64: the convention is the same but for the place of a method's result. A second.
# Needs build/get-clang-nt.sh and qemu-riscv64. Exit 0: passed.
set -uo pipefail
H=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd); . "$H/../../../scripts/common.sh"
B=$PIXP_BUILD/clang-nt/bin; T=$PIXP_BUILD/tmp/rv64dispcall; F="--target=riscv64-linux-gnu -march=rv64gc -mabi=lp64d -ffreestanding -w"; bad=0
mkdir -p "$T"; ln -sf "$B/lld" "$T/ld.lld"
# (the case of RISC-V alone; the macros of a function's entry without their unwind data, which ELF has not)
sed -n '/^#elif defined(__riscv)/,/^#else  \/\* __aarch64__ \*\//p' "$PIXP_REPO/third_party/wine/dlls/oleaut32/typelib.c" | sed '1d;$d' > "$T/dispcall.inc"
cat > "$T/kxriscv64.h" <<'M'
.macro NESTED_ENTRY n
.globl \n
\n:
.endm
.macro LEAF_ENTRY n
.globl \n
\n:
.endm
.macro NESTED_END n
.endm
.macro LEAF_END n
.endm
.macro PROLOG_STACK_ALLOC n
addi sp, sp, -\n
.endm
.macro PROLOG_SAVE_REG r, o
sd \r, \o(sp)
.endm
.macro PROLOG_SET_FP
mv s0, sp
.endm
.macro END_PROLOG
.endm
.macro START_EPILOG
.endm
.macro EPILOG_RESTORE_SP
mv sp, s0
.endm
.macro EPILOG_RESTORE_REG r, o
ld \r, \o(sp)
.endm
.macro EPILOG_STACK_FREE n
addi sp, sp, \n
.endm
.macro EPILOG_RETURN
ret
.endm
M
printf '.globl _start\n_start: call main\n li a7, 93\n ecall\n' | "$B/clang" $F -c -x assembler -o "$T/start.o" - &&
"$B/clang" $F -I"$T" -c -x assembler-with-cpp -o "$T/thunks.o" "$PIXP_REPO/tools/wine/asm/oleaut32/riscv64/thunks.s" || exit 1
for o in O0 O2; do
    "$B/clang" $F -$o -fms-extensions -fno-strict-aliasing -I"$T" -c -o "$T/test.o" "$H/test.c" &&
    "$T/ld.lld" -static -o "$T/test" "$T/start.o" "$T/test.o" "$T/thunks.o" && timeout 10 qemu-riscv64 "$T/test"; r=$?
    echo "dispcall $o: $([ $r = 0 ] && echo PASSED || echo "FAILED ($r)")"; [ $r = 0 ] || bad=1
done
exit $bad
