#!/bin/bash
# make-owntlb.sh ARCH MIRROR: the type libraries of interface definitions the port wrote itself
# (build/own-tlbs.lst), into MIRROR/build-state/owntlb (the host can write there; obj is the
# container's), where build/make-xplib.sh takes the .tlb a resource script
# embeds before it looks at the images of the CD. The MIDL of the port, run on the host, writes no type
# library, and the XP SP1 CD has none of an interface that is newer than it (the firewall's, netfw.idl): the
# widl of the native build of Wine (build/get-wine.sh) writes them, on the host, as it does for the modules of
# Wine. Run by the sync of the repository into a mirror (scripts/common.sh); makes a library again when its
# .idl, or one beside it, is newer. Says nothing when there is nothing to do.
a=$1 w=$2; [ -n "$a" ] && [ -d "$w" ] || { echo "usage: make-owntlb.sh ARCH MIRROR"; exit 2; }
R=$(cd "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/.." && pwd)
case $a in arm|arm32) t=arm-windows g=tlb ;; arm64) t=aarch64-windows g=tlb64 ;; x86) t=i386-windows g=tlb ;;
    # (a platform without an entry of its own in widl: a type library says 32 or 64 bits and no more)
    *) grep -qs "^BITS=64" "$R/build/platforms/$a.conf" && t=aarch64-windows g=tlb64 || { echo "make-owntlb: architecture $a?"; exit 2; } ;; esac
B=$(cd "$w/../.." && pwd)
WINE=${WINE:-$(readlink -f "$B/wine" 2>/dev/null)}; [ -d "${WINE:-/nonexistent}" ] || WINE=$(cd "$B/.." && pwd)/src/wine
S=$(dirname "$WINE"); WIDL=${WIDL:-$S/wine-build/tools/widl/widl}
rc=0
while IFS=$'\t' read -r idl tlb; do
    case $idl in ""|"#"*) continue ;; esac
    [ -f "$R/$idl" ] || { echo "make-owntlb: no $idl"; rc=1; continue; }
    out=$w/build-state/owntlb/$tlb; d=$(dirname "$R/$idl")
    [ -f "$out" ] && [ -z "$(find "$d" -maxdepth 1 -name "*.idl" -newer "$out" | head -1)" ] && [ ! "$R/build/make-owntlb.sh" -nt "$out" ] && continue
    [ -x "$WIDL" ] || { echo "make-owntlb: no widl at $WIDL (build/get-wine.sh builds it): $tlb not made"; rc=1; continue; }
    mkdir -p "$(dirname "$out")"
    if "$WIDL" -b $t -L"$S/wine-gen/$g" -I"$d" -I"$WINE/include" -t -o "$out.new" "$R/$idl" 2> "$out.err"; then mv "$out.new" "$out"; echo "make-owntlb: $tlb of $idl ($t)"
    else echo "make-owntlb: $tlb not made: $(head -1 "$out.err")"; rc=1; fi
done < "$R/build/own-tlbs.lst"
exit $rc
