// arm!32: the routines of the processor library that have to be in assembler (Thumb-2, as the images of
// the port; assembled by clang for COFF).
        .syntax unified
        .thumb
        .text

        .macro FUNC name
        .globl  \name
        .def    \name
        .scl    2
        .type   32
        .endef
        .p2align 2
        .thumb_func
\name:
        .endm

// A32U32 Arm32SystemService(Number, RegArgs, StackArgs, StackCount, X86Sp, SavedSp)
//   r12 = Number and svc #1, as a stub of ntdll (kernel/ke/arm/services.stb); RegArgs points to four
//   words for r0-r3, StackCount words at StackArgs go on the stack. The stack pointer for the call is put
//   below X86Sp: what the kernel builds on the user stack during the call (a callback of win32k, an APC)
//   lies below everything the x86 program has on its own stack, as on x86, and what runs then may use the
//   stack this routine was called on from *SavedSp down.
FUNC Arm32SystemService
        push    {r4-r11, lr}
        ldr     r7, [sp, #36]                   // X86Sp
        ldr     r5, [sp, #40]                   // SavedSp
        mov     r4, sp
        str     r4, [r5]
        mov     r12, r0
        sub     r7, r7, r3, lsl #2
        bic     r7, r7, #7
        mov     sp, r7
        mov     r9, r7
1:      cbz     r3, 2f
        ldr     r10, [r2], #4
        str     r10, [r9], #4
        subs    r3, r3, #1
        b       1b
2:      ldr     r0, [r1]
        ldr     r2, [r1, #8]
        ldr     r3, [r1, #12]
        ldr     r1, [r1, #4]
        svc     #1
        mov     sp, r4
        pop     {r4-r11, pc}

// void Arm32SwitchStack(Argument, Stack, Function): Function(Argument) on Stack; no return
FUNC Arm32SwitchStack
        bic     r1, r1, #7
        mov     sp, r1
        movs    r7, #0
        mov     r11, r7
        mov     lr, r7
        blx     r2
        udf     #0xfe

// int pixp_setjmp(buf); void pixp_longjmp(buf, value): r4-r11, sp, lr, d8-d15
FUNC pixp_setjmp
        mov     r12, sp
        stmia   r0!, {r4-r11}
        str     r12, [r0], #4
        str     lr, [r0], #4
        vstmia  r0, {d8-d15}
        movs    r0, #0
        bx      lr

FUNC pixp_longjmp
        ldmia   r0!, {r4-r11}
        ldr     r12, [r0], #4
        ldr     lr, [r0], #4
        vldmia  r0, {d8-d15}
        mov     sp, r12
        movs    r0, r1
        it      eq
        moveq   r0, #1
        bx      lr
