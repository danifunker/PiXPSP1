#!/usr/bin/env bash
# The test of the HAL of the riscv64 kernel (test.c) in QEMU's virt machine with two processors: hal.dll as the
# build made it (scripts/build/lib.sh riscv64 base/hals/halriscv64), with the trap handling of ke.lib.
#   tools/rv64/hal/run.sh [build]        build: make the program and do not run it
# Needs what tools/rv64/unwind/run.sh needs, and the build mirror. Exit 0 when it passed.
set -uo pipefail
H=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd); R=$(cd "$H/../../.." && pwd)
[ -f "$R/build/local.conf" ] && . "$R/build/local.conf"
PIXP_BUILD=${PIXP_BUILD:-$HOME/pixp-build}
B=${RV64_CLANG:-$PIXP_BUILD/clang-nt/bin}; FW=${RV64_FIRMWARE:-/usr/local/share/qemu}; T=${RV64_TMP:-$PIXP_BUILD/tmp/rv64hal}
M=${RV64_MIRROR:-$PIXP_BUILD/work-riscv64/RASPI}; L=$M/obj/xp/lib/base/ntos
rm -rf "$T"; mkdir -p "$T/esp/EFI/BOOT"
c="$B/clang --target=riscv64-pc-windows-msvc -march=rv64gc -mabi=lp64d -O2 -fms-extensions -fms-compatibility -fms-compatibility-version=13.10 -fno-strict-aliasing -ffreestanding -fno-builtin -fasynchronous-unwind-tables -fms-volatile -D_RISCV64_ -D_WIN64 -DWIN64 -D_WIN32_WINNT=0x0501 -DWINNT=1 -Wno-everything -I$M/obj/xp/ks/public/sdk/inc -I$R/kernel/inc $(for d in sdk/inc halkit/inc ddk/inc internal/base/inc; do echo "-I$M/obj/xp/gen/public/$d -I$PIXP_BUILD/XPSP1/public/$d"; done) -I$PIXP_BUILD/XPSP1/public/sdk/inc/crt"
$c -c -o "$T/test.obj" "$H/test.c" && $c -x assembler-with-cpp -I"$M/obj/xp/image" -c -o "$T/hal.obj" "$H/hal.s" || exit 1
# (-force: of what the members of the libraries name, a good part is not here and is not called; it is at address 0, so the base is low)
"$B/lld-link" -nologo -machine:riscv64 -subsystem:efi_application -entry:EfiMain -nodefaultlib -force -base:0x10000 -errorlimit:0 -map:"$T/test.map" -out:"$T/esp/EFI/BOOT/BOOTRISCV64.EFI" "$T/test.obj" "$T/hal.obj" "$L/ke/mp/ke.lib" "$L/rtl/mp/ntosrtl.lib" $(for l in string convert helper misc stdio; do echo "$M/obj/xp/lib/base/crts/crtw32/$l/nt/$l.lib"; done) > "$T/link.log" 2>&1
[ -s "$T/esp/EFI/BOOT/BOOTRISCV64.EFI" ] || { grep -v undefined "$T/link.log" | head; exit 1; }
[ "${1:-}" = build ] && { sed -n 's/.*undefined symbol: //p' "$T/link.log" | sort -u | tr '\n' ' '; echo; exit 0; }
cp "$FW/edk2-riscv-vars.fd" "$FW/edk2-riscv-code.fd" "$T"
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../../../scripts/common.sh"; pixp_slot || exit 1
timeout 55 qemu-system-riscv64 -M virt -cpu "${RV64_CPU:-rv64,sv48=off,sv57=off,v=off,svade=on,svadu=off}" -smp 2 -m 512 ${RV64_QEMU:-} -drive if=pflash,unit=0,format=raw,readonly=on,file="$T/edk2-riscv-code.fd" -drive if=pflash,unit=1,format=raw,file="$T/edk2-riscv-vars.fd" \
    -drive file=fat:rw:"$T/esp",format=raw,if=none,id=d -device virtio-blk-device,drive=d -serial file:"$T/ser.log" -display none -no-reboot > "$T/qemu.log" 2>&1 &
Q=$!
# (when it passed, the machine has to go off by itself)
for i in $(seq 1 50); do grep -aq "RV64HAL: FAILED" "$T/ser.log" 2> /dev/null && break; kill -0 $Q 2> /dev/null || break; sleep 1; done
O=1; kill $Q 2> /dev/null && O=0; wait $Q 2> /dev/null
tr -d '\r' < "$T/ser.log" | sed -n '/RV64HAL: start/,$p'; cat "$T/qemu.log"
grep -aq "RV64HAL: PASSED" "$T/ser.log" && { [ $O = 1 ] || { echo "the machine did not go off"; exit 1; }; }
