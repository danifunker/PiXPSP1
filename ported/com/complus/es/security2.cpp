//
// security2.cpp: the callers of the event system of tier 2 (tier2\security.cpp of the original tree):
// who calls (the token of the client COM impersonates), what it may do with an object (its owner and
// the administrators may remove and change it), the proxy blankets that cloak the caller, and the
// check of low memory of the notification thread.
//
// Reconstructed from es.dll of XP SP1 (76b93c25-76b93f7b; no tree has the source).
//

#include "es.h"
#include "tier2.h"

// 76b93c25: the token of the caller (impersonated); the failure of CoImpersonateClient as it is
HRESULT EsGetCallerToken(HANDLE* phToken)
{
    HRESULT hr = CoImpersonateClient();
    if (FAILED(hr))
        return hr;
    BOOL fOk = OpenThreadToken(GetCurrentThread(), TOKEN_QUERY, TRUE, phToken);
    CoRevertToSelf();
    if (!fOk)
        ES_FAIL_WIN32("OpenThreadToken", ES_CAT_TIER2);
    return S_OK;
}

// 76b93c6a: the caller is the user of pszSid (always on Windows 9x)
bool EsIsCallerUser(LPCWSTR pszSid)
{
    if (g_dwPlatformId != VER_PLATFORM_WIN32_NT)
        return true;

    bool fUser = false;
    HANDLE hToken = NULL;
    __try
    {
        if (SUCCEEDED(EsGetCallerToken(&hToken)))
        {
            LPWSTR pszCaller = EsGetTokenUserSidString(hToken);
            if (pszCaller == NULL)
                ES_FAILFAST(ES_MSG_INTERNAL_ERROR, ES_CAT_TIER2);
            fUser = (lstrcmpW(pszCaller, pszSid) == 0);
            g_pMalloc->Free(pszCaller);
        }
    }
    __finally
    {
        CloseHandle(hToken);
    }
    return fUser;
}

// 76b93d02: may the caller do dwAccess (ES_ACCESS_*) to an object of pszOwnerSid? Removing and
// modifying need the owner or an administrator (no owner: only an administrator); the rest, and a
// caller whose token cannot be had (an in-process call), always may.
bool EsIsCallerAllowed(DWORD dwAccess, LPCWSTR pszOwnerSid)
{
    if (g_dwPlatformId != VER_PLATFORM_WIN32_NT)
        return true;

    bool fAllowed = false;
    HANDLE hToken = NULL;
    __try
    {
        EsGetCallerToken(&hToken);
        if (hToken == NULL || !((BYTE)dwAccess & (ES_ACCESS_REMOVE | ES_ACCESS_MODIFY)) ||
            EsIsAdministrator(hToken))
        {
            fAllowed = true;
        }
        else if (pszOwnerSid != NULL)
        {
            LPWSTR pszCaller = EsGetTokenUserSidString(hToken);
            if (pszCaller == NULL)
                ES_FAILFAST(ES_MSG_INTERNAL_ERROR, ES_CAT_TIER2);
            if (lstrcmpW(pszCaller, pszOwnerSid) == 0)
                fAllowed = true;
            g_pMalloc->Free(pszCaller);
        }
    }
    __finally
    {
        CloseHandle(hToken);
    }
    return fAllowed;
}

// 76b93db4: while impersonating the caller, gives a proxy (and its IUnknown) the default blanket
// with dwCapabilities (cloaking), or without them when the proxy refuses; S_OK for an object that is
// no proxy and for a caller not in a call (RPC_E_CALL_COMPLETE)
HRESULT EsSetCloakingBlanket(IUnknown* punk, DWORD dwCapabilities)
{
    IUnknown* punkIdentity = NULL;
    HRESULT hr = CoImpersonateClient();
    if (FAILED(hr))
    {
        if (hr == RPC_E_CALL_COMPLETE)
            hr = S_OK;
        return hr;
    }

    HRESULT hrBlanket = CoSetProxyBlanket(punk, RPC_C_AUTHN_DEFAULT, RPC_C_AUTHZ_DEFAULT,
                                          COLE_DEFAULT_PRINCIPAL, RPC_C_AUTHN_LEVEL_DEFAULT,
                                          RPC_C_IMP_LEVEL_DEFAULT, COLE_DEFAULT_AUTHINFO,
                                          dwCapabilities);
    if (hrBlanket == E_NOINTERFACE)
    {
        hr = S_OK;
    }
    else
    {
        if (FAILED(hrBlanket))
        {
            hrBlanket = CoSetProxyBlanket(punk, RPC_C_AUTHN_DEFAULT, RPC_C_AUTHZ_DEFAULT,
                                          COLE_DEFAULT_PRINCIPAL, RPC_C_AUTHN_LEVEL_DEFAULT,
                                          RPC_C_IMP_LEVEL_DEFAULT, COLE_DEFAULT_AUTHINFO,
                                          EOAC_NONE);
            if (FAILED(hrBlanket))
                ES_FAIL_HR(hrBlanket, ES_CAT_TIER2);
        }
        hrBlanket = punk->QueryInterface(IID_IUnknown, (void**)&punkIdentity);
        if (FAILED(hrBlanket))
            ES_FAIL_HR(hrBlanket, 0x36);
        hr = CoSetProxyBlanket(punkIdentity, RPC_C_AUTHN_DEFAULT, RPC_C_AUTHZ_DEFAULT,
                               COLE_DEFAULT_PRINCIPAL, RPC_C_AUTHN_LEVEL_DEFAULT,
                               RPC_C_IMP_LEVEL_DEFAULT, COLE_DEFAULT_AUTHINFO, dwCapabilities);
        if (FAILED(hr))
        {
            hr = CoSetProxyBlanket(punkIdentity, RPC_C_AUTHN_DEFAULT, RPC_C_AUTHZ_DEFAULT,
                                   COLE_DEFAULT_PRINCIPAL, RPC_C_AUTHN_LEVEL_DEFAULT,
                                   RPC_C_IMP_LEVEL_DEFAULT, COLE_DEFAULT_AUTHINFO, EOAC_NONE);
            if (FAILED(hr))
                ES_FAIL_HR(hr, ES_CAT_TIER2);
        }
        punkIdentity->Release();
    }
    CoRevertToSelf();
    return hr;
}

// 76b93ec1 (no __FILE__ of its own; it is the last function before notify.cpp's): the page file is
// short when less than a twentieth of it is free and an allocation of twice that fails. Checked at
// most once a second (a failing check is not remembered).
static DWORD s_dwLastMemoryCheck;                                       // 76ba0310

BOOL EsIsLowOnMemory(void)
{
    DWORD dwNow = GetTickCount();
    MEMORYSTATUSEX ms;

    memset(&ms, 0, sizeof(ms));
    ms.dwLength = sizeof(ms);
    if (dwNow - s_dwLastMemoryCheck < 1000)
        return FALSE;
    if (!GlobalMemoryStatusEx(&ms))
        return FALSE;
    if (ms.ullAvailPageFile < ms.ullTotalPageFile / 20)
    {
        Sleep(0);
        HGLOBAL h = GlobalAlloc(GMEM_FIXED, (DWORD)ms.ullAvailPageFile * 2);   // (32-bit, as the binary)
        if (h == NULL)
        {
            if (!GlobalMemoryStatusEx(&ms))
                return FALSE;
            if (ms.ullAvailPageFile < ms.ullTotalPageFile / 20)
                return TRUE;
        }
        else
        {
            GlobalFree(h);
        }
    }
    s_dwLastMemoryCheck = dwNow;
    return FALSE;
}
