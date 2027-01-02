//++
//
// Module Name:
//
//    jmpuwind.s
//
// Abstract:
//
//    The notifications of a nonlocal goto for the debugger, and the unwind of
//    a jump out of a try block, as arm64\jmpuwind.asm. What calls a filter and a
//    termination handler is not here: both are called as functions on this
//    machine (rtl\riscv64\chandler.c), with the frame as their argument.
//
//--

#include "ksriscv64.h"
#include "kxriscv64.h"

        .data
        .p2align 3
        .globl  _NLG_Destination
_NLG_Destination:
        .quad   0x19930520                      // signature
        .quad   0                               // handler address
        .quad   0                               // code
        .quad   0                               // frame pointer

//
// VOID __jump_unwind (IN PVOID TargetFrame, IN PVOID TargetIp)
//

        LEAF_ENTRY __jump_unwind
        li      a2, 0                           // no exception record
        li      a3, 0                           // no return value
        tail    RtlUnwind                       // unwind to the target
        LEAF_END __jump_unwind

//
// VOID _NLG_Notify (IN PVOID Target, IN PVOID Frame, IN ULONG Code)
//
// N.B. Only t0 is changed.
//

        LEAF_ENTRY _NLG_Notify
        lla     t0, _NLG_Destination
        sd      a0, 8(t0)                       // target address
        sd      a2, 16(t0)                      // code
        sd      a1, 24(t0)                      // frame
        ALTERNATE_ENTRY _NLG_Dispatch
        ret
        LEAF_END _NLG_Notify
