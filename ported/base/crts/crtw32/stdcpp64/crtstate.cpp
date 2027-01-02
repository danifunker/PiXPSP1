/*++

Module Name:

    crtstate.cpp

Abstract:

    What msvcp60.dll takes of the C run-time DLL of XP (msvcrt.dll) that the
    run-time DLL the port still uses, NT 4.0's, does not export: the locale
    state the C++ library reads directly, the locks of the run-time and the
    call of the new handler. They are linked into msvcp60.dll with the
    sources of XP's run-time that need them (crtstr.c, crttime.c), until
    XP's msvcrt.dll is built (GAPS.md).

    The locale here is always the "C" locale: a setlocale in msvcrt.dll does
    not reach this state (it is inside that DLL), so the facets of the C++
    library that follow the C locale stay in "C". The locks are locks of
    this DLL alone, which is all the C++ library needs of them: it takes
    them around its own data.

--*/

#include <windows.h>
#include <new.h>

extern "C" {

//
// The locale: its handles (all categories in "C"), its code pages. The
// sources read them as data imported from the run-time DLL; the pointers
// through which an import is read are defined beside the data.
//

LCID __lc_handle_state[6] = { 0, 0, 0, 0, 0, 0 };
UINT __lc_codepage_state = 0;
UINT __lc_collate_cp_state = 0;

LCID *__imp___lc_handle = __lc_handle_state;
UINT *__imp___lc_codepage = &__lc_codepage_state;
UINT *__imp___lc_collate_cp = &__lc_collate_cp_state;

//
// No setlocale runs against this state: none is ever active, and the count
// of its readers is kept for the callers that maintain it.
//

static int UnguardedReaders;

static int __cdecl SetlcActive(void)
{
    return 0;
}

static int * __cdecl UnguardedReadersAddress(void)
{
    return &UnguardedReaders;
}

int (__cdecl *__imp____setlc_active_func)(void) = SetlcActive;
int * (__cdecl *__imp____unguarded_readlc_active_add_func)(void) = UnguardedReadersAddress;

//
// _resetstkoflw, which the sources call as a routine of the run-time DLL: it is in the
// library beside the import library of that DLL (base\crtsup of the port).
//

// (RISC-V: the run-time DLL has it, and lld drops an import whose pointer is defined here)
#if !defined(_M_RISCV64)
int __cdecl _resetstkoflw(void);
int (__cdecl *__imp__resetstkoflw)(void) = _resetstkoflw;
#endif

//
// The locks of the run-time, by number (mtdll.h: fewer than 64 with the
// locks of the files). Each is made when first taken.
//

#define LOCK_COUNT 64

static CRITICAL_SECTION Locks[LOCK_COUNT];
static LONG LockState[LOCK_COUNT];      // 0 not made, 1 being made, 2 made

void __cdecl _lock(int Number)
{
    if (Number < 0 || Number >= LOCK_COUNT) {
        return;
    }

    while (LockState[Number] != 2) {
        if (InterlockedCompareExchange(&LockState[Number], 1, 0) == 0) {
            InitializeCriticalSection(&Locks[Number]);
            InterlockedExchange(&LockState[Number], 2);

        } else {
            Sleep(0);
        }
    }

    EnterCriticalSection(&Locks[Number]);
}

void __cdecl _unlock(int Number)
{
    if (Number >= 0 && Number < LOCK_COUNT && LockState[Number] == 2) {
        LeaveCriticalSection(&Locks[Number]);
    }
}

//
// __tzset, the time zone set if it has not been (time\tzset.c), for the %Z of
// _Strftime: the run-time DLL has _tzset, which sets it.
//

__declspec(dllimport) void __cdecl _tzset(void);

void __cdecl __tzset(void)
{
    static LONG Done;

    if (InterlockedExchange(&Done, 1) == 0) {
        _tzset();
    }
}

//
// The new handler of the run-time called for a failed allocation
// (heap\handler.cpp): the run-time DLL has the handler, and tells it.
//

int __cdecl _callnewh(size_t Size)
{
    _PNH Handler = _query_new_handler();

    if (Handler == NULL || (*Handler)(Size) == 0) {
        return 0;
    }

    return 1;
}

}
