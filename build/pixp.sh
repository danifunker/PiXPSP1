#!/usr/bin/env bash
# The one entry point of the build: build/pixp.sh --platform NAME STAGE...
#
# A platform is a file of build/platforms (arm: the 32-bit ARM port; arm64: the ARM64 port); what each platform
# is to ship is build/manifest/files.tsv (tools/manifest.py). The stages, in the order "all" runs them:
#   sync        the repository into the build tree of the platform (patches written first)
#   gen         what is generated on the host before a compiler runs: the parser of DirectUI, trace headers
#   components  every component of build/xp-components.lst (and the IIS and language queues), twice: the second
#               pass links what waited for an import library of the first; with the checks of the lists and of
#               the tree around it (build/build-xp.sh components). Stops the run when a check finds something.
#   wine        the modules of third_party/wine/MODULES the tree has no image of (FORCE=1: all)
#   opengl      pixpgl.dll, the OpenGL of the port, from the Mesa tree (build/make-mesalib.sh); until 2026-12-25
#               no stage made it, and a build from nothing had none
#   drivers     the drivers of the port the platform names
#   firmware    its firmware and loaders
#   kernels     its kernels
#   lists       the lists of setup and what goes with them
#   check       the manifest against the tree: every file the platform ships is built and whole. Stops the run.
#   card        the card (build/make-card.sh, which has the switches of a card: --out, --unattended, --strip-key)
#   verify      the card against the manifest: nothing missing, nothing the manifest does not know. Stops the run.
#   compare     the card against the last good one of the platform (GOOD_CARD of its .conf, a link moved by hand
#               when a card has been installed and checked): files gone, images that shrank or lost exports
#               (tools/xpcardcmp.pl). Stops the run (CARD_REGRESSIONS_OK=1: reports only). No such card: nothing.
#   diff        what this platform ships that another has as a gap, and the other way (--against NAME, or all)
# and beside them:
#   one COMPONENT [ENV=VAL...]   one component (scripts/build/lib.sh)
#   tool COMMAND [ARG]           a command of the component list's tool (build/build-xp.sh: list FILE, stale,
#                                status, gaps, unresolved, prime, srcorder, misc)
#   status      the manifest's counts for the platform
#   platforms   the platforms there are
# The build tree is brought up to the repository before the first stage of a run (PIXP_NOSYNC=1: not).
# Each stage logs to $PIXP_LOGS/pixp/PLATFORM/STAGE-DATE.log and prints its last lines; a stage that fails ends
# the run with its status. CJ: compilers at once (10). One run at a time for a platform (a lock in its tree).
#
# The stages that differ between platforms (firmware, kernels, lists) are the commands its .conf gives;
# everything else is the same code for all, and this script is the only one that runs stages in order. A new platform: a .conf, a column of the manifest (manifest.py seed).
set -uo pipefail
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../scripts/common.sh"
P=; AGAINST=; STAGES=()
while [ $# -gt 0 ]; do
    case $1 in
    --platform|-p) P=${2:-}; shift 2 ;;
    --platform=*) P=${1#*=}; shift ;;
    --against) AGAINST=${2:-}; shift 2 ;;
    -h|--help) sed -n '2,36p' "$0"; exit 0 ;;
    *) STAGES+=("$1"); shift ;;
    esac
done
[ "${STAGES[0]:-}" = platforms ] && { for f in "$PIXP_REPO"/build/platforms/*.conf; do n=$(basename "$f" .conf); echo "$n: $(sed -n 's/^TITLE="\(.*\)"/\1/p' "$f")"; done; exit 0; }
[ -n "$P" ] && [ -f "$PIXP_REPO/build/platforms/$P.conf" ] || { echo "pixp: --platform NAME, one of: $(ls "$PIXP_REPO/build/platforms" | sed -n 's/\.conf$//p' | tr '\n' ' ')"; exit 2; }
[ ${#STAGES[@]} -gt 0 ] || { sed -n '2,36p' "$0"; exit 2; }
. "$PIXP_REPO/build/platforms/$P.conf"
export CJ=${CJ:-10} PIXP_PLATFORM=$P
L=$PIXP_LOGS/pixp/$P; mkdir -p "$L"
M="python3 $PIXP_REPO/tools/manifest.py"
[ -d "$MIRROR/build" ] || { echo "pixp: no build tree at $MIRROR (a first build: build/FIRST-BUILD.md)"; exit 1; }
# (PIXP_LOCKED: the lock is the caller's already, or this run's from here on, for scripts/build/lib.sh and build/make-card.sh)
if [ -z "${PIXP_LOCKED:-}" ]; then
    exec 9> "$MIRROR/.pixp.lock"; flock -n 9 || { echo "pixp: another run works on $P ($MIRROR/.pixp.lock)"; exit 1; }
    export PIXP_LOCKED=1
fi
# Before anything is built: the scripts of the build are whole (bash -n), and none has an apostrophe inside a
# script it gives the container in quotes (tools/quotecheck.pl says what that does).
for f in "$PIXP_REPO"/build/*.sh "$PIXP_REPO"/scripts/build/*.sh "$PIXP_REPO"/scripts/common.sh; do bash -n "$f" || { echo "pixp: $f does not parse"; exit 1; }; done
perl "$PIXP_REPO/tools/quotecheck.pl" || { echo "pixp: nothing built (tools/quotecheck.pl)"; exit 1; }

# stage NAME COMMAND...: run with a log, the last lines shown; status of the command
stage() {
    local n=$1 log=$L/$1-$(date +%Y%m%d-%H%M%S).log r; shift
    echo ">> $P: $n ($(date +%H:%M))"
    ( "$@" ) > "$log" 2>&1; r=$?
    tail -n "${PIXP_TAIL:-6}" "$log" | cut -c1-220 | sed 's/^/   /'
    [ $r = 0 ] || echo ">> $P: $n FAILED ($r): $log"
    return $r
}
in_tree() { ( cd "$MIRROR/build" && eval "$1" ); }
s_sync() { pixp_sync "$PIXP_ARCH"; }
s_gen() { [ -z "${WPP:-}" ] || in_tree "PIXP_ARCH=$PIXP_ARCH bash make-xpwpp.sh $WPP"; }
s_components() { bash "$PIXP_REPO/build/build-xp.sh" components; }
s_wine() { bash "$PIXP_REPO/build/build-xp.sh" wine; }
# (the card against the last good one; the copies xpcardcmp.pl unpacks go where a card is put together)
s_compare() {
    [ -n "${GOOD_CARD:-}" ] && [ -e "$GOOD_CARD" ] || { echo "no last good card of $P to compare with (GOOD_CARD of build/platforms/$P.conf)"; return 0; }
    echo "the card against $(basename "$(readlink -f "$GOOD_CARD")")"
    local out=$MIRROR/build-state/card-compare.txt st=0; mkdir -p "$MIRROR/build-state"
    # (what the manifest has as a gap of the platform is not a file gone)
    awk -F'\t' -v p="$P" 'NR==FNR { if ($1=="name") for (i=3;i<=NF;i++) if ($i==p) c=i; next } c && $c ~ /^(gap:|-$)/ { print $1 }' "$PIXP_REPO/build/manifest/files.tsv" "$PIXP_REPO/build/manifest/files.tsv" > "$MIRROR/build-state/card-gaps.lst"
    XPCARDCMP_GAPS=$MIRROR/build-state/card-gaps.lst TMPDIR=${PIXP_CARD_TMP:-$MIRROR} perl "$PIXP_REPO/tools/xpcardcmp.pl" "$GOOD_CARD" "$CARD_IMAGE" > "$out" 2>&1 || st=1
    grep -v "^    " "$out"; grep -A12 "^GONE\|^SHRUNK\|^EXPORTS\|^IMPORTS\|^MACHINE" "$out" | grep "^    " | head -40
    echo "(all of it: $out)"
    [ $st = 0 ] || { echo "the card has regressions against the last good one: not for an installation"; [ "${CARD_REGRESSIONS_OK:-0}" != 1 ] || st=0; }
    return $st
}
s_opengl() { in_tree "bash make-mesalib.sh"; }
# (by the status of lib.sh: "wrote obj" in its two lines was also true of a driver whose import library was written and whose link failed)
s_drivers() { local d f=0; for d in $DRIVERS; do bash "$PIXP_SCRIPTS/build/lib.sh" "$PIXP_ARCH" drivers/raspi/$d; [ $? -eq 0 ] || f=1; done; return $f; }

# The build tree is brought up to the repository before the first stage that reads it, whatever the stages
# asked for: a stage never runs on scripts or sources older than the repository's (the owner, 2026-12-24: "we
# shouldn't need a sync'd script"; a tree forgotten once built a card from old lists). PIXP_NOSYNC=1 leaves it.
SYNCED=${PIXP_NOSYNC:-0}
rc=0
for s in "${STAGES[@]}"; do
    [ "$s" = all ] && { set -- sync gen components wine opengl drivers firmware kernels lists check card verify compare diff; } || set -- "$s"
    [ "$s" = tool ] && { bash "$PIXP_REPO/build/build-xp.sh" "${STAGES[@]:1}"; exit $?; }
    [ "$s" = one ] && { shift; bash "$PIXP_SCRIPTS/build/lib.sh" "$PIXP_ARCH" "${STAGES[@]:1}"; exit $?; }
    for t; do
        case $t in sync) SYNCED=1 ;; status) ;; *) [ "$SYNCED" = 1 ] || { pixp_sync "$PIXP_ARCH"; SYNCED=1; } ;; esac
        # (the scripts a stage calls do not bring the tree up to date a second time)
        [ "$SYNCED" != 1 ] || [ "$t" = sync ] || export PIXP_SYNCED=$PIXP_ARCH
        case $t in
        sync|gen|wine|opengl|drivers) stage $t s_$t || rc=$? ;;
        components) PIXP_TAIL=30 stage $t s_components || rc=$? ;;
        firmware) stage $t in_tree "$FIRMWARE" || rc=$? ;;
        kernels)  stage $t in_tree "$KERNELS" || rc=$? ;;
        lists)    stage $t in_tree "$LISTS" || rc=$? ;;
        card)     stage $t bash "$PIXP_REPO/build/make-card.sh" --platform "$P" --no-verify || rc=$? ;;
        check)    PIXP_TAIL=45 stage $t $M check $P || rc=$? ;;
        verify)   PIXP_TAIL=12 stage $t $M verify $P "$CARD_IMAGE" || rc=$? ;;
        compare)  PIXP_TAIL=60 stage $t s_compare || rc=$? ;;
        diff)     for o in $(ls "$PIXP_REPO/build/platforms" | sed -n 's/\.conf$//p'); do [ "$o" = "$P" ] || { [ -n "$AGAINST" ] && [ "$o" != "$AGAINST" ]; } || PIXP_TAIL=30 stage diff-$o $M diff $P $o; done ;;
        status)   $M stats | grep "^$P " ;;
        *) echo "pixp: no stage $t"; exit 2 ;;
        esac
        [ $rc = 0 ] || { echo ">> $P: stopped at $t"; exit $rc; }
    done
done
exit 0
