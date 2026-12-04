#!/usr/bin/env bash
# The programs of the port that are not part of Windows XP (apps/): built with the SDK of the port
# (build/make-xpsdk.sh first), as a program outside the tree would be, and put where the layout
# takes the files of the system from (obj/xp/image).
#   apps/pibginfo    PiBGInfo.exe and its settings, PiBGInfo.ini
#
# Usage:  build/make-xpapps.sh
set -euo pipefail
R="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
I=$R/obj/xp/image
(cd $R/apps/pibginfo && bash $R/sdk/xpcc.sh -windows -W3 -O1 -o pibginfo.exe pibginfo.c wsock32.lib)
[ -s $R/apps/pibginfo/pibginfo.exe ] || { echo "make-xpapps: pibginfo.exe was not made"; exit 1; }
# (the image directory belongs to the container of the build)
. "$(dirname "${BASH_SOURCE[0]}")/arch.sh"
docker run --rm -v "$R":/r --entrypoint bash tenox7/msvc-arm32 -c "cp /r/apps/pibginfo/pibginfo.exe /r/obj/xp/image/pibginfo.exe && cp /r/apps/pibginfo/PiBGInfo.ini /r/obj/xp/image/pibginfo.ini"
rm -f $R/apps/pibginfo/pibginfo.exe $R/apps/pibginfo/*.obj
echo "   wrote obj/xp/image/pibginfo.exe ($(stat -c %s $I/pibginfo.exe) bytes), pibginfo.ini"
