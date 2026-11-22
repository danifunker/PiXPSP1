//
// service.cpp: the EventSystem service of COM+ Events (tier2\service.cpp of the original tree):
// ServiceMain and its control handler under svchost, the class factory (IEventSystemTier2Factory)
// that serves the one event system of tier 2 to tier 1, LCEControlServer, the logon and logoff
// notifications (per-user subscriptions), and the setup: the service, its svchost group, the event
// classes EventObjectChange / EventObjectChange2 and the "Configured" mark.
//
// Reconstructed from es.dll of XP SP1 (76b8f652-76b90bf1; no tree has the source).
//

#include "es.h"
#include "tier2.h"
#include "service.h"
#include "..\inc\comres.h"     // COMResModuleInstance (the strings of the service)

// the names of the service and of its groups (written arrays in the binary's data)
WCHAR g_szEventSystemService[] = L"EventSystem";                        // 76b9fea0
WCHAR g_szNetworkGroup[] = L"Network";                                  // 76b9feb8
WCHAR g_szNetsvcsGroup[] = L"netsvcs";                                  // 76b9fec8

LONG g_cTier2Objects;                                                   // 76ba02d0

static SERVICE_STATUS s_ss;                                             // 76ba02a8
static SERVICE_STATUS_HANDLE s_hServiceStatus;                          // 76ba02c8
static DWORD s_dwCheckPoint;                                            // 76ba02cc

// the event classes of the change notifications (in the store and in COM)
static const WCHAR s_szEOCID[] = L"{D0565000-9DF4-11D1-A281-00C04FCA0AA7}";
static const WCHAR s_szEOC2ID[] = L"{BB07BACD-CD56-4e63-A8FF-CBF0355FB9F4}";
static const WCHAR s_szNullGuid[] = L"{00000000-0000-0000-0000-000000000000}";

//+---------------------------------------------------------------------------------------------
// The class factory of the event system of tier 2 (vtable 76b79dec, 0x2c bytes)
//----------------------------------------------------------------------------------------------
class CEventSystemServer : public IEventSystemTier2Factory
{
public:
    CEventSystemServer(REFCLSID clsid, HRESULT* phr);                               // 76b90bac
    ~CEventSystemServer();                                                          // 76b909e0

    STDMETHOD(QueryInterface)(REFIID riid, void** ppv);                              // 76b90a26
    STDMETHOD_(ULONG, AddRef)();                                                     // 76b8985c
    STDMETHOD_(ULONG, Release)();                                                    // 76b90b82
    STDMETHOD(CreateInstance)(IUnknown* pUnkOuter, REFIID riid, void** ppv);         // 76b90a88
    STDMETHOD(LockServer)(BOOL fLock);                                               // 76b90aa2
    STDMETHOD(CreateInstanceForUser)(LPCWSTR pszUser, REFIID riid, IUnknown** ppv);  // 76b90ac1

    void Revoke();                                                                  // 76b90a14

private:
    LONG m_cRef;                            // +04
    DWORD m_dwRegister;                     // +08
    CSemExclusive m_lock;                   // +0c
    CEventSystemTier2* m_pEventSystem;      // +28
};

static CEventSystemServer* s_pServer;                                   // 76ba02c4

// 76b90bac: registered with COM as the local server of CLSID_EventSystemTier2 (multiple use)
CEventSystemServer::CEventSystemServer(REFCLSID clsid, HRESULT* phr)
    : m_lock(500)
{
    m_dwRegister = 0;
    m_cRef = 1;
    m_pEventSystem = NULL;
    *phr = CoRegisterClassObject(clsid, this, CLSCTX_LOCAL_SERVER, REGCLS_MULTIPLEUSE,
                                 &m_dwRegister);
}

// 76b909e0
CEventSystemServer::~CEventSystemServer()
{
    if (m_pEventSystem != NULL)
    {
        m_pEventSystem->Shutdown();
        m_pEventSystem->Release();
        m_pEventSystem = NULL;
    }
}

// 76b90a14
void CEventSystemServer::Revoke()
{
    CoRevokeClassObject(m_dwRegister);
    m_dwRegister = 0;
}

// 76b90a26
STDMETHODIMP CEventSystemServer::QueryInterface(REFIID riid, void** ppv)
{
    if (ppv == NULL)
        return E_POINTER;
    if (riid != IID_IUnknown && riid != IID_IClassFactory && riid != IID_IEventSystemTier2Factory)
    {
        *ppv = NULL;
        return E_NOINTERFACE;
    }
    *ppv = (IEventSystemTier2Factory*)this;
    AddRef();
    return S_OK;
}

// 76b8985c
STDMETHODIMP_(ULONG) CEventSystemServer::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

// 76b90b82
STDMETHODIMP_(ULONG) CEventSystemServer::Release()
{
    LONG cRef = InterlockedDecrement(&m_cRef);
    if (cRef == 0)
        delete this;
    return cRef;
}

// 76b90a88: the event system of the store {26c409cc-...} (an aggregator is ignored)
STDMETHODIMP CEventSystemServer::CreateInstance(IUnknown* /* pUnkOuter */, REFIID riid, void** ppv)
{
    return CreateInstanceForUser(ES_STORE_KEY, riid, (IUnknown**)ppv);
}

// 76b90aa2
STDMETHODIMP CEventSystemServer::LockServer(BOOL fLock)
{
    if (fLock)
        InterlockedIncrement(&g_cTier2Objects);
    else
        InterlockedDecrement(&g_cTier2Objects);
    return S_OK;
}

// 76b90ac1: IEventSystemTier2Factory::CreateInstanceForUser: the one event system of the service,
// made at the first call over the store key pszUser (the subkey of HKLM\Software\Microsoft\
// EventSystem; later calls get the same object whatever they name)
STDMETHODIMP CEventSystemServer::CreateInstanceForUser(LPCWSTR pszUser, REFIID riid, IUnknown** ppv)
{
    HRESULT hr;
    if (ppv == NULL)
        return E_POINTER;

    ES_TRY
        m_lock.Lock();
        __try
        {
            if (m_pEventSystem == NULL)
            {
                m_pEventSystem = new CEventSystemTier2(pszUser);
                if (m_pEventSystem == NULL)
                {
                    hr = E_OUTOFMEMORY;
                    __leave;
                }
                InterlockedIncrement(&g_cTier2Objects);
            }
            hr = m_pEventSystem->QueryInterface(riid, (void**)ppv);
        }
        __finally
        {
            m_lock.Unlock();
        }
    ES_CATCH(hr)
    return hr;
}

//+---------------------------------------------------------------------------------------------
// The service
//----------------------------------------------------------------------------------------------

// 76b8f652
static void UpdateServiceStatus(DWORD dwState, DWORD dwWaitHint)
{
    s_ss.dwControlsAccepted = (dwState != SERVICE_START_PENDING) ? SERVICE_ACCEPT_STOP : 0;
    s_ss.dwWin32ExitCode = 0;
    s_ss.dwCurrentState = dwState;
    s_ss.dwWaitHint = dwWaitHint;
    if (dwState == SERVICE_RUNNING || dwState == SERVICE_STOPPED)
        s_ss.dwCheckPoint = 0;
    else
        s_ss.dwCheckPoint = ++s_dwCheckPoint;
    if (!SetServiceStatus(s_hServiceStatus, &s_ss))
        ES_FAIL_WIN32("SetServiceStatus", ES_CAT_TIER2);
}

// 76b90776: the class factory goes up in the multithreaded apartment of svchost (COM stays
// initialized by the host)
static void ServiceStart(void)
{
    HRESULT hr = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if (FAILED(hr))
        ES_FAIL_HR(hr, ES_CAT_TIER2);
    s_pServer = new CEventSystemServer(CLSID_EventSystemTier2, &hr);
    if (s_pServer == NULL)
        ES_FAILFAST(ES_MSG_OUT_OF_MEMORY, ES_CAT_TIER2);
    if (FAILED(hr))
        ES_FAIL_HR(hr, ES_CAT_TIER2);
    UpdateServiceStatus(SERVICE_RUNNING, 0);
    CoUninitialize();
}

// 76b90800
static void ServiceStop(void)
{
    HRESULT hr = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if (FAILED(hr))
        ES_FAIL_HR(hr, ES_CAT_TIER2);
    if (s_pServer != NULL)
    {
        s_pServer->Revoke();
        s_pServer->Release();
        s_pServer = NULL;
    }
    UpdateServiceStatus(SERVICE_STOPPED, 0);
    CoUninitialize();
}

// 76b908f6
static VOID WINAPI ServiceHandler(DWORD dwControl)
{
    HRESULT hr;
    ES_TRY
        if (dwControl == SERVICE_CONTROL_STOP || dwControl == SERVICE_CONTROL_SHUTDOWN)
        {
            UpdateServiceStatus(SERVICE_STOP_PENDING, 3000);
            ServiceStop();
        }
        else
        {
            UpdateServiceStatus(s_ss.dwCurrentState, 0);
        }
    ES_CATCH(hr)
}

// 76b9094f: svchost's entry point of the service (its parameters are not used). The start has an
// empty __finally around it in the binary, kept.
EXTERN_C VOID WINAPI ServiceMain(DWORD /* dwArgc */, LPWSTR* /* lpszArgv */)
{
    HRESULT hr = S_OK;
    ES_TRY
        s_hServiceStatus = RegisterServiceCtrlHandlerW(g_szEventSystemService, ServiceHandler);
        if (s_hServiceStatus == NULL)
            ES_FAIL_WIN32("RegisterServiceControlHandle", ES_CAT_TIER2);
        s_ss.dwServiceType = SERVICE_WIN32_SHARE_PROCESS;
        s_ss.dwServiceSpecificExitCode = 0;
        UpdateServiceStatus(SERVICE_START_PENDING, 3000);
        __try
        {
            ServiceStart();
        }
        __finally
        {
        }
    ES_CATCH(hr)
}

// 76b90850: the server of the event system without the service (another host runs it):
// 0x10 makes the class factory, 0x20 destroys it (the binary deletes it without revoking it from
// COM nor clearing its pointer, kept)
EXTERN_C HRESULT WINAPI LCEControlServer(DWORD dwControl)
{
    HRESULT hr = S_OK;
    ES_TRY
        if (dwControl == 0x10)
        {
            s_pServer = new CEventSystemServer(CLSID_EventSystemTier2, &hr);
            if (s_pServer == NULL)
                ES_FAILFAST(ES_MSG_OUT_OF_MEMORY, ES_CAT_TIER2);
        }
        else if (dwControl == 0x20)
        {
            if (s_pServer != NULL)
                delete s_pServer;
        }
        else
        {
            hr = E_UNEXPECTED;
        }
    ES_CATCH(hr)
    return hr;
}

//+---------------------------------------------------------------------------------------------
// Logon and logoff
//----------------------------------------------------------------------------------------------

// 76b904e5: the event system of the service learns that the user of hToken logged on / off
// (ChangeReference); the transient subscribers are verified first
static HRESULT NotifyUser(HANDLE hToken, BOOL fLogon)
{
    HRESULT hr;
    IEventSystemTier2Factory* pFactory = NULL;
    IEventSystemTier2* pEventSystem = NULL;
    BOOL fUninitialize = SUCCEEDED(CoInitializeEx(NULL, COINIT_MULTITHREADED));

    __try
    {
        hr = CoGetClassObject(CLSID_EventSystemTier2, CLSCTX_LOCAL_SERVER, NULL,
                              IID_IEventSystemTier2Factory, (void**)&pFactory);
        if (SUCCEEDED(hr))
        {
            hr = pFactory->CreateInstanceForUser(ES_STORE_KEY, IID_IEventSystemTier2,
                                                 (IUnknown**)&pEventSystem);
            pFactory->Release();
        }
        if (SUCCEEDED(hr))
        {
            pEventSystem->VerifyTransientSubscribers(L"ALL");
            LPWSTR pszSid = (g_dwPlatformId == VER_PLATFORM_WIN32_NT)
                                ? EsGetTokenUserSidString(hToken)
                                : EsStrDup(L".DEFAULT");
            if (pszSid == NULL)
                ES_FAILFAST(ES_MSG_INTERNAL_ERROR, ES_CAT_TIER1);
            hr = pEventSystem->ChangeReference(pszSid, fLogon);
            CoTaskMemFree(pszSid);
            pEventSystem->Release();
        }
    }
    __finally
    {
        if (fUninitialize)
            CoUninitialize();
    }
    return hr;
}

// 76b905e4
EXTERN_C HRESULT WINAPI NotifyLogonUser(HANDLE hToken)
{
    HRESULT hr;
    ES_TRY
        hr = NotifyUser(hToken, TRUE);
    ES_CATCH(hr)
    return hr;
}

// 76b90622
EXTERN_C HRESULT WINAPI NotifyLogoffUser(HANDLE hToken)
{
    HRESULT hr;
    ES_TRY
        hr = NotifyUser(hToken, FALSE);
    ES_CATCH(hr)
    return hr;
}

//+---------------------------------------------------------------------------------------------
// The event classes EventObjectChange and EventObjectChange2
//----------------------------------------------------------------------------------------------

// 76b8f6cb: HKLM\Software\Microsoft\EventSystem "Configured" (REG_DWORD)
static HRESULT SetConfigured(DWORD dwConfigured)
{
    HRESULT hr = S_OK;
    HKEY hkey = NULL;
    DWORD dwDisposition;

    LONG lErr = RegCreateKeyExW(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\EventSystem", 0, NULL, 0,
                                KEY_ALL_ACCESS, NULL, &hkey, &dwDisposition);
    if (lErr == ERROR_SUCCESS)
        lErr = RegSetValueExW(hkey, L"Configured", 0, REG_DWORD, (BYTE*)&dwConfigured,
                              sizeof(DWORD));
    if (lErr != ERROR_SUCCESS)
        hr = HRESULT_FROM_WIN32(lErr);
    if (hkey != NULL)
        RegCloseKey(hkey);
    return hr;
}

// The 13 first fields of an event class from strings (NULL: not written); the booleans are written
// apart
static HRESULT WriteEventClassFields(IRegRow* pRow, LPCWSTR* rgpszFields)
{
    HRESULT hr = S_OK;
    PROPVARIANT var;

    PropVariantInit(&var);
    for (ULONG i = 0; i < ES_ECF_PARALLEL_FIRING_TIMEOUT; i++)
    {
        if (rgpszFields[i] == NULL)
            continue;
        __try
        {
            var.vt = VT_BSTR;
            var.bstrVal = SysAllocString(rgpszFields[i]);
            if (var.bstrVal == NULL)
            {
                hr = E_OUTOFMEMORY;
                __leave;
            }
            hr = pRow->SetValue(i, &var);
        }
        __finally
        {
            PropVariantClear(&var);
        }
        if (FAILED(hr))
            return hr;
    }
    var.vt = VT_BOOL;
    var.boolVal = VARIANT_FALSE;
    hr = pRow->SetValue(ES_ECF_ALLOW_INPROC, &var);
    if (SUCCEEDED(hr))
        hr = pRow->SetValue(ES_ECF_FIRE_IN_PARALLEL, &var);
    if (FAILED(hr))
        return hr;
    PropVariantClear(&var);
    return S_OK;
}

// The row of an event class of the default partition and application (its key
// "ID-{GUID_NULL}-{GUID_NULL}")
static HRESULT CreateEventClassRow(IRegTable* pTable, LPCWSTR pszID, IRegRow** ppRow)
{
    WCHAR szKey[ES_PARTITIONED_ID_CCH + 1];
    PROPVARIANT varID, varPartition, varApplication;

    PropVariantInit(&varID);
    PropVariantInit(&varPartition);
    PropVariantInit(&varApplication);
    varID.vt = VT_BSTR;
    varID.bstrVal = SysAllocString(pszID);
    varPartition.vt = VT_BSTR;
    varPartition.bstrVal = SysAllocString(s_szNullGuid);
    varApplication.vt = VT_BSTR;
    varApplication.bstrVal = SysAllocString(s_szNullGuid);
    EsMakePartitionedIDFromFields(varID, varPartition, varApplication, szKey);
    PropVariantClear(&varID);
    PropVariantClear(&varPartition);
    PropVariantClear(&varApplication);
    return pTable->CreateRow(szKey, FALSE, ppRow);
}

// 76b8f73d: the event classes EventObjectChange and EventObjectChange2 as COM+ Events keeps them:
// rows of the EventClasses table of the machine's store (owner LocalSystem, the firing interface
// IEventObjectChange / IEventObjectChange2, the description string 0x963 of COMRes.dll, the type
// library pszModule, the default partition and application, not in process, not in parallel; the
// row of the old key, the bare EventClassID, of EventObjectChange is removed), and their COM
// classes (InprocServer32 pszModule, ThreadingModel Free, ProgID-less, with an AppID "Event Object
// Change" / "Event Object Change 2" and DllSurrogate); then "Configured" = 1.
// (The binary keeps the first row's reference while it reuses its variable for the second row; here
// it is released first.)
HRESULT EsRegisterEventObjectChange(LPCWSTR pszModule)
{
    HRESULT hr;
    IRegDB* pDB = NULL;
    IRegTable* pTable = NULL;
    IRegRow* pRow = NULL;
    IRegRow* pOldRow = NULL;

    __try
    {
        hr = CreateRegDB(NULL, &pDB);
        if (FAILED(hr))
            __leave;
        hr = pDB->Create(ES_STORE_KEY, &g_saEventSystem);
        if (FAILED(hr))
            __leave;

        __try
        {
            hr = pDB->GetTable(REGDB_TABLE_EVENTCLASSES, ES_ECF_COUNT, g_rgEventClassFields,
                               &pTable);
            if (FAILED(hr))
                __leave;

            WCHAR szDescription[0x200];
            if (!LoadStringW(COMResModuleInstance(), 0x963, szDescription, 0x200))
                ES_FAIL_WIN32("LoadString", ES_CAT_TIER2);

            // EventObjectChange
            LPCWSTR rgpszEOC[ES_ECF_PARALLEL_FIRING_TIMEOUT] =
            {
                s_szEOCID,                                      // EventClassID
                L"EventSystem.EventObjectChange",               // EventClassName
                L"S-1-5-18",                                    // OwnerSID (LocalSystem)
                L"{F4A07D70-2E25-11D1-9964-00C04FBBB345}",      // FiringInterfaceIID
                NULL,                                           // CustomConfigCLSID
                szDescription,                                  // Description
                pszModule,                                      // TypeLib
                L"{D0564C30-9DF4-11D1-A281-00C04FCA0AA7}",      // PublisherID
                NULL, NULL, NULL,
                s_szNullGuid,                                   // EventClassPartitionID
                s_szNullGuid,                                   // EventClassApplicationID
            };
            hr = CreateEventClassRow(pTable, s_szEOCID, &pRow);
            if (FAILED(hr))
                __leave;
            hr = pTable->GetRow(s_szEOCID, &pOldRow);
            if (SUCCEEDED(hr))
            {
                pOldRow->MarkDeleted();
                pOldRow->Release();
            }
            hr = WriteEventClassFields(pRow, rgpszEOC);
            if (FAILED(hr))
                __leave;
            pRow->Activate();

            ES_CLASS_REGISTRATION entry;
            entry.dwReserved = 0;
            entry.pclsid = &CLSID_EventObjectChange;
            entry.pszDescription = L"EventSystem.EventObjectChange";
            entry.pszProgID = NULL;
            entry.pszVersionIndependentProgID = NULL;
            entry.pszThreadingModel = L"Free";
            {
                CEsClassRegistrar registrar(&entry, 1);
                hr = registrar.Register(pszModule, 2, L"Event Object Change", NULL, NULL, NULL);
            }
            if (FAILED(hr))
                __leave;

            // EventObjectChange2 (its PublisherID is its EventClassID)
            LPCWSTR rgpszEOC2[ES_ECF_PARALLEL_FIRING_TIMEOUT] =
            {
                s_szEOC2ID,
                L"EventSystem.EventObjectChange2",
                L"S-1-5-18",
                L"{7701A9C3-BD68-438f-83E0-67BF4F53A422}",
                NULL,
                szDescription,
                pszModule,
                s_szEOC2ID,
                NULL, NULL, NULL,
                s_szNullGuid,
                s_szNullGuid,
            };
            pRow->Release();
            pRow = NULL;
            hr = CreateEventClassRow(pTable, s_szEOC2ID, &pRow);
            if (FAILED(hr))
                __leave;
            hr = WriteEventClassFields(pRow, rgpszEOC2);
            if (FAILED(hr))
                __leave;
            pRow->Activate();

            entry.pclsid = &CLSID_EventObjectChange2;
            entry.pszDescription = L"EventSystem.EventObjectChange2";
            {
                CEsClassRegistrar registrar(&entry, 1);
                hr = registrar.Register(pszModule, 2, L"Event Object Change 2", NULL, NULL, NULL);
            }
            if (FAILED(hr))
                __leave;

            SetConfigured(1);
        }
        __finally
        {
            if (pRow != NULL)
                pRow->Release();
            if (pTable != NULL)
                pTable->Release();
        }
    }
    __finally
    {
        if (pDB != NULL)
            pDB->Release();
    }
    return hr;
}

// 76b8fdec: undoes EsRegisterEventObjectChange (its results are not looked at: S_OK)
HRESULT EsUnregisterEventObjectChange(void)
{
    HRESULT hr;
    IRegDB* pDB = NULL;

    ES_CLASS_REGISTRATION entries[2];
    entries[0].dwReserved = 0;
    entries[0].pclsid = &CLSID_EventObjectChange;
    entries[0].pszDescription = L"EventSystem.EventObjectChange";
    entries[0].pszProgID = NULL;
    entries[0].pszVersionIndependentProgID = NULL;
    entries[0].pszThreadingModel = L"Both";
    entries[1].dwReserved = 0;
    entries[1].pclsid = &CLSID_EventObjectChange2;
    entries[1].pszDescription = L"EventSystem.EventObjectChange2";
    entries[1].pszProgID = NULL;
    entries[1].pszVersionIndependentProgID = NULL;
    entries[1].pszThreadingModel = L"Both";
    {
        CEsClassRegistrar registrar(&entries[0], 1);
        registrar.Unregister(NULL, 2, NULL);
    }
    {
        CEsClassRegistrar registrar(&entries[1], 1);
        registrar.Unregister(NULL, 2, NULL);
    }

    __try
    {
        hr = CreateRegDB(NULL, &pDB);
        if (FAILED(hr))
            __leave;
        hr = pDB->Create(ES_STORE_KEY, &g_saEventSystem);
        if (FAILED(hr))
            __leave;

        IRegTable* pTable = NULL;
        IRegRow* pRow = NULL;
        hr = pDB->GetTable(REGDB_TABLE_EVENTCLASSES, ES_ECF_COUNT, g_rgEventClassFields, &pTable);
        if (SUCCEEDED(hr))
        {
            pTable->GetRow(L"{D0565000-9DF4-11D1-A281-00C04FCA0AA7}-"
                           L"{00000000-0000-0000-0000-000000000000}-"
                           L"{00000000-0000-0000-0000-000000000000}", &pRow);
            if (pRow != NULL)
            {
                pRow->MarkDeleted();
                pRow->Release();
            }
            pTable->GetRow(L"{BB07BACD-CD56-4e63-A8FF-CBF0355FB9F4}-"
                           L"{00000000-0000-0000-0000-000000000000}-"
                           L"{00000000-0000-0000-0000-000000000000}", &pRow);
            if (pRow != NULL)
            {
                pRow->MarkDeleted();
                pRow->Release();
            }
            pTable->Release();
        }
        if (SUCCEEDED(hr))
            SetConfigured(0);
    }
    __finally
    {
        if (pDB != NULL)
            pDB->Release();
    }
    return S_OK;
}

//+---------------------------------------------------------------------------------------------
// The service's registration
//----------------------------------------------------------------------------------------------

// 76b8ff4b: stops a running service (waits while it is stop pending); S_OK when it is not running
static HRESULT StopService(SC_HANDLE hService)
{
    SERVICE_STATUS ss;

    if (!ControlService(hService, SERVICE_CONTROL_STOP, &ss))
        return S_OK;
    do
    {
        Sleep(1000);
    }
    while (ss.dwCurrentState == SERVICE_STOP_PENDING && QueryServiceStatus(hService, &ss));
    if (ss.dwCurrentState != SERVICE_STOPPED)
        return HRESULT_FROM_WIN32(GetLastError());
    return S_OK;
}

// 76b8ffb2: EventSystem in the multi-string pszGroup of HKLM\SOFTWARE\Microsoft\Windows NT\
// CurrentVersion\Svchost (created with it alone when missing). The binary writes the appended value
// with the size of the old one (RegQueryValueExW's), which loses "EventSystem" and the final null;
// here the size counts them.
static HRESULT AddToSvchostGroup(LPCWSTR pszGroup)
{
    static const WCHAR szEventSystem[] = L"EventSystem\0";     // a multi-string of one
    HKEY hkey = NULL;
    DWORD dwType;
    DWORD cb = 0;

    LONG lErr = RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                              L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Svchost", 0,
                              KEY_ALL_ACCESS, &hkey);
    if (lErr != ERROR_SUCCESS)
        return HRESULT_FROM_WIN32(lErr);

    lErr = RegQueryValueExW(hkey, pszGroup, NULL, &dwType, NULL, &cb);
    if (lErr == ERROR_SUCCESS)
    {
        cb += sizeof(szEventSystem);
        LPWSTR pszServices = (LPWSTR)_alloca((cb + 3) & ~3);
        if (pszServices == NULL)
        {
            RegCloseKey(hkey);
            return E_OUTOFMEMORY;
        }
        lErr = RegQueryValueExW(hkey, pszGroup, NULL, &dwType, (BYTE*)pszServices, &cb);
        if (lErr == ERROR_SUCCESS)
        {
            LPWSTR psz = pszServices;
            while (*psz != L'\0')
            {
                if (lstrcmpW(psz, L"EventSystem") == 0)
                    goto Done;
                while (*psz != L'\0')
                    psz++;
                psz++;
            }
            memcpy(psz, szEventSystem, sizeof(szEventSystem));
            lErr = RegSetValueExW(hkey, pszGroup, 0, REG_MULTI_SZ, (BYTE*)pszServices,
                                  (DWORD)((BYTE*)psz - (BYTE*)pszServices) + sizeof(szEventSystem));
        }
    }
    else if (lErr == ERROR_FILE_NOT_FOUND)
    {
        lErr = RegSetValueExW(hkey, pszGroup, 0, REG_MULTI_SZ, (const BYTE*)szEventSystem,
                              sizeof(szEventSystem));
    }
Done:
    RegCloseKey(hkey);
    return HRESULT_FROM_WIN32(lErr);
}

// 76b900cb: pszImagePath gets " -k pszGroup"; SYSTEM\CurrentControlSet\Services\EventSystem\
// Parameters "ServiceDll" (REG_EXPAND_SZ, written without its null as the binary does) is
// pszServiceDll; the group of svchost gets the service
static HRESULT SetServiceDll(LPWSTR pszImagePath, LPCWSTR pszServiceDll, LPCWSTR pszGroup)
{
    HKEY hkey = NULL;
    DWORD dwDisposition;
    WCHAR szKey[MAX_PATH] = L"SYSTEM\\CurrentControlSet\\Services\\";

    lstrcatW(pszImagePath, L" -k ");
    lstrcatW(pszImagePath, pszGroup);
    lstrcatW(szKey, g_szEventSystemService);
    lstrcatW(szKey, L"\\Parameters");

    LONG lErr = RegCreateKeyExW(HKEY_LOCAL_MACHINE, szKey, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &hkey,
                                &dwDisposition);
    if (lErr == ERROR_SUCCESS)
    {
        lErr = RegSetValueExW(hkey, L"ServiceDll", 0, REG_EXPAND_SZ, (const BYTE*)pszServiceDll,
                              lstrlenW(pszServiceDll) * sizeof(WCHAR));
        if (lErr == ERROR_SUCCESS)
        {
            RegCloseKey(hkey);
            return AddToSvchostGroup(pszGroup);
        }
    }
    return HRESULT_FROM_WIN32(lErr);
}

// 76b901a3
HRESULT EsRegisterEventSystemService(LPCWSTR pszServiceDll, LPCWSTR pszGroup)
{
    HRESULT hr = S_OK;
    WCHAR szImagePath[MAX_PATH + 1];
    WCHAR szText[0x200];
    SC_HANDLE hSCM = NULL;
    SC_HANDLE hService = NULL;

    if (!GetSystemDirectoryW(szImagePath, MAX_PATH + 1))
        return HRESULT_FROM_WIN32(GetLastError());
    lstrcatW(szImagePath, L"\\svchost.exe");

    __try
    {
        hSCM = OpenSCManagerW(NULL, NULL, SC_MANAGER_ALL_ACCESS);
        if (hSCM == NULL)
            ES_FAIL_WIN32("OpenSCManager", ES_CAT_TIER2);

        hr = SetServiceDll(szImagePath, pszServiceDll, pszGroup);
        if (FAILED(hr))
            __leave;

        if (!LoadStringW(COMResModuleInstance(), 0x961, szText, 0x200))
            ES_FAIL_WIN32("LoadString", ES_CAT_TIER2);

        hService = OpenServiceW(hSCM, g_szEventSystemService, SERVICE_ALL_ACCESS);
        if (hService != NULL)
        {
            StopService(hService);
            if (!ChangeServiceConfigW(hService, SERVICE_WIN32_SHARE_PROCESS, SERVICE_DEMAND_START,
                                      SERVICE_ERROR_NORMAL, szImagePath, g_szNetworkGroup, NULL,
                                      L"RPCSS\0", NULL, NULL, szText))
                ES_FAIL_WIN32("ChangeServiceConfig", ES_CAT_TIER2);
        }
        else
        {
            hService = CreateServiceW(hSCM, g_szEventSystemService, szText, SERVICE_ALL_ACCESS,
                                      SERVICE_WIN32_SHARE_PROCESS, SERVICE_DEMAND_START,
                                      SERVICE_ERROR_NORMAL, szImagePath, g_szNetworkGroup, NULL,
                                      L"RPCSS\0", NULL, NULL);
            if (hService == NULL)
                ES_FAIL_WIN32("CreateService", ES_CAT_TIER2);
        }

        if (!LoadStringW(COMResModuleInstance(), 0x962, szText, 0x200))
            ES_FAIL_WIN32("LoadString", ES_CAT_TIER2);
        SERVICE_DESCRIPTIONW sd;
        sd.lpDescription = szText;
        ChangeServiceConfig2W(hService, SERVICE_CONFIG_DESCRIPTION, &sd);
    }
    __finally
    {
        if (hSCM != NULL)
            CloseServiceHandle(hSCM);
        if (hService != NULL)
            CloseServiceHandle(hService);
    }
    return hr;
}

// 76b90402
HRESULT EsUnregisterEventSystemService(void)
{
    HRESULT hr = S_OK;
    SC_HANDLE hSCM = NULL;
    SC_HANDLE hService = NULL;

    __try
    {
        hSCM = OpenSCManagerW(NULL, NULL, SC_MANAGER_ALL_ACCESS);
        if (hSCM == NULL)
            ES_FAIL_WIN32("OpenSCManager", ES_CAT_TIER2);
        hService = OpenServiceW(hSCM, g_szEventSystemService, SERVICE_ALL_ACCESS);
        if (hService == NULL)
        {
            hr = HRESULT_FROM_WIN32(GetLastError());
            __leave;
        }
        hr = StopService(hService);
        if (FAILED(hr))
            __leave;
        if (!DeleteService(hService))
            ES_FAIL_WIN32("DeleteService", ES_CAT_TIER2);
    }
    __finally
    {
        if (hService != NULL)
            CloseServiceHandle(hService);
        if (hSCM != NULL)
            CloseServiceHandle(hSCM);
    }
    return hr;
}

// 76b9067c: setup (GUI mode) registers the service in its own svchost group "EventSystem", whose
// COM security svchost initializes (CoInitializeSecurityParam 1)
EXTERN_C HRESULT WINAPI RegisterTheEventServiceDuringSetup(LPCWSTR pszServiceDll)
{
    if (pszServiceDll == NULL)
        return E_INVALIDARG;

    HKEY hkey = NULL;
    DWORD dwDisposition;
    DWORD dwValue;
    LONG lErr = RegCreateKeyExW(HKEY_LOCAL_MACHINE,
                                L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Svchost\\EventSystem",
                                0, NULL, 0, KEY_ALL_ACCESS, NULL, &hkey, &dwDisposition);
    if (lErr == ERROR_SUCCESS)
    {
        dwValue = 1;
        lErr = RegSetValueExW(hkey, L"CoInitializeSecurityParam", 0, REG_DWORD, (BYTE*)&dwValue,
                              sizeof(DWORD));
        RegCloseKey(hkey);
        if (lErr == ERROR_SUCCESS)
            return EsRegisterEventSystemService(pszServiceDll, L"EventSystem");
    }
    return HRESULT_FROM_WIN32(lErr);
}

// 76b9070e: after setup the service goes to netsvcs (the "EventSystem" group, its key and value,
// are removed)
EXTERN_C HRESULT WINAPI RegisterTheEventServiceAfterSetup(LPCWSTR pszServiceDll)
{
    if (pszServiceDll == NULL)
        return E_INVALIDARG;

    HKEY hkey = NULL;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Svchost",
                      0, KEY_ALL_ACCESS, &hkey) == ERROR_SUCCESS)
    {
        RegDeleteKeyW(hkey, L"EventSystem");
        RegDeleteValueW(hkey, L"EventSystem");
        RegCloseKey(hkey);
    }
    return EsRegisterEventSystemService(pszServiceDll, g_szNetsvcsGroup);
}
