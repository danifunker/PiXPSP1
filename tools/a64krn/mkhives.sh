#!/usr/bin/env bash
# The SOFTWARE and DEFAULT hives of the ARM64 kernel test's disk, as XP's setup makes them for a new
# system: an empty hive (REGINI -h of the build's host tools, as build/make-xphive.sh makes the SYSTEM hive)
# with the registry sections of the CD's HIVESFT.INF and HIVECLS.INF (HKLM\SOFTWARE and its Classes) and
# HIVEDEF.INF (the default user) merged in (tools/inf2reg.pl, hivexregedit). No setup has run on them:
# they have what the INFs give and nothing a component registers, and the fonts text setup enters in the
# SOFTWARE hive (the [FontListE] of TXTSETUP.SIF: Tahoma, Microsoft Sans Serif and the MS bitmap fonts,
# which no hive INF names; without them every dialog is drawn in Tahoma Bold, the one face of it there is).
#   tools/a64krn/mkhives.sh DIR      # -> DIR/SOFTWARE, DIR/DEFAULT (kept when they are there and newer
#                                    #    than the INFs and this script)
set -uo pipefail
HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
. "$HERE/../../build/local.conf"
D=${1:?usage: mkhives.sh DIR}; mkdir -p "$D"
W=$PIXP_BUILD/work; INF=${XPINF:-$PIXP_BUILD/xpcd/inf}
for f in HIVESFT.INF HIVECLS.INF HIVEDEF.INF TXTSETUP.SIF; do [ -f "$INF/$f" ] || { echo "mkhives: no $INF/$f (from the CD's I386)"; exit 1; }; done
if [ -s "$D/SOFTWARE" ] && [ -s "$D/DEFAULT" ] && [ -z "$(find "$INF/HIVESFT.INF" "$INF/HIVECLS.INF" "$INF/HIVEDEF.INF" "$INF/TXTSETUP.SIF" "$HERE/mkhives.sh" "$HERE/../inf2reg.pl" -newer "$D/SOFTWARE")" ]; then exit 0; fi
[ -f "$W/RASPI/obj/host/REGINI.EXE" ] || { echo "mkhives: no obj/host/REGINI.EXE in the 32-bit mirror (tools/hive/make-hives.sh)"; exit 1; }
# (the host tools are in the 32-bit mirror, whose obj may be a link: its target is mounted at its own path)
O=$(readlink -f "$W/RASPI/obj")
printf 'Empty\r\n' > "$D/empty.ini"
docker run --rm -e HUID="$(id -u):$(id -g)" -v "$W":/work -v "$O":"$O":ro -v "$W/../nt40/private":/work/private:ro -v "$D":/h -w /h \
    --entrypoint bash tenox7/msvc-arm32 -c '
export NTNLS="Z:\\work\\private\\windows\\winnls\\data"
rm -f SOFTWARE DEFAULT
# (REGINI makes the hive, then finds nothing to load into it: its status is not that of the hive)
bash /work/RASPI/tools/host.sh regini -h SOFTWARE Software empty.ini > regini.out 2>&1
bash /work/RASPI/tools/host.sh regini -h DEFAULT Default empty.ini >> regini.out 2>&1
chown $HUID SOFTWARE DEFAULT regini.out 2> /dev/null
[ -s SOFTWARE ] && [ -s DEFAULT ]' || { echo "mkhives: REGINI made no hive ($D/regini.out)"; exit 1; }
perl "$HERE/../inf2reg.pl" -software "$INF/HIVESFT.INF" > "$D/hivesft.reg" &&
perl "$HERE/../inf2reg.pl" -software "$INF/HIVECLS.INF" > "$D/hivecls.reg" &&
perl "$HERE/../inf2reg.pl" -default "$INF/HIVEDEF.INF" > "$D/hivedef.reg" &&
perl -e 'print "Windows Registry Editor Version 5.00\r\n\r\n[HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Fonts]\r\n"; while (<>) { s/\r?\n//; if (/^\[(.*)\]/) { $in = $1 eq "FontListE"; next } print "\"$1\"=\"$2\"\r\n" if $in && /^"([^"]+)"\s*=\s*(\S+)/ }' "$INF/TXTSETUP.SIF" > "$D/fontlist.reg" &&
hivexregedit --merge --prefix 'HKEY_LOCAL_MACHINE\SOFTWARE' "$D/SOFTWARE" "$D/hivesft.reg" &&
hivexregedit --merge --prefix 'HKEY_LOCAL_MACHINE\SOFTWARE' "$D/SOFTWARE" "$D/hivecls.reg" &&
hivexregedit --merge --prefix 'HKEY_LOCAL_MACHINE\SOFTWARE' "$D/SOFTWARE" "$D/fontlist.reg" &&
hivexregedit --merge --prefix 'HKEY_USERS\.DEFAULT' "$D/DEFAULT" "$D/hivedef.reg" || { echo "mkhives: the INFs were not merged"; exit 1; }
echo "   $D/SOFTWARE $(stat -c %s "$D/SOFTWARE") bytes, DEFAULT $(stat -c %s "$D/DEFAULT") bytes"
