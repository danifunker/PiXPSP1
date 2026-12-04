#!/usr/bin/env bash
# The test of the ARM64 run-time library's exception handling (test.c): built in the ARM64 build mirror
# against its ntosrtl.lib (build base/ntos/rtl/up there first), and run in QEMU's virt machine under EDK2.
#   tools/a64unwind/run.sh        prints the test's output; exit 0 when it passed
# Needs build/local.conf (PIXP_BUILD) and qemu-system-aarch64 with its edk2-aarch64-code.fd.
set -uo pipefail
HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
. "$HERE/../../build/local.conf"
W6=$PIXP_BUILD/work64/RASPI
T=$PIXP_BUILD/tmp/a64unwind; mkdir -p "$T/esp/EFI/BOOT"
[ -f "$W6/obj/xp/lib/base/ntos/rtl/up/ntosrtl.lib" ] || { echo "a64unwind: no ntosrtl.lib in the ARM64 mirror"; exit 1; }
mkdir -p "$W6/tools/a64unwind" && cp "$HERE/test.c" "$W6/tools/a64unwind/"
cd "$W6/build" && . ./arch.sh
W="$(cd ../.. && pwd)"
docker run --rm -v "$W/../nt35/msvc":/opt/msvc -v "$W/../nt35":/nt35:ro -v "$W/../XPSP1":/XPSP1:ro -v "$W":/work \
    -v "$W/../nt40/private":/work/private:ro -v "$W/../nt40/public":/work/public:ro -v "$W/../XPSP1":/work/nt:ro -v "$W/../w2k":/work/w2k:ro -v "$W/../ws03":/work/ws03:ro \
    -v "$T":/out -w /work/RASPI/build --entrypoint bash tenox7/msvc-arm32 -c '
set -u
. ./msvc.sh > /tmp/msvc.log 2>&1
V=$(bash xptree.sh) || exit 1
D=/work/nt/base/ntos/rtl/up VD=$V/base/ntos/rtl/up
MAC=$(bash srcmacro.sh $D/sources "*")
macro() { printf "%s\n" "$MAC" | sed -n "s/^$1=//p" | head -1; }
inview() { local p=$(echo "$1" | tr "\\\\" /); case $p in /work/nt/*) echo $V/${p#/work/nt/} ;; /*) echo $p ;; *) echo $VD/$p ;; esac; }
INCS="-I$V/base/ntos/rtl"; for i in $(macro INCPATH1); do INCS="$INCS -I$(inview ${i#-I})"; done
CLOPTS="-nologo -c -Zl -Zp8 -Zc:wchar_t- -GS- -Gy -O2 -Oy- -W3 -GR-"
COMPILER_WARNINGS=
ntcc /tmp/test.obj /work/RASPI/tools/a64unwind/test.c $(macro CDEFINES) $INCS || { grep -E "error" /tmp/test.obj.err | head -20; exit 1; }
link -nologo -machine:arm64 -subsystem:efi_application -entry:EfiMain -nodefaultlib -map:/out/test.map \
    -out:/out/esp/EFI/BOOT/BOOTAA64.EFI /tmp/test.obj /work/RASPI/obj/xp/lib/base/ntos/rtl/up/ntosrtl.lib > /out/link.log 2>&1 || { grep -E "error|unresolved" /out/link.log | head -30; exit 1; }
' < /dev/null > "$T/build.log" 2>&1 || { cat "$T/build.log"; exit 1; }
rm -f "$T/ser.log"
timeout 90 qemu-system-aarch64 -M virt -cpu cortex-a72 -m 512 -bios /usr/local/share/qemu/edk2-aarch64-code.fd \
    -drive file=fat:rw:"$T/esp",format=raw,if=virtio -serial file:"$T/ser.log" -display none -no-reboot > "$T/qemu.log" 2>&1 &
Q=$!
for i in $(seq 1 85); do grep -aq "A64UNWIND: \(PASSED\|FAILED\)" "$T/ser.log" 2> /dev/null && break; kill -0 $Q 2> /dev/null || break; sleep 1; done
kill $Q 2> /dev/null; wait $Q 2> /dev/null
tr -d '\r' < "$T/ser.log" | sed -n '/A64UNWIND: start/,$p' | sed 's/\x1b\[[0-9;]*[A-Za-z]//g'
grep -aq "A64UNWIND: PASSED" "$T/ser.log"
