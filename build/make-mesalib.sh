#!/usr/bin/env bash
# Build Mesa (MIT; release 24.0.9) for the port as an OpenGL installable client driver (ICD), the DLL that
# opengl32.dll of XP hands every call to when the display driver names it (MESA-PORT.md):
#
#   obj/xp/image/pixpgl.dll    Mesa core, its GLSL and NIR compilers, the Gallium helpers, the software driver
#                              softpipe, the wgl front end with the ICD entry points (Drv*), and the port's
#                              compatibility routines for Windows XP (ported/multimedia/opengl/mesa/compat)
#
# The sources: a tree of the release (MESA, default pixp-src/mesa/mesa-24.0.9) and the sources Mesa generates
# (MESAGEN, default pixp-build/mesa-gen/build: tools/mesa-gen.sh), by the lists of third_party/mesa (SOURCES,
# INCLUDES, pixp_mesa.h: tools/mesa-lists.pl); a file of third_party/mesa/overlay stands for the one of the
# same path in the tree (the port's changes to Mesa, each marked PiXP in the file). Compiled against the headers
# of the compiler and its SDK (Mesa is C11 and C++17) but linked with msvcrt.dll and the system libraries of
# the XP build: no default libraries in the objects (-Zl). Objects are kept (obj/xp/mesa) and a source is
# compiled again when it, the configuration or this script is newer.
#
# Usage:  build/make-mesalib.sh              ONLY="src/util/u_math.c" ...  those sources alone, messages shown
#         FORCE=1 compiles everything again
set -uo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. ./arch.sh
W="$(cd ../.. && pwd)"; T="$(cd .. && pwd)"
MESA=${MESA:-$HOME/pixp-src/mesa/mesa-24.0.9}; MESAGEN=${MESAGEN:-$HOME/pixp-build/mesa-gen/build}
[ -f "$MESA/src/mesa/main/context.c" ] || { echo "make-mesalib: no tree of Mesa in $MESA"; exit 1; }
[ -d "$MESAGEN/src" ] || { echo "make-mesalib: no generated sources in $MESAGEN (tools/mesa-gen.sh)"; exit 1; }
[ -f "$T/third_party/mesa/SOURCES" ] || { echo "make-mesalib: no lists (tools/mesa-lists.pl)"; exit 1; }
mkdir -p "$T/obj/xp/mesa/o" "$T/obj/xp/mesa/err" 2> /dev/null
docker run --rm -e CJ="${CJ:-5}" -e ONLY="${ONLY:-}" -e FORCE="${FORCE:-0}" -v "$W/../nt35/msvc":/opt/msvc -v "$W":/work \
    -v "$MESA":/mesa:ro -v "$MESAGEN":/mesagen:ro -w /work/RASPI/build --entrypoint bash tenox7/msvc-arm32 -c '
set -u
export WINEDEBUG=-all
ulimit -n "$(ulimit -Hn)" 2>/dev/null || true
wineserver -p 2>/dev/null
# (ARM64: the tools of that toolset, and -machine:arm64 for the -machine:arm written below; build/msvc.sh)
# (Mesa is compiled with the headers of the compiler and its SDK, which msvc.sh turns off for the XP build)
[ "${PIXP_ARCH:-arm}" != arm64 ] || { . ./msvc.sh > /dev/null 2>&1; export MSVC_ENV=1; unset INCLUDE LIB; }
L=/work/RASPI/third_party/mesa; OV=$L/overlay; C=/work/RASPI/ported/multimedia/opengl/mesa/compat
O=/work/RASPI/obj/xp/mesa; IL=/work/RASPI/obj/xp/lib; IMG=/work/RASPI/obj/xp/image
mkdir -p $O/o $O/err   # (here as well: the obj of a mirror may belong to root, and the mkdir on the host then fails)
[ "$FORCE" != 1 ] || rm -f $O/o/*.obj
# (a directory of Mesa with a file in the overlay is compiled from a copy of it with the overlay laid over, dates
#  kept: a source finds the headers beside it first, so a changed header has to lie beside the sources)
MG=$O/merged; rm -rf $MG
for d in $(cd $OV && find . -type f -printf "%h\n" | sort -u | sed "s|^\./||"); do
    mkdir -p $MG/$d
    [ ! -d /mesa/$d ] || find /mesa/$d -maxdepth 1 -type f -exec cp -p {} $MG/$d/ \;
    cp -p $OV/$d/* $MG/$d/
done
INC="-FI$L/pixp_mesa.h -I$L/pixp-include"
while read -r d; do
    case $d in gen/*) p=/mesagen/${d#gen/} ;; gen) p=/mesagen ;; .) p=/mesa ;; *) p=/mesa/$d; [ ! -d $MG/$d ] || INC="$INC -I$MG/$d" ;; esac
    INC="$INC -I$p"
done < $L/INCLUDES
OPT="-nologo -c -O1 -Gy -GS- -Zl -W1 -w14013 -w14133 -w14047 -w14024"
# (ARM64: the instructions of the compiler named for it, pixp_arm64.h; BLAKE3 by its portable routine, as on ARM)
[ "${PIXP_ARCH:-arm}" != arm64 ] || INC="-FI$L/pixp_mesa.h -FI$L/pixp_arm64.h -DBLAKE3_USE_NEON=0 ${INC#-FI$L/pixp_mesa.h}"
path() { case $1 in gen/*) echo /mesagen/${1#gen/} ;; *) if [ -d $MG/$(dirname $1) ]; then echo $MG/$1; else echo /mesa/$1; fi ;; esac; }
# (a line of SOURCES: the path, or "path:NAME=VALUE" for a source compiled with a definition of its own; its
#  object then has "_vVALUE" after its name)
objname() { local s=$1 d=; case $s in *:*) d=${s#*:}; s=${s%%:*} ;; esac; echo $(echo ${s%.*} | tr / _)${d:+_v${d#*=}}; }
cc() {   # cc NAME SOURCE: the object of the name, compiled when it is older than its source or the configuration
    local o=$O/o/$1.obj e=$O/err/$1.err l
    # (and than the headers beside it in a merged directory, and the include files of the port: an object
    #  left from before a changed header has another layout of its structures, and nothing says so)
    if [ -s $o ] && [ $o -nt $2 ] && [ $o -nt $L/pixp_mesa.h ] && [ $o -nt $L/INCLUDES ] && [ $o -nt make-mesalib.sh ] &&
       [ -z "$(find $L/pixp-include -type f -newer $o 2> /dev/null | head -1)" ] &&
       { case $2 in $MG/*) [ -z "$(find $(dirname $2) -maxdepth 1 -name "*.h" -newer $o | head -1)" ] ;; *) true ;; esac; }; then return 0; fi
    case $2 in *.cpp|*.cc) l="-std:c++17 -EHs-c- -GR- -Zc:threadSafeInit- -Zc:tlsGuards- -Zc:sizedDealloc-" ;; *) l="-std:c17" ;; esac
    rm -f $o
    cl $OPT $l $INC ${4:+-D$4} -I$(dirname $2) -Fo$o $2 > $e 2>&1 || { rm -f $o; echo "   CC FAIL $3: $(grep -m1 -E "(error|fatal error) [A-Z]+[0-9]+" $e | sed "s/^[^(]*[\\\\\\/]//" | cut -c1-180)"; return 1; }
}
SRCS=$(cat $L/SOURCES)
running=0
for s in $SRCS; do
    [ -z "$ONLY" ] || case " $ONLY " in *" $s "*) ;; *) continue ;; esac
    d=; case $s in *:*) d=${s#*:}; s=${s%%:*} ;; esac
    n=$(echo ${s%.*} | tr / _)${d:+_v${d#*=}}
    ( cc $n $(path $s) $s "$d" ) &
    running=$((running + 1)); [ $running -lt ${CJ:-4} ] || { wait -n; running=$((running - 1)); }
done
wait
# (the routines of the port for Windows XP: without optimization, so that none of them becomes an instruction)
for s in $C/*.c; do
    n=compat_$(basename ${s%.c}); o=$O/o/$n.obj
    if [ ! -s $o ] || [ $s -nt $o ]; then cl -nologo -c -Od -Oi- -GS- -Zl -W1 -Fo$o $s > $O/err/$n.err 2>&1 || { rm -f $o; echo "   CC FAIL $(basename $s): $(grep -m1 -E "error [A-Z]+[0-9]+" $O/err/$n.err | sed "s/^[^(]*[\\\\\\/]//" | cut -c1-180)"; }; fi
done
n=0; fail=0
for s in $SRCS; do [ -s $O/o/$(objname $s).obj ] && n=$((n + 1)) || fail=$((fail + 1)); done
echo "   $n of Mesa compiled, $fail not"
[ -z "$ONLY" ] || { for s in $ONLY; do e=$O/err/$(objname $s).err; grep -E "error|warning C4013" $e | head -${ERRS:-15} | sed "s/^[^(]*[\\\\\\/]//"; done; exit 0; }
# the link: two libraries of the objects (a response file of all of them is more than the linker opens), whole
cd $O/o
for s in $SRCS; do n=$(objname $s).obj; [ ! -s $n ] || echo $n; done > $O/all.rsp
head -400 $O/all.rsp > $O/a.rsp; tail -n +401 $O/all.rsp > $O/b.rsp
lib -nologo -machine:arm -out:$O/mesa_a.lib @$O/a.rsp > $O/lib_a.err 2>&1 || { tail -3 $O/lib_a.err; exit 1; }
lib -nologo -machine:arm -out:$O/mesa_b.lib @$O/b.rsp > $O/lib_b.err 2>&1 || { tail -3 $O/lib_b.err; exit 1; }
link -nologo -dll -machine:arm -release -nodefaultlib -force -opt:ref -subsystem:windows -version:5.01 -osversion:5.01 \
    -def:$L/pixpgl.def -entry:_DllMainCRTStartup -out:$IMG/pixpgl.dll -map:$IMG/pixpgl.map \
    -wholearchive:$O/mesa_a.lib -wholearchive:$O/mesa_b.lib compat_*.obj \
    $IL/msvcrt.lib $IL/kernel32.lib $IL/user32.lib $IL/gdi32.lib $IL/advapi32.lib $IL/ntdll.lib $IL/version.lib > $IMG/pixpgl.link.err 2>&1
grep -o "unresolved external symbol [^ ]*" $IMG/pixpgl.link.err | sed "s/unresolved external symbol //" | sort -u > $IMG/pixpgl.unresolved
echo "   wrote obj/xp/image/pixpgl.dll ($(stat -c %s $IMG/pixpgl.dll 2>/dev/null || echo 0) bytes), $(wc -l < $IMG/pixpgl.unresolved) names unresolved"
'
