;++
;
; Module Name:
;
;    swstack.asm
;
; Abstract:
;
;    The machine code of wow64.dll for ARM64 (PiXPSP1): the switch of the
;    stack of a thread that ends, and the preparation for an exception.
;
;--

#include "kxarm64.h"

        IMPORT  Wow64BaseFreeStackAndTerminate

        TEXTAREA

;++
;
; VOID
; Wow64BaseSwitchStackThenTerminate (
;    IN PVOID StackLimit,
;    IN PVOID NewStack,
;    IN DWORD ExitCode
;    )
;
; Routine Description:
;
;    Called when a thread ends, to free its stack: the thread goes on on a
;    small stack inside its TEB and calls
;    Wow64BaseFreeStackAndTerminate(StackLimit, ExitCode), which frees the
;    stack it came from and ends the thread.
;
; Arguments:
;
;    StackLimit (x0) - Supplies the address of the stack to be freed.
;
;    NewStack (x1) - Supplies an address within the TEB of the thread, the
;        top of the stack to go on with.
;
;    ExitCode (w2) - Supplies the exit status of the thread.
;
; Return Value:
;
;    None: does not return.
;
;--

        LEAF_ENTRY Wow64BaseSwitchStackThenTerminate
        and     x9, x1, #0xfffffffffffffff0
        mov     sp, x9
        mov     w1, w2
        mov     x29, #0
        mov     x30, #0
        b       Wow64BaseFreeStackAndTerminate
        LEAF_END Wow64BaseSwitchStackThenTerminate

;++
;
; VOID
; Wow64PrepareForException (
;    IN PEXCEPTION_RECORD ExceptionRecord,
;    IN PCONTEXT ContextRecord
;    )
;
; Routine Description:
;
;    Called by the exception dispatcher of ntdll before it looks for a
;    handler. On the Itanium, whose processor runs the 32-bit code itself,
;    the exception may have come on the 32-bit stack, and this routine moves
;    it to the 64-bit one. Here the 32-bit code is run by a program
;    (wow64cpu.dll) on the 64-bit stack of the thread: there is nothing to
;    move.
;
;--

        LEAF_ENTRY Wow64PrepareForException
        ret
        LEAF_END Wow64PrepareForException

        END
