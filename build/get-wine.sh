#!/usr/bin/env bash
# Fetch the Wine the port builds modules of (build/make-winelib.sh), at the version pinned here, and
# make what a build of them needs beside its sources: Wine (LGPL) is not in this repository, its tree
# is beside the NT trees.
#   src/wine          the sources of Wine WINE_VERSION (the release archive of winehq.org)
#   src/wine-build    a native build directory, of which only widl (its IDL compiler) is built
#   src/wine-gen      the headers widl makes of the .idl files of include/, for ARM
# Needs a native C compiler, flex and bison (the configure of Wine).
#
# Usage:  build/get-wine.sh             # nothing is done again that is already there
#         WINE_VERSION=11.0 SRC=/path/to/src build/get-wine.sh
set -euo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
WINE_VERSION=${WINE_VERSION:-11.0}
SRC=${SRC:-$(cd ../../../.. && pwd)/src}
WINE=$SRC/wine BUILD=$SRC/wine-build GEN=$SRC/wine-gen DL=$SRC/wine-dl
major=${WINE_VERSION%%.*}; minor=${WINE_VERSION#*.}
# (the directory of a release on the server: N.0 for a stable one, N.x for the development ones)
case $minor in 0|0.*) dir=$major.0 ;; *) dir=$major.x ;; esac
URL=https://dl.winehq.org/wine/source/$dir/wine-$WINE_VERSION.tar.xz

have=$(sed 's/.* //' "$WINE/VERSION" 2>/dev/null || true)
if [ "$have" != "$WINE_VERSION" ]; then
    [ -z "$have" ] || { echo "get-wine: $WINE is Wine $have, not $WINE_VERSION: move it away first"; exit 1; }
    mkdir -p "$DL" "$WINE"
    [ -s "$DL/wine-$WINE_VERSION.tar.xz" ] || curl -fL -o "$DL/wine-$WINE_VERSION.tar.xz" "$URL"
    tar -xJf "$DL/wine-$WINE_VERSION.tar.xz" -C "$WINE" --strip-components=1
    rm -rf "$BUILD" "$GEN"          # those of another version
    echo "get-wine: Wine $WINE_VERSION in $WINE"
fi
if [ ! -x "$BUILD/tools/widl/widl" ]; then
    mkdir -p "$BUILD"
    ( cd "$BUILD" && "$WINE/configure" --enable-win64 --without-x --without-freetype --disable-tests > configure.log 2>&1 &&
      make -j"$(nproc)" tools/widl/widl > make-widl.log 2>&1 ) || { echo "get-wine: widl not built ($BUILD/configure.log, make-widl.log)"; exit 1; }
    echo "get-wine: built $BUILD/tools/widl/widl"
fi
if [ ! -f "$GEN/include/.done" ]; then
    mkdir -p "$GEN/include/wine"
    n=0 f=0
    for i in $(cd "$WINE/include" && ls *.idl wine/*.idl); do
        "$BUILD/tools/widl/widl" -b arm-windows -I"$WINE/include" -I"$GEN/include" -D__WINESRC__ -h -o "$GEN/include/${i%.idl}.h" "$WINE/include/$i" \
            > /dev/null 2> "$GEN/widl.err" && n=$((n + 1)) || { f=$((f + 1)); echo "   no header of $i: $(head -1 "$GEN/widl.err")"; }
    done
    echo "get-wine: $n headers in $GEN/include, $f failed"
    touch "$GEN/include/.done"
fi
echo "get-wine: Wine $WINE_VERSION ready (build/make-winelib.sh dlls/NAME)"
