;
; The helpers the compiler calls on ARM64 to put the stack cookie of /GS in a frame and to take it
; out and check it (in place of code in every prologue and epilogue). What they do is the
; compiler's convention:
;
;   __security_push_cookie  makes room for two words on the stack and stores in the upper one the
;                           stack pointer minus the cookie; only x17 is changed.
;   __security_pop_cookie   reads that word back; the stack pointer minus it must be the cookie.
;                           Then it frees the words and returns; x16 and x17 are changed. If not,
;                           __security_check_cookie is called with what was found (x0), and does
;                           not return for a wrong cookie.
;
; And the interlocked functions for the places that call them as functions (the compiler makes
; them in line where it knows them; objects compiled without intrinsic functions, as those of
; the C++ standard library can be, call these).
;
#include "ksarm64.h"

        IMPORT  __security_cookie
        IMPORT  __security_check_cookie

        TEXTAREA

        NESTED_ENTRY __security_push_cookie
        PROLOG_STACK_ALLOC 16
        adrp    x17, __security_cookie
        ldr     x17, [x17, __security_cookie]
        sub     x17, sp, x17
        str     x17, [sp, #8]
        ret
        NESTED_END __security_push_cookie

        NESTED_ENTRY __security_pop_cookie
        adrp    x17, __security_cookie
        ldr     x16, [sp, #8]
        ldr     x17, [x17, __security_cookie]
        sub     x16, sp, x16
        cmp     x16, x17
        bne     %F1
        EPILOG_STACK_FREE 16
        EPILOG_RETURN
1       mov     x0, x16
        b       xp_gs_pop_failure
        NESTED_END __security_pop_cookie

        NESTED_ENTRY xp_gs_pop_failure
        PROLOG_SAVE_REG_PAIR fp, lr, #-16!
        bl      __security_check_cookie
        EPILOG_RESTORE_REG_PAIR fp, lr, #16!
        EPILOG_RETURN
        NESTED_END xp_gs_pop_failure

        LEAF_ENTRY _InterlockedIncrement
1       ldaxr   w1, [x0]
        add     w1, w1, #1
        stlxr   w2, w1, [x0]
        cbnz    w2, %B1
        dmb     ish
        mov     w0, w1
        ret
        LEAF_END _InterlockedIncrement

        LEAF_ENTRY _InterlockedDecrement
1       ldaxr   w1, [x0]
        sub     w1, w1, #1
        stlxr   w2, w1, [x0]
        cbnz    w2, %B1
        dmb     ish
        mov     w0, w1
        ret
        LEAF_END _InterlockedDecrement

        LEAF_ENTRY _InterlockedIncrement_nf
1       ldxr    w1, [x0]
        add     w1, w1, #1
        stxr    w2, w1, [x0]
        cbnz    w2, %B1
        mov     w0, w1
        ret
        LEAF_END _InterlockedIncrement_nf

        LEAF_ENTRY _InterlockedDecrement_nf
1       ldxr    w1, [x0]
        sub     w1, w1, #1
        stxr    w2, w1, [x0]
        cbnz    w2, %B1
        mov     w0, w1
        ret
        LEAF_END _InterlockedDecrement_nf

        END
