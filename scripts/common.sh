# common.sh: the places every script here works with, sourced by each (not run). Nothing in scripts/ names a
# path of one machine: they come from here, and from build/local.conf (see build/local.conf.example).
#   PIXP_REPO      the repository (the parent of this directory)
#   PIXP_SCRIPTS   this directory
#   PIXP_BUILD     the build directory (local.conf; default ~/pixp-build): the mirrors work/ (32-bit ARM),
#                  work64/ (ARM64), work86/ (x86), tmp/ (test machines), logs/
#   PIXP_LOGS      where scripts write their logs (default $PIXP_BUILD/logs)
#   PIXP_TMP       scratch files of a run (default $PIXP_BUILD/tmp/scripts)
#   PIXP_VM        a second place for large disk images (default $PIXP_BUILD/vm)
#   PIXP_NTROOT    the directory with the reference trees under the names the .ntdiff files use (nt, private,
#                  public, w2k, ws03, vc6): made by build/ntroot.sh from local.conf
PIXP_SCRIPTS=$(cd "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")" && pwd)
PIXP_REPO=$(cd "$PIXP_SCRIPTS/.." && pwd)
[ -f "$PIXP_REPO/build/local.conf" ] && . "$PIXP_REPO/build/local.conf"
PIXP_BUILD=${PIXP_BUILD:-$HOME/pixp-build}
PIXP_LOGS=${PIXP_LOGS:-$PIXP_BUILD/logs}
PIXP_TMP=${PIXP_TMP:-$PIXP_BUILD/tmp/scripts}
PIXP_NTROOT=${PIXP_NTROOT:-$PIXP_BUILD/ntroot}
PIXP_VM=${PIXP_VM:-$PIXP_BUILD/vm}
export PIXP_SCRIPTS PIXP_REPO PIXP_BUILD PIXP_LOGS PIXP_TMP PIXP_NTROOT PIXP_VM
mkdir -p "$PIXP_LOGS" "$PIXP_TMP" 2> /dev/null
# pixp_mirror ARCH: the build mirror of an architecture (arm64, arm, x86)
pixp_mirror() {
    case $1 in
    arm64) echo "$PIXP_BUILD/work64/RASPI" ;;
    arm|arm32) echo "$PIXP_BUILD/work/RASPI" ;;
    x86) echo "$PIXP_BUILD/work86/RASPI" ;;
    *) echo "pixp_mirror: architecture $1? (arm64, arm, x86)" >&2; return 1 ;;
    esac
}
# pixp_sync ARCH: the repository copied into the mirror (tracked and untracked files, patches written first)
pixp_sync() {
    local w; w=$(pixp_mirror "$1") || return 1
    # (once a run: build/pixp.sh says which tree it has brought up to date, and the scripts it calls leave it)
    [ "${PIXP_SYNCED:-}" != "$1" ] || return 0
    bash "$PIXP_SCRIPTS/build/nd.sh" sync > /dev/null 2>&1
    (cd "$PIXP_REPO" && git ls-files -co --exclude-standard | grep -vx "SETUP-GAPS.txt\|BUILD-STATUS.txt" | rsync -a --files-from=- . "$w/")
    # (the generated parser of DirectUI, when the obj of the mirror has lost it: build/build-xp.sh, gen_parser)
    [ -f "$w/obj/xp/gen/windows/advcore/duser/directui/engine/parser/parse.cpp" ] || [ ! -d "$w/obj/xp" ] || (cd "$w/build" && bash make-xpduiparser.sh > /dev/null 2>&1) || true
}
