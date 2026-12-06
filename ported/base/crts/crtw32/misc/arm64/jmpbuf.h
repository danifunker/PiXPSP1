;
; The jump buffer of ARM64 (_JUMP_BUFFER of setjmp.h) for the assembler, and
; the two macros that save and restore its registers.
;

#define JbFrame 0
#define JbX19 16
#define JbFp 96
#define JbLr 104
#define JbSp 112
#define JbFpcr 120
#define JbFpsr 124
#define JbD 128

        MACRO
        SAVE_JUMP_REGISTERS                     ; x0 is the buffer; uses x9
        stp     x19, x20, [x0, #JbX19]
        stp     x21, x22, [x0, #JbX19 + 16]
        stp     x23, x24, [x0, #JbX19 + 32]
        stp     x25, x26, [x0, #JbX19 + 48]
        stp     x27, x28, [x0, #JbX19 + 64]
        stp     fp, lr, [x0, #JbFp]
        mov     x9, sp
        str     x9, [x0, #JbSp]
        mrs     x9, FPCR
        str     w9, [x0, #JbFpcr]
        mrs     x9, FPSR
        str     w9, [x0, #JbFpsr]
        stp     d8, d9, [x0, #JbD]
        stp     d10, d11, [x0, #JbD + 16]
        stp     d12, d13, [x0, #JbD + 32]
        stp     d14, d15, [x0, #JbD + 48]
        MEND

