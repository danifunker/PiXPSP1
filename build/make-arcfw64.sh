#!/usr/bin/env bash
# Build the ARC firmware of the Raspberry Pi 4 for ARM64: obj/arcfw64.bin, which the Pi's GPU firmware
# loads at 0x80000 (config.txt: arm_64bit=1, kernel=arcfw64.bin) and QEMU's raspi4b takes as -kernel.
#   It is the firmware of the 32-bit card (build/build.sh, arcfw/arm) compiled for ARM64: a source of
# arcfw/arm64 takes the place of the one of the same name in arcfw/arm (the entry, the traps, the page
# tables), and the rest is shared. It links the file systems of XP's boot library, the boot run-time
# library and the C run-time, as the 32-bit one does, from the libraries of the ARM64 build
# (build/make-xplib.sh base/boot/lib/daytona, base/ntos/rtl/boot, base/crts/crtw32/*/nt).
#
# Usage (in the ARM64 mirror, pixp-build/work64/RASPI/build):
#   bash make-arcfw64.sh              # compile and link
#   CHECK=1 bash make-arcfw64.sh      # compile only: each source and its first errors (CC_ERRS=n)
set -uo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. ./arch.sh
W="$(cd ../.. && pwd)"

docker run --rm -e CJ="${CJ:-4}" -e CHECK="${CHECK:-0}" -e CC_ERRS="${CC_ERRS:-3}" -v "$W/../nt35/msvc":/opt/msvc -v "$W/../nt35":/nt35:ro -v "$W/../XPSP1":/XPSP1:ro -v "$W":/work \
    -v "$W/../nt40/private":/work/private:ro -v "$W/../nt40/public":/work/public:ro -v "$W/../XPSP1":/work/nt:ro -v "$W/../w2k":/work/w2k:ro -v "$W/../ws03":/work/ws03:ro \
    -w /work/RASPI/build --entrypoint bash tenox7/msvc-arm32 -c '
set -u
. ./msvc.sh
[ $A = arm64 ] || { echo ">> make-arcfw64.sh builds in the ARM64 mirror only"; exit 1; }
F=/work/RASPI/arcfw D=/work/RASPI/drivers
O=/work/RASPI/obj XL=/work/RASPI/obj/xp/lib
bash $B/xpgen.sh || exit 1
V=$(bash xptree.sh) || exit 1
L=$V/base/boot/lib
MAC=$(bash $B/srcmacro.sh /work/nt/base/boot/lib/daytona/sources "*")
macro() { printf "%s\n" "$MAC" | sed -n "s/^$1=//p" | head -1; }
inview() {
  local p=$(echo "$1" | tr "\\\\" /)
  case $p in /work/nt/*) echo $V/${p#/work/nt/} ;; /*) echo $p ;; *) echo $L/daytona/$p ;; esac
}
BLINCS=; for i in $(macro INCPATH1); do BLINCS="$BLINCS -I$(inview ${i#-I})"; done
COMPILER_WARNINGS=-FI$V/public/sdk/inc/warning.h
DIR=/tmp/fw64; rm -rf $DIR; mkdir -p $DIR
INCS="-I$F/arm64 -I$F/arm -I$D/bcmvideo -I$D/bcmeth -I$D/bcmwlan -I$D/bcmsound -I$L $BLINCS"
# (but _DLL: the firmware links the static C run-time)
DEFS="$(macro CDEFINES | sed "s/ -D_DLL=1//")"
# (fwwarn.h: C4312, an unsigned 32-bit value made a pointer, is no error in the firmware)
# (ARC_SYSTEM_BLOCK: the system parameter block address selected at startup, arc.h)
DEFS="$DEFS -FI$F/arm64/fwwarn.h -DARC_SYSTEM_BLOCK=FwArcBlock"
# (a source of arcfw/arm64 in place of the one of arcfw/arm)
src() { if [ -f $F/arm64/$1.c ]; then echo $F/arm64/$1.c; else echo $F/arm/$1.c; fi; }
fail=0
for s in main init mmu mailbox pcie nvme jxvendor jxmemory fwio fwprint jxserial jxdisp jxkbd usb sdcard config fwload fwefi \
         jxenvir jxboot fwtime jxsysid jxreboot fwusa fwblmem arcdos_rt; do
  par ntcc $DIR/$s.obj $(src $s) $DEFS $INCS
done
# the file systems of the boot library, and what fatboot reads through
for s in fatboot cdfsboot blcache blrange nlsboot; do
  par ntcc $DIR/bl_$s.obj $L/$s.c $DEFS $INCS
done
# the USB host and its xHCI, shared with the keyboard and pointer port driver
par ntcc $DIR/usbhost.obj $D/bcmusb/usbhost.c $DEFS -DUSB_FIRMWARE $INCS
par ntcc $DIR/xhci.obj $D/bcmusb/xhci.c $DEFS -DUSB_FIRMWARE $INCS
# the VGA and 8514 OEM fonts of the display (the Jazz vgaoem.obj and 8514oem.obj)
perl ../tools/fon2fw.pl FwFont8x12 /work/private/ntos/w32/ntgdi/fonts/vgaoem.fon \
     FwFont10x20 /work/private/ntos/w32/ntgdi/fonts/8514oem.fon > $DIR/fwfonts.c
par ntcc $DIR/fwfonts.obj $DIR/fwfonts.c $DEFS $INCS
# arcdos is written to the ARC API of the ADK: its own headers only
par ntcc $DIR/arcdos.obj $F/arcdos/arcdos.c -D_ARM64_ -I$F/arcdos
pwait; [ $PARFAIL -eq 0 ] || fail=1
for s in start fwtrap; do ntas $DIR/$s.obj $F/arm64/$s.asm -I$V/base/ntos/inc -I$V/public/sdk/inc || fail=1; done
echo "   $PAROK sources of the firmware compiled, $PARFAIL not"
if [ "$CHECK" = 1 ]; then
  for e in $DIR/*.obj.err; do
    n=$(grep -c -E "error|fatal" $e); [ $n = 0 ] || echo "   $(basename $e .obj.err): $n errors"
  done
  exit $fail
fi
[ $fail = 0 ] || exit 1
CRT=
for l in string convert hack helper misc startup stdio; do
  [ -f $XL/base/crts/crtw32/$l/nt/$l.lib ] || { echo ">> no $l.lib: build/make-xplib.sh base/crts/crtw32/$l/nt"; exit 1; }
  CRT="$CRT $XL/base/crts/crtw32/$l/nt/$l.lib"
done
# (the linker bases no image of ARM64 below 4 GB, LNK1355: pe2img moves it to where it is loaded)
link -nologo -machine:arm64 -subsystem:native -entry:FwStart -base:0x100000000 -fixed:no \
     -nodefaultlib -debug -pdb:$O/arcfw64.pdb -map:$O/arcfw64.map -out:$O/arcfw64.exe $DIR/start.obj $(ls $DIR/*.obj | grep -v /start.obj) \
     $XL/base/ntos/rtl/boot/bldrrtl.lib $CRT > $DIR/link.err 2>&1 || { grep -E "error|LNK" $DIR/link.err | head -40; exit 1; }
bash /work/RASPI/tools/host.sh pe2img $O/arcfw64.exe 0x80000 $O/arcfw64.bin || exit 1
ls -l $O/arcfw64.bin | sed "s/^/   /"
'
