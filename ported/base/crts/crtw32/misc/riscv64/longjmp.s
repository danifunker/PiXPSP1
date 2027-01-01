//++
//
// Module Name:
//
//    longjmp.s
//
// Abstract:
//
//    void longjmp(jmp_buf, int): returns to a set jump. A buffer with no frame
//    is returned to directly; one with a frame by an unwind to it with the
//    status of a long jump, at the end of which RtlRestoreContext takes the
//    registers from the buffer.
//
//--

#include "ksriscv64.h"
#include "kxriscv64.h"
#include "jmpbuf.h"

//
// (The fields of the exception record that ksriscv64.h does not have.)
//

#define ErExceptionCode 0
#define ErExceptionRecord 8
#define ErExceptionAddress 16
#define ErNumberParameters 24
#define ErExceptionInformation 32

#define LjExceptionRecord 0
#define LjContext ExceptionRecordLength
#define LjRa (LjContext + ContextFrameLength)
#define LjFrameLength (LjRa + 16)

        NESTED_ENTRY longjmp

        PROLOG_STACK_ALLOC LjFrameLength
        PROLOG_SAVE_REG ra, LjRa
        END_PROLOG

        sext.w  a1, a1
        seqz    t0, a1                          // a return value of zero is one
        add     a1, a1, t0
        ld      t1, JbFrame(a0)
        bnez    t1, 10f

//
// Unsafe: the registers of the buffer, and back to the set jump.
//

        RESTORE_JUMP_REGISTERS
        mv      a0, a1
        ret

//
// Safe: RtlUnwindEx(frame, the set jump's return address, the exception
// record, the return value, the context record, no history table).
//

10:     li      t0, STATUS_LONGJUMP
        sw      t0, LjExceptionRecord+ErExceptionCode(sp)
        sw      zero, LjExceptionRecord+ErExceptionFlags(sp)
        sd      zero, LjExceptionRecord+ErExceptionRecord(sp)
        sd      zero, LjExceptionRecord+ErExceptionAddress(sp)
        li      t0, 1
        sw      t0, LjExceptionRecord+ErNumberParameters(sp)
        sd      a0, LjExceptionRecord+ErExceptionInformation(sp)
        mv      a3, a1
        ld      a1, JbRa(a0)
        mv      a0, t1
        addi    a2, sp, LjExceptionRecord
        addi    a4, sp, LjContext
        li      a5, 0
        call    RtlUnwindEx

20:     ebreak                                  // the unwind does not return
        j       20b

        NESTED_END longjmp
