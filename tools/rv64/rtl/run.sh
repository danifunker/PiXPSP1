#!/usr/bin/env bash
# The test of the assembler routines of the riscv64 run-time library (test.c), in QEMU's virt machine with four
# processors, each its own thread of the host: the objects are those of the kernel's library, so build it first
# (scripts/build/lib.sh riscv64 base/ntos/rtl/mp). Needs build/get-clang-nt.sh and qemu-system-riscv64. Exit 0: passed.
# (QEMU on a PC orders memory more strictly than a board: what a missing fence does is not seen here.)
set -uo pipefail
H=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd); . "$H/../../../scripts/common.sh"
B=$PIXP_BUILD/clang-nt/bin; FW=${RV64_FIRMWARE:-/usr/local/share/qemu}; T=$PIXP_BUILD/tmp/rv64rtl
L=${1:-$(pixp_mirror riscv64)/obj/xp/lib/base/ntos/rtl/mp/ntosrtl.lib}
rm -rf "$T"; mkdir -p "$T/esp/EFI/BOOT"
"$B/clang" --target=riscv64-pc-windows-msvc -march=rv64gc -mabi=lp64d -O2 -fms-extensions -ffreestanding -fno-builtin -fms-volatile -fno-strict-aliasing -w -c -o "$T/test.obj" "$H/test.c" &&
"$B/lld-link" -nologo -machine:riscv64 -subsystem:efi_application -entry:EfiMain -nodefaultlib -out:"$T/esp/EFI/BOOT/BOOTRISCV64.EFI" "$T/test.obj" "$L" || exit 1
cp "$FW/edk2-riscv-vars.fd" "$FW/edk2-riscv-code.fd" "$T"
pixp_slot || exit 1
timeout 60 qemu-system-riscv64 -M virt -smp 4 -accel tcg,thread=multi -cpu rv64,sv48=off,sv57=off,v=off -m 512 -drive if=pflash,unit=0,format=raw,readonly=on,file="$T/edk2-riscv-code.fd" -drive if=pflash,unit=1,format=raw,file="$T/edk2-riscv-vars.fd" \
    -drive file=fat:rw:"$T/esp",format=raw,if=none,id=d -device virtio-blk-device,drive=d -serial file:"$T/ser.log" -display none -no-reboot > "$T/qemu.log" 2>&1 &
Q=$!
for i in $(seq 1 55); do grep -aq "RV64RTL: \(PASSED\|FAILED\)" "$T/ser.log" 2> /dev/null && break; kill -0 $Q 2> /dev/null || break; sleep 1; done
kill $Q 2> /dev/null; wait $Q 2> /dev/null
tr -d '\r' < "$T/ser.log" | sed -n '/RV64RTL: start/,$p'; cat "$T/qemu.log"
grep -aq "RV64RTL: PASSED" "$T/ser.log"
