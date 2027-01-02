#!/usr/bin/env bash
# The test of the trap handling of the riscv64 kernel (test.c, user.s) in QEMU's virt machine: linked with ke.lib
# and ntosrtl.lib as the build made them (scripts/build/lib.sh riscv64 base/ntos/ke/mp and base/ntos/rtl/mp).
#   tools/rv64/trap/run.sh [build]        build: make the program and do not run it
# Needs what tools/rv64/unwind/run.sh needs, and the build mirror. Exit 0 when it passed.
set -uo pipefail
H=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd); R=$(cd "$H/../../.." && pwd)
[ -f "$R/build/local.conf" ] && . "$R/build/local.conf"
PIXP_BUILD=${PIXP_BUILD:-$HOME/pixp-build}
B=${RV64_CLANG:-$PIXP_BUILD/clang-nt/bin}; FW=${RV64_FIRMWARE:-/usr/local/share/qemu}; T=$PIXP_BUILD/tmp/rv64trap
M=${RV64_MIRROR:-$PIXP_BUILD/work-riscv64/RASPI}; L=$M/obj/xp/lib/base/ntos
rm -rf "$T"; mkdir -p "$T/esp/EFI/BOOT"
c="$B/clang --target=riscv64-pc-windows-msvc -march=rv64gc -mabi=lp64d -O2 -fms-extensions -fms-compatibility -fms-compatibility-version=13.10 -fno-strict-aliasing -ffreestanding -fno-builtin -fasynchronous-unwind-tables -fms-volatile -DNTOS_KERNEL_RUNTIME -Wno-microsoft -Wno-pragma-pack -Wno-macro-redefined -I$M/obj/xp/ks/public/sdk/inc -I$H/../unwind -I$R/kernel/rtl/riscv64 -I$R/kernel/inc -I$R/ported/base/published"
$c -c -o "$T/test.obj" "$H/test.c" && $c -x assembler-with-cpp -c -o "$T/user.obj" "$H/user.s" || exit 1
# (-force: of what the members of the libraries name, a good part is not here and is not called; it is at address 0, so the base is low)
"$B/lld-link" -nologo -machine:riscv64 -subsystem:efi_application -entry:EfiMain -nodefaultlib -force -base:0x10000 -errorlimit:0 -map:"$T/test.map" -out:"$T/esp/EFI/BOOT/BOOTRISCV64.EFI" "$T/test.obj" "$T/user.obj" "$L/ke/mp/ke.lib" "$L/rtl/mp/ntosrtl.lib" > "$T/link.log" 2>&1
[ -s "$T/esp/EFI/BOOT/BOOTRISCV64.EFI" ] || { grep -v undefined "$T/link.log" | head; exit 1; }
[ "${1:-}" = build ] && { sed -n 's/.*undefined symbol: //p' "$T/link.log" | sort -u | tr '\n' ' '; echo; exit 0; }
cp "$FW/edk2-riscv-vars.fd" "$FW/edk2-riscv-code.fd" "$T"
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../../../scripts/common.sh"; pixp_slot || exit 1
timeout 55 qemu-system-riscv64 -M virt -cpu "${RV64_CPU:-rv64,sv48=off,sv57=off,v=off,svade=on,svadu=off}" -m 512 ${RV64_QEMU:-} -drive if=pflash,unit=0,format=raw,readonly=on,file="$T/edk2-riscv-code.fd" -drive if=pflash,unit=1,format=raw,file="$T/edk2-riscv-vars.fd" \
    -drive file=fat:rw:"$T/esp",format=raw,if=none,id=d -device virtio-blk-device,drive=d -serial file:"$T/ser.log" -display none -no-reboot > "$T/qemu.log" 2>&1 &
Q=$!
for i in $(seq 1 50); do grep -aq "RV64TRAP: \(PASSED\|FAILED\)" "$T/ser.log" 2> /dev/null && break; kill -0 $Q 2> /dev/null || break; sleep 1; done
kill $Q 2> /dev/null; wait $Q 2> /dev/null
tr -d '\r' < "$T/ser.log" | sed -n '/RV64TRAP: start/,$p'; cat "$T/qemu.log"
grep -aq "RV64TRAP: PASSED" "$T/ser.log"
