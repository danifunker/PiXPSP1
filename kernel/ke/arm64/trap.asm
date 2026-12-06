;++
;
; Module Name:
;
;    trap.asm
;
; Abstract:
;
;    The exception vectors of the ARM64 kernel and the dispatch of traps,
;    system services and interrupts (after the 32-bit port's ke\arm\trap.asm,
;    KE\MIPS\X4TRAP.S).
;
;    The kernel runs at exception level 1 on that level's stack pointer, user
;    mode at level 0 on its own, so an exception from either arrives on the
;    kernel stack: from user mode at the initial stack of the thread, which
;    is empty whenever the thread is in user mode; from kernel mode below the
;    interrupted stack pointer. Every entry builds a trap frame there with
;    the volatile state of the interrupted code: x0 - x18, the frame pointer,
;    the link register, the stack pointer, the resume address and status, the
;    fault address and the exception syndrome, the floating point control and
;    status, and all the floating registers (the procedure call standard
;    keeps only the low halves of v8 - v15 across a call). The entry of a
;    system service saves no floating registers: the caller of a service
;    expects none kept but those low halves. Such a frame is told from the
;    others by its fault status, the syndrome of the service call
;    (KI_SERVICE_FRAME, ntos\inc\arm64.h).
;
;    A synchronous exception that is not a system service goes to
;    KiTrapDispatch, which saves the nonvolatile state in an exception frame
;    below the trap frame and calls KiSynchronousException (trapc.c), which
;    resolves the trap or describes an exception for KiDispatchException. A
;    system service enters KiSystemService by an svc from user mode, with
;    the service number in x16, or by a branch to KiServiceInternal from a
;    kernel mode stub. Interrupts enter KiInterruptException, which calls the
;    HAL's interrupt dispatcher through PCR->InterruptRoutine[IRQ_VECTOR] on
;    the interrupt stack. Each builds the same trap and exception frames,
;    whose unwind data describes them, and returns through KiTrapExit, which
;    dispatches the interrupt requests made meanwhile.
;
;    On every entry from user mode the trap frame is the base trap frame at
;    the thread's initial stack, and the user's nonvolatile state is in the
;    exception frame immediately below it, where the context of the thread is
;    read and set and from where KiTrapExit reloads it.
;
;    The processor walks the page tables itself: there is no translation
;    buffer miss handler here (the 32-bit port's KiFillTb), and so no state
;    parked in the PCR while a frame is built.
;
;    Not done: the check for an overflow of the kernel stack and the switch
;    to the panic stack (an exception taken on a bad kernel stack pointer
;    faults again at once, without end); an exception from a 32-bit state.
;
;--

#include "ksarm64.h"
#include "kxarm64.h"

;
; The class of a system service call in the exception syndrome.
;

#define EC_SVC 0x15

;
; The stack of a system service below its exception frame: the arguments
; passed in memory, as the service routine finds them at its stack pointer.
; Sixteen of them, beside the eight in registers.
;

#define ServiceArguments 128

;
; The offsets of the trap frame from the stack pointer in the bodies of the
; trap dispatch, the system service, the interrupt and the trap exit.
;

#define TdTrapFrame (ExceptionRecordLength + ExceptionFrameLength)
#define SsTrapFrame (ServiceArguments + ExceptionFrameLength)
#define TxExceptionFrame 16
#define TxTrapFrame (16 + ExceptionFrameLength)

        IMPORT  KiSynchronousException
        IMPORT  KiUnexpectedException
        IMPORT  KiDispatchException
        IMPORT  KiDispatchInterruptRequest
        IMPORT  KiDeliverApc
        IMPORT  KiSystemServiceHandler
        IMPORT  KeGdiFlushUserBatch
        IMPORT  PsConvertToGuiThread
        IMPORT  KeRaiseIrql
        IMPORT  KeLowerIrql
        IMPORT  MmUserProbeAddress
        IMPORT  KiContinue
        IMPORT  KiRaiseException
        IMPORT  KeTestAlertThread

;
; (Labels inside the system service dispatcher. They are plain labels: the
; assembler does not survive an alternate entry inside a nested routine.)
;

        EXPORT  KiSystemServiceRepeat
        EXPORT  KiSystemServiceStartAddress
        EXPORT  KiSystemServiceEndAddress
        EXPORT  KiSystemServiceExit
        EXPORT  KiExceptionDispatch

;
; Build the trap frame at the stack pointer. $User is 1 for an entry from
; user mode and 0 from kernel mode; $Syndrome is 1 where the exception has a
; syndrome and a fault address (a synchronous exception) and 0 where it has
; none (an interrupt: the registers hold those of an exception before, and a
; stale syndrome of a system service would make this the frame of one).
; Leaves the syndrome in w3; x0 - x3 are scratch after it.
;

        MACRO
        BUILD_TRAP_FRAME $User, $Syndrome

        sub     sp, sp, #TrapFrameLength
        stp     x0, x1, [sp, #TrX0]
        stp     x2, x3, [sp, #TrX0 + 16]
        stp     x4, x5, [sp, #TrX0 + 32]
        stp     x6, x7, [sp, #TrX0 + 48]
        stp     x8, x9, [sp, #TrX0 + 64]
        stp     x10, x11, [sp, #TrX0 + 80]
        stp     x12, x13, [sp, #TrX0 + 96]
        stp     x14, x15, [sp, #TrX0 + 112]
        stp     x16, x17, [sp, #TrX0 + 128]
        str     x18, [sp, #TrX18]
        str     x29, [sp, #TrFp]
        str     x30, [sp, #TrLr]
        mrs     x0, ELR_EL1
        str     x0, [sp, #TrPc]
        mrs     x1, SPSR_EL1
        str     w1, [sp, #TrCpsr]
        IF $User == 1
        mrs     x2, SP_EL0
        ELSE
        add     x2, sp, #TrapFrameLength
        ENDIF
        str     x2, [sp, #TrSp]
        mrs     x2, FPCR
        str     w2, [sp, #TrFpcr]
        mrs     x2, FPSR
        str     w2, [sp, #TrFpsr]
        IF $Syndrome == 1
        mrs     x2, FAR_EL1
        mrs     x3, ESR_EL1
        ELSE
        mov     x2, #0
        mov     x3, #0
        ENDIF
        str     x2, [sp, #TrFaultAddress]
        str     w3, [sp, #TrFaultStatus]
        mov     w2, #$User
        strb    w2, [sp, #TrPreviousMode]
        strb    wzr, [sp, #TrExceptionActive]
        strb    wzr, [sp, #TrOldIrql]
        str     xzr, [sp, #TrOnInterruptStack]

        MEND

;
; Save the floating registers in the trap frame at the stack pointer, and
; load them from it. x9 is scratch.
;

        MACRO
        SAVE_FLOATING_STATE

        add     x9, sp, #TrV
        stp     q0, q1, [x9]
        stp     q2, q3, [x9, #32]
        stp     q4, q5, [x9, #64]
        stp     q6, q7, [x9, #96]
        stp     q8, q9, [x9, #128]
        stp     q10, q11, [x9, #160]
        stp     q12, q13, [x9, #192]
        stp     q14, q15, [x9, #224]
        stp     q16, q17, [x9, #256]
        stp     q18, q19, [x9, #288]
        stp     q20, q21, [x9, #320]
        stp     q22, q23, [x9, #352]
        stp     q24, q25, [x9, #384]
        stp     q26, q27, [x9, #416]
        stp     q28, q29, [x9, #448]
        stp     q30, q31, [x9, #480]

        MEND

        MACRO
        RESTORE_FLOATING_STATE

        add     x9, sp, #TrV
        ldp     q0, q1, [x9]
        ldp     q2, q3, [x9, #32]
        ldp     q4, q5, [x9, #64]
        ldp     q6, q7, [x9, #96]
        ldp     q8, q9, [x9, #128]
        ldp     q10, q11, [x9, #160]
        ldp     q12, q13, [x9, #192]
        ldp     q14, q15, [x9, #224]
        ldp     q16, q17, [x9, #256]
        ldp     q18, q19, [x9, #288]
        ldp     q20, q21, [x9, #320]
        ldp     q22, q23, [x9, #352]
        ldp     q24, q25, [x9, #384]
        ldp     q26, q27, [x9, #416]
        ldp     q28, q29, [x9, #448]
        ldp     q30, q31, [x9, #480]

        MEND

;
; The prologue that builds an exception frame below a trap frame, and the
; instructions that take the nonvolatile state back out of it and remove it.
;

        MACRO
        PROLOG_EXCEPTION_FRAME

        PROLOG_PUSH_TRAP_FRAME
        PROLOG_STACK_ALLOC ExceptionFrameLength
        PROLOG_SAVE_REG_PAIR x19, x20, #ExX19
        PROLOG_SAVE_REG_PAIR x21, x22, #ExX19 + 16
        PROLOG_SAVE_REG_PAIR x23, x24, #ExX19 + 32
        PROLOG_SAVE_REG_PAIR x25, x26, #ExX19 + 48
        PROLOG_SAVE_REG_PAIR x27, x28, #ExX19 + 64
        PROLOG_SAVE_REG_PAIR d8, d9, #ExD8
        PROLOG_SAVE_REG_PAIR d10, d11, #ExD8 + 16
        PROLOG_SAVE_REG_PAIR d12, d13, #ExD8 + 32
        PROLOG_SAVE_REG_PAIR d14, d15, #ExD8 + 48

        MEND

        MACRO
        POP_EXCEPTION_FRAME

        ldp     d14, d15, [sp, #ExD8 + 48]
        ldp     d12, d13, [sp, #ExD8 + 32]
        ldp     d10, d11, [sp, #ExD8 + 16]
        ldp     d8, d9, [sp, #ExD8]
        ldp     x27, x28, [sp, #ExX19 + 64]
        ldp     x25, x26, [sp, #ExX19 + 48]
        ldp     x23, x24, [sp, #ExX19 + 32]
        ldp     x21, x22, [sp, #ExX19 + 16]
        ldp     x19, x20, [sp, #ExX19]
        add     sp, sp, #ExceptionFrameLength

        MEND

;
; One entry of the vector table: 128 bytes.
;

        MACRO
        VECTOR  $Target

        b       $Target
        ALIGN   128

        MEND

;
; An exception from a vector the kernel does not use.
;

        MACRO
        UNEXPECTED $Name, $Vector

        LEAF_ENTRY $Name
        BUILD_TRAP_FRAME 0, 1
        mov     x0, sp
        mov     w1, #$Vector
        bl      KiUnexpectedException
        LEAF_END $Name

        MEND

;
; The exception vectors: four groups of four (synchronous, interrupt, fast
; interrupt, system error) for an exception from level 1 on the stack
; pointer of level 0, from level 1 on its own, from level 0 in 64-bit state
; and from level 0 in 32-bit state.
;

        AREA    |.text$vec|, CODE, READONLY, ALIGN=11

        EXPORT  KiArm64VectorTable

KiArm64VectorTable
        VECTOR  KiUnexpectedVector0
        VECTOR  KiUnexpectedVector1
        VECTOR  KiUnexpectedVector2
        VECTOR  KiUnexpectedVector3
        VECTOR  KiKernelSynchronous
        VECTOR  KiKernelInterrupt
        VECTOR  KiUnexpectedVector6
        VECTOR  KiUnexpectedVector7
        VECTOR  KiUserSynchronous
        VECTOR  KiUserInterrupt
        VECTOR  KiUnexpectedVector10
        VECTOR  KiUnexpectedVector11
        VECTOR  KiUnexpectedVector12
        VECTOR  KiUnexpectedVector13
        VECTOR  KiUnexpectedVector14
        VECTOR  KiUnexpectedVector15

        TEXTAREA

        UNEXPECTED KiUnexpectedVector0, 0
        UNEXPECTED KiUnexpectedVector1, 1
        UNEXPECTED KiUnexpectedVector2, 2
        UNEXPECTED KiUnexpectedVector3, 3
        UNEXPECTED KiUnexpectedVector6, 6
        UNEXPECTED KiUnexpectedVector7, 7
        UNEXPECTED KiUnexpectedVector10, 10
        UNEXPECTED KiUnexpectedVector11, 11
        UNEXPECTED KiUnexpectedVector12, 12
        UNEXPECTED KiUnexpectedVector13, 13
        UNEXPECTED KiUnexpectedVector14, 14
        UNEXPECTED KiUnexpectedVector15, 15

;
; A synchronous exception from user mode: a system service, or a trap.
;

        LEAF_ENTRY KiUserSynchronous

        BUILD_TRAP_FRAME 1, 1
        lsr     w9, w3, #26
        cmp     w9, #EC_SVC
        bne     %F10
        mov     w17, #UserMode
        b       KiSystemService

10      SAVE_FLOATING_STATE
        b       KiTrapDispatch

        LEAF_END KiUserSynchronous

;
; A synchronous exception from kernel mode. A system service instruction
; there has no place to return a status to: kernel mode services are called
; through KiServiceInternal.
;

        LEAF_ENTRY KiKernelSynchronous

        BUILD_TRAP_FRAME 0, 1
        lsr     w9, w3, #26
        cmp     w9, #EC_SVC
        bne     %F10
        mov     x0, sp
        mov     w1, #16
        bl      KiUnexpectedException

10      SAVE_FLOATING_STATE
        b       KiTrapDispatch

        LEAF_END KiKernelSynchronous

;
; An interrupt from user mode, and one from kernel mode.
;

        LEAF_ENTRY KiUserInterrupt

        BUILD_TRAP_FRAME 1, 0
        SAVE_FLOATING_STATE
        b       KiInterruptException

        LEAF_END KiUserInterrupt

        LEAF_ENTRY KiKernelInterrupt

        BUILD_TRAP_FRAME 0, 0
        SAVE_FLOATING_STATE
        b       KiInterruptException

        LEAF_END KiKernelInterrupt

;++
;
; KiTrapDispatch
;
; Routine Description:
;
;    Entered with sp = the trap frame of a synchronous exception. The
;    nonvolatile state is saved in the exception frame below the trap frame,
;    and below it is the exception record. KiSynchronousException is called
;    with interrupts as they were at the trap. A resolved trap resumes
;    through KiExceptionExit.
;
;    KiExceptionDispatch calls KiDispatchException(ExceptionRecord,
;    ExceptionFrame, TrapFrame, PreviousMode, TRUE), then resumes through
;    KiExceptionExit.
;
;--

        NESTED_ENTRY KiTrapDispatch

        PROLOG_EXCEPTION_FRAME
        PROLOG_STACK_ALLOC ExceptionRecordLength

        ldr     w0, [sp, #TdTrapFrame + TrCpsr]
        tbnz    w0, #7, %F10
        msr     DAIFClr, #2                     ; interrupts as at the trap
10      add     x0, sp, #TdTrapFrame
        mov     x1, sp                          ; exception record
        bl      KiSynchronousException          ; resolve the trap or describe the exception
        tst     w0, #0xff
        bne     KiExceptionDispatch
        add     sp, sp, #ExceptionRecordLength
        b       KiExceptionExit

KiExceptionDispatch
        mov     x0, sp                          ; exception record
        add     x1, sp, #ExceptionRecordLength  ; exception frame
        add     x2, sp, #TdTrapFrame
        ldrb    w3, [x2, #TrPreviousMode]
        mov     w4, #1                          ; first chance
        bl      KiDispatchException
        add     sp, sp, #ExceptionRecordLength
        b       KiExceptionExit

        NESTED_END KiTrapDispatch

;++
;
; KiExceptionExit
;
; Routine Description:
;
;    Entered with sp = an exception frame and the trap frame above it: takes
;    the nonvolatile state from the exception frame and exits through
;    KiTrapExit. Also the exit of a user thread's startup and of the continue
;    and raise exception services. Interrupts are disabled first: an
;    interrupt taken once the exception frame is released would build its
;    own frames over it, and KiTrapExit reloads the user's nonvolatile state
;    from there.
;
;--

        LEAF_ENTRY KiExceptionExit

        msr     DAIFSet, #2
        POP_EXCEPTION_FRAME
        b       KiTrapExit

        LEAF_END KiExceptionExit

;++
;
; KiTrapExit
;
; Routine Description:
;
;    Returns from the trap frame at sp, with the nonvolatile state of the
;    trapped code in its registers or, for user mode, in the exception frame
;    below the trap frame.
;
;    If the trapped code resumes with interrupts enabled, the interrupt
;    requests above the current IRQL are dispatched first, with interrupts
;    disabled until IRQL is raised to the level of a request. A user mode
;    trap then clears kernel mode alerted and delivers any pending user mode
;    APC at APC_LEVEL, reloads the nonvolatile state from the exception
;    frame and leaves the kernel stack empty.
;
;    The floating registers are loaded from the trap frame unless it is the
;    frame of a system service that nothing set a context in. The stack
;    pointer the code resumes on is the one in the trap frame, which a
;    context set in the frame may have changed: the last two registers are
;    loaded from below it.
;
;--

        NESTED_ENTRY KiTrapExit

        PROLOG_PUSH_TRAP_FRAME
        PROLOG_STACK_ALLOC ExceptionFrameLength + 16 ; the exception frame, and the old IRQL below it

10      msr     DAIFSet, #2
        ldr     w2, [sp, #TxTrapFrame + TrCpsr]
        tbnz    w2, #7, %F20                    ; resumed with interrupts disabled
        mrs     x0, TPIDR_EL1                   ; PCR
        ldr     w1, [x0, #PcInterruptRequest]
        ldrb    w0, [x0, #PcCurrentIrql]
        lsr     w1, w1, w0
        lsr     w1, w1, #1
        cbz     w1, %F20                        ; no request above the current IRQL
        mov     x1, x2                          ; resumed with interrupts enabled
        bl      KiDispatchInterruptRequest
        b       %B10

20      tst     w2, #0xf
        bne     %F40                            ; kernel mode

        mrs     x1, TPIDR_EL1                   ; user mode
        ldr     x1, [x1, #PcCurrentThread]
        strb    wzr, [x1, #ThAlerted]           ; clear kernel mode alerted
        add     x1, x1, #ThApcState
        ldrb    w3, [x1, #AsUserApcPending]
        cbz     w3, %F30

        mov     w0, #APC_LEVEL                  ; deliver the user mode APC
        mov     x1, sp                          ; old IRQL
        bl      KeRaiseIrql
        msr     DAIFClr, #2
        mov     w0, #UserMode
        add     x1, sp, #TxExceptionFrame       ; exception frame
        add     x2, sp, #TxTrapFrame            ; trap frame
        bl      KiDeliverApc
        ldrb    w0, [sp]
        bl      KeLowerIrql
        b       %B10

30      ldp     d14, d15, [sp, #TxExceptionFrame + ExD8 + 48] ; the user's nonvolatile state
        ldp     d12, d13, [sp, #TxExceptionFrame + ExD8 + 32]
        ldp     d10, d11, [sp, #TxExceptionFrame + ExD8 + 16]
        ldp     d8, d9, [sp, #TxExceptionFrame + ExD8]
        ldp     x27, x28, [sp, #TxExceptionFrame + ExX19 + 64]
        ldp     x25, x26, [sp, #TxExceptionFrame + ExX19 + 48]
        ldp     x23, x24, [sp, #TxExceptionFrame + ExX19 + 32]
        ldp     x21, x22, [sp, #TxExceptionFrame + ExX19 + 16]
        ldp     x19, x20, [sp, #TxExceptionFrame + ExX19]
        add     sp, sp, #TxTrapFrame
        mrs     x9, TPIDR_EL1                   ; in user mode x18 is the TEB, whatever the
        ldr     x9, [x9, #PcTeb]                ; context that is resumed says (a new thread's
        str     x9, [sp, #TrX18]                ; says zero)
        ldr     x9, [sp, #TrSp]
        msr     SP_EL0, x9
        add     x0, sp, #TrapFrameLength        ; the kernel stack is left empty
        b       %F50

40      add     sp, sp, #TxTrapFrame
        ldr     x0, [sp, #TrSp]                 ; the stack pointer to resume on

50      ldr     w9, [sp, #TrFaultStatus]
        lsr     w9, w9, #26
        cmp     w9, #EC_SVC
        beq     %F60                            ; the frame of a system service
        RESTORE_FLOATING_STATE
60      ldr     w9, [sp, #TrFpcr]
        msr     FPCR, x9
        ldr     w9, [sp, #TrFpsr]
        msr     FPSR, x9
        ldr     x9, [sp, #TrPc]
        msr     ELR_EL1, x9
        ldr     w9, [sp, #TrCpsr]
        msr     SPSR_EL1, x9
        ldr     x29, [sp, #TrFp]
        ldr     x30, [sp, #TrLr]
        ldr     x18, [sp, #TrX18]
        ldp     x16, x17, [sp, #TrX0 + 128]
        ldp     x14, x15, [sp, #TrX0 + 112]
        ldp     x12, x13, [sp, #TrX0 + 96]
        ldp     x10, x11, [sp, #TrX0 + 80]
        ldp     x8, x9, [sp, #TrX0 + 64]
        ldp     x6, x7, [sp, #TrX0 + 48]
        ldp     x4, x5, [sp, #TrX0 + 32]
        ldp     x2, x3, [sp, #TrX0 + 16]
        ldr     x1, [sp, #TrX0]                 ; x0 and x1 go below the stack pointer to resume on
        str     x1, [x0, #-16]
        ldr     x1, [sp, #TrX0 + 8]
        str     x1, [x0, #-8]
        sub     x0, x0, #16
        mov     sp, x0
        ldp     x0, x1, [sp], #16
        eret

        NESTED_END KiTrapExit

;++
;
; KiServiceInternal
;
; Routine Description:
;
;    A system service called in kernel mode, by the branch of a stub with
;    x16 = the service number and lr = the return address. A trap frame is
;    built below the stack pointer, as the trap of a service call in kernel
;    mode would be; the service returns to lr.
;
;--

        LEAF_ENTRY KiServiceInternal

        sub     sp, sp, #TrapFrameLength
        stp     x0, x1, [sp, #TrX0]
        stp     x2, x3, [sp, #TrX0 + 16]
        stp     x4, x5, [sp, #TrX0 + 32]
        stp     x6, x7, [sp, #TrX0 + 48]
        stp     x16, x17, [sp, #TrX0 + 128]
        str     x18, [sp, #TrX18]
        str     x29, [sp, #TrFp]
        str     x30, [sp, #TrLr]
        str     x30, [sp, #TrPc]
        add     x9, sp, #TrapFrameLength
        str     x9, [sp, #TrSp]
        mrs     x9, DAIF
        mov     w10, #PSR_MODE_EL1h
        orr     w9, w9, w10
        str     w9, [sp, #TrCpsr]
        mrs     x9, FPCR
        str     w9, [sp, #TrFpcr]
        mrs     x9, FPSR
        str     w9, [sp, #TrFpsr]
        movz    w9, #0x5400, lsl #16            ; (KI_SERVICE_FRAME_STATUS)
        str     w9, [sp, #TrFaultStatus]
        str     xzr, [sp, #TrFaultAddress]
        strb    wzr, [sp, #TrExceptionActive]
        strb    wzr, [sp, #TrOldIrql]
        str     xzr, [sp, #TrOnInterruptStack]
        msr     DAIFSet, #2
        mov     w17, #KernelMode
        b       KiSystemService

        LEAF_END KiServiceInternal

;++
;
; KiSystemService
;
; Routine Description:
;
;    The system service dispatcher, entered with interrupts disabled, sp =
;    the trap frame, w17 = the new previous mode and x16 = the service
;    number. The nonvolatile state is saved in the exception frame below the
;    trap frame, and the previous mode and the trap frame address of the
;    thread in the trap frame, which becomes the trap frame of the thread.
;    The service is called with interrupts as at the call, the arguments
;    passed in memory captured from the caller's stack below the exception
;    frame.
;
;    The bits of the service number above the number in a table select the
;    table in the thread's service descriptor table: the services of the
;    system and, for a GUI thread, those of Win32k. A number beyond the limit
;    of its table is invalid; if it is in the Win32k table, the thread is
;    first converted to a GUI thread, which switches it to a large kernel
;    stack, its frames moved with it, and the service dispatched again.
;    Before a Win32k service the GDI calls batched in the TEB are flushed.
;
;      x19 - trap frame
;      x20 - service descriptor
;      x21 - current thread
;      x22 - previous mode
;      x23 - service routine
;      x24 - bytes of arguments in memory
;      x25 - the offset of the descriptor in the table
;
;    The exception handler of the dispatcher, KiSystemServiceHandler,
;    completes the service with the status of an exception that the capture
;    of the arguments raises.
;
;--

        NESTED_ENTRY KiSystemService,, KiSystemServiceHandler

        PROLOG_EXCEPTION_FRAME
        PROLOG_STACK_ALLOC ServiceArguments

        add     x19, sp, #SsTrapFrame
        mrs     x9, TPIDR_EL1                   ; PCR
        ldr     x21, [x9, #PcCurrentThread]
        ldrb    w0, [x21, #ThPreviousMode]
        strb    w0, [x19, #TrPreviousMode]      ; save the old previous mode
        strb    w17, [x21, #ThPreviousMode]     ; set the new previous mode
        mov     w22, w17
        ldr     x0, [x21, #ThTrapFrame]
        str     x0, [x19, #TrTrapFrame]         ; save the old trap frame address
        ldr     w0, [x19, #TrCpsr]
        tbnz    w0, #7, KiSystemServiceRepeat
        msr     DAIFClr, #2                     ; interrupts as at the call

KiSystemServiceRepeat

        str     x19, [x21, #ThTrapFrame]        ; set the trap frame address
        ldr     x20, [x21, #ThServiceTable]
        lsr     w25, w16, #SERVICE_TABLE_SHIFT
        and     w25, w25, #SERVICE_TABLE_MASK   ; offset of the descriptor
        add     x20, x20, x25                   ; service descriptor
        and     w2, w16, #SERVICE_NUMBER_MASK   ; number in the table
        ldr     w3, [x20, #SdLimit]
        cmp     w2, w3
        bhs     %F50                            ; invalid service number
        ldr     x3, [x20, #SdBase]
        ldr     x23, [x3, x2, lsl #3]           ; service routine
        ldr     x3, [x20, #SdNumber]
        ldrb    w24, [x3, x2]                   ; bytes of arguments in memory
        cmp     w25, #SERVICE_TABLE_TEST
        bne     %F10                            ; not a Win32k service
        ldr     x0, [x21, #ThTeb]
        ldr     w0, [x0, #TeGdiBatchCount]
        cbz     w0, %F10                        ; no GDI calls batched
        ldr     x0, =KeGdiFlushUserBatch
        ldr     x0, [x0]
        blr     x0                              ; flush the GDI user batch

10      cbz     w24, %F40

;
; Capture the arguments passed in memory on the caller's stack, so the caller
; cannot change them after they are probed. A user stack outside the user
; region is replaced by the probe address, which faults.
;

        ldr     x3, [x19, #TrSp]
        cbz     w22, KiSystemServiceStartAddress
        ldr     x0, =MmUserProbeAddress
        ldr     x0, [x0]
        cmp     x3, x0
        csel    x3, x0, x3, hs

KiSystemServiceStartAddress

        mov     x0, sp
20      ldr     x1, [x3], #8
        str     x1, [x0], #8
        subs    w24, w24, #8
        bhi     %B20

KiSystemServiceEndAddress

40      ldp     x0, x1, [x19, #TrX0]            ; the arguments in registers
        ldp     x2, x3, [x19, #TrX0 + 16]
        ldp     x4, x5, [x19, #TrX0 + 32]
        ldp     x6, x7, [x19, #TrX0 + 48]
        blr     x23                             ; call the system service

;
; KiSystemServiceExit - store the completion status, count the call, restore
; the previous mode and the trap frame address of the thread, and return
; through the trap frame.
;

KiSystemServiceExit

        str     x0, [x19, #TrX0]
        msr     DAIFSet, #2
        mrs     x9, TPIDR_EL1                   ; PCR of the processor run on now
        ldr     x1, [x9, #PcPrcb]
        ldr     w2, [x1, #PbKeSystemCalls]
        add     w2, w2, #1
        str     w2, [x1, #PbKeSystemCalls]
        ldrb    w3, [x19, #TrPreviousMode]
        strb    w3, [x21, #ThPreviousMode]      ; restore the old previous mode
        ldr     x3, [x19, #TrTrapFrame]
        str     x3, [x21, #ThTrapFrame]         ; restore the old trap frame address
        add     sp, sp, #ServiceArguments
        POP_EXCEPTION_FRAME
        b       KiTrapExit

;
; The service number is beyond the limit of its table. A Win32k service
; converts the thread to a GUI thread and is dispatched again; the
; dispatcher's frames are then on the new stack.
;

50      cmp     w25, #SERVICE_TABLE_TEST
        bne     %F55                            ; not a Win32k service
        bl      PsConvertToGuiThread
        add     x19, sp, #SsTrapFrame           ; the trap frame, on the new stack
        ldr     x16, [x19, #TrX0 + 128]         ; the service number
        cbz     w0, KiSystemServiceRepeat       ; converted: dispatch the service

;
; An invalid service number completes with STATUS_INVALID_SYSTEM_SERVICE.
;

55      ldr     w0, =STATUS_INVALID_SYSTEM_SERVICE
        sxtw    x0, w0
        b       KiSystemServiceExit

        NESTED_END KiSystemService

        LTORG

;++
;
; NTSTATUS
; NtContinue (
;    IN PCONTEXT ContextRecord,
;    IN BOOLEAN TestAlert
;    )
;
; Routine Description:
;
;    This routine is called as a system service to continue execution after
;    an exception has occurred. Its function is to transfer information from
;    the specified context record into the trap frame that was built when the
;    system service was executed, which is the trap frame of the thread, and
;    the exception frame below it, and then exit the system as if an
;    exception had occurred.
;
; Return Value:
;
;    Normally there is no return from this routine. However, if the specified
;    context record is misaligned or is not accessible, then the appropriate
;    status code is returned.
;
;--

        NESTED_ENTRY NtContinue

        PROLOG_SAVE_REG_PAIR fp, lr, #-32!
        PROLOG_SAVE_REG_PAIR x19, x20, #16

        mov     w20, w1                         ; test alert
        mrs     x9, TPIDRRO_EL0                 ; current thread
        ldr     x19, [x9, #ThTrapFrame]         ; trap frame
        sub     x1, x19, #ExceptionFrameLength  ; exception frame
        mov     x2, x19
        bl      KiContinue                      ; transfer the context to the kernel frames
        cbnz    w0, %F20

;
; Restore the previous mode and the trap frame address of the thread from
; the trap frame, test alert if requested, and exit the system.
;

        mrs     x3, TPIDRRO_EL0                 ; current thread
        ldrb    w1, [x19, #TrPreviousMode]
        ldrb    w0, [x3, #ThPreviousMode]       ; previous mode
        strb    w1, [x3, #ThPreviousMode]       ; restore the previous mode of the thread
        ldr     x4, [x19, #TrTrapFrame]
        str     x4, [x3, #ThTrapFrame]          ; and its trap frame address
        cbz     w20, %F10
        bl      KeTestAlertThread               ; test alert for the previous mode
10      sub     x9, x19, #ExceptionFrameLength
        mov     sp, x9
        b       KiExceptionExit

;
; The context record is misaligned or not accessible.
;

20      EPILOG_RESTORE_REG_PAIR x19, x20, #16
        EPILOG_RESTORE_REG_PAIR fp, lr, #32!
        EPILOG_RETURN

        NESTED_END NtContinue

;++
;
; NTSTATUS
; NtRaiseException (
;    IN PEXCEPTION_RECORD ExceptionRecord,
;    IN PCONTEXT ContextRecord,
;    IN BOOLEAN FirstChance
;    )
;
; Routine Description:
;
;    This routine is called as a system service to raise an exception. The
;    exception can be raised as a first or second chance exception.
;
; Return Value:
;
;    Normally there is no return from this routine. However, if the specified
;    context record or exception record is misaligned or is not accessible,
;    then the appropriate status code is returned.
;
;--

        NESTED_ENTRY NtRaiseException

        PROLOG_SAVE_REG_PAIR fp, lr, #-32!
        PROLOG_SAVE_REG_PAIR x19, x20, #16

        mrs     x9, TPIDRRO_EL0                 ; current thread
        ldr     x19, [x9, #ThTrapFrame]         ; trap frame
        mov     w4, w2                          ; first chance
        sub     x2, x19, #ExceptionFrameLength  ; exception frame
        mov     x3, x19
        bl      KiRaiseException                ; marshall the arguments and dispatch
        cbnz    w0, %F10
        sub     x9, x19, #ExceptionFrameLength
        mov     sp, x9
        b       KiExceptionExit

10      EPILOG_RESTORE_REG_PAIR x19, x20, #16
        EPILOG_RESTORE_REG_PAIR fp, lr, #32!
        EPILOG_RETURN

        NESTED_END NtRaiseException

;++
;
; KiInterruptException
;
; Routine Description:
;
;    Entered with interrupts disabled and sp = the trap frame of an
;    interrupt. Every interrupt is above DISPATCH_LEVEL, so the HAL's
;    interrupt dispatcher runs on the interrupt stack: it is called through
;    PCR->InterruptRoutine[IRQ_VECTOR] with x0 = its address and x1 = the
;    trap frame, raises IRQL to the level of the interrupt it takes and
;    returns with interrupts disabled. The previous IRQL is then restored
;    and the interrupt returns through KiTrapExit, which dispatches the
;    requests it made, so it may end in a context switch.
;
;      x19 - trap frame
;      x20 - PCR
;      fp  - the frame record in the exception frame (fp and lr of the
;            interrupted code), by which the stack of the frames is found
;            again and the stack walked from the interrupt stack
;
;--

        NESTED_ENTRY KiInterruptException

        PROLOG_EXCEPTION_FRAME
        PROLOG_SAVE_REG_PAIR fp, lr, #ExFp

        add     x19, sp, #ExceptionFrameLength
        mrs     x20, TPIDR_EL1                  ; PCR
        ldrb    w0, [x20, #PcCurrentIrql]
        strb    w0, [x19, #TrOldIrql]
        ldr     w0, [x20, #PcOnInterruptStack]
        str     x0, [x19, #TrOnInterruptStack]
        mov     w1, #1
        str     w1, [x20, #PcOnInterruptStack]  ; set the stack indicator
        cbnz    w0, %F10                        ; already on the interrupt stack
        ldr     x0, [x20, #PcInitialStack]
        ldr     x1, [x20, #PcStackLimit]
        str     x0, [x20, #PcSavedInitialStack]
        str     x1, [x20, #PcSavedStackLimit]
        ldr     x0, [x20, #PcInterruptStack]
        mov     sp, x0
        str     x0, [x20, #PcInitialStack]
        mov     x1, #KERNEL_STACK_SIZE
        sub     x1, x0, x1
        str     x1, [x20, #PcStackLimit]

10      ldr     x0, [x20, #PcInterruptRoutine + IRQ_VECTOR * 8]
        mov     x1, x19
        blr     x0                              ; the HAL's interrupt dispatcher
        msr     DAIFSet, #2
        sub     x9, fp, #ExFp                   ; back on the stack of the frames
        mov     sp, x9
        ldr     x0, [x19, #TrOnInterruptStack]
        str     w0, [x20, #PcOnInterruptStack]  ; restore the stack indicator
        cbnz    w0, %F20
        ldr     x0, [x20, #PcSavedInitialStack]
        ldr     x1, [x20, #PcSavedStackLimit]
        str     x0, [x20, #PcInitialStack]      ; back on the thread stack
        str     x1, [x20, #PcStackLimit]

20      ldr     x0, [x20, #PcPrcb]
        ldr     w1, [x0, #PbInterruptCount]
        add     w1, w1, #1
        str     w1, [x0, #PbInterruptCount]
        ldrb    w0, [x19, #TrOldIrql]
        strb    w0, [x20, #PcCurrentIrql]       ; the IRQL of the interrupted code

        ldp     fp, lr, [sp, #ExFp]
        POP_EXCEPTION_FRAME
        b       KiTrapExit

        NESTED_END KiInterruptException

        END
