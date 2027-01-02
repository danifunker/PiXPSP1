//++
//
// Module Name:
//
//    stubless.s
//
// Abstract:
//
//    The machine code of the NDR engine on RISC-V 64: the methods of the stubless proxies,
//    ObjectStublessClient3 to ObjectStublessClient1023, and the call of a routine with its arguments
//    in the registers and on the stack. arm64\arm64args.cxx says which argument goes where.
//
//--

#include "kxriscv64.h"

        .text

        .macro  STUBLESS_CLIENT Method
        LEAF_ENTRY ObjectStublessClient\Method
        li      t1, \Method
        j       ObjectStubless
        LEAF_END ObjectStublessClient\Method
        .endm

        .set    Method, 3
        .rept   1021
        STUBLESS_CLIENT %Method
        .set    Method, Method + 1
        .endr

//
// The common code: the argument registers of the caller are saved, and the stubless client is
// called with them, the arguments on the stack of the caller and the number of the method (t1).
//
//      sp + 8    the return address
//      sp + 16   a0 - a7
//      sp + 80   fa0 - fa7
//      sp + 144  the stack of the caller
//

        NESTED_ENTRY ObjectStubless

        PROLOG_STACK_ALLOC 144
        PROLOG_SAVE_REG ra, 8
        END_PROLOG

        sd      a0, 16(sp)
        sd      a1, 24(sp)
        sd      a2, 32(sp)
        sd      a3, 40(sp)
        sd      a4, 48(sp)
        sd      a5, 56(sp)
        sd      a6, 64(sp)
        sd      a7, 72(sp)
        fsd     fa0, 80(sp)
        fsd     fa1, 88(sp)
        fsd     fa2, 96(sp)
        fsd     fa3, 104(sp)
        fsd     fa4, 112(sp)
        fsd     fa5, 120(sp)
        fsd     fa6, 128(sp)
        fsd     fa7, 136(sp)
        addi    a0, sp, 16                      // the general registers
        addi    a1, sp, 80                      // the floating registers
        addi    a2, sp, 144                     // the stack arguments
        mv      a3, t1                          // the method
        call    ObjectStublessClient

        START_EPILOG
        EPILOG_RESTORE_REG ra, 8
        EPILOG_STACK_FREE 144
        EPILOG_RETURN

        NESTED_END ObjectStubless

//
// REGISTER_TYPE NdrpArm64Call(MANAGER_FUNCTION pFunction, REGISTER_TYPE *GeneralRegisters,
//     REGISTER_TYPE *FloatRegisters, REGISTER_TYPE *StackArguments, ULONG cStackArguments)
//
// Calls a function with a0 - a7 and fa0 - fa7 loaded from two arrays of eight and a number of
// quadwords on the stack. Returns what it returns in a0.
//

        NESTED_ENTRY NdrpArm64Call

        PROLOG_STACK_ALLOC 16
        PROLOG_SAVE_REG s0, 0
        PROLOG_SAVE_REG ra, 8
        PROLOG_SET_FP
        END_PROLOG

        mv      t1, a0                          // the function
        mv      t0, a1                          // the general registers
        slli    a4, a4, 32                      // the stack arguments, a multiple of 16 bytes
        srli    a4, a4, 32
        addi    t2, a4, 1
        andi    t2, t2, -2
        slli    t2, t2, 3
        sub     sp, sp, t2
        mv      t3, sp
        beqz    a4, 2f
1:      ld      t4, 0(a3)
        sd      t4, 0(t3)
        addi    a3, a3, 8
        addi    t3, t3, 8
        addi    a4, a4, -1
        bnez    a4, 1b
2:
        fld     fa0, 0(a2)
        fld     fa1, 8(a2)
        fld     fa2, 16(a2)
        fld     fa3, 24(a2)
        fld     fa4, 32(a2)
        fld     fa5, 40(a2)
        fld     fa6, 48(a2)
        fld     fa7, 56(a2)
        ld      a0, 0(t0)
        ld      a1, 8(t0)
        ld      a2, 16(t0)
        ld      a3, 24(t0)
        ld      a4, 32(t0)
        ld      a5, 40(t0)
        ld      a6, 48(t0)
        ld      a7, 56(t0)
        jalr    t1

        START_EPILOG
        EPILOG_RESTORE_SP
        EPILOG_RESTORE_REG ra, 8
        EPILOG_RESTORE_REG s0, 0
        EPILOG_STACK_FREE 16
        EPILOG_RETURN

        NESTED_END NdrpArm64Call
