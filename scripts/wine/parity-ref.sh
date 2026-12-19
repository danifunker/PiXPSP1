#!/usr/bin/env bash
# parity-ref.sh: step 1 of the Wine parity plan (WINE-PARITY.md): for each module the port builds of Wine
# (third_party/wine/MODULES), the Microsoft file it stands in for, from three references, and the versions:
#   xpcd     the XP SP1 CD (XPISO of build/local.conf), I386\NAME or its compressed NAME with "_" last
#   xpx86    an installed 32-bit XP SP1 (cdv-xp/x86/disk.qcow2 on BigDisk): Microsoft's own files of XP SP1
#   xp64     an installed XP x64 (winxp-x64/xp-x64.qcow2): system32 (64-bit) and SysWOW64 (x86); its files
#            are of Server 2003 SP1, newer than XP SP1
# The files are copied to $WINEREF (default BigDisk/pixp-wineref), one folder per reference, for the later
# steps (exports, COM classes); images are read with rb-cli, never written. Prints a TSV table:
#   module  port-arm64  port-arm  xpcd  xpx86  xp64  xp64-wow  (each a version, "-" where the file is absent)
#   scripts/wine/parity-ref.sh [-n]      -n: use the files already in $WINEREF, fetch nothing
set -uo pipefail
HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
R=$(cd "$HERE/../.." && pwd)
. "$R/build/local.conf"
BIG=${BIGDISK:-/run/media/dani/BigDisk}
WINEREF=${WINEREF:-$BIG/pixp-wineref}
X86IMG=${X86IMG:-$BIG/cdv-xp/x86/disk.qcow2}
X64IMG=${X64IMG:-$BIG/winxp-x64/xp-x64.qcow2}
LOG=$PIXP_BUILD/logs/wine-parity-ref-$(date +%m%d).log
FETCH=1; [ "${1:-}" = -n ] && FETCH=0
[ -d "$BIG" ] || { echo "parity-ref: BigDisk is not mounted ($BIG)"; exit 1; }
mkdir -p "$WINEREF"/{xpcd,xpx86,xp64,xp64wow}
log() { echo "$(date '+%T') $*" >> "$LOG"; }

# The file names of the modules: dlls/NAME -> NAME.dll unless NAME has an extension; programs/NAME -> NAME.exe
names() {
    grep -v '^#' "$R/third_party/wine/MODULES" | awk 'NF {print $1}' | while read -r m; do
        b=${m#*/}
        case $m in
            programs/*) echo "$b.exe" ;;
            *) case $b in *.*) echo "$b" ;; *) echo "$b.dll" ;; esac ;;
        esac
    done
}

fetch() {
    local n=$1 up cmp
    up=$(echo "$n" | tr a-z A-Z); cmp="${up%?}_"
    if [ ! -f "$WINEREF/xpcd/$n" ]; then
        local t; t=$(mktemp -d)
        if (cd "$t" && 7z e -y "$XPISO" "I386/$up" "I386/$cmp" > /dev/null 2>&1); then
            if [ -f "$t/$up" ]; then cp "$t/$up" "$WINEREF/xpcd/$n"
            elif [ -f "$t/$cmp" ]; then (cd "$t" && 7z e -y "$cmp" > /dev/null 2>&1); f=$(ls "$t" | grep -v -x "$cmp" | head -1); [ -n "$f" ] && cp "$t/$f" "$WINEREF/xpcd/$n"; fi
        fi
        rm -rf "$t"
        log "xpcd $n: $([ -f "$WINEREF/xpcd/$n" ] && echo got || echo absent)"
    fi
    [ -f "$WINEREF/xpx86/$n" ] || { rb-cli get "$X86IMG@1" "/WINDOWS/system32/$n" "$WINEREF/xpx86/$n" > /dev/null 2>&1; log "xpx86 $n rc=$?"; }
    [ -f "$WINEREF/xp64/$n" ] || { rb-cli get "$X64IMG@1" "/WINDOWS/system32/$n" "$WINEREF/xp64/$n" > /dev/null 2>&1; log "xp64 $n rc=$?"; }
    [ -f "$WINEREF/xp64wow/$n" ] || { rb-cli get "$X64IMG@1" "/WINDOWS/SysWOW64/$n" "$WINEREF/xp64wow/$n" > /dev/null 2>&1; log "xp64wow $n rc=$?"; }
}

ver() { [ -f "$1" ] && [ -s "$1" ] && python3 "$HERE/peinfo.py" version "$1" | cut -f3 | sed 's/^$/?/' || echo -; }

log "== parity-ref fetch=$FETCH"
printf 'module\tport-arm64\tport-arm\txpcd\txpx86\txp64\txp64-wow\n'
for n in $(names); do
    [ $FETCH = 1 ] && fetch "$n"
    printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\n' "$n" \
        "$(ver "$PIXP_BUILD/work64/RASPI/obj/xp/image/$n")" "$(ver "$PIXP_BUILD/work/RASPI/obj/xp/image/$n")" \
        "$(ver "$WINEREF/xpcd/$n")" "$(ver "$WINEREF/xpx86/$n")" "$(ver "$WINEREF/xp64/$n")" "$(ver "$WINEREF/xp64wow/$n")"
done
log "== done"
