/*
 * winecompat-sync.c: beside winecompat.c, in an object of its own. Synchronisation routines of Windows
 * after XP that Wine's DirectShow base classes (libs/strmbase) and qcap.dll use: one-time initialisation and
 * condition variables. Written for the port.
 *
 * A condition variable here is a counter of wake-ups: a waiter leaves the critical section, looks at the
 * counter every millisecond and returns when it has moved or the time is up. A waiter may so return
 * without having been meant, which the callers of a condition variable must allow for anyway.
 */

typedef struct { void *value; } PIXP_ONCE, PIXP_CONDVAR;

__declspec(dllimport) void __stdcall Sleep(unsigned long ms);
__declspec(dllimport) unsigned long __stdcall GetTickCount(void);
__declspec(dllimport) void __stdcall EnterCriticalSection(void *cs);
__declspec(dllimport) void __stdcall LeaveCriticalSection(void *cs);
__declspec(dllimport) void __stdcall SetLastError(unsigned long error);
long _InterlockedCompareExchange(long volatile *dest, long xchg, long cmp);
long _InterlockedIncrement(long volatile *dest);
long _InterlockedExchange(long volatile *dest, long value);
#pragma intrinsic(_InterlockedCompareExchange, _InterlockedIncrement, _InterlockedExchange)

/* InitOnceExecuteOnce: 0 not begun, 1 running, 2 done; a routine that fails may be run again */
int __stdcall InitOnceExecuteOnce(PIXP_ONCE *once, int (__stdcall *fn)(PIXP_ONCE *, void *, void **), void *param, void **context)
{
    long volatile *state = (long volatile *)&once->value;

    for (;;)
    {
        long was = _InterlockedCompareExchange(state, 1, 0);
        if (was == 2) return 1;
        if (was == 0)
        {
            int ok = fn(once, param, context);
            _InterlockedExchange(state, ok ? 2 : 0);
            return ok;
        }
        Sleep(1);
    }
}
void *__imp_InitOnceExecuteOnce = (void *)InitOnceExecuteOnce;

void __stdcall InitializeConditionVariable(PIXP_CONDVAR *cv)
{
    cv->value = 0;
}
void *__imp_InitializeConditionVariable = (void *)InitializeConditionVariable;

void __stdcall WakeConditionVariable(PIXP_CONDVAR *cv)
{
    _InterlockedIncrement((long volatile *)&cv->value);
}
void *__imp_WakeConditionVariable = (void *)WakeConditionVariable;

void __stdcall WakeAllConditionVariable(PIXP_CONDVAR *cv)
{
    _InterlockedIncrement((long volatile *)&cv->value);
}
void *__imp_WakeAllConditionVariable = (void *)WakeAllConditionVariable;

int __stdcall SleepConditionVariableCS(PIXP_CONDVAR *cv, void *cs, unsigned long timeout)
{
    long volatile *count = (long volatile *)&cv->value;
    long seen = *count;
    unsigned long start = GetTickCount();
    int woken = 1;

    LeaveCriticalSection(cs);
    while (*count == seen)
    {
        if (timeout != 0xffffffff && GetTickCount() - start >= timeout) { woken = 0; break; }
        Sleep(1);
    }
    EnterCriticalSection(cs);
    if (!woken) SetLastError(1460);     /* ERROR_TIMEOUT */
    return woken;
}
void *__imp_SleepConditionVariableCS = (void *)SleepConditionVariableCS;
