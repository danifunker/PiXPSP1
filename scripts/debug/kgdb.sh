#!/bin/bash
# kgdb.sh GDBCOMMANDS-FILE [SECONDS]: the kernel test's QEMU (its command line saved by tools/a64krn/run.sh in
# qemu.cmd) stopped at reset with a gdb stub, gdb run with the commands in batch mode, then that QEMU stopped by PID.
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../common.sh"
T=$PIXP_BUILD/tmp/a64krn; P=${KGDB_PORT:-12451}
rm -f $T/ser.log
bash $T/qemu.cmd -S -gdb tcp:127.0.0.1:$P > $T/qemu.out 2>&1 &
Q=$!; echo $Q > $T/qemu.pid
for i in 1 2 3 4 5 6 7 8 9 10; do (echo > /dev/tcp/127.0.0.1/$P) 2> /dev/null && break; sleep 0.3; done
timeout ${2:-120} gdb-multiarch -q -batch -ex "set pagination off" -ex "set architecture aarch64" -ex "target remote 127.0.0.1:$P" -x "$1" 2>&1 | grep -v "^warning\|^Reading\|^0x0000\|^\[Inferior\|determining exec\|The target arch" | tail -${KGDB_LINES:-60}
kill $Q 2> /dev/null; wait $Q 2> /dev/null
