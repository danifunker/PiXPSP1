#!/usr/bin/env bash
# apps-release.sh: the engine of build/get-apps.sh for programs taken ready-made from GitHub releases, as PINT
# takes its own (tenox7/PINT, build/build-extras.sh, whose recipe format this is). Run through get-apps.sh.
# A recipe, apps/NAME.sh, in its section of the port ($PORT: arm32 or arm64) sets
#   REPO   its GitHub repository (OWNER/NAME)
#   GET    what it takes of the newest release there that has it all (no draft or pre-release): NAME=PATTERN, the
#          file of the release whose name matches PATTERN (* and ?), as NAME; PATTERN, a .zip of the release,
#          unpacked; NAME=/PATH, the file PATH of the repository at that release
#   BUILD  a command run where the files are (optional: the line ends of a licence)
#   DEST   its directory under \NT4APPS (APPS/NAME, GAMES/NAME), and FILES, what goes there
# Each file of a release must have the SHA-256 GitHub has of it. A program is fetched anew only when its release
# changes (build/release.pl; what was taken is in nt4apps/release/NAME.release); when GitHub does not answer, the
# one there is kept. GitHub answers 60 requests an hour without a token: GITHUB_TOKEN, or the token of gh when
# it is signed in, is used.
# The programs are not in this repository: they are in pixp-build/nt4apps/disk (EXTRA of make-xpsetupcard.sh),
# which the card build copies to the root of the card; tools/xpstartmenu.pl makes a Start menu item for each .exe.
# What has no recipe there (programs built locally from source) is left as it is.
# CHECK=1 only reports what has a newer release, and fetches nothing: make-xpsetupcard.sh runs that at each
# card build (downloads are the user's to start).
#
# Usage:  PORT=arm32|arm64 build/apps-release.sh [NAME...]        (no name: every recipe of the port that names a REPO)
set -uo pipefail
R=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
[ -f "$R/build/local.conf" ] && . "$R/build/local.conf"
N=${NT4APPS:-${PIXP_BUILD:-$(cd "$R/../.." && pwd)}/nt4apps}
E=${APPS_RECIPES:-$R/apps} O=$N/release G=$N/disk/NT4APPS
export PORT=${PORT:-arm32}
mkdir -p "$O" "$G"
[ -n "${GITHUB_TOKEN:-}" ] || { GITHUB_TOKEN=$(gh auth token 2>/dev/null) && export GITHUB_TOKEN || unset GITHUB_TOKEN; }
sum() { if command -v sha256sum > /dev/null; then sha256sum "$1" | cut -d" " -f1; else shasum -a 256 "$1" | cut -d" " -f1; fi; }
fetch() {  # URL FILE SHA256 (none: unchecked)
    curl -fsSL --retry 3 -o "$2" "$1" || { echo "!! apps/$n: cannot download $1"; return 1; }
    [ -z "$3" ] || [ "$(sum "$2")" = "$3" ] || { echo "!! apps/$n: $1 is not the file GitHub has (SHA-256)"; return 1; }
}
new=0 same=0 kept=0 bad=0 old=0
[ $# -gt 0 ] || set -- $(cd "$E" && ls *.sh | sed "s/\.sh$//")
for n in "$@"; do
    BUILD= DEST= FILES= REPO= GET= PORTS=; unset -f fetch build put
    . "$E/$n.sh" || { bad=$((bad + 1)); continue; }
    # (not of this port, or built from source there: apps-source.sh)
    case " $PORTS " in *" $PORT "*) ;; *) continue ;; esac
    [ -n "$REPO" ] || continue
    [ -n "$DEST" ] || { echo "!! apps/$n.sh ($PORT): no DEST"; bad=$((bad + 1)); continue; }
    DEST=${DEST#NT4APPS/}
    rc=0; GET="$GET" perl "$R/build/release.pl" "$REPO" > "$O/$n.release.new" 2> "$O/$n.err" || rc=$?
    if [ $rc = 2 ]; then
        rm -f "$O/$n.release.new"
        if [ -f "$O/$n.release" ]; then echo "   apps/$n: GitHub did not answer, keeping $(sed -n "s/^tag //p" "$O/$n.release") of $REPO"; kept=$((kept + 1))
        else echo "!! apps/$n: GitHub did not answer and there is none yet"; bad=$((bad + 1)); fi
        continue
    elif [ $rc != 0 ]; then
        rm -f "$O/$n.release.new"; echo "!! apps/$n: no release of $REPO with what apps/$n.sh takes ($(tail -1 "$O/$n.err"))"; bad=$((bad + 1)); continue
    fi
    # (what the recipe asks for is part of what was taken: a changed DEST or FILES fetches again. A record of
    # before 2026-12-17 has the whole recipe file there: the same release with the directory in place is taken
    # as the same, and the record written anew)
    rl=$(wc -l < "$O/$n.release.new")
    printf 'recipe %s\n' "$PORT" "$REPO" "$GET" "$BUILD" "$DEST" "$FILES" >> "$O/$n.release.new"
    if cmp -s "$O/$n.release.new" "$O/$n.release" && [ -d "$G/$DEST" ]; then rm -f "$O/$n.release.new"; same=$((same + 1)); continue; fi
    if [ -f "$O/$n.release" ] && [ -d "$G/$DEST" ] && ! grep -q "^recipe " "$O/$n.release" && cmp -s <(head -n "$rl" "$O/$n.release.new") <(head -n "$rl" "$O/$n.release"); then
        mv "$O/$n.release.new" "$O/$n.release"; same=$((same + 1)); continue
    fi
    if [ "${CHECK:-0}" = 1 ]; then
        echo "   OLD    NT4APPS/$DEST: $(sed -n "s/^tag //p" "$O/$n.release" 2>/dev/null | head -1) here, $REPO has $(sed -n "s/^tag //p" "$O/$n.release.new" | head -1)"
        rm -f "$O/$n.release.new"; old=$((old + 1)); continue
    fi
    T=$(mktemp -d "$O/.$n.XXXXXX"); ok=1; tag=
    while read -r k a b c; do
        case $k in
        tag)  tag=$a ;;
        file) fetch "$b" "$T/$a" "$c" || ok=0 ;;
        zip)  fetch "$a" "$T/.zip" "$b" && unzip -qo "$T/.zip" -d "$T" && rm "$T/.zip" || ok=0 ;;
        repo) fetch "$b" "$T/$a" "" || ok=0 ;;
        *)    break ;;
        esac
        [ $ok = 1 ] || break
    done < "$O/$n.release.new"
    if [ $ok = 1 ] && [ -n "$BUILD" ]; then (cd "$T" && eval "$BUILD") || { echo "!! apps/$n: its BUILD failed"; ok=0; }; fi
    if [ $ok = 1 ]; then
        rm -rf "${G:?}/${DEST:?}.new"; mkdir -p "$G/$DEST.new"
        (cd "$T" && cp -R $FILES "$G/$DEST.new/") || { echo "!! apps/$n: FILES names what the release has not"; ok=0; rm -rf "$G/$DEST.new"; }
    fi
    rm -rf "$T"
    if [ $ok = 1 ]; then
        rm -rf "${G:?}/${DEST:?}"; mv "$G/$DEST.new" "$G/$DEST"; mv "$O/$n.release.new" "$O/$n.release"
        echo "   apps/$n: $REPO $tag -> NT4APPS/$DEST"; new=$((new + 1))
    else
        rm -f "$O/$n.release.new"; bad=$((bad + 1))
    fi
done
rm -f "$O"/*.err
m="   apps ($PORT, from releases): $new fetched, $same as they were"; [ $old = 0 ] || m="   apps ($PORT, from releases): $same current, $old OLD (build/get-apps.sh $PORT fetches them)"; [ $kept = 0 ] || m="$m, $kept kept (no answer)"; [ $bad = 0 ] || m="$m, $bad FAILED"; echo "$m"
[ $bad = 0 ]
