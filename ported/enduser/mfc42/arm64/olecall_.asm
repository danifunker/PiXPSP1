; olecall_.asm: _AfxDispatchCall of the MFC library for ARM64, by which CCmdTarget::CallMemberFunc
; calls a member function of an automation object with the arguments it has laid out
; (oledisp1.cpp: PushStackArgs). Each processor has its own (olecall.cpp has the x86 one, Visual
; C++ 6.0 an assembly source for each of the others, the port arm\olecall_.asm); this is the
; port's for ARM64.
;
;   DWORD_PTR AFXAPI _AfxDispatchCall(AFX_PMSG pfn, void* pArgs, UINT nSizeArgs)
;
;   x0  the function
;   x1  the arguments as the function takes them: the first 64 bytes are x0-x7 (the this pointer
;       first), the rest goes on the stack; after them, at pArgs + nSizeArgs, 64 bytes that are
;       d0-d7, where the floating point arguments are (a float in the low half of its register),
;       and 8 bytes that are x8, the address of a result returned in memory that is not passed
;       as an argument (a VARIANT)
;   w2  the size of the arguments, 64 at least, a multiple of 8
;
; The result is the function's own, in x0 or d0: CallMemberFunc calls this through a pointer of
; the type of the result. A frame of its own, so that an exception of the function unwinds
; through it.

#include "ksarm64.h"
#include "kxarm64.h"

        TEXTAREA

        NESTED_ENTRY _AfxDispatchCall

        PROLOG_SAVE_REG_PAIR fp, lr, #-32!      ; (sets fp)
        PROLOG_SAVE_REG_PAIR x19, x20, #16

        mov     x16, x0                         ; the function
        mov     x19, x1                         ; the arguments
        mov     w2, w2                          ; their size, zero extended
        add     x9, x1, x2                      ; their end: the floating point registers
        ldp     d0, d1, [x9]
        ldp     d2, d3, [x9, #16]
        ldp     d4, d5, [x9, #32]
        ldp     d6, d7, [x9, #48]
        ldr     x8, [x9, #64]                   ; and the address of a result in memory
        subs    x10, x2, #64                    ; the bytes that go on the stack
        ble     %F1
        add     x10, x10, #15                   ; the stack stays aligned on 16
        bic     x10, x10, #15
        sub     sp, sp, x10
        mov     x11, sp
        add     x12, x19, #64
2       ldr     x13, [x12], #8                  ; copied from the first up (the eight bytes a
        str     x13, [x11], #8                  ; rounding adds are of the register image)
        subs    x10, x10, #8
        bgt     %B2
1
        ldp     x0, x1, [x19]                   ; the arguments in registers
        ldp     x2, x3, [x19, #16]
        ldp     x4, x5, [x19, #32]
        ldp     x6, x7, [x19, #48]
        blr     x16

        EPILOG_STACK_RESTORE                    ; sp from fp
        EPILOG_RESTORE_REG_PAIR x19, x20, #16
        EPILOG_RESTORE_REG_PAIR fp, lr, #32!
        EPILOG_RETURN

        NESTED_END _AfxDispatchCall

        END
