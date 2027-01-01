//++
//
// Module Name:
//
//    setjmpex.s
//
// Abstract:
//
//    int _setjmpex(jmp_buf, frame): the set jump that a long jump unwinds to,
//    running the termination handlers of the frames between. The frame is the
//    second argument, which the compiler adds to the call.
//
//--

#include "kxriscv64.h"
#include "jmpbuf.h"

        LEAF_ENTRY _setjmpex

        sd      a1, JbFrame(a0)
        SAVE_JUMP_REGISTERS
        li      a0, 0
        ret

        LEAF_END _setjmpex
