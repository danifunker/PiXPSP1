;++
;
; Module Name:
;
;    setjmpex.asm
;
; Abstract:
;
;    int _setjmpex(jmp_buf, frame): the set jump that a long jump unwinds to,
;    running the termination handlers of the frames between
;    (misc\amd64\setjmpex.asm for ARM64). The frame is the second argument,
;    which the compiler adds to the call.
;
;--

#include "kxarm64.h"
#include "jmpbuf.h"

        TEXTAREA

        LEAF_ENTRY _setjmpex
        str     x1, [x0, #JbFrame]              ; the frame to unwind to
        SAVE_JUMP_REGISTERS
        mov     w0, #0
        ret
        LEAF_END _setjmpex

        END
