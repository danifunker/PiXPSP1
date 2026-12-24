;
; __chkstk: the compiler calls it in the prologue of a function whose frame is a page or more,
; before it moves the stack pointer down: the stack grows a page at a time, each time its guard
; page is touched, so every page of the new frame is touched here, from the top down.
;
; The compiler's convention: x15 is the size of the frame in units of 16 bytes; only x16 and x17
; may be changed.
;
#include "ksarm64.h"

        TEXTAREA

        LEAF_ENTRY __chkstk
        lsl     x16, x15, #4
        mov     x17, sp
1       subs    x16, x16, #1, lsl #12
        blo     %F2
        sub     x17, x17, #1, lsl #12
        ldr     xzr, [x17]
        b       %B1
2       add     x16, x16, #1, lsl #12
        sub     x17, x17, x16
        ldr     xzr, [x17]
        ret
        LEAF_END __chkstk

        END
