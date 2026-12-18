#!/bin/bash
# khang.sh [SECONDS] [GDBFILE]: run the kernel test's QEMU (qemu.cmd) freely for SECONDS, then attach gdb and show
# where it is (registers, backtrace), then run GDBFILE's commands if given; QEMU is stopped by PID afterwards.
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../common.sh"
T=$PIXP_BUILD/tmp/a64krn; P=${KGDB_PORT:-12451}
rm -f $T/ser.log
bash $T/qemu.cmd -gdb tcp:127.0.0.1:$P > $T/qemu.out 2>&1 &
Q=$!; echo $Q > $T/qemu.pid
timeout 120 gdb-multiarch -q -batch -ex "set pagination off" -ex "set architecture aarch64" -ex "shell sleep ${1:-40}" -ex "target remote 127.0.0.1:$P" \
    -ex "info registers pc sp x29 x30 cpsr" -ex "bt 25" ${2:+-x "$2"} 2>&1 | grep -v "^warning\|^Reading\|^\[Inferior\|determining exec\|The target arch" | tail -${KGDB_LINES:-60}
kill $Q 2> /dev/null; wait $Q 2> /dev/null
