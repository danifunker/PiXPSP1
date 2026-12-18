#!/bin/bash
# kill.sh: stop the QEMU of this slot, and only that one (by the pid this kit recorded)
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../../common.sh"
. "$(dirname "$0")/env.sh"
[ -f $PIDF ] || exit 0
p=$(cat $PIDF); [ -n "$p" ] && kill -0 "$p" 2>/dev/null && { pkill -P "$p" 2>/dev/null; kill "$p" 2>/dev/null; }
rm -f $PIDF; exit 0
