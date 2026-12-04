;++
;
; Module Name:
;
;    interlck.asm
;
; Abstract:
;
;    The interlocked operations of ARM64 as functions.
;
;    Microsoft C for ARM64 of this build (19.44) does not expand its
;    interlocked intrinsics in line: it calls a function of the intrinsic's
;    name, which its own run-time library has. These are those functions for
;    the code of this system, which does not link that library: each is the
;    sequence the compiler used to expand, an exclusive load and store with
;    acquire and release semantics in a loop and a full barrier after it
;    (ARMv8.0: no atomic instructions are assumed).
;
;    The 32-bit ones are also what the kernel exports by the names without
;    the underscore (init\arm64def.src).
;
;--

#include "ksarm64.h"
#include "kxarm64.h"

        TEXTAREA

;
; LONG _InterlockedXxx (IN OUT LONG volatile *Target [, IN LONG Value])
;
; $Reg is w or x: the width of the operand. $Op computes the new value in
; register 10 from the old one in register 8 and the argument in register 1.
; $New is 1 if the function returns the new value, 0 for the old one.
;

        MACRO
        INTERLOCKED_OP $Name, $Reg, $New, $Op, $Arg1, $Arg2, $Arg3

        LEAF_ENTRY $Name
10      ldaxr   $Reg.8, [x0]
        $Op     $Arg1, $Arg2, $Arg3
        stlxr   w9, $Reg.10, [x0]
        cbnz    w9, %B10
        dmb     ish
        IF $New == 1
        mov     $Reg.0, $Reg.10
        ELSE
        mov     $Reg.0, $Reg.8
        ENDIF
        ret
        LEAF_END $Name

        MEND

        INTERLOCKED_OP _InterlockedIncrement, w, 1, add, w10, w8, #1
        INTERLOCKED_OP _InterlockedDecrement, w, 1, sub, w10, w8, #1
        INTERLOCKED_OP _InterlockedExchangeAdd, w, 0, add, w10, w8, w1
        INTERLOCKED_OP _InterlockedAnd, w, 0, and, w10, w8, w1
        INTERLOCKED_OP _InterlockedOr, w, 0, orr, w10, w8, w1
        INTERLOCKED_OP _InterlockedXor, w, 0, eor, w10, w8, w1

        INTERLOCKED_OP _InterlockedIncrement64, x, 1, add, x10, x8, #1
        INTERLOCKED_OP _InterlockedDecrement64, x, 1, sub, x10, x8, #1
        INTERLOCKED_OP _InterlockedExchangeAdd64, x, 0, add, x10, x8, x1
        INTERLOCKED_OP _InterlockedAnd64, x, 0, and, x10, x8, x1
        INTERLOCKED_OP _InterlockedOr64, x, 0, orr, x10, x8, x1
        INTERLOCKED_OP _InterlockedXor64, x, 0, eor, x10, x8, x1

;
; LONG _InterlockedExchange (IN OUT LONG volatile *Target, IN LONG Value)
;
; and of 64 bits, and of a pointer. Returns the old value.
;

        LEAF_ENTRY _InterlockedExchange
10      ldaxr   w8, [x0]
        stlxr   w9, w1, [x0]
        cbnz    w9, %B10
        dmb     ish
        mov     w0, w8
        ret
        LEAF_END _InterlockedExchange

        LEAF_ENTRY _InterlockedExchange64
        ALTERNATE_ENTRY _InterlockedExchangePointer
10      ldaxr   x8, [x0]
        stlxr   w9, x1, [x0]
        cbnz    w9, %B10
        dmb     ish
        mov     x0, x8
        ret
        LEAF_END _InterlockedExchange64

;
; LONG _InterlockedCompareExchange (IN OUT LONG volatile *Destination,
;                                   IN LONG Exchange, IN LONG Comperand)
;
; and of 64 bits, and of a pointer. Returns the old value.
;

        LEAF_ENTRY _InterlockedCompareExchange
10      ldaxr   w8, [x0]
        cmp     w8, w2
        bne     %F20
        stlxr   w9, w1, [x0]
        cbnz    w9, %B10
20      dmb     ish
        mov     w0, w8
        ret
        LEAF_END _InterlockedCompareExchange

        LEAF_ENTRY _InterlockedCompareExchange64
        ALTERNATE_ENTRY _InterlockedCompareExchangePointer
10      ldaxr   x8, [x0]
        cmp     x8, x2
        bne     %F20
        stlxr   w9, x1, [x0]
        cbnz    w9, %B10
20      dmb     ish
        mov     x0, x8
        ret
        LEAF_END _InterlockedCompareExchange64

        END
