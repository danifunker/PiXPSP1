#!/usr/bin/env bash
# Copy into third_party/box64 the part of Box64 (MIT licence, github.com/ptitSeb/box64) that the x86 processor
# of the ARM64 port's WOW64 is built of (build/make-wow64cpu.sh): the interpreter and the translator to ARM64 with
# their headers, Box64's own Windows module and the few routines of musl it carries. Not copied: the translators
# to other processors, the wrappers of Linux libraries, the ELF loader, the tests.
#
#   third_party/box64/src        src/include, src/emu, src/os, src/tools, src/dynarec (its own files and arm64/),
#                                and the files directly in src/
#   third_party/box64/wine       Box64's module for Windows on ARM64
#   third_party/box64/external   musl's mathematics
#   third_party/box64/LICENSE, UPSTREAM (the commit copied)
#
# The port's changes are not here but in ported/base/wow64/box64/overlay, which the build lays over a copy.
#
# Usage:  tools/box64-vendor.sh [TREE]      TREE: a checkout of Box64 (default: BOX64 of build/local.conf, else
#                                           pixp-src/box64 beside the build directory)
set -euo pipefail
R="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
[ -f "$R/build/local.conf" ] && . "$R/build/local.conf"
B=${1:-${BOX64:-$HOME/pixp-src/box64}}
[ -f "$B/src/dynarec/arm64/dynarec_arm64_00.c" ] || { echo "box64-vendor: no Box64 tree at $B"; exit 1; }
D=$R/third_party/box64
c=$(git -C "$B" rev-parse HEAD)
[ -z "$(git -C "$B" status --porcelain)" ] || { echo "box64-vendor: $B has local changes: vendor a clean checkout"; exit 1; }
rm -rf "$D/src" "$D/wine" "$D/external"; mkdir -p "$D/src/dynarec"
for d in include emu os tools; do cp -a "$B/src/$d" "$D/src/"; done
find "$B/src" -maxdepth 1 -type f \( -name "*.c" -o -name "*.h" \) -exec cp -a {} "$D/src/" \;
find "$B/src/dynarec" -maxdepth 1 -type f -exec cp -a {} "$D/src/dynarec/" \;
cp -a "$B/src/dynarec/arm64" "$D/src/dynarec/"
cp -a "$B/wine" "$B/external" "$D/"
cp -a "$B/LICENSE" "$D/LICENSE"
echo "$c" > "$D/UPSTREAM"
find "$D" -name "*.o" -delete -o -name ".gitignore" -delete 2> /dev/null || true
echo "box64-vendor: Box64 $c -> third_party/box64 ($(find "$D" -type f | wc -l) files, $(du -sh "$D" | cut -f1))"
