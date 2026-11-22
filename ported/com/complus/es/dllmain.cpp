//
// dllmain.cpp: the entry points of es.dll, COM+ Events of XP SP1 (tier1\dllmain.cpp of the original
// tree; es.dll 76b81ec5-76b82a0b, with the class factories of 76b86546-76b8671c): DllMain,
// DllCanUnloadNow, DllRegisterServer, DllUnregisterServer, DllGetClassObject, the class factories of
// the four classes of tier 1 and of a stored event class, the globals of the module. See dllmain.h.
//
// Reconstructed from the x86 es.dll of the SP1 CD; no tree has the source.
//

#include "es.h"
#include <comsvcs.h>            // IObjectContextInfo2, CLSID_ComSystemAppEventData
#include "../inc/comres.h"      // COMResModuleInstance
#include "utilities.h"
#include "eventsystemobj.h"
#include "eventclass.h"
#include "subscription.h"
#include "publisher.h"
#include "agent.h"
#include "service.h"
#include "dllmain.h"

// ---- the globals of the module ------------------------------------------------------------------

LONG g_cObjects;                                        // 76ba01f4
HINSTANCE g_hModule;                                    // 76ba01f8
IMalloc* g_pMalloc;                                     // 76ba01f0
DWORD g_dwPlatformId;                                   // 76ba01fc
HMODULE g_hWtsapi32;                                    // 76ba0200
PFN_WTSOPENSERVERW g_pfnWTSOpenServerW;                 // 76ba0204
PFN_WTSCLOSESERVER g_pfnWTSCloseServer;                 // 76ba0208
PFN_WTSFREEMEMORY g_pfnWTSFreeMemory;                   // 76ba020c
PFN_WTSENUMERATESESSIONSW g_pfnWTSEnumerateSessionsW;   // 76ba0210
PFN_WTSQUERYSESSIONINFORMATIONW g_pfnWTSQuerySessionInformationW;  // 76ba0214

// 76b73b14
EXTERN_C const CLSID CLSID_EventSystemTier2 =
    { 0x1be1f766, 0x5536, 0x11d1, { 0xb7, 0x26, 0x00, 0xc0, 0x4f, 0xb9, 0x26, 0xaf } };
// (GUID_DefaultAppPartition, 76b7ca80, {41E90F3E-56C1-4633-81C3-6E8BAC8BDD70}, is uuid.lib's, svcguid)

// ---- the registration tables ----------------------------------------------------------------------

// 76b72308: the classes of tier 1, in process (ThreadingModel Both). The binary's table has the
// versioned ProgID of EventSystem.EventClass and EventSystem.EventSubscription in the place of the
// version-independent one and the other way round; kept.
static const ES_CLASS_REGISTRATION g_rgTier1Classes[4] =
{
    { 0, &CLSID_CEventSystem, L"Event System", L"EventSystem.EventSystem.1",
      L"EventSystem.EventSystem", L"Both" },
    { 0, &CLSID_CEventPublisher, L"Event Publisher", L"EventSystem.EventPublisher.1",
      L"EventSystem.EventPublisher", L"Both" },
    { 0, &CLSID_CEventClass, L"Event Class", L"EventSystem.EventClass",
      L"EventSystem.EventClass.1", L"Both" },
    { 0, &CLSID_CEventSubscription, L"Event Subscription", L"EventSystem.EventSubscription",
      L"EventSystem.EventSubscription.1", L"Both" },
};

// 76b72368: the event system of tier 2, the local service EventSystem
static const ES_CLASS_REGISTRATION g_rgTier2Class[1] =
{
    { 0, &CLSID_EventSystemTier2, L"EventSystemTier2", NULL, NULL, NULL },
};

// ---- the class factories of tier 1 ----------------------------------------------------------------

// 76ba0218, 76ba0228, 76ba0230, 76ba0220 (made by the CRT's initializers 76b9bfa6 ... 76b9bfd6)
static CEsClassFactory g_cfEventSystem(CEventSystem::CreateInstance);
static CEsClassFactory g_cfEventSubscription(CEventSubscription::CreateInstance);
static CEsClassFactory g_cfEventPublisher(CEventPublisher::CreateInstance);
static CEsClassFactory g_cfEventClass(CEventClass::CreateInstance);

// 76b86546 (the same function is CEventClassObjectFactory's)
STDMETHODIMP CEsClassFactory::QueryInterface(REFIID riid, void** ppv)
{
    if (ppv == NULL)
        return E_POINTER;

    if (riid == IID_IUnknown || riid == IID_IClassFactory) {
        *ppv = static_cast<IClassFactory*>(this);
        AddRef();
        return S_OK;
    }
    *ppv = NULL;
    return E_NOINTERFACE;
}

// 76b9af83
STDMETHODIMP_(ULONG) CEsClassFactory::AddRef()
{
    return 1;
}

// 76b9af83
STDMETHODIMP_(ULONG) CEsClassFactory::Release()
{
    return 1;
}

// 76b86597: no aggregation
STDMETHODIMP CEsClassFactory::CreateInstance(IUnknown* punkOuter, REFIID riid, void** ppv)
{
    if (punkOuter != NULL)
        return CLASS_E_NOAGGREGATION;
    if (ppv == NULL)
        return E_POINTER;

    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(ppv);
        hr = m_pfnCreate(riid, ppv);
    ES_CATCH(hr)
    return hr;
}

// 76b86698 (the same function is CEventClassObjectFactory's)
STDMETHODIMP CEsClassFactory::LockServer(BOOL fLock)
{
    if (fLock)
        InterlockedIncrement(&g_cObjects);
    else
        InterlockedDecrement(&g_cObjects);
    return S_OK;
}

// ---- the class object of a stored event class ----------------------------------------------------

// 76b866b7
CEventClassObjectFactory::CEventClassObjectFactory(IUnknown* punkEventClass,
                                                   IEventSystemTier2* pTier2)
{
    m_cRef = 0;
    m_punkEventClass = punkEventClass;
    m_pTier2 = pTier2;
    pTier2->AddRef();
}

// 76b865fb
CEventClassObjectFactory::~CEventClassObjectFactory()
{
    m_pTier2->Release();
    m_punkEventClass->Release();
}

// 76b86546
STDMETHODIMP CEventClassObjectFactory::QueryInterface(REFIID riid, void** ppv)
{
    if (ppv == NULL)
        return E_POINTER;

    if (riid == IID_IUnknown || riid == IID_IClassFactory) {
        *ppv = static_cast<IClassFactory*>(this);
        AddRef();
        return S_OK;
    }
    *ppv = NULL;
    return E_NOINTERFACE;
}

// 76b8985c (folded with the other AddRefs of a count at +4)
STDMETHODIMP_(ULONG) CEventClassObjectFactory::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

// 76b866de
STDMETHODIMP_(ULONG) CEventClassObjectFactory::Release()
{
    if (InterlockedDecrement(&m_cRef) == 0) {
        delete this;
        return 0;
    }
    return m_cRef;
}

// 76b86618: an agent may be aggregated (then riid must be IUnknown)
STDMETHODIMP CEventClassObjectFactory::CreateInstance(IUnknown* punkOuter, REFIID riid,
                                                      void** ppv)
{
    if (ppv == NULL)
        return E_POINTER;
    if (punkOuter != NULL && riid != IID_IUnknown)
        return E_INVALIDARG;

    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(ppv);
        hr = CreateFiringAgent(punkOuter, m_punkEventClass, m_pTier2, riid, ppv);
    ES_CATCH(hr)
    return hr;
}

// 76b86698
STDMETHODIMP CEventClassObjectFactory::LockServer(BOOL fLock)
{
    if (fLock)
        InterlockedIncrement(&g_cObjects);
    else
        InterlockedDecrement(&g_cObjects);
    return S_OK;
}

// 76b81ec5: the last function of agent.cpp in the binary (its failure names agent.cpp, with the
// category 0x34 of the agent's reports; here the file is dllmain.cpp's). The agent's own count is
// its creator's until the QueryInterface has one.
HRESULT CreateFiringAgent(IUnknown* punkOuter, IUnknown* pEventClass, IEventSystemTier2* pTier2,
                          REFIID riid, void** ppv)
{
    if (ppv == NULL)
        return E_POINTER;
    *ppv = NULL;
    if (punkOuter != NULL && riid != IID_IUnknown)
        return E_INVALIDARG;

    HRESULT hr = S_OK;
    CAgent* pAgent = new CAgent(punkOuter, (IEventClass2*)pEventClass, pTier2, &hr);
    if (pAgent == NULL)
        ES_FAILFAST(ES_MSG_OUT_OF_MEMORY, ES_CAT_AGENT);

    hr = pAgent->InnerQueryInterface(riid, ppv);
    pAgent->InnerRelease();
    return hr;
}

// 76b825be: the class object of the event class of rclsid, from the store: the event class in the
// caller's partition (the default partition when the caller's is GUID_NULL), else in the default
// partition, else in none, else under the key rclsid. The event classes of COM+'s own change
// notifications only LocalSystem may publish.
static HRESULT MakeEventClassObjectFactory(REFCLSID rclsid, IClassFactory** ppFactory)
{
    LPOLESTR pszClsid = NULL;
    LPOLESTR pszPartition = NULL;
    LPOLESTR pszNullGuid = NULL;
    LPOLESTR pszDefaultPartition = NULL;
    IUnknown* punkEventClass = NULL;
    CEventClassObjectFactory* pFactory = NULL;
    HRESULT hr = S_OK;
    IObjectContextInfo2* pContextInfo = NULL;

    *ppFactory = NULL;

    if (rclsid == CLSID_EventObjectChange || rclsid == CLSID_EventObjectChange2 ||
        rclsid == CLSID_ComSystemAppEventData) {
        HANDLE hToken = NULL;
        if ((!OpenThreadToken(GetCurrentThread(), TOKEN_QUERY, FALSE, &hToken) &&
             !OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hToken)) ||
            !EsIsLocalSystem(hToken)) {
            if (hToken != NULL)
                CloseHandle(hToken);
            return E_ACCESSDENIED;
        }
        if (hToken != NULL)
            CloseHandle(hToken);
    }

    CEventSystem es(&hr);
    es.AddRef();
    if (SUCCEEDED(hr)) {
        hr = CoGetObjectContext(IID_IObjectContextInfo2, (void**)&pContextInfo);
        if (hr == E_NOINTERFACE)
            hr = S_OK;
        if (FAILED(hr))
            goto cleanup;

        if (pContextInfo != NULL) {
            GUID guidPartition;
            hr = pContextInfo->GetPartitionId(&guidPartition);
            if (FAILED(hr))
                goto cleanup;
            hr = StringFromCLSID((guidPartition != GUID_NULL) ? guidPartition
                                                              : GUID_DefaultAppPartition,
                                 &pszPartition);
            if (FAILED(hr))
                goto cleanup;
        }

        hr = StringFromCLSID(rclsid, &pszClsid);
        if (FAILED(hr))
            goto cleanup;
        hr = StringFromCLSID(GUID_NULL, &pszNullGuid);
        if (FAILED(hr))
            goto cleanup;
        hr = StringFromCLSID(GUID_DefaultAppPartition, &pszDefaultPartition);
        if (FAILED(hr))
            goto cleanup;

        hr = CEventClass::GetFromTier2(es.Tier2(), pszClsid, pszPartition, pszNullGuid,
                                       &punkEventClass);
        if (hr == S_OK) {
            pFactory = new CEventClassObjectFactory(punkEventClass, es.Tier2());
            ES_CHECK_ALLOC(pFactory, ES_CAT_TIER1);
            *ppFactory = pFactory;
            goto cleanup;
        }

        hr = CEventClass::GetFromTier2(es.Tier2(), pszClsid, pszDefaultPartition, pszNullGuid,
                                       &punkEventClass);
        if (hr == S_OK) {
            pFactory = new CEventClassObjectFactory(punkEventClass, es.Tier2());
            ES_CHECK_ALLOC(pFactory, ES_CAT_TIER1);
            *ppFactory = pFactory;
            goto cleanup;
        }

        hr = CEventClass::GetFromTier2(es.Tier2(), pszClsid, pszNullGuid, pszNullGuid,
                                       &punkEventClass);
        if (hr == S_OK) {
            pFactory = new CEventClassObjectFactory(punkEventClass, es.Tier2());
            ES_CHECK_ALLOC(pFactory, ES_CAT_TIER1);
            *ppFactory = pFactory;
            goto cleanup;
        }

        hr = CEventClass::GetFromTier2ByKey(es.Tier2(), pszClsid, &punkEventClass);
        if (hr == S_OK) {
            pFactory = new CEventClassObjectFactory(punkEventClass, es.Tier2());
            ES_CHECK_ALLOC(pFactory, ES_CAT_TIER1);
            *ppFactory = pFactory;
        }
    }

cleanup:
    CoTaskMemFree(pszClsid);
    CoTaskMemFree(pszPartition);
    CoTaskMemFree(pszNullGuid);
    CoTaskMemFree(pszDefaultPartition);

    if (hr != S_OK) {
        if (pFactory != NULL)
            delete pFactory;
        if (punkEventClass != NULL)
            punkEventClass->Release();
    }
    if (pContextInfo != NULL)
        pContextInfo->Release();
    return hr;
}

// ---- the event source EventSystem of the Application log -----------------------------------------

// 76b820ff: its 6 categories and the types of event, the message file (pszMessageFile, cch
// characters: the binary does not count the terminating zero) of both its categories and events
static HRESULT RegisterEventLogSource(LPCWSTR pszMessageFile, int cch)
{
    HKEY hKey = NULL;
    HRESULT hr = S_OK;
    DWORD dwDisposition;
    DWORD dwValue;
    LONG lErr;

    __try {
        lErr = RegCreateKeyExW(HKEY_LOCAL_MACHINE,
                               L"SYSTEM\\CurrentControlSet\\Services\\EventLog\\Application\\EventSystem",
                               0, NULL, 0, KEY_ALL_ACCESS, NULL, &hKey, &dwDisposition);
        if (lErr == ERROR_SUCCESS) {
            dwValue = 6;
            lErr = RegSetValueExW(hKey, L"CategoryCount", 0, REG_DWORD, (BYTE*)&dwValue,
                                  sizeof(DWORD));
        }
        if (lErr == ERROR_SUCCESS) {
            dwValue = EVENTLOG_ERROR_TYPE | EVENTLOG_WARNING_TYPE | EVENTLOG_INFORMATION_TYPE;
            lErr = RegSetValueExW(hKey, L"TypesSupported", 0, REG_DWORD, (BYTE*)&dwValue,
                                  sizeof(DWORD));
        }
        if (lErr == ERROR_SUCCESS)
            lErr = RegSetValueExW(hKey, L"CategoryMessageFile", 0, REG_EXPAND_SZ,
                                  (const BYTE*)pszMessageFile, cch * sizeof(WCHAR));
        if (lErr == ERROR_SUCCESS)
            lErr = RegSetValueExW(hKey, L"EventMessageFile", 0, REG_EXPAND_SZ,
                                  (const BYTE*)pszMessageFile, cch * sizeof(WCHAR));
        if (lErr != ERROR_SUCCESS)
            hr = HRESULT_FROM_WIN32(lErr);
    } __finally {
        if (hKey != NULL)
            RegCloseKey(hKey);
    }
    return hr;
}

// 76b821ee
static HRESULT UnregisterEventLogSource(void)
{
    HKEY hKey = NULL;
    HRESULT hr = S_OK;
    LONG lErr;

    __try {
        lErr = RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                             L"SYSTEM\\CurrentControlSet\\Services\\EventLog\\Application", 0,
                             KEY_ALL_ACCESS, &hKey);
        if (lErr == ERROR_FILE_NOT_FOUND)
            __leave;
        if (lErr == ERROR_SUCCESS)
            lErr = RegDeleteKeyW(hKey, L"EventSystem");
        if (lErr != ERROR_SUCCESS)
            hr = HRESULT_FROM_WIN32(lErr);
    } __finally {
        if (hKey != NULL)
            RegCloseKey(hKey);
    }
    return hr;
}

// ---- the entry points -----------------------------------------------------------------------------

// 76b81f67
BOOL WINAPI DllMain(HINSTANCE hInstance, DWORD dwReason, LPVOID lpReserved)
{
    if (dwReason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hInstance);

        OSVERSIONINFOA osvi;
        memset(&osvi, 0, sizeof(osvi));
        osvi.dwOSVersionInfoSize = sizeof(osvi);
        g_hModule = hInstance;
        if (!GetVersionExA(&osvi))
            return FALSE;
        g_dwPlatformId = osvi.dwPlatformId;
        if (g_dwPlatformId != VER_PLATFORM_WIN32_WINDOWS &&
            g_dwPlatformId != VER_PLATFORM_WIN32_NT)
            return FALSE;

        EsInitSecurityDescriptor();
        CoGetMalloc(1, &g_pMalloc);

        if (g_pfnWTSOpenServerW == NULL) {
            g_hWtsapi32 = LoadLibraryW(L"wtsapi32.dll");
            if (g_hWtsapi32 != NULL) {
                g_pfnWTSOpenServerW =
                    (PFN_WTSOPENSERVERW)GetProcAddress(g_hWtsapi32, "WTSOpenServerW");
                g_pfnWTSCloseServer =
                    (PFN_WTSCLOSESERVER)GetProcAddress(g_hWtsapi32, "WTSCloseServer");
                g_pfnWTSFreeMemory =
                    (PFN_WTSFREEMEMORY)GetProcAddress(g_hWtsapi32, "WTSFreeMemory");
                g_pfnWTSEnumerateSessionsW =
                    (PFN_WTSENUMERATESESSIONSW)GetProcAddress(g_hWtsapi32,
                                                              "WTSEnumerateSessionsW");
                g_pfnWTSQuerySessionInformationW =
                    (PFN_WTSQUERYSESSIONINFORMATIONW)GetProcAddress(g_hWtsapi32,
                                                                    "WTSQuerySessionInformationW");
            }
        }
    } else if (dwReason == DLL_PROCESS_DETACH) {
        free(g_pEsSecurityDescriptor);
        if (g_pMalloc != NULL)
            g_pMalloc->Release();
        if (g_pfnWTSOpenServerW != NULL) {
            g_pfnWTSOpenServerW = NULL;
            g_pfnWTSCloseServer = NULL;
            g_pfnWTSFreeMemory = NULL;
            g_pfnWTSEnumerateSessionsW = NULL;
            g_pfnWTSQuerySessionInformationW = NULL;
            FreeLibrary(g_hWtsapi32);
            g_hWtsapi32 = NULL;
        }
    }

    // the proxy/stub DLL (esdlldata.c), then txf's worker queues
    if (!PrxDllMain(hInstance, dwReason, lpReserved))
        return FALSE;
    return TxfDllMain(hInstance, dwReason, lpReserved);
}

// 76b81f5b
STDAPI DllCanUnloadNow(void)
{
    return (g_cObjects != 0) ? S_FALSE : S_OK;
}

// 76b82283: the classes of tier 1 (AppID "Event System" of COMRes.dll, string 0x961, with the type
// library of es.dll), the event source (its messages are COMRes.dll's), the proxies, the service
// EventSystem in svchost's netsvcs, the class of tier 2 (the local service EventSystem), the event
// classes of the change notifications
STDAPI DllRegisterServer(void)
{
    WCHAR szPath[MAX_PATH + 1];
    HRESULT hr;

    if (GetModuleFileNameW(g_hModule, szPath, MAX_PATH + 1) == 0)
        return HRESULT_FROM_WIN32(GetLastError());

    hr = S_OK;
    ES_TRY
        WCHAR szAppIDName[0x50];
        if (LoadStringW(COMResModuleInstance(), 0x961, szAppIDName, 0x50) == 0)
            ES_FAIL_WIN32("LoadString", ES_CAT_TIER2);

        CEsClassRegistrar tier1(g_rgTier1Classes, 4);
        hr = tier1.Register(szPath, 2, szAppIDName, NULL, NULL, szPath);
        if (SUCCEEDED(hr)) {
            if (GetModuleFileNameW(COMResModuleInstance(), szPath, MAX_PATH + 1) == 0)
                hr = HRESULT_FROM_WIN32(GetLastError());
        }
        if (SUCCEEDED(hr))
            hr = RegisterEventLogSource(szPath, lstrlenW(szPath));
        if (SUCCEEDED(hr)) {
            if (GetModuleFileNameW(g_hModule, szPath, MAX_PATH + 1) == 0)
                hr = HRESULT_FROM_WIN32(GetLastError());
        }
        if (SUCCEEDED(hr))
            hr = PrxDllRegisterServer();
        if (SUCCEEDED(hr))
            hr = EsRegisterEventSystemService(szPath, g_szNetsvcsGroup);
        if (SUCCEEDED(hr)) {
            CEsClassRegistrar tier2(g_rgTier2Class, 1);
            hr = tier2.Register(NULL, 3, NULL, NULL, g_szEventSystemService, NULL);
        }
        if (SUCCEEDED(hr))
            hr = EsRegisterEventObjectChange(szPath);
    ES_CATCH(hr)
    return hr;
}

// 76b824a1: the reverse of DllRegisterServer
STDAPI DllUnregisterServer(void)
{
    WCHAR szPath[MAX_PATH + 1];
    HRESULT hr;

    if (GetModuleFileNameW(g_hModule, szPath, MAX_PATH + 1) == 0)
        return HRESULT_FROM_WIN32(GetLastError());

    hr = S_OK;
    ES_TRY
        CEsClassRegistrar tier1(g_rgTier1Classes, 4);
        hr = tier1.Unregister(szPath, 2, szPath);
        if (SUCCEEDED(hr))
            hr = PrxDllUnregisterServer();
        if (SUCCEEDED(hr))
            hr = EsUnregisterEventSystemService();
        if (SUCCEEDED(hr))
            hr = EsUnregisterEventObjectChange();
        if (SUCCEEDED(hr)) {
            CEsClassRegistrar tier2(g_rgTier2Class, 1);
            hr = tier2.Unregister(NULL, 3, NULL);
        }
        if (SUCCEEDED(hr))
            hr = UnregisterEventLogSource();
    ES_CATCH(hr)
    return hr;
}

// 76b82915: the classes of tier 1, the proxies, else the class object of a stored event class
STDAPI DllGetClassObject(REFCLSID rclsid, REFIID riid, LPVOID* ppv)
{
    HRESULT hr = S_OK;
    IClassFactory* pFactory = NULL;

    ES_TRY
        if (rclsid == CLSID_CEventSystem) {
            pFactory = &g_cfEventSystem;
        } else if (rclsid == CLSID_CEventPublisher) {
            pFactory = &g_cfEventPublisher;
        } else if (rclsid == CLSID_CEventClass) {
            pFactory = &g_cfEventClass;
        } else if (rclsid == CLSID_CEventSubscription) {
            pFactory = &g_cfEventSubscription;
        } else {
            hr = PrxDllGetClassObject(rclsid, riid, ppv);
            if (hr == S_OK)
                return hr;
            hr = MakeEventClassObjectFactory(rclsid, &pFactory);
            if (hr != S_OK)
                return CLASS_E_CLASSNOTAVAILABLE;
        }

        ES_CHECK_PTR(pFactory, ES_CAT_TIER1);
        hr = pFactory->QueryInterface(riid, ppv);
    ES_CATCH(hr)
    return hr;
}
