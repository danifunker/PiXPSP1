; thunks.asm: call_method, call_float_method and call_double_method of Wine's oleaut32 for ARM
; (dlls/oleaut32/thunks.c), by which DispCallFunc calls a method with the arguments it has laid
; out. Wine writes them as assembly inside a C source, for GNU C; this is the same code for the
; assembler of Microsoft, and build/make-winelib.sh assembles it in place of thunks.c.
;
;   LONGLONG call_method(void *func, int nb_stk_args, const DWORD *stk_args, const DWORD *reg_args)
;
;   r0  the function
;   r1  the number of words of arguments that go on the stack
;   r2  those words
;   r3  the arguments in registers: s0-s15 (16 words: d0-d7), then r0-r3
;
; The result is the function's own, in r0/r1 or s0/d0: the float and double versions are the
; same code under the names of their return types.

#include "kxarm.h"

        TEXTAREA

        NESTED_ENTRY call_method
        PROLOG_PUSH {r11, lr}
        PROLOG_STACK_SAVE r11

        lsls    r1, r1, #2                      ; the bytes of stack arguments
        beq     %F1
        add     r2, r2, r1                      ; their end
2       ldr     r12, [r2, #-4]!                 ; pushed from the last down
        str     r12, [sp, #-4]!
        subs    r1, r1, #4
        bgt     %B2
1
        vldm    r3!, {s0-s15}                   ; the floating point arguments
        mov     r12, r0                         ; the function, r0 being an argument
        ldm     r3, {r0-r3}                     ; the integer arguments
        blx     r12

        EPILOG_STACK_RESTORE r11
        EPILOG_POP {r11, pc}
        NESTED_END call_method

        LEAF_ENTRY call_float_method
        b       call_method
        LEAF_END call_float_method

        LEAF_ENTRY call_double_method
        b       call_method
        LEAF_END call_double_method

        END
