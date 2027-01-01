//
// debugstb.s: the breakpoints and the debug services of the kernel debugger
// (rtl\arm64\debugstb.asm). A debug service is an ebreak followed by the
// instruction without effect that says so (ntriscv64.w), with the code of the
// service in t0 and its arguments in a0 to a3; the trap handler continues
// after the ebreak.
//

#include "ksriscv64.h"
#include "kxriscv64.h"

        .macro  EMIT_DEBUG_SERVICE
        WIDE    ebreak
        .word   RISCV64_DEBUG_SERVICE_HINT
        .endm

//
// VOID DbgBreakPoint (VOID);
// VOID DbgUserBreakPoint (VOID);
//

        LEAF_ENTRY DbgBreakPoint
        ebreak
        ret
        LEAF_END DbgBreakPoint

        LEAF_ENTRY DbgUserBreakPoint
        ebreak
        ret
        LEAF_END DbgUserBreakPoint

//
// VOID DbgBreakPointWithStatus (IN ULONG Status);
//
//    The debugger looks at the status in a0 when it finds the breakpoint at
//    RtlpBreakWithStatusInstruction.
//

        LEAF_ENTRY DbgBreakPointWithStatus
        ALTERNATE_ENTRY RtlpBreakWithStatusInstruction
        ebreak
        ret
        LEAF_END DbgBreakPointWithStatus

//
// ULONG DebugPrompt (IN PSTRING Output, IN PSTRING Input);
//
//    Returns the length of what was typed.
//

        LEAF_ENTRY DebugPrompt
        lhu     a3, StrMaximumLength(a1)        // room for the input
        ld      a2, StrBuffer(a1)
        lhu     a1, StrLength(a0)               // length of the output
        ld      a0, StrBuffer(a0)
        li      t0, DEBUG_PROMPT_BREAKPOINT
        EMIT_DEBUG_SERVICE
        ret
        LEAF_END DebugPrompt

//
// VOID DebugService2 (IN PVOID Argument1, IN PVOID Argument2, IN ULONG Service);
//
//    The load and the unload of symbols, and a command string.
//

        LEAF_ENTRY DebugService2
        mv      t0, a2
        EMIT_DEBUG_SERVICE
        ret
        LEAF_END DebugService2

//
// NTSTATUS DebugPrint (IN PSTRING Output, IN ULONG ComponentId, IN ULONG Level);
//
//    Returns STATUS_BREAKPOINT if Control-C was typed at the debugger,
//    STATUS_DEVICE_NOT_CONNECTED if there is none, else STATUS_SUCCESS.
//

        LEAF_ENTRY DebugPrint
        mv      a3, a2                          // importance level
        mv      a2, a1                          // component id
        lhu     a1, StrLength(a0)               // length of the output
        ld      a0, StrBuffer(a0)
        li      t0, DEBUG_PRINT_BREAKPOINT
        EMIT_DEBUG_SERVICE
        ret
        LEAF_END DebugPrint
