;++
;
; Module Name:
;
;    chkstk.asm
;
; Abstract:
;
;    The stack probe of the C run-time on ARM64, for a function whose frame
;    is larger than a page: the same routine as the run-time library's
;    (ntos\rtl\arm64\chkstk.asm), for user mode.
;
;    x15 has the size of the frame in units of sixteen bytes. The pages
;    between the stack limit of the thread and the new stack pointer are
;    touched from the top down, so that each guard page is met in turn.
;    x16 and x17 are used; x15 is kept.
;
;--

#include "ksarm64.h"
#include "kxarm64.h"

        TEXTAREA

        LEAF_ENTRY __chkstk
        mov     x17, sp
        subs    x17, x17, x15, lsl #4           ; new stack pointer
        csel    x17, xzr, x17, lo               ; zero when it wraps
        ldr     x16, [x18, #TeStackLimit]       ; lowest page of the stack that is there
        cmp     x17, x16
        bhs     ChkstkDone                      ; the frame is within the stack
        lsr     x17, x17, #12                   ; page of the new stack pointer
        lsl     x17, x17, #12
ChkstkNext
        sub     x16, x16, #1, lsl #12           ; next page down
        ldrb    wzr, [x16]                      ; touch it
        cmp     x16, x17
        bhi     ChkstkNext
ChkstkDone
        ret
        LEAF_END __chkstk

        END
