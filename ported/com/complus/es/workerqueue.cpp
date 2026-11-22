//
// workerqueue.cpp: the worker queues of txf as COM+ links them into es.dll (txf\txfaux\workerqueue.cpp
// and txf\inc\concurrent.h of the COM+ tree, d:\nt\com\com1x\src\txf): thread pools on an I/O
// completion port that grow when all their threads are busy (at a rate that slows as the pool grows),
// shrink when threads time out waiting, and tune that timeout from the service times they measure;
// the delayed creation of a thread goes through the timeout manager. With txf's DllMain hook
// (txfaux\init.cpp: TxfDllMain).
//
// Written after es.dll of XP SP1 (76b963fa-76b97530) and the XP tree's own copy of this code
// (com\ole32\com\txf\txfaux\workerqueue.cpp), which the COM+ one differs from in: the pool's limits
// come from comsvcs.dll's GetMTAThreadPoolMetrics or HKLM\Software\Microsoft\COM3\MTAThreadPool
// (MaxThreadsPerCPU, Throttle); no thread is added past the maximum; the delay of a new thread is
// shifted by the throttle and capped at 65536 ms; a thread whose CoInitializeEx fails puts its item
// back; the critical sections are made with a spin count; threads are made with _beginthreadex; a
// failure fails fast through COM+ util's FailFastStr, an exception in an item goes to comsvcs.dll's
// ComSvcsExceptionFilter.
// Deviation: the timeout manager keeps its timeouts in a list sorted by due time; es.dll keeps them in
// a splay tree (RtlSplay / RtlDelete). The order they fire in is the same.
//

#include "es.h"
#include "..\inc\svcerr.h"
#include <math.h>
#include <process.h>

#ifndef NT_SUCCESS
#define NT_SUCCESS(s) ((LONG)(s) >= 0)
#endif

extern "C" NTSYSAPI LONG NTAPI RtlInitializeCriticalSectionAndSpinCount(PRTL_CRITICAL_SECTION, ULONG);
extern "C" NTSYSAPI LONG NTAPI RtlDeleteCriticalSection(PRTL_CRITICAL_SECTION);

static HINSTANCE g_hinst;                   // 76ba0314
static BOOL g_fProcessDetach;               // 76ba0318
static ULONG g_cMaxThreads;                 // 76ba031c: 0 for no limit
static ULONG g_ulThrottle;                  // 76ba0320: the shift of the delay of a new thread

#define FATAL_ERROR() FailFastStr(L"Fatal error (out-of-resources condition possible)", ES_WFILE, __LINE__, TRUE, TRUE)

// the work item (txf's WorkerQueueItem: a WORK_QUEUE_ITEM, utilities.h's CUnknownWorker is one)
struct ES_WORK_ITEM
{
    LIST_ENTRY List;
    void (__stdcall* WorkerRoutine)(void*);
    void* Parameter;
};

// ---- concurrent.h: EVENT -------------------------------------------------------------------------------

class EVENT
{
public:
    // 76b96428
    EVENT(BOOL fManualReset, BOOL fSignalled)
    {
        m_h = CreateEventA(NULL, fManualReset, fSignalled, NULL);
        if (m_h == NULL)
            FATAL_ERROR();
    }
    ~EVENT() { if (m_h != NULL) CloseHandle(m_h); }
    // 76b9645f: 0 signalled, 0x102 timed out, 0x101 failed
    LONG Wait(DWORD dwTimeout = INFINITE)
    {
        DWORD dw = WaitForSingleObject(m_h, dwTimeout);
        if (dw == WAIT_OBJECT_0)
            return 0;
        return dw == WAIT_TIMEOUT ? 0x102 : 0x101;
    }
    void Set() { SetEvent(m_h); }
    void Reset() { ResetEvent(m_h); }
    BOOL IsInitialized() const { return m_h != NULL; }
private:
    HANDLE m_h;
};

// 76b96488: hold the DLL for the threads it starts
static void IncrementLibraryUsageCount(HINSTANCE hinst, int nCount)
{
    WCHAR szModule[MAX_PATH];
    GetModuleFileNameW(hinst, szModule, MAX_PATH);
    while (nCount--)
        LoadLibraryW(szModule);
}

// 76b964c3: the limits comsvcs.dll gives, when it is loaded
static void GetComsvcsThreadPoolMetrics()
{
    struct { ULONG cMaxThreads; ULONG ulThrottle; } metrics = { 0, 0 };
    HMODULE hComsvcs = GetModuleHandleW(L"COMSVCS.DLL");
    if (hComsvcs != NULL)
    {
        typedef void (__stdcall* PFN)(void*);
        PFN pfn = (PFN)GetProcAddress(hComsvcs, "GetMTAThreadPoolMetrics");
        if (pfn != NULL)
        {
            pfn(&metrics);
            g_cMaxThreads = metrics.cMaxThreads;
            g_ulThrottle = metrics.ulThrottle;
        }
    }
}

// 76b97401: COM+'s log of an error (comsvcs.dll), then the end of the process when asked
static void CallComSvcsLogError(HRESULT hr, DWORD dwMessage, LPCWSTR psz, BOOL fTerminate)
{
    HMODULE hComsvcs = LoadLibraryA("COMSVCS.dll");
    if (hComsvcs != NULL)
    {
        typedef void (__stdcall* PFN)(HRESULT, DWORD, LPCWSTR, BOOL);
        PFN pfn = (PFN)GetProcAddress(hComsvcs, "ComSvcsLogError");
        if (pfn != NULL)
            pfn(hr, dwMessage, psz, fTerminate);
        FreeLibrary(hComsvcs);
    }
    if (fTerminate)
        TerminateProcess(GetCurrentProcess(), 0);
}

// 76b97455: comsvcs.dll's exception filter (EXCEPTION_EXECUTE_HANDLER without it)
static int CallComSvcsExceptionFilter(EXCEPTION_POINTERS* pep, LPCWSTR pszMethod, LPCWSTR pszObject)
{
    int i = EXCEPTION_EXECUTE_HANDLER;
    HMODULE hComsvcs = LoadLibraryA("COMSVCS.dll");
    if (hComsvcs != NULL)
    {
        typedef int (__stdcall* PFN)(EXCEPTION_POINTERS*, LPCWSTR, LPCWSTR);
        PFN pfn = (PFN)GetProcAddress(hComsvcs, "ComSvcsExceptionFilter");
        if (pfn != NULL)
            i = pfn(pep, pszMethod, pszObject);
        FreeLibrary(hComsvcs);
    }
    return i;
}

// 76b97377 / 76b973ad: a line of debug output with the thread id
static void Print(const char* pszFormat, ...)
{
    char szLine[0x100], szOut[0x400];
    va_list va;
    va_start(va, pszFormat);
    _vsnprintf(szLine, sizeof(szLine), pszFormat, va);
    va_end(va);
    _snprintf(szOut, sizeof(szOut), "%4x:  %s", GetCurrentThreadId(), szLine);
    OutputDebugStringA(szOut);
}

// ---- the timeout manager ----------------------------------------------------------------------------

struct TIMEOUT_ENTRY
{
    TIMEOUT_ENTRY* m_pNext;
    LONGLONG m_due;                         // FILETIME units
    void (*m_pfn)(void*);
    void* m_pvContext;
    BOOL m_fQueued;
    TIMEOUT_ENTRY() : m_pNext(NULL), m_due(0), m_pfn(NULL), m_pvContext(NULL), m_fQueued(FALSE) {}
    virtual ~TIMEOUT_ENTRY() {}
    HRESULT TimeoutAfter(LONGLONG delta);
    void CancelTimeout();
};

static LONGLONG Now()                       // 76b967f8
{
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    return ((LONGLONG)ft.dwHighDateTime << 32) | ft.dwLowDateTime;
}

// an exception in a timeout: printed, and caught
static int TimerExceptionFilter(EXCEPTION_POINTERS* pep)
{
    Print("TIMER: exception 0x%08x raised from address 0x%08x\n", pep->ExceptionRecord->ExceptionCode,
          pep->ExceptionRecord->ExceptionAddress);
    return EXCEPTION_EXECUTE_HANDLER;
}

class TimeoutManager                        // 76ba0334
{
public:
    // 76b96b8f
    TimeoutManager() : m_eventChange(FALSE, FALSE), m_pFirst(NULL), m_fThread(FALSE)
    {
        InitializeCriticalSection(&m_cs);
    }
    // 76b968d4 / 76b968ba
    ~TimeoutManager()
    {
        DeleteCriticalSection(&m_cs);
    }
    HRESULT Add(TIMEOUT_ENTRY* pEntry, LONGLONG delta)
    {
        EnterCriticalSection(&m_cs);
        if (!m_fThread)
        {
            IncrementLibraryUsageCount(g_hinst, 1);
            unsigned threadId;
            HANDLE h = (HANDLE)_beginthreadex(NULL, 0, ThreadLoop, this, 0, &threadId);
            if (h == NULL)
            {
                FreeLibrary(g_hinst);
                LeaveCriticalSection(&m_cs);
                return E_OUTOFMEMORY;
            }
            CloseHandle(h);
            m_fThread = TRUE;
        }
        pEntry->m_due = Now() + delta;
        TIMEOUT_ENTRY** pp = &m_pFirst;
        while (*pp != NULL && (*pp)->m_due <= pEntry->m_due)
            pp = &(*pp)->m_pNext;
        pEntry->m_pNext = *pp;
        *pp = pEntry;
        pEntry->m_fQueued = TRUE;
        LeaveCriticalSection(&m_cs);
        m_eventChange.Set();
        return S_OK;
    }
    void Remove(TIMEOUT_ENTRY* pEntry)
    {
        EnterCriticalSection(&m_cs);
        for (TIMEOUT_ENTRY** pp = &m_pFirst; *pp != NULL; pp = &(*pp)->m_pNext)
        {
            if (*pp == pEntry)
            {
                *pp = pEntry->m_pNext;
                pEntry->m_fQueued = FALSE;
                break;
            }
        }
        LeaveCriticalSection(&m_cs);
    }

private:
    // 76b96b4a: the milliseconds to the first timeout (INFINITE when none)
    DWORD WaitTime()
    {
        if (m_pFirst == NULL)
            return INFINITE;
        LONGLONG d = m_pFirst->m_due - Now();
        return d > 0 ? (DWORD)(d / 10000) : 0;
    }
    DWORD WorkerLoop()
    {
        for (;;)
        {
            EnterCriticalSection(&m_cs);
            DWORD dw = WaitTime();
            TIMEOUT_ENTRY* pDue = NULL;
            if (dw == 0)
            {
                pDue = m_pFirst;
                m_pFirst = pDue->m_pNext;
                pDue->m_fQueued = FALSE;
            }
            LeaveCriticalSection(&m_cs);
            if (pDue != NULL)
            {
                __try
                {
                    pDue->m_pfn(pDue->m_pvContext);
                }
                __except (TimerExceptionFilter((EXCEPTION_POINTERS*)GetExceptionInformation()))
                {
                }
                continue;
            }
            if (g_fProcessDetach)
                break;
            m_eventChange.Wait(dw);
        }
        return 0;
    }
    static unsigned __stdcall ThreadLoop(void* pv)
    {
        DWORD dw = ((TimeoutManager*)pv)->WorkerLoop();
        FreeLibraryAndExitThread(g_hinst, dw);
        return 0;
    }

    CRITICAL_SECTION m_cs;
    EVENT m_eventChange;
    TIMEOUT_ENTRY* m_pFirst;
    BOOL m_fThread;
};

static TimeoutManager g_timeoutManager;

HRESULT TIMEOUT_ENTRY::TimeoutAfter(LONGLONG delta)
{
    return g_timeoutManager.Add(this, delta);
}

void TIMEOUT_ENTRY::CancelTimeout()
{
    g_timeoutManager.Remove(this);
}

// ---- WORK_QUEUE --------------------------------------------------------------------------------------

class WORK_QUEUE                            // 0x80 bytes
{
public:
    WORK_QUEUE(int threadPriority);         // 76b968ee
    BOOL Init();                            // 76b96994
    void AddRef() { InterlockedIncrement(&m_refs); }
    void Release()                          // 76b96974
    {
        if (InterlockedDecrement(&m_refs) == 0)
            delete this;
    }
    BOOL Start();                           // 76b9650b
    BOOL Add(ES_WORK_ITEM* pItem);          // 76b9657e
    BOOL StartNewThread();                  // 76b9713b

private:
    ~WORK_QUEUE();                          // 76b965bb
    struct DELAYED_THREAD_CREATION : TIMEOUT_ENTRY
    {
        WORK_QUEUE* m_pqueue;
        DELAYED_THREAD_CREATION(WORK_QUEUE* pqueue)     // 76b96bca
        {
            m_pqueue = pqueue;
            m_pvContext = this;
            m_pfn = StaticOnDelayedThreadCreationTimeout;
        }
        static void StaticOnDelayedThreadCreationTimeout(void* pvContext)   // 76b96ad1
        {
            DELAYED_THREAD_CREATION* pdelay = (DELAYED_THREAD_CREATION*)pvContext;
            pdelay->m_pqueue->OnDelayedThreadCreationTimeout();
            delete pdelay;
        }
    };
    BOOL ScheduleNewThreadCreation();       // 76b96eea
    void OnDelayedThreadCreationTimeout();  // 76b96ea7
    void ComputeThreadCreationDelay();      // 76b96533
    DWORD WorkerLoop();                     // 76b96f4d
    static unsigned __stdcall ThreadLoop(void* pv);   // 76b97120
    void UpdateStatistics(const LARGE_INTEGER& tStart, const LARGE_INTEGER& tStop);  // 76b966ac

    enum { m_timingUnits = 100000 };        // 1/100,000 of a second

    HANDLE m_ioCompletionPort;              // +00
    int m_threadPriority;                   // +04
    EVENT m_eventStop;                      // +08
    BOOL m_fClosingDown;                    // +0c
    BOOL m_fInitialized;                    // +10
    ULONG m_timeout;                        // +18
    LONG m_cTotalThreads;                   // +1c
    LONG m_cThreadWaitingOrStartingUp;      // +20
    LONG m_cThreadMinWaiting;               // +24
    ULONG m_msDelayStartNewThread;          // +28
    LARGE_INTEGER m_sumT;                   // +30
    LARGE_INTEGER m_sumTSquared;            // +38
    LARGE_INTEGER m_scale;                  // +40
    ULONG m_n;                              // +48
    LONG m_refs;                            // +4c
    CRITICAL_SECTION m_csClosingDown;       // +50
    CRITICAL_SECTION m_csThreadShutdown;    // +68
};

WORK_QUEUE::WORK_QUEUE(int threadPriority) : m_eventStop(FALSE, FALSE)
{
    m_ioCompletionPort = NULL;
    m_cTotalThreads = 0;
    m_cThreadWaitingOrStartingUp = 0;
    m_threadPriority = threadPriority;
    m_fClosingDown = FALSE;
    m_fInitialized = FALSE;
    m_msDelayStartNewThread = 0;
    m_timeout = 3 * 60 * 1000;
    m_cThreadMinWaiting = 1;
    m_sumT.QuadPart = 0;
    m_sumTSquared.QuadPart = 0;
    m_n = 0;
    QueryPerformanceFrequency(&m_scale);
    m_scale.QuadPart /= m_timingUnits;
    if (m_scale.QuadPart == 0)
        m_scale.QuadPart = 1;
    m_refs = 1;
}

BOOL WORK_QUEUE::Init()
{
    if (!NT_SUCCESS(RtlInitializeCriticalSectionAndSpinCount(&m_csClosingDown, 0x80000fa0)))
        return FALSE;
    if (!NT_SUCCESS(RtlInitializeCriticalSectionAndSpinCount(&m_csThreadShutdown, 0x80000fa0)))
    {
        RtlDeleteCriticalSection(&m_csClosingDown);
        return FALSE;
    }

    m_ioCompletionPort = CreateIoCompletionPort(INVALID_HANDLE_VALUE, NULL, 0, 0);
    if (m_ioCompletionPort != NULL)
        m_fInitialized = TRUE;

    // the limits: comsvcs.dll's, else those of the registry (MaxThreadsPerCPU times the processors)
    GetComsvcsThreadPoolMetrics();
    HKEY hkey = NULL;
    DWORD dwMaxThreadsPerCPU = 0, dwThrottle = 0;
    if (RegOpenKeyW(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\COM3\\MTAThreadPool", &hkey) == ERROR_SUCCESS)
    {
        DWORD dwType = REG_DWORD, cb = sizeof(DWORD);
        if (RegQueryValueExW(hkey, L"MaxThreadsPerCPU", NULL, &dwType, (BYTE*)&dwMaxThreadsPerCPU, &cb) != ERROR_SUCCESS ||
            dwType != REG_DWORD)
            dwMaxThreadsPerCPU = 0;
        cb = sizeof(DWORD);
        if (RegQueryValueExW(hkey, L"Throttle", NULL, &dwType, (BYTE*)&dwThrottle, &cb) != ERROR_SUCCESS ||
            dwType != REG_DWORD)
            dwThrottle = 0;
        RegCloseKey(hkey);
    }
    if (g_cMaxThreads == 0)
    {
        SYSTEM_INFO si;
        ZeroMemory(&si, sizeof(si));
        GetSystemInfo(&si);
        g_cMaxThreads = si.dwNumberOfProcessors * dwMaxThreadsPerCPU;
    }
    if (g_ulThrottle == 0)
        g_ulThrottle = dwThrottle;
    return m_fInitialized;
}

WORK_QUEUE::~WORK_QUEUE()
{
    if (m_fInitialized)
    {
        EnterCriticalSection(&m_csClosingDown);
        m_fClosingDown = TRUE;
        m_eventStop.Reset();
        LeaveCriticalSection(&m_csClosingDown);

        if (m_ioCompletionPort != NULL)
        {
            if (!g_fProcessDetach)
            {
                while (m_cTotalThreads > 0)
                {
                    if (!PostQueuedCompletionStatus(m_ioCompletionPort, 0, 0, NULL))
                        break;
                    m_eventStop.Wait();
                }
            }
            CloseHandle(m_ioCompletionPort);
        }
        // wait for the last thread out
        EnterCriticalSection(&m_csThreadShutdown);
        LeaveCriticalSection(&m_csThreadShutdown);
        RtlDeleteCriticalSection(&m_csClosingDown);
        RtlDeleteCriticalSection(&m_csThreadShutdown);
    }
}

BOOL WORK_QUEUE::StartNewThread()
{
    EnterCriticalSection(&m_csClosingDown);
    if (m_fClosingDown)
    {
        LeaveCriticalSection(&m_csClosingDown);
        return TRUE;
    }
    InterlockedIncrement(&m_cTotalThreads);
    LeaveCriticalSection(&m_csClosingDown);

    // the thread starts without the impersonation of this one
    HANDLE hToken = NULL;
    OpenThreadToken(GetCurrentThread(), TOKEN_IMPERSONATE, TRUE, &hToken);
    if (hToken != NULL)
        SetThreadToken(NULL, NULL);

    IncrementLibraryUsageCount(g_hinst, 1);
    unsigned threadId;
    HANDLE hThread = (HANDLE)_beginthreadex(NULL, 0, ThreadLoop, this, 0, &threadId);

    if (hToken != NULL)
    {
        SetThreadToken(NULL, hToken);
        CloseHandle(hToken);
    }

    if (hThread != NULL)
    {
        InterlockedIncrement(&m_cThreadWaitingOrStartingUp);
        CloseHandle(hThread);
        return TRUE;
    }
    FreeLibrary(g_hinst);
    InterlockedDecrement(&m_cTotalThreads);
    return FALSE;
}

BOOL WORK_QUEUE::ScheduleNewThreadCreation()
{
    LONG msDelay = m_msDelayStartNewThread;
    if (msDelay == 0)
        return StartNewThread();
    TIMEOUT_ENTRY* pdelay = new DELAYED_THREAD_CREATION(this);
    if (pdelay == NULL)
        return FALSE;
    if (FAILED(pdelay->TimeoutAfter((LONGLONG)msDelay * 1000 * 10)))
    {
        delete pdelay;
        return FALSE;
    }
    return TRUE;
}

void WORK_QUEUE::OnDelayedThreadCreationTimeout()
{
    if (m_cThreadWaitingOrStartingUp == 0)
    {
        if (!StartNewThread())
            FATAL_ERROR();
    }
}

void WORK_QUEUE::ComputeThreadCreationDelay()
{
    ULONG cThreads = m_cTotalThreads - m_cThreadWaitingOrStartingUp;
    ULONG l = cThreads >> 4;    // no delay until 16 threads are busy
    ULONG ms = 0;
    while (l != 0)
    {
        ms = (ms == 0) ? 1 : ms * 2;
        l >>= 2;
    }
    ms <<= g_ulThrottle;
    if (ms == 0 && cThreads >= 16)
        ms = 0x10000;
    m_msDelayStartNewThread = ms < 0x10000 ? ms : 0x10000;
}

BOOL WORK_QUEUE::Start()
{
    if (m_cThreadWaitingOrStartingUp == 0 && !StartNewThread())
        FailFastStr(L"WORKER_QUEUE: StartNewThread", ES_WFILE, __LINE__, TRUE, TRUE);
    return TRUE;
}

BOOL WORK_QUEUE::Add(ES_WORK_ITEM* pItem)
{
    BOOL f = FALSE;
    EnterCriticalSection(&m_csClosingDown);
    if (!m_fClosingDown && pItem != NULL)
        f = PostQueuedCompletionStatus(m_ioCompletionPort, 0, (ULONG_PTR)pItem, NULL);
    LeaveCriticalSection(&m_csClosingDown);
    return f;
}

// 76b96675
static void AddTo(LARGE_INTEGER& d, const LARGE_INTEGER& a)
{
    LONG oldLowPart = InterlockedExchangeAdd((LONG*)&d.LowPart, a.LowPart);
    if ((ULONG)oldLowPart + (ULONG)a.LowPart < (ULONG)oldLowPart)
        InterlockedIncrement(&d.HighPart);
    InterlockedExchangeAdd(&d.HighPart, a.HighPart);
}

void WORK_QUEUE::UpdateStatistics(const LARGE_INTEGER& tStart, const LARGE_INTEGER& tStop)
{
    ULONG n = InterlockedIncrement((LONG*)&m_n);
    LARGE_INTEGER t, tSquared;
    t.QuadPart = (tStop.QuadPart - tStart.QuadPart) / m_scale.QuadPart;
    tSquared.QuadPart = t.QuadPart * t.QuadPart;
    AddTo(m_sumT, t);
    AddTo(m_sumTSquared, tSquared);

    if (n > 1000 && n % 32 == 0)
    {
        double sumT = (double)m_sumT.QuadPart;
        double sumTSquared = (double)m_sumTSquared.QuadPart;
        if (sumTSquared > 4.61169E+18)
        {
            m_n = 0;
            m_sumT.QuadPart = 0;
            m_sumTSquared.QuadPart = 0;
        }
        else
        {
            double S2 = ((double)n * sumTSquared - sumT * sumT) / ((double)n * (double)(n - 1));
            if (S2 < 0)
                return;
            double S = sqrt(S2);
            double msS = S * 1000.0 / m_timingUnits;
            double msMean = sumT * 1000.0 / m_timingUnits / n;
            m_timeout = (LONG)(msMean + 30.0 * msS);
            m_cThreadMinWaiting = (LONG)(1.0 * msS / msMean + 1.0);
        }
    }
}

DWORD WORK_QUEUE::WorkerLoop()
{
    BOOL fCoInitialized = FALSE;
    SetThreadPriority(GetCurrentThread(), m_threadPriority);

    for (;;)
    {
        ES_WORK_ITEM* pItem = NULL;
        DWORD cbTransferred;
        LPOVERLAPPED pOverlapped;
        ULONG timeoutUsed = m_timeout;

        InterlockedIncrement(&m_cThreadWaitingOrStartingUp);
        BOOL ioSuccess = GetQueuedCompletionStatus(m_ioCompletionPort, &cbTransferred, (ULONG_PTR*)&pItem,
                                                   &pOverlapped, timeoutUsed);
        ULONG cWaiting = InterlockedDecrement(&m_cThreadWaitingOrStartingUp);

        if (pItem != NULL)
        {
            // the last waiting thread takes work: another is made, unless the pool is at its maximum
            ComputeThreadCreationDelay();
            if (cWaiting == 0 && (g_cMaxThreads == 0 || (ULONG)m_cTotalThreads < g_cMaxThreads))
            {
                if (!ScheduleNewThreadCreation())
                    FailFastStr(L"WORK_QUEUE: ScheduleNewThreadCreation", ES_WFILE, __LINE__, TRUE, TRUE);
            }

            if (!fCoInitialized)
            {
                HRESULT hr = CoInitializeEx(NULL, COINIT_MULTITHREADED | COINIT_DISABLE_OLE1DDE);
                if (SUCCEEDED(hr) || hr == RPC_E_CHANGED_MODE)
                    fCoInitialized = TRUE;
            }
            if (!fCoInitialized)
            {
                // no COM on this thread: the item goes back to the queue
                Add(pItem);
                continue;
            }

            __try
            {
                LARGE_INTEGER timeStart, timeStop;
                BOOL fTime = QueryPerformanceCounter(&timeStart);
                pItem->WorkerRoutine(pItem->Parameter);     // pItem may be gone now
                QueryPerformanceCounter(&timeStop);
                if (fTime && !m_fClosingDown)
                    UpdateStatistics(timeStart, timeStop);
            }
            __except (CallComSvcsExceptionFilter(GetExceptionInformation(), NULL, NULL))
            {
            }
        }
        else if (!ioSuccess && GetLastError() == WAIT_TIMEOUT)
        {
            EnterCriticalSection(&m_csClosingDown);
            BOOL fClosingDown = m_fClosingDown;
            LeaveCriticalSection(&m_csClosingDown);
            if (fClosingDown || m_cThreadMinWaiting <= m_cThreadWaitingOrStartingUp)
                break;
        }
        else if (ioSuccess)
        {
            // the wake-up of the close
            m_timeout = 0;
        }
        else
        {
            Print("WORK_QUEUE: weird error 0x%08x...\n", GetLastError());
            break;
        }
    }

    if (fCoInitialized)
        CoUninitialize();

    EnterCriticalSection(&m_csThreadShutdown);
    InterlockedDecrement(&m_cTotalThreads);
    if (m_eventStop.IsInitialized())
        m_eventStop.Set();
    LeaveCriticalSection(&m_csThreadShutdown);
    return 0;
}

unsigned __stdcall WORK_QUEUE::ThreadLoop(void* pv)
{
    WORK_QUEUE* pQueue = (WORK_QUEUE*)pv;
    InterlockedDecrement(&pQueue->m_cThreadWaitingOrStartingUp);   // StartNewThread counted it
    DWORD dw = pQueue->WorkerLoop();
    FreeLibraryAndExitThread(g_hinst, dw);
    return 0;
}

// ---- the queues ----------------------------------------------------------------------------------------

class WorkerQueues                          // 76ba0324
{
public:
    WorkerQueues() : m_lock(0) { m_rgQueues[0] = m_rgQueues[1] = m_rgQueues[2] = NULL; }    // 76b97335
    ~WorkerQueues() { Stop(); }                                                            // 76b9736d
    // 76b9722b: the queue of a type (Critical 0, Delayed 1, HyperCritical 2), made at its first use, with
    // a reference
    WORK_QUEUE* GetQueue(int iQueue)
    {
        Lock();
        WORK_QUEUE* pQueue = m_rgQueues[iQueue];
        if (pQueue != NULL)
            pQueue->AddRef();
        Unlock();
        if (pQueue != NULL)
            return pQueue;

        int priority = THREAD_PRIORITY_NORMAL;
        if (iQueue == 0)
            priority = THREAD_PRIORITY_ABOVE_NORMAL;
        else if (iQueue == 2)
            priority = THREAD_PRIORITY_HIGHEST;
        WORK_QUEUE* pNew = new WORK_QUEUE(priority);
        if (pNew == NULL)
            return NULL;
        if (!pNew->Init())
        {
            pNew->Release();
            return NULL;
        }
        pQueue = (WORK_QUEUE*)InterlockedCompareExchangePointer((PVOID*)&m_rgQueues[iQueue], pNew, NULL);
        if (pQueue == NULL)
        {
            if (!pNew->StartNewThread())
                CallComSvcsLogError(E_OUTOFMEMORY, 0xc0021504, L"", TRUE);
            pQueue = pNew;
        }
        else
            pNew->Release();
        pQueue->AddRef();
        return pQueue;
    }
    // 76b96b17
    void Stop()
    {
        for (int i = 0; i < 3; i++)
        {
            Lock();
            WORK_QUEUE* pQueue = (WORK_QUEUE*)InterlockedExchangePointer((PVOID*)&m_rgQueues[i], NULL);
            if (pQueue != NULL)
                pQueue->Release();
            Unlock();
        }
    }
private:
    // 76b96ae9: a spin lock
    void Lock() { while (InterlockedExchange(&m_lock, 1) != 0) Sleep(0); }
    void Unlock() { m_lock = 0; }
    WORK_QUEUE* m_rgQueues[3];
    LONG m_lock;
};

static WorkerQueues g_workerQueues;

// 76b97302: WorkerQueueItem::QueueTo: TRUE when the item was queued
BOOL EsQueueToWorkerQueue(void* pvItem, int iQueue)
{
    WORK_QUEUE* pQueue = g_workerQueues.GetQueue(iQueue);
    if (pQueue == NULL)
        return FALSE;
    pQueue->Add((ES_WORK_ITEM*)pvItem);
    pQueue->Release();
    return TRUE;
}

// 76b96bb6
static void StopWorkerQueues()
{
    g_workerQueues.Stop();
}

// 76b963fa: txf's part of DllMain
EXTERN_C BOOL WINAPI TxfDllMain(HINSTANCE hInstance, DWORD dwReason, LPVOID)
{
    if (dwReason == DLL_PROCESS_ATTACH)
        g_hinst = hInstance;
    else if (dwReason == DLL_PROCESS_DETACH)
    {
        g_fProcessDetach = TRUE;
        StopWorkerQueues();
    }
    return TRUE;
}
