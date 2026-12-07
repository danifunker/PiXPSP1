; thunks.asm: call_method, call_float_method and call_double_method of Wine's oleaut32 for ARM64
; (dlls/oleaut32/thunks.c), by which DispCallFunc calls a method with the arguments it has laid
; out. Wine writes them as assembly inside a C source, for GNU C; this is the same code for the
; assembler of Microsoft, and build/make-winelib.sh assembles it in place of thunks.c.
;
;   DWORD_PTR call_method(void *func, int nb_stk_args, const DWORD_PTR *stk_args, const DWORD_PTR *reg_args)
;
;   x0  the function
;   x1  the number of doublewords of arguments that go on the stack
;   x2  those doublewords
;   x3  the arguments in registers: d0-d7, then x0-x7, then x8 (the address of a result returned
;       in memory)
;
; The result is the function's own, in x0 or s0/d0: the float and double versions are the same
; code under the names of their return types. The stack arguments take a multiple of 16 bytes,
; whatever their number: the stack pointer stays aligned.

#include "kxarm64.h"

        TEXTAREA

        NESTED_ENTRY call_method
        PROLOG_SAVE_REG_PAIR fp, lr, #-16!

        lsl     x9, x1, #3                      ; the bytes of stack arguments,
        add     x9, x9, #15                     ; to a multiple of 16
        and     x9, x9, #-16
        sub     sp, sp, x9
        cbz     x1, %F2
1       sub     x1, x1, #1                      ; copied from the last down
        ldr     x4, [x2, x1, lsl #3]
        str     x4, [sp, x1, lsl #3]
        cbnz    x1, %B1
2       mov     x16, x0                         ; the function, x0 being an argument
        mov     x9, x3
        ldp     d0, d1, [x9]                    ; the floating point arguments
        ldp     d2, d3, [x9, #0x10]
        ldp     d4, d5, [x9, #0x20]
        ldp     d6, d7, [x9, #0x30]
        ldp     x0, x1, [x9, #0x40]             ; the integer arguments
        ldp     x2, x3, [x9, #0x50]
        ldp     x4, x5, [x9, #0x60]
        ldp     x6, x7, [x9, #0x70]
        ldr     x8, [x9, #0x80]
        blr     x16

        EPILOG_STACK_RESTORE
        EPILOG_RESTORE_REG_PAIR fp, lr, #16!
        EPILOG_RETURN
        NESTED_END call_method

        LEAF_ENTRY call_float_method
        b       call_method
        LEAF_END call_float_method

        LEAF_ENTRY call_double_method
        b       call_method
        LEAF_END call_double_method

        END
