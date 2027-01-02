#!/usr/bin/env bash
# Compiles again the sources that failed in a build, with a compiler that is not installed: minutes in place of a
# pass over every component. The wrapper of the compiler (build/toolchains/clang/wrap.sh) leaves the command of each
# source that fails in build-state/ccfail of the mirror, where that directory was made before the build.
#   tools/rv64/ccfail.sh [BINDIR [PATTERN]]     BINDIR: the programs of the new compiler (default: the installed one);
#                                               PATTERN: the commands that match it alone
# Writes the sources that still fail, with their first error, to build-state/ccfail.tsv. A source whose headers are not
# there yet fails as it did.
set -uo pipefail
H=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd); . "$H/../../scripts/common.sh"
R=$PIXP_BUILD/work-riscv64/RASPI; NEW=${1:-$PIXP_BUILD/clang-nt/bin}; PAT=${2:-.}; D=$R/build-state
[ -d "$D/ccfail" ] || { echo "ccfail: no $D/ccfail"; exit 1; }
(cd "$D/ccfail" && grep -lE -- "$PAT" ./*.sh) > "$D/ccfail.todo"; echo "ccfail: $(wc -l < "$D/ccfail.todo") sources"
cd "$R/build"; . ./arch.sh; W="$(cd ../.. && pwd)"
docker run --rm -v "$W/../nt35/msvc":/opt/msvc -v "$W/../XPSP1":/XPSP1:ro -v "$W":/work -v "$(realpath "$NEW")":/newclang:ro \
    -v "$W/../nt40/private":/work/private:ro -v "$W/../nt40/public":/work/public:ro -v "$W/../XPSP1":/work/nt:ro -v "$W/../w2k":/work/w2k:ro -v "$W/../ws03":/work/ws03:ro \
    -e P="${P:-5}" -w /work/RASPI/build-state --entrypoint bash tenox7/msvc-arm32 -c '
one() {
    s=$1; o=$(mktemp); e=$(mktemp)
    # (the command, its compiler and its output replaced; the directory of compiled headers of the component is gone)
    sed -E "s#^/opt/clang/bin/clang-cl #/newclang/clang-cl -resource-dir=/opt/clang/lib/clang/24 #; s#-Fo[^ ]+#-Fo$o#" "ccfail/$s" > "$e.sh"
    LD_PRELOAD=/opt/clang/winpath.so bash "$e.sh" > "$e" 2>&1; r=$?
    f=$(tail -1 "ccfail/$s" | sed -E "s/ *$//; s/.* //; s#/work/RASPI/(obj/xp/tree/)?##")
    if [ $r = 0 ]; then printf "OK\t%s\t%s\n" "$s" "$f"; else printf "FAIL\t%s\t%s\t%s\n" "$s" "$f" "$(grep -m${E:-2} -E "error|Assertion|PLEASE submit" "$e" | sed "s#/work/RASPI/obj/xp/tree/##" | cut -c1-260 | tr "\n" "|")"; fi
    rm -f "$o" "$e" "$e.sh"
}
export -f one; sort ccfail.todo | xargs -P $P -I{} bash -c "one {}"' > "$D/ccfail.out"
grep "^FAIL" "$D/ccfail.out" | sort -t$'\t' -k4 > "$D/ccfail.tsv"
echo "ccfail: $(grep -c "^OK" "$D/ccfail.out") compile now, $(wc -l < "$D/ccfail.tsv") fail: $D/ccfail.tsv"
