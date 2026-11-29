#!/usr/bin/env bash
# The programs that go on the setup card beside the system (\NT4APPS: builds for NT 4.0 on ARM, of PINT and of
# ports for it), as PINT takes them (tenox7/PINT, build/build-extras.sh, whose recipes these are): each has a
# recipe, extras/NAME.sh, which sets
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
# Usage:  build/get-extras.sh [NAME...]        (no name: every recipe)
set -uo pipefail
R=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
[ -f "$R/build/local.conf" ] && . "$R/build/local.conf"
N=${NT4APPS:-${PIXP_BUILD:-$(cd "$R/../.." && pwd)}/nt4apps}
E=$R/extras O=$N/release G=$N/disk/NT4APPS
mkdir -p "$O" "$G"
[ -n "${GITHUB_TOKEN:-}" ] || { GITHUB_TOKEN=$(gh auth token 2>/dev/null) && export GITHUB_TOKEN || unset GITHUB_TOKEN; }
sum() { if command -v sha256sum > /dev/null; then sha256sum "$1" | cut -d" " -f1; else shasum -a 256 "$1" | cut -d" " -f1; fi; }
fetch() {  # URL FILE SHA256 (none: unchecked)
    curl -fsSL --retry 3 -o "$2" "$1" || { echo "!! extras/$n: cannot download $1"; return 1; }
    [ -z "$3" ] || [ "$(sum "$2")" = "$3" ] || { echo "!! extras/$n: $1 is not the file GitHub has (SHA-256)"; return 1; }
}
new=0 same=0 kept=0 bad=0 old=0
[ $# -gt 0 ] || set -- $(cd "$E" && ls *.sh | sed "s/\.sh$//")
for n in "$@"; do
    BUILD= DEST= FILES= REPO= GET=
    . "$E/$n.sh" || { bad=$((bad + 1)); continue; }
    [ -n "$REPO" ] && [ -n "$DEST" ] || { echo "!! extras/$n.sh: no REPO or no DEST"; bad=$((bad + 1)); continue; }
    rc=0; GET="$GET" perl "$R/build/release.pl" "$REPO" > "$O/$n.release.new" 2> "$O/$n.err" || rc=$?
    if [ $rc = 2 ]; then
        rm -f "$O/$n.release.new"
        if [ -f "$O/$n.release" ]; then echo "   extras/$n: GitHub did not answer, keeping $(sed -n "s/^tag //p" "$O/$n.release") of $REPO"; kept=$((kept + 1))
        else echo "!! extras/$n: GitHub did not answer and there is none yet"; bad=$((bad + 1)); fi
        continue
    elif [ $rc != 0 ]; then
        rm -f "$O/$n.release.new"; echo "!! extras/$n: no release of $REPO with what extras/$n.sh takes ($(tail -1 "$O/$n.err"))"; bad=$((bad + 1)); continue
    fi
    # (the recipe is part of what was taken: a changed DEST or FILES fetches again)
    cat "$E/$n.sh" >> "$O/$n.release.new"
    if cmp -s "$O/$n.release.new" "$O/$n.release" && [ -d "$G/$DEST" ]; then rm -f "$O/$n.release.new"; same=$((same + 1)); continue; fi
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
    if [ $ok = 1 ] && [ -n "$BUILD" ]; then (cd "$T" && eval "$BUILD") || { echo "!! extras/$n: its BUILD failed"; ok=0; }; fi
    if [ $ok = 1 ]; then
        rm -rf "${G:?}/${DEST:?}.new"; mkdir -p "$G/$DEST.new"
        (cd "$T" && cp -R $FILES "$G/$DEST.new/") || { echo "!! extras/$n: FILES names what the release has not"; ok=0; rm -rf "$G/$DEST.new"; }
    fi
    rm -rf "$T"
    if [ $ok = 1 ]; then
        rm -rf "${G:?}/${DEST:?}"; mv "$G/$DEST.new" "$G/$DEST"; mv "$O/$n.release.new" "$O/$n.release"
        echo "   extras/$n: $REPO $tag -> NT4APPS/$DEST"; new=$((new + 1))
    else
        rm -f "$O/$n.release.new"; bad=$((bad + 1))
    fi
done
rm -f "$O"/*.err
m="   extras: $new fetched, $same as they were"; [ $old = 0 ] || m="   extras: $same current, $old OLD (build/get-extras.sh fetches them)"; [ $kept = 0 ] || m="$m, $kept kept (no answer)"; [ $bad = 0 ] || m="$m, $bad FAILED"; echo "$m"
[ $bad = 0 ]
