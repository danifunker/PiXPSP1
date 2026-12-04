#!/usr/bin/env bash
# The parser of DirectUI's markup (windows\advcore\duser\directui\engine\parser: parse.cpp of parse.y
# and scan.cpp of scan.l), which XP's build generates with its own Bison and Flex and their changed
# skeletons (..\..\tools: bison.skl, flex.skl), none of which is in the tree. Made here by the Bison
# and Flex of the host, with what those skeletons added written around the grammar and the scanner:
#   - both files inside namespace DirectUI, after stdafx.h and the parser's headers (the comment at
#     the head of scan.l lists what flex.skl put there);
#   - the parser's and the scanner's memory from the process heap of DirectUI (CUSTOMALLOC...);
#   - int yylex(BOOL* pfRes) and BOOL yyrestart(FILE*), as parser.cpp declares them.
# The sources go to obj/xp/gen, which the view of the tree lays over it (xptree.sh), so the
# component then builds as it is (build/make-xplib.sh .../engine/parser).
#
# Not as XP's: a failed allocation inside the scanner is reported through yyerror (YY_FATAL_ERROR
# of scan.l), not through *pfRes, whose only writer was XP's skeleton; see GAPS.md.
#
# Usage:  build/make-xpduiparser.sh        (on the host: needs bison and flex)
set -euo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. ./arch.sh
W="$(cd ../.. && pwd)"
C=windows/advcore/duser/directui/engine/parser
S=$W/../XPSP1/$C; G=$W/RASPI/obj/xp/gen/$C; T=$(mktemp -d)
trap 'rm -rf $T' EXIT

perl ../tools/xpduiparser.pl y < "$S/parse.y" > $T/parse.y
perl ../tools/xpduiparser.pl l < "$S/scan.l" > $T/scan.l

(cd $T && bison -l -o parse.cpp parse.y && flex -B -L -oscan.cpp scan.l)
# (\r\n as the sources of the tree; without the lines that name the temporary directory)
for f in parse.cpp scan.cpp; do perl -pi -e 's/\r?\n/\r\n/' $T/$f; done
# (obj/ is written by the containers of the build: as them)
docker run --rm -v "$W":/work -v $T:/in:ro --entrypoint bash tenox7/msvc-arm32 -c "mkdir -p /work/RASPI/obj/xp/gen/$C && cp /in/parse.cpp /in/scan.cpp /work/RASPI/obj/xp/gen/$C/"
echo "   wrote obj/xp/gen/$C/parse.cpp and scan.cpp"
