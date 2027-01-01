#!/usr/bin/env bash
# Link NT 5.1's kernel for ARM as XP's base\ntos\init makefiles link it: the libraries of the
# components (make-xplib.sh; ke, mm, kd64 and init of the kernel's own variant, the rest of
# the same) with the C run-time of the kernel (libcntpr.lib), the exports of ntoskrnl.src and of
# the machine (init\armdef.src) through the C preprocessor with the machine's defines, entry
# KiSystemStartup, and the imports of the HAL, the debugger transport (kdcom) and the boot
# video driver (bootvid) by their import libraries.
#
# Usage:  build/make-xpkernel.sh [up|mp]            # ntoskrnl.exe (up) or ntkrnlmp.exe (mp)
#         ALLOW_UNRESOLVED=1 build/make-xpkernel.sh # link what is there and list each symbol
#                                                   # still unresolved, with the objects naming it
# Output: obj/xp/kernel/<variant>/ntoskrnl.exe (ntkrnlmp.exe), its map and import library.
set -uo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. ./arch.sh
W="$(cd ../.. && pwd)"
VAR=${1:-up}

docker run --rm -e VAR="$VAR" -e ALLOW_UNRESOLVED="${ALLOW_UNRESOLVED:-0}" -v "$W/../nt35/msvc":/opt/msvc -v "$W/../nt35":/nt35:ro -v "$W/../XPSP1":/XPSP1:ro -v "$W":/work \
    -v "$W/../nt40/private":/work/private:ro -v "$W/../nt40/public":/work/public:ro -v "$W/../XPSP1":/work/nt:ro -v "$W/../w2k":/work/w2k:ro -v "$W/../ws03":/work/ws03:ro \
    -w /work/RASPI/build --entrypoint bash tenox7/msvc-arm32 -c '
set -u
. ./msvc.sh
V=$(bash xptree.sh) || exit 1
L=/work/RASPI/obj/xp/lib/base/ntos
OUT=/work/RASPI/obj/xp/kernel/$VAR; mkdir -p $OUT
NAME=ntoskrnl; [ $VAR = mp ] && NAME=ntkrnlmp
# the machine: its name for the linker, its exports, where the image is based, and the C run-time
# (ARM64: the kernel is loaded where the loader has memory and relocated there; the base is the start of
# KSEG0. Its C run-time is the libraries libcntpr.lib is made of but the floating point one,
# base/crts/fpw32/tran/nt, which is not ported to ARM64 yet.)
A=${PIXP_ARCH:-arm}; MACH=arm; DEFSRC=armdef.src; BASE=0x80400000; CRT=/work/RASPI/obj/libcntpr.lib
if [ $A != arm ]; then
  CRT=
  case $A in
    arm64) MACH=arm64; DEFSRC=arm64def.src; BASE=0xFFFFF80000800000 ;;
    riscv64) MACH=riscv64; DEFSRC=riscv64def.src; BASE=0xFFFFFFF000800000 ;;
    *) echo ">> no kernel for $A: its exports and base are to be named in make-xpkernel.sh"; exit 1 ;;
  esac
  for l in string convert hack helper misc startup stdio; do
    [ -f /work/RASPI/obj/xp/lib/base/crts/crtw32/$l/nt/$l.lib ] || { echo ">> no $l.lib: build/make-xplib.sh base/crts/crtw32/$l/nt"; exit 1; }
    CRT="$CRT /work/RASPI/obj/xp/lib/base/crts/crtw32/$l/nt/$l.lib"
  done
fi
DIR=/tmp/xpk; rm -rf $DIR; mkdir -p $DIR

# the libraries of KERNEL_LIBS (init\up\sources.cmn)
LIBS=
for c in arb cache config dbgk fsrtl fstub init io io/iomgr io/pnpmgr kd64 ke lpc mm ob po ps raw rtl se vdm verifier wmi perf ex; do
  l=$(ls $L/$c/$VAR/*.lib 2>/dev/null | head -1)
  [ -n "$l" ] || { echo ">> no library of $c ($VAR): build/make-xplib.sh base/ntos/$c/$VAR"; exit 1; }
  LIBS="$LIBS $l"
done
# and those of LINKLIBS outside base\ntos: the kernel library of the LSA and the kernel shim engine
for l in ds/security/base/lsa/client/kernel/lsakrnlp.lib windows/appcompat/sdbapi/kmode/sdbapint.lib; do
  [ -f /work/RASPI/obj/xp/lib/$l ] || { echo ">> no $l: build/make-xplib.sh $(dirname $l)"; exit 1; }
  LIBS="$LIBS /work/RASPI/obj/xp/lib/$l"
done

# the exports: ntoskrnl.src and the machine s, through the C preprocessor (makefile.inc)
MAC=$(bash srcmacro.sh /work/nt/base/ntos/init/$VAR/sources "*")
macro() { printf "%s\n" "$MAC" | sed -n "s/^$1=//p" | head -1; }
cat $V/base/ntos/init/ntoskrnl.src $V/base/ntos/init/$DEFSRC | tr -d "\032\r" > $DIR/$NAME.pp
cl -nologo -EP $(macro TARGET_DEFINES) $(macro C_DEFINES) -Tc $DIR/$NAME.pp 2> $DIR/$NAME.def.err | sed "/^\s*$/d" > $DIR/$NAME.def
[ ${PIPESTATUS[0]} -eq 0 ] || { echo ">> the exports of the kernel were not preprocessed: $(grep -m1 -iE "error|fatal" $DIR/$NAME.def.err | cut -c1-200)"; exit 1; }
# its import library first, as the makefile.inc of XP makes it (LIB -def), for the images that import from
# it (the HAL, kdcom, bootvid) to link before it does
lib -nologo -machine:$MACH -def:$DIR/$NAME.def -name:$NAME.exe -out:/work/RASPI/obj/xp/lib/$NAME.lib > $DIR/implib.err 2>&1 || { cat $DIR/implib.err; exit 1; }
# (and wdm.lib, which a WDM driver links in place of ntoskrnl.lib and hal.lib: the import libraries of
# both, the HAL once it is built; XP makes it of the subset wdm.h declares. With them the identifiers of
# wdmguid.lib, base\wdmdrv, once that is built, as its makefile.inc puts wdmguid.obj into wdm.lib: sysaudio and
# wdmaud.sys name GUID_DEVICE_INTERFACE_ARRIVAL and link wdm.lib alone)
WDMGUID=; [ ! -f /work/RASPI/obj/xp/lib/wdmguid.lib ] || WDMGUID=/work/RASPI/obj/xp/lib/wdmguid.lib
[ $VAR != up ] || [ ! -f /work/RASPI/obj/xp/lib/hal.lib ] || lib -nologo -machine:$MACH -out:/work/RASPI/obj/xp/lib/wdm.lib /work/RASPI/obj/xp/lib/ntoskrnl.lib /work/RASPI/obj/xp/lib/hal.lib $WDMGUID > $DIR/wdmlib.err 2>&1 || cat $DIR/wdmlib.err

# the import libraries of the images it imports from, where they are built
IMPS=
for i in hal kdcom bootvid; do [ -f /work/RASPI/obj/xp/lib/$i.lib ] && IMPS="$IMPS /work/RASPI/obj/xp/lib/$i.lib"; done

FORCE=; [ "$ALLOW_UNRESOLVED" = 1 ] && FORCE=-force:unresolved
# (lld, the linker of clang, stops after 20 errors)
LLD=; [ "${TOOLCHAIN:-}" != clang ] || LLD=-errorlimit:0
# the C run-time functions the components import (compiled with _DLL, as XP compiles them) that
# ntoskrnl.src does not export: included from libcntpr.lib, the imports bind to them in the image
CRTINC=; for s in _memicmp _wtoi _wtol iswdigit iswxdigit strtol wcstol; do CRTINC="$CRTINC -include:$s"; done
# the resources of init\ntoskrnl.rc: the messages of the bugchecks (nls\bugcodes.mc, through mc as
# nls\sources makes them, ANSI) and the bitmaps of the boot screen
RES=$DIR/res; mkdir -p $RES
bash /work/RASPI/tools/host.sh mc -h $RES -r $RES $V/base/ntos/nls/bugcodes.mc > $DIR/mc.err 2>&1 || { cat $DIR/mc.err; echo ">> mc bugcodes.mc failed"; exit 1; }
(cd $V/base/ntos/init && rc -nologo -I$RES -I$V/public/sdk/inc -I$V/public/sdk/inc/crt -DKERNEL_NAME=$NAME.exe -fo $DIR/$NAME.res ntoskrnl.rc) > $DIR/rc.err 2>&1 || { cat $DIR/rc.err; echo ">> rc ntoskrnl.rc failed"; exit 1; }
# (The constant sections go to .rdata, which stays: XP merged INITCONST into INIT, freed after the start,
# and the others into pageable code. The compiler of XP put only const variables into the section a
# "#pragma const_seg" names; the compiler of today puts the string literals of every function after the
# pragma there too, and se\token.c, for one, has const_seg("INITCONST") near its top and never ends it.
# NtImpersonateAnonymousToken then read a path of the registry out of memory that had been freed:
# STOP 0x50 in wcslen when a Remote Desktop client connected, ARM64 on a Pi 4 board, 2026-12-14.)
echo ">> linking $NAME.exe ($VAR)"
link -nologo -machine:$MACH -release -opt:ref,noicf -driver -subsystem:native -entry:KiSystemStartup -base:$BASE -nodefaultlib -version:5.01 -osversion:5.01 \
     -merge:PAGECONST=.rdata -merge:INITCONST=.rdata -merge:INITDATA=INIT -merge:PAGELKCONST=.rdata -merge:PAGEVRFY_CONST=.rdata \
     -debug -pdb:$OUT/$NAME.pdb -map:$OUT/$NAME.map -def:$DIR/$NAME.def -implib:$OUT/$NAME.lib -out:$OUT/$NAME.exe $FORCE $LLD $CRTINC \
     $LIBS $CRT $IMPS $DIR/$NAME.res > $DIR/link.err 2>&1
st=$?
cp $DIR/link.err $OUT/$NAME.link.err
if [ "$ALLOW_UNRESOLVED" = 1 ]; then
  # each unresolved symbol, once, with the number of objects that name it
  # (the exports of the .def first, then the image linked without them: the import library
  # is made first, and an export missing stops the link there)
  link -nologo -machine:$MACH -release -opt:ref,noicf -driver -subsystem:native -entry:KiSystemStartup -base:$BASE -nodefaultlib \
       -out:$DIR/nodef.exe -force:unresolved $LLD $LIBS $CRT $IMPS > $DIR/nodef.err 2>&1
  cat $DIR/link.err $DIR/nodef.err > $OUT/$NAME.link.err
  { grep -E "LNK2001|LNK2019" $DIR/link.err | sed -E "s/.*unresolved external symbol ([^ ]+).*/\1 (export)/"
    grep -E "LNK2001|LNK2019" $DIR/nodef.err | sed -E "s/.*unresolved external symbol ([^ ]+).*/\1/"; } | sort | uniq -c | sort -k2 > $OUT/$NAME.unresolved
  # (lld names a symbol once, with the objects below it)
  [ -z "$LLD" ] || cat $DIR/link.err $DIR/nodef.err | sed -nE "s/^lld-link: (error|warning): (<root>: )?undefined symbol: (__declspec\(dllimport\) )?/\2/p" | sort -u > $OUT/$NAME.unresolved
  echo "   $(wc -l < $OUT/$NAME.unresolved) symbols unresolved (obj/xp/kernel/$VAR/$NAME.unresolved)"
  grep -E "LNK2005|LNK1169|LNK2011|fatal|lld-link: error" $DIR/link.err | grep -v "undefined symbol" | head -20
  exit 0
fi
[ $st -eq 0 ] || { echo ">> LINK FAILED (obj/xp/kernel/$VAR/$NAME.link.err)"; grep -E "error|unresolved|undefined" $DIR/link.err | head -40; exit 1; }
ntver $OUT/$NAME.exe 5.01 > /dev/null
# (the resources stay after initialization, as the POST_BUILD_CMD of init\up\sources.cmn has it, "link -edit
# -section:.rsrc,!d": the linker marks the .rsrc of a -driver image discardable, the kernel frees every
# discardable section that follows INIT, and KeGetBugMessageText then faults in the middle of a bug check,
# whose screen stays blue and empty. Left out until 2026-12-10)
perl /work/RASPI/tools/pekeepsection.pl $OUT/$NAME.exe .rsrc || { echo ">> pekeepsection FAILED"; exit 1; }
echo "   wrote obj/xp/kernel/$VAR/$NAME.exe"
'
