#!/usr/bin/env bash
# Copy into third_party/ffmpeg the files of FFmpeg (LGPL, release 4.4.5) that the port's MPEG decoders are built of:
# the sources of the objects of ffmpeg.lib that mpgcodec.ax links (its map), every header of FFmpeg they include
# (obj/xp/lib/ffmpeg.files, which build/make-ffmpeglib.sh writes from the compiler's -showIncludes), FFmpeg's
# licence, version and credits; then the port's changes, third_party/ffmpeg/patches/*.patch (unified diffs against
# the release, applied with patch -p1). Writes third_party/ffmpeg/SOURCES, the list of sources the vendored build
# compiles. Nothing is generated here: the configuration, third_party/ffmpeg/gen, is tools/ffmpeg-config.sh's.
#
# Usage, from a whole tree of the release (the default: ffmpeg beside the XP tree of build/local.conf):
#   tools/ffmpeg-config.sh [TREE]                                     the configuration
#   (in the build directory) FFMPEG=TREE FORCE=1 build/make-ffmpeglib.sh    the libraries of all its objects
#   (in the build directory) build/make-xplib.sh multimedia/dshow/filters/mpeg1/codec     mpgcodec.ax and its map
#   tools/ffmpeg-vendor.sh [TREE]                                     this
#   (in the build directory) FORCE=1 build/make-ffmpeglib.sh           the libraries again, of the files here
set -euo pipefail
R=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
XPSP1=$(sed -n 's/^XPSP1=//p' "$R/build/local.conf" 2>/dev/null | head -1)
PB=$(sed -n 's/^PIXP_BUILD=//p' "$R/build/local.conf" 2>/dev/null | head -1)
FF=${1:-${FFMPEG:-$(dirname "${XPSP1:-/nonexistent}")/ffmpeg}}
O=${PB:?no PIXP_BUILD in build/local.conf}/work/RASPI/obj/xp
V=$R/third_party/ffmpeg
[ -f "$FF/libavcodec/mpeg12dec.c" ] || { echo "ffmpeg-vendor: no FFmpeg tree at $FF"; exit 1; }
[ -s "$O/lib/ffmpeg.files" ] && [ -s "$O/image/mpgcodec.map" ] || { echo "ffmpeg-vendor: build the libraries from the tree and mpgcodec.ax first"; exit 1; }
[ "$(cat "$FF/VERSION")" = 4.4.5 ] || { echo "ffmpeg-vendor: $FF is FFmpeg $(cat "$FF/VERSION"), not 4.4.5"; exit 1; }

# the objects of ffmpeg.lib in the image (the map names each symbol's object, ffmpeg:libavcodec_mpeg12dec.obj),
# as the sources they were compiled of
OBJS=$(tr -d '\r' < "$O/image/mpgcodec.map" | grep -oE "ffmpeg:[A-Za-z0-9_]+\.obj" | sed 's/^ffmpeg://; s/\.obj$//' | sort -u)
SRCS=$(cut -d: -f1 "$O/lib/ffmpeg.files" | while read -r s; do o=$(echo "${s%.c}" | tr / _); if echo "$OBJS" | grep -qxF "$o"; then echo "$s"; fi; done)
[ -n "$SRCS" ] || { echo "ffmpeg-vendor: no object of ffmpeg.lib in the map"; exit 1; }
FILES=$(for s in $SRCS; do grep -m1 "^$s: " "$O/lib/ffmpeg.files" | cut -d: -f2- | tr ' ' '\n'; done | grep . | sort -u)

# the copies: what was here before, but for the configuration, the patches and the README, goes
find "$V" -mindepth 1 -maxdepth 1 ! -name gen ! -name clang ! -name patches ! -name README.md -exec rm -rf {} +
for f in $FILES COPYING.LGPLv2.1 VERSION RELEASE CREDITS LICENSE.md; do
    mkdir -p "$V/$(dirname "$f")"; cp "$FF/$f" "$V/$f"; chmod 644 "$V/$f"
done
{ echo "# The sources of FFmpeg 4.4.5 the port's MPEG decoders link (tools/ffmpeg-vendor.sh): build/make-ffmpeglib.sh compiles these"
  for s in $SRCS; do echo "$s"; done; } > "$V/SOURCES"
for p in "$V"/patches/*.patch; do [ -f "$p" ] || continue; patch -s -p1 -d "$V" < "$p" || { echo "ffmpeg-vendor: $(basename "$p") does not apply"; exit 1; }; done
echo "ffmpeg-vendor: $(echo "$SRCS" | wc -l) sources, $(echo "$FILES" | wc -l) files with their headers, $(du -sk --exclude=gen "$V" | cut -f1) KB -> third_party/ffmpeg"
