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
    OFF(DcScopeIndex, DISPATCHER_CONTEXT, ScopeIndex);

    OFF(ErExceptionCode, EXCEPTION_RECORD, ExceptionCode);
    OFF(ErExceptionFlags, EXCEPTION_RECORD, ExceptionFlags);
    OFF(ErExceptionRecord, EXCEPTION_RECORD, ExceptionRecord);
    OFF(ErExceptionAddress, EXCEPTION_RECORD, ExceptionAddress);
    OFF(ErNumberParameters, EXCEPTION_RECORD, NumberParameters);
    DEF(EXCEPTION_NONCONTINUABLE, EXCEPTION_NONCONTINUABLE);
    DEF(EXCEPTION_UNWIND, EXCEPTION_UNWIND);
    DEF(ExceptionContinueSearch, ExceptionContinueSearch);
    DEF(ExceptionNestedException, ExceptionNestedException);
    DEF(ExceptionCollidedUnwind, ExceptionCollidedUnwind);

    OFF(TeStackBase, TEB, NtTib.StackBase);
    OFF(TeStackLimit, TEB, NtTib.StackLimit);
    OFF(TeFiberData, TEB, NtTib.FiberData);
    OFF(FbFiberData, FIBER, FiberData);
    OFF(FbStackBase, FIBER, StackBase);
    OFF(FbStackLimit, FIBER, StackLimit);
    OFF(FbDeallocationStack, FIBER, DeallocationStack);
    OFF(FbFiberContext, FIBER, FiberContext);
    OFF(TeDeallocationStack, TEB, DeallocationStack);

    OFF(PcCurrentThread, KPCR, CurrentThread);
    OFF(PcCurrentIrql, KPCR, CurrentIrql);
    OFF(PcTrapScratch, KPCR, TrapScratch);
    OFF(PcInitialStack, KPCR, InitialStack);
    OFF(PcStackLimit, KPCR, StackLimit);
    OFF(PcSelf, KPCR, Self);

    //
    // What the traps, the system services and the interrupts use (trap.s).
    //

    OFF(PcPrcb, KPCR, Prcb);
    OFF(PcTeb, KPCR, Teb);
    OFF(PcInterruptRoutine, KPCR, InterruptRoutine);
    OFF(PcInterruptRequest, KPCR, InterruptRequest);
    OFF(PcOnInterruptStack, KPCR, OnInterruptStack);
    OFF(PcSavedInitialStack, KPCR, SavedInitialStack);
    OFF(PcSavedStackLimit, KPCR, SavedStackLimit);
    OFF(PcInterruptStack, KPCR, InterruptStack);
    OFF(PcPanicStack, KPCR, PanicStack);
    OFF(PbInterruptCount, KPRCB, InterruptCount);
    OFF(PbKeSystemCalls, KPRCB, KeSystemCalls);
    OFF(TrPc, KTRAP_FRAME, Pc);
    OFF(TrRa, KTRAP_FRAME, Ra);
    OFF(TrSp, KTRAP_FRAME, Sp);
    OFF(TrGp, KTRAP_FRAME, Gp);
    OFF(TrTp, KTRAP_FRAME, Tp);
    OFF(TrT0, KTRAP_FRAME, T0);
    OFF(TrFp, KTRAP_FRAME, Fp);
    OFF(TrA0, KTRAP_FRAME, A0);
    OFF(TrT3, KTRAP_FRAME, T3);
    OFF(TrFaultAddress, KTRAP_FRAME, FaultAddress);
    OFF(TrCause, KTRAP_FRAME, Cause);
    OFF(TrSstatus, KTRAP_FRAME, Sstatus);
    OFF(TrFcsr, KTRAP_FRAME, Fcsr);
    OFF(TrExceptionActive, KTRAP_FRAME, ExceptionActive);
    OFF(TrPreviousMode, KTRAP_FRAME, PreviousMode);
    OFF(TrOldIrql, KTRAP_FRAME, OldIrql);
    OFF(TrOnInterruptStack, KTRAP_FRAME, u.OnInterruptStack);
    OFF(TrTrapFrame, KTRAP_FRAME, u.TrapFrame);
    OFF(TrF, KTRAP_FRAME, F);
    DEF(TrapFrameLength, KTRAP_FRAME_LENGTH);
    OFF(ExFs, KEXCEPTION_FRAME, Fs);
    OFF(ExS1, KEXCEPTION_FRAME, S1);
    DEF(ExceptionFrameLength, sizeof(KEXCEPTION_FRAME));
    DEF(ExceptionRecordLength, (sizeof(EXCEPTION_RECORD) + 15) & ~15);
    OFF(ThTrapFrame, KTHREAD, TrapFrame);
    OFF(ThPreviousMode, KTHREAD, PreviousMode);
    OFF(ThApcState, KTHREAD, ApcState);
    OFF(ThAlerted, KTHREAD, Alerted);
    OFF(ThServiceTable, KTHREAD, ServiceTable);
    OFF(ThTeb, KTHREAD, Teb);
    OFF(AsUserApcPending, KAPC_STATE, UserApcPending);
    OFF(SdBase, KSERVICE_TABLE_DESCRIPTOR, Base);
    OFF(SdLimit, KSERVICE_TABLE_DESCRIPTOR, Limit);
    OFF(SdNumber, KSERVICE_TABLE_DESCRIPTOR, Number);
    OFF(TeGdiBatchCount, TEB, GdiBatchCount);
    DEF(UserMode, UserMode);
    DEF(KernelMode, KernelMode);
    DEF(IRQ_VECTOR, IRQ_VECTOR);
    DEF(KI_SERVICE_FRAME_CAUSE, KI_SERVICE_FRAME_CAUSE);
    DEF(SERVICE_NUMBER_MASK, SERVICE_NUMBER_MASK);
    DEF(SERVICE_TABLE_SHIFT, SERVICE_TABLE_SHIFT);
    DEF(SERVICE_TABLE_MASK, SERVICE_TABLE_MASK);
    DEF(SERVICE_TABLE_TEST, SERVICE_TABLE_TEST);
    DEF(STATUS_INVALID_SYSTEM_SERVICE, STATUS_INVALID_SYSTEM_SERVICE);

    //
    // What IRQL, the context switch, the call outs and the start use (irql.s,
    // miscs.s, callout.s, start.s).
    //

    DEF(SYNCH_LEVEL, SYNCH_LEVEL);
    DEF(KERNEL_LARGE_STACK_COMMIT, KERNEL_LARGE_STACK_COMMIT);
    DEF(NO_USER_MODE_CONTEXT, NO_USER_MODE_CONTEXT);
    DEF(STATUS_NO_CALLBACK_ACTIVE, STATUS_NO_CALLBACK_ACTIVE);
    OFF(ExFp, KEXCEPTION_FRAME, Fp);
    OFF(ExRa, KEXCEPTION_FRAME, Ra);
    OFF(ExFcsr, KEXCEPTION_FRAME, Fcsr);
    OFF(CuFs, KCALLOUT_FRAME, Fs);
    OFF(CuS1, KCALLOUT_FRAME, S1);
    OFF(CuFp, KCALLOUT_FRAME, Fp);
    OFF(CuRa, KCALLOUT_FRAME, Ra);
    OFF(CuCbStk, KCALLOUT_FRAME, CbStk);
    OFF(CuTrFr, KCALLOUT_FRAME, TrFr);
    OFF(CuInStk, KCALLOUT_FRAME, InStk);
    OFF(CuA0, KCALLOUT_FRAME, A0);
    OFF(CuA1, KCALLOUT_FRAME, A1);
    OFF(CuFcsr, KCALLOUT_FRAME, Fcsr);
    DEF(CuFrameLength, sizeof(KCALLOUT_FRAME));

    //
    // What the dispatchers of user mode use (rtl\riscv64\trampoln.s).
    //

    OFF(TePeb, TEB, ProcessEnvironmentBlock);
    OFF(PeKernelCallbackTable, PEB, KernelCallbackTable);
    OFF(CkBuffer, UCALLOUT_FRAME, Buffer);
    OFF(CkLength, UCALLOUT_FRAME, Length);
    OFF(CkApiNumber, UCALLOUT_FRAME, ApiNumber);
    OFF(CkSp, UCALLOUT_FRAME, Sp);
    OFF(CkRa, UCALLOUT_FRAME, Ra);
    DEF(CkFrameLength, sizeof(UCALLOUT_FRAME));

    OFF(ThKernelStack, KTHREAD, KernelStack);
    OFF(ThInitialStack, KTHREAD, InitialStack);
    OFF(ThStackBase, KTHREAD, StackBase);
    OFF(ThStackLimit, KTHREAD, StackLimit);
    OFF(ThCallbackStack, KTHREAD, CallbackStack);
    OFF(ThLargeStack, KTHREAD, LargeStack);
    OFF(LpbKernelStack, LOADER_PARAMETER_BLOCK, KernelStack);
    OFF(InDispatchAddress, KINTERRUPT, DispatchAddress);
    OFF(InDispatchCode, KINTERRUPT, DispatchCode);
