// The constants of the assembler sources: "->NAME VALUE" lines in the compiler's own assembler output.
#include "ntrtlp.h"
#define VALUE(n, v) __asm__ volatile ("->" #n " %c0" : : "i" ((ULONG64)(v)))
#define CX(f) VALUE(Cx##f, offsetof(CONTEXT, f))
#define DC(f) VALUE(Dc##f, offsetof(DISPATCHER_CONTEXT, f))
void Offsets(void)
{
    CX(ContextFlags); CX(Fcsr); CX(Pc); CX(Ra); CX(Sp); CX(Gp); CX(Tp); CX(T0); CX(T1); CX(T2); CX(Fp); CX(S1);
    CX(A0); CX(S2); CX(T3); CX(F); CX(Reserved);
    VALUE(CONTEXT_FULL, CONTEXT_FULL); VALUE(CONTEXT_UNWOUND_TO_CALL, CONTEXT_UNWOUND_TO_CALL); VALUE(ContextFrameLength, sizeof(CONTEXT));
    DC(ControlPc); DC(ImageBase); DC(FunctionEntry); DC(EstablisherFrame); DC(TargetPc); DC(ContextRecord); DC(LanguageHandler); DC(HandlerData); DC(HistoryTable); DC(ScopeIndex);
    VALUE(TeStackLimit, 16);
    VALUE(ErExceptionFlags, offsetof(EXCEPTION_RECORD, ExceptionFlags)); VALUE(EXCEPTION_UNWIND, EXCEPTION_UNWIND);
    VALUE(ExceptionContinueSearch, ExceptionContinueSearch); VALUE(ExceptionNestedException, ExceptionNestedException); VALUE(ExceptionCollidedUnwind, ExceptionCollidedUnwind);
}
