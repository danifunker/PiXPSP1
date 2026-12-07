#!/usr/bin/env bash
# Put in the repository (third_party/wine) the files of Wine its modules of the port are built of, so
# that build/make-winelib.sh needs no tree of Wine: for each line of third_party/wine/MODULES (a
# module and the libraries of Wine compiled into it: "dlls/cabinet libs/zlib") the module is built
# from the whole tree (WINE, src/wine: build/get-wine.sh) and what its build read is copied:
#   dlls/NAME, libs/NAME, dlls/winecrt0     their sources (not their tests)
#   include/                                the headers of Wine its sources included, those alone
#   gen/include/, gen/mod/                  what widl and bison made: the headers of the .idl of
#                                           include/, and of the module its own (parsers, type
#                                           libraries, registration resources)
#   LICENSE, COPYING.LIB, AUTHORS, VERSION  Wine is under the GNU LGPL, 2.1 or later
# and then the changes of the port, third_party/wine/patches/*.patch, are applied to the copies.
# Run from the build mirror, as the builds are.
#
# Usage:  tools/wine-vendor.sh [DEST]          DEST: third_party/wine of the repository
set -euo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DEST=${1:-$PWD/third_party/wine}
WINE=${WINE:-$(cd ../../.. && pwd)/src/wine}
GEN=${WINEGEN:-$(dirname "$WINE")/wine-gen}
[ -f "$DEST/MODULES" ] || { echo "wine-vendor: no $DEST/MODULES"; exit 1; }
[ -f "$WINE/VERSION" ] || { echo "wine-vendor: no tree of Wine at $WINE (build/get-wine.sh)"; exit 1; }
for d in dlls libs include gen; do rm -rf "${DEST:?}/$d"; done
copy() { mkdir -p "$(dirname "$2")"; cp -p "$1" "$2"; }
put() {   # put LIST: the files of a build (wine/..., winegen/...) to their places
    local f
    while read -r f; do
        case $f in
        wine/*)    [ -f "$WINE/${f#wine/}" ] && copy "$WINE/${f#wine/}" "$DEST/${f#wine/}" ;;
        winegen/*) [ -f "$GEN/${f#winegen/}" ] && copy "$GEN/${f#winegen/}" "$DEST/gen/${f#winegen/}" ;;
        esac
    done < "$1"
}
grep -v '^#' "$DEST/MODULES" | grep . | while read -r mod libs; do
    WINE=$WINE WINEGEN=$GEN bash build/make-winelib.sh $mod $libs 2>&1 | grep -E "^>>|compiled|FAIL" || true
    name=$(sed -n 's/^MODULE[ \t]*=[ \t]*//p' "$WINE/$mod/Makefile.in" | tr -d ' \r'); name=${name%.*}
    [ -s obj/xp/image/$name.wine-files ] || { echo "wine-vendor: no list of the files of $mod"; exit 1; }
    for m in $mod $libs dlls/winecrt0; do
        ( cd "$WINE" && find $m -type f -not -path '*/tests/*' ) | while read -r f; do copy "$WINE/$f" "$DEST/$f"; done
    done
    put obj/xp/image/$name.wine-files
    if [ -d "$GEN/mod/$mod" ]; then
        ( cd "$GEN" && find mod/$mod -type f -not -name '*.err' ) | while read -r f; do copy "$GEN/$f" "$DEST/gen/$f"; done
    fi
    # (and what widl made of it for ARM64, when the module was built in that mirror from the whole tree: its
    # proxies and type libraries differ, gen/mod64)
    if [ -d "$GEN/mod64/$mod" ]; then
        ( cd "$GEN" && find mod64/$mod -type f -not -name '*.err' ) | while read -r f; do copy "$GEN/$f" "$DEST/gen/$f"; done
    fi
done
for f in LICENSE COPYING.LIB AUTHORS VERSION; do cp -p "$WINE/$f" "$DEST/$f"; done
chmod -R u+w "$DEST"
for p in "$DEST"/patches/*.patch; do
    [ -f "$p" ] || continue
    patch -s -p1 -d "$DEST" < "$p" && echo "wine-vendor: applied $(basename "$p")" || { echo "wine-vendor: $(basename "$p") does not apply"; exit 1; }
done
echo "wine-vendor: $(find "$DEST" -type f | wc -l) files, $(du -sh "$DEST" | cut -f1) in $DEST"
