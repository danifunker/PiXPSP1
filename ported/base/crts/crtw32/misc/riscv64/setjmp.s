//++
//
// Module Name:
//
//    setjmp.s
//
// Abstract:
//
//    int _setjmp(jmp_buf): the set jump that a long jump returns to directly,
//    with no unwind of the frames between. The frame of the buffer is zero,
//    which is how longjmp tells.
//
//--

#include "kxriscv64.h"
#include "jmpbuf.h"

        LEAF_ENTRY _setjmp

        sd      zero, JbFrame(a0)
        SAVE_JUMP_REGISTERS
        li      a0, 0
        ret

        LEAF_END _setjmp
