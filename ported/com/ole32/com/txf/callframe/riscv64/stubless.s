//++
//
// Module Name:
//
//    stubless.s
//
// Abstract:
//
//    Invoke of the call frames of the COM interceptors (callframe.cpp, invoke.h) on RISC-V 64: calls
//    a function with a list of quadwords, the first eight in a0 - a7 and the rest on the stack.
//
//      REGISTER_TYPE Invoke(MANAGER_FUNCTION pFunction, REGISTER_TYPE *pArgumentList, ULONG cArguments)
//
//    A function that takes a floating point value in fa0 - fa7 is not called right, as on ARM64 with
//    d0 - d7 (GAPS.md).
//
//--

#include "kxriscv64.h"

        .text

        NESTED_ENTRY Invoke

        PROLOG_STACK_ALLOC 16
        PROLOG_SAVE_REG s0, 0
        PROLOG_SAVE_REG ra, 8
        PROLOG_SET_FP
        END_PROLOG

        mv      t1, a0                          // the function
        slli    a2, a2, 32                      // the number of quadwords, zero extended
        srli    a2, a2, 32
        addi    t2, a2, 1                       // the whole list on the stack, in room for eight
        andi    t2, t2, -2                      // at least and for an even number
        li      t3, 8
        bgeu    t2, t3, 1f
        mv      t2, t3
1:      slli    t2, t2, 3
        sub     sp, sp, t2
        mv      t3, sp
        beqz    a2, 3f
2:      ld      t4, 0(a1)
        sd      t4, 0(t3)
        addi    a1, a1, 8
        addi    t3, t3, 8
        addi    a2, a2, -1
        bnez    a2, 2b
3:
        ld      a0, 0(sp)
        ld      a1, 8(sp)
        ld      a2, 16(sp)
        ld      a3, 24(sp)
        ld      a4, 32(sp)
        ld      a5, 40(sp)
        ld      a6, 48(sp)
        ld      a7, 56(sp)
        addi    sp, sp, 64                      // what is left are the arguments on the stack
        jalr    t1

        START_EPILOG
        EPILOG_RESTORE_SP
        EPILOG_RESTORE_REG ra, 8
        EPILOG_RESTORE_REG s0, 0
        EPILOG_STACK_FREE 16
        EPILOG_RETURN

        NESTED_END Invoke
