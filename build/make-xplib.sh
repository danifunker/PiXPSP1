#!/usr/bin/env bash
# Build a component of the XP tree with Microsoft C for ARM, as XP's build.exe and
# makefile.def build it: srcmacro.sh reads the component as nmake does (makefile.def and
# makefile.plt of the port with the ARM machine, armmk.inc, the component's sources and the
# port's arm\sources), giving TARGETNAME, SOURCES and ARM_SOURCES, the include path
# makefile.def makes (INCPATH1), its defines (CDEFINES, ASM_DEFINES) and forced include
# (COMPILER_WARNINGS). The sources and headers are read from the view of the tree with the
# port's files in place (xptree.sh). The objects of $(O) (obj\arm: those the component's
# makefile.inc generates) come from the build of the component's generated files.
# Output: obj/xp/lib/<component>/<targetname>.lib.
#
# A component that makes an image (TARGETTYPE HAL, DRIVER, EXPORT_DRIVER, MINIPORT, DYNLINK, PROGRAM) is
# linked as makefile.def links it: its import library from its DLLDEF (LIB -def, as XP's pass 1
# makes it, so images that import from each other build in any order) in obj/xp/lib/<name>.lib,
# the image with the libraries of TARGETTYPE and TARGETLIBS built here (found by name in obj/xp/lib
# and obj/xp/kernel/up), in obj/xp/image/. ALLOW_UNRESOLVED=1 links what resolves and lists the
# rest (obj/xp/image/<name>.unresolved).
#
# Usage:  build/make-xplib.sh base/ntos/rtl/up
#         ARMSTUB=1 build/make-xplib.sh base/ntos/ke/up   # the ARM sources the port does not have
#                                                        # yet are left out (phase 0), and named
#         ONLY="string.c wait.c" build/make-xplib.sh ...  # those sources alone, their messages in
#                                                        # full (no library)
#         KEEP=1 build/make-xplib.sh ...                 # the objects too, in obj/xp/objs/<component>
set -uo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
W="$(cd ../.. && pwd)"
COMP=${1:?usage: make-xplib.sh COMPONENT (of the XP tree: base/ntos/rtl/up)}

docker run --rm -e CJ="${CJ:-4}" -e COMP="$COMP" -e ARMSTUB="${ARMSTUB:-0}" -e ONLY="${ONLY:-}" -e KEEP="${KEEP:-0}" -e ALLOW_UNRESOLVED="${ALLOW_UNRESOLVED:-0}" -v "$W/../nt35/msvc":/opt/msvc -v "$W/../nt35":/nt35:ro -v "$W/../XPSP1":/XPSP1:ro -v "$W":/work \
    -v "$W/../nt40/private":/work/private:ro -v "$W/../nt40/public":/work/public:ro -v "$W/../XPSP1":/work/nt:ro -v "$W/../w2k":/work/w2k:ro \
    -w /work/RASPI/build --entrypoint bash tenox7/msvc-arm32 -c '
set -u
. ./msvc.sh
bash xpgen.sh || exit 1
V=$(bash xptree.sh) || exit 1
D=/work/nt/$COMP VD=$V/$COMP
MAC=$(bash srcmacro.sh $D/sources "*")
macro() { printf "%s\n" "$MAC" | sed -n "s/^$1=//p" | head -1; }
NAME=$(macro TARGETNAME | tr -d " ")
TT=$(macro TARGETTYPE | tr -d " ")
case $TT in LIBRARY|HAL|DRIVER|EXPORT_DRIVER|MINIPORT|DYNLINK|PROGRAM) ;; *) echo ">> $COMP: TARGETTYPE $TT is not built yet"; exit 1 ;; esac

# a path of the component (relative to its directory) or of the tree, in the view, each of its
# names found whatever its case, as NT finds it (the makefiles of XP write public\internal\DS)
case_path() {
  local p=$1 r= c n
  [ -e "$p" ] && { echo "$p"; return; }
  case $p in /*) r=/ ;; esac
  for c in $(echo "$p" | tr / " "); do
    if [ -e "$r$c" ]; then r="$r$c/"
    else n=$(ls "${r:-.}" 2>/dev/null | grep -ixF "$c" | head -1); r="$r${n:-$c}/"; fi
  done
  echo "${r%/}"
}
inview() {
  local p=$(echo "$1" | tr "\\\\" /)
  case $p in /work/nt/*) p=$V/${p#/work/nt/} ;; /work/nt) p=$V ;; /*) ;; *) p=$VD/$p ;; esac
  case_path "$p"
}
# the -I of GLOBAL_C_FLAGS of the machine (i386mk.inc, ia64mk.inc: -Ii386\ -I. before INCPATH1: the
# directory of the machine and that of the component, where <partmgr.h> is), and those of makefile.def, in the
# view; the forced include of COMPILER_WARNINGS too
INCS="-I$VD/arm -I$VD"; for i in $(macro INCPATH1); do INCS="$INCS -I$(inview ${i#-I})"; done
CW=; for i in $(macro COMPILER_WARNINGS); do case $i in -FI*|/FI*) CW="$CW -FI$(inview ${i#??I})" ;; *) CW="$CW $i" ;; esac; done
COMPILER_WARNINGS=$CW
CDEFS=$(macro CDEFINES)
ADEFS="$(macro ASM_DEFINES)"
# the options of makefile.def (armmk.inc STDFLAGS: /Zp8, /Gy, /W3, string pooling) on the compiler
# of today: no default libraries, wchar_t as NT unsigned short, no security checks, the C++ of VC7
CLOPTS="-nologo -c -Zl -Zp8 -Zc:wchar_t- -Zc:forScope- -GS- -Gy -O2 -Oy- -Z7 -W3 -GR- -Zc:sizedDealloc- -Zc:threadSafeInit- $(macro STRING_POOLING)"

DIR=/tmp/xplib; rm -rf $DIR; mkdir -p $DIR
OUT=/work/RASPI/obj/xp/lib/$COMP; mkdir -p $OUT

# Pass 0: what the makefile.inc of the component makes for its sources, by its rules
# (..\error.c: $(O)\error.h, of generr.obj), in $(O) of the component in the view (obj\arm, on its
# include path), made anew each build; an object of no recipe is compiled from its source
# (nmk_obj: nmake inference rule), as the sources are
MK=$(ls $VD 2>/dev/null | grep -ix makefile.inc | head -1)
if [ -n "$MK" ]; then
  O=$VD/obj/arm W=$DIR/nmk
  rm -rf $O; mkdir -p $O $W
  MACROS=$(printf "%s\n" "$MAC" | grep -E "^[A-Z0-9_]+=/work/nt([\\\\/]|$)" | grep -vE "^(O|BASEDIR)=" | sed -E "s#=/work/nt#=$V#; s#\\\\#/#g")
  MACROS="$MACROS
C_PREPROCESSOR=cl -nologo -EP -Tc"
  # (and those of the machine its rules name: $(O)\sysstubs.$(ASM_SUFFIX), ..\$(TARGET_DIRECTORY)\table.stb)
  MACROS="$MACROS
$(printf "%s\n" "$MAC" | grep -E "^(ASM_SUFFIX|ASM_INCLUDE_SUFFIX|TARGET_DIRECTORY|TARGET_BRACES)=")"
  # (and the names of its targets and what their recipes take: the DLLDEF of ntdll, made by
  # TARGET_CPP /EP with CDEFINES)
  MACROS="$MACROS
$(printf "%s\n" "$MAC" | grep -E "^(TARGETNAME|DLLDEF|CDEFINES)=" | tr "\\\\" / | sed "s|^DLLDEF=obj/arm/|DLLDEF=$O/|")
TARGET_CPP=cl"
  nmk_obj() { ntcc "$1" "$2" $CDEFS $INCS || { grep -m3 -E "error" "$1.err" >&2; return 1; }; }
  . ./xpnmk.sh
  for s in $(macro SOURCES) $(macro ARM_SOURCES); do
    t=$(echo $s | tr "\\\\" /)
    # (a source of $(O) is itself made: $(O)\sysstubs.asm of ke, by gensrv)
    case $t in obj/arm/*) run ${COMP} $MK $O/${t#obj/arm/} $O || { echo "   pass 0 failed: $t"; exit 1; }; echo "   pass 0: $t";
      # (a message file then through mc, as build.exe compiles a .mc of SOURCES: its header and
      # message table in $(O), PASS0_HEADERDIR and PASS0_SOURCEDIR)
      case $t in *.mc) bash /work/RASPI/tools/host.sh mc -h $O -r $O $O/${t#obj/arm/} > $W/mc.log 2>&1 || { cat $W/mc.log; echo "   pass 0 failed: mc $t"; exit 1; }; echo "   pass 0: mc $t" ;; esac
      continue ;; esac
    NMK_RULE=1 nmk ${COMP} $MK "$t" $O > /dev/null || continue
    for d in $(NMK_DEPS=1 nmk ${COMP} $MK "$t" $O | tr -s " \t" "\n\n"); do
      case $d in $O/*) run ${COMP} $MK $d $O || { echo "   pass 0 failed: $d"; exit 1; } ; echo "   pass 0: ${d#$VD/}" ;; esac
    done
  done
  # and the targets of NTTARGETFILE0 (the .def of ntdll, which its makefile.inc makes)
  for t in $(macro NTTARGETFILE0); do
    t=$(echo $t | tr "\\\\" /)
    case $t in obj/arm/*) run ${COMP} $MK $O/${t#obj/arm/} $O || { echo "   pass 0 failed: $t"; exit 1; }; echo "   pass 0: $t" ;; esac
  done
fi
# the message files of SOURCES in the directory of the component, as makefile.def compiles them
# (.mc{$(PASS0_HEADERDIR)}.h: mc -h PASS0_HEADERDIR -r MC_SOURCEDIR): the header and message table
# where the sources include them (ftlog.h of ftdisk), that directory on the include path
for s in $(macro SOURCES); do
  case $s in *.[Mm][Cc]) ;; *) continue ;; esac
  case $(echo $s | tr "\\\\" /) in obj/*) continue ;; esac
  HD=$(macro PASS0_HEADERDIR | tr -d " "); HD=$(inview ${HD:-.}); SD=$(macro PASS0_SOURCEDIR | tr -d " "); SD=$(inview ${SD:-.})
  mkdir -p $HD $SD
  bash /work/RASPI/tools/host.sh mc -h $HD -r $SD $(inview $s) > $DIR/mc.log 2>&1 || { cat $DIR/mc.log; echo "   mc $s failed"; exit 1; }
  echo "   mc $s"
  INCS="-I$HD $INCS"
done
echo ">> compiling $COMP ($NAME.lib)"
one() {
  local f=$1 b=$(basename "${1%.*}" | tr A-Z a-z)
  case $f in
  *.asm) ntas $DIR/${b}_asm.obj $f $CDEFS $ADEFS $INCS ;;
  *) ntcc $DIR/$b.obj $f $CDEFS $INCS ;;
  esac
}
skipped=
for s in $(macro SOURCES) $(macro ARM_SOURCES); do
  case $s in *.[Cc]|*.[Cc][Pp][Pp]|*.[Cc][Xx][Xx]|*.[Aa][Ss][Mm]) ;; *) continue ;; esac
  [ -z "$ONLY" ] || case " $ONLY " in *" $(basename $(echo $s | tr "\\\\" /)) "*) ;; *) continue ;; esac
  f=$(inview $s)
  # (the file of that name whatever its case, as NT finds it)
  [ -f "$f" ] || { n=$(ls "$(dirname $f)" 2>/dev/null | grep -ixF "$(basename $f)" | head -1) && f=$(dirname $f)/$n; }
  if [ ! -f "$f" ]; then
    case "$ARMSTUB: $(macro ARM_SOURCES) " in 1:*" $s "*) skipped="$skipped $(basename $s)"; continue ;; esac
    echo "   no source $s"; touch $DIR/missing; continue
  fi
  par one $f
done
pwait
# (KEEP=1: the objects, in obj/xp/objs/<component>)
[ "${KEEP:-0}" = 1 ] && { mkdir -p /work/RASPI/obj/xp/objs/$COMP; cp $DIR/*.obj /work/RASPI/obj/xp/objs/$COMP/; }
# (ONLY: the messages of each, the first errors)
[ -z "$ONLY" ] || for e in $DIR/*.err; do [ -s $e ] && { echo "--- $(basename $e .obj.err)"; grep -E "error|warning C4013|warning C40(20|24|28|47)|warning C4133" $e | head -${ERRS:-15}; }; done
[ -z "$skipped" ] || echo "   ARM sources not yet in the port (ARMSTUB):$skipped"
echo "   $PAROK compiled, $PARFAIL failed$([ -e $DIR/missing ] && echo ", sources missing")"
[ $PARFAIL -eq 0 ] && [ ! -e $DIR/missing ] || exit 1
[ -z "$ONLY" ] || exit 0
[ $TT = LIBRARY ] && { ntlib $OUT/$NAME.lib $DIR/*.obj && echo "   wrote ${OUT#/work/RASPI/}/$NAME.lib"; exit; }

# An image (makefile.def): its import library from its DLLDEF, then the image, linked native with
# the libraries it names that are built here
ntlib $DIR/objs.lib $DIR/*.obj || exit 1
IL=/work/RASPI/obj/xp/lib IMG=/work/RASPI/obj/xp/image; mkdir -p $IMG
case $TT in HAL|DYNLINK) EXT=dll ;; PROGRAM) EXT=exe ;; *) EXT=sys ;; esac
# (the extension by the type: TARGETEXT is lib outside the DLL pass of XP)
DEFA=
DEF=$(macro DLLDEF | tr -d " "); DEF=${DEF/\$(@B)/$NAME}
# (the default of makefile.def, $(@B).def, names no file for a driver that exports nothing; a .def
# of $(O) is made by the rule of makefile.def from the .src of its name: class.src, wmilib.src)
DEFF=; [ -n "$DEF" ] && DEFF=$(inview $DEF)
if [ -n "$DEF" ] && [ ! -f "$DEFF" ]; then
  DEFF=$(ls $VD/* 2>/dev/null | grep -ixF "$VD/$(basename $(echo $DEF | tr "\\\\" /) .def).src" | head -1)
fi
if [ -n "$DEFF" ] && [ -f "$DEFF" ]; then
  # (through the C preprocessor with the defines of the machine when it has directives: hal.src)
  tr -d "\r\032" < "$DEFF" > $DIR/$NAME.pp
  if grep -q "^ *#" $DIR/$NAME.pp || case $DEFF in *.[Ss][Rr][Cc]) true ;; *) false ;; esac; then
    cl -nologo -EP $CDEFS -Tc $DIR/$NAME.pp 2> /dev/null | sed "/^\s*$/d" > $DIR/$NAME.def
  else
    cp $DIR/$NAME.pp $DIR/$NAME.def
  fi
  lib -nologo -machine:arm -def:$DIR/$NAME.def -name:$NAME.$EXT -out:$IL/$NAME.lib > $DIR/implib.err 2>&1 || { cat $DIR/implib.err; exit 1; }
  echo "   wrote obj/xp/lib/$NAME.lib (import library)"
  DEFA=-def:$DIR/$NAME.def
fi
LIBS=
# the libraries makefile.def gives the type (TARGETLIB: a driver ntoskrnl, hal and wmilib), but the
# image s own, and those of the component
# (in the link pass of XP, MAKEDLL: an EXPORT_DRIVER has none before)
KLIB=; case $TT in LIBRARY|DYNLINK) ;; PROGRAM) KLIB="$(macro TARGETLIB) $(macro UMLIBS)" ;; *) KLIB=$(SRCMACROS="MAKEDLL=1" bash srcmacro.sh $D/sources TARGETLIB); [ -n "$KLIB" ] || KLIB=ntoskrnl.lib ;; esac
# (a program: the libraries of its UMTYPE, ntdll.lib, nt.lib and smdll.lib of an ntss program)
for l in $KLIB $(macro TARGETLIBS) $(macro LINKLIBS); do
  b=$(basename "$(echo $l | tr "\\\\" /)")
  [ "$(echo $b | tr A-Z a-z)" = "$(echo $NAME.lib | tr A-Z a-z)" ] && continue
  # (a library of a component of the tree by its path, $(PROJECT_ROOT)\ntos\rtl\user\$(O)\rtl.lib:
  # the build of that component; one of the SDK or of the system by its name)
  f=; p=$(echo $l | tr "\\\\" /); case $p in /work/nt/*/obj/arm/*) c=${p#/work/nt/}; c=${c%%/obj/arm/*}; [ -f $IL/$c/$b ] && f=$IL/$c/$b ;; esac
  [ -n "$f" ] || f=$(find $IL /work/RASPI/obj/xp/kernel/up /work/RASPI/obj -maxdepth 1 -iname "$b" 2>/dev/null | head -1)
  # (or one of the XP build by its name: nt.lib of base\urtl, rsa32.lib the port makes; else the NT 4.0
  # library the build makes, uuid.lib)
  [ -n "$f" ] || f=$(find $IL -iname "$b" 2>/dev/null | head -1)
  [ -n "$f" ] || f=$(find /work/RASPI/obj/um -maxdepth 1 -iname "$b" 2>/dev/null | head -1)
  [ -n "$f" ] && LIBS="$LIBS $f" || echo "   not built yet: $b"
done
# the entry: a driver s DriverEntry, a HAL s HalInitSystem when it has one (kdcom has none), DLLENTRY
ENTRY=-noentry
case $TT in DRIVER|EXPORT_DRIVER|MINIPORT) ENTRY=-entry:DriverEntry ;; esac
[ $TT = HAL ] && link -dump -symbols $DIR/objs.lib 2> /dev/null | grep -q "External *| HalInitSystem$" && ENTRY=-entry:HalInitSystem
DE=; case $TT in HAL|DYNLINK) DE=$(macro DLLENTRY | tr -d " ") ;; esac; case $DE in "") ;; -*) ENTRY=$DE ;; *) ENTRY=-entry:$DE ;; esac
case $TT in HAL|DYNLINK) DLL=-dll; BASE=$(macro HALBASE | tr -d " ") ;; *) DLL=; BASE=0x10000 ;; esac
[ $TT = DYNLINK ] && BASE=$(macro DLLBASE | tr -d " ")
# a program: the entry and subsystem of its UMTYPE (ntss: NtProcessStartup, native), at the base
# of its COFFBASE (else usermode) in coffbase.txt; a driver and a HAL are linked -driver
DRV=-driver SUB=native
if [ $TT = PROGRAM ]; then
  DRV=
  ENTRY=$(macro UMENTRY | tr -d " "); [ -n "$ENTRY" ] || ENTRY=-entry:mainCRTStartup
  SUB=$(macro SUBSYSTEM | tr -d " " | sed "s/[,$].*//"); [ -n "$SUB" ] || SUB=console
  CB=$(macro COFFBASE | tr -d " "); BASE="@$(macro COFFBASE_TXT_FILE | tr -d " "),${CB:-usermode}"
fi
[ $TT = DYNLINK ] && DRV=
# (@file,name: the base of name in the file, coffbase.txt)
case $BASE in @*) cf=$(inview $(echo ${BASE#@} | cut -d, -f1)); BASE=$(tr -d "\r" < $cf | awk -v n=$(echo $BASE | cut -d, -f2) "tolower(\$1) == tolower(n) {print \$2; exit}") ;; esac
BASE=0x${BASE: -8}; BASE=${BASE/0x0x/0x}; [ "$BASE" = 0x ] && BASE=0x10000
FORCE=; [ "$ALLOW_UNRESOLVED" = 1 ] && FORCE=-force:unresolved
link -nologo -machine:arm -release -opt:ref,noicf $DRV -subsystem:$SUB $DLL $ENTRY -base:$BASE -nodefaultlib -version:5.01 -osversion:5.01 \
     -debug -pdb:$IMG/$NAME.pdb -map:$IMG/$NAME.map $DEFA -implib:$DIR/$NAME.implib.lib -out:$IMG/$NAME.$EXT $FORCE \
     $DIR/objs.lib $LIBS /work/RASPI/obj/libcntpr.lib > $DIR/link.err 2>&1
st=$?
cp $DIR/link.err $IMG/$NAME.link.err
grep -E "LNK2001|LNK2019" $DIR/link.err | sed -E "s/.*unresolved external symbol ([^ ]+).*/\1/" | sort -u > $IMG/$NAME.unresolved
if [ "$ALLOW_UNRESOLVED" = 1 ] || [ $st -ne 0 ]; then
  [ -s $IMG/$NAME.unresolved ] && echo "   unresolved: $(tr "\n" " " < $IMG/$NAME.unresolved)"
  grep -E "LNK1[0-9]+|LNK2005" $DIR/link.err | grep -v LNK1120 | head -10
fi
[ $st -eq 0 ] || [ "$ALLOW_UNRESOLVED" = 1 ] || { echo ">> LINK FAILED (obj/xp/image/$NAME.link.err)"; exit 1; }
# (subsystem version 5.01, the version of XP: the linker writes its own)
[ $st -eq 0 ] && ntver $IMG/$NAME.$EXT 5.01 > /dev/null
echo "   wrote obj/xp/image/$NAME.$EXT"
'
