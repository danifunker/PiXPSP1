//
// errlog.cpp: the failure, exception and event log layer of es.dll (esdebug.h), written after es.dll
// of XP SP1 (76b8b4cf-76b8c2a0; its source has no __FILE__ string and is in no tree). A failure raises
// ES_EXCEPTION_CODE with a message id of COMRes.dll's message table, the event log category and the
// insertion strings (the file, the line, then what the failure adds); the filter of the method that
// catches it reports the entry to the event log, source "EventSystem" (or, when that source cannot be
// registered, to the text log %windir%\EventSystem.log), and returns EVENT_E_INTERNALERROR.
// The call stack of an exception is walked with COM+ util's StackWalker (stackwalk.cpp of
// com\complus\util, whose object es.dll links as XP's did).
//
// Deviations: the file names of the entries are those of this tree (__FILE__); the text log formats
// its messages from es.dll's own module, as the binary does (es.dll has no message table, so the
// entries show their insertion strings).
//

#include "es.h"
#include "..\inc\stackwalk.h"

// ---- strings ----------------------------------------------------------------------------------------

// 76b8b6b0: an unsigned number in decimal
static void UlongToDecimal(ULONG ul, LPWSTR psz)
{
    int cch = 0;
    for (ULONG u = ul; u > 0; u /= 10)
        cch++;
    psz[cch] = L'\0';
    for (; ul > 0; ul /= 10)
        psz[--cch] = (WCHAR)(L'0' + ul % 10);
}

// 76b8b67a: eight hexadecimal digits
static void DwordToHex(DWORD dw, LPWSTR psz)
{
    for (int i = 0; i < 8; i++)
        psz[i] = L"0123456789ABCDEF"[(dw >> (28 - 4 * i)) & 0xf];
    psz[8] = L'\0';
}

// 76b8b605: "0x" and eight hexadecimal digits of an address
static void AddressToString(ULONG_PTR addr, LPWSTR psz)
{
    psz[0] = L'0';
    psz[1] = L'x';
    DwordToHex((DWORD)addr, psz + 2);
}

// 76b8b4cf
static LPWSTR AnsiToWide(LPCSTR psz, LPWSTR pwsz, int cch)
{
    MultiByteToWideChar(CP_ACP, 0, psz, -1, pwsz, cch);
    return pwsz;
}

// ---- the loggers (es.dll's copies of COM+ util's EventLogLogger and TextFileLogger) -----------------

class CEsLogger                                         // vtable 76b78270
{
public:
    virtual ~CEsLogger() {}
    virtual void Report(WORD wType, WORD wCategory, DWORD dwEventID, WORD wNumStrings,
                        UINT cbData, LPCWSTR* ppszStrings, void* pvData) = 0;
};

class CEsEventLogLogger : public CEsLogger              // vtable 76b782c4
{
public:
    CEsEventLogLogger(HANDLE hEventSource) : m_hEventSource(hEventSource) {}
    ~CEsEventLogLogger() { DeregisterEventSource(m_hEventSource); }          // 76b8b701
    void Report(WORD wType, WORD wCategory, DWORD dwEventID, WORD wNumStrings,
                UINT cbData, LPCWSTR* ppszStrings, void* pvData)             // 76b98ba5
    {
        ReportEventW(m_hEventSource, wType, wCategory, dwEventID, NULL, wNumStrings, cbData,
                     ppszStrings, pvData);
    }
private:
    HANDLE m_hEventSource;
};

class CEsTextFileLogger : public CEsLogger              // vtable 76b782dc
{
public:
    CEsTextFileLogger(LPCWSTR pszEventSource);                               // 76b8b71b
    ~CEsTextFileLogger();                                                    // 76b8b7bf
    void Report(WORD wType, WORD wCategory, DWORD dwEventID, WORD wNumStrings,
                UINT cbData, LPCWSTR* ppszStrings, void* pvData);            // 76b8b7ed
private:
    void Write(LPCWSTR pwsz, int cch)
    {
        DWORD cbWritten;
        WriteFile(m_hFile, pwsz, cch * sizeof(WCHAR), &cbWritten, NULL);
    }
    HANDLE m_hFile;
    HANDLE m_hMutex;
    LPCWSTR m_pszEventSource;
};

CEsTextFileLogger::CEsTextFileLogger(LPCWSTR pszEventSource)
{
    m_hFile = INVALID_HANDLE_VALUE;
    m_hMutex = NULL;
    m_pszEventSource = pszEventSource;

    m_hMutex = CreateMutexW(NULL, FALSE, L"fba30532-d5bb-11d2-a40b-3078302c2030");
    if (m_hMutex == NULL)
        return;
    WCHAR szPath[MAX_PATH + 4];
    if (GetWindowsDirectoryW(szPath, MAX_PATH) == 0)
        return;
    lstrcatW(szPath, L"\\");
    lstrcatW(szPath, m_pszEventSource);
    lstrcatW(szPath, L".log");
    m_hFile = CreateFileW(szPath, GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_ALWAYS,
                          FILE_FLAG_WRITE_THROUGH | FILE_ATTRIBUTE_NORMAL, NULL);
}

CEsTextFileLogger::~CEsTextFileLogger()
{
    if (m_hMutex != NULL)
        CloseHandle(m_hMutex);
    if (m_hFile != INVALID_HANDLE_VALUE)
        CloseHandle(m_hFile);
}

void CEsTextFileLogger::Report(WORD wType, WORD wCategory, DWORD dwEventID, WORD wNumStrings,
                               UINT cbData, LPCWSTR* ppszStrings, void* pvData)
{
    WCHAR szBuf[1024];
    WCHAR szCat[80];
    SYSTEMTIME st;
    int cch;

    if (m_hMutex == NULL || m_hFile == INVALID_HANDLE_VALUE)
        return;

    WaitForSingleObject(m_hMutex, INFINITE);
    SetFilePointer(m_hFile, 0, NULL, FILE_END);

    cch = wsprintfW(szBuf, L"===================== %s =====================\r\n", m_pszEventSource);
    Write(szBuf, cch);

    GetLocalTime(&st);
    cch = wsprintfW(szBuf, L"Time:  %d/%d/%d  %02d:%02d:%02d.%03d\r\n", st.wMonth, st.wDay, st.wYear,
                    st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    Write(szBuf, cch);

    LPCWSTR pszType;
    switch (wType)
    {
    case EVENTLOG_ERROR_TYPE:       pszType = L"Error"; break;
    case EVENTLOG_WARNING_TYPE:     pszType = L"Warning"; break;
    case EVENTLOG_INFORMATION_TYPE: pszType = L"Information"; break;
    default:                        pszType = L"Unknown Type"; break;
    }
    cch = wsprintfW(szBuf, L"Type: %s\r\n", pszType);
    Write(szBuf, cch);

    if (FormatMessageW(FORMAT_MESSAGE_FROM_HMODULE | FORMAT_MESSAGE_ARGUMENT_ARRAY | 0xff, g_hModule,
                       wCategory, 0, szCat, 80, (va_list*)ppszStrings) == 0)
        cch = wsprintfW(szBuf, L"Category: %hd\r\n", wCategory);
    else
        cch = wsprintfW(szBuf, L"Category: %s\r\n", szCat);
    Write(szBuf, cch);

    cch = wsprintfW(szBuf, L"Event ID: %d\r\n", dwEventID & 0xffff);
    Write(szBuf, cch);

    cch = FormatMessageW(FORMAT_MESSAGE_FROM_HMODULE | FORMAT_MESSAGE_ARGUMENT_ARRAY | 0xff, g_hModule,
                         dwEventID, 0, szBuf, 1024, (va_list*)ppszStrings);
    if (cch == 0)
    {
        cch = wsprintfW(szBuf, L"The description for this event could not be found. It contains the following insertion string(s):\r\n");
        Write(szBuf, cch);
        for (WORD i = 0; i < wNumStrings; i++)
        {
            Write(ppszStrings[i], lstrlenW(ppszStrings[i]));
            Write(L"\r\n", 2);
        }
    }
    else
    {
        Write(szBuf, cch);
        Write(L"\r\n", 2);
    }

    if (cbData > 0)
    {
        Write(L"Raw data: ", 10);
        for (UINT i = 0; i < cbData; i++)
        {
            cch = wsprintfW(szBuf, L"%02x ", ((BYTE*)pvData)[i]);
            Write(szBuf, cch);
        }
        Write(L"\r\n", 2);
    }

    ReleaseMutex(m_hMutex);
}

// ---- the report ---------------------------------------------------------------------------------------

// 76b8bdca
void EsReportEvent(DWORD dwMessage, WORD wCategory, LPCWSTR* ppszStrings, WORD cStrings)
{
    // the type of the entry is the severity of the message
    WORD wType;
    switch (dwMessage >> 30)
    {
    case 0:  wType = EVENTLOG_SUCCESS; break;
    case 1:  wType = EVENTLOG_INFORMATION_TYPE; break;
    case 3:  wType = EVENTLOG_ERROR_TYPE; break;
    default: wType = EVENTLOG_WARNING_TYPE; break;
    }

    HANDLE hEventSource = RegisterEventSourceW(NULL, L"EventSystem");
    if (hEventSource != NULL)
    {
        CEsEventLogLogger logger(hEventSource);
        logger.Report(wType, wCategory, dwMessage, cStrings, 0, ppszStrings, NULL);
    }
    else
    {
        CEsTextFileLogger logger(L"EventSystem");
        logger.Report(wType, wCategory, dwMessage, cStrings, 0, ppszStrings, NULL);
    }
}

// 76b8c072
void __cdecl EsLogEvent(WORD wCategory, DWORD dwMessage, int cStrings, ...)
{
    LPCWSTR* ppsz = (LPCWSTR*)_alloca(cStrings * sizeof(LPCWSTR));
    va_list va;
    va_start(va, cStrings);
    for (int i = 0; i < cStrings; i++)
        ppsz[i] = va_arg(va, LPCWSTR);
    va_end(va);
    EsReportEvent(dwMessage, wCategory, ppsz, (WORD)cStrings);
}

// 76b8bf7f (nothing is logged for E_OUTOFMEMORY)
void __cdecl EsLogEventHr(WORD wCategory, DWORD dwMessage, HRESULT hr, int cStrings, ...)
{
    if (hr == E_OUTOFMEMORY)
        return;
    WCHAR szHr[9];
    DwordToHex(hr, szHr);
    LPCWSTR* ppsz = (LPCWSTR*)_alloca((cStrings + 1) * sizeof(LPCWSTR));
    ppsz[0] = szHr;
    va_list va;
    va_start(va, cStrings);
    for (int i = 1; i < cStrings + 1; i++)
        ppsz[i] = va_arg(va, LPCWSTR);
    va_end(va);
    EsReportEvent(dwMessage, wCategory, ppsz, (WORD)(cStrings + 1));
}

// 76b8bfe8: the error's number and its text
void __cdecl EsLogEventWin32(WORD wCategory, DWORD dwMessage, DWORD dwError, int cStrings, ...)
{
    LPWSTR pszText = NULL;
    FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | 0xff, NULL, dwError,
                   0, (LPWSTR)&pszText, 0, NULL);
    WCHAR szError[12];
    UlongToDecimal(dwError, szError);
    LPCWSTR* ppsz = (LPCWSTR*)_alloca((cStrings + 2) * sizeof(LPCWSTR));
    ppsz[0] = szError;
    ppsz[1] = pszText;
    va_list va;
    va_start(va, cStrings);
    for (int i = 2; i < cStrings + 2; i++)
        ppsz[i] = va_arg(va, LPCWSTR);
    va_end(va);
    EsReportEvent(dwMessage, wCategory, ppsz, (WORD)(cStrings + 2));
    LocalFree(pszText);
}

// ---- the failures ------------------------------------------------------------------------------------

// 76b8b50b: HKLM\SOFTWARE\Microsoft\EventSystem "Debug" (a DWORD) not 0: break into the debugger first
static void EsDebugBreakIfAsked(void)
{
    HKEY hkey = NULL;
    DWORD dwDebug = 0;
    DWORD cb = sizeof(dwDebug);
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\EventSystem", 0, KEY_ALL_ACCESS,
                      &hkey) == ERROR_SUCCESS)
    {
        RegQueryValueExW(hkey, L"Debug", NULL, NULL, (BYTE*)&dwDebug, &cb);
        RegCloseKey(hkey);
    }
    if (dwDebug != 0)
        DebugBreak();
}

// 76b8bad2
BOOL EsFailFast(LPCWSTR pszFile, int nLine, DWORD dwMessage, WORD wCategory)
{
    WCHAR szLine[12];
    UlongToDecimal(nLine, szLine);
    ULONG_PTR args[4] = { dwMessage, wCategory, (ULONG_PTR)pszFile, (ULONG_PTR)szLine };
    EsDebugBreakIfAsked();
    RaiseException(ES_EXCEPTION_CODE, 0, 4, args);
    return FALSE;
}

// 76b8bb1a
BOOL EsFailHr(LPCWSTR pszFile, int nLine, WORD wCategory, HRESULT hr)
{
    WCHAR szHr[9];
    DwordToHex(hr, szHr);
    WCHAR szLine[12];
    UlongToDecimal(nLine, szLine);
    DWORD dwMessage;
    if (hr == REGDB_E_CLASSNOTREG || hr == REGDB_E_IIDNOTREG)
        dwMessage = ES_MSG_FAILED_CLASS;
    else if (hr == E_OUTOFMEMORY)
        dwMessage = ES_MSG_OUT_OF_MEMORY;
    else
        dwMessage = ES_MSG_FAILED_HR;
    ULONG_PTR args[5] = { dwMessage, wCategory, (ULONG_PTR)pszFile, (ULONG_PTR)szLine, (ULONG_PTR)szHr };
    EsDebugBreakIfAsked();
    RaiseException(ES_EXCEPTION_CODE, 0, 5, args);
    return FALSE;
}

// 76b8bb9e (the text of the error is LocalAlloc'ed by FormatMessage; the filter frees it)
BOOL EsFailWin32(LPCWSTR pszFile, int nLine, WORD wCategory, LPCWSTR pszApi)
{
    WCHAR szLine[12];
    UlongToDecimal(nLine, szLine);
    DWORD dwError = GetLastError();
    LPWSTR pszText = NULL;
    FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | 0xff, NULL, dwError,
                   0, (LPWSTR)&pszText, 0, NULL);
    WCHAR szError[12];
    UlongToDecimal(dwError, szError);
    ULONG_PTR args[7] = { ES_MSG_FAILED_WIN32, wCategory, (ULONG_PTR)pszFile, (ULONG_PTR)szLine,
                          (ULONG_PTR)pszApi, (ULONG_PTR)pszText, (ULONG_PTR)szError };
    EsDebugBreakIfAsked();
    RaiseException(ES_EXCEPTION_CODE, 0, 7, args);
    return FALSE;
}

// 76b8bc27
BOOL EsFailAssert(LPCWSTR pszFile, int nLine, WORD wCategory, LPCWSTR pszExpr)
{
    WCHAR szLine[12];
    UlongToDecimal(nLine, szLine);
    ULONG_PTR args[5] = { ES_MSG_ASSERT, wCategory, (ULONG_PTR)pszFile, (ULONG_PTR)szLine,
                          (ULONG_PTR)pszExpr };
    EsDebugBreakIfAsked();
    RaiseException(ES_EXCEPTION_CODE, 0, 5, args);
    return FALSE;
}

// 76b8b56e
void EsRaisePointerException(void)
{
    EsDebugBreakIfAsked();
    RaiseException(E_POINTER, 0, 0, NULL);
}

// ---- exceptions -----------------------------------------------------------------------------------

// 76b8bc76: the call stack of a context as text, "module!symbol+0xN" a line (on the COM task
// allocator; the binary never frees it); NULL when it cannot be walked
static LPWSTR GetStackText(const CONTEXT* pContext)
{
    LPWSTR pszStack = NULL;
    StackWalker walker(GetCurrentProcess());
    Symbol* pFirst = walker.CreateStackTrace(pContext, NULL);
    if (pFirst != NULL)
    {
        int cch = 2;
        for (Symbol* p = pFirst; p != NULL; p = p->next())
        {
            if (p->moduleName() != NULL)
            {
                cch += lstrlenA(p->moduleName());
                if (p->symbolName() != NULL)
                    cch++;
            }
            if (p->symbolName() != NULL)
                cch += lstrlenA(p->symbolName());
            cch += 0x15;
        }
        cch++;

        LPSTR pszText = (LPSTR)_alloca((cch + 3) & ~3);
        lstrcpyA(pszText, "\n");
        Symbol* p = pFirst;
        while (p != NULL)
        {
            if (p->moduleName() != NULL)
            {
                lstrcatA(pszText, p->moduleName());
                if (p->symbolName() != NULL)
                    lstrcatA(pszText, "!");
            }
            if (p->symbolName() != NULL)
                lstrcatA(pszText, p->symbolName());
            char szOffset[16];
            wsprintfA(szOffset, "+0x%x\n", (DWORD)p->displacement());
            lstrcatA(pszText, szOffset);
            Symbol* pNext = p->next();
            delete p;
            p = pNext;
        }
        pszStack = AnsiToWide(pszText, (LPWSTR)CoTaskMemAlloc(cch * sizeof(WCHAR)), cch);
    }
    return pszStack;
}

// 76b8be62: an access violation: its address, the address accessed, the extra strings, the stack
static void LogAccessViolation(WORD cExtra, DWORD dwMessage, WORD wCategory, ULONG_PTR addr,
                               ULONG_PTR addrAccessed, const CONTEXT* pContext, LPCWSTR* ppszExtra)
{
    LPWSTR pszStack = GetStackText(pContext);
    LPCWSTR* ppsz = (LPCWSTR*)_alloca((WORD)(cExtra + 3) * sizeof(LPCWSTR));
    WCHAR szAddr[11], szAccessed[11];
    AddressToString(addr, szAddr);
    AddressToString(addrAccessed, szAccessed);
    ppsz[0] = szAddr;
    ppsz[1] = szAccessed;
    WORD i;
    for (i = 0; i < cExtra; i++)
        ppsz[2 + i] = ppszExtra[i];
    ppsz[2 + i] = pszStack != NULL ? pszStack : L"";
    EsReportEvent(dwMessage, wCategory, ppsz, (WORD)(cExtra + 3));
}

// 76b8bef2: another exception: its code, its address, the extra strings, the stack
static void LogException(WORD cExtra, DWORD dwMessage, WORD wCategory, DWORD dwCode, ULONG_PTR addr,
                         const CONTEXT* pContext, LPCWSTR* ppszExtra)
{
    LPWSTR pszStack = GetStackText(pContext);
    LPCWSTR* ppsz = (LPCWSTR*)_alloca(((WORD)(cExtra + 3) + 1) * sizeof(LPCWSTR));
    WCHAR szCode[9], szAddr[11];
    DwordToHex(dwCode, szCode);
    AddressToString(addr, szAddr);
    ppsz[0] = szCode;
    ppsz[1] = szAddr;
    WORD i;
    for (i = 0; i < cExtra; i++)
        ppsz[2 + i] = ppszExtra[i];
    ppsz[2 + i] = pszStack != NULL ? pszStack : L"";
    EsReportEvent(dwMessage, wCategory, ppsz, (WORD)(cExtra + 3));
}

// 76b8c0b6
int EsExceptionFilter(EXCEPTION_POINTERS* pep, HRESULT* phr)
{
    __try
    {
        EXCEPTION_RECORD* per = pep->ExceptionRecord;
        DWORD dwCode = per->ExceptionCode;

        // a breakpoint or a single step: the debugger's
        if (dwCode == EXCEPTION_BREAKPOINT || dwCode == EXCEPTION_SINGLE_STEP)
            return EXCEPTION_CONTINUE_SEARCH;

        if (dwCode == (DWORD)E_POINTER)
        {
            *phr = E_POINTER;
            return EXCEPTION_EXECUTE_HANDLER;
        }

        if (dwCode == ES_EXCEPTION_CODE)
        {
            // an es.dll failure: its entry, then EVENT_E_INTERNALERROR (E_OUTOFMEMORY for an allocation)
            *phr = EVENT_E_INTERNALERROR;
            EsReportEvent((DWORD)per->ExceptionInformation[0], (WORD)per->ExceptionInformation[1],
                          (LPCWSTR*)&per->ExceptionInformation[2], (WORD)(per->NumberParameters - 2));
            if (per->ExceptionInformation[0] == ES_MSG_FAILED_WIN32)
                LocalFree((HLOCAL)per->ExceptionInformation[5]);
            else if (per->ExceptionInformation[0] == ES_MSG_OUT_OF_MEMORY)
                *phr = E_OUTOFMEMORY;
            return EXCEPTION_EXECUTE_HANDLER;
        }

        // any other exception in es.dll: logged, and caught unless the key
        // HKLM\Software\Microsoft\EventSystem\IgnoreSystemExceptions exists (then it goes on, to the
        // debugger or the end of the process)
        *phr = EVENT_E_INTERNALEXCEPTION;
        if (dwCode == EXCEPTION_ACCESS_VIOLATION)
            LogAccessViolation(0, ES_MSG_ACCESS_VIOLATION, ES_CAT_TIER1, (ULONG_PTR)per->ExceptionAddress,
                               per->ExceptionInformation[1], pep->ContextRecord, NULL);
        else
            LogException(0, ES_MSG_EXCEPTION, ES_CAT_TIER1, dwCode, (ULONG_PTR)per->ExceptionAddress,
                         pep->ContextRecord, NULL);
        HKEY hkey;
        if (RegOpenKeyW(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\EventSystem\\IgnoreSystemExceptions",
                        &hkey) != ERROR_SUCCESS)
            return EXCEPTION_EXECUTE_HANDLER;
        RegCloseKey(hkey);
        return EXCEPTION_CONTINUE_SEARCH;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        *phr = EVENT_E_INTERNALEXCEPTION;
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

// 76b8c1d5: around a call into user code (a subscriber, a publisher filter): es.dll's own failures and
// the debugger's exceptions go on; any other is logged with the method and the interface and caught,
// *phr = EVENT_E_USER_EXCEPTION
int EsUserExceptionFilter(EXCEPTION_POINTERS* pep, WORD wCategory, REFIID riid, LPCWSTR pszMethod,
                          HRESULT* phr)
{
    __try
    {
        EXCEPTION_RECORD* per = pep->ExceptionRecord;
        DWORD dwCode = per->ExceptionCode;
        if (dwCode == EXCEPTION_BREAKPOINT || dwCode == EXCEPTION_SINGLE_STEP || dwCode == ES_EXCEPTION_CODE)
            return EXCEPTION_CONTINUE_SEARCH;

        LPOLESTR pszIID = NULL;
        StringFromIID(riid, &pszIID);
        LPCWSTR rgpszExtra[2] = { pszMethod, pszIID };
        if (dwCode == EXCEPTION_ACCESS_VIOLATION)
            LogAccessViolation(2, ES_MSG_USER_ACCESS_VIOLATION, wCategory, (ULONG_PTR)per->ExceptionAddress,
                               per->ExceptionInformation[1], pep->ContextRecord, rgpszExtra);
        else
            LogException(2, ES_MSG_USER_EXCEPTION, wCategory, dwCode, (ULONG_PTR)per->ExceptionAddress,
                         pep->ContextRecord, rgpszExtra);
        CoTaskMemFree(pszIID);
        *phr = EVENT_E_USER_EXCEPTION;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        *phr = EVENT_E_INTERNALEXCEPTION;
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

// ---- the event source --------------------------------------------------------------------------------

// 76b8b584: the EventMessageFile of the source EventSystem (cbPath bytes)
bool EsGetEventMessageFile(LPWSTR pszPath, DWORD cbPath)
{
    WCHAR szKey[MAX_PATH];
    lstrcpyW(szKey, L"SYSTEM\\CurrentControlSet\\Services\\EventLog\\Application\\");
    lstrcatW(szKey, L"EventSystem");
    HKEY hkey;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, szKey, 0, KEY_ALL_ACCESS, &hkey) != ERROR_SUCCESS)
        return false;
    LONG lr = RegQueryValueExW(hkey, L"EventMessageFile", NULL, NULL, (BYTE*)pszPath, &cbPath);
    RegCloseKey(hkey);
    return lr == ERROR_SUCCESS;
}
