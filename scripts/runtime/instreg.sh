#!/bin/bash
# merge a .reg file (hivexregedit syntax, keys under HKEY_LOCAL_MACHINE\SYSTEM) into the SYSTEM hive
# of the installed disk, and/or put files there: instreg.sh [FILE.reg] [-- SRC DEST ...]
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../common.sh"
P=$PIXP_BUILD; I=$P/xp-inst.img@@1M; T=$(mktemp -d)
if [ -n "$1" ] && [ "$1" != -- ]; then
  for h in system system.sav; do mcopy -o -i $I ::WINDOWS/system32/config/$h $T/$h && hivexregedit --merge --prefix "HKEY_LOCAL_MACHINE\\SYSTEM" $T/$h "$1" && mcopy -o -i $I $T/$h ::WINDOWS/system32/config/$h && echo "merged $1 into $h"; done
  shift
fi
[ "$1" = -- ] && shift
while [ $# -ge 2 ]; do mcopy -o -i $I "$1" "::$2" && echo "put $2"; shift 2; done
rm -rf $T
