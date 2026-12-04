#!/usr/bin/env bash
# The test of the ARM64 loader: OSLOADER as the firmware's default boot file (\EFI\BOOT\BOOTAA64.EFI) on a
# FAT disk in QEMU's virt machine under EDK2, with a BOOT.INI, the SYSTEM hive of the 32-bit build, the NLS
# files and the font of the CD, and stand-ins for the kernel, the HAL, the debugger's DLL and two boot
# drivers (kernel.c, hal.c). The loader shows the menu, loads all of it, ends the firmware's boot services and enters the
# stand-in kernel, which checks what it was handed (ARM64.md, "The loader and what it hands the kernel")
# and reports on the serial port.
#   tools/a64ldr/run.sh        prints the report; exit 0 when it passed
#   A64LDR_QEMU="-device ramfb" tools/a64ldr/run.sh    more of QEMU's arguments (here a display, for the frame buffer)
# Needs build/local.conf (PIXP_BUILD), the loader in the ARM64 mirror (build/make-xposloader.sh there and
# what it names), the hive of the 32-bit mirror (build/make-xphive.sh) and qemu-system-aarch64 with its
# edk2-aarch64-code.fd.
set -uo pipefail
HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
. "$HERE/../../build/local.conf"
W6=$PIXP_BUILD/work64/RASPI
T=$PIXP_BUILD/tmp/a64ldr; S=$T/esp/WINDOWS/system32
mkdir -p "$T/esp/EFI/BOOT" "$S/config" "$T/out"
[ -f "$W6/obj/xp/image/osloader.efi" ] || { echo "a64ldr: no osloader.efi in the ARM64 mirror (build/make-xposloader.sh)"; exit 1; }
HIVE=$PIXP_BUILD/work/RASPI/obj/xp/hives/SYSTEM
[ -f "$HIVE" ] || { echo "a64ldr: no SYSTEM hive in the 32-bit mirror (build/make-xphive.sh)"; exit 1; }
CD=$PIXP_BUILD/xpcd/files
for f in c_1252.nls c_437.nls l_intl.nls vgaoem.fon; do
    [ -f "$CD/$f" ] || { echo "a64ldr: no $f of the CD in $CD"; exit 1; }
    cp "$CD/$f" "$S/"
done
# (the font of the console is where the hive names it)
mkdir -p "$T/esp/WINDOWS/SYSTEM" && mv "$S/vgaoem.fon" "$T/esp/WINDOWS/SYSTEM/"
cp "$HIVE" "$S/config/system"
cp "$W6/obj/xp/image/osloader.efi" "$T/esp/EFI/BOOT/BOOTAA64.EFI"
printf '[boot loader]\r\ntimeout=1\r\ndefault=multi(0)disk(0)rdisk(0)partition(1)\\WINDOWS\r\n[operating systems]\r\nmulti(0)disk(0)rdisk(0)partition(1)\\WINDOWS="PiXP on ARM64 (loader test)" /fastdetect\r\n' > "$T/esp/boot.ini"

mkdir -p "$W6/tools/a64ldr" && cp "$HERE/kernel.c" "$HERE/hal.c" "$W6/tools/a64ldr/"
cd "$W6/build" && . ./arch.sh
W="$(cd ../.. && pwd)"
docker run --rm -v "$W/../nt35/msvc":/opt/msvc -v "$W/../nt35":/nt35:ro -v "$W/../XPSP1":/XPSP1:ro -v "$W":/work \
    -v "$W/../nt40/private":/work/private:ro -v "$W/../nt40/public":/work/public:ro -v "$W/../XPSP1":/work/nt:ro -v "$W/../w2k":/work/w2k:ro -v "$W/../ws03":/work/ws03:ro \
    -v "$T/out":/out -w /work/RASPI/build --entrypoint bash tenox7/msvc-arm32 -c '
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
ntcc /tmp/kernel.obj /work/RASPI/tools/a64ldr/kernel.c $(macro CDEFINES) $INCS || { grep -E "error" /tmp/kernel.obj.err | head -20; exit 1; }
cl -nologo -c -Zl -GS- -O2 -Fo/tmp/hal.obj /work/RASPI/tools/a64ldr/hal.c > /out/hal.log 2>&1 || { cat /out/hal.log; exit 1; }
for d in hal kdcom; do
  link -nologo -dll -machine:arm64 -subsystem:native -entry:TestDllEntry -nodefaultlib -export:HalTestValue \
      -out:/out/$d.dll -implib:/out/$d.lib /tmp/hal.obj > /out/$d.link.log 2>&1 || { cat /out/$d.link.log; exit 1; }
done
# (a boot driver: the loader loads the file system driver of the boot partition and the drivers the hive
# starts at boot, here the one of the setup hive)
link -nologo -driver -machine:arm64 -subsystem:native -entry:TestDllEntry -nodefaultlib \
    -out:/out/driver.sys /tmp/hal.obj > /out/driver.link.log 2>&1 || { cat /out/driver.link.log; exit 1; }
link -nologo -machine:arm64 -subsystem:native -entry:KiSystemStartup -nodefaultlib -map:/out/ntoskrnl.map \
    -out:/out/ntoskrnl.exe /tmp/kernel.obj /out/hal.lib > /out/link.log 2>&1 || { grep -E "error|unresolved" /out/link.log | head -30; exit 1; }
' < /dev/null > "$T/build.log" 2>&1 || { cat "$T/build.log"; exit 1; }
cp "$T/out/ntoskrnl.exe" "$T/out/hal.dll" "$T/out/kdcom.dll" "$S/"
mkdir -p "$S/drivers" && for d in fastfat setupdd; do cp "$T/out/driver.sys" "$S/drivers/$d.sys"; done

rm -f "$T/ser.log"
timeout "${A64LDR_SECONDS:-120}" qemu-system-aarch64 -M virt -cpu cortex-a72 -m 1024 -bios /usr/local/share/qemu/edk2-aarch64-code.fd \
    -drive file=fat:rw:"$T/esp",format=raw,if=virtio -serial file:"$T/ser.log" -display none -no-reboot \
    -d int,cpu_reset -D "$T/qemu-int.log" ${A64LDR_QEMU:-} > "$T/qemu.log" 2>&1 &
Q=$!
for i in $(seq 1 "${A64LDR_SECONDS:-120}"); do grep -aq "A64LDR: \(PASSED\|FAILED\)" "$T/ser.log" 2> /dev/null && break; kill -0 $Q 2> /dev/null || break; sleep 1; done
kill $Q 2> /dev/null; wait $Q 2> /dev/null
tr -d '\r' < "$T/ser.log" | sed 's/\x1b\[[0-9;]*[A-Za-z]//g; s/\x1b\[=3h//g' | grep -av "^\s*$" | sed -n '/BdsDxe: starting/,$p' | cut -c1-200 | tail -${A64LDR_LINES:-90}
grep -aq "A64LDR: PASSED" "$T/ser.log"
