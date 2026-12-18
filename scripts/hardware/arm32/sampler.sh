#!/bin/bash
# sampler.sh LOG [SECONDS] [INTERVAL]: every INTERVAL seconds (default 10) the process each CPU runs, one line
# with the time: where the time of a long screen goes (the first logon after setup)
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../common.sh"
. "$(dirname "$0")/env.sh"
log=$1; t0=$(date +%s); G=$PIXP_TMP/samp$VM.gdb
cat > $G <<G
set architecture arm
set pagination off
target remote 127.0.0.1:$GDBP
set \$n = 1
while \$n <= 4
  thread \$n
  set \$t = \$TPIDRURO_S
  if \$t > 0x80000000
    set \$p = *(unsigned*)(\$t+0x44)
    printf "S %s\n", (char*)(\$p+0x17c)
  end
  set \$n = \$n + 1
end
detach
quit
G
while [ $(( $(date +%s) - t0 )) -lt ${2:-5400} ] && [ -S $MON ]; do
  echo "$(date +%H:%M:%S) $(timeout 15 gdb-multiarch -q -batch -x $G 2>&1 | grep '^S ' | awk '{print $2}' | tr '\n' ' ')" >> "$log"
  sleep ${3:-10}
done
