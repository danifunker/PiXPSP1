;
; The helpers the compiler calls on ARM to put the stack cookie of /GS in a frame and to take it
; out and check it (in place of code in every prologue and epilogue). What they do is the
; compiler's convention:
;
;   __security_push_cookie  makes room for one word on the stack and stores there the stack
;                           pointer minus the cookie; only r12 is changed.
;   __security_pop_cookie   reads that word back; the stack pointer minus it must be the cookie.
;                           Then it frees the word and returns; r3 and r12 are changed. If not,
;                           __security_check_cookie is called with what was found (r0), on an
;                           aligned stack, and does not return for a wrong cookie.
;
#include "ksarm.h"

        IMPORT  __security_cookie
        IMPORT  __security_check_cookie
        EXPORT  xp_gs_pop_failure

        TEXTAREA

        NESTED_ENTRY __security_push_cookie
        PROLOG_STACK_ALLOC 4
        mov32   r12, __security_cookie
        ldr     r12, [r12]
        sub     r12, sp, r12
        str     r12, [sp]
        EPILOG_RETURN
        NESTED_END __security_push_cookie

        NESTED_ENTRY __security_pop_cookie
        ldr     r3, [sp]
        mov32   r12, __security_cookie
        ldr     r12, [r12]
        sub     r3, sp, r3
        cmp     r3, r12
        bne     %F1
        EPILOG_STACK_FREE 4
        EPILOG_RETURN
1       mov     r0, r3
        b       xp_gs_pop_failure
        NESTED_END __security_pop_cookie

        NESTED_ENTRY xp_gs_pop_failure
        PROLOG_PUSH {r4, lr}
        PROLOG_STACK_SAVE r4
        mov     r12, sp
        bic     r12, r12, #7
        mov     sp, r12
        bl      __security_check_cookie
        EPILOG_STACK_RESTORE r4
        EPILOG_POP {r4, lr}
        EPILOG_RETURN
        NESTED_END xp_gs_pop_failure

        END
