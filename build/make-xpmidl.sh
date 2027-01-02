#!/usr/bin/env bash
# Build XP's MIDL (com\rpc\midl) as a host tool: the compiler of the interfaces whose stubs and headers
# the RPC parts of the system are made of (advapi32, rpcrt4, the services, eventlog, lsa, the
# network), which NT 4.0's MIDL (MIDL.EXE of tools/make-tools.sh) is too old for. As the other host
# tools, an ARM program of Microsoft C with its own run-time, run on the ARM Wine (tools/host.sh):
# the grammars of its front end by NT's MIDL grammar tools (midlyacc, midlpg, midleb: obj/host, as
# front\makefile.inc runs them), its libraries (common, analysis, codegen, expr, support, typelib)
# and its two programs, midl.exe (the driver) and midlc.exe (the compiler, which the driver starts
# from its own directory): obj/host/XPMIDL.EXE and obj/host/MIDLC.EXE. Its C preprocessor at run
# time is the cl -E of the build (obj/host/MIDLCPP.EXE, -cpp_cmd).
#
# Usage:  build/make-xpmidl.sh          # -> obj/host/XPMIDL.EXE, obj/host/MIDLC.EXE
set -uo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. ./arch.sh
W="$(cd ../.. && pwd)"

docker run --rm -v "$W/../nt35/msvc":/opt/msvc -v "$W/../nt35":/nt35:ro -v "$W/../XPSP1":/XPSP1:ro -v "$W":/work \
    -v "$W/../nt40/private":/work/private:ro -v "$W/../nt40/public":/work/public:ro -v "$W/../XPSP1":/work/nt:ro -v "$W/../w2k":/work/w2k:ro -v "$W/../ws03":/work/ws03:ro \
    -e XPMIDL_OUT="$([ -f "platforms/$PIXP_ARCH.conf" ] && grep -q "^TOOLCHAIN=clang" "platforms/$PIXP_ARCH.conf" && echo midl)" -w /work/RASPI/build --entrypoint bash tenox7/msvc-arm32 -c '
set -u
# (the compiler of the image as the host tools use it, tools/make-tools.sh: its own headers and libraries)
export WINEDEBUG=-all
wineserver -p
M=/work/nt/com/rpc/midl H=/work/RASPI/obj/${XPMIDL_OUT:-host} T=/tmp/xpmidl; mkdir -p $H
HOST="bash /work/RASPI/tools/host.sh"
rm -rf $T; mkdir -p $T
# (typeinfo.h, the header of the C++ type information of Microsoft C before the standard <typeinfo>)
mkdir -p $T/compat; printf "#pragma push_macro(\"volatile\")\n#undef volatile\n#include <typeinfo>\n#pragma pop_macro(\"volatile\")\n" > $T/compat/typeinfo.h
# (and the NDR64 types of XP, public\sdk\inc\ndr64types.h, which MIDL writes, ahead of those of the SDK of today)
cp $(bash xptree.sh)/public/sdk/inc/ndr64types.h $T/compat/
# the sources of a directory, its .c and .cxx (SOURCES of its sources file)
srcs() { bash srcmacro.sh $M/$1/sources SOURCES 2>/dev/null | tr " " "\n" | grep -iE "\.(c|cxx|cpp)$" | tr "\\\\" /; }
DEFS="-DWIN32 -D_WIN32 -DUNICODE_NOT -DMIDL_ENABLE_ASSERTS -DNDR64_ON_DCE_HACK -D_CRT_SECURE_NO_WARNINGS -D_CRT_NON_CONFORMING_SWPRINTFS -D_ALLOW_KEYWORD_MACROS"
INC="-I$T/compat -I$M/inc -I$M/front -I$M/codegen -I$M/analysis -I$M/expr -I$M/support -I$M/common -I$M/typelib -I/work/nt/com/inc/ndrshared -I$T/front"

# the grammars of the front end (front\makefile.inc): midlyacc, the #line lines out, midlpg; the error
# tables by midleb
# (as make-tools.sh runs them for the MIDL of NT 4.0: on copies without CR, the tools exit failing when they
# complete, and midlyacc writes NAME.C and NAME.H)
mkdir -p $T/front
for f in $M/front/*; do [ -f $f ] && tr -d "\032\r" < $f > $T/front/$(basename $f | tr A-Z a-z); done
for g in grammar:xlatidl:IDL:idlerec acfgram:xlatacf:ACF:acferec; do
    IFS=: read -r n x kind rec <<< "$g"
    (cd $T/front && { $HOST midlyacc -his -t "YYCONST " $n.y < /dev/null > /dev/null 2>&1 || true; } &&
     mv $n.C $n.c && mv $n.H $n.h && rm -f $n.I && grep -v "^#.*line" $n.c | tr -d "\r" > $n.tmp &&
     { $HOST midlpg $n.tmp < /dev/null | tr -d "\r" > $n.cxx || true; } &&
     { $HOST midleb - $x.dat $kind < /dev/null | tr -d "\r" > $rec.h || true; }) || { echo ">> the grammar $n failed"; exit 1; }
    [ -s $T/front/$n.cxx ] || { echo ">> no $n.cxx"; exit 1; }
done
echo "   grammars: $(ls $T/front/*.cxx | wc -l)"

fail=0
cc() {   # cc DIR SOURCE [DEFINES]
    local d=$1 s=$2 o; shift 2
    o=$T/$d/$(basename ${s%.*}).obj
    local f=$M/$d/$s; [ -f $T/$d/$s ] && f=$T/$d/$s
    local n x
    for n in 1 2 3 4 5 6 7 8; do
        cl -nologo -c -O2 -MT -GR -w -wd4430 -D_ARM_ -Zc:wchar_t -Zc:forScope- -permissive $DEFS "$@" -I$M/$d $INC -Fo$o $f > $o.err 2>&1 && return 0
        # (a string literal and a macro after it with no space, "x"NAME, the C++ of today reads as a
        # literal of a user-defined suffix, C3688: a copy of the source with a space before NAME)
        x=$(grep -o "invalid literal suffix .[A-Za-z0-9_]*" $o.err | sed "s/invalid literal suffix .//" | sort -u)
        [ -n "$x" ] || break
        [ $f = $T/$d/$s ] || { mkdir -p $(dirname $T/$d/$s); cp $f $T/$d/$s; f=$T/$d/$s; }
        for m in $x; do sed -i "s/\"$m\\b/\" $m/g" $f; done
    done
    echo "   CC FAIL $d/$s: $(grep -m1 -E "error|fatal" $o.err)"; fail=1
}
# (MIDL writes its 64-bit and its 32-bit stubs into one file, each under a test of the machine, and the
# 64-bit machines it names are IA64 and AMD64: ARM64 beside them, in a copy of the source. Without it an
# ARM64 build compiles the 32-bit stubs. A platform of build/toolchains/clang has a MIDL of its own, in obj/midl,
# which names it too: build/arch.sh puts it over the one the ARM builds share.)
mkdir -p $T/codegen; MORE1= MORE2=
[ -z "$XPMIDL_OUT" ] || { MORE1=" || defined(_M_RISCV64)" MORE2=" \&\& !defined(_M_RISCV64)"; }
sed "s/defined(_M_IA64) || defined(_M_AMD64)/defined(_M_IA64) || defined(_M_AMD64) || defined(_M_ARM64)$MORE1/; s/!defined(_M_IA64) \&\& !defined(_M_AMD64)/!defined(_M_IA64) \&\& !defined(_M_AMD64) \&\& !defined(_M_ARM64)$MORE2/" $M/codegen/filecls.cxx > $T/codegen/filecls.cxx
grep -c "_M_ARM64" $T/codegen/filecls.cxx | sed "s/^/   filecls.cxx: lines that name ARM64: /"
for d in common analysis codegen expr support typelib; do
    mkdir -p $T/$d
    for s in $(srcs $d); do cc $d $s; done
    lib -nologo -out:$T/$d.lib $T/$d/*.obj > /dev/null 2>&1
    echo "   $d: $(ls $T/$d/*.obj 2>/dev/null | wc -l) objects"
done
mkdir -p $T/driver
# (the routine of the driver that starts midlc: by the Unix spawn of Wine, tools/midl/xpmidlexec.cxx)
cp /work/RASPI/tools/midl/xpmidlexec.cxx $T/driver/Exec.cxx
for s in $(srcs driver); do cc driver $s -D_MIDL_DRIVER_; done
for s in $(srcs front); do cc front $s; done
[ $fail = 0 ] || { echo ">> MIDL did not compile"; exit 1; }
link -nologo -out:$H/XPMIDL.EXE $T/driver/*.obj $T/common.lib > $T/link1.log 2>&1 || { grep -m5 error $T/link1.log; exit 1; }
link -nologo -out:$H/MIDLC.EXE $T/front/*.obj $T/typelib.lib $T/codegen.lib $T/analysis.lib $T/expr.lib $T/common.lib $T/support.lib \
    uuid.lib ole32.lib oleaut32.lib > $T/link2.log 2>&1 || { grep -m5 error $T/link2.log; exit 1; }
echo "   obj/host/XPMIDL.EXE, obj/host/MIDLC.EXE"
'
