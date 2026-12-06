;++
;
; Module Name:
;
;    chkstk.asm
;
; Abstract:
;
;    This module implements the stack probe the compiler calls from the
;    prologue of a function whose frame is a page or more (the ARM64 analog
;    of rtl\amd64\chkstk.asm).
;
;--

#include "ksarm64.h"
#include "kxarm64.h"

        TEXTAREA

;++
;
; __chkstk
;
; Routine Description:
;
;    The compiler calls this function with the size of the frame it is about
;    to allocate, in units of 16 bytes, in x15, and subtracts that from the
;    stack pointer itself after the return. In user mode the pages of the
;    stack below the stack limit of the thread are touched one after the
;    other down to the new stack pointer, so that each guard page is met in
;    its turn; the stack of a thread in the kernel is all there.
;
;    N.B. All registers but x16 and x17 are preserved, x15 too.
;
; Arguments:
;
;    x15 - Supplies the size of the allocation divided by 16.
;
; Return Value:
;
;    None.
;
;--

        LEAF_ENTRY __chkstk

#if !defined(NTOS_KERNEL_RUNTIME) && !defined(BLDR_KERNEL_RUNTIME)

        mov     x17, sp
        subs    x17, x17, x15, lsl #4           ; new stack pointer
        csel    x17, xzr, x17, lo               ; zero when it wraps
        ldr     x16, [x18, #TeStackLimit]       ; lowest page of the stack that is there
        cmp     x17, x16
        bhs     ChkstkDone                      ; the frame is within the stack
        lsr     x17, x17, #12                   ; page of the new stack pointer (PAGE_SIZE)
        lsl     x17, x17, #12
ChkstkNext
        sub     x16, x16, #1, lsl #12           ; next page down (PAGE_SIZE)
        ldrb    wzr, [x16]                      ; touch it
        cmp     x16, x17
        bhi     ChkstkNext
ChkstkDone

#endif

        ret
        LEAF_END __chkstk

        END
