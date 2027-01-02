//
// kxriscv64.h: the macros of the RISC-V 64 assembler sources, which clang's
// assembler reads after the C preprocessor. They play the part of the SDK's
// kxarm64.h: each instruction of a prologue or an epilogue is written
// together with the directive that describes it in the unwind data.
//
//      LEAF_ENTRY Name ... LEAF_END Name
//          A function that changes neither sp nor a register it must keep.
//      NESTED_ENTRY Name [Handler] ... PROLOG_xxx ... END_PROLOG ...
//      EPILOG_xxx ... EPILOG_RETURN ... NESTED_END Name
//
// The first EPILOG_xxx of an epilogue is preceded by START_EPILOG.
//
// The directives say how many bytes an instruction has, so inside a prologue
// and an epilogue every instruction is written with its four byte form.
//

        .altmacro

        .macro  LEAF_ENTRY Name
        .text
        .p2align 2
        .globl  \Name
        .def    \Name
        .scl    2
        .type   32
        .endef
\Name:
        .endm

        .macro  LEAF_END Name
        .endm

//
// A function without a frame whose return address is in t0 and not in ra.
// Its unwind data is written out here: version 0, no epilogue, one word of
// codes, which are UWC_RETURN_T0 (vunwind.c) and the end.
//

        .macro  T0_LEAF_ENTRY Name
        LEAF_ENTRY \Name
        .endm

        .macro  T0_LEAF_END Name
.L\Name\()$end:
        .section .xdata, "dr"
        .p2align 2
.L\Name\()$unwind:
        .word   (.L\Name\()$end - \Name) / 2 + (1 << 27)
        .byte   0xf0, 0xe5, 0xe5, 0xe5
        .section .pdata, "dr"
        .p2align 2
        .word   \Name@IMGREL
        .word   .L\Name\()$unwind@IMGREL
        .text
        .endm

        .macro  ALTERNATE_ENTRY Name
        .globl  \Name
        .def    \Name
        .scl    2
        .type   32
        .endef
\Name:
        .endm

        .macro  NESTED_ENTRY Name, Handler
        LEAF_ENTRY \Name
        .seh_proc \Name
        .ifnb   \Handler
        .seh_handler \Handler, @unwind, @except
        .endif
        .endm

        .macro  NESTED_END Name
        .seh_endproc
        .endm

        .macro  WIDE Instruction:vararg
        .option push
        .option exact
        \Instruction
        .option pop
        .endm

        .macro  PROLOG_STACK_ALLOC Size
        WIDE    addi sp, sp, -(\Size)
        .seh_stackalloc \Size
        .endm

        .macro  PROLOG_SAVE_REG Register, Offset
        WIDE    sd \Register, \Offset(sp)
        .seh_save_reg \Register, \Offset
        .endm

        .macro  PROLOG_SAVE_FREG Register, Offset
        WIDE    fsd \Register, \Offset(sp)
        .seh_save_freg \Register, \Offset
        .endm

// (s0 becomes the stack pointer of here; EPILOG_RESTORE_SP, first of an epilogue, goes back to it)
        .macro  PROLOG_SET_FP
        WIDE    addi s0, sp, 0
        .seh_set_fp
        .endm

        .macro  PROLOG_CONTEXT
        .seh_context
        .endm

        .macro  END_PROLOG
        .seh_endprologue
        .endm

        .macro  START_EPILOG
        .seh_startepilogue
        .endm

        .macro  EPILOG_RESTORE_SP
        WIDE    addi sp, s0, 0
        .seh_set_fp
        .endm

        .macro  EPILOG_RESTORE_REG Register, Offset
        WIDE    ld \Register, \Offset(sp)
        .seh_save_reg \Register, \Offset
        .endm

        .macro  EPILOG_RESTORE_FREG Register, Offset
        WIDE    fld \Register, \Offset(sp)
        .seh_save_freg \Register, \Offset
        .endm

        .macro  EPILOG_STACK_FREE Size
        WIDE    addi sp, sp, \Size
        .seh_stackalloc \Size
        .endm

        .macro  EPILOG_RETURN
        WIDE    jalr zero, 0(ra)
        .seh_endepilogue_w
        .endm
