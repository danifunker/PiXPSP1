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
#         IMPLIB=1 build/make-xplib.sh ...               # the import libraries of its DLLDEF alone (as
#                                                        # the pass of XP that makes them): of a DLL
#                                                        # that is not built yet, winsta of user32
set -uo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
W="$(cd ../.. && pwd)"
COMP=${1:?usage: make-xplib.sh COMPONENT (of the XP tree: base/ntos/rtl/up)}

docker run --rm -e CJ="${CJ:-4}" -e COMP="$COMP" -e ARMSTUB="${ARMSTUB:-0}" -e ONLY="${ONLY:-}" -e KEEP="${KEEP:-0}" -e UMAPP="${UMAPP:-}" -e IMPLIB="${IMPLIB:-0}" -e ALLOW_UNRESOLVED="${ALLOW_UNRESOLVED:-0}" -v "$W/../nt35/msvc":/opt/msvc -v "$W/../nt35":/nt35:ro -v "$W/../XPSP1":/XPSP1:ro -v "$W":/work \
    -v "$W/../nt40/private":/work/private:ro -v "$W/../nt40/public":/work/public:ro -v "$W/../XPSP1":/work/nt:ro -v "$W/../w2k":/work/w2k:ro -v "$W/../ws03":/work/ws03:ro -v "$W/../xpcd/code/files":/work/xpcdfiles:ro -v "$W/../xpcd/asmsx":/work/xpcdasms:ro \
    -w /work/RASPI/build --entrypoint bash tenox7/msvc-arm32 -c '
set -u
# what pass 0 could not make: the end of the build, but for an import library, which needs none of it
fail0() { if [ "$IMPLIB" = 1 ]; then echo "   pass 0: $1 not made (left: an import library needs none of it)"; else echo "   pass 0 failed: $1"; exit 1; fi; }
. ./msvc.sh
# (the header pass under a lock: builds that run at once wait for the one that makes the headers)
mkdir -p /work/RASPI/obj/xp; ( flock 9 && bash xpgen.sh ) 9> /work/RASPI/obj/xp/gen.lock || exit 1
V=$(bash xptree.sh) || exit 1
D=/work/nt/$COMP VD=$V/$COMP
MAC=$(bash srcmacro.sh $D/sources "*")
macro() { printf "%s\n" "$MAC" | sed -n "s/^$1=//p" | head -1; }
# (UMAPP: a program of the UMAPPL of the component, which makefile.def builds beside its library, of the
# source of its name, the resources of UMRES and the libraries of UMLIBS: control.exe of
# shell\applets\control, whose library is ctrllib.lib. The script runs again for each, below; the
# program is then the target, as a PROGRAM of that one source is)
if [ -n "${UMAPP:-}" ]; then
  usrc=$(for e in c cpp cxx; do [ -f $D/$UMAPP.$e ] && echo $UMAPP.$e; done | head -1)
  [ -n "$usrc" ] || { echo ">> $COMP: no source of the program $UMAPP"; exit 1; }
  ures=$(macro UMRES | tr "\\\\" / | sed "s/.*\///; s/\.res.*//" | tr -d " ")
  [ -z "$ures" ] || [ ! -f $D/$ures.rc ] || usrc="$usrc $ures.rc"
  MAC=$(printf "%s\n" "$MAC" | grep -vE "^(TARGETNAME|TARGETTYPE|SOURCES|ARM_SOURCES|TARGETLIBS|DLLDEF|DLLENTRY|PASS1_PUBLISH|UMAPPL)="; echo "TARGETNAME=$UMAPP"; echo "TARGETTYPE=PROGRAM"; echo "SOURCES=$usrc")
fi
NAME=$(macro TARGETNAME | tr -d " ")
TT=$(macro TARGETTYPE | tr -d " ")
# (PROGLIB: a program that exports routines, with the import library of its .def, $(TARGETNAME).def by default as
# makefile.def has it: spoolsv.exe, whose exports localspl and win32spl call; built as a PROGRAM that keeps its .def)
PROGLIB=; [ "$TT" = PROGLIB ] && { PROGLIB=1; TT=PROGRAM; }
case $TT in LIBRARY|HAL|DRIVER|EXPORT_DRIVER|MINIPORT|GDI_DRIVER|DYNLINK|PROGRAM|NOTARGET) ;; *) echo ">> $COMP: TARGETTYPE $TT is not built yet"; exit 1 ;; esac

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
  # (and one from the root of the tree, $(_NTROOT)\public\internal\qfe\inc: \nt)
  case $p in /nt/*) p=/work$p ;; esac
  case $p in /work/nt/*) p=$V/${p#/work/nt/} ;; /work/nt) p=$V ;; /*) ;; *) p=$VD/$p ;; esac
  case_path "$p"
}
# the include path of rc: that of the sources, and for a library directory of the public tree it names,
# lib\\$(TARGET_DIRECTORY), which the tree has for its own machines only, that of i386 after it: the type
# libraries the tree keeps there, the same for every 32-bit machine (mstime.tlb of datime.rc, time\\rsrc)
rcincs() {
  local i o="$INCS"
  for i in $INCS; do case $i in -I*/lib/arm) i=${i#-I}; [ ! -d "${i%/arm}/i386" ] || o="$o -I${i%/arm}/i386" ;; esac; done
  echo "$o"
}
# the -I of GLOBAL_C_FLAGS of the machine (i386mk.inc, ia64mk.inc: -Ii386\ -I. before INCPATH1: the
# directory of the machine and that of the component, where <partmgr.h> is), and those of makefile.def, in the
# view; the forced include of COMPILER_WARNINGS too
INCS="-I$VD/arm -I$VD"; for i in $(macro INCPATH1 | sed "s|\*|arm|g"); do INCS="$INCS -I$(inview ${i#-I})"; done
# (a precompiled header another directory makes, PRECOMPILED_OPTION=/Fp..\inc\obj\*\wininetp.pch: the
# port compiles without, so what that header reads of its own $(O), the unsup.h of wininet\inc, is
# found by that directory on the include path)
for i in $(macro PRECOMPILED_OPTION | tr "\\\\" / | tr " " "\n" | sed -n "s|^[-/]Fp\(.*\)/[^/]*$|\1|p" | sed "s|\*|arm|g"); do INCS="$INCS -I$(inview $i)"; done
# (and that directory, with the include path of its own sources file: the header was compiled there)
PCHI=; PCHFI=
for i in $(macro PRECOMPILED_OPTION | tr "\\\\" / | tr " " "\n" | sed -n "s|^[-/]Fp\(.*\)/obj/[^/]*/[^/]*$|\1|p"); do
  pd=$(inview $i); ps=$(ls $pd 2>/dev/null | grep -ix sources | head -1); [ -n "$ps" ] || continue
  PCHI="$PCHI -I$pd"
  # (and where the component has a header of the same name beside its sources, core.hxx of the XML
  # parser: /Yu takes the state of the one compiled there, never reading this one; without a
  # precompiled header that one is included first, by force)
  ph=$(macro PRECOMPILED_OPTION | tr " " "\n" | sed -n "s|^[-/]Yu||p" | head -1)
  if [ -n "$ph" ] && [ "$pd" != "$VD" ] && [ -f "$pd/$ph" ] && [ -f "$VD/$ph" ]; then PCHFI="-FI$pd/$ph"; fi
  for j in $(bash srcmacro.sh /work/nt/${pd#$V/}/$ps INCLUDES 2>/dev/null | tr "\\\\" / | tr ";" " "); do
    case $j in /work/nt/*|/nt/*) PCHI="$PCHI -I$(inview $j)" ;; /*) ;; *) PCHI="$PCHI -I$(cd $pd && realpath -m $j)" ;; esac
  done
done
# (before the directories of the system, as they stood when the header was compiled: passport.h of inetcore\\passport;
# and after those of the sources file of the component itself, its INCLUDES, which makefile.def puts before the
# system ones in INCPATH1: what the component includes after the header is found from its own path, as /Yu of
# XP has it, <atlbase.h> of atl21 in stdafx.h of inetcore\\mshtml\\src\\edutil, not from the path of the header,
# whose $(ROOT)\\imgfilt has an ATL 1.1 of the same names. The system ones are the last NTINCLUDES and UMINCL of
# INCPATH1, before the directories of PRECOMPILED_OPTION added above; where they cannot be counted, first as before)
if [ -n "$PCHI" ]; then
  nsys=$(echo "$(macro NTINCLUDES);$(macro UMINCL)" | tr ";" "\n" | tr -d " \t" | grep -c .)
  nfp=$(macro PRECOMPILED_OPTION | tr "\\\\" / | tr " " "\n" | sed -n "s|^[-/]Fp\(.*\)/[^/]*$|\1|p" | grep -c .)
  read -ra IA <<< "$INCS"; n=$(( ${#IA[@]} - nsys - nfp ))
  if [ "$nsys" -gt 0 ] && [ $n -ge 2 ]; then INCS="${IA[*]:0:$n} $PCHI ${IA[*]:$n}"
  else INCS=$(echo "$INCS" | sed "s|^-I$VD/arm -I$VD|-I$VD/arm -I$VD $PCHI|"); fi
fi
# (a precompiled header that is not stdafx.h: the lines before its include, which /Yu skips, may name
# stdafx.h; build/pchskip has an empty one, found last)
case $(macro PRECOMPILED_INCLUDE | tr A-Z a-z | tr -d " ") in ""|stdafx.h|*[/\\]stdafx.h) ;; *) INCS="$INCS -I/work/RASPI/build/pchskip" ;; esac
CW=; for i in $(macro COMPILER_WARNINGS); do case $i in -FI*|/FI*) CW="$CW -FI$(inview ${i#??I})" ;; *) CW="$CW $i" ;; esac; done
COMPILER_WARNINGS="$CW $PCHFI"
# (with the quotes the command line of cmd takes off a define: -DX="\"string\"" is -DX="string",
# DEFINE_SYSTEM_COMPATIBLE_ASSEMBLY_NAME of makefile.def)
# (and one written without the outer quotes, -DSZVERSIONNAME=\"ESENT\" of ESE: the same string)
CDEFS=$(macro CDEFINES | sed -E "s/\"\\\\\"([^\"]*)\\\\\"\"/\"\\1\"/g; s/=\\\\\"([^\" ]*)\\\\\"/=\"\\1\"/g; s/([-/]D)\"([A-Za-z_][A-Za-z0-9_]*=[^\" ]*)\"/\\1\\2/g")
# (the last: a define quoted whole, -D\"_WIN32_MSI=200\" of admin\\darwin\\src\\msimake.inc, as the command interpreter
# hands it to the compiler, without its quotes)
ADEFS="$(macro ASM_DEFINES)"
# the options of makefile.def (armmk.inc STDFLAGS: /Zp8, /Gy, /W3, string pooling) on the compiler
# of today: no default libraries, wchar_t as NT unsigned short, no security checks, the C++ of VC7
# (implicit int too, as VC7 takes it: extern "C" gbJpn98FixPitch of gre, and the names of templates looked up
# as VC7 looks them up, without typename: the STL of public\sdk\inc\crt; and a pointer to a member named
# without its &, as VC7 takes it: the tearoff tables of inetcore\mshtml, some 500 of them, and those its pdlparse writes)
CLOPTS="-nologo -c -Zl -Zp8 -Zc:wchar_t- -Zc:forScope- -GS- -Gy -O2 -Oy- -Z7 -W3 -GR- -Zc:sizedDealloc- -Zc:threadSafeInit- -Zc:twoPhase- -wd4430 -wd4839 -wd4867 $(macro STRING_POOLING) $(macro USECXX_FLAG | tr / -)"

# (run-time type information where the sources ask for it, USE_RTTI of makefile.def: /GR. Without it
# a dynamic_cast reads type data that is not there: mmc.exe)
[ -z "$(macro USE_RTTI | tr -d " ")" ] || CLOPTS=${CLOPTS/-GR-/-GR}
# (C++ exceptions where the sources ask for them, USE_NATIVE_EH of i386mk.inc: /GX. Until 2026-11-25 no
# such option was given at all: a catch still caught, but no destructor of the frames an exception left was
# run (the compiler makes the try and catch tables without it, and no unwind actions), so setupqry.dll left
# COM initialized on the thread of setup, and the shortcuts of six INFs failed after it. /GX of the compiler of
# XP also caught system exceptions in catch (...), and XP code counts on it: -EHa on the compiler of today.)
[ -z "$(macro USE_NATIVE_EH | tr -d " ")" ] || CLOPTS="$CLOPTS -EHa"
DIR=/tmp/xplib; rm -rf $DIR; mkdir -p $DIR
: > $DIR/start
OUT=/work/RASPI/obj/xp/lib/$COMP; mkdir -p $OUT

# Pass 0: what the makefile.inc of the component makes for its sources, by its rules
# (..\error.c: $(O)\error.h, of generr.obj), in $(O) of the component in the view (obj\arm, on its
# include path), made anew each build; an object of no recipe is compiled from its source
# (nmk_obj: nmake inference rule), as the sources are
MK=$(ls $VD 2>/dev/null | grep -ix makefile.inc | head -1)
# (the macros and the recipes of the makefiles of the tree, xpnmk.sh, for makefile.inc and makefil0)
  O=$VD/obj/arm W=$DIR/nmk
  # (made anew each build, but for what another component put there for this one, the stubs MIDL makes
  # of the interfaces of oleprx32\idl in the $(O) of oleprx32\proxy: their names are in .foreign)
  if [ -s $O/.foreign ]; then (cd $O && ls -A | grep -vxF -f .foreign | grep -vxF .foreign | xargs -r -d "\n" rm -rf); else rm -rf $O; fi
  mkdir -p $O $W
  # (the trace headers of a component with RUN_WPP, made on the host: build/make-xpwpp.sh)
  if [ -d /work/RASPI/obj/xp/wpp/$COMP ]; then mkdir -p $O; cp /work/RASPI/obj/xp/wpp/$COMP/*.tmh $O/ 2>/dev/null; fi
  MACROS=$(printf "%s\n" "$MAC" | grep -E "^[A-Z0-9_]+=/work/nt([\\\\/]|$)" | grep -vE "^(O|BASEDIR)=" | sed -E "s#=/work/nt#=$V#; s#\\\\#/#g")
  # (and the message compiler by the name makefile.def gives it, $(MC) of the rules of wsock32 and iphlpapi)
  MACROS="$MACROS
MC=mc"
  # (and its include path, which a rule may give MIDL: -I$(INCLUDES:;= -I) of ole32\com\accctrl; no
  # empty entries, which would leave an -I without its directory)
  MACROS="$MACROS
$(printf "%s\n" "$MAC" | grep -E "^INCLUDES=" | tr "\\\\" / | sed -E "s#/work/nt#$V#g; s#;[; ]*#;#g; s#=;#=#; s#;\$##")"
  # (and the directories its sources file names by their path from the component, CRYPTO_INC=..\..\..\..\inc
  # of dpapi\server, which the rules of its makefile.inc are written with; or the directory above itself,
  # TLSAPI_ROOT=.. of termsrv\license\tlserver\tlsapi\enforce, of the rule of its tlsapi.def)
  MACROS="$MACROS
$(printf "%s\n" "$MAC" | grep -E "^[A-Z0-9_]+=(\.\.?[\\\\/][^ ;]*|\.\.)$" | grep -vE "^(O|DLLDEF|SOURCES|INCLUDES)=" | tr "\\\\" /)"
  # (and a file of its own $(O) it names a rule by, SELFREGNAME=$(O)\selfreg_comctlv6.inf of comctl32,
  # the target of the rule of shell\makefile.inc that makes the registration INF;
  # or several such files: TARGETSRCS_PRIV of printscan\wia\inc, the files MIDL makes of an interface,
  # which name the rule that makes them)
  MACROS="$MACROS
$(printf "%s\n" "$MAC" | grep -E "^[A-Z0-9_]+=obj[\\\\/]arm[\\\\/][^;]*$" | grep -vE "^(O|DLLDEF|SOURCES|INCLUDES|[A-Z0-9_]*NTTARGETFILE[0-9S])=" | tr "\\\\" / | sed -e "s#=obj/arm/#=$O/#" -e "s# obj/arm/# $O/#g")"
  MACROS="$MACROS
C_PREPROCESSOR=cl -nologo $INCS $CDEFS -EP -Tc
C_PREPROCESSOR_NAME=cl
C_PREPROCESSOR_FLAGS=-nologo $INCS $CDEFS -EP -Tc
CPPXX=-nologo $INCS $CDEFS -EP"
  # (with the include paths of the component, as makefile.def has them in the flags of the
  # preprocessor: the .uix of shellstyle include directuipp.h of INCLUDES)
  # (and those flags without -Tc, CPPXX of makefile.def, which a rule writes to a response file of the
  # preprocessor: .pdl.hdl of inetcore\\mshtml\\types)
  # (and those of the machine its rules name: $(O)\sysstubs.$(ASM_SUFFIX), ..\$(TARGET_DIRECTORY)\table.stb)
  MACROS="$MACROS
$(printf "%s\n" "$MAC" | grep -E "^(ASM_SUFFIX|ASM_INCLUDE_SUFFIX|TARGET_DIRECTORY|TARGET_BRACES)=")"
  # (and the names of its targets and what their recipes take: the DLLDEF of ntdll, made by
  # TARGET_CPP /EP with CDEFINES)
  MACROS="$MACROS
$(printf "%s\n" "$MAC" | grep -E "^(TARGETNAME|DLLDEF|CDEFINES|ALT_PROJECT|ALT_PROJECT_TARGET|MIDL|MIDL_FLAGS|MIDL_OPTIMIZATION[A-Z0-9_]*|IDL_TYPE|IDL_NAME|C_DEFINES|INCPATH0|[A-Z0-9_]*NTTARGETFILE[0-9S]|CLEANINF|CLEANINF_FLAGS)=" | tr "\\\\" / | sed -e "s|^DLLDEF=obj/arm/|DLLDEF=$O/|" -e "/^[A-Z0-9_]*NTTARGETFILE[0-9S]=/ s#\\(=\\| \\)obj/arm/#\\1$O/#g")
TARGET_CPP=cl
CLEANSE_PUBLISHED_HDR=copy
BASEDIR=$V
_OBJ_DIR=obj
MIDL_CPP=/work/RASPI/obj/host/MIDLCPP.EXE"
  # (and the machine, as makefile.def defines it for the makefile.inc of a component: ARM=1 for the
  # rules that test it, the ARM case the port gives the export list rule of admin\\netui\\common\\src\\dll3)
  MACROS="$MACROS
ARM=1"
  nmk_obj() { ntcc "$1" "$2" $CDEFS $INCS || { grep -m3 -E "error" "$1.err" >&2; return 1; }; }
  . ./xpnmk.sh
# the interfaces of SOURCES, as makefile.def compiles them in pass 0 (.idl{$(PASS0_HEADERDIR)}.h),
# by XP MIDL (build/make-xpmidl.sh, obj/host/XPMIDL.EXE) with the C preprocessor of the build
# (MIDLCPP.EXE): the header in PASS0_HEADERDIR (on the include path), and by IDL_TYPE the client and
# server stubs of an RPC interface (PASS0_CLIENTDIR, PASS0_SERVERDIR) or the proxy, the interface ids
# and dlldata.c of an OLE one (PASS0_SOURCEDIR, MIDL_UUIDDIR), which SOURCES then name
pdir() { local v=$(macro $1 | tr -d " "); v=${v:-$2}; inview $(echo $v | tr "\\\\" /); }
# (and an interface of NTTARGETFILE0 that SOURCES does not name: $(O)\notify.idl of syncmgr\lib, copied there and
# compiled by the same rule for its header and client stub; as makefile.def compiles it, for its header that
# NTTARGETFILE0 names, or a stub that SOURCES names: an interface that is only a target of the makefile.inc of
# the component, which compiles it itself or not at all, is not compiled here: mshtml.idl, mshtmtmp.idl and
# interned.idl of inetcore\\mshtml\\types, which its rules make of the interfaces pdlparse writes)
NT0IDL=$(for i in $(macro NTTARGETFILE0 | tr " " "\n" | grep -i "[.]idl$"); do b=$(basename "$(echo $i | tr "\\\\" /)"); b=${b%.*}
  if macro NTTARGETFILE0 | tr " \\\\" "\n/" | grep -qixE "(.*/)?$b[.]h" || macro SOURCES | tr " \\\\" "\n/" | grep -qixE "(.*/)?${b}_[a-z][.]c"; then echo $i; fi; done)
for s in $(echo $(macro SOURCES) $NT0IDL | tr " " "\n" | awk "!seen[tolower(\$0)]++"); do
  # (and a type library source, .odl, with USE_MIDL_FOR_MKTYPLIB: MIDL in its mktyplib mode, as makefile.def
  # compiles it, its header and interface ids where MKTYPLIB_FLAGS puts them, effects.odl of danim\\daxctl\\srcodl)
  MKT=; case $s in *.[Ii][Dd][Ll]) ;; *.[Oo][Dd][Ll]) [ -n "$(macro USE_MIDL_FOR_MKTYPLIB | tr -d " ")" ] || continue; MKT="-mktyplib203 -D__MKTYPLIB__" ;; *) continue ;; esac
  f=$(inview $s); b=$(basename $f); b=${b%.*}
  # (an interface the makefile.inc of the component copies beside it first: audiosrv.idl of winmm\daytona)
  if [ ! -f "$f" ] && [ -n "${MK:-}" ] && NMK_RULE=1 nmk ${COMP} $MK "$(basename $f)" $O > /dev/null 2>&1; then run ${COMP} $MK "$(basename $f)" $O || { fail0 "$s"; }; [ -f "$VD/$(basename $f)" ] && f=$VD/$(basename $f); [ -f "$f" ] || { [ -f "$O/$(basename $f)" ] && f=$O/$(basename $f); }; fi
  # (or one its makefile.inc makes under the name of SOURCES or NTTARGETFILE0: $(O)\notify.idl of syncmgr\lib)
  if [ ! -f "$f" ] && [ -n "${MK:-}" ] && NMK_RULE=1 nmk ${COMP} $MK "$O/$(basename $f)" $O > /dev/null 2>&1; then run ${COMP} $MK "$O/$(basename $f)" $O || { fail0 "$s"; }; [ -f "$f" ] || { [ -f "$O/$(basename $f)" ] && f=$O/$(basename $f); }; fi
  # (or one an inference rule of the makefile.inc copies there of the SDK: {$(SDK_INC_PATH)}.idl{$(O)}.idl of
  # syncmgr\types\idl, mobsync.idl)
  if [ ! -f "$f" ] && [ -n "${MK:-}" ] && grep -qiF "{\$(SDK_INC_PATH)}.idl{\$(O)}.idl" $VD/$MK 2>/dev/null; then
    si=$V/public/sdk/inc/$(basename $f); [ -f "$si" ] && { mkdir -p $(dirname $f); cp $si $f; }
  fi
  # (or one named here that is in the directory above, as the inference rules of makefile.def search
  # it, {..\}.idl{$(PASS0_HEADERDIR)}.h: srui_htm.idl of pchealth\sr\shell for its marsui directory)
  case $s in *[\\/]*) ;; *) [ -f "$f" ] || { n=$(ls "$VD/.." 2>/dev/null | grep -ixF "$s" | head -1) && [ -n "$n" ] && f=$(cd $VD/.. && pwd)/$n; true; } ;; esac
  [ -f "$f" ] || { echo "   no $s"; exit 1; }
  HD=$(pdir PASS0_HEADERDIR .)
  if [ "$(macro IDL_TYPE | tr -d " " | tr a-z A-Z)" = RPC ]; then
    CD=$(pdir PASS0_CLIENTDIR $(macro TARGETPATH | tr -d " ")); SV=$(pdir PASS0_SERVERDIR $CD)
    OUTS="-cstub $CD/${b}_c.c -sstub $SV/${b}_s.c"; mkdir -p $CD $SV
  else
    SD=$(pdir PASS0_SOURCEDIR .); UD=$(pdir MIDL_UUIDDIR $SD)
    # (the proxy data of each interface under its own name, USE_IDLBASED_DLLDATA: callframeinternal_dlldata.c)
    DD=dlldata.c; [ -z "$(macro USE_IDLBASED_DLLDATA | tr -d " ")" ] || DD=${b}_dlldata.c
    OUTS="-proxy $SD/${b}_p.c -dlldata $SD/$DD -iid $UD/${b}_i.c"; mkdir -p $SD $UD
    [ -z "$MKT" ] || OUTS="-iid $SD/${b}_i.c $MKT"
    # (stubs for the $(O) of another component, PASS0_SOURCEDIR=..\..\proxy\daytona\$(O): kept there when
    # that component is built)
    for d in $SD $UD; do case $d in $O|$O/*) ;; */obj/arm) printf "%s\n" ${b}_p.c dlldata.c ${b}_i.c >> $d/.foreign; sort -u -o $d/.foreign $d/.foreign ;; esac; done
  fi
  mkdir -p $HD
  # (a type library the OLE of the host cannot write, MIDL2020: the interface once more without it,
  # -notlb; a component that carries the library as a resource then lacks it; or one in the writing of which
  # the OLE of the host dies, the processor of the emulator stopped: sapi.idl of enduser\speech\sapi\include)
  ok=0
  for tlb in "" -notlb; do
    # (in the directory of the component, as the build of XP runs it, when the interface is beside it: what
    # ..\\reposit.idl of wbem\\common\\idl\\reposit imports as "..\\wmiutils.idl" is found from there; the directory
    # of the interface is searched as well; and so for one found there by its name alone, srui_htm.idl of sr\\shell\\marsui)
    MD=$(dirname $f); MF=$(basename $f); MI=; case $(echo $s | tr "\\\\" /) in ../*|[!/]*) [ "$(realpath -m $VD/..)" = "$(realpath -m $MD)" ] && { MD=$VD; MF=../$(basename $f); MI=-I$(dirname $f); } ;; esac
    # (the type libraries of an importlib, which MIDL looks for on the include path: in a library directory of
    # the public tree it names, lib\\$(TARGET_DIRECTORY), which the tree has for its own machines only; a
    # type library is the same for every 32-bit one, so that of i386: rdshost.tlb and msxml.tlb, which
    # HelpServiceTypeLib.idl of pchealth imports)
    for i in $INCS; do case $i in -I*/lib/arm) i=${i#-I}; [ -d "$i" ] || [ ! -d "${i%/arm}/i386" ] || case " $MI " in *" -I${i%/arm}/i386 "*) ;; *) MI="$MI -I${i%/arm}/i386" ;; esac ;; esac; done
    # (and the type library, where it writes one, in MIDL_TLBDIR, as makefile.def has it (/tlb): where the
    # importlib of another interface of the project finds it, safrdm.tlb of pchealth in helpctr\\target)
    TLBO=; [ -n "$tlb" ] || [ -z "$(macro MIDL_TLBDIR | tr -d " ")" ] || { TLBO="-tlb $(pdir MIDL_TLBDIR .)/$b.tlb"; mkdir -p $(pdir MIDL_TLBDIR .); }
    (cd $MD && bash /work/RASPI/tools/host.sh xpmidl -Zp8 $INCS -char unsigned -ms_ext -c_ext $OUTS $tlb $TLBO \
       -header $HD/$b.h -cpp_cmd /work/RASPI/obj/host/MIDLCPP.EXE $CDEFS $(macro MIDL_FLAGS | tr -d "\"") $(macro MIDL_OPTIMIZATION) \
       -no_stamp -nologo $MI $MF) < /dev/null > $DIR/$b.midl.log 2>&1 && ! grep -q "error MIDL\|fatal error" $DIR/$b.midl.log &&
      { ok=1; break; }
    grep -q "MIDL2020\|thumb_tr_translate_insn" $DIR/$b.midl.log || break
  done
  [ $ok = 1 ] || { grep -m5 -E "error" $DIR/$b.midl.log || tail -5 $DIR/$b.midl.log; echo "   midl $s failed"; exit 1; }
  # (a cpp_quote that spans lines, the #define lists of filemgmt.idl: MIDL writes the line end of the
  # interface and its own, CR CR LF, after the backslash, which the compiler of XP took as a
  # continued line and this one does not)
  [ ! -f $HD/$b.h ] || perl -0pi -e "s/\r\r\n/\r\n/g" $HD/$b.h
  echo "   midl $s${tlb:+ (no type library: the OLE of the host cannot write it)}"
  case " $INCS " in *" -I$HD "*) ;; *) INCS="-I$HD $INCS" ;; esac
  # (the type library it did not write, where MIDL_TLBDIR puts it for the importlib of other interfaces of
  # the project, HelpServiceTypeLib.tlb, which HelpCenterTypeLib.idl of pchealth imports: that of the image
  # of the CD whose resource script embeds it, "1 TYPELIB HelpServiceTypeLib.tlb" of helpctr\service\core,
  # helpsvc.exe; found in the resource scripts of the project, the first two levels of the component)
  if [ -n "$tlb" ] && [ -n "$(macro MIDL_TLBDIR | tr -d " ")" ]; then
    TD=$(pdir MIDL_TLBDIR .)
    if [ -z "$(ls $TD 2>/dev/null | grep -ixF "$b.tlb")" ]; then
      # (each script that embeds it, and each image of the CD of its name: sapi.cpl and sapi.dll of enduser\speech,
      # the type library sapi.tlb in sapi.dll alone)
      made=; tn=
      for trc in $(grep -RilE "^[[:space:]]*[0-9A-Za-z_]+[[:space:]]+TYPELIB[[:space:]]+\"?([^\" ]*[\\\\/])?$b\.tlb\"?" --include="*.[Rr][Cc]" $V/$(echo $COMP | cut -d/ -f1-2) 2>/dev/null); do
        ts=$(ls $(dirname $trc) | grep -ix sources | head -1); [ -n "$ts" ] || continue
        tn=$(bash srcmacro.sh /work/nt/$(dirname ${trc#$V/})/$ts TARGETNAME 2>/dev/null | tr -d " ")
        tid=$(grep -ihE "^[[:space:]]*[0-9A-Za-z_]+[[:space:]]+TYPELIB[[:space:]].*$b\.tlb" $trc | head -1 | awk "{ print \$1 }")
        mkdir -p $TD
        for tcd in $(ls /work/xpcdfiles 2>/dev/null | grep -iE "^$tn\.(dll|exe|ocx|cpl|sys)$"); do
          if perl /work/RASPI/tools/xptlb.pl /work/xpcdfiles/$tcd ${tid:-1} $TD/$b.tlb 2> $DIR/tlb.err; then echo "   $b.tlb: the TYPELIB ${tid:-1} of $tcd of the CD"; made=1; break 2; fi
        done
      done
      [ -n "$made" ] || [ -z "$tn" ] || echo "   $b.tlb not made (no image of the CD for $tn)"
    fi
  fi
done
# the makefil0 of the component, or of a directory above it, as build.exe makes them in pass 0, before
# the targets of the makefile.inc (which may copy what it made: netdfs_c.c of dfs\\client, of ..\\$(O)):
# its first target (all), each dependent it has a rule for (the interface of base\eventlog\makefil0:
# elf.h and its stubs, in eventlog\elfclnt and eventlog\server)
for d in $COMP $(dirname $COMP) $(dirname $(dirname $COMP)); do
  m0=$(ls $V/$d 2>/dev/null | grep -ix makefil0 | head -1)
  [ -n "$m0" ] || continue
  # (that of base\ntos makes the headers of the kernel: the header pass of the port, xpgen.sh, has)
  case $d in base/ntos) continue ;; esac
  t0=$(nmk_flat $V/$d/$m0 | sed -nE "s/^([A-Za-z_][A-Za-z0-9_.]*)[ \t]*:([^=].*)?$/\\1/p" | head -1)
  # (never its clean, should that come first)
  [ "$t0" != clean ] || continue
  [ -n "$t0" ] || continue
  # (one of a directory above that runs build.exe in another directory, multimedia\\dshow for the
  # interfaces of filterus\\dexter\\idl: the build of that component, not a part of this one)
  if [ "$d" != "$COMP" ] && nmk_flat $V/$d/$m0 | grep -qiE "^[ \t]+build([ \t]|$)"; then continue; fi
  # (its own $(O), which it makes itself, "!if [mkdir $(O)]": that of its directory, netdfs_c.c of dfs)
  mkdir -p $V/$d/obj/arm
  # (and the obj\arm of each directory below whose files it makes, which build.exe has made by then; MC
  # makes no directory: inc\$(O) and service\init\$(O) of base\cluster\makefil0, the messages of the
  # cluster service)
  for t in $(NMK_DEPS=1 nmk $d $m0 $t0 $O 2>/dev/null | tr "\\\\" / | tr -s " \t" "\n\n"); do
    case $t in /*|../*) ;; */obj/arm/*) mkdir -p "$V/$d/${t%/obj/arm/*}/obj/arm" ;; esac
  done
  RUN_ALL=1 run $d $m0 $t0 $O || { fail0 "$d/$m0"; }
  echo "   pass 0: $d/$m0 ($t0)"
done
# (before the targets of the makefile: its rules take the headers MIDL made, hsplit of shell\\published)
if [ -n "$MK" ]; then
  for s in $(macro SOURCES) $(macro ARM_SOURCES); do
    t=$(echo $s | tr "\\\\" /)
    # (a source of $(O) is itself made: $(O)\sysstubs.asm of ke, by gensrv)
    case $t in obj/arm/*) run ${COMP} $MK $O/${t#obj/arm/} $O || { fail0 "$t"; }; echo "   pass 0: $t";
      # (a message file then through mc, as build.exe compiles a .mc of SOURCES: its header and
      # message table in $(O), PASS0_HEADERDIR and PASS0_SOURCEDIR)
      case $t in *.mc) bash /work/RASPI/tools/host.sh mc -U -h $O -r $O $O/${t#obj/arm/} > $W/mc.log 2>&1 || { cat $W/mc.log; echo "   pass 0 failed: mc $t"; exit 1; }; echo "   pass 0: mc $t" ;; esac
      continue ;; esac
    # (a source named without a directory that is not beside the others, which a rule of the makefile.inc makes
    # in $(O), where the inference rules of makefile.def, {$(O)}.c{$(O)}.obj, find it: HelpServiceInterfaces_i.c
    # of pchealth\\helpctr\\service\\include, a copy of what MIDL made in another directory)
    case $t in */*) ;; *) if [ ! -f "$VD/$t" ] && [ -z "$(ls $VD 2>/dev/null | grep -ixF "$t")" ] && NMK_RULE=1 nmk ${COMP} $MK "$O/$t" $O > /dev/null 2>&1; then
      run ${COMP} $MK "$O/$t" $O || { fail0 "$t"; }; echo "   pass 0: $t"; continue; fi ;; esac
    NMK_RULE=1 nmk ${COMP} $MK "$t" $O > /dev/null || continue
    for d in $(NMK_DEPS=1 nmk ${COMP} $MK "$t" $O | tr -s " \t" "\n\n"); do
      case $d in $O/*) run ${COMP} $MK $d $O || { fail0 "$d"; } ; echo "   pass 0: ${d#$VD/}" ;; esac
    done
  done
  # and the targets of NTTARGETFILE0 (the .def of ntdll, which its makefile.inc makes)
  for t in $(macro NTTARGETFILE0); do
    t=$(echo $t | tr "\\\\" /)
    case $t in obj/arm/*) run ${COMP} $MK $O/${t#obj/arm/} $O || { fail0 "$t"; }; echo "   pass 0: $t" ;;
      # (and one outside $(O), by its path from the component: ..\..\inc\rtmsg.h of ulib\src)
      # (one of the tree by its full path keeps the obj\\arm of its own directory: $(SDKDIR)\\danim.tlb of danim, $(ROOT)\\lib\\$(O))
      # (its directory made, as build.exe makes that of a TARGETPATH: danim\\lib\\obj\\arm)
      */*) case $t in /work/nt/*) t=$V/${t#/work/nt/}; mkdir -p "$(dirname "$t")" ;; */obj/arm/*) t=${t%/obj/arm/*}/$O/${t##*/obj/arm/} ;; esac; if NMK_RULE=1 nmk ${COMP} $MK "$t" $O > /dev/null; then run ${COMP} $MK "$t" $O 2> $W/out.err && echo "   pass 0: ${t##*/}" || { case $t in *.tlb) echo "   pass 0: ${t##*/} not made (no type library on this host)" ;; *) cat $W/out.err; echo "   pass 0 failed: $t"; exit 1 ;; esac; }; fi ;;
      # (and a target that names no file, allidl of rpc\runtime\rtifs: its dependents, each by its rule)
      *) if NMK_RULE=1 nmk ${COMP} $MK "$t" $O > /dev/null; then RUN_ALL=1 run ${COMP} $MK "$t" $O 2> $W/pseudo.err && echo "   pass 0: $t" || echo "   pass 0: $t not made ($(grep -m1 "nmk_\|unsupported" $W/pseudo.err | tr -s " " | cut -c1-90))"; echo "      last: $(grep -v "^+\| || exit 1$" $W/pseudo.err | tail -3 | tr "\n" "|" | tr -s " " | cut -c1-200)"; fi ;;
    esac
  done
  # (and the files of $(O) of NTTARGETFILES that are no library, which its makefile.inc makes in pass 1 by its
  # rules: funcsig.cxx and funcsig.hxx of inetcore\\mshtml\\types, by pdlparse of the signatures pass 0
  # gathered, which the sources of mshtml include; one that is not made is said, the build goes on)
  for t in $(macro NTTARGETFILES); do
    t=$(echo $t | tr "\\\\" /)
    case $t in *.[Ll][Ii][Bb]) continue ;; obj/arm/*) ;; *) continue ;; esac
    NMK_RULE=1 nmk ${COMP} $MK $O/${t#obj/arm/} $O > /dev/null 2>&1 || continue
    run ${COMP} $MK $O/${t#obj/arm/} $O 2> $W/nt1.err && echo "   pass 1: $t" || echo "   pass 1: $t not made ($(grep -m1 -v "^ " $W/nt1.err | tr -s " " | cut -c1-120))"
  done
fi
# the message files of SOURCES in the directory of the component, as makefile.def compiles them
# (.mc{$(PASS0_HEADERDIR)}.h: mc -h PASS0_HEADERDIR -r MC_SOURCEDIR): the header and message table
# where the sources include them (ftlog.h of ftdisk), that directory on the include path
for s in $(macro SOURCES); do
  case $s in *.[Mm][Cc]) ;; *) continue ;; esac
  case $(echo $s | tr "\\\\" /) in obj/*) continue ;; esac
  # (a message file the makefile copies there first: rtmsg.mc of ntlib\src, that of ulib)
  [ -f "$(inview $s)" ] || [ -z "$MK" ] || run ${COMP} $MK "$(echo $s | tr "\\\\" /)" $O || { fail0 "$s"; }
  HD=$(macro PASS0_HEADERDIR | tr -d " "); HD=$(inview ${HD:-.}); SD=$(macro PASS0_SOURCEDIR | tr -d " "); SD=$(inview ${SD:-.})
  mkdir -p $HD $SD
  # (or one named here that is in the directory above, as the inference rules of makefile.def look for it,
  # {..\}.mc: sessmgrmc.mc of termsrv\remdsk\server\sessmgr, named by its sources.inc for the winnt directory)
  mcf=$(inview $s); [ -f "$mcf" ] || { m=$(ls $VD/.. 2>/dev/null | grep -ixF "$(basename "$(echo $s | tr "\\\\" /)")" | head -1); [ -z "$m" ] || mcf=$VD/../$m; }
  bash /work/RASPI/tools/host.sh mc -U -h $HD -r $SD $mcf > $DIR/mc.log 2>&1 || { cat $DIR/mc.log; echo "   mc $s failed"; exit 1; }
  echo "   mc $s"
  INCS="-I$HD $INCS"
done
# (a component of no target, NOTARGET: what pass 0 makes, the lists and headers of ntuser\inc;
# with sources, their objects too, which its PASS1_PUBLISH publishes as libraries below)
# (and the files of its MISCFILES that are data, which binplace places beside the images: the content
# packages of pchealth\Binary_release, hscxpsp1.cab and hscmui.cab, which pchealth.inf copies; never
# code, which a drop point of the tree holds for x86: an image, or a cabinet that holds one by the
# names of its files, tools/xpdatafile.pl)
# (of a component of any type, as binplace places them: tslabels.ini and tslabels.h of termsrv\perfts, a DLL,
# which the lodctr of tsoc.inf reads)
if [ "$IMPLIB" != 1 ] && [ -z "$ONLY" ] && [ -z "${UMAPP:-}" ]; then
  for m in $(macro MISCFILES); do
    f=$(inview $m); [ -f "$f" ] || { n=$(ls "$(dirname $f)" 2>/dev/null | grep -ixF "$(basename $f)" | head -1) && [ -n "$n" ] && f=$(dirname $f)/$n; }
    [ -f "$f" ] || { echo "   MISCFILES: no $m"; continue; }
    if perl /work/RASPI/tools/xpdatafile.pl "$f"; then
      # (never over another file of that name the port made there, whatever its case: the version of the port of a
      # file of the tree, an INF its tools write)
      e=$(ls /work/RASPI/obj/xp/image 2>/dev/null | grep -ixF "$(basename $f)" | head -1)
      if [ -n "$e" ] && ! cmp -s "$f" /work/RASPI/obj/xp/image/$e; then echo "   MISCFILES: $m not placed (obj/xp/image has another $e)"; continue; fi
      mkdir -p /work/RASPI/obj/xp/image; cp "$f" /work/RASPI/obj/xp/image/${e:-$(basename $f)} && echo "   placed obj/xp/image/${e:-$(basename $f)} (MISCFILES)"
    else echo "   MISCFILES: $m not placed (code, of the machine of the tree)"; fi
  done
fi
# (and the compiled resources its makefile made in pass 0, beside the libraries of the component, where
# another that links one by its path finds it: msiall.res of admin\darwin\src\res, of msi.dll)
if [ $TT = NOTARGET ] && [ -z "$ONLY" ]; then
  for r in $VD/obj/arm/*.[Rr][Ee][Ss]; do [ -f "$r" ] && cp "$r" $OUT/ && echo "   wrote ${OUT#/work/RASPI/}/$(basename "$r")"; done
fi
[ $TT = NOTARGET ] && [ -z "$(macro SOURCES | tr -d " ")" ] && { echo "   made the targets of pass 0 of $COMP"; exit 0; }
# (what pass 0 made in the $(O) of a directory beside this one, the server stubs rtifs makes in
# ..\epmap\$(O): kept there when that directory is built, as the stubs MIDL puts there are, .foreign)
for d in $(dirname $VD)/*/obj/arm; do
  [ -d "$d" ] && [ "$d" != "$O" ] || continue
  n=$(find $d -maxdepth 1 -type f -newer $DIR/start ! -name .foreign -printf "%f\n")
  [ -z "$n" ] || { printf "%s\n" $n >> $d/.foreign; sort -u -o $d/.foreign $d/.foreign; }
done
echo ">> compiling $COMP ($NAME.lib)"
# (/Yu of PRECOMPILED_OPTION with no header named, PRECOMPILED_CXX: each C++ source starts from the state of the
# header compiled, PRECOMPILED_INCLUDE, whether it includes it or not: the header included first, by force, in the
# C++ sources alone. sautil.cpp of net\\homenet\\config\\dll includes nothing of Windows itself)
# (the header is compiled by its name alone, found on the include path: the first of that name there is the one, pch.h of
# net\\config\\common\\ncbase itself, or of net\\config\\shell\\inc for shell\\folder, and not that of net\\config\\inc,
# which leaves out the help and menu declarations they use)
YUFI=; if [ -n "$(macro PRECOMPILED_CXX | tr -d " ")" ] && macro PRECOMPILED_OPTION | tr " " "\n" | grep -qixE "[-/]Yu"; then
  ph=$(macro PRECOMPILED_INCLUDE | tr -d " " | tr "\\\\" /); [ -z "$ph" ] || { ph=$(inview $ph); for i in $INCS; do i=${i#-I}; [ ! -f "$i/$(basename $ph)" ] || { ph=$i/$(basename $ph); break; }; done; [ ! -f "$ph" ] || YUFI="-FI$ph"; }
fi
one() {
  local f=$1 b=$(basename "${1%.*}" | tr A-Z a-z)
  case $f in
  *.asm) ntas $DIR/${b}_asm.obj $f $CDEFS $ADEFS $INCS ;;
  *.[Cc][Pp][Pp]|*.[Cc][Xx][Xx]) ntcc $DIR/$b.obj $f $YUFI $CDEFS $INCS ;;
  *) ntcc $DIR/$b.obj $f $CDEFS $INCS ;;
  esac
}
# what pass 0 publishes, PASS0_PUBLISH: {FILE=PLACE;PLACE...}, a header MIDL made or one of the
# component to where the others of the project include it ({$(O)\pnp.h=..\inc\pnp.h} of pnp\idl)
# (and the files that are no library of PASS1_PUBLISH, which pass 0 made: the header and the stubs MIDL makes in
# net\\homenet\\config\\idl, {$(O)\\saupdate_p.c=..\\dll\\saupdate_p.c}, for the DLL beside it)
for p in $( (macro PASS0_PUBLISH; macro PASS1_PUBLISH) | tr -d " \t" | tr "}" "\n" | tr -d "{"); do
  case $p in *=*) ;; *) continue ;; esac
  case ${p%%=*} in *.[Ll][Ii][Bb]|*.[Oo][Bb][Jj]) continue ;; esac
  f=$(inview "${p%%=*}"); [ -f "$f" ] || { case $(echo "${p%%=*}" | tr "\\\\" /) in obj/arm/*) f=$O/$(basename "$f") ;; esac; }
  [ -f "$f" ] || continue
  for t in $(echo "${p#*=}" | tr ";" " "); do
    t=$(inview "$t"); mkdir -p "$(dirname "$t")"; rm -f "$t"; cp "$f" "$t" && echo "   published ${t#$V/}"
  done
done
skipped=
# (and the source of the precompiled header, PRECOMPILED_SOURCEFILE, which makefile.def compiles and links
# with the objects where SOURCES does not name it: stdafx.cpp of wsecmgr and smlogcfg, whose strings and
# functions are defined there)
PCSF=$(macro PRECOMPILED_SOURCEFILE | tr -d " ")
[ -z "$PCSF" ] || ! macro SOURCES | tr " \\\\" "\n/" | grep -qixF "$(basename "$(echo $PCSF | tr "\\\\" /)")" || PCSF=
for s in $(macro SOURCES) $(macro ARM_SOURCES) $PCSF; do
  [ "$IMPLIB" = 1 ] && continue
  case $s in *.[Cc]|*.[Cc][Pp][Pp]|*.[Cc][Xx][Xx]|*.[Aa][Ss][Mm]) ;; *) continue ;; esac
  [ -z "$ONLY" ] || case " $ONLY " in *" $(basename $(echo $s | tr "\\\\" /)) "*) ;; *) continue ;; esac
  f=$(inview $s)
  # (the file of that name whatever its case, as NT finds it)
  [ -f "$f" ] || { n=$(ls "$(dirname $f)" 2>/dev/null | grep -ixF "$(basename $f)" | head -1) && f=$(dirname $f)/$n; }
  # (or, a source named without a directory, in the directory above, as the inference rules of
  # makefile.def find it, {..\}.cxx{$(O)}.obj: fontmath.cxx of ntgdi\math\daytona)
  case $s in *[\\/]*) ;; *) [ -f "$f" ] || { n=$(ls "$(dirname $VD)" 2>/dev/null | grep -ixF "$s" | head -1) && [ -n "$n" ] && f=$(dirname $VD)/$n; } ;; esac
  # (or in $(O), where pass 0 made it: the stubs of rpc\runtime\rtifs, {$(O)\}.c{$(O)\}.obj)
  case $s in *[\\/]*) ;; *) [ -f "$f" ] || { n=$(ls "$O" 2>/dev/null | grep -ixF "$s" | head -1) && [ -n "$n" ] && f=$O/$n; } ;; esac
  # (or one of $(O) that MIDL wrote in the directory of the component, MIDL_UUIDDIR=. of spooler\idl:
  # $(O)\bidispl_i.c)
  case $(echo $s | tr "\\\\" /) in obj/arm/*) [ -f "$f" ] || { n=$(ls "$VD" 2>/dev/null | grep -ixF "$(basename "$(echo $s | tr "\\\\" /)")" | head -1) && [ -n "$n" ] && f=$VD/$n; } ;; esac
  # (or the source of that name of another language, in its directory or in $(O): the object is
  # made of whichever is there, by the inference rules; ..\agfxc.c and ..\audiosrv_c.cpp of winmm,
  # which are agfxc.cpp and the audiosrv_c.c MIDL made)
  if [ ! -f "$f" ]; then
    p=$(inview $s); b=$(basename "${p%.*}")
    for e in c cpp cxx; do
      n=$(ls "$(dirname $p)" 2>/dev/null | grep -ixF "$b.$e" | head -1); [ -n "$n" ] && { f=$(dirname $p)/$n; break; }
      n=$(ls "$O" 2>/dev/null | grep -ixF "$b.$e" | head -1); [ -n "$n" ] && { f=$O/$n; break; }
    done
  fi
  # (or one named in the directory above that is in the directory of the component itself or in its
  # $(O), by the same rules: ..\epmap.c and ..\DbgIdl_s.c of rpc\runtime\epmap, ..\credapi.c of lsa\netclient)
  if [ ! -f "$f" ]; then
    case $(echo $s | tr "\\\\" /) in ../*) b=$(basename "$(echo $s | tr "\\\\" /)")
      n=$(ls "$VD" 2>/dev/null | grep -ixF "$b" | head -1)
      if [ -n "$n" ]; then f=$VD/$n; else n=$(ls "$O" 2>/dev/null | grep -ixF "$b" | head -1); [ -n "$n" ] && f=$O/$n; fi ;;
    esac
  fi
  # (or one MIDL made in the $(O) of a directory of INCLUDES: mobsyncp_i.c of syncmgr\types\uuid, whose
  # INCLUDES is ..\idl, where the interface ids of mobsyncp.idl are written)
  if [ ! -f "$f" ]; then
    for id in $(macro INCLUDES | tr ";" " "); do
      case $id in *\$\(*) continue ;; esac
      n=$(inview "$id/obj/arm/$(basename "$(echo $s | tr "\\\\" /)")"); [ -f "$n" ] && { f=$n; break; }
    done
  fi
  if [ ! -f "$f" ]; then
    case "$ARMSTUB: $(macro ARM_SOURCES) " in 1:*" $s "*) skipped="$skipped $(basename $s)"; continue ;; esac
    echo "   no source $s"; touch $DIR/missing; continue
  fi
  par one $f
done
pwait
# (and the objects of $(O) that NTTARGETFILES names, which the inference rules of makefile.def compile
# of a source of $(O) or of the component and which are not in the library, for the images of other
# components to link by their path: api_rpc_c.obj and rm_rpc_s.obj of base\cluster\service\idl, the
# client stub of clusapi.dll; beside the libraries of the component, where those images find them)
if [ "$IMPLIB" != 1 ] && [ -z "$ONLY" ]; then
  for t in $(macro NTTARGETFILES); do
    t=$(echo $t | tr "\\\\" /); case $t in obj/arm/*.[Oo][Bb][Jj]) ;; *) continue ;; esac
    b=$(basename "${t%.*}"); f=
    for e in c cpp cxx; do
      for dd in $O $VD; do n=$(ls "$dd" 2>/dev/null | grep -ixF "$b.$e" | head -1); [ -n "$n" ] && { f=$dd/$n; break 2; }; done
    done
    [ -n "$f" ] || { echo "   NTTARGETFILES: no source of $t"; continue; }
    mkdir -p $DIR/nt1; b=$(echo $b | tr A-Z a-z)
    ntcc $DIR/nt1/$b.obj $f $CDEFS $INCS && cp $DIR/nt1/$b.obj $OUT/ && echo "   wrote ${OUT#/work/RASPI/}/$b.obj (NTTARGETFILES)" || exit 1
  done
fi
# (KEEP=1: the objects, in obj/xp/objs/<component>)
[ "${KEEP:-0}" = 1 ] && { mkdir -p /work/RASPI/obj/xp/objs/$COMP; cp $DIR/*.obj /work/RASPI/obj/xp/objs/$COMP/; }
# (ONLY: the messages of each, the first errors)
[ -z "$ONLY" ] || for e in $DIR/*.err; do [ -s $e ] && { echo "--- $(basename $e .obj.err)"; grep -E "error|could be|while trying|warning C4013|warning C40(20|24|28|47)|warning C4133" $e | head -${ERRS:-15}; }; done
[ -z "$skipped" ] || echo "   ARM sources not yet in the port (ARMSTUB):$skipped"
echo "   $PAROK compiled, $PARFAIL failed$([ -e $DIR/missing ] && echo ", sources missing")"
[ $PARFAIL -eq 0 ] && [ ! -e $DIR/missing ] || exit 1
# (a component of no target whose sources are all interfaces and messages: pass 0 was all of it)
# (and resource scripts, which makefile.def compiles there for the image that links the .res by its path:
# forms3r.res of inetcore\\mshtml\\src\\f3\\rsrc, in the TARGETLIBS of mshtml.dll; beside the libraries of
# the component, as those of a library directory below)
if [ $TT = NOTARGET ] && [ $PAROK -eq 0 ]; then
  for s in $(macro SOURCES); do
    case $s in *.[Rr][Cc]) ;; *) continue ;; esac
    f=$(inview $s); [ -f "$f" ] || continue; b=$(basename $f); b=${b%.*}
    (cd $(dirname $f) && rc -nologo $CDEFS $(rcincs) -I. -fo $OUT/$b.res $(basename $f)) > $DIR/$b.rc.err 2>&1 && echo "   wrote ${OUT#/work/RASPI/}/$b.res" || { echo "   RC FAIL $s: $(grep -m1 -iE "error|fatal" $DIR/$b.rc.err)"; exit 1; }
  done
fi
# (and the objects of NTTARGETFILE1 of a C source pass 0 made, published as objects by PASS1_PUBLISH: the proxy of
# com\\published\\idlole\\comcat, {$(O)\\comcat_p.obj=$(PROJECT_LIB_PATH)\\comcatprxy.obj}, which actxprxy.dll links)
if [ $TT = NOTARGET ] && [ $PAROK -eq 0 ]; then
  for t in $(macro NTTARGETFILE1); do
    b=$(basename "$(echo $t | tr "\\\\" /)"); case $b in *.[Oo][Bb][Jj]) ;; *) continue ;; esac
    c=$O/${b%.*}.c; [ -f "$c" ] || continue
    # (without the defines of the component, which serve its header of identifiers alone, and with
    # REGISTER_PROXY_DLL, as the rule of comcat makefile.inc compiles it: comcat_warning.h undoes them)
    PD=" $CDEFS "; for d in $(macro C_DEFINES); do PD=${PD// $d / }; done
    ntcc $DIR/$b $c $PD -DREGISTER_PROXY_DLL $INCS || exit 1
    for p in $(macro PASS1_PUBLISH | tr -d "{}" | tr ";" " "); do
      o=$(basename "$(echo ${p%%=*} | tr "\\\\" /)"); l=$(basename "$(echo ${p#*=} | tr "\\\\" /)")
      [ "$(echo $o | tr A-Z a-z)" = "$(echo $b | tr A-Z a-z)" ] || continue
      case $l in *.[Oo][Bb][Jj]) cp $DIR/$b /work/RASPI/obj/xp/lib/$l && echo "   wrote obj/xp/lib/$l" ;; esac
    done
  done
fi
[ $TT = NOTARGET ] && [ $PAROK -eq 0 ] && { echo "   made the targets of pass 0 of $COMP"; exit 0; }
# (and an image of no source of its own, its SOURCES all interfaces: sapi\include of enduser\speech, a
# DYNLINK of the name sapi for the headers MIDL makes, whose image would be the run-time alone, which
# the build of XP put in place of nothing (sapi\sapi makes sapi.dll after it); not linked, over the real one)
if [ $PAROK -eq 0 ] && [ -z "$ONLY" ] && [ "$IMPLIB" != 1 ] && case $TT in DYNLINK|PROGRAM) true ;; *) false ;; esac &&
   [ -z "$(printf "%s\n" $(macro SOURCES) $(macro ARM_SOURCES) $(macro OBJLIBFILES) | grep -viE "\.(idl|mc)$")" ]; then
  echo "   made the targets of pass 0 of $COMP (no source of its own to link)"; exit 0
fi
[ -z "$ONLY" ] || exit 0
# (a library with the objects of the libraries of OBJLIBFILES, as makefile.def merges them: the
# dload.lib of mergedcomponents, of the dload libraries of each project, found by name)
OLIBS=
for l in $(macro OBJLIBFILES); do
  c=; p=$(echo $l | tr "\\\\" /); case $p in /work/nt/*/obj/arm/*) c=${p#/work/nt/}; c=${c%%/obj/arm/*} ;; esac; b=$(basename "$p"); f=$(find /work/RASPI/obj/xp/lib -iname "$b" 2>/dev/null | head -1)
  # (an object its makefile.inc takes out of the C run-time library, MAIN_CRT_LIB: the XML parser, which
  # links its own selection of libcmt.lib and no run-time DLL: out of that library of the NT 4.0 build)
  if [ -z "$f" ]; then case $b in *.[Oo][Bb][Jj])
    ml=$(basename "$(macro MAIN_CRT_LIB | tr -d " " | tr "\\\\" /)"); xl=; [ -z "$ml" ] || xl=$(find /work/RASPI/obj/um -maxdepth 1 -iname "$ml" 2>/dev/null | head -1)
    if [ -n "$xl" ]; then
      m=$(lib -nologo -list $xl 2>/dev/null | tr -d "\r" | grep -iE "(^|[\\\\/])$b\$" | head -1)
      [ -n "$m" ] && lib -nologo -extract:$m -out:$DIR/crt_$b $xl > /dev/null 2>&1 && f=$DIR/crt_$b
    fi ;; esac; fi
  [ -n "$f" ] && OLIBS="$OLIBS $f" || echo "   not built yet: $b${c:+ ($c)}"
done
# (and the libraries of other directories its makefile.inc merges into it, NTTARGETFILES=comblib of
# admin\\netui: COMBINE_SOURCELIBS into COMBINE_TARGETLIB, the library of its own name, by the rules
# $(UI)\\common\\src\\makefile.inc has for the machines it knows; uimisc.lib of netui\\common\\src\\misc\\bin,
# of buffer.lib, misc.lib, trace.lib and the others, which netui0.dll links)
if [ -n "$MK" ] && printf "%s\n" $(macro NTTARGETFILES) | grep -qix comblib; then
  for l in $(tr -d "\r" < $VD/$MK | awk "/^COMBINE_SOURCELIBS[ \t]*=/ { on = 1; sub(/^[^=]*=/, \"\") } on { c = sub(/\\\\[ \t]*\$/, \"\"); print; if (!c) on = 0 }"); do
    p=$(realpath -m "/$COMP/$(echo $l | tr "\\\\" / | sed "s|\$(O)|obj/arm|")"); c=${p#/}; c=${c%%/obj/arm/*}
    f=$(find /work/RASPI/obj/xp/lib/$c -maxdepth 1 -iname "$(basename $p)" 2>/dev/null | head -1)
    [ -n "$f" ] && OLIBS="$OLIBS $f" || echo "   not built yet: $(basename $p) ($c)"
  done
fi
if [ $TT = LIBRARY ]; then
  ntlib $OUT/$NAME.lib $DIR/*.obj $OLIBS && echo "   wrote ${OUT#/work/RASPI/}/$NAME.lib" || exit 1
  # (and the resources a library directory compiles for the image that links them by their name,
  # ..\xlate\$(O)\extapi.res of rasapi32: beside the library; a failure is said and no more)
  for s in $(macro SOURCES); do
    case $s in *.[Rr][Cc]) ;; *) continue ;; esac
    f=$(inview $s); [ -f "$f" ] || continue; b=$(basename $f); b=${b%.*}
    (cd $(dirname $f) && rc -nologo $CDEFS $(rcincs) -I. -fo $OUT/$b.res $(basename $f)) > $DIR/$b.rc.err 2>&1 && echo "   wrote ${OUT#/work/RASPI/}/$b.res" || echo "   RC FAIL $s: $(grep -m1 -iE "error|fatal" $DIR/$b.rc.err)"
  done
  # (and the libraries its makefile.inc makes beside it in pass 1, NTTARGETFILES: cmole32.lib of
  # ole32\common, of rwlock.cxx compiled once more and common.lib; tools/xpmklibs.pl reads the rules)
  if [ -n "$MK" ] && [ -n "$(macro NTTARGETFILES)$(macro NTTARGETFILE1)" ]; then
    XL=; XO=
    while read -r k n s d; do
      case $k in
      L) [ -z "$XL" ] || { ntlib $OUT/$XL $XO && echo "   wrote ${OUT#/work/RASPI/}/$XL"; }; XL=$n; XO= ;;
      # (a source of $(O), as the rule names it: $(O)\TimeEng_i.c, which MIDL made, of time\idl)
      O) s=${s//\$(O)/$VD/obj/arm}; ntcc $DIR/x_$n $(inview $s) $CDEFS $d $INCS && XO="$XO $DIR/x_$n" || exit 1 ;;
      A) XO="$XO $OUT/$n" ;;
      esac
    # (and the library of the component itself where a rule of the makefile.inc makes it of objects that
    # SOURCES does not name, when SOURCES gave none: prxyguid.lib of time\\idlproxy, "LIB $(O)\\mstimep_i.obj /out:$(O)\\prxyguid.lib")
    done < <(nmk_flat $VD/$MK | perl /work/RASPI/tools/xpmklibs.pl $(macro NTTARGETFILES) $(macro NTTARGETFILE1) $(ls $DIR/*.obj > /dev/null 2>&1 || echo $NAME.lib); echo L)
  fi
  # (a library its TARGETPATH puts in the $(O) of a directory above, ..\..\$(_OBJ_DIR) of hwdb\utils\main:
  # there too, where what links it names it, ..\hwdb\$(O)\utils.lib)
  TP=$(macro TARGETPATH | tr -d " " | tr "\\\\" /)
  case $TP in ..*) td=$(realpath -m "/$COMP/$TP"); td=${td%/obj}; mkdir -p /work/RASPI/obj/xp/lib$td && cp $OUT/$NAME.lib /work/RASPI/obj/xp/lib$td/ && echo "   wrote obj/xp/lib$td/$NAME.lib" ;;
    # (or of a directory of libraries of its project, $(SECURITY_LIB_DEST)\obj: ds\security\lib, where
    # crypt32 names unicode.lib; not the library of that name of another project)
    /work/nt/*/obj) td=/${TP#/work/nt/}; td=${td%/obj}; mkdir -p /work/RASPI/obj/xp/lib$td && cp $OUT/$NAME.lib /work/RASPI/obj/xp/lib$td/ && echo "   wrote obj/xp/lib$td/$NAME.lib" ;;
    # (or of another directory of its project, $(PROJECT_ROOT)\\ui\\shellext\\lib\\$(PLATFORM_SUFFIX): the
    # common.lib of printscan\\ui\\shellext\\common that wiashext.dll links, not that of another project)
    /work/nt/*) td=$(realpath -ms "/${TP#/work/nt/}"); mkdir -p /work/RASPI/obj/xp/lib$td && cp $OUT/$NAME.lib /work/RASPI/obj/xp/lib$td/ && echo "   wrote obj/xp/lib$td/$NAME.lib" ;;
  esac
  # (or the copy of it its makefile.inc makes in the $(O) of another directory, a target of NTTARGETFILES of
  # its own name: $(DSUI_DIR)\lib\$(PLATFORM)\$(O)\common.lib of shell\ext\dsui\common, which dsuiext links)
  for t in $(macro NTTARGETFILES); do
    p=$(echo $t | tr "\\\\" / | sed "s|/obj/[*]/|/obj/arm/|")
    [ "$(basename $p | tr A-Z a-z)" = "$(echo $NAME.lib | tr A-Z a-z)" ] || continue
    case $p in /work/nt/*/obj/arm/*) ;; */obj/arm/*) p=/work/nt$(realpath -m "/$COMP/$p") ;; *) continue ;; esac
    c2=${p#/work/nt/}; c2=${c2%%/obj/arm/*}; [ "$c2" != "$COMP" ] || continue
    mkdir -p /work/RASPI/obj/xp/lib/$c2 && cp $OUT/$NAME.lib /work/RASPI/obj/xp/lib/$c2/ && echo "   wrote obj/xp/lib/$c2/$NAME.lib"
  done
  # (and under the name PASS1_PUBLISH publishes it by, {$(O)\crypt.lib=$(PROJECT_LIB_PATH)\sys003.lib}:
  # what the images that link it name)
  for p in $(macro PASS1_PUBLISH | tr -d "{}" | tr ";" " "); do
    o=$(basename "$(echo ${p%%=*} | tr "\\\\" /)"); l=$(basename "$(echo ${p#*=} | tr "\\\\" /)")
    case $o:$l in *.[Ll][Ii][Bb]:*.[Ll][Ii][Bb]) ;; *) continue ;; esac
    [ "$(echo $o | tr A-Z a-z)" = "$(echo $NAME.lib | tr A-Z a-z)" ] || continue
    # (and where its path puts it among the published libraries of its project, public\internal\shell\lib:
    # dload.lib is the name of a library of every project)
    pd=$(dirname "$(echo ${p#*=} | tr "\\\\" / | tr A-Z a-z)"); case $pd in /work/nt/public/*) pd=${pd#/work/nt}; pd=${pd%/arm}; mkdir -p /work/RASPI/obj/xp/lib$pd && cp $OUT/$NAME.lib /work/RASPI/obj/xp/lib$pd/$l ;; esac
    # (under its own name too when it is published to the libraries of the SDK: uuid.lib of mergedcomponents)
    [ "$(echo $l | tr A-Z a-z)" != "$(echo $o | tr A-Z a-z)" ] || case $(echo ${p#*=} | tr "\\\\" / | tr A-Z a-z) in */public/sdk/lib/*) ;; *) continue ;; esac
    cp $OUT/$NAME.lib /work/RASPI/obj/xp/lib/$l && echo "   wrote obj/xp/lib/$l (published)"
    # (said as the DLLs that publish theirs are, below: a DLL of that name then keeps its import libraries
    # with those of its component, and links this one: sapi.lib of enduser\speech\sapi\lib, the identifiers
    # of SAPI, which sapi.cpl links; sapi.dll and sapi.cpl are of the name sapi too)
    [ "$(echo $l | tr A-Z a-z)" != "$(echo $o | tr A-Z a-z)" ] || { mkdir -p /work/RASPI/obj/xp/lib/.published; echo $COMP > /work/RASPI/obj/xp/lib/.published/$(echo $NAME | tr A-Z a-z); }
  done
  exit 0
fi
# (NOTARGET: an object of $(O) that PASS1_PUBLISH publishes as a library, {$(O)\x.obj=...\y.lib}, in
# obj/xp/lib: kernel32dloadhandler.lib of base\dloadhandler, the delay-load helper of DELAYLOAD)
if [ $TT = NOTARGET ]; then
  # (its objects kept where the libraries of the component are, as those of an image below, for another
  # that links one of them by its path: $(IDL_OBJDIR)\icust_p.obj and the other proxies of
  # admin\darwin\src\idl, which msi.dll names in its TARGETLIBS)
  if ls $DIR/*.obj > /dev/null 2>&1; then ntlib $OUT/objs.lib $DIR/*.obj && echo "   wrote ${OUT#/work/RASPI/}/objs.lib"; fi
  # (and the libraries its makefile makes of its objects in pass 1, NTTARGETFILE1: shguid.lib of
  # $(O)\shguid.obj, "lib -out:$@ $**" of shell\lib\shguid; each of the object of its name)
  for t in $(macro NTTARGETFILE1); do
    l=$(basename "$(echo $t | tr "\\\\" /)")
    case $l in *.[Ll][Ii][Bb]) [ -f $DIR/${l%.*}.obj ] && ntlib /work/RASPI/obj/xp/lib/$l $DIR/${l%.*}.obj && echo "   wrote obj/xp/lib/$l" ;; esac
  done
  for p in $(macro PASS1_PUBLISH | tr -d "{}" | tr ";" " "); do
    o=$(basename "$(echo ${p%%=*} | tr "\\\\" /)"); l=$(basename "$(echo ${p#*=} | tr "\\\\" /)")
    case $o:$l in *.[Oo][Bb][Jj]:*.[Ll][Ii][Bb]) ntlib /work/RASPI/obj/xp/lib/$l $DIR/${o%.*}.obj && echo "   wrote obj/xp/lib/$l" ;; esac
  done
  exit 0
fi

# An image (makefile.def): its import library from its DLLDEF, then the image, linked native with
# the libraries it names that are built here
# (an image of libraries alone has none: winsrv, of usersrvl.lib and consrvl.lib)
OL=; if [ "$IMPLIB" != 1 ] && ls $DIR/*.obj > /dev/null 2>&1; then ntlib $DIR/objs.lib $DIR/*.obj || exit 1; OL=$DIR/objs.lib; fi
# (kept where the libraries of the component are, for another that links an object of this one by its
# path: ..\smlogsvc\$(O)\utils.obj of smlogcfg, of the program smlogsvc)
case $TT in PROGRAM|DYNLINK) [ -z "$OL" ] || cp $OL $OUT/objs.lib ;; esac
IL=/work/RASPI/obj/xp/lib IMG=/work/RASPI/obj/xp/image; mkdir -p $IMG
# (the image of a side by side assembly, SXS_BINPLACE_DIR3 of makefile.def without SXS_BINPLACE_ALSO_ROOT, is
# no file of system32: XP places it in the "asms" tree alone. Here obj/xp/image/asms/<version>/<short name>,
# of which make-xpasms.sh makes the assembly: comctl32.dll version 6, beside the version 5 of system32)
SXD=$(macro SXS_BINPLACE_DIR3 | tr -d " " | tr "\\\\" / | tr A-Z a-z)
if [ -n "$SXD" ] && [ -z "$(macro SXS_BINPLACE_ALSO_ROOT | tr -d " ")" ]; then IMG=$IMG/$SXD; mkdir -p $IMG; fi
# (and the import libraries of a DLL that publishes none, where another DLL of its name publishes its own
# (PASS1_PUBLISH of NAME.lib): with the libraries of its component, not over the published ones)
ILN=$IL; OWN=$IL/.published/$(echo $NAME | tr A-Z a-z)
if macro PASS1_PUBLISH | grep -qi "$NAME\.lib *="; then mkdir -p $IL/.published; echo $COMP > $OWN
elif [ -f $OWN ] && [ "$(cat $OWN)" != "$COMP" ]; then ILN=$IL/$COMP; mkdir -p $ILN; echo "   import libraries in obj/xp/lib/$COMP ($(cat $OWN) publishes $NAME.lib)"; fi
case $TT in HAL|DYNLINK|GDI_DRIVER) EXT=dll ;; PROGRAM) EXT=exe ;; *) EXT=sys ;; esac
# (the extension by the type: TARGETEXT is lib outside the DLL pass of XP, in which it is that of
# the sources: drv of winspool.drv)
if [ $TT = DYNLINK ]; then X=$(SRCMACROS="MAKEDLL=1" bash srcmacro.sh $D/sources TARGETEXT | tr -d " "); case $X in ""|lib|dll) ;; *) EXT=$X ;; esac; fi
# (the files beside the image, its map, debug information and link messages, by its name; by its name and
# extension for a type library, whose name is that of the DLL whose interfaces it describes: mshtml.tlb of
# inetcore\\mshtml\\src\\f3\\tlb beside mshtml.dll, whose map the next link of the DLL reads)
SB=$NAME; case $EXT in tlb|olb) SB=$NAME.$EXT ;; esac
DEFA=
DEF=$(macro DLLDEF | tr -d " "); DEF=${DEF/\$(@B)/$NAME}
# (a program is linked with no .def unless its sources file names one: the default of makefile.def,
# $(@B).def, is for DLLs. notepad.def and fontview.def, kept from the 16-bit programs, name window
# procedures that are not exported)
case $TT in PROGRAM|PROGLIB|UMAPPL_NOLIB) [ -n "$PROGLIB" ] || grep -qi "DLLDEF" $D/sources 2> /dev/null || DEF= ;; esac
[ -n "$PROGLIB" ] && [ -z "$DEF" ] && DEF=$NAME.def
# (nor a DLL of resources alone, RESOURCE_ONLY_DLL, which makefile.def links with no exports: the
# dfrgres.def beside DfrgRes.rc names a DllMain no source of it has)
[ $TT = DYNLINK ] && [ -n "$(macro RESOURCE_ONLY_DLL | tr -d " ")" ] && DEF=
# (the default of makefile.def, $(@B).def, names no file for a driver that exports nothing; a .def
# of $(O) is made by the rules of makefile.def from the .src of its name, there or in the directory
# above, {..\}.src{$(O)}.def: class.src, wmilib.src, ..\kernel32.src of kernel32\daytona)
DEFF=; [ -n "$DEF" ] && DEFF=$(inview $DEF)
# (a .def the makefile.inc of the component makes: $(O)\creduip.def of credui, of its .src)
if [ -n "$DEF" ] && [ ! -f "$DEFF" ] && [ -n "$MK" ] && NMK_RULE=1 nmk ${COMP} $MK "$DEFF" $O > /dev/null 2>&1; then
  run ${COMP} $MK "$DEFF" $O || { fail0 "$DEF"; }
fi
if [ -n "$DEF" ] && [ ! -f "$DEFF" ]; then
  B=$(basename $(echo $DEF | tr "\\\\" /) .def).src
  DEFF=$(ls $VD/* 2>/dev/null | grep -ixF "$VD/$B" | head -1)
  [ -n "$DEFF" ] || DEFF=$(ls $(dirname $VD)/* 2>/dev/null | grep -ixF "$(dirname $VD)/$B" | head -1)
  # (or from the .def of its name in the directory, {}.def{$(O)}.def: basesrv.def)
  B=${B%.src}.def
  [ -n "$DEFF" ] || DEFF=$(ls $VD/* 2>/dev/null | grep -ixF "$VD/$B" | head -1)
  # (or in the directory above: ..\comdlg32.def of comdlg32\winnt)
  [ -n "$DEFF" ] || DEFF=$(ls $(dirname $VD)/* 2>/dev/null | grep -ixF "$(dirname $VD)/$B" | head -1)
fi
if [ -n "$DEFF" ] && [ -f "$DEFF" ]; then
  # (through the C preprocessor with the defines of the machine when it has directives: hal.src)
  tr -d "\r\032" < "$DEFF" > $DIR/$NAME.pp
  # (an export by ordinal of a C++ function, by the decorated name the map of the last link of the image
  # has for it, as the librarian of XP finds it in the objects: tools/xpdefdeco.pl)
  [ ! -f $IMG/$SB.map ] || perl /work/RASPI/tools/xpdefdeco.pl $IMG/$SB.map $DIR/$NAME.pp $DIR/cppnames.asm
  # (what it includes found from its own directory: ..\\query.org of query.def)
  # (and from the include path of the component: rxovride.h of rdbss.src, in rdbss\inc)
  if grep -qE "^ *#|/[*]|^ *//" $DIR/$NAME.pp || case $DEFF in *.[Ss][Rr][Cc]) true ;; *) false ;; esac; then
    # (ULTRAPRIVATE, of the .src of the shell: PRIVATE in every import library, shell\makefile.inc)
    cl -nologo -EP -DULTRAPRIVATE=PRIVATE $CDEFS -I$(dirname "$DEFF") $INCS -Tc $DIR/$NAME.pp 2> /dev/null | sed "/^\s*$/d" > $DIR/$NAME.def
    # (and the private import library of a DLL of the shell, PRIV_LIB, shlwapip.lib: the exports the
    # .src marks PRIVATE in it too, for the other DLLs of the shell)
    # (or those the .src marks PRIVATEEXPORT, PRIVATE unless that is defined empty: certclip.lib of certcli,
    # $(O)\\certclip.lib, which its makefile.inc makes so; the library by its name)
    PL=$(basename "$(macro PRIVLIB | tr -d " " | tr "\\\\" /)")
    PX=-DPRIVATE=; grep -q PRIVATEEXPORT $DIR/$NAME.pp && PX=-DPRIVATEEXPORT=
    if [ -n "$PL" ]; then
      cl -nologo -EP $PX -DULTRAPRIVATE=PRIVATE $CDEFS -I$(dirname "$DEFF") $INCS -Tc $DIR/$NAME.pp 2> /dev/null | sed "/^\s*$/d" > $DIR/$NAME.priv.def
      lib -nologo -machine:arm -def:$DIR/$NAME.priv.def -name:$NAME.$EXT -out:$ILN/$PL > $DIR/implibp.err 2>&1 && echo "   wrote obj/xp/lib/$PL (private import library)"
    fi
  else
    cp $DIR/$NAME.pp $DIR/$NAME.def
  fi
  lib -nologo -machine:arm -def:$DIR/$NAME.def -name:$NAME.$EXT -out:$ILN/$NAME.lib > $DIR/implib.err 2>&1 || { cat $DIR/implib.err; exit 1; }
  echo "   wrote obj/xp/lib/$NAME.lib (import library)"
  # (and the C++ names of its exports by name, each a jump to the export: AccRewriteSetNamedRights of ntmarta)
  if [ -s $DIR/cppnames.asm ]; then
    ntas $DIR/cppnames_asm.obj $DIR/cppnames.asm && lib -nologo -out:$ILN/$NAME.lib $ILN/$NAME.lib $DIR/cppnames_asm.obj > $DIR/implibc.err 2>&1 && echo "   C++ names of exports in obj/xp/lib/$NAME.lib" || { cat $DIR/implibc.err 2>/dev/null; exit 1; }
  fi
  # (and the objects the DLL gives those that link it, in its import library, DLLLIBOBJECTS: the constant
  # in6addr_any of ws2_32, $(O)\ipconst.obj, which is data of each image and no export)
  for o in $(macro DLLLIBOBJECTS); do
    ob=$(basename "$(echo $o | tr "\\\\" /)" | tr A-Z a-z)
    # (a library of another component among them, the identifiers of the shell in shell32.lib:
    # shguid.lib of shell\\lib, which mplay32 takes CLSID_ShellLink from: by its name, built)
    ol=; case $ob in *.lib) ol=$(find $IL -iname "$ob" 2>/dev/null | head -1) ;; esac
    if [ -n "$ol" ]; then lib -nologo -out:$ILN/$NAME.lib $ILN/$NAME.lib $ol > $DIR/implibo.err 2>&1 && echo "   $ob in obj/xp/lib/$NAME.lib" || { cat $DIR/implibo.err; exit 1; }
    elif [ -f $DIR/$ob ]; then lib -nologo -out:$ILN/$NAME.lib $ILN/$NAME.lib $DIR/$ob > $DIR/implibo.err 2>&1 && echo "   $ob in obj/xp/lib/$NAME.lib" || { cat $DIR/implibo.err; exit 1; }
    else echo "   the import library lacks $ob (its sources are not compiled for an import library alone)"; fi
  done
  # (and an import library its makefile makes of another definition of the same DLL, NTTARGETFILES:
  # mprp.lib of mprp.def, with the exports mpr.def keeps PRIVATE; net\winnet)
  for t in $(macro NTTARGETFILES) $(macro NTTARGETFILE1); do
    l=$(basename "$(echo $t | tr "\\\\" /)"); case $l in *.[Ll][Ii][Bb]) ;; *) continue ;; esac
    d2=$(ls $VD 2>/dev/null | grep -ixF "${l%.*}.def" | head -1); [ -n "$d2" ] && [ "${l%.*}" != "$NAME" ] || continue
    tr -d "\r\032" < $VD/$d2 > $DIR/${l%.*}.def
    # (with the objects where the rule of the makefile has them, $(LIBRARY_OBJS): a C++ function among the
    # exports is then imported under its decorated name, SyncMgrRasProc of mobsyncp.lib, which netshell takes)
    PLO2=; [ -z "$MK" ] || [ -z "$OL" ] || ! grep -qi "LIBRARY_OBJS" $VD/$MK || PLO2=$OL
    lib -nologo -machine:arm -def:$DIR/${l%.*}.def -name:$NAME.$EXT -out:$IL/$l ${PLO2:+-nodefaultlib $PLO2} > $DIR/implib2.err 2>&1 && echo "   wrote obj/xp/lib/$l (import library of ${d2})" || { echo "   LIB FAIL $l"; grep -m3 -E "error|LNK" $DIR/implib2.err | tr -d "\r"; }
  done
  DEFA=-def:$DIR/$NAME.def
  # (and the private import library, of the exports PRIVATE too, that the makefile.inc of the
  # component makes in the pass of the images of XP of its .def with PRIVATE defined empty, which
  # images of the system link: user32p.lib (TARGETNAMEP), kernl32p.lib (the rule of its .def))
  PN=$(macro TARGETNAMEP | tr -d " ")
  [ -n "$PN" ] || [ -z "$MK" ] || PN=$(nmk_flat $VD/$MK | sed -nE "s/^\\\$\\(O\\)\\\\([A-Za-z0-9_]+p)\\.def *:.*/\\1/p" | head -1)
  # (or of another name, a .def whose rule preprocesses that of the DLL with PRIVATE defined empty:
  # $(O)\authzi.def of ds\security\authz, for authzi.lib, which termsrv.dll links)
  [ -n "$PN" ] || [ -z "$MK" ] || PN=$(nmk_flat $VD/$MK | grep -B1 -e "-DPRIVATE=" | sed -nE "s/^\\\$\\(O\\)\\\\([A-Za-z0-9_]+)\\.def *:.*/\\1/p" | head -1); [ "$PN" != "$NAME" ] || PN=
  if [ -n "$PN" ]; then
    sed -E "s/[[:space:]]PRIVATE([[:space:]]|$)/\\1/" $DIR/$NAME.def > $DIR/$PN.def
    # (with the objects of the image where its makefile.inc makes the library of them too, $(LIBRARY_OBJS):
    # an export that is a C++ function is then imported under its decorated name, SyncMgrRasProc of mobsync)
    PLO=; [ -z "$MK" ] || [ -z "$OL" ] || ! grep -qi "LIBRARY_OBJS" $VD/$MK || PLO=$OL
    # (or of the definition alone, where exports are in the libraries the image links rather than in its
    # objects: the PdhiPla functions of pdhp.lib, in pdhpla.lib of the LINKLIBS of pdh.dll)
    lib -nologo -machine:arm -def:$DIR/$PN.def -name:$NAME.$EXT -out:$ILN/$PN.lib ${PLO:+-nodefaultlib $PLO} > $DIR/implib.err 2>&1 ||
      { [ -n "$PLO" ] && lib -nologo -machine:arm -def:$DIR/$PN.def -name:$NAME.$EXT -out:$ILN/$PN.lib > $DIR/implib.err 2>&1; } || { cat $DIR/implib.err; exit 1; }
    echo "   wrote obj/xp/lib/$PN.lib (private import library)"
    # (under the name the rule of the library gives it, where that is not the name of its .def:
    # $(O)\mshtmlp.lib: $(O)\forms3p.def of mshtml)
    PLN=; [ -z "$MK" ] || PLN=$(nmk_flat $VD/$MK | sed -nE "s/^\\\$\\(O\\)\\\\([A-Za-z0-9_]+)\\.lib *: *\\\$\\(O\\)\\\\$PN\\.def.*/\\1/p" | head -1)
    if [ -n "$PLN" ] && [ "$PLN" != "$PN" ]; then cp $ILN/$PN.lib $ILN/$PLN.lib; echo "   wrote obj/xp/lib/$PLN.lib (private import library)"; fi
  fi
fi
[ "$IMPLIB" = 1 ] && exit 0
LIBS=
# the libraries makefile.def gives the type (TARGETLIB: a driver ntoskrnl, hal and wmilib), but the
# image s own, and those of the component
# (in the link pass of XP, MAKEDLL: an EXPORT_DRIVER has none before)
KLIB=; case $TT in LIBRARY) ;; DYNLINK) KLIB=$(SRCMACROS="MAKEDLL=1" bash srcmacro.sh $D/sources TARGETLIB) ;; PROGRAM) KLIB="$(macro TARGETLIB) $(macro UMLIBS)" ;; *) KLIB=$(SRCMACROS="MAKEDLL=1" bash srcmacro.sh $D/sources TARGETLIB); [ -n "$KLIB" ] || KLIB=ntoskrnl.lib ;; esac
# (a program: the libraries of its UMTYPE, ntdll.lib, nt.lib and smdll.lib of an ntss program)
# (in the order of makefile.def: a DLL its LINKLIBS first, then the libraries of its type with the C
# run-time, then TARGETLIBS, so that the DllMain of a library of LINKLIBS, that of ole32 in class.lib, is
# there before the run-time offers its own; a program the run-time and TARGETLIBS first)
LORDER="$KLIB $(macro TARGETLIBS) $(macro LINKLIBS)"; [ $TT = DYNLINK ] && LORDER="$(macro LINKLIBS) $KLIB $(macro TARGETLIBS)"
# (and BO_LIB, which makefile.def links right after the objects, before every other library, with
# BO_LIB2, ntdll.lib, after them all: MPC_Common.lib of pchealth, which helpsvc.exe and pchsvc.dll name so)
[ -z "$(macro BO_LIB | tr -d " ")" ] || LORDER="$(macro BO_LIB) $LORDER ntdll.lib"
# (and the libraries a sources file names as CRTLIBS, which makefile.def links after the others: a
# component puts a library of its own there to have it searched last, the proxy of els.dll)
LORDER="$LORDER $(macro CRTLIBS | tr " " "\n" | grep -i "\.lib" | grep -v "^\$(" | tr "\n" " ")"
# (and the COM support library of the compiler, which its headers name themselves, comdef.h: #pragma
# comment(lib, "comsupp.lib"), and makefile.def links for USE_VCCOM: the tree builds it as vccomsup.lib,
# enduser\\vccomsupport; the port links without default libraries, so it is named here for every
# image, and taken where something of it is wanted)
case $TT:$NAME in DYNLINK:*|PROGRAM:*) [ ! -f $IL/vccomsup.lib ] || LORDER="$LORDER vccomsup.lib" ;; esac
for l in $LORDER; do
  b=$(basename "$(echo $l | tr "\\\\" /)")
  # (not the import library of the image itself; a program may link a library of its own name, though:
  # mmc.exe and mmc.lib, the library of the snap-ins)
  # (unless another component publishes the library of that name: msacm32.drv, the mapper, links the
  # msacm32.lib of msacm32.dll)
  # (nor one named by the path of another component: ..\\lib\\$(O)\\cscui.lib of the LINKLIBS of cscui.dll,
  # the static library of shell\\ext\\cscui\\lib with all the code of the DLL)
  # (nor one in the objects of another component by its full path: $(ROOT)\\src\\time\\src\\$(O)\\datime.lib of datime.dll, the
  # library of the code of the DLL)
  [ $TT != PROGRAM ] && [ "$(echo $b | tr A-Z a-z)" = "$(echo $NAME.lib | tr A-Z a-z)" ] && { [ ! -f "${OWN:-}" ] || [ "$(cat $OWN)" = "$COMP" ]; } && case $(echo $l | tr "\\\\" /) in *..*) false ;; /work/nt/$COMP/*) true ;; /work/nt/*/obj/*|/work/nt/*/obj[A-Za-z0-9_]*/*) false ;; *) true ;; esac && continue
  # (a library of a component of the tree by its path, $(PROJECT_ROOT)\ntos\rtl\user\$(O)\rtl.lib:
  # the build of that component; one of the SDK or of the system by its name)
  # (the path in any case: ..\DAYTONA\obj\arm of ALT_PROJECT, the daytona directory of the tree)
  # (the directory of the objects written obj\\*\\, the star for the machine: the libraries of rpcss)
  # (or $(O)\\ alone, the objects directory of the component itself: $(O)\\util.lib of the LINKLIBS of
  # ntlanman, which TARGETPATH=..\\bin of admin\\netui\\shell\\util puts there, no util.lib of another component)
  # (or a directory of libraries by its TARGETPATH, the star for the machine: $(PROJECT_ROOT)\\ui\\shellext\\lib\\.\\*\\common.lib
  # of wiashext.dll, and the path made plain)
  f=; c=; p=$(echo $l | tr "\\\\" / | sed "s|/obj/[*]/|/obj/arm/|; s|/[*]/|/obj/arm/|"); case $p in /*) p=$(realpath -ms "$p") ;; */obj/arm/*|obj/arm/*) p=/work/nt$(realpath -m "/$COMP/$p") ;; esac; case $p in /work/nt/*/obj/arm/*) c=${p#/work/nt/}; c=${c%%/obj/arm/*}; f=$(find $IL -ipath "$IL/$c/$b" 2>/dev/null | head -1) ;; esac
  # (a library of the SDK by its directory, $(BASEDIR)\\public\\sdk\\lib\\*\\msvcrt.lib of DirectPlay: no component, a library by its name)
  case ${c:-} in public/*/lib) c= ;; esac
  # (an object of a library of that component named by itself, wxcli.obj of wxlpc\client for samsrv: out of
  # the library, where the objects of a component are kept)
  # (or every object of that component, ????????.obj, a name of eight characters or fewer as the command
  # interpreter matches it: the libraries of the component whole. infocomm.dll takes those of common, rdns,
  # cache2 and log\\server so)
  case $b in *[?*]*.[Oo][Bb][Jj]) if [ -n "$c" ]; then for xl in $(find $IL -ipath "$IL/$c/*.lib" 2>/dev/null); do f="$f -wholearchive:$xl"; done; fi ;; esac
  case $b in *.[Oo][Bb][Jj]) if [ -z "$f" ] && [ -n "$c" ]; then
    for xl in $(find $IL -ipath "$IL/$c/*.lib" 2>/dev/null); do
      m=$(lib -nologo -list $xl 2>/dev/null | tr -d "\r" | grep -iE "(^|[\\\\/])$b\$" | head -1)
      [ -n "$m" ] && lib -nologo -extract:$m -out:$DIR/x_$b $xl > /dev/null 2>&1 && { f=$DIR/x_$b; break; }
    done; fi ;; esac
  case $(echo $p | tr A-Z a-z) in /work/nt/public/*/lib/arm/*) pd=$(dirname "$(echo $p | tr A-Z a-z)"); pd=${pd#/work/nt}; pd=${pd%/arm}; [ -n "$f" ] || f=$(find $IL$pd -maxdepth 1 -iname "$b" 2>/dev/null | head -1) ;; esac
  [ -n "$f" ] || f=$(find $IL /work/RASPI/obj/xp/kernel/up -maxdepth 1 -iname "$b" 2>/dev/null | head -1)
  # (or one of the XP build by its name: nt.lib of base\urtl, rsa32.lib the port makes; else one of the
  # NT 4.0 build, the C run-time, uuid.lib: those of XP before those of NT 4.0 of the same name, gre.lib)
  [ -n "$f" ] || f=$(find $IL -iname "$b" 2>/dev/null | head -1)
  # (a library of the NT 4.0 build of the same name only for one named without its component, of the SDK or
  # the C run-time, and said: one the tree builds in a component of its own is that of the component, or
  # not built yet, never the gre.lib of NT 4.0 for that of XP)
  n4=; [ -n "$f" ] || [ -n "${c:-}" ] || { f=$(find /work/RASPI/obj -maxdepth 1 -iname "$b" 2>/dev/null | head -1); n4=1; }
  [ -n "$f" ] || [ -n "${c:-}" ] || { f=$(find /work/RASPI/obj/um -maxdepth 1 -iname "$b" 2>/dev/null | head -1); n4=1; }
  [ -n "$f" ] && [ -n "$n4" ] && echo "   NT 4.0 library: $b"
  # (and with the run-time of NT 4.0, what XP takes of its own that the older lacks: base\\crtsup of the port)
  # (or with its static libraries, libc.lib and libcmt.lib: gdiplus.dll links the run-time into itself, and
  # takes cosf and sinf of it)
  if [ -n "$f" ] && [ -n "$n4" ] && case $(echo $b | tr A-Z a-z) in msvcrt.lib|libc.lib|libcmt.lib) true ;; *) false ;; esac && [ -f $IL/base/crtsup/msvcrtxp.lib ]; then LIBS="$LIBS $IL/base/crtsup/msvcrtxp.lib"; fi
  [ -n "$f" ] && LIBS="$LIBS $f" || echo "   not built yet: $b${c:+ ($c)}"
done
# the DLLs it loads when first called (DELAYLOAD, as makefile.def links it: -delayload of each,
# and the helper that loads them, of DLOAD_ERROR_HANDLER kernel32: kernel32dloadhandler.lib of
# base\dloadhandler, with kernl32p.lib; else delayload.lib)
DLF=
for d in $(macro DELAYLOAD | tr ";" " "); do DLF="$DLF -delayload:$d"; done
if [ -n "$DLF" ]; then
  case $(macro DLOAD_ERROR_HANDLER | tr -d " " | tr A-Z a-z) in kernel32|kernel32.dll) h="kernel32dloadhandler.lib kernl32p.lib" ;; *) h=delayload.lib ;; esac
  for b in $h; do f=$(find $IL -maxdepth 1 -iname $b | head -1); [ -n "$f" ] && LIBS="$LIBS $f" || echo "   not built yet: $b"; done
fi
# (with -n, the strings of the tables ended by a null, where the makefile.inc of the component asks for it,
# RCOPTIONS=-N: net\config, whose code takes a string of the resources where it lies)
RCN=; if cat $VD/makefile.inc $VD/../makefile.inc $VD/../../makefile.inc $VD/../../../makefile.inc 2>/dev/null | tr -d "\r" | grep -qiE "^[[:space:]]*RCOPTIONS[[:space:]]*=.*-N([[:space:]]|$)"; then RCN=-n; fi
# the resource scripts of SOURCES, compiled by rc in their directory with the defines and include
# path of the sources (winsrv.rc: the strings and fonts of winsrv), linked into the image
RES=
for s in $(macro SOURCES) $(macro ARM_SOURCES); do
  case $s in *.[Rr][Cc]) ;; *) continue ;; esac
  f=$(inview $s); b=$(basename $f); b=${b%.*}
  # (a script SOURCES names in the directory above that a rule of the makefile makes in this one, which
  # the inference rules of makefile.def find by its name alone: ..\rtmsg.rc of ulib\src\usa)
  [ -f "$f" ] || { [ -f "$VD/$(basename $f)" ] && f=$VD/$(basename $f); true; }
  # (whatever its case there: ..\DfrgNtfs.rc of base\fs\utils\dfrg\dfrgntfs, which is dfrgntfs.rc in it)
  [ -f "$f" ] || { m=$(ls $VD 2>/dev/null | grep -ixF "$(basename $f)" | head -1); [ -z "$m" ] || f=$VD/$m; true; }
  # (or one named here that is in the directory above, as the inference rules of makefile.def search
  # it, {..\}.rc: tcpip.rc of tcpip\driver\sys for its nt directory)
  [ -f "$f" ] || { [ -f "$VD/../$(basename $f)" ] && f=$VD/../$(basename $f); true; }
  # (whatever its case there too: IcmpEcho.rc of the ping provider of WMI, icmpecho.rc in providers\ping\dll)
  [ -f "$f" ] || { m=$(ls $VD/.. 2>/dev/null | grep -ixF "$(basename $f)" | head -1); [ -z "$m" ] || f=$VD/../$m; true; }
  [ -f "$f" ] || { echo "   no $s"; exit 1; }
  # (once: a script named in SOURCES and in the machine sources as well, spres.rc of setupdd)
  case " $RES " in *" $DIR/$b.res "*) continue ;; esac
  # (with the side by side defines of the component, which makefile.def gives RC on its command line:
  # each an argument with its quotes, tools/xpsxsdefs.pl)
  RCF=$(basename $f); SXA=()
  [ -z "$(macro SXS_MANIFEST_DEFINES | tr -d " ")" ] || mapfile -t SXA < <(macro SXS_MANIFEST_DEFINES | perl /work/RASPI/tools/xpsxsdefs.pl)
# (a type library the script embeds, "1 TYPELIB shldisp.tlb", which the MIDL of the port cannot write:
  # that of the image of the XP SP1 CD, tools/xptlb.pl, in $(O); it describes interfaces, the same on
  # every processor. The resource of the number the script gives it, of the image of this name.)
  for try in 1 2 3 4 5; do
      (cd $(dirname $f) && rc -nologo $RCN $CDEFS "${SXA[@]}" $(rcincs) -I. -I${O:-$VD/obj/arm} -fo $DIR/$b.res $RCF) > $DIR/$b.rc.err 2>&1 && break
    t=$(tr -d "\r" < $DIR/$b.rc.err | sed -n "s/.*RC2135 *: *file not found: *\([^ ]*\.\([Tt][Ll][Bb]\|[Bb][Mm][Ff]\|[Bb][Ii][Nn]\)\) *$/\1/p" | head -1)
    cd=$(ls /work/xpcdfiles 2>/dev/null | grep -ixF "$NAME.$EXT" | head -1); cdf=${cd:+/work/xpcdfiles/$cd}
    # (or the image of a side by side assembly, in the asms tree of the CD: gdiplus.dll)
    [ -n "$cdf" ] || { cdf=$(find /work/xpcdasms -type f -iname "$NAME.$EXT" 2>/dev/null | head -1); cd=${cdf#/work/xpcdasms/}; }
    [ -n "$t" ] && [ -n "$cdf" ] || { echo "   RC FAIL $s: $(grep -m1 -iE "error|fatal" $DIR/$b.rc.err)"; exit 1; }
    tn=$(basename "$(echo $t | tr "\\\\" /)"); out=${O:-$VD/obj/arm}/$tn
    # (or the binary MOF of its WMI events, "MofResource MOFDATA msv1_0.bmf", which mofcomp makes of a .mof
    # in the build of XP: data of the same kind, of the same image)
    rt=TYPELIB; case $tn in *.[Bb][Mm][Ff]) rt=MOFDATA ;; esac
    # (where the script names it, when it names a directory: ..\..\..\lib\vsEvent.tlb of eventcls.rc, which rc
    # looks for there, from the directory it runs in)
    case $t in *[\\/]*) out=$(case_path "$(dirname $f)/$(echo $t | tr "\\\\" /)") ;; esac
    # (or data of a type of its own that the tree lacks the file of, "SIAMMAIN SIAMDB ..\Text\Uniscribe\siammain.bin"
    # of gdiplus: the Thai dictionaries, the same on every processor; the type the script gives it, the
    # file where the script names it, from the directory rc runs in; the name of the line of the script)
    idb=
    case $tn in *.[Bb][Ii][Nn])
      l=$(grep -ihE "^[ \t]*[0-9A-Za-z_]+[ \t]+[0-9A-Za-z_]+[ \t].*$tn" $f 2>/dev/null | head -1)
      rt=$(echo "$l" | awk "{ print \$2 }"); idb=$(echo "$l" | awk "{ print \$1 }")
      out=$(case_path "$(dirname $f)/$(echo $t | tr "\\\\" /)") ;;
    esac
    export XPRES_TYPE=$rt
    id=${idb:-$(grep -rihE "^[ \t]*[0-9A-Za-z_]+[ \t]+$rt[ \t].*$tn" $(dirname $f) $VD 2>/dev/null | head -1 | awk "{ print \$1 }")}; id=${id:-1}
    mkdir -p ${O:-$VD/obj/arm} "$(dirname $out)"
    perl /work/RASPI/tools/xptlb.pl $cdf $id $out 2> $DIR/tlb.err || perl /work/RASPI/tools/xptlb.pl $cdf - $out 2> $DIR/tlb.err ||
      { echo "   RC FAIL $s: no $rt resource $tn ($(head -1 $DIR/tlb.err))"; exit 1; }
    echo "   $rt $tn of the CD image $cd"
  done
  [ $try -lt 5 ] || { echo "   RC FAIL $s: $(grep -m1 -iE "error|fatal" $DIR/$b.rc.err)"; exit 1; }
  RES="$RES $DIR/$b.res"
done
# the manifest of the image among its resources (SXS_MANIFEST_IN_RESOURCES of makefile.def, which
# SXS_APPLICATION_MANIFEST sets: by it a program or DLL of the system takes the side by side
# assemblies it names, the common controls of version 6 above all). makefile.def has the resource
# compiler append "<id> RT_MANIFEST <the preprocessed manifest>" to the script of the component
# (RC_FORCE_INCLUDE_STRING); here it is a resource file of its own, linked with the others. The
# manifest is preprocessed as that of an assembly (tools/xpsxsman.pl), found in the directory of
# the component or of those above it, as the rules of makefile.def look for it.
# (SXS_MANIFEST_IN_RESOURCES defined, empty as well: makefile.def asks defined(), so a sources file that
# writes it with no value has the manifest too, SXS_MANIFEST_IN_RESOURCES= of termsrv\\newclient\\clshell,
# the common controls of version 6 of mstsc.exe on the CD)
if printf "%s\n" "$MAC" | grep -q "^SXS_MANIFEST_IN_RESOURCES=" && [ -n "$(macro SXS_MANIFEST | tr -d " ")" ]; then
  sm=$(macro SXS_MANIFEST | tr -d " " | tr "\\\\" /); mf=
  for up in . .. ../..; do
    md=$(cd $VD/$(dirname $sm)/$up 2> /dev/null && pwd) || continue
    m=$(ls $md | grep -ixF "$(basename $sm)" | head -1); [ -z "$m" ] || { mf=$md/$m; break; }
  done
  [ -n "$mf" ] || { echo "   no manifest $sm"; exit 1; }
  id=$(macro SXS_MANIFEST_RESOURCE_ID | tr -d " ")
  macro SXS_MANIFEST_DEFINES | perl /work/RASPI/tools/xpsxsman.pl $mf $DIR/sxs.man || exit 1
  printf "#include <windows.h>\n%s RT_MANIFEST \"sxs.man\"\n" "${id:-1}" > $DIR/sxsman.rc
  (cd $DIR && rc -nologo $INCS -fo $DIR/sxsman.res sxsman.rc) > $DIR/sxsman.rc.err 2>&1 || { echo "   RC FAIL the manifest $sm: $(grep -m1 -iE "error|fatal" $DIR/sxsman.rc.err)"; exit 1; }
  RES="$RES $DIR/sxsman.res"; echo "   manifest $(basename $mf) in the resources (${id:-1})"
fi
# the entry: a driver s DriverEntry, a HAL s HalInitSystem when it has one (kdcom has none), DLLENTRY
ENTRY=-noentry
case $TT in DRIVER|EXPORT_DRIVER|MINIPORT) ENTRY=-entry:DriverEntry ;; esac
# (a display driver of GDI, GDI_DRIVER: a DLL of the kernel that win32k loads, linked with win32k.lib, its
# entry DrvEnableDriver)
[ $TT = GDI_DRIVER ] && ENTRY=-entry:DrvEnableDriver
[ $TT = HAL ] && link -dump -symbols $DIR/objs.lib 2> /dev/null | grep -q "External *| HalInitSystem$" && ENTRY=-entry:HalInitSystem
DE=; case $TT in HAL|DYNLINK) DE=$(macro DLLENTRY | tr -d " ") ;; esac; case $DE in "") ;; -entry:-*) ENTRY=${DE#-entry:} ;; -*) ENTRY=$DE ;; *) ENTRY=-entry:$DE ;; esac
# (none for a DLL of resources alone, RESOURCE_ONLY_DLL, as makefile.def links it: DfrgRes.dll)
[ $TT = DYNLINK ] && [ -n "$(macro RESOURCE_ONLY_DLL | tr -d " ")" ] && ENTRY=-noentry
# (DLLENTRY=-noentry in a sources file of the port, which the makefile.def read above turns into
# -entry:-noentry: a DLL of forwarded exports alone, msafd.dll and rnr20.dll of XP, that is no
# RESOURCE_ONLY_DLL, since that takes no libraries and the linker wants the one it forwards to)
case $TT in HAL|DYNLINK) DLL=-dll; BASE=$(macro HALBASE | tr -d " ") ;; GDI_DRIVER) DLL=-dll; BASE=$(macro DRIVERBASE | tr -d " "); LIBS="$LIBS $IL/win32k.lib" ;; *) DLL=; BASE=0x10000 ;; esac
[ $TT = DYNLINK ] && BASE=$(macro DLLBASE | tr -d " ")
# a program: the entry and subsystem of its UMTYPE (ntss: NtProcessStartup, native), at the base
# of its COFFBASE (else usermode) in coffbase.txt; a driver and a HAL are linked -driver
DRV=-driver SUB=native
if [ $TT = PROGRAM ]; then
  DRV=
  ENTRY=$(macro UMENTRY | tr -d " "); [ -n "$ENTRY" ] || ENTRY=-entry:mainCRTStartup
  # (an entry that is a C++ function, UMENTRYABS=ModuleEntry of taskmgr: by its decorated name, which
  # the linker of XP finds itself)
  en=${ENTRY#-entry:}
  if [ "$en" != "$ENTRY" ] && ! link -dump -symbols $DIR/objs.lib 2> /dev/null | grep -q "External *| $en\$"; then
    dn=$(link -dump -symbols $DIR/objs.lib 2> /dev/null | tr -d "\r" | sed -n "s/.*External *| \(?$en@@Y[^ ]*\).*/\1/p" | head -1)
    [ -z "$dn" ] || ENTRY=-entry:$dn
  fi
  SUB=$(macro SUBSYSTEM | tr -d " " | sed "s/[,$].*//"); [ -n "$SUB" ] || SUB=console
  CB=$(macro COFFBASE | tr -d " "); BASE="@$(macro COFFBASE_TXT_FILE | tr -d " "),${CB:-usermode}"
fi
# (a DLL: the subsystem of its UMTYPE too, windows by default, as makefile.def links it; a DLL of
# the native subsystem would take no DELAYLOAD)
if [ $TT = DYNLINK ]; then DRV=; SUB=$(macro SUBSYSTEM | tr -d " " | sed "s/[,$].*//"); [ -n "$SUB" ] || SUB=windows; fi
# (@file,name: the base of name in the file, coffbase.txt)
case $BASE in @*) cf=$(inview $(echo ${BASE#@} | cut -d, -f1)); BASE=$(tr -d "\r" < $cf | awk -v n=$(echo $BASE | cut -d, -f2) "tolower(\$1) == tolower(n) {print \$2; exit}") ;; esac
# (its low 32 bits, of a base of fewer than eight digits too: DLLBASE=0x7A00000 of pdh.dll)
case $BASE in 0[xX]*) BASE=$(printf "0x%08X" $(( BASE & 0xFFFFFFFF ))) ;; [0-9]*) BASE=$(printf "0x%08X" $(( 0x${BASE: -8} ))) ;; *) BASE=0x10000 ;; esac
FORCE=; [ "$ALLOW_UNRESOLVED" = 1 ] && FORCE=-force:unresolved
# (an image of the Windows subsystem: RaiseException of kernel32 before that of the helper library of the
# kernel, libcntpr.lib, whose floating point object defines its own: the first definition, no error)
case $TT:$SUB in DYNLINK:native|PROGRAM:native) ;; DYNLINK:*|PROGRAM:*) FORCE="$FORCE -force:multiple" ;; esac
# (the objects of a DLL or a program as objects, all of them, as makefile.def links them: its own
# DllMain before that of the C run-time library, which the linker would take first of a library)
# (and of a driver: its own routines before those of the same name in a library it links, which the
# linker would take for a reference of a library linked after its objects: tdpipe.sys, whose DeviceOpen and the
# rest ttd.lib calls, which tdicom.lib has for the drivers of TDI transports, tdtdi.obj)
WA=; case $TT in DYNLINK|PROGRAM|DRIVER|EXPORT_DRIVER|GDI_DRIVER|MINIPORT) [ -n "$OL" ] && WA=-wholearchive:$OL ;; esac
# (and ntdll last for a DLL or a program, for the Rtl routines its libraries call without naming it:
# unicode.lib of cryptoapi in crypt32, wininet)
NTD=; case $TT:$NAME in DYNLINK:ntdll|PROGRAM:ntdll) ;; DYNLINK:*|PROGRAM:*) [ -f $IL/ntdll.lib ] && NTD=$IL/ntdll.lib ;; esac
# (a DLL that starts in the C run-time: its DllMain looked for from the first library on, where the
# linker would take the default one of the run-time library, beside the reference to it, before that
# of a library of the DLL: ole32, whose DllMain is in class.lib. XP links the export file first,
# which brings the objects of the exports, and compobj.obj with them, before the entry.)
INCM=; case $TT:$ENTRY in DYNLINK:-entry:_DllMainCRTStartup*) INCM=-include:DllMain ;; esac
# (the C run-time DLL again before the helper library of the kernel: a reference of a library linked after
# the run-time is looked for from that library on, and would find the swscanf or wcsstr of libcntpr.lib
# before the search comes round to msvcrt.lib; with the run-time named again there it is the DLL, as in a
# link of XP, which has no libcntpr.lib. UxTheme took swscanf of libcntpr.lib and ungetwc, which that
# has not, of msvcrt.dll, which locks the stream as a file: a string on the stack, and winlogon died of
# STATUS_INVALID_HANDLE in the critical section whenever the theme code put a character back)
# (under another name: the linker takes a library named twice once)
# (basename --: an entry of LIBS may be an option, -wholearchive: of the objects ????????.obj of a component)
CRTL=$(for l in $LIBS; do b=$(basename -- $l | tr A-Z a-z); case $b in msvcrt.lib|msvcrtxp.lib) cp $l $DIR/again_$b && echo $DIR/again_$b ;; esac; done | tr "\n" " ")
# (what the image defines itself and the link takes of the C run-time DLL instead, tools/xpownfirst.pl:
# found after the first link, and the image linked once more with its own first)
OWNF=; OWNX=
for try in 1 2 3 4; do
  link -nologo -machine:arm -release -opt:ref,noicf $DRV -subsystem:$SUB $DLL $ENTRY -base:$BASE -nodefaultlib -version:5.01 -osversion:5.01 \
       -debug -pdb:$IMG/$SB.pdb -map:$IMG/$SB.map $DEFA -implib:$DIR/$NAME.implib.lib -out:$IMG/$NAME.$EXT $FORCE $DLF $INCM \
       $WA $OL $OWNX $RES $LIBS $CRTL /work/RASPI/obj/libcntpr.lib $NTD > $DIR/link.err 2>&1
  st=$?
  # (_fltused, the mark of floating point use, of gre.lib and of the stubs of the helper library both: the
  # same word either way, the first one taken)
  if [ $st -ne 0 ] && [ $try = 1 ] && grep -q "LNK2005: _fltused already defined" $DIR/link.err && ! grep "LNK2005" $DIR/link.err | grep -qv "_fltused"; then FORCE="$FORCE -force:multiple"; continue; fi
  # (operator new and delete of wininet, of its common.lib: LocalAlloc and LocalFree. The link took those of
  # msvcrt.dll, met first by way of the operator new[] of msvcrtxp.lib, and the string NewString made with
  # LocalAlloc was freed to the heap of the run-time: regsvr32 died in RtlAllocateHeap, on a free list of the
  # process heap, at the first logon of a user, when wininet made the cache of the new profile. An object
  # whose definition lost so is linked as an object, before every library; operator new and delete of a
  # library linked before the run-time, whose object was never loaded, are named to the linker, -include)
  if [ -z "$OWNF" ]; then
    OWNF=1; on=0
    while read -r k a m; do
      case $k in
        X) mm=$(lib -nologo -list $a 2> /dev/null | tr -d "\r" | grep -iE "(^|[\\\\/])$m\$" | head -1)
           if [ -n "$mm" ] && lib -nologo -extract:$mm -out:$DIR/own_$on.obj $a > /dev/null 2>&1; then OWNX="$OWNX $DIR/own_$on.obj"; on=$((on + 1)); echo "   its own before the C run-time: $m of $(basename $a)"; fi ;;
        I) INCM="$INCM -include:$a"; on=$((on + 1)); echo "   its own before the C run-time: $a" ;;
      esac
    done < <(perl /work/RASPI/tools/xpownfirst.pl $DIR/link.err $IMG/$SB.map $LIBS)
    [ $on = 0 ] || continue
  fi
  # (ALLOW_UNRESOLVED: an export of the .def that no object defines yet stops the link, whatever
  # -force says: the image once more without those exports, which are listed with the unresolved)
  [ $st -ne 0 ] && [ "$ALLOW_UNRESOLVED" = 1 ] && [ $try -lt 4 ] && [ -n "$DEFA" ] || break
  tr -d "\r" < $DIR/link.err | grep -E "\.def : error LNK2001" | sed -E "s/.*unresolved external symbol ([^ ]+).*/\1/" | sort -u > $DIR/noexport
  [ -s $DIR/noexport ] || break
  cat $DIR/link.err >> $DIR/link1.err
  awk "NR == FNR { no[\$1] = 1; next } { n = \$1; sub(/[=@,\r].*/, \"\", n); t = \$NF; sub(/\r/, \"\", t); sub(/^.*\./, \"\", t); if (!(n in no) && !(\$2 == \"=\" && (t in no))) print }" $DIR/noexport $DIR/$NAME.def > $DIR/$NAME.def2 && mv $DIR/$NAME.def2 $DIR/$NAME.def
  echo "   exports without a definition yet, left out: $(tr "\n" " " < $DIR/noexport)"
done
[ -f $DIR/link1.err ] && cat $DIR/link1.err >> $DIR/link.err
# (a DLL whose .def names no export: its exports are those its sources mark, __declspec(dllexport), the
# C++ library msvcp60 of base\crts. The import library is then the one the linker made of the objects,
# under its name and the names PASS1_PUBLISH publishes it by. The same for a DLL with no .def at all:
# ulib.dll of base\fs\utils)
# (and for a DLL whose .def names some exports and whose sources mark the others: makefile.def makes the
# import library of the .def with the objects, LIBRARY_OBJS, which is what the linker made; it is larger
# than the one of the .def alone exactly when the objects mark exports: iisrtl.dll, its classes)
MORE=; [ -n "$DEFA" ] && [ $st = 0 ] && [ -s $DIR/$NAME.implib.lib ] && [ -f $ILN/$NAME.lib ] && [ $(stat -c %s $DIR/$NAME.implib.lib) -gt $(stat -c %s $ILN/$NAME.lib) ] && MORE=1
# (or told by the names: the library of the .def may have had objects added and be the larger of the two
# all the same, adsldpc.lib; then the imports it lacks are added to it, the members of the other after its own)
if [ -z "$MORE" ] && [ -n "$DEFA" ] && [ $st = 0 ] && [ -s $DIR/$NAME.implib.lib ] && [ -f $ILN/$NAME.lib ] && perl /work/RASPI/tools/xpimplibmore.pl $ILN/$NAME.lib $DIR/$NAME.implib.lib > $DIR/implib.more; then
  lib -nologo -out:$ILN/$NAME.lib $ILN/$NAME.lib $DIR/$NAME.implib.lib > $DIR/implibm.err 2>&1 && echo "   $(wc -l < $DIR/implib.more) exports the objects mark, added to obj/xp/lib/$NAME.lib"
fi
if [ -s $DIR/$NAME.implib.lib ] && { { [ -z "$DEFA" ] && [ "$TT" = DYNLINK ]; } || { [ -n "$DEFA" ] && ! sed "1,/^[[:space:]]*EXPORTS/Id" $DIR/$NAME.def | tr -d "\r" | grep -qE "^[[:space:]]*[A-Za-z_?@]"; } || [ -n "$MORE" ]; }; then
  cp $DIR/$NAME.implib.lib $ILN/$NAME.lib && echo "   wrote obj/xp/lib/$NAME.lib (import library, of the exports the objects mark)"
  for p in $(macro PASS1_PUBLISH | tr -d "{}" | tr ";" " "); do
    o=$(basename "$(echo ${p%%=*} | tr "\\\\" /)"); l=$(basename "$(echo ${p#*=} | tr "\\\\" /)")
    [ "$(echo $o | tr A-Z a-z)" = "$(echo $NAME.lib | tr A-Z a-z)" ] && [ "$o" != "$l" ] && cp $DIR/$NAME.implib.lib $IL/$l && echo "   wrote obj/xp/lib/$l"
  done
fi
# (no image of a link that failed: none is better than an empty one)
[ $st -eq 0 ] || [ -s $IMG/$NAME.$EXT ] || rm -f $IMG/$NAME.$EXT
cp $DIR/link.err $IMG/$SB.link.err
# (and the .def the image was linked with, for a look at what was left out)
[ -f $DIR/$NAME.def ] && cp $DIR/$NAME.def $IMG/$SB.linked.def
grep -E "LNK2001|LNK2019" $DIR/link.err | sed -E "s/.*unresolved external symbol ([^ ]+).*/\1/" | sort -u > $IMG/$SB.unresolved
if [ "$ALLOW_UNRESOLVED" = 1 ] || [ $st -ne 0 ]; then
  [ -s $IMG/$SB.unresolved ] && echo "   unresolved: $(tr "\n" " " < $IMG/$SB.unresolved)"
  grep -E "LNK1[0-9]+|LNK2005" $DIR/link.err | grep -v LNK1120 | head -10
fi
[ $st -eq 0 ] || [ "$ALLOW_UNRESOLVED" = 1 ] || { echo ">> LINK FAILED (obj/xp/image/$SB.link.err)"; exit 1; }
# (subsystem version 5.01, the version of XP: the linker writes its own)
[ $st -eq 0 ] && ntver $IMG/$NAME.$EXT 5.01 > /dev/null
[ -s $IMG/$NAME.$EXT ] && echo "   wrote obj/xp/image/$NAME.$EXT" || echo ">> LINK FAILED: no image (obj/xp/image/$SB.link.err)"
# (HOSTIMG: an image that is also a host tool, run on the ARM Wine of the build image by tools/host.sh: mofcomp.exe
# of WMI, which the recipes of the .mof files run (-amendment, the MOF split into its neutral part and the
# localized .mfl), with mofd.dll and wbemcomn.dll beside it in obj/host. Linked once more, there, with
# tools/hostilk.c ahead of the libraries: the interlocked routines the headers of XP import from kernel32 for ARM,
# which the ARM kernel32 of Wine does not export. And the two tools that sign and check the modules of the Terminal
# Services stack, tscrtadd.exe and tscrtvfy.exe: the post build step of XP, tscert.cmd, here build/make-xptscert.sh, with the imagehlp.dll of XP (and the msdbi60l.dll it imports) beside them: the digest of an
# image is then computed by the code that checks it in Terminal Services; that of Wine gives another)
case $COMP in admin/wmi/wbem/winmgmt/mofcompiler|admin/wmi/wbem/winmgmt/mofcomp_dll|admin/wmi/wbem/winmgmt/wbemcomn/comndll|termsrv/tscert/tscrtadd|termsrv/tscert/tscrtvfy|sdktools/debuggers/imagehlp/imagehlp|enduser/stuff/msdbi60l)
  if [ $st -eq 0 ] && [ -s $IMG/$NAME.$EXT ]; then
    HOSTD=/work/RASPI/obj/host; HN=$NAME.$EXT; [ "$EXT" = exe ] && HN=$(echo $NAME | tr a-z A-Z).EXE
    (cd $DIR && cl -nologo -c -O2 -Fohostilk.obj /work/RASPI/tools/hostilk.c > hostilk.err 2>&1) &&
    link -nologo -machine:arm -release -opt:ref,noicf -subsystem:$SUB $DLL $ENTRY -base:$BASE -nodefaultlib -version:5.01 -osversion:5.01 \
         $DEFA -implib:$DIR/host.implib.lib -out:$HOSTD/$HN $FORCE $DLF $INCM $DIR/hostilk.obj \
         $WA $OL $RES $LIBS $CRTL /work/RASPI/obj/libcntpr.lib $NTD > $DIR/hostlink.err 2>&1 &&
      echo "   wrote obj/host/$HN (host tool)" || { tr -d "\r" < $DIR/hostilk.err; grep -m5 -E "error|LNK" $DIR/hostlink.err; echo "   obj/host/$HN not made"; }
  fi ;;
esac
'
st=$?
# the programs of its UMAPPL, each as a run of its own (UMAPP, above)
# (but the program of TARGETTYPE PROGRAM itself, which a UMAPPL of its name would make again without its
# TARGETLIBS: nmake finds it made, msg.exe of termsrv\admtools\msg)
if [ -z "${UMAPP:-}" ] && [ "${IMPLIB:-0}" != 1 ] && [ -z "${ONLY:-}" ] && [ -f "$W/../XPSP1/$COMP/sources" ]; then
    TN=$(tr -d "\r" < "$W/../XPSP1/$COMP/sources" | sed -n "s/^TARGETNAME[ \t]*=[ \t]*//p" | head -1 | tr -d " \t" | tr A-Z a-z)
    TY=$(tr -d "\r" < "$W/../XPSP1/$COMP/sources" | sed -n "s/^TARGETTYPE[ \t]*=[ \t]*//p" | head -1 | tr -d " \t")
    for a in $(tr -d '\r' < "$W/../XPSP1/$COMP/sources" | sed -n 's/^UMAPPL[ \t]*=[ \t]*//p' | head -1 | tr '*' ' '); do
        [ "$TY" = PROGRAM ] && [ "$(echo $a | tr A-Z a-z)" = "$TN" ] && continue
        UMAPP=$a bash "$PWD/make-xplib.sh" "$COMP" || st=$?
    done
fi
exit $st
