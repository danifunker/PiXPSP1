#!/usr/bin/env bash
# Build MZ-IME Japanese Input (mzimeja, Katayama Hirofumi MZ; GPL version 3, its tree beside the NT trees,
# pixp-build/mzimeja -> build/local.conf MZIMEJA, never in this repository) with Microsoft C for ARM: the
# Japanese IME of the port, which no Microsoft tree has the source of one for (GAPS.md, 2026-11-28).
# Compiled against the headers of the compiler and its SDK, as its own build does (Visual C++, the static
# run-time), and linked with the import libraries of the port (obj/xp/lib), so that a name XP does not
# export shows as unresolved here and not as a failure to load there.
#
# Usage:  build/make-mzimeja.sh [ime|imepad|ime_setup|dict_compile ...]   (default: ime)
#         -> obj/xp/image/mzimeja.ime, imepad.exe, ime_setup32.exe, dict_compile.exe
set -uo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. ./arch.sh
W="$(cd ../.. && pwd)"
MZ=${MZIMEJA:-$(readlink -f "$W/../mzimeja" 2>/dev/null)}
[ -d "$MZ/ime" ] || { echo "make-mzimeja: no tree of mzimeja ($W/../mzimeja; build/local.conf MZIMEJA)"; exit 1; }
docker run --rm -e PARTS="${*:-ime}" -e CJ="${CJ:-4}" -v "$W/../nt35/msvc":/opt/msvc -v "$W":/work -v "$MZ":/mz:ro \
    -w /work/RASPI/build --entrypoint bash tenox7/msvc-arm32 -c '
set -u
export WINEDEBUG=-all
ulimit -n "$(ulimit -Hn)" 2>/dev/null || true
wineserver -p 2>/dev/null
# (the ARM64 mirror: the compiler, librarian and linker of ARM64, as msvc.sh sets them up, but with the headers
# and libraries the wrapper of the image gives, which this build is compiled against)
XLP=
if [ "${PIXP_ARCH:-arm}" = arm64 ]; then
  . ./msvc.sh; unset MSVC_ENV
  # (the static C run-time of the SDK for ARM64, build/get-ucrt-arm64.sh: the wrapper names the SDK libraries of 32-bit ARM)
  U=$(ls -d /opt/msvc/kits/Lib/*/ucrt/arm64 2>/dev/null | tail -1)
  [ -f "$U/libucrt.lib" ] || { echo ">> make-mzimeja.sh: no C run-time of the SDK for ARM64 (build/get-ucrt-arm64.sh)"; exit 1; }
  # (the libraries of the compiler for ARM64 came without oldnames.lib, the aliases of the old names of the C
  # library, which every object asks for: a name that needed it shows as unresolved)
  XLP="-libpath:$U -nodefaultlib:oldnames.lib"
fi
L=/work/RASPI/obj/xp/lib; I=/work/RASPI/obj/xp/image; mkdir -p $I
# (no thread safe initialization of the statics of functions: it needs the thread local storage of the image,
# which XP does not give a DLL that is loaded while the program runs, as an IME is)
OPTS="-nologo -c -MT -O2 -GS- -Gy -EHsc -Zc:threadSafeInit- -utf-8 -W1 -DUNICODE=1 -D_UNICODE=1 -DNDEBUG -D_CRT_SECURE_NO_WARNINGS -DWINVER=0x0501 -D_WIN32_WINNT=0x0501 -I/mz -I/mz/include"
for part in $PARTS; do
  D=/tmp/mz/$part; rm -rf $D; mkdir -p $D
  case $part in
    ime) SRC="cand_info comp_str config convert debug imm immsec input keychar main postal process regword ui uicand uicomp uiguide uistate vksub"; RCF=mzimeja_res.rc; OUT=mzimeja.ime; KIND="-dll -def:/mz/ime/mzimeja.def"; X=-DIME_DLL=1; LIBS="kernel32 user32 gdi32 advapi32 comctl32 imm32 shlwapi shell32 ole32" ;;
    imepad) SRC=imepad; RCF=imepad_res.rc; OUT=imepad.exe; KIND="-subsystem:windows,5.01"; X=; LIBS="kernel32 user32 gdi32 advapi32 comctl32 imm32 shlwapi shell32 ole32" ;;
    ime_setup) SRC=ime_setup; RCF=ime_setup_res.rc; OUT=ime_setup32.exe; KIND="-subsystem:windows,5.01"; X=; LIBS="kernel32 user32 imm32 shlwapi advapi32 shell32 ole32" ;;
    dict_compile) SRC=dict_compile; RCF=dict_compile_res.rc; OUT=dict_compile.exe; KIND="-subsystem:console,5.01"; X=; LIBS="kernel32 user32" ;;
    *) echo "make-mzimeja: no part $part"; exit 1 ;;
  esac
  echo ">> mzimeja $part ($OUT)"
  f=0; n=0
  for s in $SRC; do n=$((n + 1))
    cl $OPTS $X -I/mz/$part -Fo$D/$s.obj /mz/$part/$s.cpp > $D/$s.err 2>&1 || { f=$((f + 1)); echo "   CC FAIL $s.cpp: $(grep -m1 -E "error|fatal" $D/$s.err | cut -c1-200)"; }
  done
  echo "   $((n - f)) compiled, $f failed"; [ $f = 0 ] || continue
  RES=
  if [ -f /mz/$part/$RCF ]; then
    (cd /mz/$part && rc -nologo -c65001 -DUNICODE=1 -D_UNICODE=1 -I/mz/$part -I/mz -fo $D/res.res $RCF) > $D/rc.err 2>&1 && RES=$D/res.res || echo "   RC FAIL $RCF: $(grep -m1 -iE "error|fatal" $D/rc.err | cut -c1-200)"
  fi
  cl $OPTS -Fo$D/xpcompat.obj /work/RASPI/build/xpcompat.c > $D/xpcompat.err 2>&1 || echo "   CC FAIL xpcompat.c: $(grep -m1 -E "error|fatal" $D/xpcompat.err | cut -c1-200)"
  # (ntdll after the run-time: it exports memcpy and others of the C library, which are to come from the run-time)
  LL=; for l in $LIBS; do LL="$LL $L/$l.lib"; done
  link -nologo -machine:arm $XLP -nodefaultlib:kernel32.lib -nodefaultlib:user32.lib -nodefaultlib:advapi32.lib -version:5.01 -osversion:5.01 -force:unresolved $KIND -out:$D/$OUT -map:$D/$OUT.map $D/*.obj $RES $LL libcmt.lib libcpmt.lib libvcruntime.lib libucrt.lib $L/ntdll.lib > $D/link.err 2>&1
  grep -E "LNK2019|LNK2001" $D/link.err | sed "s/.*unresolved external symbol //; s/ referenced in function.*//" | sort -u > $D/unresolved
  if [ -f $D/$OUT ]; then # (the versions of an image of XP: the linker for ARM writes 6.02, which XP does not load; build/msvc.sh, ntver)
    v=; for t in 1 2 3 4 5; do bash /work/RASPI/tools/host.sh pe2img -version 5.01 -misc $D/$OUT > $D/ver.err 2>&1 && { v=1; break; }; done; [ -n "$v" ] || echo "   VERSION STAMP FAILED: $OUT (pe2img)"
    cp $D/$OUT $I/$OUT; cp $D/$OUT.map $I/${OUT%.*}.map 2>/dev/null; cp $D/unresolved $I/${OUT%.*}.unresolved
    echo "   wrote obj/xp/image/$OUT ($(stat -c %s $D/$OUT) bytes); unresolved: $(wc -l < $D/unresolved) $(head -40 $D/unresolved | tr "\n" " " | cut -c1-900)"
  else echo "   LINK FAILED: $(grep -m3 -E "error|fatal" $D/link.err | cut -c1-240 | tr "\n" " ")"; fi
done
'
