#!/bin/bash
# ntroot.sh: make the directory the patches are read against ($PIXP_NTROOT, default $PIXP_BUILD/ntroot): links
# to the reference source trees under the names the first line of every .ntdiff uses
#   nt -> XPSP1    private, public -> NT40_PRIVATE, NT40_PUBLIC    w2k -> W2K    ws03 -> WS03    vc6 -> the MFC source
# with the places taken from build/local.conf. tools/ntdiff.pl and tools/srcaudit.pl keep their caches of file
# hashes in this directory too. Run once after local.conf is written, and again when a tree moves.
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../common.sh"
mkdir -p "$PIXP_NTROOT" || exit 1
st=0
ln_tree() {     # NAME PLACE
    if [ -n "$2" ] && [ -d "$2" ]; then ln -sfn "$2" "$PIXP_NTROOT/$1"; echo "ntroot: $1 -> $2"
    else echo "ntroot: no tree for $1 (${2:-not set in build/local.conf})"; st=1; fi
}
ln_tree nt "${XPSP1:-}"
ln_tree private "${NT40_PRIVATE:-}"
ln_tree public "${NT40_PUBLIC:-}"
ln_tree w2k "${W2K:-}"
ln_tree ws03 "${WS03:-}"
ln_tree vc6 "${VC6SRC:-$PIXP_BUILD/work/vc6}"
exit $st
