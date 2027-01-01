//
// Module Name:
//
//    chkstk.s
//
// Abstract:
//
//    The stack check the compiler calls before it allocates a frame of a
//    page or more.
//

#include "ksriscv64.h"
#include "kxriscv64.h"

//
// __chkstk
//
//    t1 - Supplies the size of the frame in bytes. The caller subtracts it
//         from sp itself.
//    t0 - Supplies the return address.
//
// Only t2 and t3 are changed. In user mode the pages of the stack between
// its lowest page that is there and the new stack pointer are touched in
// order, each of which the guard page makes the next page of the stack. The
// stack of the kernel is all there.
//

        T0_LEAF_ENTRY __chkstk

#if !defined(NTOS_KERNEL_RUNTIME) && !defined(BLDR_KERNEL_RUNTIME)

        sub     t2, sp, t1                      // new stack pointer
        bgeu    sp, t2, 10f
        li      t2, 0                           // zero when it wraps
10:     ld      t3, TeStackLimit(tp)            // lowest page of the stack that is there
        bgeu    t2, t3, 30f                     // the frame is within the stack
        srli    t2, t2, 12                      // page of the new stack pointer
        slli    t2, t2, 12
20:     addi    t3, t3, -2048                   // next page down, in two steps
        addi    t3, t3, -2048
        lb      zero, 0(t3)                     // touch it
        bltu    t2, t3, 20b
30:
#endif

        jr      t0
        T0_LEAF_END __chkstk
