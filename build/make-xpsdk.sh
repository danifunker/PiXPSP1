#!/usr/bin/env bash
# The SDK of the port for programs built with Visual Studio (sdk/README.md): what a compiler of
# today for ARM needs, beside its own headers and those of a Windows SDK, to make a program that
# runs on the port:
#   obj/xp/sdk/lib/arm     the import libraries of the system DLLs the port builds (each one with
#                          exports: obj/xp/lib/NAME.lib beside a NAME.exp), uuid.lib, and the C
#                          run-time: msvcrt.lib (the startup code and the import library of the
#                          msvcrt.dll of the system), msvcrtxp.lib (base\crtsup of the port) and
#                          xpcrt.lib, compiled here from sdk/crt with the compiler's own headers,
#                          as a program will be
#   obj/xp/sdk/vs2017      the platform toolset for Visual Studio 2017 (sdk/vs2017), and its
#                          tool xpsubsys.ps1
#   obj/xp/sdk/test        the test programs of sdk/test, built the way the toolset builds
#                          (TEST=0: not built)
# The components are built first (make-xplib.sh); nothing here is part of the system.
#
# Usage:  build/make-xpsdk.sh
set -euo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. ./arch.sh
W="$(cd ../.. && pwd)"
docker run --rm -e TEST="${TEST:-1}" -v "$W/../nt35/msvc":/opt/msvc -v "$W":/work -w /work/RASPI/build --entrypoint bash tenox7/msvc-arm32 -c '
set -u
export WINEDEBUG=-all
ulimit -n "$(ulimit -Hn)" 2>/dev/null || true
R=/work/RASPI S=/work/RASPI/sdk O=/work/RASPI/obj/xp/sdk XL=/work/RASPI/obj/xp/lib
rm -rf $O; mkdir -p $O/lib/arm $O/obj $O/vs2017 $O/test
# xpcrt.lib: with the headers and options of the compiler as it comes (INCLUDE of wine-msvc), no
# checks of its own (-GS-), no name of a default library in its objects (-Zl), no function taken as
# an intrinsic one (-Oi-: it defines some the compiler knows)
CF="-nologo -c -MT -O2 -Oi- -GS- -Zl -W3 -D_WIN32_WINNT=0x0501"
fail=0
for f in $S/crt/*.c $S/crt/*.cpp; do
    b=$(basename ${f%.*})
    cl $CF -Fo$O/obj/$b.obj $f < /dev/null > $O/obj/$b.log 2>&1 || { echo "   CC FAIL $(basename $f)"; grep -m6 -E "error|fatal" $O/obj/$b.log | tr -d "\r"; fail=1; }
    grep -E "warning" $O/obj/$b.log | tr -d "\r" | sed "s/^/   /" | head -5
done
KX=$(ls -d /opt/msvc/kits/Include/*/shared | tail -1)
for f in $S/crt/arm/*.asm; do
    b=$(basename ${f%.*})
    cl -nologo -EP -I$KX $f < /dev/null > $O/obj/$b.i 2> $O/obj/$b.log || { echo "   CPP FAIL $(basename $f)"; fail=1; }
    armasm -nologo -o $O/obj/$b.obj $O/obj/$b.i < /dev/null >> $O/obj/$b.log 2>&1 || { echo "   ASM FAIL $(basename $f)"; grep -m6 -i "error" $O/obj/$b.log | tr -d "\r"; fail=1; }
done
[ $fail = 0 ] || exit 1
# (with its imports of msvcrt.dll, under names of its own: sdk/crt/msvcrt.def)
lib -nologo -machine:arm -def:$S/crt/msvcrt.def -out:$O/obj/xpimp.lib < /dev/null > $O/obj/imp.log 2>&1 || { echo "   LIB FAIL (msvcrt.def)"; cat $O/obj/imp.log; exit 1; }
lib -nologo -out:$O/lib/arm/xpcrt.lib $O/obj/*.obj $O/obj/xpimp.lib < /dev/null > $O/obj/lib.log 2>&1 || { echo "   LIB FAIL"; cat $O/obj/lib.log; exit 1; }
echo "   xpcrt.lib: $(ls $O/obj/*.obj | wc -l) objects"
# the libraries of the port
n=0
for e in $XL/*.exp; do
    l=${e%.exp}.lib; [ -f $l ] || continue
    cp $l $O/lib/arm/$(basename $l | tr A-Z a-z); n=$((n + 1))
done
for l in $XL/kernel32.lib $XL/uuid.lib $R/obj/um/msvcrt.lib $XL/base/crtsup/msvcrtxp.lib; do
    [ -f $l ] && cp $l $O/lib/arm/$(basename $l | tr A-Z a-z) || echo "   missing: $l"
done
echo "   lib/arm: $(ls $O/lib/arm | wc -l) libraries ($n import libraries)"
cp $S/vs2017/* $O/vs2017/ 2>/dev/null
cp $S/README.md $O/ 2>/dev/null
[ "$TEST" = 1 ] || exit 0
# the tests: compiled as the toolset compiles (the headers of the compiler and of the Windows SDK
# as they are, the static run-time model so that nothing is declared an import), linked against
# lib/arm alone, and given the subsystem version of XP
for f in $S/test/*.c $S/test/*.cpp; do
    [ -f $f ] || continue
    b=$(basename ${f%.*}); sub=console; entry=mainCRTStartup
    grep -q "WinMain" $f && { sub=windows; entry=WinMainCRTStartup; }
    cl -nologo -c -MT -O2 -EHsc -Zc:threadSafeInit- -D_WIN32_WINNT=0x0501 -DWINVER=0x0501 -Fo$O/test/$b.obj $f < /dev/null > $O/test/$b.cl.log 2>&1 ||
        { echo "   test $b: CC FAIL"; grep -m6 -E "error|fatal" $O/test/$b.cl.log | tr -d "\r"; continue; }
    # (the C++ standard library is that of the compiler, static: libcpmt.lib, searched after the SDK)
    LIB="$(echo "Z:$O/lib/arm" | tr / "\\\\");$(echo "Z:$(ls -d /opt/msvc/VC/Tools/MSVC/*/lib/arm | tail -1)" | tr / "\\\\")" link -nologo -machine:arm -subsystem:$sub -nodefaultlib -entry:$entry -out:$O/test/$b.exe $O/test/$b.obj \
        libcpmt.lib xpcrt.lib msvcrt.lib msvcrtxp.lib kernel32.lib user32.lib gdi32.lib advapi32.lib shell32.lib ole32.lib comctl32.lib comdlg32.lib uuid.lib \
        < /dev/null > $O/test/$b.link.log 2>&1
    if [ -s $O/test/$b.exe ]; then
        bash /work/RASPI/tools/host.sh pe2img -version 5.01 -misc $O/test/$b.exe > /dev/null && echo "   test $b: obj/xp/sdk/test/$b.exe"
    else
        echo "   test $b: LINK FAIL: $(tr -d "\r" < $O/test/$b.link.log | grep -o "unresolved external symbol [^ ]*" | sed "s/unresolved external symbol //" | sort -u | tr "\n" " ")"
        grep -E "LNK1[0-9]+" $O/test/$b.link.log | grep -v LNK1120 | tr -d "\r" | head -3
    fi
done
wineserver -k 2>/dev/null
'
