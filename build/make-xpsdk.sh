#!/usr/bin/env bash
# The SDK of the port for programs built with Visual Studio (sdk/README.md): what a compiler of
# today for ARM needs, beside its own headers and those of a Windows SDK, to make a program that
# runs on the port:
# In the ARM64 build mirror (work64) the SDK is lib/arm64, and it is made from the sources of sdk alone, as
# it is made on a machine without the port (sdk/build-sdk.ps1, a runner of GitHub Actions): the import
# libraries from the definition files of sdk/defs/arm64 (DEFS=1 writes those anew from obj/xp/lib first:
# sdk/tools/lib2def.py), the startup code from sdk/crt/start, uuid.lib from the Windows SDK of the compiler.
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
if [ "$PIXP_ARCH" = arm64 ] && { [ "${DEFS:-0}" = 1 ] || [ ! -d ../sdk/defs/arm64 ]; }; then
    # (written into the repository as well, where they are kept: this mirror is a copy of it)
    L=$(ls ../obj/xp/lib/*.exp | sed 's/\.exp$/.lib/'); L="$L ../obj/xp/lib/kernel32.lib"
    rm -rf ../sdk/defs/arm64; python3 ../sdk/tools/lib2def.py ../sdk/defs/arm64 $L | tail -1
    [ ! -d "${PIXP_REPO:-/nonexistent}/sdk" ] || { rm -rf "$PIXP_REPO/sdk/defs/arm64"; cp -r ../sdk/defs/arm64 "$PIXP_REPO/sdk/defs/"; }
fi
docker run --rm -e TEST="${TEST:-1}" -e SDKARCH=$PIXP_ARCH -v "$W/../nt35/msvc":/opt/msvc -v "$W":/work -w /work/RASPI/build --entrypoint bash tenox7/msvc-arm32 -c '
set -u
export WINEDEBUG=-all
ulimit -n "$(ulimit -Hn)" 2>/dev/null || true
R=/work/RASPI S=/work/RASPI/sdk O=/work/RASPI/obj/xp/sdk XL=/work/RASPI/obj/xp/lib
# (the machine: for ARM64 the tools of msvc.sh, with the directories of the compiler as wine-msvc names them)
A=arm
if [ "$SDKARCH" = arm64 ]; then
    # (as msvc.sh makes them: the wrapper of the image pointed at the ARM64 tools; armasm is armasm64)
    A=arm64; B=/tmp/sdk64bin; mkdir -p $B
    sed -e "s#bin/Host\$h/arm 2>#bin/Host\$h/arm64 2>#" -e "s#lib/arm)#lib/arm64)#" -e "s#/\$d/arm\"#/\$d/arm64\"#" /usr/local/bin/wine-msvc > $B/wine-msvc
    grep -q "bin/Host\$h/arm64 2>" $B/wine-msvc || { echo "   the wrapper of the image is not as expected (wine-msvc)"; exit 1; }
    for t in cl link lib; do printf "#!/bin/sh\nexec %s/wine-msvc %s \"\$@\"\n" $B $t > $B/$t; done
    printf "#!/bin/sh\nexec %s/wine-msvc armasm64 \"\$@\"\n" $B > $B/armasm
    chmod +x $B/*; export PATH=$B:$PATH
    ls /opt/msvc/VC/Tools/MSVC/*/bin/Host*/arm64/cl.exe > /dev/null 2>&1 || { echo "   no Microsoft C for ARM64 (build/get-msvc-arm64.sh)"; exit 1; }
fi
rm -rf $O; mkdir -p $O/lib/$A $O/obj $O/vs2017 $O/test
# xpcrt.lib: with the headers and options of the compiler as it comes (INCLUDE of wine-msvc), no
# checks of its own (-GS-), no name of a default library in its objects (-Zl), no function taken as
# an intrinsic one (-Oi-: it defines some the compiler knows)
CF="-nologo -c -MT -O2 -Oi- -GS- -Zl -W3 -D_WIN32_WINNT=0x0501"
fail=0
START=; [ $A = arm ] || START="$S/crt/start/*.c $S/crt/start/*.cpp"
for f in $S/crt/*.c $S/crt/*.cpp $START; do
    b=$(basename ${f%.*})
    EH=; case $f in *.cpp) EH=-EHsc ;; esac
    cl $CF $EH -Fo$O/obj/$b.obj $f < /dev/null > $O/obj/$b.log 2>&1 || { echo "   CC FAIL $(basename $f)"; grep -m6 -E "error|fatal" $O/obj/$b.log | tr -d "\r"; fail=1; }
    grep -E "warning" $O/obj/$b.log | tr -d "\r" | sed "s/^/   /" | head -5
done
KX=$(ls -d /opt/msvc/kits/Include/*/shared | tail -1)
for f in $S/crt/$A/*.asm; do
    [ -f $f ] || continue
    b=$(basename ${f%.*})
    cl -nologo -EP -I$KX $f < /dev/null > $O/obj/$b.i 2> $O/obj/$b.log || { echo "   CPP FAIL $(basename $f)"; fail=1; }
    armasm -nologo -o $O/obj/$b.obj $O/obj/$b.i < /dev/null >> $O/obj/$b.log 2>&1 || { echo "   ASM FAIL $(basename $f)"; grep -m6 -i "error" $O/obj/$b.log | tr -d "\r"; fail=1; }
done
[ $fail = 0 ] || exit 1
# (with its imports of msvcrt.dll, under names of its own: sdk/crt/msvcrt.def)
# (and the one C++ name among them, which differs with the width of a pointer: crt/<machine>/typeinfo.def)
cat $S/crt/msvcrt.def $S/crt/$A/typeinfo.def > $O/obj/msvcrt.def
lib -nologo -machine:$A -def:$O/obj/msvcrt.def -out:$O/obj/xpimp.lib < /dev/null > $O/obj/imp.log 2>&1 || { echo "   LIB FAIL (msvcrt.def)"; cat $O/obj/imp.log; exit 1; }
lib -nologo -out:$O/lib/$A/xpcrt.lib $O/obj/*.obj $O/obj/xpimp.lib < /dev/null > $O/obj/lib.log 2>&1 || { echo "   LIB FAIL"; cat $O/obj/lib.log; exit 1; }
echo "   xpcrt.lib: $(ls $O/obj/*.obj | wc -l) objects"
# the libraries of the port
n=0
if [ $A != arm ]; then
    # (from the definition files; a name in any case of letters finds its library on a file system that tells them apart: all lower case)
    for d in $S/defs/$A/*.def; do
        b=$(basename ${d%.def})
        lib -nologo -machine:$A -def:$d -out:$O/lib/$A/$b.lib < /dev/null > $O/obj/def.log 2>&1 || { echo "   LIB FAIL $b.def"; grep -m3 -E "error|fatal" $O/obj/def.log | tr -d "\r"; }
        rm -f $O/lib/$A/$b.exp; n=$((n + 1))
    done
    K=$(ls -d /opt/msvc/kits/Lib/*/um/$A 2> /dev/null | tail -1)
    # (the Windows SDK of this container has no libraries for ARM64: that of the port then, for the tests here)
    if [ -f "$K/uuid.lib" ]; then cp $K/uuid.lib $O/lib/$A/uuid.lib; else cp $XL/uuid.lib $O/lib/$A/uuid.lib && echo "   uuid.lib: that of the port (no Windows SDK library for $A here)"; fi
    XL=/nonexistent
fi
for e in $XL/*.exp; do
    l=${e%.exp}.lib; [ -f $l ] || continue
    cp $l $O/lib/$A/$(basename $l | tr A-Z a-z); n=$((n + 1))
done
CRTLIB=$R/obj/um/msvcrt.lib; [ $A = arm ] || CRTLIB=$XL/msvcrt.lib
for l in $XL/kernel32.lib $XL/uuid.lib $CRTLIB $XL/base/crtsup/msvcrtxp.lib; do
    [ $A = arm ] || continue
    [ -f $l ] && cp $l $O/lib/$A/$(basename $l | tr A-Z a-z) || echo "   missing: $l"
done
echo "   lib/$A: $(ls $O/lib/$A | wc -l) libraries ($n import libraries)"
cp $S/vs2017/* $O/vs2017/ 2>/dev/null
cp $S/README.md $O/ 2>/dev/null
[ "$TEST" = 1 ] || exit 0
# the tests: compiled as the toolset compiles (the headers of the compiler and of the Windows SDK
# as they are, the static run-time model so that nothing is declared an import), linked against
# lib/arm alone, and given the subsystem version of XP
XTRA=msvcrtxp.lib; [ $A = arm ] || XTRA=
for f in $S/test/*.c $S/test/*.cpp; do
    [ -f $f ] || continue
    b=$(basename ${f%.*}); sub=console; entry=mainCRTStartup
    grep -q "WinMain" $f && { sub=windows; entry=WinMainCRTStartup; }
    cl -nologo -c -MT -O2 -EHsc -Zc:threadSafeInit- -D_WIN32_WINNT=0x0501 -DWINVER=0x0501 -Fo$O/test/$b.obj $f < /dev/null > $O/test/$b.cl.log 2>&1 ||
        { echo "   test $b: CC FAIL"; grep -m6 -E "error|fatal" $O/test/$b.cl.log | tr -d "\r"; continue; }
    # (the C++ standard library is that of the compiler, static: libcpmt.lib, searched after the SDK)
    LIB="$(echo "Z:$O/lib/$A" | tr / "\\\\");$(echo "Z:$(ls -d /opt/msvc/VC/Tools/MSVC/*/lib/$A | tail -1)" | tr / "\\\\")" link -nologo -machine:$A -subsystem:$sub -nodefaultlib -entry:$entry -out:$O/test/$b.exe $O/test/$b.obj \
        libcpmt.lib xpcrt.lib msvcrt.lib $XTRA kernel32.lib user32.lib gdi32.lib advapi32.lib shell32.lib ole32.lib comctl32.lib comdlg32.lib uuid.lib \
        < /dev/null > $O/test/$b.link.log 2>&1
    if [ -s $O/test/$b.exe ]; then
        bash /work/RASPI/tools/host.sh pe2img -version 5.01 -misc $O/test/$b.exe > /dev/null && echo "   test $b: obj/xp/sdk/test/$b.exe"
    else
        echo "   test $b: LINK FAIL: $(tr -d "\r" < $O/test/$b.link.log | grep -o "unresolved external symbol [^ ]*" | sed "s/unresolved external symbol //" | sort -u | tr "\n" " ")"
        grep -E "LNK1[0-9]+" $O/test/$b.link.log | grep -v LNK1120 | tr -d "\r" | head -3
    fi
done
# a DLL and the program that loads it (the startup code of a DLL: sdk/crt/start)
if [ $A != arm ]; then
    SL="$(echo "Z:$O/lib/$A" | tr / "\\\\");$(echo "Z:$(ls -d /opt/msvc/VC/Tools/MSVC/*/lib/$A | tail -1)" | tr / "\\\\")"
    cl -nologo -c -MT -O2 -EHsc -Zc:threadSafeInit- -D_WIN32_WINNT=0x0501 -DWINVER=0x0501 -Fo$O/test/xpdll.obj $S/test/dll/xpdll.cpp < /dev/null > $O/test/xpdll.cl.log 2>&1 &&
    cl -nologo -c -MT -O2 -EHsc -Zc:threadSafeInit- -D_WIN32_WINNT=0x0501 -DWINVER=0x0501 -Fo$O/test/dlltest.obj $S/test/dll/dlltest.c < /dev/null > $O/test/dlltest.cl.log 2>&1 &&
    LIB="$SL" link -nologo -machine:$A -dll -subsystem:windows -nodefaultlib -entry:_DllMainCRTStartup -out:$O/test/xpdll.dll $O/test/xpdll.obj libcpmt.lib xpcrt.lib msvcrt.lib kernel32.lib < /dev/null > $O/test/xpdll.link.log 2>&1 &&
    LIB="$SL" link -nologo -machine:$A -subsystem:console -nodefaultlib -entry:mainCRTStartup -out:$O/test/dlltest.exe $O/test/dlltest.obj libcpmt.lib xpcrt.lib msvcrt.lib kernel32.lib < /dev/null > $O/test/dlltest.link.log 2>&1 &&
    bash /work/RASPI/tools/host.sh pe2img -version 5.01 -misc $O/test/xpdll.dll > /dev/null && bash /work/RASPI/tools/host.sh pe2img -version 5.01 -misc $O/test/dlltest.exe > /dev/null &&
    echo "   test dlltest: obj/xp/sdk/test/dlltest.exe and xpdll.dll" || { echo "   test dlltest: FAIL"; cat $O/test/xpdll.cl.log $O/test/dlltest.cl.log $O/test/xpdll.link.log $O/test/dlltest.link.log 2> /dev/null | grep -E "error|fatal" | tr -d "\r" | head -6; }
fi
wineserver -k 2>/dev/null
'
