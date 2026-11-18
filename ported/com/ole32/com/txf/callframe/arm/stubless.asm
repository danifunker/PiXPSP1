;++
;
; Module Name:
;
;    stubless.asm
;
; Abstract:
;
;    Invoke for ARM, of the call frames of the COM interceptors (callframe.cpp, invoke.h): call a
;    function with an argument list of 32-bit words, as amd64\stubless.asm does with quadwords.
;    The first four words go in r0 to r3, the rest on the stack, which stays aligned on 8 bytes.
;    The argument list is the one the interceptor walked: words in the order of the arguments,
;    so a function that takes a floating point value in a VFP register, or a 64-bit value the
;    procedure call standard aligns on an even register, is not called right (the frames are
;    laid out by the offsets MIDL gives for the stack, which the port has only for 32-bit words).
;
;    REGISTER_TYPE Invoke(MANAGER_FUNCTION pFunction, REGISTER_TYPE *pArgumentList, ULONG cArguments)
;
;--

#include "ksarm.h"
#include "kxarm.h"

        TEXTAREA

        NESTED_ENTRY Invoke

        PROLOG_PUSH {r4-r7, r11, lr}
        PROLOG_STACK_SAVE r7

        mov     r4, r0                  ; the function
        mov     r5, r1                  ; the argument list
        mov     r6, r2                  ; its number of words
        subs    r3, r2, #4              ; the number of stack words
        ble     %F20                    ; if none
        lsl     r12, r3, #2             ; their space, 8-byte aligned
        add     r12, r12, #7
        bic     r12, r12, #7
        sub     sp, sp, r12
        add     r0, r5, #16             ; copy them
        mov     r1, sp
10      ldr     r12, [r0], #4
        str     r12, [r1], #4
        subs    r3, r3, #1
        bne     %B10
20      cmp     r6, #4                  ; the register words
        it      hs
        ldrhs   r3, [r5, #12]
        cmp     r6, #3
        it      hs
        ldrhs   r2, [r5, #8]
        cmp     r6, #2
        it      hs
        ldrhs   r1, [r5, #4]
        cmp     r6, #1
        it      hs
        ldrhs   r0, [r5]
        blx     r4                      ; call the function

        EPILOG_STACK_RESTORE r7
        EPILOG_POP {r4-r7, r11, pc}

        NESTED_END Invoke

        END
