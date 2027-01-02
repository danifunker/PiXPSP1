#!/usr/bin/env bash
# The test of the RISC-V 64 run-time library's exception handling and of clang's code for it (test.c), run in
# QEMU's virt machine under EDK2, on a processor with the limits of the first board's (three levels of page
# tables, no vector code). ntrtlp.h stands for the system's headers, so that no build mirror is needed; the
# files that are patches in the repository (kernel/rtl/riscv64/*.ntdiff) must be there as files.
#   tools/rv64/unwind/run.sh              both calling conventions, unoptimised and optimised
#   tools/rv64/unwind/run.sh lp64d O2     one of them, with the test's output
# Needs clang and lld-link for riscv64-pc-windows-msvc (RV64_CLANG, the directory of them; the default is that
# of build/get-clang-nt.sh) and qemu-system-riscv64 with its edk2-riscv-code.fd. Exit 0 when all passed.
set -uo pipefail
H=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd); R=$(cd "$H/../../.." && pwd)
[ -f "$R/build/local.conf" ] && . "$R/build/local.conf"
PIXP_BUILD=${PIXP_BUILD:-$HOME/pixp-build}
B=${RV64_CLANG:-$PIXP_BUILD/clang-nt/bin}
FW=${RV64_FIRMWARE:-/usr/local/share/qemu}
RTL=$R/kernel/rtl/riscv64
one() {
    local abi=$1 opt=$2 T=$PIXP_BUILD/tmp/rv64unwind/$1-$2 c o f i Q
    rm -rf "$T"; mkdir -p "$T/esp/EFI/BOOT"
    c="$B/clang --target=riscv64-pc-windows-msvc -march=rv64gc -mabi=$abi -$opt -fms-extensions -fms-compatibility -fms-compatibility-version=13.10 -fno-strict-aliasing -ffreestanding -fasynchronous-unwind-tables -fms-volatile -DNTOS_KERNEL_RUNTIME -DWORK=${RV64_WORK:-10000} -Wno-microsoft -Wno-pragma-pack -I$T -I$H -I$RTL -I$R/kernel/inc -I$R/ported/base/published"
    { $c -fno-integrated-as -S -o "$T/offsets.out" "$H/offsets.c" && sed -n 's/^[[:space:]]*->\([A-Za-z_0-9]*\) \(.*\)$/#define \1 \2/p' "$T/offsets.out" > "$T/ksriscv64.h" || return 1
    for f in "$H/test.c" "$H/testa.s" "$RTL"/{vunwind.c,exdsptch.c,chandler.c,raise.c,restore.c,capture.s,xcptmisc.s,chkstk.s}; do
        o=$T/$(basename "${f%.*}").obj
        case $f in */chkstk.s) ${c/-DNTOS_KERNEL_RUNTIME/} -x assembler-with-cpp -c -o "$o" "$f" ;; # (as in user mode: with the probes)
            *.s) $c -x assembler-with-cpp -c -o "$o" "$f" ;; *) $c -c -o "$o" "$f" ;; esac || return 1
    done
    "$B/lld-link" -nologo -machine:riscv64 -subsystem:efi_application -entry:EfiMain -nodefaultlib -map:"$T/test.map" -out:"$T/esp/EFI/BOOT/BOOTRISCV64.EFI" "$T"/*.obj || return 1; } > "$T/build.log" 2>&1
    cp "$FW/edk2-riscv-vars.fd" "$T/vars.fd"; cp "$FW/edk2-riscv-code.fd" "$T/code.fd"
    . "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../../../scripts/common.sh"; pixp_slot || return 1
    timeout 45 qemu-system-riscv64 -M virt -cpu rv64,sv48=off,sv57=off,v=off -m 512 -drive if=pflash,unit=0,format=raw,readonly=on,file="$T/code.fd" -drive if=pflash,unit=1,format=raw,file="$T/vars.fd" \
        -drive file=fat:rw:"$T/esp",format=raw,if=none,id=d -device virtio-blk-device,drive=d -serial file:"$T/ser.log" -display none -no-reboot > "$T/qemu.log" 2>&1 &
    Q=$!
    for i in $(seq 1 40); do grep -aq "RV64UNWIND: \(PASSED\|FAILED\)" "$T/ser.log" 2> /dev/null && break; kill -0 $Q 2> /dev/null || break; sleep 1; done
    kill $Q 2> /dev/null; wait $Q 2> /dev/null
    grep -aq "RV64UNWIND: PASSED" "$T/ser.log" 2> /dev/null
}
show() {
    local T=$PIXP_BUILD/tmp/rv64unwind/$1-$2
    [ -s "$T/ser.log" ] && { tr -d '\r' < "$T/ser.log" | sed 's/\x1b\[[0-9;?]*[A-Za-z]//g' | sed -n '/RV64UNWIND: start/,$p'; } || { grep -E 'error|undefined' "$T/build.log" | head -20; tail -3 "$T/qemu.log" 2> /dev/null; }
}
if [ $# -ge 1 ]; then one "$1" "${2:-O2}"; rc=$?; show "$1" "${2:-O2}"; exit $rc; fi
rc=0
for v in "lp64d O2" "lp64d O0" "lp64 O2" "lp64 O0"; do
    if one $v; then echo "$v: PASSED"; else echo "$v: FAILED"; show $v; rc=1; fi
done
exit $rc
