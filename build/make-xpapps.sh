#!/usr/bin/env bash
# The programs of the port that are not part of Windows XP (apps/): built with the SDK of the port
# (build/make-xpsdk.sh first), as a program outside the tree would be, and put where the layout
# takes the files of the system from (obj/xp/image).
#   PiBGInfo.exe and its settings, PiBGInfo.ini: the sources are in nt4ports (pibginfo/; they were apps/pibginfo
#   here until 2026-12-15), a clone of which build/local.conf names as NT4PORTS (else NT4PORTS in the environment).
#
# Usage:  build/make-xpapps.sh
set -euo pipefail
R="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
I=$R/obj/xp/image
[ ! -f "$R/build/local.conf" ] || . "$R/build/local.conf"
P=${NT4PORTS:-}/pibginfo
[ -f "$P/pibginfo.c" ] || { echo "make-xpapps: no pibginfo/pibginfo.c in NT4PORTS (${NT4PORTS:-not set}; build/local.conf)"; exit 1; }
T=$R/obj/pibginfo; rm -rf "$T" 2>/dev/null || true; mkdir -p "$T"; cp "$P/pibginfo.c" "$P/PiBGInfo.ini" "$T/"
(cd "$T" && bash $R/sdk/xpcc.sh -windows -W3 -O1 -o pibginfo.exe pibginfo.c wsock32.lib)
[ -s "$T/pibginfo.exe" ] || { echo "make-xpapps: pibginfo.exe was not made"; exit 1; }
# (the image directory belongs to the container of the build)
. "$(dirname "${BASH_SOURCE[0]}")/arch.sh"
docker run --rm -v "$R":/r --entrypoint bash tenox7/msvc-arm32 -c "cp /r/obj/pibginfo/pibginfo.exe /r/obj/xp/image/pibginfo.exe && cp /r/obj/pibginfo/PiBGInfo.ini /r/obj/xp/image/pibginfo.ini"
echo "   wrote obj/xp/image/pibginfo.exe ($(stat -c %s $I/pibginfo.exe) bytes), pibginfo.ini"
