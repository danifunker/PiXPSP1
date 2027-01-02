// thunks.s: call_method, call_float_method and call_double_method for RISC-V 64, by which DispCallFunc of Wine's
// oleaut32 (dlls/oleaut32/typelib.c) calls a method with the arguments it has laid out. Wine has none for this
// processor; build/make-winelib.sh assembles this in place of thunks.c.
//
//   DWORD_PTR call_method(void *func, int nb_stk_args, const DWORD_PTR *stk_args, const DWORD_PTR *reg_args)
//
//   a0  the function
//   a1  the number of doublewords of arguments that go on the stack
//   a2  those doublewords
//   a3  the arguments in registers: fa0-fa7, then a0-a7
//
// The result is the function's own, in a0 (and a1, call_pair_method) or fa0: one code under the names of the
// types of the result.

#include "kxriscv64.h"

        .text

        NESTED_ENTRY call_method

        PROLOG_STACK_ALLOC 16
        PROLOG_SAVE_REG s0, 0
        PROLOG_SAVE_REG ra, 8
        PROLOG_SET_FP
        END_PROLOG

        mv      t1, a0                          // the function
        mv      t0, a3                          // the register arguments
        sext.w  a1, a1
        addi    t2, a1, 1                       // the stack stays aligned on 16
        andi    t2, t2, -2
        slli    t2, t2, 3
        sub     sp, sp, t2
        mv      t3, sp
        beqz    a1, 2f
1:      ld      t4, 0(a2)
        sd      t4, 0(t3)
        addi    a2, a2, 8
        addi    t3, t3, 8
        addi    a1, a1, -1
        bnez    a1, 1b
2:
        fld     fa0, 0(t0)
        fld     fa1, 8(t0)
        fld     fa2, 16(t0)
        fld     fa3, 24(t0)
        fld     fa4, 32(t0)
        fld     fa5, 40(t0)
        fld     fa6, 48(t0)
        fld     fa7, 56(t0)
        ld      a0, 64(t0)
        ld      a1, 72(t0)
        ld      a2, 80(t0)
        ld      a3, 88(t0)
        ld      a4, 96(t0)
        ld      a5, 104(t0)
        ld      a6, 112(t0)
        ld      a7, 120(t0)
        jalr    t1

        START_EPILOG
        EPILOG_RESTORE_SP
        EPILOG_RESTORE_REG ra, 8
        EPILOG_RESTORE_REG s0, 0
        EPILOG_STACK_FREE 16
        EPILOG_RETURN

        NESTED_END call_method

        LEAF_ENTRY call_float_method
        j       call_method
        LEAF_END call_float_method

        LEAF_ENTRY call_double_method
        j       call_method
        LEAF_END call_double_method

        LEAF_ENTRY call_pair_method
        j       call_method
        LEAF_END call_pair_method
