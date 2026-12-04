;++
;
; Module Name:
;
;    callout.asm
;
; Abstract:
;
;    The call out from kernel mode to user mode, its return, and the switch
;    to a large kernel stack, for ARM64 (the 32-bit port's ke\arm\callout.asm,
;    KE\MIPS\CALLOUT.S).
;
;    A call out runs a user mode function on the thread's kernel stack below
;    the frame of the call out, the callout frame: it is the thread's initial
;    stack while the callback runs, so that the services and traps of the
;    callback build their frames below it, and its callback stack, where
;    NtCallbackReturn finds the state to return with. As the kernel enters
;    user mode only from a trap frame at the initial stack, the call out
;    exits to user mode as a system service does, from a trap frame below the
;    callout frame made from that of the current service, continuing at the
;    user callback dispatcher.
;
;--

#include "ksarm64.h"
#include "kxarm64.h"

        IMPORT  KeUserCallbackDispatcher
        IMPORT  KiTrapExit
        IMPORT  MmGrowKernelStack
        IMPORT  RtlMoveMemory

        TEXTAREA

;++
;
; NTSTATUS
; KiCallUserMode (
;    IN PVOID *OutputBuffer,
;    IN PULONG OutputLength
;    )
;
; Routine Description:
;
;    This function calls a user mode function: KeUserModeCallback has put the
;    user callout frame on the user stack, its address the user stack pointer
;    of the trap frame of the current system service.
;
;    The callout frame holds the nonvolatile state, the output arguments, the
;    trap frame and callback stack addresses of the thread, the floating
;    point control and the initial stack. The trap frame of the exit to user
;    mode is a copy of that of the service, continuing at
;    KeUserCallbackDispatcher, and below it the exception frame holds the
;    user's nonvolatile state from the exception frame of the service, from
;    where KiTrapExit loads it.
;
;    N.B. NtCallbackReturn returns to the caller of this function, with the
;         stack and the callout frame as this function leaves them.
;
;    N.B. This function returns to its caller itself only if the kernel stack
;         must be grown and cannot be.
;
; Arguments:
;
;    OutputBuffer (x0) - Supplies the address of the variable that receives
;        the address of the output buffer.
;
;    OutputLength (x1) - Supplies the address of the variable that receives
;        the length of the output buffer.
;
; Return Value:
;
;    The status of the callback, or that of the failed growth of the stack.
;
;--

        NESTED_ENTRY KiCallUserMode

        PROLOG_STACK_ALLOC CuFrameLength
        PROLOG_SAVE_REG_PAIR_NO_FP fp, lr, #CuFp
        PROLOG_SAVE_REG_PAIR x19, x20, #CuX19
        PROLOG_SAVE_REG_PAIR x21, x22, #CuX19 + 16
        PROLOG_SAVE_REG_PAIR x23, x24, #CuX19 + 32
        PROLOG_SAVE_REG_PAIR x25, x26, #CuX19 + 48
        PROLOG_SAVE_REG_PAIR x27, x28, #CuX19 + 64
        PROLOG_SAVE_REG_PAIR d8, d9, #CuD8
        PROLOG_SAVE_REG_PAIR d10, d11, #CuD8 + 16
        PROLOG_SAVE_REG_PAIR d12, d13, #CuD8 + 32
        PROLOG_SAVE_REG_PAIR d14, d15, #CuD8 + 48

        str     x0, [sp, #CuX0]                 ; output buffer address
        str     x1, [sp, #CuX1]                 ; output length address

;
; Grow the kernel stack if less than KERNEL_LARGE_STACK_COMMIT of it is left
; below the callout frame. The current thread is read from the thread
; register, which is the thread's own (not through the PCR, which is the
; processor's, with interrupts enabled).
;

        mrs     x21, TPIDRRO_EL0                ; current thread
        ldr     x0, [x21, #ThStackLimit]
        mov     x1, sp
        mov     x9, #KERNEL_LARGE_STACK_COMMIT
        sub     x1, x1, x9
        cmp     x1, x0
        bhs     %F10                            ; the stack is large enough
        mov     x0, sp
        bl      MmGrowKernelStack
        cbnz    w0, %F40                        ; the stack cannot be grown

;
; Save the state of the thread in the callout frame and build the frames of
; the exit to user mode, with interrupts disabled: the callout frame becomes
; the initial stack when they are complete.
;
;   x20 - PCR
;   x21 - current thread
;   x22 - trap frame of the service
;   x23 - callout frame
;   x24 - trap frame of the exit
;

10      msr     DAIFSet, #2
        mrs     x20, TPIDR_EL1                  ; PCR of the processor run on now
        ldr     x0, [x21, #ThStackLimit]
        str     x0, [x20, #PcStackLimit]        ; the stack limit, grown or not
        ldr     x22, [x21, #ThTrapFrame]
        ldr     x0, [x21, #ThCallbackStack]
        str     x0, [sp, #CuCbStk]              ; save the callback stack address
        str     x22, [sp, #CuTrFr]              ; save the trap frame address
        mrs     x0, FPCR
        str     x0, [sp, #CuFpcr]               ; save the floating point control
        ldr     x0, [x20, #PcInitialStack]
        str     x0, [sp, #CuInStk]              ; save the initial stack
        mov     x23, sp
        sub     x24, x23, #TrapFrameLength

        mov     x0, #0                          ; the trap frame of the service, but its floating registers
20      ldr     x1, [x22, x0]
        str     x1, [x24, x0]
        add     x0, x0, #8
        cmp     x0, #TrV
        blo     %B20
        ldr     x0, =KeUserCallbackDispatcher
        ldr     x0, [x0]
        str     x0, [x24, #TrPc]                ; continue at the user callback dispatcher
        strb    wzr, [x24, #TrExceptionActive]
        strb    wzr, [x24, #TrOldIrql]
        str     xzr, [x24, #TrFaultAddress]
        str     xzr, [x24, #TrTrapFrame]
        mov     w0, #UserMode
        strb    w0, [x24, #TrPreviousMode]

        sub     x2, x22, #ExceptionFrameLength  ; the user's nonvolatile state
        sub     x3, x24, #ExceptionFrameLength
        mov     x0, #0
30      ldr     x1, [x2, x0]
        str     x1, [x3, x0]
        add     x0, x0, #8
        cmp     x0, #ExceptionFrameLength
        blo     %B30

        str     x23, [x21, #ThCallbackStack]    ; the callout frame is the callback stack
        str     x23, [x21, #ThInitialStack]     ; and the initial stack
        str     x23, [x20, #PcInitialStack]
        mov     sp, x24
        b       KiTrapExit                      ; exit to user mode

;
; The kernel stack cannot be grown.
;

40      EPILOG_RESTORE_REG_PAIR d14, d15, #CuD8 + 48
        EPILOG_RESTORE_REG_PAIR d12, d13, #CuD8 + 32
        EPILOG_RESTORE_REG_PAIR d10, d11, #CuD8 + 16
        EPILOG_RESTORE_REG_PAIR d8, d9, #CuD8
        EPILOG_RESTORE_REG_PAIR x27, x28, #CuX19 + 64
        EPILOG_RESTORE_REG_PAIR x25, x26, #CuX19 + 48
        EPILOG_RESTORE_REG_PAIR x23, x24, #CuX19 + 32
        EPILOG_RESTORE_REG_PAIR x21, x22, #CuX19 + 16
        EPILOG_RESTORE_REG_PAIR x19, x20, #CuX19
        EPILOG_RESTORE_REG_PAIR fp, lr, #CuFp
        EPILOG_STACK_FREE CuFrameLength
        EPILOG_RETURN

        NESTED_END KiCallUserMode

        LTORG

;++
;
; NTSTATUS
; NtCallbackReturn (
;    IN PVOID OutputBuffer OPTIONAL,
;    IN ULONG OutputLength,
;    IN NTSTATUS Status
;    )
;
; Routine Description:
;
;    This function returns from a user mode callback to the caller of
;    KiCallUserMode: the output buffer address and length are stored for it,
;    the state of the thread is restored from the callout frame, and the
;    stack trimmed to the callout frame, which is released as KiCallUserMode
;    releases it. The frames of this service are left behind.
;
; Arguments:
;
;    OutputBuffer (x0) - Supplies the address of an output buffer.
;
;    OutputLength (w1) - Supplies the length of the output buffer.
;
;    Status (w2) - Supplies the status returned to the caller of the
;        callback.
;
; Return Value:
;
;    STATUS_NO_CALLBACK_ACTIVE if no callback is active; otherwise there is no
;    return and Status is returned to the caller of the callback.
;
;--

        LEAF_ENTRY NtCallbackReturn

        mrs     x3, TPIDRRO_EL0                 ; current thread (not through the PCR)
        ldr     x9, [x3, #ThCallbackStack]
        cbz     x9, %F10                        ; no callback is active
        ldr     x4, [x9, #CuX0]
        str     x0, [x4]                        ; store the output buffer address
        ldr     x4, [x9, #CuX1]
        str     w1, [x4]                        ; store the output buffer length
        ldr     x4, [x9, #CuTrFr]
        str     x4, [x3, #ThTrapFrame]          ; restore the trap frame address
        ldr     x4, [x9, #CuCbStk]
        str     x4, [x3, #ThCallbackStack]      ; restore the callback stack address
        ldr     x4, [x9, #CuFpcr]
        msr     FPCR, x4                        ; restore the floating point control
        sxtw    x0, w2                          ; the status of the callback
        ldr     x4, [x9, #CuInStk]
        mrs     x1, DAIF
        msr     DAIFSet, #2
        mrs     x5, TPIDR_EL1                   ; PCR of the processor run on now
        str     x4, [x3, #ThInitialStack]       ; restore the initial stack
        str     x4, [x5, #PcInitialStack]
        mov     sp, x9                          ; trim the stack to the callout frame
        msr     DAIF, x1
        ldp     d14, d15, [sp, #CuD8 + 48]      ; return as KiCallUserMode
        ldp     d12, d13, [sp, #CuD8 + 32]
        ldp     d10, d11, [sp, #CuD8 + 16]
        ldp     d8, d9, [sp, #CuD8]
        ldp     x27, x28, [sp, #CuX19 + 64]
        ldp     x25, x26, [sp, #CuX19 + 48]
        ldp     x23, x24, [sp, #CuX19 + 32]
        ldp     x21, x22, [sp, #CuX19 + 16]
        ldp     x19, x20, [sp, #CuX19]
        ldp     fp, lr, [sp, #CuFp]
        add     sp, sp, #CuFrameLength
        ret

10      ldr     w0, =STATUS_NO_CALLBACK_ACTIVE
        ret

        LEAF_END NtCallbackReturn

        LTORG

;++
;
; PVOID
; KeSwitchKernelStack (
;    IN PVOID StackBase,
;    IN PVOID StackLimit
;    )
;
; Routine Description:
;
;    This function switches the current thread to the specified (large)
;    kernel stack: the old stack, from the stack pointer to its base, is
;    copied to the top of the new one, and the trap frame address of the
;    thread and the stack pointer are moved with it.
;
;    Compiled code keeps a chain of frame records on the stack, each with the
;    frame pointer of the caller: the chain is moved too, from this routine's
;    record up to the trap frame of the thread, where kernel mode was
;    entered. (A record is followed only upwards and only below the trap
;    frame: the frame pointer at the entry is the user's and may be
;    anything.)
;
;    N.B. Nothing else on the stack may hold the address of something on the
;         stack.
;
; Arguments:
;
;    StackBase (x0) - Supplies the base of the new kernel stack.
;
;    StackLimit (x1) - Supplies the limit of the new kernel stack.
;
; Return Value:
;
;    The base of the old kernel stack.
;
;--

        NESTED_ENTRY KeSwitchKernelStack

        PROLOG_SAVE_REG_PAIR fp, lr, #-64!
        PROLOG_SAVE_REG_PAIR x19, x20, #16
        PROLOG_SAVE_REG_PAIR x21, x22, #32
        PROLOG_SAVE_REG_PAIR x23, x24, #48

        mov     x19, x0                         ; new stack base
        mov     x20, x1                         ; new stack limit
        mrs     x21, TPIDRRO_EL0                ; current thread (not through the PCR)
        ldr     x22, [x21, #ThStackBase]        ; old stack base
        sub     x23, x19, x22                   ; the displacement of the stack
        ldr     x24, [x21, #ThTrapFrame]        ; old trap frame address
        add     x0, x24, x23
        str     x0, [x21, #ThTrapFrame]         ; move the trap frame address
        mov     x1, sp                          ; copy the stack to the new one
        add     x0, x1, x23
        sub     x2, x22, x1
        bl      RtlMoveMemory

        mov     x0, fp                          ; this routine's frame record, on the old stack
10      add     x2, x0, x23                     ; the record on the new stack
        ldr     x1, [x2]                        ; the frame pointer it holds
        cmp     x1, x0
        bls     %F20                            ; not above this record
        cmp     x1, x24
        bhs     %F20                            ; not below the trap frame
        add     x3, x1, x23
        str     x3, [x2]                        ; move it
        mov     x0, x1
        b       %B10

20      mrs     x12, DAIF
        msr     DAIFSet, #2
        mrs     x0, TPIDR_EL1                   ; PCR of the processor run on now
        str     x19, [x21, #ThInitialStack]
        str     x19, [x21, #ThStackBase]
        str     x20, [x21, #ThStackLimit]
        mov     w1, #1
        strb    w1, [x21, #ThLargeStack]
        str     x19, [x0, #PcInitialStack]
        str     x20, [x0, #PcStackLimit]
        add     fp, fp, x23
        mov     sp, fp                          ; switch to the new stack
        msr     DAIF, x12
        mov     x0, x22

        EPILOG_RESTORE_REG_PAIR x23, x24, #48
        EPILOG_RESTORE_REG_PAIR x21, x22, #32
        EPILOG_RESTORE_REG_PAIR x19, x20, #16
        EPILOG_RESTORE_REG_PAIR fp, lr, #64!
        EPILOG_RETURN

        NESTED_END KeSwitchKernelStack

        END
