#!/usr/bin/env bash
# apps-source.sh: the engine of build/get-apps.sh for programs built from source with the kit of tools/apps64
# (APPS64.md): the card's \NT4APPS and \PIXPPORTS for the ARM64 port, and with A64_CPU=arm for the 32-bit one.
# Run through get-apps.sh. A recipe, apps/NAME.sh, in its section of the port ($PORT) sets
#   DEST     its directory on the card, as on the 32-bit card: NT4APPS/APPS/7ZIP, PIXPPORTS/GAMES/DOOM, ...
#   fetch()  put the source in the current directory (empty), from a repository or a release archive
#   build()  build it there; $A64 is tools/apps64/a64.sh, $REPOS the local repositories of the ARM64 work
#   put()    copy what was built into $O, the directory DEST becomes
#   ONLY     (optional) the files of DEST this recipe makes, which put() copies into $O by their names on the card:
#            programs that stand alone in a directory of other programs (NT4APPS/APPS/NTLDD.EXE). Only those files
#            of DEST are written; nothing is taken from the 32-bit card.
#   DROP     (optional) programs of the 32-bit DEST that have no ARM64 counterpart by design (a copy named after
#            PINT), by their paths under DEST: left out, not required
# The rest of DEST, what is not a program (licences, data, configuration), is that of the 32-bit card's
# (pixp-build/nt4apps/disk), taken as it is; apps/NAME/ (optional) is laid over it (a README of the ARM64
# build). Every program (PE image) the 32-bit DEST has must have been put by the ARM64 build under the same name,
# and every image there must be ARM64 of XP (tools/apps64/pever.pl -check): else nothing is written.
#
#   APPS64     BigDisk/pixp-apps64: src/NAME (the sources and builds), repos/ (local clones), kit/
#   DISK64     where the ARM64 tree goes (default APPS64/disk): DISK64/NT4APPS/..., DISK64/PIXPPORTS/...
#   NT4APPS    the 32-bit tree's parent (default pixp-build/nt4apps)
#   A64_CPU=arm  the same for the 32-bit ARM port (kit32, tools/apps64/a64.sh): sources in APPS64/src32, the images
#              checked as ARM's; give DISK64 another directory (a recipe that knows both, wincdemu.sh)
#   FORCE=1    fetch and build again (else a source is fetched once, and built again when its recipe or the kit
#              is newer than its .built mark)
#
# Usage:  [A64_CPU=arm] build/apps-source.sh [NAME...]        (no name: every recipe of the port with fetch, build and put)
set -uo pipefail
R=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
[ -f "$R/build/local.conf" ] && . "$R/build/local.conf"
PB=${PIXP_BUILD:-/home/dani/pixp-build}
APPS64=${APPS64:-/run/media/dani/BigDisk/pixp-apps64}
DISK64=${DISK64:-$APPS64/disk}
D32=${NT4APPS:-$PB/nt4apps}/disk
E=$R/apps
PORT=arm64; [ "${A64_CPU:-arm64}" != arm ] || PORT=arm32; export PORT
export A64=$R/tools/apps64/a64.sh REPOS=$APPS64/repos APPS64
[ -f "$APPS64/kit/KIT" ] || { echo "!! no kit at $APPS64/kit (tools/apps64/mkkit.sh)"; exit 1; }
mkdir -p "$DISK64" "$APPS64/src" "$APPS64/src32"
isPE() { [ "$(head -c 2 "$1" 2> /dev/null | tr -d '\0')" = MZ ]; }
ok=0 bad=0
[ $# -gt 0 ] || set -- $(cd "$E" && ls *.sh | sed "s/\.sh$//")
for n in "$@"; do
    DEST= ONLY= DROP= PORTS= REPO= GET=; unset -f fetch build put
    . "$E/$n.sh" || { echo "!! apps/$n.sh does not read"; bad=$((bad + 1)); continue; }
    # (not of this port, or taken from a release there: apps-release.sh)
    case " $PORTS " in *" $PORT "*) ;; *) continue ;; esac
    declare -F fetch > /dev/null || continue
    [ -n "$DEST" ] && declare -F fetch build put > /dev/null || { echo "!! apps/$n.sh ($PORT): no DEST, fetch, build or put"; bad=$((bad + 1)); continue; }
    S=$APPS64/src/$n; [ "${A64_CPU:-arm64}" != arm ] || S=$APPS64/src32/$n
    if [ "${FORCE:-0}" = 1 ] || [ ! -f "$S/.fetched" ]; then
        rm -rf "${S:?}"; mkdir -p "$S"
        (cd "$S" && set -e && fetch) > "$S.fetch.log" 2>&1 || { echo "!! apps/$n: fetch failed ($S.fetch.log)"; bad=$((bad + 1)); continue; }
        touch "$S/.fetched"; rm -f "$S/.built"
    fi
    if [ ! -f "$S/.built" ] || [ "$E/$n.sh" -nt "$S/.built" ] || [ "$APPS64/kit/KIT" -nt "$S/.built" ]; then
        # (the manifests of the sources: a program of the x86 world names its own architecture and that of the
        # assemblies it wants, the common controls of version 6 above all, as "X86". The assemblies of this
        # system are ARM64's, and Windows then refuses to start the program: "the application configuration is
        # incorrect", FileZilla on the user's Pi 4, 2026-12-15. The program's own identity becomes arm64, and
        # what it depends on any architecture, "*", which side by side takes for the machine's own.)
        find "$S" \( -iname "*.manifest" -o -iname "manifest.xml" \) -type f -not -path "*/.git/*" 2>/dev/null | while read -r m; do
            grep -qi 'processorArchitecture="x86"' "$m" || continue
            perl -0pi -e 'my $n = 0; s/processorArchitecture="x86"/$n++ ? q(processorArchitecture="*") : q(processorArchitecture="arm64")/gie' "$m"
        done
        (cd "$S" && set -e && build) > "$S.build.log" 2>&1 || { echo "!! apps/$n: build failed ($S.build.log)"; bad=$((bad + 1)); continue; }
        touch "$S/.built"
    fi
    O=$DISK64/$DEST.new; [ -z "$ONLY" ] || O=$DISK64/.stage.$n
    rm -rf "${O:?}"; mkdir -p "$O"
    # (what is not a program, of the 32-bit card)
    if [ -d "$D32/$DEST" ] && [ -z "$ONLY" ]; then
        (cd "$D32/$DEST" && find . -type f -print0) | while IFS= read -r -d "" f; do
            isPE "$D32/$DEST/$f" && continue
            case " $DROP " in *" ${f#./} "*) continue ;; esac
            mkdir -p "$O/$(dirname "$f")"; cp -p "$D32/$DEST/$f" "$O/$f"
        done
    fi
    export O
    (cd "$S" && set -e && put) || { echo "!! apps/$n: put failed"; rm -rf "${O:?}"; bad=$((bad + 1)); continue; }
    [ ! -d "$E/$n" ] || cp -R "$E/$n/." "$O/"
    # (every program of the 32-bit card's DEST, here as ARM64; with ONLY, the files it names)
    miss=
    for f in $ONLY; do [ -f "$O/$f" ] || miss="$miss $f"; done
    if [ -d "$D32/$DEST" ] && [ -z "$ONLY" ]; then
        while IFS= read -r -d "" f; do
            isPE "$D32/$DEST/$f" || continue
            case " $DROP " in *" ${f#./} "*) continue ;; esac
            g=$(cd "$O" && find "./$(dirname "$f")" -maxdepth 1 -iname "$(basename "$f")" 2> /dev/null | head -1)
            [ -n "$g" ] || miss="$miss ${f#./}"
        done < <(cd "$D32/$DEST" && find . -type f -print0)
    fi
    pes=(); while IFS= read -r -d "" f; do isPE "$f" && pes+=("$f"); done < <(find "$O" -type f -print0)
    chk=$(perl "$R/tools/apps64/pever.pl" -check $( [ "${A64_CPU:-arm64}" != arm ] || echo -arm) "${pes[@]}" 2>&1 | grep -v "^ok ")
    if [ -n "$miss" ] || [ -n "$chk" ] || [ ${#pes[@]} = 0 ]; then
        [ -z "$miss" ] || echo "!! apps/$n: no ARM64 build of$miss"
        [ -z "$chk" ] || echo "$chk" | sed "s/^/!! apps\/$n: /"
        [ ${#pes[@]} != 0 ] || echo "!! apps/$n: no program at all"
        rm -rf "${O:?}"; bad=$((bad + 1)); continue
    fi
    if [ -n "$ONLY" ]; then
        mkdir -p "$DISK64/$DEST"; (cd "$O" && cp -p $ONLY "$DISK64/$DEST/"); rm -rf "${O:?}"
    else
        rm -rf "${DISK64:?}/${DEST:?}"; mv "$O" "$DISK64/$DEST"
    fi
    echo "   apps/$n -> $DEST (${#pes[@]} ARM64 images)"; ok=$((ok + 1))
done
echo "   apps ($PORT, from source): $ok built${bad:+, $bad FAILED}" | sed "s/, 0 FAILED//"
[ $bad = 0 ]
