/*++

Module Name:

    genarm64.c

Abstract:

    This module generates the structure offsets and constants the ARM64
    assembly of the kernel and of the run-time library uses (the analog of
    ke\arm\genarm.c). It is compiled to an assembly listing and each constant
    becomes a #define of ksarm64.h (build/make-ksarm.sh).

--*/

#include "ntos.h"
#include "nturtl.h"

#define DEF(Name, Value) const ULONG64 KsArm_##Name = (ULONG64)(Value)

#define OFF(Name, Type, Field) DEF(Name, FIELD_OFFSET(Type, Field))

#define GEN_ASSERT2(e, l) typedef char GenAssert##l[(e) ? 1 : -1]
#define GEN_ASSERT1(e, l) GEN_ASSERT2(e, l)
#define GEN_ASSERT(e, m) GEN_ASSERT1(e, __LINE__)

//
// The context record is that of Windows on ARM64, which the language
// handlers of the compiler take.
//

GEN_ASSERT(sizeof(CONTEXT) == 0x390 && FIELD_OFFSET(CONTEXT, V) == 0x110 &&
               FIELD_OFFSET(CONTEXT, Sp) == 0x100 && FIELD_OFFSET(CONTEXT, Bvr) == 0x338,
               "the context record must be that of Windows on ARM64");

//
// The frames are a multiple of 16 bytes, as the stack they are on.
//

GEN_ASSERT((sizeof(KTRAP_FRAME) & 15) == 0 && (sizeof(KEXCEPTION_FRAME) & 15) == 0 &&
               (sizeof(KCALLOUT_FRAME) & 15) == 0 && (sizeof(UCALLOUT_FRAME) & 15) == 0,
               "the frames must be a multiple of 16 bytes");

    //
    // Interrupt request levels and constants.
    //

    DEF(PASSIVE_LEVEL, PASSIVE_LEVEL);
    DEF(APC_LEVEL, APC_LEVEL);
    DEF(DISPATCH_LEVEL, DISPATCH_LEVEL);
    DEF(SYNCH_LEVEL, SYNCH_LEVEL);
    DEF(IRQ_VECTOR, IRQ_VECTOR);
    DEF(HIGH_LEVEL, HIGH_LEVEL);
    DEF(KERNEL_STACK_SIZE, KERNEL_STACK_SIZE);
    DEF(KERNEL_LARGE_STACK_COMMIT, KERNEL_LARGE_STACK_COMMIT);
    DEF(PAGE_SIZE, PAGE_SIZE);

    DEF(DEBUG_PRINT_BREAKPOINT, DEBUG_PRINT_BREAKPOINT);
    DEF(DEBUG_PROMPT_BREAKPOINT, DEBUG_PROMPT_BREAKPOINT);
    DEF(DEBUG_STOP_BREAKPOINT, DEBUG_STOP_BREAKPOINT);
    DEF(DEBUG_LOAD_SYMBOLS_BREAKPOINT, DEBUG_LOAD_SYMBOLS_BREAKPOINT);
    DEF(DEBUG_UNLOAD_SYMBOLS_BREAKPOINT, DEBUG_UNLOAD_SYMBOLS_BREAKPOINT);
    DEF(DEBUG_COMMAND_STRING_BREAKPOINT, DEBUG_COMMAND_STRING_BREAKPOINT);
    DEF(ARM64_BREAKPOINT, ARM64_BREAKPOINT);
    DEF(ARM64_ASSERT, ARM64_ASSERT);
    DEF(ARM64_DEBUG_SERVICE, ARM64_DEBUG_SERVICE);
    DEF(ARM64_FASTFAIL, ARM64_FASTFAIL);
    DEF(ARM64_DIVIDE_BY_0, ARM64_DIVIDE_BY_0);

    DEF(STATUS_SUCCESS, STATUS_SUCCESS);
    DEF(STATUS_BAD_STACK, STATUS_BAD_STACK);
    DEF(STATUS_UNWIND_CONSOLIDATE, STATUS_UNWIND_CONSOLIDATE);
    DEF(STATUS_LONGJUMP, STATUS_LONGJUMP);

    //
    // String and list entry.
    //

    OFF(StrLength, STRING, Length);
    OFF(StrMaximumLength, STRING, MaximumLength);
    OFF(StrBuffer, STRING, Buffer);
    OFF(LsFlink, LIST_ENTRY, Flink);
    OFF(LsBlink, LIST_ENTRY, Blink);

    //
    // Processor state.
    //

    DEF(PSR_MODE_EL0t, PSR_MODE_EL0t);
    DEF(PSR_MODE_EL1h, PSR_MODE_EL1h);
    DEF(PSR_MODE_MASK, PSR_MODE_MASK);
    DEF(PSR_I_BIT, PSR_I_BIT);
    DEF(PSR_F_BIT, PSR_F_BIT);
    DEF(PSR_SS_BIT, PSR_SS_BIT);

    //
    // Context record.
    //

    DEF(CONTEXT_ARM64, CONTEXT_ARM64);
    DEF(CONTEXT_CONTROL, CONTEXT_CONTROL);
    DEF(CONTEXT_INTEGER, CONTEXT_INTEGER);
    DEF(CONTEXT_FLOATING_POINT, CONTEXT_FLOATING_POINT);
    DEF(CONTEXT_DEBUG_REGISTERS, CONTEXT_DEBUG_REGISTERS);
    DEF(CONTEXT_FULL, CONTEXT_FULL);
    DEF(CONTEXT_UNWOUND_TO_CALL, CONTEXT_UNWOUND_TO_CALL);
    OFF(CxContextFlags, CONTEXT, ContextFlags);
    OFF(CxCpsr, CONTEXT, Cpsr);
    OFF(CxX0, CONTEXT, X0);
    OFF(CxX1, CONTEXT, X1);
    OFF(CxX2, CONTEXT, X2);
    OFF(CxX18, CONTEXT, X18);
    OFF(CxX19, CONTEXT, X19);
    OFF(CxX28, CONTEXT, X28);
    OFF(CxFp, CONTEXT, Fp);
    OFF(CxLr, CONTEXT, Lr);
    OFF(CxSp, CONTEXT, Sp);
    OFF(CxPc, CONTEXT, Pc);
    OFF(CxV, CONTEXT, V);
    OFF(CxFpcr, CONTEXT, Fpcr);
    OFF(CxFpsr, CONTEXT, Fpsr);
    OFF(CxBcr, CONTEXT, Bcr);
    OFF(CxBvr, CONTEXT, Bvr);
    OFF(CxWcr, CONTEXT, Wcr);
    OFF(CxWvr, CONTEXT, Wvr);
    DEF(ContextFrameLength, CONTEXT_LENGTH);

    //
    // Exception record, dispatcher context and exception pointers.
    //

    OFF(ErExceptionCode, EXCEPTION_RECORD, ExceptionCode);
    OFF(ErExceptionFlags, EXCEPTION_RECORD, ExceptionFlags);
    OFF(ErExceptionRecord, EXCEPTION_RECORD, ExceptionRecord);
    OFF(ErExceptionAddress, EXCEPTION_RECORD, ExceptionAddress);
    OFF(ErNumberParameters, EXCEPTION_RECORD, NumberParameters);
    OFF(ErExceptionInformation, EXCEPTION_RECORD, ExceptionInformation);
    DEF(ExceptionRecordLength, (sizeof(EXCEPTION_RECORD) + 15) & ~15);
    DEF(EXCEPTION_NONCONTINUABLE, EXCEPTION_NONCONTINUABLE);
    DEF(EXCEPTION_UNWINDING, EXCEPTION_UNWINDING);
    DEF(EXCEPTION_EXIT_UNWIND, EXCEPTION_EXIT_UNWIND);
    DEF(EXCEPTION_NESTED_CALL, EXCEPTION_NESTED_CALL);
    DEF(EXCEPTION_TARGET_UNWIND, EXCEPTION_TARGET_UNWIND);
    DEF(EXCEPTION_COLLIDED_UNWIND, EXCEPTION_COLLIDED_UNWIND);
    DEF(EXCEPTION_UNWIND, EXCEPTION_UNWIND);
    DEF(ExceptionContinueExecution, ExceptionContinueExecution);
    DEF(ExceptionContinueSearch, ExceptionContinueSearch);
    DEF(ExceptionNestedException, ExceptionNestedException);
    DEF(ExceptionCollidedUnwind, ExceptionCollidedUnwind);

    OFF(DcControlPc, DISPATCHER_CONTEXT, ControlPc);
    OFF(DcImageBase, DISPATCHER_CONTEXT, ImageBase);
    OFF(DcFunctionEntry, DISPATCHER_CONTEXT, FunctionEntry);
    OFF(DcEstablisherFrame, DISPATCHER_CONTEXT, EstablisherFrame);
    OFF(DcTargetPc, DISPATCHER_CONTEXT, TargetPc);
    OFF(DcContextRecord, DISPATCHER_CONTEXT, ContextRecord);
    OFF(DcLanguageHandler, DISPATCHER_CONTEXT, LanguageHandler);
    OFF(DcHandlerData, DISPATCHER_CONTEXT, HandlerData);
    OFF(DcHistoryTable, DISPATCHER_CONTEXT, HistoryTable);
    DEF(DispatcherContextLength, sizeof(DISPATCHER_CONTEXT));

    //
    // Fiber.
    //

    OFF(FbFiberData, FIBER, FiberData);
    OFF(FbStackBase, FIBER, StackBase);
    OFF(FbStackLimit, FIBER, StackLimit);
    OFF(FbDeallocationStack, FIBER, DeallocationStack);
    OFF(FbFiberContext, FIBER, FiberContext);

    //
    // Thread environment block.
    //

    OFF(TeStackBase, NT_TIB, StackBase);
    OFF(TeStackLimit, NT_TIB, StackLimit);
    OFF(TeFiberData, NT_TIB, FiberData);
    OFF(TeSelf, NT_TIB, Self);
    OFF(TeClientId, TEB, ClientId);
    OFF(TePeb, TEB, ProcessEnvironmentBlock);
    OFF(TeLastErrorValue, TEB, LastErrorValue);
    OFF(TeDeallocationStack, TEB, DeallocationStack);
    OFF(TeCsrClientThread, TEB, CsrClientThread);
    OFF(TeWOW32Reserved, TEB, WOW32Reserved);
    OFF(TeExceptionCode, TEB, ExceptionCode);
    OFF(TeGdiClientPID, TEB, GdiClientPID);
    OFF(TeGdiClientTID, TEB, GdiClientTID);
    OFF(TeGdiThreadLocalInfo, TEB, GdiThreadLocalInfo);
    OFF(TeglDispatchTable, TEB, glDispatchTable);
    OFF(TeglReserved1, TEB, glReserved1);
    OFF(TeglReserved2, TEB, glReserved2);
    OFF(TeglSectionInfo, TEB, glSectionInfo);
    OFF(TeglSection, TEB, glSection);
    OFF(TeglTable, TEB, glTable);
    OFF(TeglCurrentRC, TEB, glCurrentRC);
    OFF(TeglContext, TEB, glContext);
    OFF(PeKernelCallbackTable, PEB, KernelCallbackTable);

    //
    // Processor control region and processor block.
    //

    OFF(PcInterruptRoutine, KPCR, InterruptRoutine);
    OFF(PcXcodeDispatch, KPCR, XcodeDispatch);
    OFF(PcPrcb, KPCR, Prcb);
    OFF(PcTeb, KPCR, Teb);
    OFF(PcNumber, KPCR, Number);
    OFF(PcCurrentIrql, KPCR, CurrentIrql);
    OFF(PcSetMember, KPCR, SetMember);
    OFF(PcCurrentThread, KPCR, CurrentThread);
    OFF(PcInterruptRequest, KPCR, InterruptRequest);
    OFF(PcDpcRoutineActive, KPCR, DpcRoutineActive);
    OFF(PcCurrentPdr, KPCR, CurrentPdr);
    OFF(PcCurrentAsid, KPCR, CurrentAsid);
    OFF(PcOnInterruptStack, KPCR, OnInterruptStack);
    OFF(PcSavedInitialStack, KPCR, SavedInitialStack);
    OFF(PcSavedStackLimit, KPCR, SavedStackLimit);
    OFF(PcSystemServiceDispatchStart, KPCR, SystemServiceDispatchStart);
    OFF(PcSystemServiceDispatchEnd, KPCR, SystemServiceDispatchEnd);
    OFF(PcInterruptStack, KPCR, InterruptStack);
    OFF(PcPanicStack, KPCR, PanicStack);
    OFF(PcDpcStack, KPCR, DpcStack);
    OFF(PcInitialStack, KPCR, InitialStack);
    OFF(PcStackLimit, KPCR, StackLimit);
    OFF(PcIdleThread, KPCR, IdleThread);
    DEF(ProcessorControlRegionLength, (sizeof(KPCR) + 15) & ~15);

    OFF(PbCurrentThread, KPRCB, CurrentThread);
    OFF(PbNextThread, KPRCB, NextThread);
    OFF(PbIdleThread, KPRCB, IdleThread);
    OFF(PbNumber, KPRCB, Number);
    OFF(PbSetMember, KPRCB, SetMember);
    OFF(PbInterruptCount, KPRCB, InterruptCount);
    OFF(PbProcessorState, KPRCB, ProcessorState);
    OFF(PbDpcStack, KPRCB, DpcStack);
    OFF(PbDpcRoutineActive, KPRCB, DpcRoutineActive);
    OFF(PbQuantumEnd, KPRCB, QuantumEnd);
    OFF(PbKeSystemCalls, KPRCB, KeSystemCalls);
    OFF(PbKeContextSwitches, KPRCB, KeContextSwitches);
    DEF(ProcessorBlockLength, (sizeof(KPRCB) + 15) & ~15);

    //
    // Trap frame, exception frame and callout frames.
    //

    OFF(TrFp, KTRAP_FRAME, Fp);
    OFF(TrPc, KTRAP_FRAME, Pc);
    OFF(TrX0, KTRAP_FRAME, X0);
    OFF(TrX1, KTRAP_FRAME, X1);
    OFF(TrX2, KTRAP_FRAME, X2);
    OFF(TrX8, KTRAP_FRAME, X8);
    OFF(TrX16, KTRAP_FRAME, X16);
    OFF(TrX18, KTRAP_FRAME, X18);
    OFF(TrLr, KTRAP_FRAME, Lr);
    OFF(TrSp, KTRAP_FRAME, Sp);
    OFF(TrFaultAddress, KTRAP_FRAME, FaultAddress);
    OFF(TrCpsr, KTRAP_FRAME, Cpsr);
    OFF(TrFaultStatus, KTRAP_FRAME, FaultStatus);
    OFF(TrFpcr, KTRAP_FRAME, Fpcr);
    OFF(TrFpsr, KTRAP_FRAME, Fpsr);
    OFF(TrExceptionActive, KTRAP_FRAME, ExceptionActive);
    OFF(TrPreviousMode, KTRAP_FRAME, PreviousMode);
    OFF(TrOldIrql, KTRAP_FRAME, OldIrql);
    OFF(TrOnInterruptStack, KTRAP_FRAME, u.OnInterruptStack);
    OFF(TrTrapFrame, KTRAP_FRAME, u.TrapFrame);
    OFF(TrV, KTRAP_FRAME, V);
    DEF(TrapFrameLength, KTRAP_FRAME_LENGTH);

    OFF(ExD8, KEXCEPTION_FRAME, D8);
    OFF(ExX19, KEXCEPTION_FRAME, X19);
    OFF(ExFp, KEXCEPTION_FRAME, Fp);
    OFF(ExLr, KEXCEPTION_FRAME, Lr);
    OFF(ExSwapReturn, KEXCEPTION_FRAME, SwapReturn);
    OFF(ExPsr, KEXCEPTION_FRAME, Psr);
    OFF(ExFpcr, KEXCEPTION_FRAME, Fpcr);
    DEF(ExceptionFrameLength, sizeof(KEXCEPTION_FRAME));

    OFF(CuD8, KCALLOUT_FRAME, D8);
    OFF(CuX19, KCALLOUT_FRAME, X19);
    OFF(CuFp, KCALLOUT_FRAME, Fp);
    OFF(CuLr, KCALLOUT_FRAME, Lr);
    OFF(CuCbStk, KCALLOUT_FRAME, CbStk);
    OFF(CuTrFr, KCALLOUT_FRAME, TrFr);
    OFF(CuInStk, KCALLOUT_FRAME, InStk);
    OFF(CuX0, KCALLOUT_FRAME, X0);
    OFF(CuX1, KCALLOUT_FRAME, X1);
    OFF(CuFpcr, KCALLOUT_FRAME, Fpcr);
    DEF(CuFrameLength, sizeof(KCALLOUT_FRAME));

    OFF(CkBuffer, UCALLOUT_FRAME, Buffer);
    OFF(CkLength, UCALLOUT_FRAME, Length);
    OFF(CkApiNumber, UCALLOUT_FRAME, ApiNumber);
    OFF(CkSp, UCALLOUT_FRAME, Sp);
    OFF(CkLr, UCALLOUT_FRAME, Lr);
    DEF(CkFrameLength, sizeof(UCALLOUT_FRAME));

    //
    // Thread and process objects.
    //

    OFF(ThInitialStack, KTHREAD, InitialStack);
    OFF(ThStackLimit, KTHREAD, StackLimit);
    OFF(ThStackBase, KTHREAD, StackBase);
    OFF(ThKernelStack, KTHREAD, KernelStack);
    OFF(ThTeb, KTHREAD, Teb);
    OFF(ThTrapFrame, KTHREAD, TrapFrame);
    OFF(ThPreviousMode, KTHREAD, PreviousMode);
    OFF(ThApcState, KTHREAD, ApcState);
    OFF(ThState, KTHREAD, State);
    OFF(ThCallbackStack, KTHREAD, CallbackStack);
    OFF(ThServiceTable, KTHREAD, ServiceTable);
    OFF(ThWin32Thread, KTHREAD, Win32Thread);
    OFF(PrDirectoryTableBase, KPROCESS, DirectoryTableBase);

    //
    // What the trap, system service and startup code of the kernel names
    // (ke\arm64 trap.asm, start.asm, miscs.asm, callout.asm).
    //

    DEF(UserMode, UserMode);
    DEF(KernelMode, KernelMode);
    DEF(NO_USER_MODE_CONTEXT, NO_USER_MODE_CONTEXT);
    DEF(STATUS_INVALID_SYSTEM_SERVICE, STATUS_INVALID_SYSTEM_SERVICE);
    DEF(STATUS_NO_CALLBACK_ACTIVE, STATUS_NO_CALLBACK_ACTIVE);
    DEF(TRAP_CAUSE_UNKNOWN, TRAP_CAUSE_UNKNOWN);
    DEF(KI_SERVICE_FRAME_STATUS, KI_SERVICE_FRAME_STATUS);
    OFF(LpbKernelStack, LOADER_PARAMETER_BLOCK, KernelStack);
    OFF(LpbPrcb, LOADER_PARAMETER_BLOCK, Prcb);
    OFF(InDispatchAddress, KINTERRUPT, DispatchAddress);
    OFF(InDispatchCode, KINTERRUPT, DispatchCode);
    OFF(AsProcess, KAPC_STATE, Process);
    OFF(AsKernelApcPending, KAPC_STATE, KernelApcPending);
    OFF(AsUserApcPending, KAPC_STATE, UserApcPending);
    OFF(ThWaitIrql, KTHREAD, WaitIrql);
    OFF(ThAlerted, KTHREAD, Alerted);
    OFF(ThLargeStack, KTHREAD, LargeStack);
    DEF(SERVICE_NUMBER_MASK, SERVICE_NUMBER_MASK);
    DEF(SERVICE_TABLE_SHIFT, SERVICE_TABLE_SHIFT);
    DEF(SERVICE_TABLE_MASK, SERVICE_TABLE_MASK);
    DEF(SERVICE_TABLE_TEST, SERVICE_TABLE_TEST);
    OFF(SdBase, KSERVICE_TABLE_DESCRIPTOR, Base);
    OFF(SdCount, KSERVICE_TABLE_DESCRIPTOR, Count);
    OFF(SdLimit, KSERVICE_TABLE_DESCRIPTOR, Limit);
    OFF(SdNumber, KSERVICE_TABLE_DESCRIPTOR, Number);
    OFF(TeGdiBatchCount, TEB, GdiBatchCount);

    //
    // Singly linked list header.
    //

    DEF(SLIST_HEADER_LENGTH, sizeof(SLIST_HEADER));
