#!/usr/bin/env bash
# xpcc.sh: compile and link a program for the port with the cross compiler the port itself is built
# with (MSVC for ARM under Wine, the container tenox7/msvc-arm32) and the SDK (build/make-xpsdk.sh,
# obj/xp/sdk): the headers of the compiler and of its Windows SDK, the libraries of the port, the
# C run-time of the system (msvcrt.dll, through xpcrt.lib).
#
# Usage:  sdk/xpcc.sh [-o OUT] [-windows] [-unicode] [-dll] [-D...] [-I...] [-O...] SOURCE... [LIBRARY.lib...]
#   -o OUT      the image (the first source with .exe, or .dll, by default)
#   -windows    a windowed program (WinMain); a console program (main) otherwise
#   -unicode    wmain or wWinMain, and UNICODE defined
#   -dll        a DLL (DllMain); exports by __declspec(dllexport) or a .def among the sources
# Run it in the directory of the sources (or one above them): that directory is what the compiler
# sees. The libraries always linked: kernel32 user32 gdi32 advapi32 shell32 ole32 oleaut32
# comctl32 comdlg32 uuid; name others of obj/xp/sdk/lib/arm after the sources (winmm.lib).
set -euo pipefail
R="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
W="$(cd "$R/.." && pwd)"
MSVC="${MSVC_DIR:-$W/../nt35/msvc}"
# (the SDK: beside the build that made it, or where XPARM_SDK says)
SDK="${XPARM_SDK:-$R/obj/xp/sdk}"
[ -f "$SDK/lib/arm/xpcrt.lib" ] || { echo "xpcc: no SDK in $SDK: run build/make-xpsdk.sh, or set XPARM_SDK" >&2; exit 1; }
out=; sub=console; uni=; dll=; cflags=(); srcs=(); libs=(); def=
while [ $# -gt 0 ]; do
    case "$1" in
    -o) out=$2; shift ;;
    -windows) sub=windows ;;
    -unicode) uni=1 ;;
    -dll) dll=1 ;;
    -D*|-I*|-O*|-W*|-std:*|-EH*|-G*|-Z*|-F*|-U*) cflags+=("$1") ;;
    *.lib|*.LIB) libs+=("$1") ;;
    *.def|*.DEF) def=$1 ;;
    *.res|*.RES|*.obj|*.OBJ) libs+=("$1") ;;
    *) srcs+=("$1") ;;
    esac
    shift
done
[ ${#srcs[@]} -gt 0 ] || { sed -n '2,16p' "$0" | sed 's/^# \{0,1\}//'; exit 1; }
if [ -z "$out" ]; then out=${srcs[0]%.*}; out=${out##*/}; [ -n "$dll" ] && out=$out.dll || out=$out.exe; fi
case $sub:$uni in console:) entry=mainCRTStartup ;; console:1) entry=wmainCRTStartup ;; windows:) entry=WinMainCRTStartup ;; *) entry=wWinMainCRTStartup ;; esac
lflags="-subsystem:$sub -entry:$entry"
[ -z "$dll" ] || lflags="-subsystem:windows -dll -entry:_DllMainCRTStartup"
[ -z "$def" ] || lflags="$lflags -def:$def"
[ -z "$uni" ] || cflags+=(-DUNICODE -D_UNICODE)
docker run --rm -v "$MSVC":/opt/msvc:ro -v "$SDK":/sdk:ro -v "$PWD":/src -w /src \
    -e XP_CFLAGS="${cflags[*]:-}" -e XP_SRCS="${srcs[*]}" -e XP_LIBS="${libs[*]:-}" -e XP_LFLAGS="$lflags" -e XP_OUT="$out" \
    --entrypoint bash tenox7/msvc-arm32 -c '
export WINEDEBUG=-all
T=$(mktemp -d /tmp/xpcc.XXXXXX)
objs=
for s in $XP_SRCS; do
    o=$T/$(echo $s | tr "/." "__").obj
    cl -nologo -c -MT -O2 -EHsc -Zc:threadSafeInit- -D_WIN32_WINNT=0x0501 -DWINVER=0x0501 $XP_CFLAGS -Fo$o $s < /dev/null > $T/cl.log 2>&1 || { tr -d "\r" < $T/cl.log; wineserver -k; exit 1; }
    grep -E "warning|error" $T/cl.log | tr -d "\r"
    objs="$objs $o"
done
LIB="Z:\\sdk\\lib\\arm;$(echo "Z:$(ls -d /opt/msvc/VC/Tools/MSVC/*/lib/arm | tail -1)" | tr / "\\\\")" link -nologo -machine:arm -nodefaultlib $XP_LFLAGS -out:$T/out.img $objs $XP_LIBS \
    libcpmt.lib xpcrt.lib msvcrt.lib msvcrtxp.lib kernel32.lib user32.lib gdi32.lib advapi32.lib shell32.lib ole32.lib oleaut32.lib comctl32.lib comdlg32.lib uuid.lib \
    < /dev/null > $T/link.log 2>&1 || { tr -d "\r" < $T/link.log; wineserver -k; exit 1; }
grep -E "warning" $T/link.log | tr -d "\r"
# (the subsystem and operating system version of XP: the linker writes 6.02 at least for ARM)
perl -e "open(F, q(+<), shift) or die; binmode F; read(F, \$h, 4096); \$pe = unpack(q(V), substr(\$h, 0x3c, 4)); for \$at (40, 48) { seek(F, \$pe + 24 + \$at, 0); print F pack(q(vv), 5, 1); } close F" $T/out.img
cp $T/out.img "$XP_OUT"; chown --reference=. "$XP_OUT" 2>/dev/null
wineserver -k 2>/dev/null
echo "xpcc: $XP_OUT"
'
