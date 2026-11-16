#!/usr/bin/env bash
# Build a LIBRARY component of the XP tree with Microsoft C for ARM, as XP's build.exe and
# makefile.def build it: srcmacro.sh reads the component as nmake does (makefile.def and
# makefile.plt of the port with the ARM machine, armmk.inc, the component's sources and the
# port's arm\sources), giving TARGETNAME, SOURCES and ARM_SOURCES, the include path
# makefile.def makes (INCPATH1), its defines (CDEFINES, ASM_DEFINES) and forced include
# (COMPILER_WARNINGS). The sources and headers are read from the view of the tree with the
# port's files in place (xptree.sh). The objects of $(O) (obj\arm: those the component's
# makefile.inc generates) come from the build of the component's generated files.
# Output: obj/xp/lib/<component>/<targetname>.lib.
#
# Usage:  build/make-xplib.sh base/ntos/rtl/up
#         ARMSTUB=1 build/make-xplib.sh base/ntos/ke/up   # the ARM sources the port does not have
#                                                        # yet are left out (phase 0), and named
#         ONLY="string.c wait.c" build/make-xplib.sh ...  # those sources alone, their messages in
#                                                        # full (no library)
set -uo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
W="$(cd ../.. && pwd)"
COMP=${1:?usage: make-xplib.sh COMPONENT (of the XP tree: base/ntos/rtl/up)}

docker run --rm -e CJ="${CJ:-4}" -e COMP="$COMP" -e ARMSTUB="${ARMSTUB:-0}" -e ONLY="${ONLY:-}" -v "$W/../nt35/msvc":/opt/msvc -v "$W/../nt35":/nt35:ro -v "$W/../XPSP1":/XPSP1:ro -v "$W":/work \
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
[ "$(macro TARGETTYPE | tr -d " ")" = LIBRARY ] || { echo ">> $COMP: not a LIBRARY ($(macro TARGETTYPE))"; exit 1; }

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
# the -I of makefile.def, in the view; the forced include of COMPILER_WARNINGS too
INCS=; for i in $(macro INCPATH1); do INCS="$INCS -I$(inview ${i#-I})"; done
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
  nmk_obj() { ntcc "$1" "$2" $CDEFS $INCS || { grep -m3 -E "error" "$1.err" >&2; return 1; }; }
  . ./xpnmk.sh
  for s in $(macro SOURCES) $(macro ARM_SOURCES); do
    t=$(echo $s | tr "\\\\" /)
    # (a source of $(O) is itself made: $(O)\sysstubs.asm of ke, by gensrv)
    case $t in obj/arm/*) run ${COMP} $MK $O/${t#obj/arm/} $O || { echo "   pass 0 failed: $t"; exit 1; }; echo "   pass 0: $t"; continue ;; esac
    NMK_RULE=1 nmk ${COMP} $MK "$t" $O > /dev/null || continue
    for d in $(NMK_DEPS=1 nmk ${COMP} $MK "$t" $O | tr -s " \t" "\n\n"); do
      case $d in $O/*) run ${COMP} $MK $d $O || { echo "   pass 0 failed: $d"; exit 1; } ; echo "   pass 0: ${d#$VD/}" ;; esac
    done
  done
fi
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
# (ONLY: the messages of each, the first errors)
[ -z "$ONLY" ] || for e in $DIR/*.err; do [ -s $e ] && { echo "--- $(basename $e .obj.err)"; grep -E "error|warning C4013" $e | head -${ERRS:-15}; }; done
[ -z "$skipped" ] || echo "   ARM sources not yet in the port (ARMSTUB):$skipped"
echo "   $PAROK compiled, $PARFAIL failed$([ -e $DIR/missing ] && echo ", sources missing")"
[ $PARFAIL -eq 0 ] && [ ! -e $DIR/missing ] || exit 1
[ -z "$ONLY" ] || exit 0
ntlib $OUT/$NAME.lib $DIR/*.obj && echo "   wrote ${OUT#/work/RASPI/}/$NAME.lib"
'
