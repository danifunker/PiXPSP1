//
// Module Name:
//
//    capture.s
//
// Abstract:
//
//    The capture and the restore of a context record: RtlCaptureContext, and
//    the loading of the registers for RtlRestoreContext (restore.c).
//

#include "ksriscv64.h"
#include "kxriscv64.h"

//
// VOID
// RtlCaptureContext (
//    OUT PCONTEXT ContextRecord
//    )
//
// The registers are those of the caller as the function finds them. The
// program counter is the return address, and the context is marked as
// unwound to a call.
//

        LEAF_ENTRY RtlCaptureContext
        sd      ra, CxPc(a0)                    // the continuation is the return address
        sd      ra, CxRa(a0)
        sd      sp, CxSp(a0)
        sd      gp, CxGp(a0)
        sd      tp, CxTp(a0)
        sd      t0, CxT0(a0)
        sd      t1, CxT1(a0)
        sd      t2, CxT2(a0)
        sd      s0, CxFp(a0)
        sd      s1, CxS1(a0)
        sd      a0, CxA0(a0)
        sd      a1, CxA0+0x08(a0)
        sd      a2, CxA0+0x10(a0)
        sd      a3, CxA0+0x18(a0)
        sd      a4, CxA0+0x20(a0)
        sd      a5, CxA0+0x28(a0)
        sd      a6, CxA0+0x30(a0)
        sd      a7, CxA0+0x38(a0)
        sd      s2, CxS2(a0)
        sd      s3, CxS2+0x08(a0)
        sd      s4, CxS2+0x10(a0)
        sd      s5, CxS2+0x18(a0)
        sd      s6, CxS2+0x20(a0)
        sd      s7, CxS2+0x28(a0)
        sd      s8, CxS2+0x30(a0)
        sd      s9, CxS2+0x38(a0)
        sd      s10, CxS2+0x40(a0)
        sd      s11, CxS2+0x48(a0)
        sd      t3, CxT3(a0)
        sd      t4, CxT3+0x08(a0)
        sd      t5, CxT3+0x10(a0)
        sd      t6, CxT3+0x18(a0)
        .irp    n,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
        fsd     f\n, CxF+8*\n(a0)
        .endr
        frcsr   a1
        sw      a1, CxFcsr(a0)
        li      a1, CONTEXT_FULL | CONTEXT_UNWOUND_TO_CALL
        sw      a1, CxContextFlags(a0)
        .irp    n,0,1,2,3,4
        sd      zero, CxReserved+8*\n(a0)
        .endr
        ld      a1, CxA0+0x08(a0)               // restore a1
        ret
        LEAF_END RtlCaptureContext

//
// VOID
// RtlpRestoreContext (
//    IN PCONTEXT ContextRecord
//    )
//
// There is no return. Registers gp and tp are not those of the code whose
// context it is, and stay as they are.
//
// N.B. There is no jump that uses no register: t6 is lost. Code that an
//      unwind or a continued software exception goes to does not miss it, as
//      it is at a call there. The context of a hardware exception is restored
//      by the exception exit of the kernel, which loses nothing.
//
// N.B. The record has to be on the stack of the caller. The stack pointer is
//      its address while the registers are loaded, so that an interrupt does
//      not overwrite it, and the last load sets the stack pointer itself.
//

        LEAF_ENTRY RtlpRestoreContext
        mv      sp, a0
        lw      t0, CxFcsr(sp)
        fscsr   t0
        .irp    n,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
        fld     f\n, CxF+8*\n(sp)
        .endr
        ld      ra, CxRa(sp)
        ld      t0, CxT0(sp)
        ld      t1, CxT1(sp)
        ld      t2, CxT2(sp)
        ld      s0, CxFp(sp)
        ld      s1, CxS1(sp)
        ld      a1, CxA0+0x08(sp)
        ld      a2, CxA0+0x10(sp)
        ld      a3, CxA0+0x18(sp)
        ld      a4, CxA0+0x20(sp)
        ld      a5, CxA0+0x28(sp)
        ld      a6, CxA0+0x30(sp)
        ld      a7, CxA0+0x38(sp)
        ld      s2, CxS2(sp)
        ld      s3, CxS2+0x08(sp)
        ld      s4, CxS2+0x10(sp)
        ld      s5, CxS2+0x18(sp)
        ld      s6, CxS2+0x20(sp)
        ld      s7, CxS2+0x28(sp)
        ld      s8, CxS2+0x30(sp)
        ld      s9, CxS2+0x38(sp)
        ld      s10, CxS2+0x40(sp)
        ld      s11, CxS2+0x48(sp)
        ld      t3, CxT3(sp)
        ld      t4, CxT3+0x08(sp)
        ld      t5, CxT3+0x10(sp)
        ld      t6, CxPc(sp)                    // continuation address
        ld      a0, CxA0(sp)
        ld      sp, CxSp(sp)                    // stack pointer
        jr      t6                              // continue
        LEAF_END RtlpRestoreContext
