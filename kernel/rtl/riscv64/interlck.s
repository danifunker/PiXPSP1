//++
//
// Module Name:
//
//    interlck.s
//
// Abstract:
//
//    The interlocked operations as functions, which the kernel exports: for
//    pointers to them, and for code whose compiler does not have them inline.
//    Each is a full barrier, and is named as the compiler names its own.
//
//    N.B. An atomic instruction with both the acquire and the release bit
//         keeps the order of what is before and after it. A comparison that
//         fails has no store, so that one has fences instead.
//
//--

#include "kxriscv64.h"

//
// The value before the operation is returned.
//

        .macro  INTERLOCKED Name, Instruction
        LEAF_ENTRY \Name
        \Instruction a0, a1, (a0)
        ret
        LEAF_END \Name
        .endm

        INTERLOCKED _InterlockedExchange, amoswap.w.aqrl
        INTERLOCKED _InterlockedExchange64, amoswap.d.aqrl
        INTERLOCKED _InterlockedExchangeAdd, amoadd.w.aqrl
        INTERLOCKED _InterlockedExchangeAdd64, amoadd.d.aqrl
        INTERLOCKED _InterlockedAnd, amoand.w.aqrl
        INTERLOCKED _InterlockedAnd64, amoand.d.aqrl
        INTERLOCKED _InterlockedOr, amoor.w.aqrl
        INTERLOCKED _InterlockedOr64, amoor.d.aqrl
        INTERLOCKED _InterlockedXor, amoxor.w.aqrl
        INTERLOCKED _InterlockedXor64, amoxor.d.aqrl
        INTERLOCKED _InterlockedExchangePointer, amoswap.d.aqrl

//
// The value after the operation is returned.
//

        .macro  INTERLOCKED_STEP Name, Width, Add, Step
        LEAF_ENTRY \Name
        li      t0, \Step
        amoadd.\Width\().aqrl a0, t0, (a0)
        \Add    a0, a0, \Step
        ret
        LEAF_END \Name
        .endm

        INTERLOCKED_STEP _InterlockedIncrement, w, addiw, 1
        INTERLOCKED_STEP _InterlockedDecrement, w, addiw, -1
        INTERLOCKED_STEP _InterlockedIncrement64, d, addi, 1
        INTERLOCKED_STEP _InterlockedDecrement64, d, addi, -1

//
// (Destination, Exchange, Comparand): the value before is returned.
//

        .macro  INTERLOCKED_COMPARE Name, Width
        LEAF_ENTRY \Name
        .ifc    \Width,w
        sext.w  a2, a2                          // as the load extends it
        .endif
        fence   rw, rw
1:      lr.\Width    t0, (a0)
        bne     t0, a2, 2f
        sc.\Width    t1, a1, (a0)
        bnez    t1, 1b
2:      fence   rw, rw
        mv      a0, t0
        ret
        LEAF_END \Name
        .endm

        INTERLOCKED_COMPARE _InterlockedCompareExchange, w
        INTERLOCKED_COMPARE _InterlockedCompareExchange64, d
        INTERLOCKED_COMPARE _InterlockedCompareExchangePointer, d

//
// USHORT ExQueryDepthSList (IN PSLIST_HEADER SListHead);
//
//    The depth is the low 16 bits of the header (slist.s).
//

        LEAF_ENTRY ExQueryDepthSList
        lhu     a0, (a0)
        ret
        LEAF_END ExQueryDepthSList
