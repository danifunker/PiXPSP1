//++
//
// Module Name:
//
//    thunks.s
//
// Abstract:
//
//    The tearoff thunks of Trident on RISC-V 64 (tearoff.cxx), as arm64\thunks.asm: method N of a
//    torn-off interface is a call of TearoffThunkN with the TEAROFF_THUNK as "this" (a0). The thunk
//    records N in it, puts the object it delegates to in a0 and jumps to entry N of that object's
//    functions. All other arguments and ra stay as the caller left them. Methods 3 to 15 take the
//    second object when bit N of dwMask is set.
//
//    _GetTearoff gives the callee the thunk: it is kept in NtTib.ArbitraryUserPointer of the thread
//    (tp is the TEB in user mode), valid until the next tearoff call of the thread.
//
//--

#include "kxriscv64.h"

        .equ    ThunkObject1, 24                // TEAROFF_THUNK of 64 bits
        .equ    ThunkFunctions1, 32
        .equ    ThunkObject2, 40
        .equ    ThunkFunctions2, 48
        .equ    ThunkMask, 56
        .equ    ThunkN, 60
        .equ    TebArbitraryUserPointer, 0x28

        .text

        LEAF_ENTRY _GetTearoff
        ld      a0, TebArbitraryUserPointer(tp)
        ret
        LEAF_END _GetTearoff

        .macro  TEAROFF Number
        LEAF_ENTRY TearoffThunk\Number
        sd      a0, TebArbitraryUserPointer(tp)
        li      t1, \Number
        sw      t1, ThunkN(a0)
        .if     \Number < 16
        lw      t1, ThunkMask(a0)
        srliw   t1, t1, \Number
        andi    t1, t1, 1
        beqz    t1, 1f
        ld      t1, ThunkFunctions2(a0)
        ld      a0, ThunkObject2(a0)
        ld      t1, \Number * 8(t1)
        jr      t1
1:
        .endif
        ld      t1, ThunkFunctions1(a0)
        ld      a0, ThunkObject1(a0)
        ld      t1, \Number * 8(t1)
        jr      t1
        LEAF_END TearoffThunk\Number
        .endm

        .set    Method, 3
        .rept   197
        TEAROFF %Method
        .set    Method, Method + 1
        .endr
