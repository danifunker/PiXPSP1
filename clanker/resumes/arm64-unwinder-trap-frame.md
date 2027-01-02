# ARM64: a system call with a bad stack pointer probably stops the machine

**State on 2027-01-01:** found by reading, while the same design was tested on RISC-V. Not reproduced on ARM64, and no
ARM64 code was changed. Work on `main`, not on `riscv64`.

## The problem

1. A program makes a system call with more than eight arguments, from assembly, with a stack pointer that is not a
   readable address.
2. `KiSystemService` copies the other arguments from the program's stack (`kernel/ke/arm64/trap.asm`, from
   `KiSystemServiceStartAddress` to `KiSystemServiceEndAddress`). The read faults. That is expected:
   `KiSystemServiceHandler` (`kernel/ke/arm64/trapc.c`) should complete the call with the status of the fault.
3. To reach the handler, `RtlDispatchException` unwinds the dispatcher's frame. `RtlVirtualUnwind`
   (`kernel/rtl/arm64/vunwind.c`, near the end) gives `ContextRecord->Sp` as the establisher frame. After the unwind
   code of a trap frame, that is the program's stack pointer.
4. `RtlDispatchException` (`kernel/rtl/arm64/exdsptch.c`) finds it outside the kernel stack, sets
   `EXCEPTION_STACK_INVALID` and stops, before it calls the handler.
5. Expected result: stop code 0x1E, `KMODE_EXCEPTION_NOT_HANDLED`.

The read of the TEB for the batched GDI calls (`KiSystemServiceGdiTebAccess`) depends on the same handler, so a failed
page-in there should end the same way.

## What was done on RISC-V (commit `8ae57e2e`)

- `kernel/rtl/riscv64/vunwind.c`: the unwind codes of a trap frame and of a machine frame report the address of that
  frame (`TrapStack`), and it is the establisher frame. Without one, the stack pointer is, as before.
- `kernel/rtl/riscv64/exdsptch.c`: the loop of `RtlDispatchException` ends when the unwound stack pointer is below the
  low limit, not only when it is above the high one. `RtlUnwindEx` raises `STATUS_BAD_STACK` in that case.
- `tools/rv64/trap` tests it.

See them with `git show 8ae57e2e -- kernel/rtl/riscv64`.

## Steps

1. **Reproduce first.** Write a small ARM64 program that sets `sp` to an unmapped user address and calls a service with
   more than eight arguments (`NtCreateFile` has eleven). Run it on a copy of a test disk in QEMU as an ordinary user.
   Try a stack pointer above the user range as well: the dispatcher replaces that by the probe address. Keep the
   original `sp` in a register, so that the program can report the status.
2. If the machine does not stop, find out why before changing anything, and correct this file and the guide.
3. Port the fix to `kernel/rtl/arm64`. Check what else reads the establisher frame after a trap: the target frame of
   `RtlUnwind` in `KiSystemServiceHandler`, collided unwinds, `__C_specific_handler` and the scope tables. `ntdll` is
   built from the same files: the user-mode exception path must be tested too.
4. Read the 32-bit ARM unwinder (`kernel/rtl/arm/vunwind.c`) for the same fault. It was not looked at.

## Done means

- The program gets an error status (normally `STATUS_ACCESS_VIOLATION`), and the machine keeps running.
- The same program passes with a good stack pointer.
- The existing exception tests pass, for kernel and user mode, and a system boots to the desktop in QEMU.
- The row in the log of `docs/porting-guide.md` says what was found. This file is deleted.

Rules that apply: at most three emulators at once in all; test disks are copies; report each step.
