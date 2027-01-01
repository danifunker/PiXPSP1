//
// user.s: the code of the trap test that fills all registers (test.c), for kernel mode and for user mode, and
// the program that runs in user mode. All of it is position independent: what is between UserStart and UserEnd
// is copied to a page user mode may execute.
//

#include "ksriscv64.h"

#define FxGotX 0
#define FxGotF 256
#define FxWantX 512
#define FxWantF 768
#define FxSaved 1024
#define FxCount 1240
#define FxBad 1248
#define FxLength 1264

//
// ULONG64 Name(ULONG64 Seed, ULONG64 Iterations): gives every register but sp and tp a value of its own, executes
// something, and compares all of them. Returns how many differed. Kind 0: all must be as before. Kind 1: a
// system service with the number in t0, which changes a0 and clears the volatile floating registers.
//

        .macro  PATTERN_LOOP Name, Kind, Instruction:vararg
        .globl  \Name
        .p2align 2
\Name:
        addi    sp, sp, -FxLength
        sd      ra, FxSaved(sp)
        .irp    n, 0,1,2,3,4,5,6,7,8,9,10,11
        sd      s\n, FxSaved+8+8*\n(sp)
        fsd     fs\n, FxSaved+104+8*\n(sp)
        .endr
        sd      a1, FxCount(sp)
        sd      zero, FxBad(sp)
        li      t0, 0
        mv      t1, sp
10:     addi    t2, t0, 1
        mul     t2, t2, a0
        add     t2, t2, t0
        sd      t2, FxWantX(t1)
        not     t2, t2
        sd      t2, FxWantF(t1)
        addi    t1, t1, 8
        addi    t0, t0, 1
        li      t2, 32
        bltu    t0, t2, 10b
        sd      zero, FxWantX+0(sp)
        sd      sp, FxWantX+16(sp)
        sd      tp, FxWantX+32(sp)
        .if     \Kind
        li      t0, 2
        sd      t0, FxWantX+40(sp)
        .endif
20:     .irp    n, 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
        fld     f\n, FxWantF+8*\n(sp)
        .endr
        .irp    n, 1,3,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
        ld      x\n, FxWantX+8*\n(sp)
        .endr
        \Instruction
        .irp    n, 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
        sd      x\n, FxGotX+8*\n(sp)
        fsd     f\n, FxGotF+8*\n(sp)
        .endr
        .if     \Kind
        ld      t0, FxWantX+80(sp)
        sd      t0, FxGotX+80(sp)
        .irp    n, 0,1,2,3,4,5,6,7,10,11,12,13,14,15,16,17,28,29,30,31
        ld      t0, FxGotF+8*\n(sp)
        beqz    t0, 25f
        ld      t1, FxBad(sp)
        addi    t1, t1, 1
        sd      t1, FxBad(sp)
25:     ld      t0, FxWantF+8*\n(sp)
        sd      t0, FxGotF+8*\n(sp)
        .endr
        .endif
        mv      t0, sp
        addi    t1, sp, 512
        ld      t2, FxBad(sp)
30:     ld      t3, FxGotX(t0)
        ld      t4, FxWantX(t0)
        beq     t3, t4, 40f
        addi    t2, t2, 1
40:     addi    t0, t0, 8
        bltu    t0, t1, 30b
        sd      t2, FxBad(sp)
        ld      t0, FxCount(sp)
        addi    t0, t0, -1
        sd      t0, FxCount(sp)
        bnez    t0, 20b
        ld      a0, FxBad(sp)
        ld      ra, FxSaved(sp)
        .irp    n, 0,1,2,3,4,5,6,7,8,9,10,11
        ld      s\n, FxSaved+8+8*\n(sp)
        fld     fs\n, FxSaved+104+8*\n(sp)
        .endr
        addi    sp, sp, FxLength
        ret
        .endm

        .macro  DELAY
        .rept   64
        nop
        .endr
        .endm

        .text
        .p2align 12
        .globl  UserStart
UserStart:

        PATTERN_LOOP PatternDelay, 0, DELAY
        PATTERN_LOOP PatternBreak, 0, ebreak
        PATTERN_LOOP PatternService, 1, ecall

//
// SERVICE n; REPORT id, value, expected: tells the kernel (service 1).
//

        .macro  SERVICE Number
        li      t0, \Number
        ecall
        .endm
        .macro  REPORT Id, Value, Expected
        mv      a1, \Value
        li      a2, \Expected
        li      a0, \Id
        SERVICE 1
        .endm

        .globl  UserMain
UserMain:
        li      a0, 0x123456789abcd
        li      a1, 20000
        call    PatternDelay
        REPORT  0, a0, 0
        li      a0, 0x3456789abcdef
        li      a1, 20
        call    PatternBreak
        REPORT  1, a0, 0
        li      a0, 0x56789abcdef01
        li      a1, 200
        call    PatternService
        REPORT  2, a0, 0

        addi    sp, sp, -16                     // ten arguments
        li      t0, 9
        sd      t0, 0(sp)
        li      t0, 10
        sd      t0, 8(sp)
        .irp    n, 0,1,2,3,4,5,6,7
        li      a\n, \n+1
        .endr
        SERVICE 0
        addi    sp, sp, 16
        REPORT  3, a0, 385
        ld      a1, 48(tp)                      // the TEB, by its own address
        sub     a1, a1, tp
        REPORT  4, a1, 0
        SERVICE 0xff
        REPORT  5, a0, STATUS_INVALID_SYSTEM_SERVICE

        mv      s1, sp                          // the arguments of a service on a stack that is none
        li      sp, 0x1000f00000
        SERVICE 0
        mv      sp, s1
        REPORT  6, a0, 0xffffffffc0000005

        li      a0, 7                           // a service of the second table: a GUI thread
        SERVICE 0x1000
        REPORT  7, a0, 0x4328
        li      a0, 0x789abcdef0123
        li      a1, 200
        call    PatternService
        REPORT  8, a0, 0

        li      s1, 0x1111                      // a service that calls back
        li      s2, 0x2222
        SERVICE 3
        REPORT  9, a0, 0x77
        sub     a1, s2, s1
        REPORT  10, a1, 0x1111

        li      t1, 0x10                        // an access violation, its handler goes on behind it
        .option push
        .option norvc
        ld      a0, 0(t1)
        .option pop
        REPORT  11, a0, 0x5a5a

        li      t1, 0x1000030000                // a page that comes when it is written
        li      t2, 0x77aa
        sd      t2, 8(t1)
        ld      a1, 8(t1)
        REPORT  12, a1, 0x77aa

        li      a0, 0x9abcdef012345             // an APC at the return of a service
        SERVICE 6
        REPORT  13, a0, 0x66

        .option push
        .option norvc
        csrr    a0, sstatus                     // an instruction of the kernel
        .option pop
        REPORT  14, a0, 0x5a5a

        li      a0, 0x23456789abcde
        li      a1, 20000
        call    PatternDelay
        REPORT  15, a0, 0
        SERVICE 7
        ebreak

//
// The callback: calls a service, and comes back from it.
//

        .globl  UserCallback
UserCallback:
        li      a0, 0x11223344
        li      a1, 50
        call    PatternService
        mv      a2, a0                          // the status: what differed, and 0x77
        addi    a2, a2, 0x77
        li      s1, 1
        li      s2, 2
        li      a0, 0x1234
        li      a1, 56
        SERVICE 4
        ebreak

//
// The exception dispatcher: s1 = the exception record, s2 = the context. Goes on with a0 = 5a5a after the
// instruction, and tells the code.
//

        .globl  UserException
UserException:
        lwu     a0, 0(s1)
        SERVICE 8
        ld      t0, CxPc(s2)
        addi    t0, t0, 4
        sd      t0, CxPc(s2)
        li      t0, 0x5a5a
        sd      t0, CxA0(s2)
        mv      a0, s2
        li      a1, 0
        SERVICE 5
        ebreak

        .globl  UserEnd
UserEnd:

//
// The services as kernel mode calls them: the stub of KE\SERVICES.STB.
//

        .globl  KernelService0
KernelService0:
        li      t0, 0
        j       KiServiceInternal

//
// The end of the test: a trap where the stack has no room for its frame.
//

        .globl  OverflowStack
OverflowStack:
        addi    sp, a0, 64
        ebreak
