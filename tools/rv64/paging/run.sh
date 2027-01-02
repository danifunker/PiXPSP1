#!/usr/bin/env bash
# The test of the page tables of the riscv64 port (test.c, docs/riscv-paging.md) in QEMU's virt machine with Sv39
# alone. Needs what tools/rv64/unwind/run.sh needs. Exit 0 when it passed.
set -uo pipefail
H=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd); R=$(cd "$H/../../.." && pwd)
[ -f "$R/build/local.conf" ] && . "$R/build/local.conf"
PIXP_BUILD=${PIXP_BUILD:-$HOME/pixp-build}
B=${RV64_CLANG:-$PIXP_BUILD/clang-nt/bin}; FW=${RV64_FIRMWARE:-/usr/local/share/qemu}; T=$PIXP_BUILD/tmp/rv64paging
rm -rf "$T"; mkdir -p "$T/esp/EFI/BOOT"
"$B/clang" --target=riscv64-pc-windows-msvc -march=rv64gc -mabi=lp64d -O2 -fms-extensions -ffreestanding -fms-volatile -fno-strict-aliasing -c -o "$T/test.obj" "$H/test.c" || exit 1
"$B/lld-link" -nologo -machine:riscv64 -subsystem:efi_application -entry:EfiMain -nodefaultlib -out:"$T/esp/EFI/BOOT/BOOTRISCV64.EFI" "$T/test.obj" || exit 1
cp "$FW/edk2-riscv-vars.fd" "$FW/edk2-riscv-code.fd" "$T"
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../../../scripts/common.sh"; pixp_slot || exit 1
timeout 45 qemu-system-riscv64 -M virt -cpu "${RV64_CPU:-rv64,sv48=off,sv57=off,v=off,svade=on,svadu=off,svpbmt=on}" -m 512 -drive if=pflash,unit=0,format=raw,readonly=on,file="$T/edk2-riscv-code.fd" -drive if=pflash,unit=1,format=raw,file="$T/edk2-riscv-vars.fd" \
    -drive file=fat:rw:"$T/esp",format=raw,if=none,id=d -device virtio-blk-device,drive=d -serial file:"$T/ser.log" -display none -no-reboot > "$T/qemu.log" 2>&1 &
Q=$!
for i in $(seq 1 40); do grep -aq "RV64PAGING: \(PASSED\|FAILED\)" "$T/ser.log" 2> /dev/null && break; kill -0 $Q 2> /dev/null || break; sleep 1; done
kill $Q 2> /dev/null; wait $Q 2> /dev/null
tr -d '\r' < "$T/ser.log" | sed -n '/RV64PAGING: start/,$p'; cat "$T/qemu.log"
grep -aq "RV64PAGING: PASSED" "$T/ser.log"
