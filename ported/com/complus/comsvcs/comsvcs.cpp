//
// comsvcs.cpp: the DLL of comsvcs.dll, the COM+ Services of XP SP1 (com1x\src\comsvcs\comsvcs of the
// COM+ tree, which no tree has), and the exports reconstructed so far, written after the x86 image
// of the XP SP1 CD.
//
// The DLL of XP is an ATL 3.0 module of 54 classes (the activators of the stages, the contexts and
// their properties, activities, transactions, security, the shared property manager, object pooling,
// the CRM, queued components, the instance tracker, the COM+ events, the trust manager ...), plus
// MTSPackage and the event server, and the proxies of about 170 interfaces. None of these is
// reconstructed yet: DllGetClassObject knows no class, DllRegisterServer registers the event log
// source and the type library only. Not exported yet: CoCreateActivity, MTSCreateActivity,
// CoEnterServiceDomain, CoLeaveServiceDomain, CoLoadServices, RecycleSurrogate,
// ComSvcsExceptionFilter, CosGetCallContext, DispManGetContext, GetMTAThreadPoolMetrics,
// GetTrkSvrObject, CoCreateStdTrustable, CoVerifyTrust, RegisterComEvents (ole32 finds
// CoLoadServices and ComSvcsExceptionFilter by GetProcAddress and does without them; nothing imports
// them).
//

#include <windows.h>
#include <objbase.h>
#include <comsvcs.h>
#include <comres.h>
#include "svcerr.h"

//
// The error and message ids of the exports (their texts in COMRes.dll).
//

#define ID_CAT_COMSVCS_EXTERNAL     0x70        // the category of ComSvcsLogError's entries
#define ID_CAT_APPLICATION          0x08        // "Executive"
#define IDS_EXTERNAL_FIRST          0x00021500  // the external messages are 0x21501 to 0x21504
#define IDS_EXTERNAL_LAST           0x00021505
#define IDS_EXTERNAL_ERROR          0x80021502
#define IDS_EXTERNAL_ERROR_FAILFAST 0xC0021501
#define IDS_APPLICATION_ERROR       0x80001151  // "Application Error"
#define IDS_TLSALLOC_FAILED         0xC00212B7  // the thread local storage could not be allocated
#define IDS_SHOULD_NEVER_GET_HERE   0xC00212D6

static const IID IID_IObjectContext_ = { 0x51372ae0, 0xcae7, 0x11cf, { 0xbe, 0x81, 0x00, 0xaa, 0x00, 0xa2, 0xfa, 0x25 } };

HINSTANCE g_hInstance;
DWORD g_dwTlsIndex;
LONG g_cLocks;
BOOL g_fProcessDetaching;

BOOL WINAPI DllMain(HINSTANCE hInstance, DWORD dwReason, LPVOID lpReserved)
{
    if (dwReason == DLL_PROCESS_ATTACH) {
        g_dwTlsIndex = TlsAlloc();
        if (g_dwTlsIndex == TLS_OUT_OF_INDEXES) {
            CErrorWin32 _e_(GetLastError(), ID_CAT_UNKNOWN_SVCERR, IDS_TLSALLOC_FAILED);
            _e_.WriteToLog(SVC_WIDEN(__FILE__), __LINE__, _e_.m_pszMsg);
            return FALSE;
        }

        DisableThreadLibraryCalls(hInstance);
        g_hInstance = hInstance;

    } else if (dwReason == DLL_PROCESS_DETACH) {
        TlsFree(g_dwTlsIndex);
        CleanupLoggingFacility();

        //
        // (Ended by ExitProcess rather than FreeLibrary.)
        //

        if (lpReserved != NULL) {
            g_fProcessDetaching = TRUE;
        }
    }

    return TRUE;
}

STDAPI DllCanUnloadNow()
{
    return g_cLocks != 0 ? S_FALSE : S_OK;
}

STDAPI DllGetClassObject(REFCLSID rclsid, REFIID riid, void **ppv)
{
    UNREFERENCED_PARAMETER(rclsid);
    UNREFERENCED_PARAMETER(riid);

    *ppv = NULL;
    return CLASS_E_CLASSNOTAVAILABLE;
}

//
// HKLM\System\CurrentControlSet\Services\EventLog\Application\COM+: the messages and categories in
// COMRes.dll.
//

static HRESULT RegisterEventSource()
{
    WCHAR wszPath[MAX_PATH];
    HKEY hKey = NULL;
    DWORD dwDisposition;
    DWORD dw;
    LONG lRet;

    DWORD cb = GetModuleFileNameW(COMResModuleInstance(), wszPath, MAX_PATH) * sizeof(WCHAR) + sizeof(WCHAR);
    if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, L"System\\CurrentControlSet\\Services\\EventLog\\Application\\COM+", 0,
                        L"", 0, KEY_ALL_ACCESS, NULL, &hKey, &dwDisposition) != ERROR_SUCCESS) {

        return E_UNEXPECTED;
    }

    lRet = RegSetValueExW(hKey, L"EventMessageFile", 0, REG_EXPAND_SZ, (const BYTE *)wszPath, cb);
    if (lRet == ERROR_SUCCESS) {
        lRet = RegSetValueExW(hKey, L"CategoryMessageFile", 0, REG_EXPAND_SZ, (const BYTE *)wszPath, cb);
    }

    if (lRet == ERROR_SUCCESS) {
        lRet = RegSetValueExW(hKey, L"ParameterMessageFile", 0, REG_EXPAND_SZ, (const BYTE *)wszPath, cb);
    }

    if (lRet == ERROR_SUCCESS) {
        dw = EVENTLOG_ERROR_TYPE | EVENTLOG_WARNING_TYPE | EVENTLOG_INFORMATION_TYPE;
        lRet = RegSetValueExW(hKey, L"TypeSupported", 0, REG_DWORD, (const BYTE *)&dw, sizeof(dw));
    }

    if (lRet == ERROR_SUCCESS) {
        dw = 0x75;
        lRet = RegSetValueExW(hKey, L"CategoryCount", 0, REG_DWORD, (const BYTE *)&dw, sizeof(dw));
    }

    RegCloseKey(hKey);
    return lRet != ERROR_SUCCESS ? E_FAIL : S_OK;
}

//
// The type library of the DLL (resource 1, the COM+ Services Type Library), as ATL registers it:
// the help directory that of the DLL.
//

static HRESULT RegisterTypeLibrary()
{
    WCHAR wszPath[MAX_PATH];
    WCHAR wszDir[MAX_PATH];
    ITypeLib *ptl = NULL;

    if (GetModuleFileNameW(g_hInstance, wszPath, MAX_PATH) == 0) {
        return HRESULT_FROM_WIN32(GetLastError());
    }

    HRESULT hr = LoadTypeLib(wszPath, &ptl);
    if (SUCCEEDED(hr)) {
        lstrcpyW(wszDir, wszPath);
        LPWSTR pwszSlash = wcsrchr(wszDir, L'\\');
        if (pwszSlash != NULL) {
            pwszSlash[1] = 0;
        }

        hr = RegisterTypeLib(ptl, wszPath, wszDir);
        ptl->Release();
    }

    return hr;
}

STDAPI DllRegisterServer()
{
    HRESULT hr = RegisterEventSource();
    if (SUCCEEDED(hr)) {
        hr = RegisterTypeLibrary();
    }

    return hr;
}

//
// (The binary unregisters nothing.)
//

STDAPI DllUnregisterServer()
{
    return S_OK;
}

//
// The log of an error of another COM+ DLL (ole32's TXF): an external message of COMRes.dll
// (0x21501-0x21504), else the generic one; a fail fast ends the process.
//

STDAPI ComSvcsLogError(HRESULT i_hrError, int i_iErrorMessageCode, LPWSTR i_wszInfo, BOOL i_fFailFast)
{
    DWORD dwMsgId = (DWORD)i_iErrorMessageCode;
    DWORD dwCode = dwMsgId & 0x3fffffff;

    if (dwCode <= IDS_EXTERNAL_FIRST || dwCode >= IDS_EXTERNAL_LAST) {
        dwMsgId = i_fFailFast ? IDS_EXTERNAL_ERROR_FAILFAST : IDS_EXTERNAL_ERROR;
    }

    //
    // (A transaction abort, 0x8004D01C, does not break into a debugger.)
    //

    CError _e_(i_hrError, ID_CAT_COMSVCS_EXTERNAL, dwMsgId, i_wszInfo, i_fFailFast, NULL, 0, i_hrError != 0x8004D01C);
    _e_.WriteToLog(SVC_WIDEN(__FILE__), __LINE__, _e_.m_pszMsg);

    if (i_fFailFast) {
        CError _e2_(S_OK, ID_CAT_UNKNOWN_SVCERR, IDS_SHOULD_NEVER_GET_HERE, L"!\"ERROR: should never get here\"", TRUE,
                    NULL, 0, TRUE);
        _e2_.WriteToLog(SVC_WIDEN(__FILE__), __LINE__, _e2_.m_pszMsg);
    }

    return S_OK;
}

//
// "RunDll32 comsvcs.dll,MiniDump <pid> <file>": a full dump (memory and handles) of the process by
// dbghelp.dll, into a new file. A failure ends rundll32 with the HRESULT.
//

typedef BOOL (WINAPI *PFN_MINIDUMPWRITEDUMP)(HANDLE hProcess, DWORD ProcessId, HANDLE hFile, DWORD DumpType,
                                             PVOID ExceptionParam, PVOID UserStreamParam, PVOID CallbackParam);

static HRESULT LastErrorHResult()
{
    DWORD dwError = GetLastError();
    return (int)dwError > 0 ? HRESULT_FROM_WIN32(GetLastError()) : (HRESULT)GetLastError();
}

extern "C" void CALLBACK MiniDumpW(HWND hwnd, HINSTANCE hinst, LPWSTR lpszCmdLine, int nCmdShow)
{
    WCHAR wszCmdLine[0x208];
    HMODULE hDbgHelp = NULL;
    HANDLE hProcess = NULL;
    HANDLE hFile = NULL;
    HRESULT hr = S_OK;

    UNREFERENCED_PARAMETER(hwnd);
    UNREFERENCED_PARAMETER(hinst);
    UNREFERENCED_PARAMETER(nCmdShow);

    memset(wszCmdLine, 0, sizeof(wszCmdLine));
    __try {
        if (ExpandEnvironmentStringsW(lpszCmdLine, wszCmdLine, 0x207) == 0) {
            hr = LastErrorHResult();
            __leave;
        }

        LPWSTR pwszFile = wcschr(wszCmdLine, L' ');
        if (pwszFile == NULL) {
            hr = E_INVALIDARG;
            __leave;
        }

        *pwszFile++ = 0;
        DWORD pid = _wtoi(wszCmdLine);
        hDbgHelp = LoadLibraryW(L"dbghelp.dll");
        if (hDbgHelp == NULL) {
            hr = LastErrorHResult();
            __leave;
        }

        PFN_MINIDUMPWRITEDUMP pfnMiniDumpWriteDump = (PFN_MINIDUMPWRITEDUMP)GetProcAddress(hDbgHelp, "MiniDumpWriteDump");
        if (pfnMiniDumpWriteDump == NULL) {
            hr = LastErrorHResult();
            __leave;
        }

        hProcess = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
        if (hProcess == NULL) {
            hr = LastErrorHResult();
            __leave;
        }

        //
        // (The binary compares the file with NULL, not INVALID_HANDLE_VALUE: a file that cannot be
        // made fails in MiniDumpWriteDump.)
        //

        hFile = CreateFileW(pwszFile, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_NEW,
                            FILE_ATTRIBUTE_NORMAL, NULL);
        if (hFile == NULL) {
            hr = LastErrorHResult();
            __leave;
        }

        //
        // MiniDumpWithFullMemory | MiniDumpWithHandleData.
        //

        if (!pfnMiniDumpWriteDump(hProcess, pid, hFile, 6, NULL, NULL, NULL)) {
            hr = LastErrorHResult();
        }

    } __finally {
        if (hProcess != NULL) {
            CloseHandle(hProcess);
        }

        if (hFile != NULL) {
            CloseHandle(hFile);
        }

        if (hDbgHelp != NULL) {
            FreeLibrary(hDbgHelp);
        }
    }

    if (FAILED(hr)) {
        ExitProcess(hr);
    }
}

//
// The MTS object context of the caller (comsvcs's context property; CONTEXT_E_NOCONTEXT outside
// one).
//

#undef GetObjectContext

extern "C" HRESULT __cdecl GetObjectContext(IObjectContext **ppInstanceContext)
{
    if (FAILED(CoGetObjectContext(IID_IObjectContext_, (void **)ppInstanceContext))) {
        return CONTEXT_E_NOCONTEXT;
    }

    return S_OK;
}

//
// SafeRef: in COM+ an object is its own safe reference (contexts make the wrapper of MTS
// unnecessary); the interface, logged when it cannot be had.
//

// (comsvcs.h declares SafeRef with C++ linkage; the export is the C name, given in comsvcs.def.)
//

extern "C" void * __cdecl SafeRefImpl(REFIID rid, IUnknown *pUnk)
{
    void *pv = NULL;

    if (pUnk == NULL) {
        CErrorHR _e_(E_INVALIDARG, ID_CAT_APPLICATION, IDS_APPLICATION_ERROR, L"Application Error:E_INVALIDARG");
        _e_.WriteToLog(SVC_WIDEN(__FILE__), __LINE__, _e_.m_pszMsg);
        return NULL;
    }

    HRESULT hr = pUnk->QueryInterface(rid, &pv);
    if (FAILED(hr)) {
        CErrorHR _e_(hr, ID_CAT_APPLICATION, IDS_APPLICATION_ERROR, L"Application Error:");
        _e_.WriteToLog(SVC_WIDEN(__FILE__), __LINE__, _e_.m_pszMsg);
    }

    return pv;
}
