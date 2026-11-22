//
// typeinfo.cpp: the type information es.dll needs (shared\typeinfo.cpp of es.dll's tree): that of its
// own type library, for the IDispatch of its objects, and the type library an interface is
// registered with, for the firing agent. Written after es.dll of XP SP1 (76b8c809, 76b8c8ab).
//

#include "es.h"

static CSemExclusive s_semTypeLib;          // 76ba025c
// es.dll's type library, loaded at the first use and released when the DLL unloads (76b8c7e8)
static struct CTypeLibHolder
{
    ITypeLib* p;
    ~CTypeLibHolder() { if (p != NULL) p->Release(); }
} s_typeLib;                                // 76ba0258
#define s_pTypeLib s_typeLib.p

// 76b8c809
HRESULT EsGetTypeInfoOfGuid(REFGUID guid, ITypeInfo** ppTypeInfo)
{
    HRESULT hr = S_OK;
    ES_CHECK_PTR(ppTypeInfo, ES_CAT_TIER1);

    s_semTypeLib.Lock();
    if (s_pTypeLib == NULL)
    {
        WCHAR szPath[MAX_PATH + 1];
        if (GetModuleFileNameW(g_hModule, szPath, MAX_PATH + 1) == 0)
            ES_FAIL_WIN32("GetModuleFileName", ES_CAT_TIER2);
        hr = LoadTypeLib(szPath, &s_pTypeLib);
    }
    s_semTypeLib.UnLock();

    if (SUCCEEDED(hr))
        hr = s_pTypeLib->GetTypeInfoOfGuid(guid, ppTypeInfo);
    return hr;
}

// the hexadecimal number of a version string up to '.' or its end
static const WCHAR* ParseHexVersion(const WCHAR* p, ULONG* pul)
{
    ULONG ul = 0;
    for (; *p != L'\0' && *p != L'.'; p++)
    {
        ul <<= 4;
        if (*p <= L'9')
            ul += *p - L'0';
        else if (*p <= L'F')
            ul += *p - L'A' + 10;
        else
            ul += *p - L'a' + 10;
    }
    *pul = ul;
    return p;
}

// 76b8c8ab
HRESULT EsLoadTypeLibOfInterface(LPCWSTR pszIID, ITypeLib** pptl)
{
    HRESULT hr = S_OK;
    HKEY hkey = NULL;
    __try
    {
        WCHAR szKey[66];
        lstrcpyW(szKey, L"Interface\\");
        lstrcatW(szKey, pszIID);
        lstrcatW(szKey, L"\\TypeLib");
        if (RegOpenKeyW(HKEY_CLASSES_ROOT, szKey, &hkey) != ERROR_SUCCESS)
        {
            hr = TYPE_E_LIBNOTREGISTERED;
            __leave;
        }

        WCHAR szLibID[39];
        DWORD cb = sizeof(szLibID);     // 0x4e
        if (RegQueryValueExW(hkey, NULL, NULL, NULL, (BYTE*)szLibID, &cb) != ERROR_SUCCESS)
        {
            hr = TYPE_E_LIBNOTREGISTERED;
            __leave;
        }
        GUID libid;
        hr = CLSIDFromString(szLibID, &libid);
        if (FAILED(hr))
            __leave;

        WCHAR szVersion[10];
        cb = sizeof(szVersion);
        if (RegQueryValueExW(hkey, L"Version", NULL, NULL, (BYTE*)szVersion, &cb) != ERROR_SUCCESS)
        {
            hr = TYPE_E_LIBNOTREGISTERED;
            __leave;
        }
        ULONG ulMajor = 0, ulMinor = 0;
        const WCHAR* p = ParseHexVersion(szVersion, &ulMajor);
        if (*p == L'.')
            ParseHexVersion(p + 1, &ulMinor);

        // the library of the neutral locale, else of English
        hr = LoadRegTypeLib(libid, (WORD)ulMajor, (WORD)ulMinor, 0, pptl);
        if (FAILED(hr))
            hr = LoadRegTypeLib(libid, (WORD)ulMajor, (WORD)ulMinor, 9, pptl);
    }
    __finally
    {
        if (hkey != NULL)
            RegCloseKey(hkey);
    }
    return hr;
}
