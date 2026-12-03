@ arm!32: the entry to and the exit from translated code, and the linker of blocks: Box86's arm_prolog.S,
@ arm_epilog.S and arm_next.S (third_party/box86/src/dynarec), kept in the ARM instruction set, in which the
@ translator's code is. The images of the port are Thumb-2 and their object format has no way to say "ARM
@ code", so this file is assembled apart (make-arm32lib.sh: for ELF, then taken as words into
@ stubs_bin.h); the processor copies the words into memory it can run at its start (cpu/glue.c) and reaches
@ the three routines through pointers. The call of LinkNext goes through a word filled in then.
        .syntax unified
        .arm
        .text
base:   .word   arm_prolog - base, arm_epilog - base, arm_epilog_fast - base, arm_next - base
        .word   linknext - base, end - base

@ arm_prolog(emu, block): r0 = the emulator, r1 = the code to enter
arm_prolog:
        push    {r4-r12, lr}
        vpush   {d8-d15}
        ldr     r4, [r0, #(8*4+2*4)]            @ the old xSPSave
        mov     r5, #0
        push    {r4-r5}
        str     sp, [r0, #(8*4+2*4)]
        ldm     r0, {r4-r12}                    @ the eight registers and the flags
        bx      r1

@ arm_epilog: r0 = the emulator, r4-r11 the registers, r12 the flags, r14 eip
arm_epilog:
        stm     r0, {r4-r12, r14}
arm_epilog_fast:
        ldr     sp, [r0, #(8*4+2*4)]
        pop     {r4, r5}
        str     r4, [r0, #(8*4+2*4)]
        vpop    {d8-d15}
        pop     {r4-r12, pc}

@ arm_next: r0 = the emulator, r1 = the x86 address to go on at; the word before it is the "no block" that
@ getDB reads through a jump table entry
        .word   0
arm_next:
        push    {r0, r1, r12, r14}
        ldr     r3, linknext
        blx     r3                              @ LinkNext(emu, addr, x2)
        mov     r3, r0
        pop     {r0, r1, r12, r14}
        bx      r3
linknext:
        .word   0
end:
