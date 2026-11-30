#!/usr/bin/env bash
# The configuration of FFmpeg (LGPL; its tree beside the NT trees, pixp-src/ffmpeg, release 4.4.5) for the MPEG decoders
# of the port (ported/multimedia/dshow/filters/mpeg1/codec): what FFmpeg's configure writes into a build directory,
# made true for the target, Windows XP on 32-bit ARM, compiled by Microsoft C for ARM against XP's msvcrt.dll
# (build/make-ffmpeglib.sh). FFmpeg's configure cannot run that compiler (it is under Wine in a container), so it is
# run here with the compiler of the host for the choice of components alone (--disable-everything, the decoders and
# parsers below, LGPL, no assembler, no threads, the generic C of --arch=c), and every line of its config.h that
# describes the system, the compiler, the C library or the processor is then set from the table below.
# Written to third_party/ffmpeg/gen: config.h, libavutil/avconfig.h, libavutil/ffversion.h,
# libavcodec/{codec_list,parser_list,bsf_list}.c, and objects.lst, the objects FFmpeg's makefiles build of that
# configuration (the sources build/make-ffmpeglib.sh compiles; tools/ffmpeg-vendor.sh copies those the decoders use).
#
# Usage:  tools/ffmpeg-config.sh [FFMPEG-TREE]     (default: ffmpeg beside the XP tree of build/local.conf)
set -euo pipefail
R=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
XPSP1=$(sed -n 's/^XPSP1=//p' "$R/build/local.conf" 2>/dev/null | head -1)
FF=${1:-${FFMPEG:-$(dirname "${XPSP1:-/nonexistent}")/ffmpeg}}
[ -x "$FF/configure" ] || { echo "ffmpeg-config: no FFmpeg tree at $FF"; exit 1; }
OUT=$R/third_party/ffmpeg/gen
B=$(mktemp -d); trap 'rm -rf "$B"' EXIT

# the components: the MPEG-1 and MPEG-2 video decoders, the fixed-point MPEG audio decoders of layers I, II and
# III (mp1, mp2, mp3: 16-bit output, no floating point in the decoding), the parsers that cut the splitter's
# stream into frames; nothing of libavformat, libswscale, libswresample, libavfilter, libavdevice, libpostproc
OPTS="--arch=c --cpu=generic --disable-asm --disable-inline-asm --disable-pthreads --disable-w32threads --disable-os2threads
      --disable-network --disable-autodetect --disable-everything --disable-programs --disable-doc --disable-avdevice
      --disable-avformat --disable-swscale --disable-swresample --disable-postproc --disable-avfilter --disable-iconv
      --enable-decoder=mpeg1video,mpeg2video,mp1,mp2,mp3 --enable-parser=mpegvideo,mpegaudio"
(cd "$B" && "$FF/configure" $OPTS > configure.out 2>&1) || { tail -20 "$B/configure.out"; exit 1; }
grep -q "^License: LGPL version 2.1 or later" "$B/configure.out" || { echo "ffmpeg-config: not an LGPL configuration"; exit 1; }

mkdir -p "$OUT/libavutil" "$OUT/libavcodec"
perl - "$B/config.h" "$(cat "$FF/VERSION" 2>/dev/null || echo unknown)" > "$OUT/config.h" <<'PERL'
my ($in, $ver) = @ARGV;
# The HAVE_ that are 1 for the target; every other HAVE_ is 0. Why each:
my %on = map { $_ => 1 } qw(
    FAST_UNALIGNED
    FAST_CLZ
    WINDOWS_H IO_H DIRECT_H MALLOC_H
    DOS_PATHS LIBC_MSVCRT
    ALIGNED_MALLOC
    MEMORYBARRIER
    GETSYSTEMTIMEASFILETIME SLEEP
    GETPROCESSAFFINITYMASK
    MAPVIEWOFFILE
    GETSTDHANDLE SETCONSOLETEXTATTRIBUTE
    ATANF ATAN2F COSF EXPF LOG10F POWF SINF
    LRINT LRINTF
);
#   FAST_UNALIGNED      ARMv7 loads and stores words and halfwords at any address; with Microsoft C for ARM FFmpeg
#                       reads through __unaligned pointers (libavutil/intreadwrite.h), so no LDRD/LDM is made of them
#   FAST_CLZ            ARMv7 has CLZ (configure enables it for armv5t and up); FFmpeg uses it with GCC only
#   WINDOWS_H .. MALLOC_H, DOS_PATHS, LIBC_MSVCRT   Windows and its C run-time
#   ALIGNED_MALLOC      msvcrt.dll of XP exports _aligned_malloc, _aligned_realloc, _aligned_free
#   MEMORYBARRIER       the atomics of compat/atomics/win32 (Interlocked intrinsics, MemoryBarrier), as configure
#                       picks for Microsoft C; there are no threads (HAVE_THREADS 0)
#   GETSYSTEMTIMEASFILETIME, SLEEP     av_gettime, av_usleep (kernel32 of XP)
#   GETPROCESSAFFINITYMASK             av_cpu_count (kernel32 of XP)
#   MAPVIEWOFFILE                      av_file_map (kernel32 of XP)
#   GETSTDHANDLE, SETCONSOLETEXTATTRIBUTE   the colours of av_log's default output (kernel32 of XP)
#   ATANF .. SINF       the float functions msvcrt.dll of XP for ARM exports; the other C99 functions of math.h
#                       (cbrt, round, lrint, trunc, exp2, log2, hypot, erf, copysign, isnan, isinf, ...) it lacks,
#                       and libavutil/libm.h supplies them
#   LRINT, LRINTF       declared by the compiler's math.h (libm.h may not define them again) and mostly made one VCVTR
#                       by Microsoft C for ARM; where it calls lrintf instead (faanidct.c), the decoders' lavc/mpgcompat.c
#                       supplies it, as msvcrt.dll of XP has no lrintf
# Off among those a system may have: no threads (HAVE_THREADS, W32THREADS, PTHREADS), no assembler of any kind
# (INLINE_ASM, every processor extension), HAVE_LOCAL_ALIGNED (configure enables it for x86 and PowerPC only: the
# alignment of locals is made by hand), HAVE_FAST_64BIT (a 32-bit processor), HAVE_BIGENDIAN, HAVE_SIMD_ALIGN_*,
# BCRYPT (random_seed.c: BCryptGenRandom is Vista's), SETDLLDIRECTORY, COMMANDLINETOARGVW, GETPROCESSTIMES,
# GETPROCESSMEMORYINFO, KBHIT, PEEKNAMEDPIPE, SETCONSOLECTRLHANDLER (FFmpeg's programs, not built), ISATTY, ACCESS,
# MKSTEMP, STRERROR_R, GMTIME_R, LOCALTIME_R (POSIX names msvcrt.dll does not export), UNISTD_H and the other
# headers of POSIX, UWP, WINRT.
my %set = (
    CC_IDENT          => '"Microsoft C/C++ 14.44 for ARM (Windows XP, msvcrt.dll)"',
    OS_NAME           => 'win32',
    av_restrict       => '__restrict',
    EXTERN_PREFIX     => '""',
    EXTERN_ASM        => '',
    SLIBSUF           => '".dll"',
    FFMPEG_DATADIR    => '""',
    AVCONV_DATADIR    => '""',
    CONFIG_PIC        => 0,       # images of Windows are relocated, not position-independent
    CONFIG_THUMB      => 1,       # Microsoft C for ARM makes Thumb-2 code (of use to FFmpeg's assembler only)
    CONFIG_SHARED     => 0,
    CONFIG_STATIC     => 1,
);
my $seen = 0;
open(my $h, "<", $in) or die "$in: $!";
while (<$h>) {
    if (/^#define (HAVE_[A-Z0-9_]+) [01]\s*$/) {
        my $n = $1; (my $k = $n) =~ s/^HAVE_//;
        $_ = "#define $n " . ($on{$k} ? 1 : 0) . "\n"; delete $on{$k};
    } elsif (/^#define (ARCH_[A-Z0-9_]+) [01]\s*$/) {
        $_ = "#define $1 0\n";       # generic C (FFmpeg's --arch=c): every ARCH_ARM path of 4.4 is assembler
    } elsif (/^#define (\S+) ?(.*)$/ && exists $set{$1}) {
        $_ = "#define $1 $set{$1}\n"; delete $set{$1};
    } elsif (/^#define FFMPEG_CONFIGURATION /) {
        $seen = 1;
    }
    print;
    if (/^#define FFMPEG_CONFIG_H/) {
        print "/* PiXP: made by tools/ffmpeg-config.sh from the config.h FFmpeg ${ver}'s configure wrote on the host, its\n";
        print "   lines of the system, compiler, C library and processor set for Windows XP on ARM (Microsoft C, msvcrt.dll) */\n";
    }
}
die "not in config.h: " . join(" ", map { "HAVE_$_" } sort keys %on) . "\n" if %on;
die "not in config.h: " . join(" ", sort keys %set) . "\n" if %set;
die "no FFMPEG_CONFIGURATION\n" unless $seen;
PERL
# (the byte order and unaligned access of the public headers, as config.h)
sed -e 's/^#define AV_HAVE_BIGENDIAN .*/#define AV_HAVE_BIGENDIAN 0/' -e 's/^#define AV_HAVE_FAST_UNALIGNED .*/#define AV_HAVE_FAST_UNALIGNED 1/' \
    "$B/libavutil/avconfig.h" > "$OUT/libavutil/avconfig.h"
(cd "$B" && make libavutil/ffversion.h > /dev/null 2>&1) || { echo "ffmpeg-config: no ffversion.h"; exit 1; }
cp "$B/libavutil/ffversion.h" "$OUT/libavutil/ffversion.h"
for f in codec_list parser_list bsf_list; do cp "$B/libavcodec/$f.c" "$OUT/libavcodec/$f.c"; done
# the objects of the libraries, as sources of the tree
(cd "$B" && make -n libavcodec/libavcodec.a libavutil/libavutil.a 2>/dev/null) | grep -oE "\-o lib[a-z]+/[^ ]+\.o" | sed 's/^-o //; s/\.o$/.c/' | sort -u > "$OUT/objects.lst"
[ -s "$OUT/objects.lst" ] || { echo "ffmpeg-config: no objects"; exit 1; }
for f in $(cat "$OUT/objects.lst"); do [ -f "$FF/$f" ] || { echo "ffmpeg-config: no source $f"; exit 1; }; done
echo "ffmpeg-config: FFmpeg $(cat "$FF/VERSION"), $(wc -l < "$OUT/objects.lst") objects -> ${OUT#$R/}"
