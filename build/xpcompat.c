/*
 * xpcompat.c: what the static C and C++ run-time of the compiler of today (MSVC 14.44: libcmt, libvcruntime,
 * libcpmt, libucrt) imports from the system by name and Windows XP does not have. Linked into a module of
 * another origin that is built with that run-time (build/make-mzimeja.sh): each function here, and the import
 * pointer the objects of the run-time refer to it by (__imp_NAME), so that the linker binds them here and the
 * image imports nothing XP lacks. The universal C run-time looks the newer functions it can do without up by
 * name when it runs; these are the ones it and the others take for granted.
 *
 *   FlsAlloc, FlsFree, FlsGetValue, FlsSetValue    thread local storage; the callback of a slot is not called
 *       when a thread ends (the run-time of a DLL frees its data of a thread in its DllMain, of a program at
 *       its end)
 *   EncodePointer, DecodePointer                   the pointer as it is (XP has them from Service Pack 2)
 *   InitializeCriticalSectionEx                    InitializeCriticalSectionAndSpinCount
 *   AcquireSRWLockExclusive, ReleaseSRWLockExclusive, TryAcquireSRWLockExclusive
 *                                                  a lock of one word, taken by an interlocked exchange
 *   SleepConditionVariableSRW, WakeConditionVariable, WakeAllConditionVariable
 *                                                  the lock given up for a moment: a wait may end without a
 *                                                  wake, which the callers of a condition variable allow for
 *   RtlUnwindEx                                    RtlUnwind of ntdll (the history table is of no use to it);
 *       the C++ exception handling of this run-time is that of Windows on ARM and is not served by the
 *       exception dispatch of this system: a module linked with this must not throw.
 */
#include <windows.h>

DWORD WINAPI XpFlsAlloc(PFLS_CALLBACK_FUNCTION Callback) { (void)Callback; return TlsAlloc(); }
BOOL WINAPI XpFlsFree(DWORD Index) { return TlsFree(Index); }
PVOID WINAPI XpFlsGetValue(DWORD Index) { return TlsGetValue(Index); }
BOOL WINAPI XpFlsSetValue(DWORD Index, PVOID Value) { return TlsSetValue(Index, Value); }
PVOID WINAPI XpEncodePointer(PVOID Pointer) { return Pointer; }
PVOID WINAPI XpDecodePointer(PVOID Pointer) { return Pointer; }

BOOL WINAPI XpInitializeCriticalSectionEx(LPCRITICAL_SECTION Section, DWORD SpinCount, DWORD Flags)
{
    (void)Flags;
    return InitializeCriticalSectionAndSpinCount(Section, SpinCount);
}

BOOLEAN WINAPI XpTryAcquireSRWLockExclusive(PSRWLOCK Lock)
{
    return InterlockedCompareExchangePointer(&Lock->Ptr, (PVOID)1, NULL) == NULL;
}

VOID WINAPI XpAcquireSRWLockExclusive(PSRWLOCK Lock)
{
    ULONG Spins = 0;

    while (InterlockedCompareExchangePointer(&Lock->Ptr, (PVOID)1, NULL) != NULL) {
        Sleep(++Spins < 64 ? 0 : 1);
    }
}

VOID WINAPI XpReleaseSRWLockExclusive(PSRWLOCK Lock)
{
    InterlockedExchangePointer(&Lock->Ptr, NULL);
}

BOOL WINAPI XpSleepConditionVariableSRW(PCONDITION_VARIABLE Variable, PSRWLOCK Lock, DWORD Milliseconds, ULONG Flags)
{
    (void)Variable; (void)Flags;
    XpReleaseSRWLockExclusive(Lock);
    Sleep(Milliseconds == 0 ? 0 : 1);
    XpAcquireSRWLockExclusive(Lock);
    return TRUE;
}

VOID WINAPI XpWakeConditionVariable(PCONDITION_VARIABLE Variable) { (void)Variable; }
VOID WINAPI XpWakeAllConditionVariable(PCONDITION_VARIABLE Variable) { (void)Variable; }

NTSYSAPI VOID NTAPI RtlUnwind(PVOID TargetFrame, PVOID TargetIp, PEXCEPTION_RECORD ExceptionRecord, PVOID ReturnValue);

VOID NTAPI XpRtlUnwindEx(PVOID TargetFrame, PVOID TargetIp, PEXCEPTION_RECORD ExceptionRecord, PVOID ReturnValue,
                         PCONTEXT ContextRecord, PVOID HistoryTable)
{
    (void)ContextRecord; (void)HistoryTable;
    RtlUnwind(TargetFrame, TargetIp, ExceptionRecord, ReturnValue);
}

#define IMP(Name) void *__imp_##Name = (void *)Xp##Name
IMP(FlsAlloc); IMP(FlsFree); IMP(FlsGetValue); IMP(FlsSetValue);
IMP(EncodePointer); IMP(DecodePointer);
IMP(InitializeCriticalSectionEx);
IMP(TryAcquireSRWLockExclusive); IMP(AcquireSRWLockExclusive); IMP(ReleaseSRWLockExclusive);
IMP(SleepConditionVariableSRW); IMP(WakeConditionVariable); IMP(WakeAllConditionVariable);
IMP(RtlUnwindEx);

/* (and by its own name, for the object that calls it without the import pointer) */
VOID NTAPI RtlUnwindEx(PVOID TargetFrame, PVOID TargetIp, PEXCEPTION_RECORD ExceptionRecord, PVOID ReturnValue,
                       PCONTEXT ContextRecord, PVOID HistoryTable)
{
    XpRtlUnwindEx(TargetFrame, TargetIp, ExceptionRecord, ReturnValue, ContextRecord, HistoryTable);
}
