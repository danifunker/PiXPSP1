#!/bin/bash
# gauto.sh SECONDS [SRC=::/DST ...] < commands: the virt guest stopped, files copied, c:\auto.cmd written from the
# standard input (the Startup folder of the guest runs it at logon: pixpauto.cmd), the guest started and left
# SECONDS, a screenshot taken (scratchpad g.png), the guest stopped. No typing, no debugger.
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../../common.sh"
S=$PIXP_TMP; T=$PIXP_BUILD/tmp/a64txt; cd $PIXP_SCRIPTS/hardware/arm64
export MTOOLS_SKIP_CHECK=1; D="$T/disk.img@@1048576"; n=$1; shift
bash trun.sh stop > /dev/null 2>&1; sleep 2
for a; do mcopy -o -i "$D" "${a%%=*}" "${a#*=}" || exit 1; done
sed 's/\r$//; s/$/\r/' > $S/auto.cmd; mcopy -o -i "$D" $S/auto.cmd ::/auto.cmd || exit 1
bash trun.sh start > /dev/null; sleep $n
bash trun.sh key ctrl-esc sleep:2 esc sleep:1; bash trun.sh shot $S/g.png > /dev/null
[ "${KEEP:-0}" = 1 ] || { bash trun.sh stop > /dev/null; sleep 2; }
