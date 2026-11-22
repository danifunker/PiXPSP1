//
// utsem.cpp: the locks of COM+ Events (utsem.h): CSemExclusive's constructor and UTSemReadWrite.
// Written after es.dll of XP SP1 (shared\utsem.cpp of its tree, 76b8c2a0-76b8c809); the reader/
// writer algorithm is the one of the IIS configuration code's twin of this file
// (inetsrv\iis\config\src\shared\util\utsem.cpp), with es.dll's failure calls: its assertions keep
// the conditions as their text ("(m_dwFlag & WRITERS_MASK) == 0" ...), a failed Win32 call fails
// fast with the name of the call.
//

#include "es.h"

EXTERN_C NTSYSAPI LONG NTAPI RtlInitializeCriticalSection(PRTL_CRITICAL_SECTION CriticalSection);
#define NT_SUCCESS_ES(s) ((LONG)(s) >= 0)

namespace esevents {

// 76b8c2a0: InitializeCriticalSectionAndSpinCount's stand-in where the system has none (Windows 9x):
// a plain critical section
static BOOL WINAPI InitializeCriticalSectionIgnoreSpinCount(CRITICAL_SECTION* pcs, DWORD)
{
    return NT_SUCCESS_ES(RtlInitializeCriticalSection(pcs));
}

typedef BOOL (WINAPI* PFN_INITCSSPIN)(CRITICAL_SECTION*, DWORD);
static PFN_INITCSSPIN s_pfnInitCSSpin = InitializeCriticalSectionIgnoreSpinCount;   // 76b9fe0c
static BOOL s_fInitCSSpinChecked;                                                   // 76ba024c

// 76b8c2b2
CSemExclusive::CSemExclusive(unsigned long ulcSpinCount)
{
    m_fInitialized = FALSE;
    if (!s_fInitCSSpinChecked)
    {
        OSVERSIONINFOW osv;
        ZeroMemory(&osv, sizeof(osv));
        osv.dwOSVersionInfoSize = sizeof(osv);
        GetVersionExW(&osv);
        if (osv.dwPlatformId == VER_PLATFORM_WIN32_NT)
        {
            HMODULE hKernel = GetModuleHandleW(L"KERNEL32.DLL");
            if (hKernel != NULL)
            {
                FARPROC pfn = GetProcAddress(hKernel, "InitializeCriticalSectionAndSpinCount");
                if (pfn != NULL)
                    s_pfnInitCSSpin = (PFN_INITCSSPIN)pfn;
            }
        }
        s_fInitCSSpinChecked = TRUE;
    }
    m_fInitialized = s_pfnInitCSSpin(&m_csx, ulcSpinCount);
}

// the state of a UTSemReadWrite in one DWORD
const ULONG READERS_MASK      = 0x000003FF;     // # of reader threads
const ULONG READERS_INCR      = 0x00000001;     // increment for # of readers
const ULONG WRITERS_MASK      = 0x00000C00;     // # of writer threads
const ULONG WRITERS_INCR      = 0x00000400;     // increment for # of writers
const ULONG READWAITERS_MASK  = 0x003FF000;     // # of threads waiting to read
const ULONG READWAITERS_INCR  = 0x00001000;     // increment for # of read waiters
const ULONG WRITEWAITERS_MASK = 0xFFC00000;     // # of threads waiting to write
const ULONG WRITEWAITERS_INCR = 0x00400000;     // increment for # of write waiters

static BOOL s_fSpinChecked;                     // 76ba0254
static unsigned long s_maskMultiProcessor;      // 76ba0250: spin only on a multiprocessor

// 76b8c33c
UTSemReadWrite::UTSemReadWrite(unsigned long ulcSpinCount)
    : m_dwFlag(0), m_hReadWaiterSemaphore(NULL), m_hWriteWaiterEvent(NULL)
{
    if (!s_fSpinChecked)
    {
        SYSTEM_INFO si;
        GetSystemInfo(&si);
        s_fSpinChecked = TRUE;
        s_maskMultiProcessor = si.dwNumberOfProcessors > 1 ? 0xFFFFFFFF : 0;
    }
    m_ulcSpinCount = ulcSpinCount & s_maskMultiProcessor;
}

// 76b8c38a
UTSemReadWrite::~UTSemReadWrite()
{
    ES_ASSERT(m_dwFlag == 0, ES_CAT_TIER1);
    if (m_hReadWaiterSemaphore != NULL)
        CloseHandle(m_hReadWaiterSemaphore);
    if (m_hWriteWaiterEvent != NULL)
        CloseHandle(m_hWriteWaiterEvent);
}

// 76b8c3c7
HANDLE UTSemReadWrite::GetReadWaiterSemaphore(void)
{
    if (m_hReadWaiterSemaphore == NULL)
    {
        HANDLE h = CreateSemaphoreW(NULL, 0, MAXLONG, NULL);
        if (h == NULL)
            ES_FAIL_WIN32("CreateSemaphore", ES_CAT_TIER1);
        if (InterlockedCompareExchangePointer((PVOID*)&m_hReadWaiterSemaphore, h, NULL) != NULL)
            CloseHandle(h);
    }
    return m_hReadWaiterSemaphore;
}

// 76b8c419
HANDLE UTSemReadWrite::GetWriteWaiterEvent(void)
{
    if (m_hWriteWaiterEvent == NULL)
    {
        HANDLE h = CreateEventW(NULL, FALSE, FALSE, NULL);
        if (h == NULL)
            ES_FAIL_WIN32("CreateEvent", ES_CAT_TIER1);
        if (InterlockedCompareExchangePointer((PVOID*)&m_hWriteWaiterEvent, h, NULL) != NULL)
            CloseHandle(h);
    }
    return m_hWriteWaiterEvent;
}

// 76b8c467
void UTSemReadWrite::LockRead(void)
{
    unsigned long dwFlag;
    unsigned long ulcLoopCount = 0;

    for (;;)
    {
        dwFlag = m_dwFlag;
        if (dwFlag < READERS_MASK)
        {
            if (dwFlag == (ULONG)InterlockedCompareExchange((LONG*)&m_dwFlag, dwFlag + READERS_INCR, dwFlag))
                break;
        }
        else if ((dwFlag & READERS_MASK) == READERS_MASK)
            Sleep(1000);
        else if ((dwFlag & READWAITERS_MASK) == READWAITERS_MASK)
            Sleep(1000);
        else if (ulcLoopCount++ < m_ulcSpinCount)
            ;
        else
        {
            if (dwFlag == (ULONG)InterlockedCompareExchange((LONG*)&m_dwFlag, dwFlag + READWAITERS_INCR, dwFlag))
            {
                if (WaitForSingleObject(GetReadWaiterSemaphore(), INFINITE) == WAIT_FAILED)
                    ES_FAIL_WIN32("WaitForSingleObject", ES_CAT_TIER1);
                break;
            }
        }
    }

    ES_ASSERT((m_dwFlag & READERS_MASK) != 0, ES_CAT_TIER1);
    ES_ASSERT((m_dwFlag & WRITERS_MASK) == 0, ES_CAT_TIER1);
}

// 76b8c52c
void UTSemReadWrite::LockWrite(void)
{
    unsigned long dwFlag;
    unsigned long ulcLoopCount = 0;

    for (;;)
    {
        dwFlag = m_dwFlag;
        if (dwFlag == 0)
        {
            if (dwFlag == (ULONG)InterlockedCompareExchange((LONG*)&m_dwFlag, WRITERS_INCR, dwFlag))
                break;
        }
        else if ((dwFlag & WRITEWAITERS_MASK) == WRITEWAITERS_MASK)
            Sleep(1000);
        else if (ulcLoopCount++ < m_ulcSpinCount)
            ;
        else
        {
            if (dwFlag == (ULONG)InterlockedCompareExchange((LONG*)&m_dwFlag, dwFlag + WRITEWAITERS_INCR, dwFlag))
            {
                if (WaitForSingleObject(GetWriteWaiterEvent(), INFINITE) == WAIT_FAILED)
                    ES_FAIL_WIN32("WaitForSingleObject", ES_CAT_TIER1);
                break;
            }
        }
    }

    ES_ASSERT((m_dwFlag & READERS_MASK) == 0, ES_CAT_TIER1);
    ES_ASSERT((m_dwFlag & WRITERS_MASK) == WRITERS_INCR, ES_CAT_TIER1);
}

// 76b8c5ed
void UTSemReadWrite::UnlockRead(void)
{
    unsigned long dwFlag;

    ES_ASSERT((m_dwFlag & READERS_MASK) != 0, ES_CAT_TIER1);
    ES_ASSERT((m_dwFlag & WRITERS_MASK) == 0, ES_CAT_TIER1);

    for (;;)
    {
        dwFlag = m_dwFlag;
        if (dwFlag == READERS_INCR)
        {
            if (dwFlag == (ULONG)InterlockedCompareExchange((LONG*)&m_dwFlag, 0, dwFlag))
                break;
        }
        else if ((dwFlag & READERS_MASK) > READERS_INCR)
        {
            if (dwFlag == (ULONG)InterlockedCompareExchange((LONG*)&m_dwFlag, dwFlag - READERS_INCR, dwFlag))
                break;
        }
        else
        {
            // the last reader with writers waiting: the lock goes to a writer
            ES_ASSERT((dwFlag & READERS_MASK) == READERS_INCR, ES_CAT_TIER1);
            ES_ASSERT((dwFlag & WRITEWAITERS_MASK) != 0, ES_CAT_TIER1);
            if (dwFlag == (ULONG)InterlockedCompareExchange((LONG*)&m_dwFlag,
                              dwFlag - READERS_INCR - WRITEWAITERS_INCR + WRITERS_INCR, dwFlag))
            {
                if (!SetEvent(GetWriteWaiterEvent()))
                    ES_FAIL_WIN32("SetEvent", ES_CAT_TIER1);
                break;
            }
        }
    }
}

// 76b8c6ca
void UTSemReadWrite::UnlockWrite(void)
{
    unsigned long dwFlag;
    unsigned long count;

    ES_ASSERT((m_dwFlag & READERS_MASK) == 0, ES_CAT_TIER1);
    ES_ASSERT((m_dwFlag & WRITERS_MASK) == WRITERS_INCR, ES_CAT_TIER1);

    for (;;)
    {
        dwFlag = m_dwFlag;
        if (dwFlag == WRITERS_INCR)
        {
            if (dwFlag == (ULONG)InterlockedCompareExchange((LONG*)&m_dwFlag, 0, dwFlag))
                break;
        }
        else if ((dwFlag & READWAITERS_MASK) != 0)
        {
            // the waiting readers get the lock together
            count = (dwFlag & READWAITERS_MASK) / READWAITERS_INCR;
            if (dwFlag == (ULONG)InterlockedCompareExchange((LONG*)&m_dwFlag,
                              dwFlag - WRITERS_INCR - count * READWAITERS_INCR + count * READERS_INCR, dwFlag))
            {
                if (!ReleaseSemaphore(GetReadWaiterSemaphore(), count, NULL))
                    ES_FAIL_WIN32("ReleaseSemaphore", ES_CAT_TIER1);
                break;
            }
        }
        else
        {
            // a waiting writer gets it
            ES_ASSERT((dwFlag & WRITEWAITERS_MASK) != 0, ES_CAT_TIER1);
            if (dwFlag == (ULONG)InterlockedCompareExchange((LONG*)&m_dwFlag, dwFlag - WRITEWAITERS_INCR, dwFlag))
            {
                if (!SetEvent(GetWriteWaiterEvent()))
                    ES_FAIL_WIN32("SetEvent", ES_CAT_TIER1);
                break;
            }
        }
    }
}

} // namespace esevents
