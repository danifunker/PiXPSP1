;++
;
; Module Name:
;
;    stubless.asm
;
; Abstract:
;
;    Invoke for ARM64, of the call frames of the COM interceptors (callframe.cpp, invoke.h): call a
;    function with an argument list of quadwords, as amd64\stubless.asm does. The first eight go
;    in x0 - x7, the rest on the stack, which stays aligned on 16 bytes. The list is the one the
;    interceptor walked, quadwords in the order of the arguments: a function that takes a
;    floating point value in d0 - d7 is not called right (GAPS.md).
;
;    REGISTER_TYPE Invoke(MANAGER_FUNCTION pFunction, REGISTER_TYPE *pArgumentList, ULONG cArguments)
;
;--

#include "ksarm64.h"
#include "kxarm64.h"

        TEXTAREA

        NESTED_ENTRY Invoke

        PROLOG_SAVE_REG_PAIR fp, lr, #-16!

        mov     x16, x0                         ; the function
        mov     x17, x1                         ; the argument list
        mov     w9, w2                          ; its number of quadwords
        subs    w10, w9, #8                     ; the number of stack quadwords
        ble     %F20                            ; if none
        add     w11, w10, #1                    ; their space, a multiple of sixteen bytes
        and     w11, w11, #0xfffffffe
        sub     sp, sp, x11, lsl #3
        add     x12, x17, #64                   ; copy them
        mov     x13, sp
10      ldr     x14, [x12], #8
        str     x14, [x13], #8
        subs    w10, w10, #1
        bne     %B10
20      cbz     w9, %F30                        ; the register quadwords the list has
        ldr     x0, [x17]
        cmp     w9, #1
        bls     %F30
        ldr     x1, [x17, #8]
        cmp     w9, #2
        bls     %F30
        ldr     x2, [x17, #16]
        cmp     w9, #3
        bls     %F30
        ldr     x3, [x17, #24]
        cmp     w9, #4
        bls     %F30
        ldr     x4, [x17, #32]
        cmp     w9, #5
        bls     %F30
        ldr     x5, [x17, #40]
        cmp     w9, #6
        bls     %F30
        ldr     x6, [x17, #48]
        cmp     w9, #7
        bls     %F30
        ldr     x7, [x17, #56]
30      blr     x16                             ; call the function

        EPILOG_STACK_RESTORE
        EPILOG_RESTORE_REG_PAIR fp, lr, #16!
        EPILOG_RETURN

        NESTED_END Invoke

        END
