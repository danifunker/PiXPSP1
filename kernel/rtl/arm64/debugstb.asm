;++
;
; Module Name:
;
;    debugstb.asm
;
; Abstract:
;
;    This module implements the kernel debugger breakpoint and debug service
;    stubs (the ARM64 analog of rtl\amd64\debugstb.asm). A debug service is
;    the trap ARM64_DEBUG_SERVICE with the code of the service in x16 and its
;    arguments in x0 to x3; the trap handler continues after the trap.
;
;--

#include "ksarm64.h"
#include "kxarm64.h"

        TEXTAREA

;++
;
; VOID
; DbgBreakPoint (
;    VOID
;    )
;
; Routine Description:
;
;    This function executes a breakpoint instruction.
;
;--

        LEAF_ENTRY DbgBreakPoint
        EMIT_BREAKPOINT
        ret
        LEAF_END DbgBreakPoint

;++
;
; VOID
; DbgBreakPointWithStatus (
;    IN ULONG Status
;    )
;
; Routine Description:
;
;    This function executes a breakpoint instruction with a status code in
;    x0, which the debugger examines.
;
;--

        LEAF_ENTRY DbgBreakPointWithStatus
        ALTERNATE_ENTRY RtlpBreakWithStatusInstruction
        EMIT_BREAKPOINT
        ret
        LEAF_END DbgBreakPointWithStatus

;++
;
; VOID
; DbgUserBreakPoint (
;    VOID
;    )
;
; Routine Description:
;
;    This function executes a breakpoint instruction: the breakpoint of a
;    user mode debugger.
;
;--

        LEAF_ENTRY DbgUserBreakPoint
        EMIT_BREAKPOINT
        ret
        LEAF_END DbgUserBreakPoint

;++
;
; ULONG
; DebugPrompt (
;    IN PSTRING Output,
;    IN PSTRING Input
;    )
;
; Routine Description:
;
;    This function executes a debug prompt service.
;
; Arguments:
;
;    Output (x0) - Supplies a pointer to the output string descriptor.
;
;    Input (x1) - Supplies a pointer to the input string descriptor.
;
; Return Value:
;
;    The length of the input string is returned as the function value.
;
;--

        LEAF_ENTRY DebugPrompt
        ldrh    w3, [x1, #StrMaximumLength]     ; maximum length of input string
        ldr     x2, [x1, #StrBuffer]            ; address of input string
        ldrh    w1, [x0, #StrLength]            ; length of output string
        ldr     x0, [x0, #StrBuffer]            ; address of output string
        mov     x16, #DEBUG_PROMPT_BREAKPOINT
        EMIT_DEBUG_SERVICE
        ret
        LEAF_END DebugPrompt

;++
;
; VOID
; DebugService2 (
;    IN PVOID Argument1,
;    IN PVOID Argument2,
;    IN ULONG Service
;    )
;
; Routine Description:
;
;    This function executes a debug service with two arguments (the load and
;    the unload of symbols, a command string).
;
;--

        LEAF_ENTRY DebugService2
        mov     x16, x2
        EMIT_DEBUG_SERVICE
        ret
        LEAF_END DebugService2

;++
;
; NTSTATUS
; DebugPrint (
;    IN PSTRING Output,
;    IN ULONG ComponentId,
;    IN ULONG Level
;    )
;
; Routine Description:
;
;    This function executes a debug print service.
;
; Return Value:
;
;    The status of the service: STATUS_BREAKPOINT if the user typed a
;    Control-C at the debugger, STATUS_DEVICE_NOT_CONNECTED if there is no
;    debugger, STATUS_SUCCESS otherwise.
;
;--

        LEAF_ENTRY DebugPrint
        mov     x3, x2                          ; importance level
        mov     x2, x1                          ; component id
        ldrh    w1, [x0, #StrLength]            ; length of output string
        ldr     x0, [x0, #StrBuffer]            ; address of output string
        mov     x16, #DEBUG_PRINT_BREAKPOINT
        EMIT_DEBUG_SERVICE
        ret
        LEAF_END DebugPrint

        END
