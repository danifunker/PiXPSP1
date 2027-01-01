//
// The assembler parts of the test: a caller whose registers are known, and an interrupt entry that captures
// the whole state of the interrupted code.
//
#include "ksriscv64.h"
#include "kxriscv64.h"

//
// VOID Root (PVOID Routine, ULONG Argument)
//
// Calls the routine with a pattern in every register a function preserves: s(n) = 0x5a0000 + n, fs(n) the
// bits 0xfa0000 + n. RootReturn is where the routine returns to, and RootSp is its stack pointer there.
// The patterns are checked after the call too (RootBad).
//
#define FRAME 224
        .data
        .globl  RootSp
        .globl  RootBad
        .p2align 3
RootSp: .quad   0
RootBad: .quad  0
        NESTED_ENTRY Root
        PROLOG_STACK_ALLOC FRAME
        PROLOG_SAVE_REG ra, 0
        PROLOG_SAVE_REG fp, 8
        PROLOG_SAVE_REG s1, 16
        PROLOG_SAVE_REG s2, 24
        PROLOG_SAVE_REG s3, 32
        PROLOG_SAVE_REG s4, 40
        PROLOG_SAVE_REG s5, 48
        PROLOG_SAVE_REG s6, 56
        PROLOG_SAVE_REG s7, 64
        PROLOG_SAVE_REG s8, 72
        PROLOG_SAVE_REG s9, 80
        PROLOG_SAVE_REG s10, 88
        PROLOG_SAVE_REG s11, 96
        PROLOG_SAVE_FREG fs0, 104
        PROLOG_SAVE_FREG fs1, 112
        PROLOG_SAVE_FREG fs2, 120
        PROLOG_SAVE_FREG fs3, 128
        PROLOG_SAVE_FREG fs4, 136
        PROLOG_SAVE_FREG fs5, 144
        PROLOG_SAVE_FREG fs6, 152
        PROLOG_SAVE_FREG fs7, 160
        PROLOG_SAVE_FREG fs8, 168
        PROLOG_SAVE_FREG fs9, 176
        PROLOG_SAVE_FREG fs10, 184
        PROLOG_SAVE_FREG fs11, 192
        END_PROLOG
        mv      t2, a0
        mv      a0, a1
        lla     t0, RootSp
        sd      sp, 0(t0)
        .irp    n,0,1,2,3,4,5,6,7,8,9,10,11
        li      s\n, 0x5a0000+\n
        li      t0, 0xfa0000+\n
        fmv.d.x fs\n, t0
        .endr
        jalr    t2
        ALTERNATE_ENTRY RootReturn
        li      t2, 0
        .irp    n,0,1,2,3,4,5,6,7,8,9,10,11
        li      t0, 0x5a0000+\n
        xor     t0, t0, s\n
        or      t2, t2, t0
        li      t0, 0xfa0000+\n
        fmv.x.d t1, fs\n
#if defined(__riscv_float_abi_double)
        xor     t0, t0, t1
        or      t2, t2, t0
#endif
        .endr
        lla     t0, RootSp
        ld      t1, 0(t0)
        xor     t1, t1, sp
        or      t2, t2, t1
        ld      t1, 8(t0)
        or      t2, t2, t1
        sd      t2, 8(t0)
        START_EPILOG
        EPILOG_RESTORE_REG ra, 0
        EPILOG_RESTORE_REG fp, 8
        EPILOG_RESTORE_REG s1, 16
        EPILOG_RESTORE_REG s2, 24
        EPILOG_RESTORE_REG s3, 32
        EPILOG_RESTORE_REG s4, 40
        EPILOG_RESTORE_REG s5, 48
        EPILOG_RESTORE_REG s6, 56
        EPILOG_RESTORE_REG s7, 64
        EPILOG_RESTORE_REG s8, 72
        EPILOG_RESTORE_REG s9, 80
        EPILOG_RESTORE_REG s10, 88
        EPILOG_RESTORE_REG s11, 96
        EPILOG_RESTORE_FREG fs0, 104
        EPILOG_RESTORE_FREG fs1, 112
        EPILOG_RESTORE_FREG fs2, 120
        EPILOG_RESTORE_FREG fs3, 128
        EPILOG_RESTORE_FREG fs4, 136
        EPILOG_RESTORE_FREG fs5, 144
        EPILOG_RESTORE_FREG fs6, 152
        EPILOG_RESTORE_FREG fs7, 160
        EPILOG_RESTORE_FREG fs8, 168
        EPILOG_RESTORE_FREG fs9, 176
        EPILOG_RESTORE_FREG fs10, 184
        EPILOG_RESTORE_FREG fs11, 192
        EPILOG_STACK_FREE FRAME
        EPILOG_RETURN
        NESTED_END Root

//
// The interrupt and exception entry (stvec): sscratch is the end of a stack of its own, whose top is the
// context record. TrapHandler(Context, scause, stval) may change the context, which is then resumed.
//
        .text
        .p2align 2
        .globl  TrapEntry
TrapEntry:
        csrrw   sp, sscratch, sp
        addi    sp, sp, -((ContextFrameLength+15)&~15)
        sd      a0, CxA0(sp)
        sd      ra, CxRa(sp)
        sd      gp, CxGp(sp)
        sd      tp, CxTp(sp)
        sd      t0, CxT0(sp)
        sd      t1, CxT1(sp)
        sd      t2, CxT2(sp)
        sd      s0, CxFp(sp)
        sd      s1, CxS1(sp)
        .irp    n,1,2,3,4,5,6,7
        sd      a\n, CxA0+8*\n(sp)
        .endr
        .irp    n,2,3,4,5,6,7,8,9,10,11
        sd      s\n, CxS2+8*(\n-2)(sp)
        .endr
        .irp    n,3,4,5,6
        sd      t\n, CxT3+8*(\n-3)(sp)
        .endr
        .irp    n,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
        fsd     f\n, CxF+8*\n(sp)
        .endr
        csrr    t0, sscratch
        sd      t0, CxSp(sp)
        csrr    t0, sepc
        sd      t0, CxPc(sp)
        frcsr   t0
        sw      t0, CxFcsr(sp)
        li      t0, CONTEXT_FULL
        sw      t0, CxContextFlags(sp)
        mv      s1, sp
        mv      a0, sp
        csrr    a1, scause
        csrr    a2, stval
        call    TrapHandler
        mv      sp, s1
        ld      t0, CxPc(sp)
        csrw    sepc, t0
        ld      t0, CxSp(sp)
        csrw    sscratch, t0
        lw      t0, CxFcsr(sp)
        fscsr   t0
        .irp    n,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
        fld     f\n, CxF+8*\n(sp)
        .endr
        ld      ra, CxRa(sp)
        ld      t0, CxT0(sp)
        ld      t1, CxT1(sp)
        ld      t2, CxT2(sp)
        ld      s0, CxFp(sp)
        ld      s1, CxS1(sp)
        .irp    n,0,1,2,3,4,5,6,7
        ld      a\n, CxA0+8*\n(sp)
        .endr
        .irp    n,2,3,4,5,6,7,8,9,10,11
        ld      s\n, CxS2+8*(\n-2)(sp)
        .endr
        .irp    n,3,4,5,6
        ld      t\n, CxT3+8*(\n-3)(sp)
        .endr
        addi    sp, sp, ((ContextFrameLength+15)&~15)
        csrrw   sp, sscratch, sp
        sret

//
// Where a fault continues (TrapHandler): sp is a context record with the state at the fault.
//
        NESTED_ENTRY FaultContinue
        PROLOG_CONTEXT
        END_PROLOG
        mv      a0, sp
        call    FaultDispatch
        ebreak
        NESTED_END FaultContinue
