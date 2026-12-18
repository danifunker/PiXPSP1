#!/usr/bin/env bash
# srccheck.sh [--update] [NAME...]: check the sources and media the build expects from outside the repository
# against sources.lock, the list of what they were when the port was last built from them.
#
# sources.lock, one input a line:   NAME | KIND | WHERE | FINGERPRINT | WHAT
#   WHERE   a variable of build/local.conf (XPSP1), or a path below the build directory (@work/vc6)
#   KIND    iso    one file: FINGERPRINT is its SHA-256
#           git    a checkout: FINGERPRINT is its commit
#           tree   a directory: FINGERPRINT is the SHA-256 of the list of its files with their sizes
#                  ("SIZE PATH" lines, sorted; no file is read, so a tree of a gigabyte takes seconds), preceded
#                  by the number of files
#           files  a small directory: FINGERPRINT is the SHA-256 of the SHA-256 of every file, by sorted path
# Lines of "#" are comments. No path of any machine is in the lock: only the names local.conf gives.
#
#   tools/srccheck.sh             "ok", "DIFFERS" or "missing" for each input; status 1 unless all are ok
#   tools/srccheck.sh --update    write the fingerprints of what is there now into sources.lock (after a
#                                 deliberate change of an input: say so in the commit)
# Log: $PIXP_BUILD/logs/srccheck-DATE.log
set -uo pipefail
R="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
[ -f "$R/build/local.conf" ] && . "$R/build/local.conf"
PIXP_BUILD=${PIXP_BUILD:-$HOME/pixp-build}
LOCK=$R/sources.lock
upd=0; [ "${1:-}" = --update ] && { upd=1; shift; }
mkdir -p "$PIXP_BUILD/logs"; LOG=$PIXP_BUILD/logs/srccheck-$(date +%Y%m%d-%H%M%S).log
trim() { sed 's/^[ \t]*//; s/[ \t]*$//'; }
place() {       # WHERE -> the path, or nothing
    case $1 in
    @*) echo "$PIXP_BUILD/${1#@}" ;;
    *) eval "echo \"\${$1:-}\"" ;;
    esac
}
print_of() {    # KIND PATH
    case $1 in
    iso) sha256sum "$2" | cut -d' ' -f1 ;;
    git) git -C "$2" rev-parse HEAD ;;
    tree) (cd "$2" && find . -type f -not -path './.git/*' -printf '%s %p\n' | LC_ALL=C sort) > "$T"; echo "$(wc -l < "$T"):$(sha256sum < "$T" | cut -d' ' -f1)" ;;
    files) (cd "$2" && find . -type f -not -path './.git/*' | LC_ALL=C sort | xargs -d '\n' sha256sum) | sha256sum | cut -d' ' -f1 ;;
    esac
}
T=$(mktemp); trap 'rm -f "$T" "$T.n" "$T.new"' EXIT
st=0; : > "$T.new"
while IFS= read -r line; do
    case $line in ''|\#*) echo "$line" >> "$T.new"; continue ;; esac
    IFS='|' read -r name kind where print what <<< "$line"
    name=$(echo "$name" | trim); kind=$(echo "$kind" | trim); where=$(echo "$where" | trim); print=$(echo "$print" | trim); what=$(echo "$what" | trim)
    if [ $# -gt 0 ] && ! printf '%s\n' "$@" | grep -qx "$name"; then echo "$line" >> "$T.new"; continue; fi
    p=$(place "$where")
    if [ -z "$p" ] || [ ! -e "$p" ]; then
        printf '%-14s missing   (%s%s)\n' "$name" "$where" "$([ -n "$p" ] || echo ' is not set in build/local.conf')" | tee -a "$LOG"; st=1
        echo "$line" >> "$T.new"; continue
    fi
    now=$(print_of "$kind" "$p")
    if [ "$now" = "$print" ]; then printf '%-14s ok\n' "$name" | tee -a "$LOG"
    elif [ $upd = 1 ]; then printf '%-14s updated   %s\n' "$name" "$now" | tee -a "$LOG"
    else printf '%-14s DIFFERS   here %s, the lock has %s\n' "$name" "$now" "${print:-nothing}" | tee -a "$LOG"; st=1; fi
    [ $upd = 1 ] && print=$now
    printf '%-14s | %-5s | %-14s | %s | %s\n' "$name" "$kind" "$where" "$print" "$what" >> "$T.new"
done < "$LOCK"
[ $upd = 1 ] && cp "$T.new" "$LOCK"
exit $st
