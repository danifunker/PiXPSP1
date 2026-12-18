#!/bin/bash
# threads.sh NAME...: the threads of the processes whose image name begins with one of the NAMEs, on the machine
# of this slot: state (5 = waiting), wait reason, the objects waited for, and the words at the top of the kernel
# stack that are addresses of user mode (the trap frame of the entry into the kernel: pc and lr among them). For
# a process that stands still: tasklist /m at services.exe. Layout as found 2026-11-27 (MP kernel, as XP's on
# x86 but for the process): PsActiveProcessHead by the links at process+0x90, the threads at process+0x4c by
# thread+0x1b0, the name at process+0x17c. vm/threads.py does the reading (a stack not in memory is said so).
. "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../common.sh"
. "$(dirname "$0")/env.sh"
timeout 180 gdb-multiarch -batch -ex "set architecture arm" -ex "set pagination off" -ex "target remote 127.0.0.1:$GDBP" -ex "thread 1" -ex "set \$head = 0x$(grep -m1 ' PsActiveProcessHead ' $P/work/RASPI/obj/xp/kernel/mp/ntkrnlmp.map | awk '{print $3}')" -ex "set \$names = \"$*\"" -ex "source $VMD/threads.py" -ex detach 2>&1 | grep "^PROCESS\|^ THREAD\|^  \|Error\|rror:"
