;++
;
; Module Name:
;
;    thunk.asm
;
; Abstract:
;
;    Win32 thunks of ARM64: the 32-bit port's base\win32\client\arm\thunk.asm
;    (BASE\CLIENT\MIPS\THUNK.S), the Win32 functions that must be written in
;    assembler.
;
;--

#include "ksarm64.h"
#include "kxarm64.h"

        IMPORT  BaseFreeStackAndTerminate

        TEXTAREA

;++
;
; VOID
; BaseSwitchStackThenTerminate (
;     IN PVOID StackLimit,
;     IN PVOID NewStack,
;     IN DWORD ExitCode
;     )
;
; Routine Description:
;
;    This function is called during thread termination to delete the stack
;    of the thread: it switches to the stack in the TEB of the thread and
;    terminates in BaseFreeStackAndTerminate.
;
;--

        LEAF_ENTRY BaseSwitchStackThenTerminate

        mov     sp, x1
        mov     x1, x2
        b       BaseFreeStackAndTerminate

        LEAF_END BaseSwitchStackThenTerminate

;++
;
; VOID
; SwitchToFiber (
;    IN PFIBER Fiber
;    )
;
; Routine Description:
;
;    This function saves the state of the current fiber and switches to the
;    specified fiber: the stack limit, the registers a function preserves
;    (x19 - x28, the frame pointer, d8 - d15), the stack pointer and the
;    return address of the current fiber are saved in it, and the stack
;    base, stack limit and deallocation stack of the new fiber are set in
;    the TEB before its state is restored. A new fiber continues in
;    BaseFiberStart (BaseInitializeContext). The TEB is in x18.
;
; Arguments:
;
;    Fiber (x0) - Supplies the address of the new fiber.
;
;--

        LEAF_ENTRY SwitchToFiber

        ldr     x1, [x18, #TeFiberData]                 ; current fiber
        ldr     x2, [x18, #TeStackLimit]                ; save the stack limit
        str     x2, [x1, #FbStackLimit]
        add     x2, x1, #FbFiberContext
        add     x3, x2, #CxX19
        stp     x19, x20, [x3]                          ; save x19 - x28
        stp     x21, x22, [x3, #16]
        stp     x23, x24, [x3, #32]
        stp     x25, x26, [x3, #48]
        stp     x27, x28, [x3, #64]
        str     x29, [x2, #CxFp]
        add     x3, x2, #CxV
        add     x3, x3, #128                            ; d8 - d15, the low halves of v8 - v15
        str     d8, [x3]
        str     d9, [x3, #16]
        str     d10, [x3, #32]
        str     d11, [x3, #48]
        str     d12, [x3, #64]
        str     d13, [x3, #80]
        str     d14, [x3, #96]
        str     d15, [x3, #112]
        mov     x3, sp
        str     x3, [x2, #CxSp]                         ; save the stack pointer
        str     x30, [x2, #CxPc]                        ; and the return address

        ldr     x2, [x0, #FbStackBase]                  ; restore the stack base,
        str     x2, [x18, #TeStackBase]
        ldr     x2, [x0, #FbStackLimit]                 ; the stack limit
        str     x2, [x18, #TeStackLimit]
        ldr     x2, [x0, #FbDeallocationStack]          ; and the deallocation stack
        str     x2, [x18, #TeDeallocationStack]
        add     x2, x0, #FbFiberContext
        add     x3, x2, #CxV
        add     x3, x3, #128   
        ldr     d8, [x3]                                ; restore d8 - d15
        ldr     d9, [x3, #16]
        ldr     d10, [x3, #32]
        ldr     d11, [x3, #48]
        ldr     d12, [x3, #64]
        ldr     d13, [x3, #80]
        ldr     d14, [x3, #96]
        ldr     d15, [x3, #112]
        add     x3, x2, #CxX19
        ldp     x19, x20, [x3]                          ; restore x19 - x28
        ldp     x21, x22, [x3, #16]
        ldp     x23, x24, [x3, #32]
        ldp     x25, x26, [x3, #48]
        ldp     x27, x28, [x3, #64]
        ldr     x29, [x2, #CxFp]
        ldr     x3, [x2, #CxSp]                         ; restore the stack pointer
        mov     sp, x3
        ldr     x3, [x2, #CxPc]                         ; and the return address
        str     x0, [x18, #TeFiberData]                 ; set the current fiber
        br      x3

        LEAF_END SwitchToFiber

        END
