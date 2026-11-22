//
// utsem.cpp: CSemExclusive and UTSemReadWrite, the locks of COM+ (shared\util\utsem.cpp of the
// COM+ tree, which no tree has). Written after the x86 XP SP1 binaries (the copy in colbact.dll)
// and the symbols and types of the published util.lib. An inconsistency of the lock fails fast.
//

#include <windows.h>
#include "svcerr.h"
#include "utsem.h"

//
// The spin loops pause the processor between tries (x86 "pause"); a no-op where the headers give no
// such primitive.
//

#ifndef YieldProcessor
#define YieldProcessor()
#endif

typedef BOOL (WINAPI *PFN_INITCSSPIN)(LPCRITICAL_SECTION cs, DWORD lcCount);

static BOOL fInitializeProcSet;
static PFN_INITCSSPIN pInitCSSpin;

CSemExclusive::CSemExclusive(ULONG ulcSpinCount)
{
    if (!fInitializeProcSet) {
        OSVERSIONINFOA osVer;

        osVer.dwOSVersionInfoSize = sizeof(osVer);
        GetVersionExA(&osVer);
        if (osVer.dwPlatformId == VER_PLATFORM_WIN32_NT) {
            HMODULE hKernel32 = GetModuleHandleA("KERNEL32.DLL");
            if (hKernel32 != NULL) {
                PFN_INITCSSPIN pfn = (PFN_INITCSSPIN)GetProcAddress(hKernel32, "InitializeCriticalSectionAndSpinCount");
                if (pfn != NULL) {
                    pInitCSSpin = pfn;
                }
            }
        }

        fInitializeProcSet = TRUE;
    }

    if (!pInitCSSpin(&m_csx, ulcSpinCount)) {
        FAILFAST_LASTERROR(L"InitializeCriticalSectionAndSpinCount");
    }
}

static BOOL fInitialized;
static ULONG maskMultiProcessor;

UTSemReadWrite::UTSemReadWrite(ULONG ulcSpinCount)
{
    //
    // Spinning is for a multiprocessor only.
    //

    if (!fInitialized) {
        SYSTEM_INFO SysInfo;

        GetSystemInfo(&SysInfo);
        maskMultiProcessor = (SysInfo.dwNumberOfProcessors > 1) ? 0xffffffff : 0;
        fInitialized = TRUE;
    }

    m_dwFlag = 0;
    m_hReadWaiterSemaphore = NULL;
    m_hWriteWaiterEvent = NULL;
    m_ulcSpinCount = ulcSpinCount & maskMultiProcessor;
}

UTSemReadWrite::~UTSemReadWrite()
{
    if (m_hReadWaiterSemaphore != NULL) {
        CloseHandle(m_hReadWaiterSemaphore);
    }

    if (m_hWriteWaiterEvent != NULL) {
        CloseHandle(m_hWriteWaiterEvent);
    }
}

HANDLE UTSemReadWrite::GetReadWaiterSemaphore()
{
    if (m_hReadWaiterSemaphore == NULL) {
        HANDLE h = CreateSemaphoreA(NULL, 0, 0x7fffffff, NULL);
        if (h == NULL) {
            FAILFAST_LASTERROR(L"CreateSemaphore returned NULL in UTSemReadWrite::GetReadWaiterSemaphore");
        }

        if (InterlockedCompareExchangePointer(&m_hReadWaiterSemaphore, h, NULL) != NULL) {
            CloseHandle(h);
        }
    }

    return m_hReadWaiterSemaphore;
}

HANDLE UTSemReadWrite::GetWriteWaiterEvent()
{
    if (m_hWriteWaiterEvent == NULL) {
        HANDLE h = CreateEventA(NULL, FALSE, FALSE, NULL);
        if (h == NULL) {

            //
            // (The binary reports the message of the semaphore here too.)
            //

            FAILFAST_LASTERROR(L"CreateSemaphore returned NULL in UTSemReadWrite::GetReadWaiterSemaphore");
        }

        if (InterlockedCompareExchangePointer(&m_hWriteWaiterEvent, h, NULL) != NULL) {
            CloseHandle(h);
        }
    }

    return m_hWriteWaiterEvent;
}

void UTSemReadWrite::LockRead()
{
    ULONG i = 0;

    for (;;) {
        ULONG dwFlag = m_dwFlag;

        if (dwFlag < READERS_MASK) {

            //
            // No writer and none waiting: one more reader.
            //

            if (dwFlag == (ULONG)InterlockedCompareExchange((LONG *)&m_dwFlag, dwFlag + READERS_INCR, dwFlag)) {
                break;
            }

        } else if ((dwFlag & READERS_MASK) == READERS_MASK || (dwFlag & READWAITERS_MASK) == READWAITERS_MASK) {
            Sleep(1000);
            continue;

        } else if (i++ >= m_ulcSpinCount) {
            if (dwFlag == (ULONG)InterlockedCompareExchange((LONG *)&m_dwFlag, dwFlag + READWAITERS_INCR, dwFlag)) {
                if (WaitForSingleObject(GetReadWaiterSemaphore(), INFINITE) == WAIT_FAILED) {
                    FAILFAST_LASTERROR(L"WaitForSingleObject failed in UTSemReadWrite:LockRead");
                }

                break;
            }
        }

        YieldProcessor();
    }

    if ((m_dwFlag & READERS_MASK) == 0) {
        FAILFAST_STRING(L"Problem with Reader info in UTSemReadWrite::LockRead");
    }

    if ((m_dwFlag & WRITERS_MASK) != 0) {
        FAILFAST_STRING(L"Problem with Writer info in UTSemReadWrite::LockRead");
    }
}

void UTSemReadWrite::LockWrite()
{
    ULONG i = 0;

    for (;;) {
        ULONG dwFlag = m_dwFlag;

        if (dwFlag == 0) {
            if (InterlockedCompareExchange((LONG *)&m_dwFlag, WRITERS_INCR, 0) == 0) {
                break;
            }

        } else if ((dwFlag & WRITEWAITERS_MASK) == WRITEWAITERS_MASK) {
            Sleep(1000);
            continue;

        } else if (i++ >= m_ulcSpinCount) {
            if (dwFlag == (ULONG)InterlockedCompareExchange((LONG *)&m_dwFlag, dwFlag + WRITEWAITERS_INCR, dwFlag)) {
                if (WaitForSingleObject(GetWriteWaiterEvent(), INFINITE) == WAIT_FAILED) {
                    FAILFAST_LASTERROR(L"WaitForSingleObject failed in UTSemReadWrite:LockWrite");
                }

                break;
            }
        }

        YieldProcessor();
    }

    if ((m_dwFlag & READERS_MASK) != 0) {
        FAILFAST_STRING(L"Problem with Reader info in UTSemReadWrite::LockWrite");
    }

    if ((m_dwFlag & WRITERS_MASK) != WRITERS_INCR) {
        FAILFAST_STRING(L"Problem with Writer info in UTSemReadWrite::LockWrite");
    }
}

void UTSemReadWrite::UnlockRead()
{
    if ((m_dwFlag & READERS_MASK) == 0) {
        FAILFAST_STRING(L"Problem with Reader info in UTSemReadWrite::UnlockRead");
    }

    if ((m_dwFlag & WRITERS_MASK) != 0) {
        FAILFAST_STRING(L"Problem with Writer info in UTSemReadWrite::UnlockRead");
    }

    for (;;) {
        ULONG dwFlag = m_dwFlag;

        if (dwFlag == READERS_INCR) {

            //
            // The last reader, nobody waiting.
            //

            if (InterlockedCompareExchange((LONG *)&m_dwFlag, 0, READERS_INCR) == READERS_INCR) {
                return;
            }

        } else if ((dwFlag & READERS_MASK) > READERS_INCR) {
            if (dwFlag == (ULONG)InterlockedCompareExchange((LONG *)&m_dwFlag, dwFlag - READERS_INCR, dwFlag)) {
                return;
            }

        } else {

            //
            // The last reader with writers waiting: one of them becomes the writer.
            //

            if ((dwFlag & READERS_MASK) != READERS_INCR) {
                FAILFAST_STRING(L"Problem with Reader info in UTSemReadWrite::UnlockRead");
            }

            if ((dwFlag & WRITEWAITERS_MASK) == 0) {
                FAILFAST_STRING(L"Problem with WriteWatier info in UTSemReadWrite::UnlockRead");
            }

            if (dwFlag == (ULONG)InterlockedCompareExchange((LONG *)&m_dwFlag,
                                                            dwFlag - READERS_INCR - WRITEWAITERS_INCR + WRITERS_INCR, dwFlag)) {

                if (!SetEvent(GetWriteWaiterEvent())) {
                    FAILFAST_LASTERROR(L"SetEvent failed in UTSemReadWrite:UnlockRead");
                }

                return;
            }
        }

        YieldProcessor();
    }
}

void UTSemReadWrite::UnlockWrite()
{
    if ((m_dwFlag & READERS_MASK) != 0) {
        FAILFAST_STRING(L"Problem with Reader info in UTSemReadWrite::LockWrite");
    }

    if ((m_dwFlag & WRITERS_MASK) != WRITERS_INCR) {
        FAILFAST_STRING(L"Problem with Writer info in UTSemReadWrite::LockWrite");
    }

    for (;;) {
        ULONG dwFlag = m_dwFlag;

        if (dwFlag == WRITERS_INCR) {
            if (InterlockedCompareExchange((LONG *)&m_dwFlag, 0, WRITERS_INCR) == WRITERS_INCR) {
                return;
            }

        } else if ((dwFlag & READWAITERS_MASK) != 0) {

            //
            // The readers waiting all become readers.
            //

            ULONG count = (dwFlag & READWAITERS_MASK) / READWAITERS_INCR;

            if (dwFlag == (ULONG)InterlockedCompareExchange((LONG *)&m_dwFlag,
                                                            dwFlag - WRITERS_INCR - count * (READWAITERS_INCR - READERS_INCR),
                                                            dwFlag)) {

                if (!ReleaseSemaphore(GetReadWaiterSemaphore(), count, NULL)) {
                    FAILFAST_LASTERROR(L"ReleaseSemaphore failed in UTSemReadWrite:UnlockWrite");
                }

                return;
            }

        } else {
            if ((dwFlag & WRITEWAITERS_MASK) == 0) {
                FAILFAST_STRING(L"Problem with WriteWatier info in UTSemReadWrite::UnlockWrite");
            }

            if (dwFlag == (ULONG)InterlockedCompareExchange((LONG *)&m_dwFlag, dwFlag - WRITEWAITERS_INCR, dwFlag)) {
                if (!SetEvent(GetWriteWaiterEvent())) {
                    FAILFAST_LASTERROR(L"SetEvent failed in UTSemReadWrite:UnlockWrite");
                }

                return;
            }
        }

        YieldProcessor();
    }
}
