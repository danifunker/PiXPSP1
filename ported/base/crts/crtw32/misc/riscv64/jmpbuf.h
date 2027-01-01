//
// The jump buffer of RISC-V 64 (_JUMP_BUFFER of setjmp.h) for the assembler,
// and the two macros that save and restore its registers.
//

#define JbFrame 0
#define JbRa 8
#define JbSp 16
#define JbFp 24
#define JbS1 32
#define JbFs 120
#define JbFcsr 216

        .macro  SAVE_JUMP_REGISTERS             // a0 is the buffer; uses t0
        sd      ra, JbRa(a0)
        sd      sp, JbSp(a0)
        sd      fp, JbFp(a0)
        .irp    n, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11
        sd      s\n, JbS1+8*(\n-1)(a0)
        .endr
        .irp    n, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11
        fsd     fs\n, JbFs+8*\n(a0)
        .endr
        frcsr   t0
        sd      t0, JbFcsr(a0)
        .endm

        .macro  RESTORE_JUMP_REGISTERS          // a0 is the buffer; uses t0
        ld      t0, JbFcsr(a0)
        fscsr   t0
        .irp    n, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11
        fld     fs\n, JbFs+8*\n(a0)
        .endr
        .irp    n, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11
        ld      s\n, JbS1+8*(\n-1)(a0)
        .endr
        ld      fp, JbFp(a0)
        ld      ra, JbRa(a0)
        ld      sp, JbSp(a0)
        .endm
