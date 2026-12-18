# scripts/debug

Looking inside a stopped or running guest with gdb through the emulator: naming addresses, reading stacks, tracing calls. The kernel runs relocated, so most of these start by working out its displacement. Python files are gdb scripts (`gdb -x`).

Every shell script sources `scripts/common.sh` for its paths (`$PIXP_BUILD`, `$PIXP_LOGS`, ...) and names its
usage in its first comment lines.

| Script | What it does | Why it was written |
|---|---|---|
| `bls.pl` | Lists the `bl` instructions of a range of an ARM64 image with their targets named. | Finding which call of a function fails, one level at a time. |
| `cnt.py` | Counts the hits of chosen kernel addresses per process. | Finding who calls a kernel routine in a loop. |
| `exonly.py` | Logs every exception of a chosen process with its stack and the modules involved. | Finding the first fault of a program that only shows a generic error. |
| `exsx.py` | Logs the exceptions and system calls of the x86 processes under WOW64. | Bring-up of x86 programs on ARM64. |
| `hang2.py` | The user-mode stacks of every thread of chosen processes, including blocked ones, read through the page tables. | Finding what a hung or busy process is doing without a debugger inside the guest. |
| `kbrk.sh` | Runs the kernel test under gdb and reports every call of the named kernel functions up to a bug check. | The kernel runs relocated; breakpoints at map addresses never hit, so the displacement is worked out here. |
| `kgdb.sh` | Runs the kernel test's emulator with a gdb command file attached. | The plain way to script one gdb session against the kernel test. |
| `khang.sh` | Lets the kernel test run freely for a time, then attaches gdb and shows where it is. | For hangs: a breakpoint run changes the timing. |
| `kpc.py` | The per-processor control blocks of the 32-bit ARM kernel. | Multiprocessor bring-up of the 32-bit port. |
| `ksw.pl` | Names the words of a kernel stack dump that are code addresses. | A stack walk by eye when the unwinder had nothing. |
| `ksym.pl` | Names run-time addresses of a relocated image from its link map and one known symbol's address. | Turning a bug check's addresses into function names. |
| `mem.py` | Reads quadwords at user addresses of one process. | Checking a structure of another process at a stop. |
| `mods.gdb` | The loaded modules with base, size and name. | Needed to name driver addresses. |
| `msym.pl` | Names addresses inside a module loaded at a given base from its link map. | Drivers load at run-time bases; same need as ksym.pl. |
| `ps.py` | Lists the processes with their threads' states. | Is the process there, and is it waiting or running. |
| `rv.py` | Reports the return values at chosen addresses as a program runs. | Following a failure through nested calls. |
| `sample.py` | What each processor runs now; for one in user mode, its stack. | A quick profile by repeated stops. |
| `sched.py` | The scheduler's view at a stall: idle, ready and sleeping summaries, each processor's current and next thread, timers. | Told a scheduling fault from "everything waits on one thread" (the ESENT stall, card 22). |
| `st.gdb` | At a stop: the vector base, registers and the stack. | First look at any stop of the ARM64 kernel. |
| `st.py` | Dumps the threads of chosen processes with their wait reasons. | What a stuck thread waits for. |
| `stk2.py` | Names the addresses of hang2.py's dump with each process's module list and the link maps. | Turns the raw stacks into function names. |
| `stkname.pl` | Names the words of a stack dump that point into loaded modules. | Reading a kernel or driver stack from a gdb memory dump. |
| `stop4.gdb` | At a bug check: its code and parameters, then the stack words. | Reading a stop that the screen does not show. |
| `sx.py` | Logs the system services a chosen process calls. | Seeing how far a program gets before it stops. |
| `sxerr.py` | Logs the system services of a process that end with an error status, once per status and caller. | Finding the failing call without wading through all of them. |
| `sym.pl` | Names the function of a link map that holds each relative address. | Small helper for addresses already made relative. |
| `ubrk-mk.sh` | Writes a gdb file that reports the return value at given user addresses. | Used with bls.pl to see which step of a user-mode initialisation fails. |
| `uname.pl` | Names the words of a memory dump that point into user-mode images at their preferred bases. | The same for a user stack. |
| `ures.pl` | Names the words of a stack dump that fall in the images of given maps. | Earlier form of uname.pl, kept because notes refer to it for single images. |
| `wt.py` | Follows a thread's waits and wake-ups. | A wait that never ended (the audio bring-up). |
