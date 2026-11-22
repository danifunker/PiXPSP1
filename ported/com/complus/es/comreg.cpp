//
// comreg.cpp: the COM registration helpers of es.dll (CEsClassRegistrar of esshared.h: a table of
// classes registered and unregistered together, with their AppID and type library). Written after
// es.dll of XP SP1 (76b8d6f6-76b8de1d; the source file of these is not named in the binary, which
// keeps no __FILE__ for them).
//

#include "es.h"

static inline HRESULT HrFromRegError(LONG lr)
{
    return lr > 0 ? (HRESULT)((lr & 0xffff) | 0x80070000) : (HRESULT)lr;
}

// 76b8d708: a key (created when missing) and its default value; the key is returned in *phkey when
// phkey is not NULL, else closed
static HRESULT SetKeyAndValue(HKEY hkeyParent, LPCWSTR pszKey, LPCWSTR pszValue, HKEY* phkey)
{
    HRESULT hr = S_OK;
    HKEY hkey = NULL;
    __try
    {
        LONG lr = RegCreateKeyExW(hkeyParent, pszKey, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &hkey, NULL);
        if (lr == ERROR_SUCCESS && pszValue != NULL)
            lr = RegSetValueExW(hkey, NULL, 0, REG_SZ, (const BYTE*)pszValue,
                                (lstrlenW(pszValue) + 1) * sizeof(WCHAR));
        if (lr != ERROR_SUCCESS)
            hr = HrFromRegError(lr);
    }
    __finally
    {
        if (phkey != NULL)
            *phkey = hkey;
        else if (hkey != NULL)
            RegCloseKey(hkey);
    }
    return hr;
}

// 76b8d7ab: a string value
static HRESULT SetValue(HKEY hkey, LPCWSTR pszName, LPCWSTR pszValue)
{
    LONG lr = RegSetValueExW(hkey, pszName, 0, REG_SZ, (const BYTE*)pszValue,
                             (lstrlenW(pszValue) + 1) * sizeof(WCHAR));
    return lr == ERROR_SUCCESS ? S_OK : HrFromRegError(lr);
}

// 76b8d7e3: a key and all under it (S_OK when it is not there to delete; the binary fails when it
// cannot be opened, HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) for one that does not exist)
static HRESULT DeleteKeyTree(HKEY hkeyParent, LPCWSTR pszKey)
{
    HKEY hkey = NULL;
    LONG lr = RegOpenKeyExW(hkeyParent, pszKey, 0, KEY_ALL_ACCESS, &hkey);
    if (lr == ERROR_SUCCESS)
    {
        for (;;)
        {
            WCHAR szSubKey[MAX_PATH + 5];
            DWORD cch = MAX_PATH + 1;
            FILETIME ft;
            if (RegEnumKeyExW(hkey, 0, szSubKey, &cch, NULL, NULL, NULL, &ft) != ERROR_SUCCESS)
                break;
            HRESULT hr = DeleteKeyTree(hkey, szSubKey);
            if (hr != S_OK)
            {
                lr = hr;
                goto Error;
            }
        }
        lr = RegDeleteKeyW(hkeyParent, pszKey);
        if (lr == ERROR_SUCCESS || lr == ERROR_FILE_NOT_FOUND)
        {
            RegCloseKey(hkey);
            return S_OK;
        }
        RegCloseKey(hkey);
        return E_FAIL;
    }
Error:
    if (hkey != NULL)
        RegCloseKey(hkey);
    return HrFromRegError(lr);
}

// 76b8d8ab (the binary returns what the type library's Release returns, not RegisterTypeLib's result;
// its callers ignore it)
static ULONG RegisterTypeLibOfFile(LPCWSTR pszTypeLib)
{
    ITypeLib* ptl = NULL;
    HRESULT hr = LoadTypeLib(pszTypeLib, &ptl);
    if (FAILED(hr))
        return hr;
    RegisterTypeLib(ptl, (LPOLESTR)pszTypeLib, NULL);
    return ptl->Release();
}

// 76b8d8df (the same: the result of Release)
static ULONG UnregisterTypeLibOfFile(LPCWSTR pszTypeLib)
{
    ITypeLib* ptl = NULL;
    HRESULT hr = LoadTypeLib(pszTypeLib, &ptl);
    if (FAILED(hr))
        return hr;
    TLIBATTR* ptla = NULL;
    if (SUCCEEDED(ptl->GetLibAttr(&ptla)))
    {
        UnRegisterTypeLib(ptla->guid, ptla->wMajorVerNum, ptla->wMinorVerNum, ptla->lcid, ptla->syskind);
        ptl->ReleaseTLibAttr(ptla);
    }
    return ptl->Release();
}

// 76b8d944: CLSID\{clsid} (the description), its AppID, InprocServer32 (dwServerType 1 or 2) or
// LocalServer32 (when a module is given) with the ThreadingModel, ProgID and
// VersionIndependentProgID with their HKCR keys (CLSID, CurVer)
static HRESULT RegisterClass(const ES_CLASS_REGISTRATION* pEntry, DWORD dwServerType, LPCWSTR pszModule,
                             LPCWSTR pszAppID)
{
    HRESULT hr;
    LPOLESTR pszCLSID = NULL;
    HKEY hkeyClass = NULL;

    if (pEntry->pclsid == NULL)
        return E_UNEXPECTED;
    hr = StringFromCLSID(*pEntry->pclsid, &pszCLSID);
    if (FAILED(hr))
        return hr;

    WCHAR szKey[48];
    lstrcpyW(szKey, L"CLSID\\");
    lstrcatW(szKey, pszCLSID);
    hr = SetKeyAndValue(HKEY_CLASSES_ROOT, szKey, pEntry->pszDescription, &hkeyClass);
    if (FAILED(hr))
        goto Done;

    if (pszAppID != NULL)
    {
        hr = SetValue(hkeyClass, L"AppID", pszAppID);
        if (FAILED(hr))
            goto Done;
    }

    if (dwServerType == 1 || dwServerType == 2 || pszModule != NULL)
    {
        HKEY hkeyServer = NULL;
        hr = SetKeyAndValue(hkeyClass, (dwServerType == 1 || dwServerType == 2) ? L"InprocServer32" :
                            L"LocalServer32", pszModule, &hkeyServer);
        if (SUCCEEDED(hr) && pEntry->pszThreadingModel != NULL)
            hr = SetValue(hkeyServer, L"ThreadingModel", pEntry->pszThreadingModel);
        if (hkeyServer != NULL)
            RegCloseKey(hkeyServer);
        if (FAILED(hr))
            goto Done;
    }

    if (pEntry->pszProgID != NULL)
    {
        hr = SetKeyAndValue(hkeyClass, L"ProgID", pEntry->pszProgID, NULL);
        if (FAILED(hr))
            goto Done;
        HKEY hkeyProgID = NULL;
        hr = SetKeyAndValue(HKEY_CLASSES_ROOT, pEntry->pszProgID, pEntry->pszDescription, &hkeyProgID);
        if (SUCCEEDED(hr))
            hr = SetKeyAndValue(hkeyProgID, L"CLSID", pszCLSID, NULL);
        if (hkeyProgID != NULL)
            RegCloseKey(hkeyProgID);
        if (FAILED(hr))
            goto Done;
    }

    if (pEntry->pszVersionIndependentProgID != NULL)
    {
        hr = SetKeyAndValue(hkeyClass, L"VersionIndependentProgID", pEntry->pszVersionIndependentProgID, NULL);
        if (FAILED(hr))
            goto Done;
        HKEY hkeyProgID = NULL;
        hr = SetKeyAndValue(HKEY_CLASSES_ROOT, pEntry->pszVersionIndependentProgID, pEntry->pszDescription,
                            &hkeyProgID);
        if (SUCCEEDED(hr))
            hr = SetKeyAndValue(hkeyProgID, L"CLSID", pszCLSID, NULL);
        if (SUCCEEDED(hr))
            hr = SetKeyAndValue(hkeyProgID, L"CurVer", pEntry->pszProgID, NULL);
        if (hkeyProgID != NULL)
            RegCloseKey(hkeyProgID);
    }

Done:
    CoTaskMemFree(pszCLSID);
    if (hkeyClass != NULL)
        RegCloseKey(hkeyClass);
    return hr;
}

// 76b8db56: CLSID\{clsid}, the version-independent ProgID and the ProgID, with all under them (it
// stops at the first that fails)
static HRESULT UnregisterClass(const ES_CLASS_REGISTRATION* pEntry)
{
    LPOLESTR pszCLSID = NULL;
    if (pEntry->pclsid == NULL)
        return E_UNEXPECTED;
    HRESULT hr = StringFromCLSID(*pEntry->pclsid, &pszCLSID);
    if (FAILED(hr))
        return hr;

    WCHAR szKey[48];
    lstrcpyW(szKey, L"CLSID\\");
    lstrcatW(szKey, pszCLSID);
    hr = DeleteKeyTree(HKEY_CLASSES_ROOT, szKey);
    if (SUCCEEDED(hr) && pEntry->pszVersionIndependentProgID != NULL)
        hr = DeleteKeyTree(HKEY_CLASSES_ROOT, pEntry->pszVersionIndependentProgID);
    if (SUCCEEDED(hr) && pEntry->pszProgID != NULL)
        hr = DeleteKeyTree(HKEY_CLASSES_ROOT, pEntry->pszProgID);
    CoTaskMemFree(pszCLSID);
    return hr;
}

// 76b8d6f6
CEsClassRegistrar::CEsClassRegistrar(const ES_CLASS_REGISTRATION* pTable, int cEntries)
    : m_pTable(pTable), m_cEntries(cEntries)
{
}

// 76b8dbea: every class of the table (the last failure, after trying them all)
static HRESULT RegisterClasses(const ES_CLASS_REGISTRATION* pTable, int cEntries, LPCWSTR pszModule,
                               DWORD dwServerType, LPCWSTR pszAppID)
{
    HRESULT hrResult = S_OK;
    for (int i = 0; i < cEntries; i++)
    {
        HRESULT hr = RegisterClass(&pTable[i], dwServerType, pszModule, pszAppID);
        if (FAILED(hr))
            hrResult = hr;
    }
    return hrResult;
}

// 76b8dc2c
static HRESULT UnregisterClasses(const ES_CLASS_REGISTRATION* pTable, int cEntries)
{
    HRESULT hrResult = S_OK;
    for (int i = 0; i < cEntries; i++)
    {
        HRESULT hr = UnregisterClass(&pTable[i]);
        if (FAILED(hr))
            hrResult = hr;
    }
    return hrResult;
}

// 76b8dc5d: AppID\{the first class} named pszAppIDName, with LocalService / RunAs when given and
// DllSurrogate "" for an in-process server (dwServerType 2) -- made only for those -- then the classes
// (with that AppID), then the type library of pszTypeLib when not NULL (its result is not kept)
HRESULT CEsClassRegistrar::Register(LPCWSTR pszModule, DWORD dwServerType, LPCWSTR pszAppIDName,
                                    LPCWSTR pszRunAs, LPCWSTR pszLocalService, LPCWSTR pszTypeLib)
{
    HRESULT hr = S_OK;
    LPOLESTR pszAppID = NULL;

    if (m_cEntries == 0)
        return E_FAIL;

    if (dwServerType == 2 || pszLocalService != NULL || pszRunAs != NULL)
    {
        if (m_pTable[0].pclsid == NULL)
            return E_UNEXPECTED;
        hr = StringFromCLSID(*m_pTable[0].pclsid, &pszAppID);
        if (FAILED(hr))
            return hr;

        WCHAR szKey[48];
        lstrcpyW(szKey, L"AppID\\");
        lstrcatW(szKey, pszAppID);
        HKEY hkeyAppID = NULL;
        hr = SetKeyAndValue(HKEY_CLASSES_ROOT, szKey, pszAppIDName, &hkeyAppID);
        if (SUCCEEDED(hr) && pszLocalService != NULL)
            hr = SetValue(hkeyAppID, L"LocalService", pszLocalService);
        if (SUCCEEDED(hr) && pszRunAs != NULL)
            hr = SetValue(hkeyAppID, L"RunAs", pszRunAs);
        if (FAILED(hr))
        {
            if (hkeyAppID != NULL)
                RegCloseKey(hkeyAppID);
            CoTaskMemFree(pszAppID);
            return hr;
        }
        if (dwServerType == 2)
            SetValue(hkeyAppID, L"DllSurrogate", L"");
        if (hkeyAppID != NULL)
            RegCloseKey(hkeyAppID);
    }

    hr = RegisterClasses(m_pTable, m_cEntries, pszModule, dwServerType, pszAppID);
    if (pszTypeLib != NULL)
        RegisterTypeLibOfFile(pszTypeLib);
    CoTaskMemFree(pszAppID);
    return hr;
}

// 76b8dd8f: the AppID of the first class (whatever happens), the classes, and the type library of
// pszModule when pszTypeLib is not NULL
HRESULT CEsClassRegistrar::Unregister(LPCWSTR pszModule, DWORD /*dwServerType*/, LPCWSTR pszTypeLib)
{
    if (m_cEntries == 0)
        return E_FAIL;
    if (m_pTable[0].pclsid == NULL)
        return E_UNEXPECTED;

    LPOLESTR pszAppID = NULL;
    HRESULT hr = StringFromCLSID(*m_pTable[0].pclsid, &pszAppID);
    if (SUCCEEDED(hr))
    {
        WCHAR szKey[48];
        lstrcpyW(szKey, L"AppID\\");
        lstrcatW(szKey, pszAppID);
        DeleteKeyTree(HKEY_CLASSES_ROOT, szKey);
        hr = UnregisterClasses(m_pTable, m_cEntries);
        if (pszTypeLib != NULL)
            UnregisterTypeLibOfFile(pszModule);
    }
    CoTaskMemFree(pszAppID);
    return hr;
}
