#!/usr/bin/env bash
# The programs for NT 4.0 on ARM that go on the setup card (pixp-build/nt4apps/disk, \NT4APPS) against the
# latest release of each on GitHub: run by build/make-xpsetupcard.sh at every card build (the user,
# 2026-11-26: "I think I'm bundling in old versions ... we should check them on every sdcard build").
# It only reports; nothing is downloaded or changed, and no network is no error.
#
#   nt4apps/VERSIONS.txt    what is on the card: REPOSITORY<TAB>TAG<TAB>ASSET (a regular expression of the
#                           release's file)<TAB>where it is under disk/NT4APPS. A tag "?" is a copy whose
#                           release is not known (the programs taken from the tree of tenox7/PINT).
#   lines "-<TAB>REPOSITORY<TAB>note": a repository with a build for PINT that is not on the card.
#
#   build/check-pintapps.sh [VERSIONS.txt]
set -u
V=${1:-$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." 2>/dev/null && pwd)/nt4apps/VERSIONS.txt}
[ -f "$V" ] || { [ -f "$(dirname "$0")/local.conf" ] && . "$(dirname "$0")/local.conf"; V=${PIXP_BUILD:-/run/media/dani/BigDisk/pixp-build}/nt4apps/VERSIONS.txt; }
[ -f "$V" ] || { echo "   PiNT apps: no $V"; exit 0; }
latest() {  # REPOSITORY: "tag<TAB>date<TAB>assets"
    if command -v gh > /dev/null 2>&1; then gh api "repos/$1/releases/latest" --jq '"\(.tag_name)\t\(.published_at[0:10])\t\([.assets[].name] | join(" "))"' 2> /dev/null && return 0; fi
    curl -fsS -m 15 -H "Accept: application/vnd.github+json" "https://api.github.com/repos/$1/releases/latest" 2> /dev/null |
        perl -0ne 'my ($t) = /"tag_name":\s*"([^"]*)"/; my ($d) = /"published_at":\s*"(\d{4}-\d\d-\d\d)/; my @a = /"name":\s*"([^"]*\.[A-Za-z0-9]+)"/g; print "$t\t$d\t@a\n" if defined $t'
}
old=0; unk=0; ok=0; off=0
while IFS=$'\t' read -r repo tag asset where; do
    case $repo in ""|"#"*) continue ;; esac
    if [ "$repo" = - ]; then echo "   not on the card: $tag ($asset)"; continue; fi
    l=$(latest "$repo") || l=
    [ -n "$l" ] || { echo "   $repo: no answer from GitHub"; off=$((off + 1)); continue; }
    lt=$(printf "%s" "$l" | cut -f1); ld=$(printf "%s" "$l" | cut -f2)
    if [ "$tag" = "?" ]; then echo "   CHECK  $where: release of the copy not known; latest of $repo is $lt ($ld)"; unk=$((unk + 1))
    elif [ "$tag" = "$lt" ]; then ok=$((ok + 1))
    # (a repository of several programs: a later release without this program's file is no newer build of it)
    elif ! printf "%s" "$l" | cut -f3 | tr " " "\n" | grep -qE "^($asset)$"; then ok=$((ok + 1))
    else echo "   OLD    $where: $tag on the card, $repo has $lt ($ld)"; old=$((old + 1)); fi
done < "$V"
echo "   PiNT apps: $ok current, $old old, $unk to check${off:+, $off not answered}"
