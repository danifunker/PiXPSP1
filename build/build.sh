#!/usr/bin/env bash
# Build the ARC firmware with Microsoft C for ARM: the firmware (arcfw/arm) linked with the
# file systems of XP's boot library (base\boot\lib: fatboot with FAT32, cdfsboot, with the disk
# cache and range lists fatboot reads through, and nlsboot), the boot run-time library
# (bldrrtl.lib) and the C run-time (libcntpr.lib), laid out at 0x8000, where the Raspberry Pi
# firmware loads it: obj/arcfw.bin, and obj/arcfw.elf for QEMU.
#   The firmware shares the boot library's file table (BL_FILE_TABLE) and structure contexts,
# so all of it is compiled as XP's boot library is: its include path and defines, of XP's
# makefile.def (srcmacro.sh), from the view of the tree with the port's files in place
# (xptree.sh; the header pass first, xpgen.sh).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"

. "$(dirname "${BASH_SOURCE[0]}")/arch.sh"
docker run --rm -e CJ="${CJ:-4}" -v "$ROOT/../../nt35/msvc":/opt/msvc -v "$ROOT/../../nt35":/nt35:ro -v "$ROOT/../../XPSP1":/XPSP1:ro -v "$ROOT/../../XPSP1":/work/nt:ro -v "$ROOT/../../w2k":/work/w2k:ro -v "$ROOT/../../ws03":/work/ws03:ro -v "$ROOT/..":/work -v "$ROOT/../../nt40/private":/work/private:ro -v "$ROOT/../../nt40/public":/work/public:ro -w /work/RASPI/build --entrypoint bash tenox7/msvc-arm32 -c '
set -u
. /work/RASPI/build/msvc.sh
A=/work/RASPI/arcfw D=/work/RASPI/drivers
O=/work/RASPI/obj
bash $B/xpgen.sh || exit 1
V=$(bash $B/xptree.sh) || exit 1
L=$V/base/boot/lib
MAC=$(bash $B/srcmacro.sh /work/nt/base/boot/lib/daytona/sources "*")
macro() { printf "%s\n" "$MAC" | sed -n "s/^$1=//p" | head -1; }
inview() {
  local p=$(echo "$1" | tr "\\\\" /)
  case $p in /work/nt/*) echo $V/${p#/work/nt/} ;; /*) echo $p ;; *) echo $L/daytona/$p ;; esac
}
BLINCS=; for i in $(macro INCPATH1); do BLINCS="$BLINCS -I$(inview ${i#-I})"; done
COMPILER_WARNINGS=-FI$V/public/sdk/inc/warning.h
DIR=/tmp/fw; rm -rf $DIR; mkdir -p $DIR
INCS="-I$A/arm -I$D/bcmvideo -I$D/bcmeth -I$D/bcmwlan -I$D/bcmsound -I$L $BLINCS"
# (but _DLL: the firmware links the static C run-time)
DEFS="$(macro CDEFINES | sed "s/ -D_DLL=1//")"
fail=0
for s in main init mmu mailbox pcie jxvendor jxmemory fwio fwprint jxserial jxdisp jxkbd usb sdcard config fwload \
         jxenvir jxboot fwtime jxsysid jxreboot fwusa fwblmem arcdos_rt; do
  par ntcc $DIR/$s.obj $A/arm/$s.c $DEFS $INCS
done
# the file systems of the boot library, and what fatboot reads through
for s in fatboot cdfsboot blcache blrange nlsboot; do
  par ntcc $DIR/bl_$s.obj $L/$s.c $DEFS $INCS
done
# the USB host and its xHCI, shared with the keyboard and pointer port driver
ntcc $DIR/usbhost.obj $D/bcmusb/usbhost.c $DEFS -DUSB_FIRMWARE $INCS || fail=1
ntcc $DIR/xhci.obj $D/bcmusb/xhci.c $DEFS -DUSB_FIRMWARE $INCS || fail=1
# the VGA and 8514 OEM fonts of the display (the Jazz vgaoem.obj and 8514oem.obj)
perl ../tools/fon2fw.pl FwFont8x12 /work/private/ntos/w32/ntgdi/fonts/vgaoem.fon \
     FwFont10x20 /work/private/ntos/w32/ntgdi/fonts/8514oem.fon > $DIR/fwfonts.c
ntcc $DIR/fwfonts.obj $DIR/fwfonts.c $DEFS $INCS || fail=1
# arcdos is written to the ARC API of the ADK: its own headers only
ntcc $DIR/arcdos.obj $A/arcdos/arcdos.c -D_ARM_ -I$A/arcdos || fail=1
for s in start fwtrap; do ntas $DIR/$s.obj $A/arm/$s.asm -I$O/gen || fail=1; done
pwait; [ $PARFAIL -eq 0 ] || fail=1
[ $fail = 0 ] || exit 1
link -nologo -machine:arm -subsystem:native -entry:FwStart -base:0x10000 -fixed:no \
     -nodefaultlib -debug -pdb:$O/arcfw.pdb -map:$O/arcfw.map -out:$O/arcfw.exe $DIR/start.obj $(ls $DIR/*.obj | grep -v /start.obj) \
     $O/bldrrtl.lib $O/libcntpr.lib > $DIR/link.err 2>&1 || { cat $DIR/link.err; exit 1; }
bash /work/RASPI/tools/host.sh pe2img $O/arcfw.exe 0x8000 $O/arcfw.bin $O/arcfw.elf
'
