#!/usr/bin/env bash
# Build SETUPLDR of NT 5.1 for ARM, the ARC program that starts text setup, as XP's
# base\boot\setup\makefile.inc links it: the setup loader (setupldr.lib, of base\boot\setup\daytona),
# the boot library (boot.lib), the kernel library (ke.lib: the configuration tree routines), the boot
# RTL (bldrrtl.lib), the boot configuration manager (bconfig.lib), the boot security support of a
# network boot (bootssp.lib), rsa32.lib, the cabinet
# decompressor (fdi.lib, the port's: the setup card holds its files expanded) and the C run-time
# (libcntpr.lib), fixed at 0x80600000 (where the firmware loads its programs) with entry SlInit and
# the message table of msgs.usa, made an ARC program image (link -rom: tools/pe2img -rom).
#
# Usage:  build/make-xpsetupldr.sh                       # -> obj/xp/image/SETUPLDR
#         ALLOW_UNRESOLVED=1 build/make-xpsetupldr.sh    # link what resolves, list the rest
# Needs the libraries: build/make-xplib.sh base/boot/setup/daytona, and those of make-xposloader.sh.
set -uo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. ./arch.sh
W="$(cd ../.. && pwd)"

docker run --rm -e ALLOW_UNRESOLVED="${ALLOW_UNRESOLVED:-0}" -v "$W/../nt35/msvc":/opt/msvc -v "$W/../nt35":/nt35:ro -v "$W/../XPSP1":/XPSP1:ro -v "$W":/work \
    -v "$W/../nt40/private":/work/private:ro -v "$W/../nt40/public":/work/public:ro -v "$W/../XPSP1":/work/nt:ro -v "$W/../w2k":/work/w2k:ro -v "$W/../ws03":/work/ws03:ro \
    -w /work/RASPI/build --entrypoint bash tenox7/msvc-arm32 -c '
set -u
. ./msvc.sh
EFI=0; case $A in arm64|riscv64) EFI=1 ;; esac
V=$(bash xptree.sh) || exit 1
L=/work/RASPI/obj/xp/lib IMG=/work/RASPI/obj/xp/image
DIR=/tmp/xpsl; rm -rf $DIR; mkdir -p $DIR $IMG
LIBS=
LIST="base/boot/setup/daytona/setupldr.lib base/boot/lib/daytona/boot.lib base/ntos/ke/up/ke.lib base/ntos/rtl/boot/bldrrtl.lib base/ntos/config/boot/bconfig.lib base/boot/bootssp/boot/bootssp.lib ds/security/rsa32/rsa32.lib base/fdi/fdi.lib"
CRT=/work/RASPI/obj/libcntpr.lib
# (ARM64: an EFI program, setupldr.efi, as the loader of the system is, build/make-xposloader.sh: with the EFI
# library and the libraries libcntpr.lib is made of, and without a base of its own)
if [ $EFI = 1 ]; then
  LIST="base/boot/setup/daytona/setupldr.lib base/boot/lib/daytona/boot.lib base/boot/efi/daytona/efi.lib base/boot/tftplib/tftplib.lib base/ntos/rtl/boot/bldrrtl.lib base/ntos/config/boot/bconfig.lib base/boot/bootssp/boot/bootssp.lib ds/security/rsa32/rsa32.lib base/fdi/fdi.lib"
  CRT=
  for l in string convert hack helper misc startup stdio; do
    [ -f $L/base/crts/crtw32/$l/nt/$l.lib ] || { echo ">> no $l.lib: build/make-xplib.sh base/crts/crtw32/$l/nt"; exit 1; }
    CRT="$CRT $L/base/crts/crtw32/$l/nt/$l.lib"
  done
fi
for l in $LIST; do
  [ -f $L/$l ] || { echo ">> no $l: build/make-xplib.sh $(dirname $l)"; exit 1; }
  LIBS="$LIBS $L/$l"
done



# the message table: msgs.rc and its binary, which mc made in the setup loader s $(O)
MSG=$V/base/boot/setup/daytona/obj/$A
(cd $MSG && rc -nologo -fo $DIR/msgs.res msgs.rc) > $DIR/rc.err 2>&1 || { cat $DIR/rc.err; exit 1; }

FORCE=; [ "$ALLOW_UNRESOLVED" = 1 ] && FORCE=-force:unresolved
# the C run-time functions the components of the loader import (compiled with _DLL): included from
# libcntpr.lib, the imports bind to them in the image (a first link names them)
OUT=setupldr.pe; LF="-machine:arm -subsystem:native -entry:SlInit -base:0x80600000"
[ $EFI = 1 ] && { OUT=setupldr.efi; LF="-machine:$A -subsystem:efi_application -entry:main -ignore:4049,4217"; }
# (RISC-V: clang and lld. The entry has another name, boot/efi/arm64/extern.h)
[ $A = riscv64 ] && LF="-machine:$A -subsystem:efi_application -entry:BlEfiMain"
link -nologo $LF -nodefaultlib -force:unresolved \
     -out:$DIR/probe.exe $LIBS $CRT > $DIR/probe.err 2>&1
CRTINC=$(grep -oE "__imp_[A-Za-z0-9_]+" $DIR/probe.err | sed "s/^__imp_//" | sort -u | sed "s/^/-include:/" | tr "\n" " ")
echo ">> linking setupldr"
link -nologo $LF -nodefaultlib -opt:noicf \
     -debug -pdb:$IMG/setupldr.pdb -map:$IMG/setupldr.map -out:$IMG/$OUT $FORCE $CRTINC \
     $LIBS $CRT $DIR/msgs.res > $DIR/link.err 2>&1
st=$?
cp $DIR/link.err $IMG/setupldr.link.err
grep -E "LNK2001|LNK2019|undefined symbol" $DIR/link.err | sed -E "s/.*(unresolved external|undefined) symbol:? ([^ ]+).*/\2/" | sort -u > $IMG/setupldr.unresolved
if [ "$ALLOW_UNRESOLVED" = 1 ] || [ $st -ne 0 ]; then
  [ -s $IMG/setupldr.unresolved ] && echo "   unresolved: $(tr "\n" " " < $IMG/setupldr.unresolved)"
  grep -E "LNK1[0-9]+|LNK2005|error:" $DIR/link.err | grep -v "LNK1120\|undefined symbol" | head -10
fi
[ $st -eq 0 ] || { echo ">> LINK FAILED (obj/xp/image/setupldr.link.err)"; exit 1; }
if [ $EFI = 1 ]; then echo "   wrote obj/xp/image/setupldr.efi"; exit 0; fi
bash /work/RASPI/tools/host.sh pe2img -rom $IMG/setupldr.pe $IMG/SETUPLDR || exit 1
echo "   wrote obj/xp/image/SETUPLDR"
'
