#!/usr/bin/env bash
# wine-parsers.sh [check]: the parsers bison makes of the grammars of the vendored Wine modules
# (third_party/wine/dlls/*/*.y), for both ports (third_party/wine/gen/mod and mod64): made again where the
# vendored one is not of its grammar. "check" changes nothing and ends with 1 if any differs. The #line
# directives, which name where the files were, are not compared. build/make-winelib.sh makes the same
# comparison for the module it builds; this is the one to run after changing a .y, before committing.
set -uo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/third_party/wine"
command -v bison > /dev/null || { echo "wine-parsers: no bison"; exit 1; }
n=0; bad=0
for y in dlls/*/*.y; do
    [ -f "$y" ] || continue
    m=$(dirname "$y"); b=$(basename "$y" .y); T=$(mktemp -d)
    (cd "$T" && bison -o "$b.tab.c" --defines="$b.tab.h" "$OLDPWD/$y" 2> bison.err) || { echo "   no parser of $y: $(grep -m1 error "$T/bison.err")"; bad=$((bad + 1)); rm -rf "$T"; continue; }
    for g in gen/mod gen/mod64; do
        [ -d "$g/$m" ] || continue
        n=$((n + 1))
        cmp -s <(grep -v '^#line' "$T/$b.tab.c") <(grep -v '^#line' "$g/$m/$b.tab.c" 2> /dev/null) && continue
        bad=$((bad + 1))
        if [ "${1:-}" = check ]; then echo "   $g/$m/$b.tab.c is not of $y"
        else sed "s|\"$T/|\"|" "$T/$b.tab.c" > "$g/$m/$b.tab.c"; sed "s|\"$T/|\"|" "$T/$b.tab.h" > "$g/$m/$b.tab.h"; echo "   $g/$m/$b.tab.c made again of $y"; fi
    done
    rm -rf "$T"
done
echo "wine-parsers: $n parsers, $bad $([ "${1:-}" = check ] && echo differ || echo "made again or failed")"
[ "${1:-}" != check ] || [ $bad = 0 ]
