//++
//
// Module Name:
//
//    olecall_.s
//
// Abstract:
//
//    _AfxDispatchCall of the MFC library on RISC-V 64, by which CCmdTarget::CallMemberFunc calls a
//    member function of an automation object with the arguments it has laid out (oledisp1.cpp:
//    PushStackArgs, dispimpl.h). Each processor has its own.
//
//      DWORD_PTR AFXAPI _AfxDispatchCall(AFX_PMSG pfn, void* pArgs, UINT nSizeArgs)
//
//      a0  the function
//      a1  its arguments: the first 64 bytes are a0-a7, the rest goes on the stack; after them, at
//          pArgs + nSizeArgs, 64 bytes that are fa0-fa7
//      a2  the size of the arguments, 64 at least, a multiple of 8
//
//    The result is the function's own, in a0 or fa0.
//
//--

#include "kxriscv64.h"

        .text

        NESTED_ENTRY _AfxDispatchCall

        PROLOG_STACK_ALLOC 16
        PROLOG_SAVE_REG s0, 0
        PROLOG_SAVE_REG ra, 8
        PROLOG_SET_FP
        END_PROLOG

        mv      t1, a0                          // the function
        mv      t0, a1                          // the arguments
        slli    a2, a2, 32                      // their size, zero extended
        srli    a2, a2, 32
        add     t2, a1, a2                      // their end: the floating point registers
        fld     fa0, 0(t2)
        fld     fa1, 8(t2)
        fld     fa2, 16(t2)
        fld     fa3, 24(t2)
        fld     fa4, 32(t2)
        fld     fa5, 40(t2)
        fld     fa6, 48(t2)
        fld     fa7, 56(t2)
        addi    t3, a2, -64                     // the bytes that go on the stack
        blez    t3, 2f
        addi    t4, t3, 15                      // the stack stays aligned on 16
        andi    t4, t4, -16
        sub     sp, sp, t4
        mv      t4, sp
        addi    t5, t0, 64
1:      ld      t6, 0(t5)
        sd      t6, 0(t4)
        addi    t5, t5, 8
        addi    t4, t4, 8
        addi    t3, t3, -8
        bgtz    t3, 1b
2:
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

        NESTED_END _AfxDispatchCall
