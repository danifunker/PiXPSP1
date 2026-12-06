;++
;
; Module Name:
;
;    setjmp.asm
;
; Abstract:
;
;    int _setjmp(jmp_buf): the set jump that a long jump returns to directly,
;    with no unwind of the frames between (misc\amd64\setjmp.asm for ARM64).
;    The frame of the buffer is zero, which is how longjmp tells.
;
;--

#include "kxarm64.h"
#include "jmpbuf.h"

        TEXTAREA

        LEAF_ENTRY _setjmp
        str     xzr, [x0, #JbFrame]             ; no frame: an unsafe long jump
        SAVE_JUMP_REGISTERS
        mov     w0, #0
        ret
        LEAF_END _setjmp

        END
