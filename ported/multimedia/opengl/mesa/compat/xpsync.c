/*++

Module Name:

    xpsync.c

Abstract:

    What Mesa calls of the kernel32 of Windows Vista and later, on Windows XP:
    slim reader/writer locks, condition variables, one-time initialization, and
    two thread queries. Each is defined under a name of the port and offered to
    the linker as the import the objects ask for (__imp_NAME), so that Mesa's
    sources stay as they are. The port's own (MESA-PORT.md).

    - A slim lock is one word and has no initialization that can fail: here a
      spin lock that yields; a shared acquire is an exclusive one (correct,
      less concurrent).
    - A condition variable is one word: here a pointer to a semaphore and a
      count of waiters, allocated at first use. Windows has no call that
      destroys a condition variable, so the semaphore lives as long as the
      process.
    - GetCurrentProcessorNumber answers 0: XP has no such query for user mode.

--*/

#include <windows.h>

typedef struct _XP_CONDITION {
    HANDLE Semaphore;
    volatile LONG Waiters;
} XP_CONDITION, *PXP_CONDITION;

static VOID
XpSpinAcquire (
    volatile LONG *Word
    )
{
    ULONG Spins = 0;

    while (InterlockedCompareExchange(Word, 1, 0) != 0) {
        Spins += 1;
        if (Spins < 64) {
            YieldProcessor();
        } else if (Spins < 1024) {
            SwitchToThread();
        } else {
            Sleep(1);
        }
    }
}

VOID WINAPI
XpInitializeSRWLock (
    PVOID *Lock
    )
{
    *Lock = NULL;
}

VOID WINAPI
XpAcquireSRWLock (
    PVOID *Lock
    )
{
    XpSpinAcquire((volatile LONG *)Lock);
}

VOID WINAPI
XpReleaseSRWLock (
    PVOID *Lock
    )
{
    InterlockedExchange((volatile LONG *)Lock, 0);
}

static PXP_CONDITION
XpCondition (
    PVOID *Variable
    )
{
    PXP_CONDITION Condition = (PXP_CONDITION)*Variable;
    PXP_CONDITION New;

    if (Condition != NULL) {
        return Condition;
    }

    New = (PXP_CONDITION)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(XP_CONDITION));
    if (New == NULL) {
        return NULL;
    }

    New->Semaphore = CreateSemaphoreW(NULL, 0, 0x7FFFFFFF, NULL);
    if (New->Semaphore == NULL) {
        HeapFree(GetProcessHeap(), 0, New);
        return NULL;
    }

    Condition = (PXP_CONDITION)InterlockedCompareExchangePointer(Variable, New, NULL);
    if (Condition != NULL) {
        CloseHandle(New->Semaphore);
        HeapFree(GetProcessHeap(), 0, New);
        return Condition;
    }

    return New;
}

VOID WINAPI
XpInitializeConditionVariable (
    PVOID *Variable
    )
{
    *Variable = NULL;
}

BOOL WINAPI
XpSleepConditionVariableCS (
    PVOID *Variable,
    PCRITICAL_SECTION CriticalSection,
    DWORD Milliseconds
    )
{
    PXP_CONDITION Condition = XpCondition(Variable);
    BOOL Woken = TRUE;
    LONG Waiters;

    if (Condition == NULL) {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return FALSE;
    }

    InterlockedIncrement(&Condition->Waiters);
    LeaveCriticalSection(CriticalSection);
    if (WaitForSingleObject(Condition->Semaphore, Milliseconds) != WAIT_OBJECT_0) {

        //
        // Timed out: this waiter leaves the count, unless a wake has taken it
        // out already, whose release of the semaphore is then this one's.
        //

        for (;;) {
            Waiters = Condition->Waiters;
            if (Waiters == 0) {
                WaitForSingleObject(Condition->Semaphore, INFINITE);
                break;
            }

            if (InterlockedCompareExchange(&Condition->Waiters, Waiters - 1, Waiters) == Waiters) {
                Woken = FALSE;
                break;
            }
        }
    }

    EnterCriticalSection(CriticalSection);
    if (!Woken) {
        SetLastError(ERROR_TIMEOUT);
    }

    return Woken;
}

VOID WINAPI
XpWakeConditionVariable (
    PVOID *Variable
    )
{
    PXP_CONDITION Condition = (PXP_CONDITION)*Variable;
    LONG Waiters;

    if (Condition == NULL) {
        return;
    }

    for (;;) {
        Waiters = Condition->Waiters;
        if (Waiters == 0) {
            return;
        }

        if (InterlockedCompareExchange(&Condition->Waiters, Waiters - 1, Waiters) == Waiters) {
            ReleaseSemaphore(Condition->Semaphore, 1, NULL);
            return;
        }
    }
}

VOID WINAPI
XpWakeAllConditionVariable (
    PVOID *Variable
    )
{
    PXP_CONDITION Condition = (PXP_CONDITION)*Variable;
    LONG Waiters;

    if (Condition == NULL) {
        return;
    }

    Waiters = InterlockedExchange(&Condition->Waiters, 0);
    if (Waiters > 0) {
        ReleaseSemaphore(Condition->Semaphore, Waiters, NULL);
    }
}

typedef BOOL (WINAPI *XP_INIT_ONCE_FN)(PVOID *InitOnce, PVOID Parameter, PVOID *Context);

BOOL WINAPI
XpInitOnceExecuteOnce (
    PVOID *InitOnce,
    XP_INIT_ONCE_FN InitFn,
    PVOID Parameter,
    PVOID *Context
    )
{
    volatile LONG *State = (volatile LONG *)InitOnce;   // 0 not run, 1 running, 2 done
    LONG Was;

    for (;;) {
        Was = InterlockedCompareExchange(State, 1, 0);
        if (Was == 2) {
            return TRUE;
        }

        if (Was == 0) {
            if (InitFn(InitOnce, Parameter, Context)) {
                InterlockedExchange(State, 2);
                return TRUE;
            }

            InterlockedExchange(State, 0);
            return FALSE;
        }

        Sleep(0);
    }
}

LONG NTAPI NtQueryInformationThread(HANDLE Thread, ULONG Class, PVOID Information, ULONG Length, PULONG ReturnLength);

DWORD WINAPI
XpGetThreadId (
    HANDLE Thread
    )
{
    struct {
        LONG ExitStatus;
        PVOID TebBaseAddress;
        HANDLE UniqueProcess;
        HANDLE UniqueThread;
        ULONG_PTR AffinityMask;
        LONG Priority;
        LONG BasePriority;
    } Basic;

    if (NtQueryInformationThread(Thread, 0, &Basic, sizeof(Basic), NULL) < 0) {
        SetLastError(ERROR_INVALID_HANDLE);
        return 0;
    }

    return (DWORD)(ULONG_PTR)Basic.UniqueThread;
}

DWORD WINAPI
XpGetCurrentProcessorNumber (
    VOID
    )
{
    return 0;
}

//
// The imports the objects of Mesa name.
//

void *__imp_InitializeSRWLock = (void *)XpInitializeSRWLock;
void *__imp_AcquireSRWLockExclusive = (void *)XpAcquireSRWLock;
void *__imp_AcquireSRWLockShared = (void *)XpAcquireSRWLock;
void *__imp_ReleaseSRWLockExclusive = (void *)XpReleaseSRWLock;
void *__imp_ReleaseSRWLockShared = (void *)XpReleaseSRWLock;
void *__imp_InitializeConditionVariable = (void *)XpInitializeConditionVariable;
void *__imp_SleepConditionVariableCS = (void *)XpSleepConditionVariableCS;
void *__imp_WakeConditionVariable = (void *)XpWakeConditionVariable;
void *__imp_WakeAllConditionVariable = (void *)XpWakeAllConditionVariable;
void *__imp_InitOnceExecuteOnce = (void *)XpInitOnceExecuteOnce;
void *__imp_GetThreadId = (void *)XpGetThreadId;
void *__imp_GetCurrentProcessorNumber = (void *)XpGetCurrentProcessorNumber;

//
// ...and the same by their plain names, for the objects that call them so.
//

#pragma comment(linker, "/alternatename:InitializeSRWLock=XpInitializeSRWLock")
#pragma comment(linker, "/alternatename:AcquireSRWLockExclusive=XpAcquireSRWLock")
#pragma comment(linker, "/alternatename:AcquireSRWLockShared=XpAcquireSRWLock")
#pragma comment(linker, "/alternatename:ReleaseSRWLockExclusive=XpReleaseSRWLock")
#pragma comment(linker, "/alternatename:ReleaseSRWLockShared=XpReleaseSRWLock")
#pragma comment(linker, "/alternatename:InitializeConditionVariable=XpInitializeConditionVariable")
#pragma comment(linker, "/alternatename:SleepConditionVariableCS=XpSleepConditionVariableCS")
#pragma comment(linker, "/alternatename:WakeConditionVariable=XpWakeConditionVariable")
#pragma comment(linker, "/alternatename:WakeAllConditionVariable=XpWakeAllConditionVariable")
#pragma comment(linker, "/alternatename:InitOnceExecuteOnce=XpInitOnceExecuteOnce")
#pragma comment(linker, "/alternatename:GetThreadId=XpGetThreadId")
#pragma comment(linker, "/alternatename:GetCurrentProcessorNumber=XpGetCurrentProcessorNumber")

//
// std::mutex of the C++ library (one use in Mesa, the ASTC tables): its lock and unlock entries. All such
// mutexes share one recursive critical section here: exclusion is kept, and no order of two of them can
// deadlock.
//

static CRITICAL_SECTION XpMutexSection;
static volatile LONG XpMutexState;          // 0 not made, 1 being made, 2 made

int __cdecl
_Mtx_lock (
    void *Mutex
    )
{
    while (XpMutexState != 2) {
        if (InterlockedCompareExchange(&XpMutexState, 1, 0) == 0) {
            InitializeCriticalSection(&XpMutexSection);
            InterlockedExchange(&XpMutexState, 2);
        } else {
            Sleep(0);
        }
    }

    EnterCriticalSection(&XpMutexSection);
    return 0;
}

int __cdecl
_Mtx_unlock (
    void *Mutex
    )
{
    LeaveCriticalSection(&XpMutexSection);
    return 0;
}

void *__imp__Mtx_lock = (void *)_Mtx_lock;
void *__imp__Mtx_unlock = (void *)_Mtx_unlock;

//
// The C++ library's hook for an exception raised where exceptions are off (_HAS_EXCEPTIONS=0, as Mesa is
// compiled): a pointer the library defines, null unless a program sets it.
//

void *XpRaiseHandler = NULL;
#ifdef _WIN64      // (the names of the 64-bit compiler)
#pragma comment(linker, "/alternatename:?_Raise_handler@std@@3P6AXAEBVexception@stdext@@@ZEA=XpRaiseHandler")
#else
#pragma comment(linker, "/alternatename:?_Raise_handler@std@@3P6AXABVexception@stdext@@@ZA=XpRaiseHandler")
#endif

//
// Two more of the C++ library, called from its containers as Mesa uses them: the delete that is told the
// size (msvcrt.dll has the one that is not), and the report of a container grown past its limit, which
// ends the process as the library's does without exceptions.
//

#ifdef _WIN64      // (the names of the 64-bit compiler)
#pragma comment(linker, "/alternatename:??3@YAXPEAX_K@Z=??3@YAXPEAX@Z")
#else
#pragma comment(linker, "/alternatename:??3@YAXPAXI@Z=??3@YAXPAX@Z")
#endif

void __cdecl
XpXLengthError (
    const char *Message
    )
{
    FatalAppExitA(0, Message);
}

#ifdef _WIN64      // (the names of the 64-bit compiler)
#pragma comment(linker, "/alternatename:?_Xlength_error@std@@YAXPEBD@Z=XpXLengthError")
#else
#pragma comment(linker, "/alternatename:?_Xlength_error@std@@YAXPBD@Z=XpXLengthError")
#endif

void __cdecl
XpThrowCppError (
    int Code
    )
{
    FatalAppExitA(0, "C++ library error (std::_Throw_Cpp_error) in the OpenGL driver");
}

#pragma comment(linker, "/alternatename:?_Throw_Cpp_error@std@@YAXH@Z=XpThrowCppError")

#ifdef _WIN64
// The interlocked operations the ARM64 compiler leaves as calls. Mesa's u_atomic.h names _InterlockedAdd
// and the operations on bytes and words; this compiler declares them and expands none of them in place
// (the pragma of pixp_arm64.h changes nothing), and no library of the port has them as functions. They are
// written here on the operations it does expand; a byte or a word is changed inside the aligned 32 bits
// that hold it (the processor is little-endian: the shift is the offset in bytes times eight).
static long XpInterlockedField(void volatile *p, unsigned long mask, long add, long xchg, long cmp, int op)
{
    long volatile *w = (long volatile *)((ULONG_PTR)p & ~(ULONG_PTR)3);
    unsigned sh = (unsigned)((ULONG_PTR)p & 3) * 8;
    for (;;) {
        long old = *w;
        unsigned long cur = ((unsigned long)old >> sh) & mask, nv;
        if (op == 0) nv = cur + (unsigned long)add;                 // add, the old value returned
        else if (((unsigned long)cmp & mask) != cur) return (long)cur;   // compare: not equal, nothing written
        else nv = (unsigned long)xchg;
        if (_InterlockedCompareExchange(w, (long)(((unsigned long)old & ~(mask << sh)) | ((nv & mask) << sh)),
                                        old) == old)
            return (long)cur;
    }
}
long XpInterlockedAdd(long volatile *p, long v) { return _InterlockedExchangeAdd(p, v) + v; }
char XpInterlockedExchangeAdd8(char volatile *p, char v) { return (char)XpInterlockedField(p, 0xff, v, 0, 0, 0); }
short XpInterlockedExchangeAdd16(short volatile *p, short v) { return (short)XpInterlockedField(p, 0xffff, v, 0, 0, 0); }
char XpInterlockedCompareExchange8(char volatile *p, char x, char c) { return (char)XpInterlockedField(p, 0xff, 0, x, c, 1); }
#pragma comment(linker, "/alternatename:_InterlockedAdd=XpInterlockedAdd")
#pragma comment(linker, "/alternatename:_InterlockedExchangeAdd8=XpInterlockedExchangeAdd8")
#pragma comment(linker, "/alternatename:_InterlockedExchangeAdd16=XpInterlockedExchangeAdd16")
#pragma comment(linker, "/alternatename:_InterlockedCompareExchange8=XpInterlockedCompareExchange8")
#endif
