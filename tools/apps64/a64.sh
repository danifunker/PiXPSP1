#!/usr/bin/env bash
# a64.sh COMMAND...: run COMMAND (a shell command line) in the directory it is started from, with Microsoft C for
# ARM64 set up to build programs of XP for the ARM64 port against the kit (tools/apps64/env.sh; APPS64.md). In
# the container of the ARM32 build's image (tenox7/msvc-arm32: Wine and its MSVC wrapper), with
#   /opt/msvc       the compiler, read-only (pixp-build/nt35/msvc, where build/get-msvc-arm64.sh put ARM64's)
#   /a64            this directory, read-only (env.sh, inc/, pever.pl, xpcc)
#   APPS64          BigDisk/pixp-apps64 (kit/, src/, out/), at its own path, writable
#   the directory it is started from, at its own path, writable (when it is not under APPS64)
# After the command, every ARM64 image it wrote under that directory is given the versions of XP (pever.pl).
# Files made in the container are made the user's. Nothing of the XP build mirrors is mounted.
#
#   A64_MOUNT="DIR..."   more directories, at their own paths, read-only (a source tree elsewhere)
#   A64_CL, A64_LINK     options added to CL and _LINK_
set -uo pipefail
H=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
R=$(cd "$H/../.." && pwd)
[ -f "$R/build/local.conf" ] && . "$R/build/local.conf"
PB=${PIXP_BUILD:-/home/dani/pixp-build}
A=${APPS64:-/run/media/dani/BigDisk/pixp-apps64}
# (A64_CPU=arm: the 32-bit ARM port, with its own kit, kit32: mkkit.sh with A64_CPU=arm)
K=${APPS64_KIT:-$A/kit}; [ "${A64_CPU:-arm64}" != arm ] || K=${APPS64_KIT:-$A/kit32}
[ -d "$K/lib" ] || { echo "a64: no kit at $K (tools/apps64/mkkit.sh)"; exit 1; }
[ $# -gt 0 ] || { echo "usage: a64.sh COMMAND..."; exit 2; }
P=$(pwd -P)
m=(-v "$(readlink -f "$PB/nt35/msvc")":/opt/msvc:ro -v "$H":/a64:ro -v "$(readlink -f "$A")":"$A")
case $P/ in "$(readlink -f "$A")"/*|"$A"/*) ;; *) m+=(-v "$P":"$P") ;; esac
for d in ${A64_MOUNT:-}; do m+=(-v "$(readlink -f "$d")":"$d":ro); done
docker run --rm -i --network none "${m[@]}" -w "$P" -e KIT="$K" -e A64_CL="${A64_CL:-}" -e A64_LINK="${A64_LINK:-}" \
    -e A64_MSVCINC="${A64_MSVCINC:-1}" -e A64_CPU="${A64_CPU:-arm64}" -e U="$(id -u):$(id -g)" -e CMD="$*" --entrypoint bash tenox7/msvc-arm32 -c '
. /a64/env.sh || exit 1
touch /tmp/a64.start
bash -c "$CMD"; st=$?
find . -newer /tmp/a64.start -type f \( -iname "*.exe" -o -iname "*.dll" -o -iname "*.cpl" -o -iname "*.scr" -o -iname "*.sfx" -o -iname "*.ocx" \) -print0 |
    xargs -0 -r perl /a64/pever.pl -$A64_CPU 2> /dev/null
find . -user 0 -exec chown -h "$U" {} + 2> /dev/null
exit $st'
