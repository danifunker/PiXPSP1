#!/usr/bin/env bash
# Build OSLOADER.EXE of NT 5.1 for ARM, the ARC program PINT's firmware starts to load the system,
# as XP's base\boot\bldr\makefile.inc links the RISC (Alpha) one: the loader (bldr.lib, of
# base\boot\bldr\daytona), the boot library (boot.lib, of base\boot\lib\daytona, with its ARM
# sources), the kernel library (ke.lib of base\ntos\ke\up: the configuration tree routines), the
# boot RTL (bldrrtl.lib), the boot configuration manager (bconfig.lib) and the C run-time
# (libcntpr.lib), fixed at 0x80600000 with entry BlOsLoader and the message table of msg.usa, made
# an ARC program image (link -rom: tools/pe2img -rom, as PINT's).
#
# On ARM64 the loader is an EFI program, as IA64's (makefile.inc: ia64ldr.efi): the same libraries and the
# EFI library (efi.lib, of base\boot\efi\daytona), no fixed base (the firmware loads it where it has
# memory, and the loader relocates itself to KSEG0: boot\efi\arm64\miscc.c), entry main. The one
# file of the kernel the loader calls (ke\config.c) is in its boot library until the kernel is built,
# and the C run-time is XP's own (base\crts, the libraries libcntpr.lib is made of).
#
# Usage:  build/make-xposloader.sh                       # -> obj/xp/image/OSLOADER.EXE (ARM64: osloader.efi)
#         ALLOW_UNRESOLVED=1 build/make-xposloader.sh    # link what resolves, list the rest
# Needs the libraries: build/make-xplib.sh base/boot/lib/daytona, base/boot/bldr/daytona,
# base/ntos/ke/up, base/ntos/rtl/boot, base/ntos/config/boot.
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
DIR=/tmp/xposl; rm -rf $DIR; mkdir -p $DIR $IMG
LIBS=
LIST="base/boot/bldr/daytona/bldr.lib base/boot/lib/daytona/boot.lib base/ntos/ke/up/ke.lib base/ntos/rtl/boot/bldrrtl.lib base/ntos/config/boot/bconfig.lib"
CRT=/work/RASPI/obj/libcntpr.lib
if [ $EFI = 1 ]; then
  LIST="base/boot/bldr/daytona/bldr.lib base/boot/lib/daytona/boot.lib base/boot/efi/daytona/efi.lib base/boot/tftplib/tftplib.lib base/ntos/rtl/boot/bldrrtl.lib base/ntos/config/boot/bconfig.lib"
  # (the libraries libcntpr.lib is made of, but the floating point one, base/crts/fpw32/tran/nt, which
  # is not ported to ARM64 yet and the loader does not need)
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

# the message table: osloader.rc with msg.rc and its binary, which mc made in bldr s $(O)
MSG=$V/base/boot/bldr/daytona/obj/$A
RES=
if [ -f $MSG/msg.rc ]; then
  (cd $MSG && rc -nologo -fo $DIR/msg.res msg.rc) > $DIR/rc.err 2>&1 && RES=$DIR/msg.res || { cat $DIR/rc.err; exit 1; }
fi

FORCE=; [ "$ALLOW_UNRESOLVED" = 1 ] && FORCE=-force:unresolved
# (what of the link is the machine: the ARC program at its fixed base, or the EFI program)
OUT=osloader.pe; LF="-machine:arm -subsystem:native -entry:BlOsLoader -base:0x80600000"
[ $EFI = 1 ] && { OUT=osloader.efi; LF="-machine:$A -subsystem:efi_application -entry:main -ignore:4049,4217"; }
# (RISC-V: clang and lld. The entry has another name, boot/efi/arm64/extern.h)
[ $A = riscv64 ] && LF="-machine:$A -subsystem:efi_application -entry:BlEfiMain"
# the C run-time functions the components of the loader import (compiled with _DLL): included from
# libcntpr.lib, the imports bind to them in the image (a first link names them)
link -nologo $LF -nodefaultlib -force:unresolved \
     -out:$DIR/probe.exe $LIBS $CRT > $DIR/probe.err 2>&1
CRTINC=$(grep -oE "__imp_[A-Za-z0-9_]+" $DIR/probe.err | sed "s/^__imp_//" | sort -u | sed "s/^/-include:/" | tr "\n" " ")
echo ">> linking osloader.exe"
link -nologo $LF -nodefaultlib -opt:noicf \
     -debug -pdb:$IMG/osloader.pdb -map:$IMG/osloader.map -out:$IMG/$OUT $FORCE $CRTINC \
     $LIBS $CRT $RES > $DIR/link.err 2>&1
st=$?
cp $DIR/link.err $IMG/osloader.link.err
grep -E "LNK2001|LNK2019|undefined symbol" $DIR/link.err | sed -E "s/.*(unresolved external|undefined) symbol:? ([^ ]+).*/\2/" | sort -u > $IMG/osloader.unresolved
if [ "$ALLOW_UNRESOLVED" = 1 ] || [ $st -ne 0 ]; then
  [ -s $IMG/osloader.unresolved ] && echo "   unresolved: $(tr "\n" " " < $IMG/osloader.unresolved)"
  grep -E "LNK1[0-9]+|LNK2005|error:" $DIR/link.err | grep -v "LNK1120\|undefined symbol" | head -10
fi
[ $st -eq 0 ] || { echo ">> LINK FAILED (obj/xp/image/osloader.link.err)"; exit 1; }
if [ $EFI = 1 ]; then echo "   wrote obj/xp/image/osloader.efi"; exit 0; fi
bash /work/RASPI/tools/host.sh pe2img -rom $IMG/osloader.pe $IMG/OSLOADER.EXE || exit 1
echo "   wrote obj/xp/image/OSLOADER.EXE"
'
