# hal.s: the HAL as the build made it, in the test program (test.c).
        .section .rdata,"dr"
        .globl HalFile
        .globl HalFileEnd
        .p2align 4
HalFile:
        .incbin "hal.dll"
HalFileEnd:
        .byte 0
