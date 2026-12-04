#!/usr/bin/env bash
# Read, without building them, what stands between components of the XP tree and their build
# (tools/xpscan.pl): the whole set a component needs, the order to build it in, and for each what
# will stop it: no ARM case, sources and headers that are not there or are generated elsewhere,
# libraries nothing makes, what the compiler of today refuses.
#
# Usage:  build/xpscan.sh NAME COMPONENT...     -> obj/xp/scan/NAME/report.txt, order.lst, edges.txt
#         REPORT=dir: libindex.txt and genindex.txt (pixp-build/xpcd/report by default)
set -uo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. ./arch.sh
W="$(cd ../.. && pwd)"
NAME=${1:?usage: xpscan.sh NAME COMPONENT...}; shift
REPORT=${REPORT:-$(cd "$W/.." && pwd)/xpcd/report}
docker run --rm -v "$W":/work -v "$W/../nt35":/nt35:ro -v "$W/../XPSP1":/work/nt:ro -v "$W/../nt40/private":/work/private:ro -v "$W/../nt40/public":/work/public:ro \
    -v "$W/../w2k":/work/w2k:ro -v "$W/../ws03":/work/ws03:ro -v "$REPORT":/work/report:ro -w /work/RASPI/build --entrypoint bash tenox7/msvc-arm32 -c '
# (the sources the port changes, made from their edit scripts, in the view)
perl /work/RASPI/tools/ntdiff.pl apply /work /work/RASPI || exit 1
bash xptree.sh > /dev/null || exit 1
perl /work/RASPI/tools/xpscan.pl /work/RASPI/obj/xp/scan/'"$NAME"' "$@"' xpscan "$@"
