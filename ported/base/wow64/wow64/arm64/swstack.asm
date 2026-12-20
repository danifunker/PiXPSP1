;++
;
; Module Name:
;
;    swstack.asm
;
; Abstract:
;
;    The machine code of wow64.dll for ARM64 (PiXPSP1): the switch of the
;    stack of a thread that ends. (Wow64PrepareForException is in wow64.c.)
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

        END
