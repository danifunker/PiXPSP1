; olecall_.asm: _AfxDispatchCall of the MFC library for ARM, by which CCmdTarget::CallMemberFunc
; calls a member function of an automation object with the arguments it has laid out
; (oledisp1.cpp: PushStackArgs). Each processor has its own (olecall.cpp has the x86 one, Visual
; C++ 6.0 an assembly source for each of the others); this is the port's.
;
;   DWORD AFXAPI _AfxDispatchCall(AFX_PMSG pfn, void* pArgs, UINT nSizeArgs)
;
;   r0  the function
;   r1  the arguments as the function takes them: the first 16 bytes are r0-r3 (the this pointer
;       first), the rest goes on the stack; after them, at pArgs + nSizeArgs, 64 bytes that are
;       s0-s15 (d0-d7), where the floating point arguments are
;   r2  the size of the arguments, 16 at least, a multiple of 8
;
; The result is the function's own, in r0, r0/r1 or s0/d0: CallMemberFunc calls this through a
; pointer of the type of the result. A frame of its own (not the jump with the stack pointer moved
; that the other RISC versions are), so that an exception of the function unwinds through it.

#include "kxarm.h"

        TEXTAREA

        NESTED_ENTRY _AfxDispatchCall
        PROLOG_PUSH {r4, r5, r11, lr}
        PROLOG_STACK_SAVE r11

        mov     r12, r0                         ; the function
        mov     r4, r1                          ; the arguments
        add     r5, r1, r2                      ; their end: the floating point registers
        vldm    r5, {s0-s15}
        subs    r3, r2, #16                     ; the bytes that go on the stack
        ble     %F1
        add     r3, r3, #7
        bic     r3, r3, #7
        add     r5, r4, #16
        add     r5, r5, r3                      ; their end
2       ldr     r0, [r5, #-4]!                  ; pushed from the last down
        str     r0, [sp, #-4]!
        subs    r3, r3, #4
        bgt     %B2
1
        ldm     r4, {r0-r3}                     ; the arguments in registers
        blx     r12

        EPILOG_STACK_RESTORE r11
        EPILOG_POP {r4, r5, r11, pc}
        NESTED_END _AfxDispatchCall

        END
