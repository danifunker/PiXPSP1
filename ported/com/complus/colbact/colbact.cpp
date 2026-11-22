//
// colbact.cpp: the DLL of colbact.dll (XP SP1): its entry, its class factory and its registration,
// written after the x86 image of the CD (comsvcs\colbact of the COM+ tree, which no tree has).
//

#include "colbact.h"

const CLSID CLSID_ComLBActivator             = { 0x42044394, 0x8c34, 0x11d1, { 0x83, 0xbc, 0x00, 0xc0, 0x4f, 0xbb, 0xc3, 0x4e } };
const CLSID CLSID_ApplicationPoolActivator   = { 0x68c67565, 0x410e, 0x45e6, { 0x85, 0x60, 0x40, 0x91, 0xae, 0x19, 0x34, 0x81 } };
const CLSID CLSID_PartitionActivatorSCM      = { 0x33de48c4, 0x943f, 0x4b96, { 0x8c, 0xd8, 0xb1, 0x17, 0xc9, 0x45, 0x76, 0xcf } };
const CLSID CLSID_PartitionActivator2        = { 0xe2b07466, 0x5250, 0x4fc2, { 0x89, 0x49, 0x46, 0xbf, 0x91, 0xf8, 0xca, 0xd0 } };
const CLSID CLSID_PartitionActivator3        = { 0x4405b37b, 0x60fe, 0x49ed, { 0xba, 0x8f, 0x69, 0x1a, 0x78, 0xf8, 0x4d, 0xaf } };
const CLSID CLSID_FailingActivator           = { 0xe760e244, 0xabb3, 0x4c3c, { 0xb9, 0x25, 0x07, 0x81, 0xc8, 0xce, 0xb4, 0x6c } };
const CLSID CLSID_AppPartitionCheckActivator = { 0x2e167ea7, 0x85e3, 0x4395, { 0x99, 0x5a, 0x77, 0xaf, 0x98, 0x75, 0xd7, 0x9a } };

const CLSID CLSID_ComCatalog                 = { 0x00000346, 0, 0, { 0xc0, 0, 0, 0, 0, 0, 0, 0x46 } };
const CLSID CLSID_PartitionPropertyUnmarshal = { 0xecabafcc, 0x7f19, 0x11d2, { 0x97, 0x8e, 0x00, 0x00, 0xf8, 0x75, 0x7e, 0x2a } };
const GUID GUID_PartitionProperty            = { 0xecabaeba, 0x7f19, 0x11d2, { 0x97, 0x8e, 0x00, 0x00, 0xf8, 0x75, 0x7e, 0x2a } };
const GUID GUID_ApplicationInfoProperty      = { 0xecabaeb7, 0x7f19, 0x11d2, { 0x97, 0x8e, 0x00, 0x00, 0xf8, 0x75, 0x7e, 0x2a } };
const GUID GUID_BasePartition                = { 0x41e90f3e, 0x56c1, 0x4633, { 0x81, 0xc3, 0x6e, 0x8b, 0xac, 0x8b, 0xdd, 0x70 } };
const IID IID_IApplicationPool               = { 0x9bd62ed7, 0xb3ca, 0x42b1, { 0xb8, 0xde, 0x4d, 0xab, 0x8a, 0x8a, 0x64, 0xab } };

DWORD g_dwTlsIndex;
LONG g_cLocks;
CRITICAL_SECTION g_csLBManager;

static const CLSID *const g_rgClsid[] = {
    &CLSID_ComLBActivator,
    &CLSID_ApplicationPoolActivator,
    &CLSID_PartitionActivatorSCM,
    &CLSID_PartitionActivator2,
    &CLSID_PartitionActivator3,
    &CLSID_FailingActivator,
    &CLSID_AppPartitionCheckActivator,
};

BOOL WINAPI DllMain(HINSTANCE hInstance, DWORD dwReason, LPVOID lpReserved)
{
    UNREFERENCED_PARAMETER(lpReserved);

    if (dwReason == DLL_PROCESS_ATTACH) {
        g_cLocks = 0;

        //
        // (Slot 0 is not used: the binary takes another and frees it.)
        //

        g_dwTlsIndex = TlsAlloc();
        if (g_dwTlsIndex == 0) {
            g_dwTlsIndex = TlsAlloc();
            TlsFree(0);
        }

        if (g_dwTlsIndex == TLS_OUT_OF_INDEXES) {
            g_dwTlsIndex = 0;
        }

        InitializeCriticalSection(&g_csLBManager);
        DisableThreadLibraryCalls(hInstance);

    } else if (dwReason == DLL_PROCESS_DETACH) {
        if (g_dwTlsIndex != 0) {
            TlsFree(g_dwTlsIndex);
        }

        DeleteCriticalSection(&g_csLBManager);
    }

    return TRUE;
}

//
// The class factory: one for all the classes, the class in the object.
//

class CColbactClassFactory : public IClassFactory
{
public:
    CColbactClassFactory() : m_cRef(0), m_clsid(GUID_NULL) {}

    STDMETHOD(QueryInterface)(REFIID riid, void **ppv)
    {
        if (riid == IID_IUnknown || riid == IID_IClassFactory) {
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

    STDMETHOD(CreateInstance)(IUnknown *pUnkOuter, REFIID riid, void **ppv)
    {
        if (pUnkOuter != NULL) {
            return CLASS_E_NOAGGREGATION;
        }

        if (m_clsid == GUID_NULL) {
            return E_UNEXPECTED;
        }

        if (m_clsid == CLSID_ComLBActivator) {
            return CreateComLBActivator(riid, ppv);
        }

        if (m_clsid == CLSID_ApplicationPoolActivator) {
            return CreateApplicationPoolActivator(riid, ppv);
        }

        if (m_clsid == CLSID_PartitionActivatorSCM || m_clsid == CLSID_PartitionActivator3 ||
            m_clsid == CLSID_PartitionActivator2) {

            return CreatePartitionActivator(riid, ppv);
        }

        if (m_clsid == CLSID_FailingActivator) {
            return CreateFailingActivator(riid, ppv);
        }

        if (m_clsid == CLSID_AppPartitionCheckActivator) {
            return CreateAppPartitionCheckActivator(riid, ppv);
        }

        return E_OUTOFMEMORY;
    }

    //
    // (Counted whether locking or unlocking; nothing reads the count.)
    //

    STDMETHOD(LockServer)(BOOL fLock)
    {
        UNREFERENCED_PARAMETER(fLock);
        InterlockedIncrement(&g_cLocks);
        return S_OK;
    }

    LONG m_cRef;
    CLSID m_clsid;
};

STDAPI DllGetClassObject(REFCLSID rclsid, REFIID riid, void **ppv)
{
    *ppv = NULL;
    for (UINT i = 0; i < sizeof(g_rgClsid) / sizeof(g_rgClsid[0]); i++) {
        if (rclsid == *g_rgClsid[i]) {
            CColbactClassFactory *pcf = new CColbactClassFactory();
            if (pcf == NULL) {
                return E_OUTOFMEMORY;
            }

            pcf->m_clsid = rclsid;
            HRESULT hr = pcf->QueryInterface(riid, ppv);
            if (*ppv == NULL) {
                CoTaskMemFree(pcf);
            }

            return hr;
        }
    }

    return CLASS_E_CLASSNOTAVAILABLE;
}

//
// HKCR\CLSID\{clsid}\InprocServer32 = the path of colbact.dll, ThreadingModel.
//

static HRESULT RegisterClass(const CLSID *pclsid, LPCWSTR pwszThreadingModel)
{
    WCHAR wszKey[MAX_PATH];
    WCHAR wszPath[MAX_PATH + 2];
    unsigned short * pwszClsid = NULL;
    HKEY hKeyClsid = NULL;
    HKEY hKeyServer = NULL;
    DWORD dwDisposition;
    HRESULT hr = E_UNEXPECTED;

    if (UuidToStringW((UUID *)pclsid, &pwszClsid) != RPC_S_OK) {
        goto Done;
    }

    lstrcpyW(wszKey, L"CLSID\\{");
    lstrcatW(wszKey, (LPCWSTR)pwszClsid);
    lstrcatW(wszKey, L"}");
    if (RegCreateKeyExW(HKEY_CLASSES_ROOT, wszKey, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &hKeyClsid, &dwDisposition) != ERROR_SUCCESS) {
        goto Done;
    }

    lstrcatW(wszKey, L"\\InprocServer32");
    RegCreateKeyExW(HKEY_CLASSES_ROOT, wszKey, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &hKeyServer, &dwDisposition);
    if (RegSetValueExW(hKeyClsid, NULL, 0, REG_SZ, (const BYTE *)L"", (lstrlenW(L"") + 1) * sizeof(WCHAR)) != ERROR_SUCCESS) {
        goto Done;
    }

    HMODULE hModule = GetModuleHandleW(L"colbact.dll");
    if (hModule == NULL || GetModuleFileNameW(hModule, wszPath, MAX_PATH) == 0) {
        goto Done;
    }

    if (RegSetValueExW(hKeyServer, NULL, 0, REG_SZ, (const BYTE *)wszPath, (lstrlenW(wszPath) + 1) * sizeof(WCHAR)) != ERROR_SUCCESS ||
        RegSetValueExW(hKeyServer, L"ThreadingModel", 0, REG_SZ, (const BYTE *)pwszThreadingModel,
                       (lstrlenW(pwszThreadingModel) + 1) * sizeof(WCHAR)) != ERROR_SUCCESS) {

        goto Done;
    }

    hr = S_OK;

Done:
    if (hKeyClsid != NULL) {
        RegCloseKey(hKeyClsid);
    }

    if (hKeyServer != NULL) {
        RegCloseKey(hKeyServer);
    }

    if (pwszClsid != NULL) {
        RpcStringFreeW(&pwszClsid);
    }

    return hr;
}

//
// (The binary deletes HKCR\\<the CLSID without braces>, a key that does not exist, and returns
// success: the registration is not removed. Kept as it is.)
//

static HRESULT UnregisterClass(const CLSID *pclsid)
{
    WCHAR wszKey[MAX_PATH];
    unsigned short * pwszClsid = NULL;
    HRESULT hr = E_UNEXPECTED;

    if (UuidToStringW((UUID *)pclsid, &pwszClsid) == RPC_S_OK) {
        lstrcpyW(wszKey, L"CLSID\\{");
        lstrcatW(wszKey, (LPCWSTR)pwszClsid);
        lstrcatW(wszKey, L"}");
        RegDeleteKeyW(HKEY_CLASSES_ROOT, (LPCWSTR)pwszClsid);
        hr = S_OK;
    }

    if (pwszClsid != NULL) {
        RpcStringFreeW(&pwszClsid);
    }

    return hr;
}

STDAPI DllRegisterServer()
{
    HRESULT hr;

    if (FAILED(hr = RegisterClass(&CLSID_ComLBActivator, L"Apartment")) ||
        FAILED(hr = RegisterClass(&CLSID_ApplicationPoolActivator, L"Apartment")) ||
        FAILED(hr = RegisterClass(&CLSID_PartitionActivatorSCM, L"Both")) ||
        FAILED(hr = RegisterClass(&CLSID_PartitionActivator2, L"Both")) ||
        FAILED(hr = RegisterClass(&CLSID_PartitionActivator3, L"Both")) ||
        FAILED(hr = RegisterClass(&CLSID_FailingActivator, L"Both")) ||
        FAILED(hr = RegisterClass(&CLSID_AppPartitionCheckActivator, L"Both"))) {

        return hr;
    }

    return hr;
}

STDAPI DllUnregisterServer()
{
    HRESULT hr;

    for (UINT i = 0; i < sizeof(g_rgClsid) / sizeof(g_rgClsid[0]); i++) {
        if (FAILED(hr = UnregisterClass(g_rgClsid[i]))) {
            return hr;
        }
    }

    return hr;
}
