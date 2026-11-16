;++
;
; Module Name:
;
;    debugstb.asm
;
; Abstract:
;
;    The debug service stubs: the ARM port of RTL\MIPS\DEBUGSTB.S. Each puts the
;    debug service code in r12 and executes the debug service instruction (the
;    THUMB_DEBUG_SERVICE undefined opcode); the kernel debugger, or its stub when
;    none is attached, services it and resumes after it.
;
;--

#include "ksarm.h"
#include "kxarm.h"

        TEXTAREA

        LEAF_ENTRY DbgBreakPoint
        mov     r12, #DEBUG_STOP_BREAKPOINT
        EMIT_DEBUG_SERVICE
        bx      lr
        LEAF_END DbgBreakPoint

;
; VOID DbgBreakPointWithStatus(IN ULONG Status) - DbgBreakPoint with a status
; in r0 for the debugger. RtlpBreakWithStatusInstruction is its debug service
; instruction, whose address the kernel debugger reports (kd\kdapi.c), so that
; the debugger knows the stop and reads the status.
;

        LEAF_ENTRY DbgBreakPointWithStatus
        mov     r12, #DEBUG_STOP_BREAKPOINT
        ALTERNATE_ENTRY RtlpBreakWithStatusInstruction
        EMIT_DEBUG_SERVICE
        bx      lr
        LEAF_END DbgBreakPointWithStatus

        LEAF_ENTRY DbgUserBreakPoint
        mov     r12, #DEBUG_STOP_BREAKPOINT
        EMIT_DEBUG_SERVICE
        bx      lr
        LEAF_END DbgUserBreakPoint

;
; ULONG DebugPrompt(IN PSTRING Output, IN PSTRING Input)
;

        LEAF_ENTRY DebugPrompt
        ldrh    r3, [r1, #StrMaximumLength]     ; maximum length of input string
        ldr     r2, [r1, #StrBuffer]            ; address of input string
        ldrh    r1, [r0, #StrLength]            ; length of output string
        ldr     r0, [r0, #StrBuffer]            ; address of output string
        mov     r12, #DEBUG_PROMPT_BREAKPOINT
        EMIT_DEBUG_SERVICE
        bx      lr
        LEAF_END DebugPrompt

;
; VOID DebugService2(IN PVOID Arg1, IN PVOID Arg2, IN ULONG Service): the
; debug services of NT 5 with two arguments (load and unload symbols, command
; string: rtl\debug.c), the service in r2.
;

        LEAF_ENTRY DebugService2
        mov     r12, r2
        EMIT_DEBUG_SERVICE
        bx      lr
        LEAF_END DebugService2

;
; NTSTATUS DebugPrint(IN PSTRING Output, IN ULONG ComponentId, IN ULONG Level)
;

        LEAF_ENTRY DebugPrint
        mov     r3, r2                          ; importance level
        mov     r2, r1                          ; component id
        ldrh    r1, [r0, #StrLength]            ; length of output string
        ldr     r0, [r0, #StrBuffer]            ; address of output string
        mov     r12, #DEBUG_PRINT_BREAKPOINT
        EMIT_DEBUG_SERVICE
        bx      lr
        LEAF_END DebugPrint

        END
