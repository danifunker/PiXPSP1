//
// lbact.cpp: the component load balancing activator of colbact.dll (CLSID 42044394), written after
// the x86 image of the XP SP1 CD (comsvcs\colbact of the COM+ tree, which no tree has). When
// HKLM\Software\Microsoft\COM3\Local Computer\My Computer names a router (LoadBalancingCLSID, an
// ISelectCOMLBServer of Application Center), the router picks the server an activation goes to;
// a thread follows the key and, with Software\Microsoft\COM3\CLBS FreeQuiescentActivatorDlls set,
// frees the router's DLL when it can unload. XP has no router: the CLSID stays GUID_NULL and the
// activator only delegates.
//

#include "colbact.h"

static const WCHAR c_wszLBKey[] = L"Software\\Microsoft\\COM3\\Local Computer\\My Computer";

static BOOL g_fFreeQuiescentActivatorDlls;

static void ReadCLBSConfiguration()
{
    HKEY hKey = NULL;
    WCHAR wszValue[10];
    DWORD dwType;
    DWORD cb;

    g_fFreeQuiescentActivatorDlls = FALSE;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\COM3\\CLBS", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        cb = 10;
        if (RegQueryValueExW(hKey, L"FreeQuiescentActivatorDlls", NULL, &dwType, (BYTE *)wszValue, &cb) == ERROR_SUCCESS &&
            dwType == REG_SZ && lstrcmpiW(wszValue, L"Y") == 0) {

            g_fFreeQuiescentActivatorDlls = TRUE;
        }
    }

    if (hKey != NULL) {
        RegCloseKey(hKey);
    }
}

static LPWSTR A2W(LPWSTR pwsz, LPCSTR psz, int cch)
{
    pwsz[0] = 0;
    MultiByteToWideChar(CP_ACP, 0, psz, -1, pwsz, cch);
    return pwsz;
}

static LPSTR W2A(LPSTR psz, LPCWSTR pwsz, int cb)
{
    psz[0] = 0;
    WideCharToMultiByte(CP_ACP, 0, pwsz, -1, psz, cb, NULL, NULL);
    return psz;
}

//
// The arguments of the router: the class, and the server it chooses.
//

class CCOMLBArguments : public ICOMLBArguments
{
public:
    CCOMLBArguments() : m_cRef(1), m_fClsidSet(FALSE), m_fMachineSet(FALSE), m_pwszMachine(NULL), m_cchMachine(0)
    {
        memset(&m_clsid, 0, sizeof(m_clsid));
    }

    virtual ~CCOMLBArguments()
    {
        if (m_pwszMachine != NULL) {
            CoTaskMemFree(m_pwszMachine);
        }
    }

    STDMETHOD(QueryInterface)(REFIID riid, void **ppv)
    {
        if (riid == IID_IUnknown || riid == IID_ICOMLBArguments) {
            *ppv = this;
            AddRef();
            return S_OK;
        }

        return E_NOINTERFACE;
    }

    STDMETHOD_(ULONG, AddRef)()     { return InterlockedIncrement(&m_cRef); }

    STDMETHOD_(ULONG, Release)()
    {
        LONG cRef = InterlockedDecrement(&m_cRef);
        if (cRef == 0) {
            delete this;
        }

        return cRef;
    }

    STDMETHOD(GetCLSID)(CLSID *pCLSID)
    {
        if (pCLSID == NULL) {
            return E_INVALIDARG;
        }

        if (!m_fClsidSet) {
            return E_FAIL;
        }

        *pCLSID = m_clsid;
        return S_OK;
    }

    STDMETHOD(SetCLSID)(CLSID *pCLSID)
    {
        if (pCLSID == NULL) {
            return E_INVALIDARG;
        }

        if (m_fClsidSet) {
            return E_FAIL;
        }

        m_clsid = *pCLSID;
        m_fClsidSet = TRUE;
        return S_OK;
    }

    STDMETHOD(GetMachineName)(ULONG cchSvr, WCHAR szServerName[])
    {
        if (szServerName == NULL) {
            return E_INVALIDARG;
        }

        if (!m_fMachineSet) {
            return E_FAIL;
        }

        if (cchSvr < m_cchMachine) {
            return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
        }

        lstrcpyW(szServerName, m_pwszMachine);
        return S_OK;
    }

    STDMETHOD(SetMachineName)(ULONG cchSvr, WCHAR szServerName[])
    {
        if (m_fMachineSet) {
            return E_FAIL;
        }

        m_pwszMachine = (LPWSTR)UnsafeMalloc(cchSvr * sizeof(WCHAR) + sizeof(WCHAR));
        if (m_pwszMachine == NULL) {
            return E_OUTOFMEMORY;
        }

        lstrcpyW(m_pwszMachine, szServerName != NULL ? szServerName : L"");
        m_cchMachine = lstrlenW(m_pwszMachine);
        m_fMachineSet = TRUE;
        return S_OK;
    }

private:
    LONG m_cRef;
    BOOL m_fClsidSet;
    BOOL m_fMachineSet;
    CLSID m_clsid;
    LPWSTR m_pwszMachine;
    ULONG m_cchMachine;
};

//
// The router, loaded from its InprocServer32 and followed by a thread.
//

class CLBManager
{
public:
    CLBManager() : m_fStarted(FALSE), m_semRouter(0) {}

    BOOL Start();
    ISelectCOMLBServer *GetRouter();

private:
    void ReadRouterClsid(CLSID *pclsid);
    void WriteRouterClsid(HKEY hKey, const CLSID *pclsid);
    BOOL LoadRouter(const CLSID *pclsid, ISelectCOMLBServer **ppRouter);
    BOOL CreateRouter(HMODULE hModule, const CLSID *pclsid, ISelectCOMLBServer **ppRouter);
    void WatchRegistry();
    void FreeQuiescentRouter();
    static DWORD WINAPI ThreadProc(LPVOID pv);

    BOOL m_fStarted;
    ISelectCOMLBServer *m_pRouter;
    HANDLE m_hEvent;
    HANDLE m_hThread;
    HMODULE m_hRouterDll;
    CLSID m_clsidRouter;
    UTSemReadWrite m_semRouter;
};

static CLBManager *g_pLBManager;

void CLBManager::WriteRouterClsid(HKEY hKey, const CLSID *pclsid)
{
    unsigned char * pszClsid = NULL;
    WCHAR wszClsid[40];

    if (UuidToStringA((UUID *)pclsid, &pszClsid) == RPC_S_OK) {
        LPWSTR pwszClsid = NULL;

        if (pszClsid != NULL) {
            int cch = lstrlenA((LPCSTR)pszClsid) + 1;
            pwszClsid = A2W((LPWSTR)_alloca((cch * sizeof(WCHAR) + 3) & ~3), (LPCSTR)pszClsid, cch);
        }

        lstrcpyW(wszClsid, L"{");
        lstrcatW(wszClsid, pwszClsid);
        lstrcatW(wszClsid, L"}");
        RegSetValueExW(hKey, L"LoadBalancingCLSID", 0, REG_SZ, (const BYTE *)wszClsid, (lstrlenW(wszClsid) + 1) * sizeof(WCHAR));
    }

    if (pszClsid != NULL) {
        RpcStringFreeA(&pszClsid);
    }
}

//
// LoadBalancingCLSID: "{...}", written as GUID_NULL when missing or not a GUID.
//

void CLBManager::ReadRouterClsid(CLSID *pclsid)
{
    CLSID clsidNull = GUID_NULL;
    WCHAR wszValue[128];
    HKEY hKey = NULL;
    DWORD dwDisposition;
    DWORD dwType;
    DWORD cb = 100;

    *pclsid = GUID_NULL;
    if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, c_wszLBKey, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &hKey, &dwDisposition) != ERROR_SUCCESS) {
        goto Done;
    }

    if (dwDisposition != REG_CREATED_NEW_KEY &&
        RegQueryValueExW(hKey, L"LoadBalancingCLSID", NULL, &dwType, (BYTE *)wszValue, &cb) == ERROR_SUCCESS &&
        dwType == REG_SZ && lstrlenW(wszValue) >= 38 && wszValue[0] == L'{' && wszValue[37] == L'}') {

        CLSID clsid;

        wszValue[37] = 0;
        int cb = (lstrlenW(wszValue + 1) + 1) * sizeof(WCHAR);
        LPSTR psz = W2A((LPSTR)_alloca((cb + 3) & ~3), wszValue + 1, cb);
        if (UuidFromStringA((unsigned char *)psz, &clsid) == RPC_S_OK) {
            *pclsid = clsid;
            goto Done;
        }
    }

    WriteRouterClsid(hKey, &clsidNull);

Done:
    if (hKey != NULL) {
        RegCloseKey(hKey);
    }
}

BOOL CLBManager::CreateRouter(HMODULE hModule, const CLSID *pclsid, ISelectCOMLBServer **ppRouter)
{
    BOOL fRet = FALSE;
    IClassFactory *pcf = NULL;
    ISelectCOMLBServer *pRouter = NULL;

    __try {
        LPFNGETCLASSOBJECT pfnGetClassObject = (LPFNGETCLASSOBJECT)GetProcAddress(hModule, "DllGetClassObject");
        if (pfnGetClassObject != NULL &&
            SUCCEEDED(pfnGetClassObject(*pclsid, IID_IClassFactory, (void **)&pcf)) &&
            SUCCEEDED(pcf->CreateInstance(NULL, IID_ISelectCOMLBServer, (void **)&pRouter)) &&
            SUCCEEDED(pRouter->Init()) && pRouter != NULL) {

            //
            // (A router whose Init fails is not released: as the binary.)
            //

            *ppRouter = pRouter;
            fRet = TRUE;
        }

    } __finally {
        if (pcf != NULL) {
            pcf->Release();
        }
    }

    return fRet;
}

BOOL CLBManager::LoadRouter(const CLSID *pclsid, ISelectCOMLBServer **ppRouter)
{
    unsigned char * pszClsid = NULL;
    WCHAR wszKey[MAX_PATH + 32];
    WCHAR wszDll[MAX_PATH * 2];
    HMODULE hModule = NULL;
    HKEY hKey = NULL;
    ISelectCOMLBServer *pRouter = NULL;
    DWORD dwType;
    DWORD cb;
    BOOL fRet = FALSE;

    if (ppRouter == NULL) {
        return FALSE;
    }

    *ppRouter = NULL;
    if (UuidToStringA((UUID *)pclsid, &pszClsid) != RPC_S_OK) {
        goto Done;
    }

    LPWSTR pwszClsid = NULL;
    if (pszClsid != NULL) {
        int cch = lstrlenA((LPCSTR)pszClsid) + 1;
        pwszClsid = A2W((LPWSTR)_alloca((cch * sizeof(WCHAR) + 3) & ~3), (LPCSTR)pszClsid, cch);
    }

    lstrcpyW(wszKey, L"CLSID\\{");
    lstrcatW(wszKey, pwszClsid);
    lstrcatW(wszKey, L"}\\InprocServer32");
    if (RegOpenKeyExW(HKEY_CLASSES_ROOT, wszKey, 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        goto Done;
    }

    cb = sizeof(wszDll) / 2;
    if (RegQueryValueExW(hKey, NULL, NULL, &dwType, (BYTE *)wszDll, &cb) != ERROR_SUCCESS || dwType != REG_SZ) {
        goto Done;
    }

    hModule = LoadLibraryW(wszDll);
    if (hModule != NULL && (CreateRouter(hModule, pclsid, &pRouter), pRouter != NULL)) {
        *ppRouter = pRouter;
        fRet = TRUE;
    }

Done:
    if (hKey != NULL) {
        RegCloseKey(hKey);
    }

    if (pszClsid != NULL) {
        RpcStringFreeA(&pszClsid);
    }

    if (*ppRouter == NULL) {
        if (hModule != NULL) {
            FreeLibrary(hModule);
        }

    } else {
        m_hRouterDll = hModule;
    }

    return fRet;
}

//
// The router's DLL is freed once it can unload (every 30 seconds with FreeQuiescentActivatorDlls);
// a router that is still in use is made again.
//

void CLBManager::FreeQuiescentRouter()
{
    if (m_hRouterDll == NULL) {
        return;
    }

    m_semRouter.LockWrite();
    if (m_hRouterDll != NULL && m_pRouter != NULL) {
        LPFNCANUNLOADNOW pfnCanUnloadNow = (LPFNCANUNLOADNOW)GetProcAddress(m_hRouterDll, "DllCanUnloadNow");
        if (pfnCanUnloadNow != NULL) {
            HRESULT hr;

            __try {
                ISelectCOMLBServer *pRouter = m_pRouter;
                if (pRouter != NULL) {
                    m_pRouter = NULL;
                    pRouter->Release();
                }

                hr = pfnCanUnloadNow();
                OutputDebugStringA(hr == S_OK ? "DllCanUnloadNow returned S_OK\n" : "DllCanUnloadNow returned S_FALSE\n");

            } __except (EXCEPTION_EXECUTE_HANDLER) {
                hr = E_FAIL;
            }

            if (hr == S_OK) {
                FreeLibrary(m_hRouterDll);
                m_hRouterDll = NULL;

            } else {
                ISelectCOMLBServer *pRouter = NULL;

                if (CreateRouter(m_hRouterDll, &m_clsidRouter, &pRouter)) {
                    m_pRouter = pRouter;

                } else {

                    //
                    // (The binary forgets the DLL here without freeing it.)
                    //

                    m_hRouterDll = NULL;
                }
            }
        }
    }

    m_semRouter.UnlockWrite();
}

void CLBManager::WatchRegistry()
{
    for (;;) {
        HKEY hKey = NULL;
        DWORD dwDisposition;

        if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, c_wszLBKey, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &hKey, &dwDisposition) == ERROR_SUCCESS &&
            RegNotifyChangeKeyValue(hKey, TRUE, REG_NOTIFY_CHANGE_LAST_SET, m_hEvent, TRUE) == ERROR_SUCCESS) {

            DWORD dwWait = WaitForSingleObject(m_hEvent, g_fFreeQuiescentActivatorDlls ? 30000 : INFINITE);
            if (dwWait == WAIT_OBJECT_0) {
                CLSID clsid;

                ReadRouterClsid(&clsid);
                if (clsid != m_clsidRouter) {
                    m_semRouter.LockWrite();
                    m_clsidRouter = clsid;
                    ISelectCOMLBServer *pRouter = m_pRouter;
                    m_pRouter = NULL;
                    m_semRouter.UnlockWrite();
                    if (pRouter != NULL) {
                        __try {
                            pRouter->Release();
                        } __except (EXCEPTION_EXECUTE_HANDLER) {
                        }
                    }
                }

            } else if (dwWait == WAIT_TIMEOUT) {
                FreeQuiescentRouter();
            }
        }

        if (hKey != NULL) {
            RegCloseKey(hKey);
        }
    }
}

DWORD WINAPI CLBManager::ThreadProc(LPVOID pv)
{
    ((CLBManager *)pv)->WatchRegistry();
    return 0;
}

BOOL CLBManager::Start()
{
    if (m_fStarted) {
        return FALSE;
    }

    m_pRouter = NULL;
    m_hEvent = NULL;
    m_hThread = NULL;
    m_clsidRouter = GUID_NULL;
    m_hEvent = CreateEventA(NULL, FALSE, FALSE, NULL);
    if (m_hEvent == NULL) {
        return FALSE;
    }

    ReadRouterClsid(&m_clsidRouter);
    if (m_clsidRouter != GUID_NULL) {
        ISelectCOMLBServer *pRouter = NULL;

        if (LoadRouter(&m_clsidRouter, &pRouter)) {
            m_pRouter = pRouter;

        } else {
            m_clsidRouter = GUID_NULL;
        }
    }

    m_hThread = CreateThread(NULL, 0, ThreadProc, this, 0, NULL);
    if (m_hThread == NULL) {
        return FALSE;
    }

    m_fStarted = TRUE;
    return TRUE;
}

ISelectCOMLBServer *CLBManager::GetRouter()
{
    m_semRouter.LockRead();
    if (m_pRouter == NULL) {
        if (m_clsidRouter == GUID_NULL) {
            m_semRouter.UnlockRead();
            return NULL;
        }

        m_semRouter.UnlockRead();
        m_semRouter.LockWrite();
        if (m_pRouter == NULL && m_clsidRouter != GUID_NULL) {
            ISelectCOMLBServer *pRouter = NULL;

            if (LoadRouter(&m_clsidRouter, &pRouter)) {
                m_pRouter = pRouter;

            } else {
                m_clsidRouter = GUID_NULL;
            }
        }

        m_semRouter.UnlockWrite();
        m_semRouter.LockRead();
    }

    ISelectCOMLBServer *pRouter = m_pRouter;
    if (pRouter != NULL) {
        pRouter->AddRef();
    }

    m_semRouter.UnlockRead();
    return pRouter;
}

static void InitLBManager()
{
    if (g_pLBManager != NULL) {
        return;
    }

    EnterCriticalSection(&g_csLBManager);
    if (g_pLBManager == NULL) {
        g_pLBManager = new CLBManager();
        if (g_pLBManager != NULL) {
            g_pLBManager->Start();
        }

        ReadCLBSConfiguration();
    }

    LeaveCriticalSection(&g_csLBManager);
}

//
// The activator.
//

class CComLBActivator : public CSystemActivatorBase
{
public:
    CComLBActivator() : m_cRef(0) {}

    STDMETHOD(QueryInterface)(REFIID riid, void **ppv)
    {
        if (riid == IID_IUnknown || riid == IID_ISystemActivator) {
            *ppv = this;
            AddRef();
            return S_OK;
        }

        return E_NOINTERFACE;
    }

    STDMETHOD_(ULONG, AddRef)()     { return InterlockedIncrement(&m_cRef); }

    STDMETHOD_(ULONG, Release)()
    {
        LONG cRef = InterlockedDecrement(&m_cRef);
        if (cRef == 0) {
            CoTaskMemFree(this);
        }

        return cRef;
    }

    STDMETHOD(GetClassObject)(IActivationPropertiesIn *pActProperties, IActivationPropertiesOut **ppActPropsOut)
    {
        return Activate(NULL, pActProperties, ppActPropsOut, FALSE);
    }

    STDMETHOD(CreateInstance)(IUnknown *pUnkOuter, IActivationPropertiesIn *pActProperties, IActivationPropertiesOut **ppActPropsOut)
    {
        return Activate(pUnkOuter, pActProperties, ppActPropsOut, TRUE);
    }

    virtual HRESULT Activate(IUnknown *pUnkOuter, IActivationPropertiesIn *pActIn, IActivationPropertiesOut **ppActOut,
                             BOOL fCreateInstance);

private:
    LONG m_cRef;
};

HRESULT CComLBActivator::Activate(IUnknown *pUnkOuter, IActivationPropertiesIn *pActIn, IActivationPropertiesOut **ppActOut,
                                  BOOL fCreateInstance)
{
    IServerLocationInfo *pServerLocation = NULL;
    IPrivActivationPropertiesIn *pPrivActIn = NULL;
    CCOMLBArguments *pArgs = NULL;
    ISelectCOMLBServer *pRouter = NULL;
    WCHAR *pwszServer = NULL;
    WCHAR wszServer[200];
    CLSID clsid;
    HRESULT hr;

    InitLBManager();
    pRouter = g_pLBManager->GetRouter();
    if (pRouter == NULL) {
        return fCreateInstance ? pActIn->DelegateCreateInstance(pUnkOuter, ppActOut) : pActIn->DelegateGetClassObject(ppActOut);
    }

    hr = pActIn->QueryInterface(IID_IServerLocationInfo, (void **)&pServerLocation);
    if (FAILED(hr)) {
        goto Done;
    }

    hr = pServerLocation->GetRemoteServerName(&pwszServer);
    if (FAILED(hr)) {
        goto Done;
    }

    //
    // An activation that names its server is not balanced.
    //

    if (pwszServer == NULL) {
        pArgs = new CCOMLBArguments();
        if (pArgs == NULL) {
            hr = E_OUTOFMEMORY;
            goto Done;
        }

        hr = pActIn->QueryInterface(IID_IPrivActivationPropertiesIn, (void **)&pPrivActIn);
        if (FAILED(hr)) {
            goto Done;
        }

        hr = pPrivActIn->GetClsid(&clsid);
        if (FAILED(hr)) {
            goto Done;
        }

        hr = pArgs->SetCLSID(&clsid);
        if (FAILED(hr)) {
            goto Done;
        }

        __try {
            hr = pRouter->GetLBServer(pArgs);
        } __finally {
        }

        if (FAILED(hr)) {
            goto Done;
        }

        if (SUCCEEDED(pArgs->GetMachineName(200, wszServer))) {
            hr = pServerLocation->SetRemoteServerName(wszServer);
            if (FAILED(hr)) {
                goto Done;
            }
        }
    }

    hr = fCreateInstance ? pActIn->DelegateCreateInstance(pUnkOuter, ppActOut) : pActIn->DelegateGetClassObject(ppActOut);

Done:
    if (pArgs != NULL) {
        pArgs->Release();
    }

    if (pServerLocation != NULL) {
        pServerLocation->Release();
    }

    if (pPrivActIn != NULL) {
        pPrivActIn->Release();
    }

    __try {
        if (pRouter != NULL) {
            pRouter->Release();
        }
    } __finally {
    }

    return hr;
}

HRESULT CreateComLBActivator(REFIID riid, void **ppv)
{
    CComLBActivator *p = new CComLBActivator();
    if (p == NULL) {
        return E_OUTOFMEMORY;
    }

    HRESULT hr = p->QueryInterface(riid, ppv);
    if (*ppv == NULL) {
        CoTaskMemFree(p);
    }

    return hr;
}
