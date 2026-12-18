#!/bin/bash
# watch.sh VM: nonpaged pool pages, and per svchost: executed / executing / queued / workers of ntdll's pool
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../common.sh"
S=$(dirname "$0"); VM=$1; . "$S/env.sh"
head=$(grep -m1 ' PsActiveProcessHead ' $P/work/RASPI/obj/xp/kernel/mp/ntkrnlmp.map | awk '{print $3}')
out=$(timeout 60 gdb-multiarch -batch -ex "set architecture arm" -ex "target remote 127.0.0.1:$GDBP" -ex "set \$head = 0x$head" -ex "source $S/svc.py" -ex detach 2>&1 | grep "^NP\|^SVC")
echo "$(date +%H:%M:%S) vm$VM $(echo "$out" | grep NP)"
echo "$out" | grep SVC | while read t pid db; do w=$(perl $S/vread.pl $MON $db 6a27049c 2 6a2704a8 1 6a2704bc 1 | tr '\n' ' '); echo "   pid $pid: $w"; done
