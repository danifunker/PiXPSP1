/*++

Module Name:

    genriscv64.c

Abstract:

    This module generates the structure offsets and constants the RISC-V 64
    assembly of the kernel and of the run-time library uses, as
    ke\arm64\genarm64.c does: it is compiled to an assembly listing, and each
    constant becomes a #define of ksriscv64.h (build/make-ksarm.sh).

--*/

#include "ntos.h"
#include "nturtl.h"

#define DEF(Name, Value) const ULONG64 KsArm_##Name = (ULONG64)(Value)
#define OFF(Name, Type, Field) DEF(Name, FIELD_OFFSET(Type, Field))

//
// The context record is the one the unwinder and its tests were made with,
// and the frames are a multiple of 16 bytes, as the stack they are on.
//

C_ASSERT(sizeof(CONTEXT) == 0x230 && FIELD_OFFSET(CONTEXT, Pc) == 8 && FIELD_OFFSET(CONTEXT, F) == 0x108);
C_ASSERT((sizeof(KTRAP_FRAME) & 15) == 0 && (sizeof(KEXCEPTION_FRAME) & 15) == 0);
C_ASSERT((sizeof(KCALLOUT_FRAME) & 15) == 0 && (sizeof(UCALLOUT_FRAME) & 15) == 0);

//
// The PCR: what assembly reads through tp is within the reach of a load.
//

C_ASSERT(FIELD_OFFSET(KPCR, Self) < 2048);

    DEF(APC_LEVEL, APC_LEVEL);
    DEF(DISPATCH_LEVEL, DISPATCH_LEVEL);
    DEF(KERNEL_STACK_SIZE, KERNEL_STACK_SIZE);
    DEF(PAGE_SIZE, PAGE_SIZE);

    DEF(DEBUG_PRINT_BREAKPOINT, DEBUG_PRINT_BREAKPOINT);
    DEF(DEBUG_PROMPT_BREAKPOINT, DEBUG_PROMPT_BREAKPOINT);
    DEF(RISCV64_DEBUG_SERVICE_HINT, RISCV64_TRAP_HINT(RISCV64_DEBUG_SERVICE));
    DEF(RISCV64_FASTFAIL_HINT, RISCV64_TRAP_HINT(RISCV64_FASTFAIL));

    DEF(STATUS_SUCCESS, STATUS_SUCCESS);
    DEF(STATUS_BAD_STACK, STATUS_BAD_STACK);
    DEF(STATUS_UNWIND_CONSOLIDATE, STATUS_UNWIND_CONSOLIDATE);
    DEF(STATUS_LONGJUMP, STATUS_LONGJUMP);

    OFF(StrLength, STRING, Length);
    OFF(StrMaximumLength, STRING, MaximumLength);
    OFF(StrBuffer, STRING, Buffer);

    OFF(CxContextFlags, CONTEXT, ContextFlags);
    OFF(CxFcsr, CONTEXT, Fcsr);
    OFF(CxPc, CONTEXT, Pc);
    OFF(CxRa, CONTEXT, Ra);
    OFF(CxSp, CONTEXT, Sp);
    OFF(CxGp, CONTEXT, Gp);
    OFF(CxTp, CONTEXT, Tp);
    OFF(CxT0, CONTEXT, T0);
    OFF(CxT1, CONTEXT, T1);
    OFF(CxT2, CONTEXT, T2);
    OFF(CxFp, CONTEXT, Fp);
    OFF(CxS1, CONTEXT, S1);
    OFF(CxA0, CONTEXT, A0);
    OFF(CxS2, CONTEXT, S2);
    OFF(CxT3, CONTEXT, T3);
    OFF(CxF, CONTEXT, F);
    OFF(CxReserved, CONTEXT, Reserved);
    DEF(ContextFrameLength, CONTEXT_LENGTH);
    DEF(CONTEXT_FULL, CONTEXT_FULL);
    DEF(CONTEXT_UNWOUND_TO_CALL, CONTEXT_UNWOUND_TO_CALL);

    OFF(DcControlPc, DISPATCHER_CONTEXT, ControlPc);
    OFF(DcImageBase, DISPATCHER_CONTEXT, ImageBase);
    OFF(DcFunctionEntry, DISPATCHER_CONTEXT, FunctionEntry);
    OFF(DcEstablisherFrame, DISPATCHER_CONTEXT, EstablisherFrame);
    OFF(DcTargetPc, DISPATCHER_CONTEXT, TargetPc);
    OFF(DcContextRecord, DISPATCHER_CONTEXT, ContextRecord);
    OFF(DcLanguageHandler, DISPATCHER_CONTEXT, LanguageHandler);
    OFF(DcHandlerData, DISPATCHER_CONTEXT, HandlerData);
    OFF(DcHistoryTable, DISPATCHER_CONTEXT, HistoryTable);

    OFF(ErExceptionFlags, EXCEPTION_RECORD, ExceptionFlags);
    DEF(EXCEPTION_UNWIND, EXCEPTION_UNWIND);
    DEF(ExceptionContinueSearch, ExceptionContinueSearch);
    DEF(ExceptionNestedException, ExceptionNestedException);
    DEF(ExceptionCollidedUnwind, ExceptionCollidedUnwind);

    OFF(TeStackBase, TEB, NtTib.StackBase);
    OFF(TeStackLimit, TEB, NtTib.StackLimit);

    OFF(PcCurrentThread, KPCR, CurrentThread);
    OFF(PcCurrentIrql, KPCR, CurrentIrql);
    OFF(PcTrapScratch, KPCR, TrapScratch);
    OFF(PcInitialStack, KPCR, InitialStack);
    OFF(PcStackLimit, KPCR, StackLimit);
    OFF(PcSelf, KPCR, Self);
