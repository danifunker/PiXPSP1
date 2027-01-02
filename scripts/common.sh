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
PIXP_BUILD=${PIXP_BUILD:-$HOME/pixp-build}; export PIXP_BUILD      # (exported: build/platforms/*.conf and tools/manifest.py read it)
PIXP_LOGS=${PIXP_LOGS:-$PIXP_BUILD/logs}
PIXP_TMP=${PIXP_TMP:-$PIXP_BUILD/tmp/scripts}
PIXP_NTROOT=${PIXP_NTROOT:-$PIXP_BUILD/ntroot}
PIXP_VM=${PIXP_VM:-$PIXP_BUILD/vm}
export PIXP_SCRIPTS PIXP_REPO PIXP_BUILD PIXP_LOGS PIXP_TMP PIXP_NTROOT PIXP_VM
mkdir -p "$PIXP_LOGS" "$PIXP_TMP" 2> /dev/null
# pixp_mirror ARCH: the build mirror of an architecture (arm64, arm, x86, or any other with a file in
# build/platforms, which says where: MIRROR)
pixp_mirror() {
    case $1 in
    arm64) echo "$PIXP_BUILD/work64/RASPI" ;;
    arm|arm32) echo "$PIXP_BUILD/work/RASPI" ;;
    x86) echo "$PIXP_BUILD/work86/RASPI" ;;
    *) [ -f "$PIXP_REPO/build/platforms/$1.conf" ] || { echo "pixp_mirror: architecture $1? (x86, or a file of build/platforms)" >&2; return 1; }
       (. "$PIXP_REPO/build/platforms/$1.conf"; echo "$MIRROR") ;;
    esac
}
# pixp_sync ARCH: the repository copied into the mirror (tracked and untracked files, patches written first)
pixp_sync() {
    local w; w=$(pixp_mirror "$1") || return 1
    # (once a run: build/pixp.sh says which tree it has brought up to date, and the scripts it calls leave it)
    [ "${PIXP_SYNCED:-}" != "$1" ] || return 0
    # (a patch that cannot be written is said and ends the sync: it was hidden, and the build was of the old file)
    local out lst new f
    out=$(bash "$PIXP_SCRIPTS/build/nd.sh" sync 2>&1) || { echo "pixp_sync: a patch was not written (scripts/build/nd.sh sync):" >&2; echo "$out" | tail -5 >&2; return 1; }
    mkdir -p "$w/build-state"; lst=$w/build-state/synced.lst; new=$(mktemp)
    (cd "$PIXP_REPO" && git ls-files -co --exclude-standard | grep -vx "SETUP-GAPS.txt\|BUILD-STATUS.txt" > "$new" && rsync -a --files-from="$new" . "$w/") || { rm -f "$new"; return 1; }
    # (what the sync before this one put there and the repository no longer has is taken away again: a file
    # deleted from the port stayed in the mirror, and in the build. Nothing else of the mirror is touched.)
    if [ -f "$lst" ]; then
        LC_ALL=C comm -23 <(LC_ALL=C sort "$lst") <(LC_ALL=C sort "$new") | while IFS= read -r f; do
            case $f in obj/*|build-state/*|"") ;; *) [ -e "$PIXP_REPO/$f" ] || rm -f "$w/$f" ;; esac
        done
    fi
    mv "$new" "$lst"
    # (three sources made from the CD's clbcatq.dll, tools/xpcomplusdata.pl: no patch stands for them, as no tree
    # has them, and until 2027-01-02 each new mirror was given them by hand or lacked the catalog of COM+)
    for f in schema/schemablobs.cpp sdtfxd/sdtfxd_data.cpp stdispenser/stwiring.cpp; do
        f=ported/com/complus/clbcatq/$f
        [ ! -f "$PIXP_REPO/$f" ] || [ -f "$w/$f" ] || { mkdir -p "$w/${f%/*}" && cp -p "$PIXP_REPO/$f" "$w/$f"; }
    done
    # (the generated parser of DirectUI, when the obj of the mirror has lost it: build/build-xp.sh, gen_parser)
    # (the type libraries of the port's own interface definitions, build/own-tlbs.lst: made on the host)
    bash "$PIXP_REPO/build/make-owntlb.sh" "$1" "$w" || return 1
    [ -f "$w/obj/xp/gen/windows/advcore/duser/directui/engine/parser/parse.cpp" ] || [ ! -d "$w/obj/xp" ] || (cd "$w/build" && bash make-xpduiparser.sh > /dev/null 2>&1) || true
}
# pixp_slot: waits until fewer than PIXP_QEMU_MAX emulators run on this machine (three, whoever started them) and
# keeps the place for two seconds: start the emulator right after it. 1 when there was none in ten minutes.
PIXP_QEMU_MAX=${PIXP_QEMU_MAX:-3}
pixp_slot() {
    local i fd; mkdir -p "$PIXP_BUILD/tmp"; exec {fd}> "$PIXP_BUILD/tmp/qemu.slot"; flock $fd
    for ((i = 0; i < 300; i++)); do
        if [ "$(pgrep -c '^qemu-system')" -lt $PIXP_QEMU_MAX ]; then sleep 2 & exec {fd}>&-; return 0; fi
        sleep 2 {fd}>&-
    done
    exec {fd}>&-; echo "no place for an emulator in ten minutes: $PIXP_QEMU_MAX are running" >&2; return 1
}
