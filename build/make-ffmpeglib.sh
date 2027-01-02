#!/usr/bin/env bash
# Build the part of FFmpeg's libavcodec and libavutil (LGPL, release 4.4.5) that the port's MPEG decoders use
# (ported/multimedia/dshow/filters/mpeg1/codec: "MPEG Video Codec" and "MPEG Audio Codec" in mpgcodec.ax) with
# Microsoft C for ARM, as a static library, and the port's C that calls it, as a second one:
#
#   obj/xp/lib/ffmpeg.lib      FFmpeg: the sources of third_party/ffmpeg/gen/objects.lst (with the two files of
#                              its compat/ that configure adds for a C library without snprintf and strtod of C99)
#   obj/xp/lib/mpglavc.lib     ported/multimedia/dshow/filters/mpeg1/codec/lavc/*.c, compiled as FFmpeg's sources
#
# The sources are those of third_party/ffmpeg (the files of FFmpeg the build reads, tools/ffmpeg-vendor.sh), or
# with FFMPEG=DIR those of a whole tree of the release; the configuration is third_party/ffmpeg/gen
# (tools/ffmpeg-config.sh). Compiled against the headers of the compiler and its SDK (FFmpeg needs stdint.h,
# inttypes.h and the math.h of C99, which the XP tree's run-time headers lack) but for msvcrt.dll of XP, not the
# run-time those headers are for: no default libraries in the objects (-Zl), the inline printf of the universal
# run-time off (_NO_CRT_STDIO_INLINE), snprintf, vsnprintf and strtod those of FFmpeg's compat/ (as configure
# does for an msvcrt older than 14; snprintf.h included ahead of every source, as for MinGW), strtoll and
# strtoull msvcrt's _strtoi64 and _strtoui64; lrintf, where the compiler does not make it an instruction, and
# __acrt_iob_func, which the universal run-time's stderr calls, the port's (lavc/mpgcompat.c). What the images
# that link these import is checked by the link of the component (make-xplib.sh: obj/xp/image/NAME.unresolved).
# No assembler: FFmpeg's generic C. Every file of FFmpeg the build reads is listed in obj/xp/lib/ffmpeg.files.
#
# Usage:  build/make-ffmpeglib.sh            (does nothing when its inputs are those of its last build; FORCE=1)
#         ONLY="libavcodec/mpeg12dec.c" ...  those sources alone, their messages shown
set -uo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. ./arch.sh
W="$(cd ../.. && pwd)"; T="$(cd .. && pwd)"
FFV=$T/third_party/ffmpeg; FF=${FFMPEG:-$FFV}
[ -f "$FF/libavcodec/mpeg12dec.c" ] || { echo "make-ffmpeglib: no sources of FFmpeg in $FF"; exit 1; }
[ -f "$FFV/gen/config.h" ] || { echo "make-ffmpeglib: no configuration (tools/ffmpeg-config.sh)"; exit 1; }
GLUE=ported/multimedia/dshow/filters/mpeg1/codec/lavc
# (the cache: the inputs of the last build, by content)
STAMP=$T/obj/xp/cache/ffmpeglib.stamp; mkdir -p "$T/obj/xp/cache" "$T/obj/xp/lib"
KEY=$( { echo "${FFMPEG:-vendored}"; cat "$0"; (cd "$T" && find third_party/ffmpeg $GLUE -type f -print0 | sort -z | xargs -0 md5sum); } | md5sum | cut -c1-32)
if [ -z "${ONLY:-}" ] && [ "${FORCE:-0}" != 1 ] && [ "$(cat "$STAMP" 2>/dev/null)" = "$KEY" ] && [ -s "$T/obj/xp/lib/ffmpeg.lib" ] && [ -s "$T/obj/xp/lib/mpglavc.lib" ]; then
    echo ">> ffmpeg (cached: its inputs are those of the build of $(date -r "$STAMP" "+%Y-%m-%d %H:%M"))"; exit 0
fi
rm -f "$STAMP"
FFM=$FF; case $FF in "$T"/*) FFM=/work/RASPI/${FF#$T/} ;; *) FFM=/work/ffmpeg ;; esac
docker run --rm -e PIXP_NTDIFF_SKIP=1 -e CJ="${CJ:-4}" -e ONLY="${ONLY:-}" -e FFM="$FFM" -e GLUE="$GLUE" -v "$W/../nt35/msvc":/opt/msvc -v "$W":/work \
    $( [ "$FFM" != /work/ffmpeg ] || echo "-v $FF:/work/ffmpeg:ro" ) -w /work/RASPI/build --entrypoint bash tenox7/msvc-arm32 -c '
set -u
export WINEDEBUG=-all
ulimit -n "$(ulimit -Hn)" 2>/dev/null || true
wineserver -p 2>/dev/null
# (the ARM64 mirror: the compiler, librarian and linker of ARM64, as msvc.sh sets them up, but with the headers
# and libraries the wrapper of the image gives, which this build is compiled against)
case ${PIXP_ARCH:-arm} in arm64|riscv64) . ./msvc.sh; unset MSVC_ENV ;; esac
G=/work/RASPI/third_party/ffmpeg/gen IL=/work/RASPI/obj/xp/lib T=/tmp/ffmpeg
rm -rf $T; mkdir -p $T/o $T/g
# the options: Thumb-2, no default libraries, no security checks, function-level linking; a function called
# without a declaration is an error (C4013), not an int of the old C
OPT="-nologo -c -O2 -Gy -GS- -Zl -W1 -we4013 -wd4244 -wd4267 -wd4018 -wd4146 -wd4005"
DEFS="-DHAVE_AV_CONFIG_H -D_USE_MATH_DEFINES -D_CRT_SECURE_NO_WARNINGS -D_CRT_NONSTDC_NO_WARNINGS -D_WIN32_WINNT=0x0501 -DWINVER=0x0501
      -D_NO_CRT_STDIO_INLINE -Dstrtod=avpriv_strtod
      -Dstrtoll=_strtoi64 -Dstrtoull=_strtoui64"
INC="-I$G -I$FFM -I$FFM/compat/atomics/win32 -FI$FFM/compat/msvcrt/snprintf.h"
# (a platform whose compiler is clang: the headers of Microsoft know no such processor. Those of Wine, which
# build/make-winelib.sh compiles against too, and what differs with them, third_party/ffmpeg/clang)
if [ -n "${GAS:-}" ]; then
    WI=/work/RASPI/third_party/wine/include
    INC="-I/work/RASPI/third_party/ffmpeg/clang $INC -I$WI -I$WI/msvcrt"
    OPT="$OPT -fms-compatibility-version=19.44 -U__STDC_VERSION__"
    DEFS="$DEFS -DWIN32_LEAN_AND_MEAN -D_CRTIMP= -D_MSVCR_VER=0"
fi
cc() {   # cc SOURCE OBJECT
    cl $OPT -showIncludes $DEFS $INC -Fo$2 $1 > $2.err 2>&1 || { echo "   CC FAIL ${1#$FFM/}: $(grep -m1 -E "(error|fatal error)( [A-Z]+[0-9]+|:)" $2.err | sed "s/^[^(]*[\\\\\\/]//" | cut -c1-200)"; return 1; }
}
# (the sources: those of the configuration, gen/objects.lst, with the two of compat/; of the files the repository
# carries, those the decoders use, third_party/ffmpeg/SOURCES, tools/ffmpeg-vendor.sh)
LIST=$G/objects.lst; [ $FFM != /work/RASPI/third_party/ffmpeg ] || [ ! -f $FFM/SOURCES ] || LIST=$FFM/SOURCES
SRCS="$(grep -v "^#" $LIST) compat/strtod.c compat/msvcrt/snprintf.c"
SRCS=$(echo $SRCS | tr " " "\n" | sort -u)
n=0; fail=0; running=0
for s in $SRCS; do
    [ -z "$ONLY" ] || case " $ONLY " in *" $s "*) ;; *) continue ;; esac
    f=$FFM/$s; [ -f $f ] || f=$G/$s
    o=$T/o/$(echo ${s%.c} | tr / _).obj
    ( cc $f $o ) &
    running=$((running + 1)); [ $running -lt ${CJ:-4} ] || { wait -n; running=$((running - 1)); }
done
wait
for s in $SRCS; do [ -z "$ONLY" ] || case " $ONLY " in *" $s "*) ;; *) continue ;; esac; o=$T/o/$(echo ${s%.c} | tr / _).obj; [ -f $o ] && n=$((n + 1)) || fail=$((fail + 1)); done
# the C of the port that calls FFmpeg
gn=0
for s in /work/RASPI/$GLUE/*.c; do [ -f $s ] || continue; [ -z "$ONLY" ] || continue; cc $s $T/g/$(basename ${s%.c}).obj && gn=$((gn + 1)) || fail=$((fail + 1)); done
[ -z "$ONLY" ] || { for e in $T/o/*.err; do grep -qE "error|warning" $e && { echo "--- $(basename $e .obj.err)"; grep -E "error|warning" $e | head -${ERRS:-20} | sed "s/^[^(]*[\\\\\\/]//"; }; done; }
echo "   $n of FFmpeg and $gn of the port compiled, $fail failed"
[ $fail -eq 0 ] && [ -z "$ONLY" ] || exit 1
# the files of FFmpeg each source reads: "SOURCE: the source and the headers it includes", a line each
# (tools/ffmpeg-vendor.sh copies those of the sources the decoders link)
for s in $SRCS; do
  e=$T/o/$(echo ${s%.c} | tr / _).obj.err
  echo "$s: $( { echo $s; tr -d "\r" < $e | tr "\\\\" / | sed -n "s|^Note: including file: *[A-Za-z]:\\(.*\\)|\\1|p" | sed "s|^ *||" | while read -r p; do case $p in $FFM/*) echo "${p#$FFM/}" ;; esac; done; } | sort -u | tr "\n" " ")"
done > $IL/ffmpeg.files
lib -nologo -machine:${MACH:-arm} -out:$IL/ffmpeg.lib $T/o/*.obj > $T/lib.err 2>&1 || { cat $T/lib.err; exit 1; }
lib -nologo -machine:${MACH:-arm} -out:$IL/mpglavc.lib $T/g/*.obj > $T/glib.err 2>&1 || { cat $T/glib.err; exit 1; }
echo "   wrote obj/xp/lib/ffmpeg.lib ($(stat -c %s $IL/ffmpeg.lib) bytes), obj/xp/lib/mpglavc.lib, obj/xp/lib/ffmpeg.files ($(wc -l < $IL/ffmpeg.files) files)"
' && { echo "$KEY" > "$STAMP" || echo "   (no stamp written: the library is built again next time)"; } 2> /dev/null
