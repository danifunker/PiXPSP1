//++
//
// Module Name:
//
//    thunk.s
//
// Abstract:
//
//    Win32 thunks of RISC-V 64 (base\win32\client\arm64\thunk.asm), the Win32
//    functions that must be written in assembler. The TEB is in tp.
//
//--

#include "ksriscv64.h"
#include "kxriscv64.h"

        .text

//++
//
// VOID
// BaseSwitchStackThenTerminate (
//     IN PVOID StackLimit,
//     IN PVOID NewStack,
//     IN DWORD ExitCode
//     )
//
//    Deletes the stack of a thread that terminates: switches to the stack in
//    the TEB of the thread and terminates in BaseFreeStackAndTerminate.
//
//--

        LEAF_ENTRY BaseSwitchStackThenTerminate

        mv      sp, a1
        mv      a1, a2
        tail    BaseFreeStackAndTerminate

        LEAF_END BaseSwitchStackThenTerminate

//++
//
// VOID
// SwitchToFiber (
//    IN PFIBER Fiber
//    )
//
//    Saves the state of the current fiber and switches to the specified one:
//    the stack limit, the registers a function preserves (s0 - s11, fs0 -
//    fs11), the stack pointer and the return address are saved in the current
//    fiber, and the stack base, stack limit and deallocation stack of the new
//    one are set in the TEB before its state is restored. A new fiber continues
//    in BaseFiberStart (BaseInitializeContext). The address to continue at is
//    kept as Pc, which is where a new fiber has it.
//
//--

        LEAF_ENTRY SwitchToFiber

        ld      a1, TeFiberData(tp)             // the current fiber
        ld      t0, TeStackLimit(tp)
        sd      t0, FbStackLimit(a1)
        addi    a1, a1, FbFiberContext
        sd      sp, CxSp(a1)
        sd      fp, CxFp(a1)
        sd      s1, CxS1(a1)
        sd      s2, CxS2 + 0(a1)
        sd      s3, CxS2 + 8(a1)
        sd      s4, CxS2 + 16(a1)
        sd      s5, CxS2 + 24(a1)
        sd      s6, CxS2 + 32(a1)
        sd      s7, CxS2 + 40(a1)
        sd      s8, CxS2 + 48(a1)
        sd      s9, CxS2 + 56(a1)
        sd      s10, CxS2 + 64(a1)
        sd      s11, CxS2 + 72(a1)
        fsd     fs0, CxF + 64(a1)
        fsd     fs1, CxF + 72(a1)
        fsd     fs2, CxF + 144(a1)
        fsd     fs3, CxF + 152(a1)
        fsd     fs4, CxF + 160(a1)
        fsd     fs5, CxF + 168(a1)
        fsd     fs6, CxF + 176(a1)
        fsd     fs7, CxF + 184(a1)
        fsd     fs8, CxF + 192(a1)
        fsd     fs9, CxF + 200(a1)
        fsd     fs10, CxF + 208(a1)
        fsd     fs11, CxF + 216(a1)
        sd      ra, CxPc(a1)

        ld      t0, FbStackBase(a0)
        sd      t0, TeStackBase(tp)
        ld      t0, FbStackLimit(a0)
        sd      t0, TeStackLimit(tp)
        ld      t0, FbDeallocationStack(a0)
        li      t1, TeDeallocationStack         // (beyond the offsets of an instruction)
        add     t1, t1, tp
        sd      t0, 0(t1)
        sd      a0, TeFiberData(tp)             // it is the current fiber now
        addi    a1, a0, FbFiberContext
        ld      sp, CxSp(a1)
        ld      fp, CxFp(a1)
        ld      s1, CxS1(a1)
        ld      s2, CxS2 + 0(a1)
        ld      s3, CxS2 + 8(a1)
        ld      s4, CxS2 + 16(a1)
        ld      s5, CxS2 + 24(a1)
        ld      s6, CxS2 + 32(a1)
        ld      s7, CxS2 + 40(a1)
        ld      s8, CxS2 + 48(a1)
        ld      s9, CxS2 + 56(a1)
        ld      s10, CxS2 + 64(a1)
        ld      s11, CxS2 + 72(a1)
        fld     fs0, CxF + 64(a1)
        fld     fs1, CxF + 72(a1)
        fld     fs2, CxF + 144(a1)
        fld     fs3, CxF + 152(a1)
        fld     fs4, CxF + 160(a1)
        fld     fs5, CxF + 168(a1)
        fld     fs6, CxF + 176(a1)
        fld     fs7, CxF + 184(a1)
        fld     fs8, CxF + 192(a1)
        fld     fs9, CxF + 200(a1)
        fld     fs10, CxF + 208(a1)
        fld     fs11, CxF + 216(a1)
        ld      t0, CxPc(a1)
        mv      ra, t0
        jr      t0

        LEAF_END SwitchToFiber
