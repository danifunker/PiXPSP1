/*
 * The stack cookie of /GS (buffer security checks, on by default in Visual Studio): the cookie,
 * its check, and the handler the compiler names for a function with a cookie and exception data.
 * The helpers that push and pop it in a prologue and epilogue on ARM are in arm/gscookie.asm.
 *
 * The cookie is given a value of this process before main, by an initializer of the C run-time
 * (the startup code of msvcrt.lib runs those of section .CRT$XI*). The functions of this file are
 * compiled without checks of their own.
 */
#include "xpcrt.h"

__declspec(dllimport) unsigned long __stdcall GetCurrentProcessId(void);
__declspec(dllimport) unsigned long __stdcall GetCurrentThreadId(void);
__declspec(dllimport) unsigned long __stdcall GetTickCount(void);
__declspec(dllimport) int __stdcall QueryPerformanceCounter(__int64 *);
__declspec(dllimport) void __stdcall GetSystemTimeAsFileTime(__int64 *);
__declspec(dllimport) void * __stdcall GetCurrentProcess(void);
__declspec(dllimport) int __stdcall TerminateProcess(void *, unsigned);
__declspec(dllimport) void __stdcall OutputDebugStringA(const char *);

#define XP_DEFAULT_COOKIE 0xBB40E64E

/* (a word of the machine: the compiler reads it as one; on a 64-bit machine the upper half stays as it is) */
#ifdef _WIN64
#define XP_DEFAULT_COOKIE_WORD 0x00002B992DDFA232
#else
#define XP_DEFAULT_COOKIE_WORD XP_DEFAULT_COOKIE
#endif
size_t __security_cookie = XP_DEFAULT_COOKIE_WORD;
size_t __security_cookie_complement = ~(size_t)XP_DEFAULT_COOKIE_WORD;

void __cdecl __security_init_cookie(void)
{
    __int64 counter = 0, now = 0;
    size_t cookie;

    if (__security_cookie != XP_DEFAULT_COOKIE_WORD) {
        return;
    }

    GetSystemTimeAsFileTime(&now);
    QueryPerformanceCounter(&counter);
    cookie = (unsigned)now ^ (unsigned)(now >> 32) ^ (unsigned)counter ^ (unsigned)(counter >> 32);
    cookie ^= GetCurrentProcessId() ^ GetCurrentThreadId() ^ GetTickCount() ^ (unsigned)(size_t)&cookie;
#ifdef _WIN64
    cookie = (cookie ^ ((size_t)counter << 16)) & 0x0000FFFFFFFFFFFF;       /* (as the newer run-time: 48 bits) */
#endif
    if (cookie == XP_DEFAULT_COOKIE_WORD || cookie == 0) {
        cookie = XP_DEFAULT_COOKIE_WORD + 1;
    }

    __security_cookie = cookie;
    __security_cookie_complement = ~cookie;
}

static int __cdecl xp_init_cookie(void)
{
    __security_init_cookie();
    return 0;
}

#pragma section(".CRT$XIAA", long, read)
__declspec(allocate(".CRT$XIAA")) int (__cdecl *xp_init_cookie_entry)(void) = xp_init_cookie;

/* a cookie that is not the one put there: the stack was overrun, and the program ends */
void __cdecl __report_gsfailure(size_t cookie)
{
    OutputDebugStringA("xpcrt: stack buffer overrun detected (/GS), the program is terminated\n");
    TerminateProcess(GetCurrentProcess(), 0xC0000409);      /* STATUS_STACK_BUFFER_OVERRUN */
}

/* an index the compiler checks before it stores through it (/GS) is out of range: the program ends */
void __cdecl __report_rangecheckfailure(void)
{
    OutputDebugStringA("xpcrt: range check failure detected (/GS), the program is terminated\n");
    TerminateProcess(GetCurrentProcess(), 0xC0000409);      /* STATUS_STACK_BUFFER_OVERRUN */
}

void __cdecl __security_check_cookie(size_t cookie)
{
    if (cookie != __security_cookie) {
        __report_gsfailure(cookie);
    }
}

/*
 * The handler of a function with a cookie and no handler of its own: the newer run-time checks the
 * cookie of the frame here as well, while an exception passes it; this one lets the exception go
 * on (the cookie is still checked when the function returns).
 */
int __cdecl __GSHandlerCheck(void *record, void *frame, void *context, void *dispatcher)
{
    return 1;                                       /* ExceptionContinueSearch */
}
