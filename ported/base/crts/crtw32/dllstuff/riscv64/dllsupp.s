//++
//
// Module Name:
//
//    dllsupp.s
//
// Abstract:
//
//    The symbols a program names that uses floating point (arm64\dllsupp.asm).
//
//--

        .data
        .p2align 2
        .globl  _fltused
        .globl  _ldused
_fltused:
        .word   0x9876
_ldused:
        .word   0x9876
