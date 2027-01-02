#!/usr/bin/env bash
# The test of C++ exceptions on RISC-V 64: the run-time's handler as the build made it (base/crts/crtw32/eh/st), the
# compiler's tables, and the system's search and unwind (kernel/rtl/riscv64), with the sources of the test ehtest
# (ported/sdktools/ehtest). In QEMU under EDK2, in the harness of tools/rv64/unwind, without the system.
#   tools/rv64/cxxeh/run.sh [O2|O0]      no argument: both, side by side. Half a minute
# Needs build/get-clang-nt.sh, and base/crts/crtw32/eh/st and misc/st built for riscv64. Exit 0: passed.
set -uo pipefail
H=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd); . "$H/../../../scripts/common.sh"; R=$PIXP_REPO
B=$PIXP_BUILD/clang-nt/bin; FW=${RV64_FIRMWARE:-/usr/local/share/qemu}; RTL=$R/kernel/rtl/riscv64; U=$R/tools/rv64/unwind
L=$(pixp_mirror riscv64)/obj/xp/lib/base/crts/crtw32
one() {
    local T=$PIXP_BUILD/tmp/rv64cxxeh/$1 c f o Q; rm -rf "$T"; mkdir -p "$T/esp/EFI/BOOT"
    c="$B/clang --target=riscv64-pc-windows-msvc -march=rv64gc -mabi=lp64d -$1 -fms-extensions -fms-compatibility -fms-compatibility-version=13.10 -fno-strict-aliasing -ffreestanding -fasynchronous-unwind-tables -DNTOS_KERNEL_RUNTIME -DWORK=1 -DCXX_TEST -w -I$T"
    { $c -I$U -I$RTL -I$R/kernel/inc -I$R/ported/base/published -fno-integrated-as -S -o "$T/offsets.out" "$U/offsets.c" && sed -n 's/^[[:space:]]*->\([A-Za-z_0-9]*\) \(.*\)$/#define \1 \2/p' "$T/offsets.out" > "$T/ksriscv64.h" || return 1
    for f in "$U/test.c" "$U/testa.s" "$H/glue.c" "$RTL"/{vunwind.c,exdsptch.c,chandler.c,raise.c,restore.c,capture.s,xcptmisc.s,chkstk.s}; do
        o=$T/$(basename "${f%.*}").obj; case $f in *.s) set -- -x assembler-with-cpp ;; *) set -- -fms-volatile ;; esac
        $c -I$U -I$RTL -I$R/kernel/inc -I$R/ported/base/published "$@" -c -o "$o" "$f" || return 1
    done
    $c -I"$H" -fexceptions -fcxx-exceptions -fasync-exceptions -fno-ms-cxx-eh4 -frtti -c -o "$T/ehtest.obj" "$R/ported/sdktools/ehtest/ehtest.cpp" || return 1
    "$B/lld-link" -nologo -machine:riscv64 -subsystem:efi_application -entry:EfiMain -nodefaultlib -map:"$T/test.map" -out:"$T/esp/EFI/BOOT/BOOTRISCV64.EFI" "$T"/*.obj "$L"/{eh,misc,heap,string}/st/*.lib || return 1; } > "$T/build.log" 2>&1
    cp "$FW/edk2-riscv-vars.fd" "$T/vars.fd"; cp "$FW/edk2-riscv-code.fd" "$T/code.fd"
    pixp_slot || return 1
    timeout 60 qemu-system-riscv64 -M virt -cpu rv64,sv48=off,sv57=off,v=off -m 512 -drive if=pflash,unit=0,format=raw,readonly=on,file="$T/code.fd" -drive if=pflash,unit=1,format=raw,file="$T/vars.fd" \
        -drive file=fat:rw:"$T/esp",format=raw,if=none,id=d -device virtio-blk-device,drive=d -serial file:"$T/ser.log" -display none -no-reboot > "$T/qemu.log" 2>&1 &
    Q=$!
    for i in $(seq 1 110); do grep -aq "RV64UNWIND: \(PASSED\|FAILED\)" "$T/ser.log" 2> /dev/null && break; kill -0 $Q 2> /dev/null || break; sleep 0.5; done
    kill $Q 2> /dev/null; wait $Q 2> /dev/null
    grep -aq "RV64UNWIND: PASSED" "$T/ser.log" 2> /dev/null
}
o=("$@"); [ $# -gt 0 ] || o=(O2 O0); p=(); rc=0
for v in "${o[@]}"; do one $v & p+=($!); done
for i in "${!o[@]}"; do
    if wait ${p[i]}; then echo "cxxeh ${o[i]}: PASSED"; else rc=1; echo "cxxeh ${o[i]}: FAILED"; T=$PIXP_BUILD/tmp/rv64cxxeh/${o[i]}
        if [ -s "$T/ser.log" ]; then tr -d '\r' < "$T/ser.log" | sed 's/\x1b\[[0-9;?]*[A-Za-z]//g' | sed -n '/RV64UNWIND: start/,$p'; else grep -E 'error|undefined' "$T/build.log" | head -30; fi; fi
done
exit $rc
