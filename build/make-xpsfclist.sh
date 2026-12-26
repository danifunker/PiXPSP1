#!/usr/bin/env bash
# make-xpsfclist.sh: the list of protected files (Windows File Protection, sfcfiles.dll) of the ports, made of
# XP's own list for x86 and of what the last 32-bit card had: a file XP protects and the port does not ship is
# not in it (tools/xpsfclist.pl). Run in the build directory of the 32-bit tree, before the lists of setup
# (the "lists" stage of build/pixp.sh --platform arm); until 2026-12-25 it was a part of "build-xp.sh card".
#
# Writes ported/base/subsys/sm/sfc/files/usa/arm_{wks,per}.h and, of them, arm64_{wks,per}.h (the same with
# the native Agent in %SystemRoot%\msagent64, as XP's 64-bit list has it; the x86 Agent of msagent is not
# protected), in the tree and in the repository, and builds sfcfiles.dll again when the 32-bit list changed.
# The ARM64 tree takes its header from the repository at its next sync, and its build cache does the rest.
# No card yet (card-files.txt, which build/make-card.sh writes): nothing to do.
set -uo pipefail
cd "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/.."
REPO=${PIXP_REPO:?make-xpsfclist: PIXP_REPO (run by build/pixp.sh, or with the repository named)}
CF=card-files.txt; [ -f $CF ] || CF=obj/xp/card-files.txt
[ -f $CF ] || { echo "   no card of this tree yet: the list of protected files stays"; exit 0; }
X=../../XPSP1/base/subsys/sm/sfc/files/usa
D=ported/base/subsys/sm/sfc/files/usa
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
ch=0
for h in wks per; do
    perl tools/xpsfclist.pl $X/x86_$h.h $CF > "$T/arm_$h.h" 2> "$T/err" || { cat "$T/err"; echo "make-xpsfclist: tools/xpsfclist.pl failed on x86_$h.h"; exit 1; }
    cmp -s "$T/arm_$h.h" $D/arm_$h.h || { cp --remove-destination "$T/arm_$h.h" $D/arm_$h.h; cp $D/arm_$h.h "$REPO/$D/arm_$h.h"; ch=1; }
    sed 's/%systemroot%\\\\msagent\\\\/%systemroot%\\\\msagent64\\\\/' $D/arm_$h.h > "$T/arm64_$h.h"
    cmp -s "$T/arm64_$h.h" "$REPO/$D/arm64_$h.h" || { cp --remove-destination "$T/arm64_$h.h" $D/arm64_$h.h; cp $D/arm64_$h.h "$REPO/$D/arm64_$h.h"; echo "   the ARM64 list of protected files changed (arm64_$h.h)"; }
done
if [ $ch = 1 ]; then
    echo "   the list of protected files changed: sfcfiles.dll"
    (cd build && bash make-xplib.sh base/subsys/sm/sfc/files/usa | tail -1)
else
    echo "   the list of protected files is that of the last card"
fi
