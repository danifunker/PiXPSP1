//
// sectools.cpp: the security helpers of COM+ Events (shared\sectools.cpp of es.dll's tree): the SIDs
// of LocalSystem and of the Administrators, the security descriptor of the event system's registry
// store, the checks of a token, a SID as a string, and the Terminal Services session of a user.
// Written after es.dll of XP SP1 (76b8ccbc-76b8d6f6, the static SIDs at 76ba029c / 76ba02a0).
//

#include "es.h"
#include <wtsapi32.h>

// ---- the well-known SIDs (made by the static initializers, freed at unload) --------------------------

static SID_IDENTIFIER_AUTHORITY s_NtAuthority = SECURITY_NT_AUTHORITY;      // 76b9fe10

class CEsSid
{
public:
    // 76b8ccbc
    CEsSid(SID_IDENTIFIER_AUTHORITY* pAuthority, DWORD dwSub0)
    {
        m_psid = NULL;
        if (!AllocateAndInitializeSid(pAuthority, 1, dwSub0, 0, 0, 0, 0, 0, 0, 0, &m_psid))
            m_psid = NULL;
    }
    // 76b8cce9
    CEsSid(SID_IDENTIFIER_AUTHORITY* pAuthority, DWORD dwSub0, DWORD dwSub1)
    {
        m_psid = NULL;
        if (!AllocateAndInitializeSid(pAuthority, 2, dwSub0, dwSub1, 0, 0, 0, 0, 0, 0, &m_psid))
            m_psid = NULL;
    }
    ~CEsSid()
    {
        if (m_psid != NULL)
            FreeSid(m_psid);
    }
    PSID m_psid;
};

static CEsSid s_sidLocalSystem(&s_NtAuthority, SECURITY_LOCAL_SYSTEM_RID);                  // 76ba02a0
static CEsSid s_sidAdministrators(&s_NtAuthority, SECURITY_BUILTIN_DOMAIN_RID,
                                  DOMAIN_ALIAS_RID_ADMINS);                                   // 76ba029c

// ---- the security descriptor of the store -------------------------------------------------------------

PSECURITY_DESCRIPTOR g_pEsSecurityDescriptor;   // 76ba028c: the DACL (malloc'ed; DllMain frees it)
static SECURITY_DESCRIPTOR s_sdEventSystem;     // 76ba0278
SECURITY_ATTRIBUTES g_saEventSystem;            // 76ba0290

// 76b8cd19: an absolute descriptor of an owner, a group and a DACL, no SACL
static HRESULT InitAbsoluteSecurityDescriptor(PSECURITY_DESCRIPTOR psd, PSID psidOwner, PSID psidGroup,
                                              PACL pDacl)
{
    if (!InitializeSecurityDescriptor(psd, SECURITY_DESCRIPTOR_REVISION))
        return E_UNEXPECTED;
    if (!SetSecurityDescriptorOwner(psd, psidOwner, TRUE) ||
        !SetSecurityDescriptorGroup(psd, psidGroup, TRUE) ||
        !SetSecurityDescriptorSacl(psd, FALSE, NULL, FALSE))
        return E_UNEXPECTED;
    return SetSecurityDescriptorDacl(psd, TRUE, pDacl, FALSE) ? S_OK : E_UNEXPECTED;
}

// 76b8d520: LocalSystem and the Administrators have all access (KEY_ALL_ACCESS), the owner and the
// group are the Administrators. g_pEsSecurityDescriptor is the ACL (the binary's name for it is lost;
// what it keeps there is the DACL the descriptor points to).
HRESULT EsInitSecurityDescriptor(void)
{
    DWORD cbAcl = GetLengthSid(s_sidLocalSystem.m_psid) + sizeof(ACCESS_ALLOWED_ACE) - sizeof(DWORD) +
                  GetLengthSid(s_sidAdministrators.m_psid) + sizeof(ACCESS_ALLOWED_ACE) - sizeof(DWORD) +
                  sizeof(ACL);
    PACL pAcl = (PACL)malloc(cbAcl);
    g_pEsSecurityDescriptor = pAcl;
    if (pAcl == NULL)
        return E_OUTOFMEMORY;

    if (!InitializeAcl(pAcl, cbAcl, ACL_REVISION) ||
        !AddAccessAllowedAce(pAcl, ACL_REVISION, KEY_ALL_ACCESS, s_sidLocalSystem.m_psid) ||
        !AddAccessAllowedAce(pAcl, ACL_REVISION, KEY_ALL_ACCESS, s_sidAdministrators.m_psid) ||
        FAILED(InitAbsoluteSecurityDescriptor(&s_sdEventSystem, s_sidAdministrators.m_psid,
                                              s_sidAdministrators.m_psid, pAcl)))
        return E_UNEXPECTED;

    g_saEventSystem.bInheritHandle = FALSE;
    g_saEventSystem.nLength = GetSecurityDescriptorLength(&s_sdEventSystem);    // the binary's value
    g_saEventSystem.lpSecurityDescriptor = &s_sdEventSystem;
    return S_OK;
}

// ---- tokens ---------------------------------------------------------------------------------------

// 76b8cd86: the token has the Administrators group enabled... the binary tests SE_GROUP_ENABLED_BY_DEFAULT's
// neighbour, SE_GROUP_ENABLED (4) of each group, and compares the SID
bool EsIsAdministrator(HANDLE hToken)
{
    DWORD cb = 0;
    GetTokenInformation(hToken, TokenGroups, NULL, 0, &cb);
    ES_ASSERT(GetLastError() == 122L, ES_CAT_TIER1);       // ERROR_INSUFFICIENT_BUFFER
    TOKEN_GROUPS* ptg = (TOKEN_GROUPS*)_alloca((cb + 3) & ~3);
    if (GetTokenInformation(hToken, TokenGroups, ptg, cb, &cb) && s_sidAdministrators.m_psid != NULL)
    {
        for (DWORD i = 0; i < ptg->GroupCount; i++)
        {
            if ((ptg->Groups[i].Attributes & SE_GROUP_ENABLED) &&
                EqualSid(ptg->Groups[i].Sid, s_sidAdministrators.m_psid))
                return true;
        }
    }
    return false;
}

// 76b8ce28: the token's user is LocalSystem
bool EsIsLocalSystem(HANDLE hToken)
{
    DWORD cb = 0;
    GetTokenInformation(hToken, TokenUser, NULL, 0, &cb);
    ES_ASSERT(GetLastError() == 122L, ES_CAT_TIER1);
    TOKEN_USER* ptu = (TOKEN_USER*)_alloca((cb + 3) & ~3);
    if (!GetTokenInformation(hToken, TokenUser, ptu, cb, &cb))
        return false;
    if (s_sidLocalSystem.m_psid == NULL)
        return false;
    return EqualSid(ptu->User.Sid, s_sidLocalSystem.m_psid) != FALSE;
}

// 76b8ceaf: a SID as "S-1-5-21-..." (the authority in hexadecimal when it does not fit 32 bits);
// *pcch the characters it needs (ERROR_INSUFFICIENT_BUFFER when the buffer is shorter)
static BOOL SidToString(PSID psid, LPWSTR psz, DWORD* pcch)
{
    if (!IsValidSid(psid))
        return FALSE;
    PSID_IDENTIFIER_AUTHORITY pia = GetSidIdentifierAuthority(psid);
    DWORD cSub = *GetSidSubAuthorityCount(psid);
    DWORD cchNeeded = cSub * 12 + 0x1c;
    if (*pcch < cchNeeded)
    {
        *pcch = cchNeeded;
        SetLastError(ERROR_INSUFFICIENT_BUFFER);
        return FALSE;
    }

    int cch = wsprintfW(psz, L"S-%lu-", SID_REVISION);
    if (pia->Value[0] == 0 && pia->Value[1] == 0)
        cch += wsprintfW(psz + lstrlenW(psz), L"%lu",
                         ((ULONG)pia->Value[2] << 24) + ((ULONG)pia->Value[3] << 16) +
                         ((ULONG)pia->Value[4] << 8) + (ULONG)pia->Value[5]);
    else
        cch += wsprintfW(psz + lstrlenW(psz), L"0x%02hx%02hx%02hx%02hx%02hx%02hx",
                         (USHORT)pia->Value[0], (USHORT)pia->Value[1], (USHORT)pia->Value[2],
                         (USHORT)pia->Value[3], (USHORT)pia->Value[4], (USHORT)pia->Value[5]);
    for (DWORD i = 0; i < cSub; i++)
        cch += wsprintfW(psz + cch, L"-%lu", *GetSidSubAuthority(psid, i));
    return TRUE;
}

// (the binary's name of the platform id, which its assertion keeps)
#define g_platformID g_dwPlatformId

// 76b8d5e0: the SID of the token's user as a string, on the COM task allocator (NT only)
LPWSTR EsGetTokenUserSidString(HANDLE hToken)
{
    ES_ASSERT(g_platformID == 2, ES_CAT_TIER1);
    DWORD cb = 0;
    GetTokenInformation(hToken, TokenUser, NULL, 0, &cb);
    ES_ASSERT(GetLastError() == 122L, ES_CAT_TIER1);
    TOKEN_USER* ptu = (TOKEN_USER*)_alloca((cb + 3) & ~3);
    if (!GetTokenInformation(hToken, TokenUser, ptu, cb, &cb))
        ES_FAIL_WIN32("GetTokenInformation", ES_CAT_TIER1);

    DWORD cch = 0;
    SidToString(ptu->User.Sid, NULL, &cch);
    ES_ASSERT(GetLastError() == 122L, ES_CAT_TIER1);
    LPWSTR psz = (LPWSTR)CoTaskMemAlloc(cch * sizeof(WCHAR));
    ES_CHECK_ALLOC(psz, ES_CAT_TIER1);
    if (!SidToString(ptu->User.Sid, psz, &cch))
        ES_FAIL_WIN32("GetTokenInformation", ES_CAT_TIER1);   // the binary's text for this call too
    return psz;
}

// ---- sessions -----------------------------------------------------------------------------------------

// 76b8cfca: the account "DOMAIN\user" of a SID string (the SID string itself when it has no account);
// the binary parses the string itself: the authority as one byte, at most 8 sub-authorities
static HRESULT SidStringToAccountName(LPCWSTR pszSid, LPWSTR pszAccount, DWORD /*cbAccount*/)
{
    LPCWSTR p = pszSid;
    if (*p == L's' || *p == L'S')
        p++;
    if (*p != L'-')
        return E_INVALIDARG;
    p++;
    if (*p != L'1')
        return E_INVALIDARG;
    p++;
    if (*p != L'-')
        return E_INVALIDARG;
    p++;

    SID_IDENTIFIER_AUTHORITY ia = { 0 };
    LPWSTR pEnd;
    ia.Value[5] = (BYTE)wcstoul(p, &pEnd, 10);
    p = pEnd;
    if (*p != L'-')
        return E_INVALIDARG;
    p++;

    DWORD rgSub[8] = { 0 };
    BYTE cSub = 0;
    for (;;)
    {
        rgSub[cSub++] = wcstoul(p, &pEnd, 10);
        p = pEnd;
        if (*p == L'\0')
            break;
        if (*p != L'-')
            return E_INVALIDARG;
        p++;
        if (cSub == 8)
            return E_FAIL;
    }

    PSID psid = NULL;
    if (!AllocateAndInitializeSid(&ia, cSub, rgSub[0], rgSub[1], rgSub[2], rgSub[3], rgSub[4], rgSub[5],
                                  rgSub[6], rgSub[7], &psid))
    {
        DWORD dw = GetLastError();
        return (LONG)dw <= 0 ? (HRESULT)dw : HRESULT_FROM_WIN32(dw);
    }

    HRESULT hr = S_OK;
    // (the binary passes 0x800 as both counts of characters for buffers of 0x800 bytes)
    DWORD cchName = 0x800, cchDomain = 0x800;
    LPWSTR pszName = (LPWSTR)CoTaskMemAlloc(0x800);
    LPWSTR pszDomain = NULL;
    if (pszName == NULL)
        hr = E_OUTOFMEMORY;
    else if ((pszDomain = (LPWSTR)CoTaskMemAlloc(0x800)) == NULL)
        hr = E_OUTOFMEMORY;
    else
    {
        SID_NAME_USE use;
        if (!LookupAccountSidW(NULL, psid, pszName, &cchName, pszDomain, &cchDomain, &use))
            wcscpy(pszAccount, pszSid);
        else
        {
            pszAccount[0] = L'\0';
            if (cchDomain > 0)
            {
                wcscat(pszAccount, pszDomain);
                wcscat(pszAccount, L"\\");
            }
            wcscat(pszAccount, pszName);
        }
    }
    FreeSid(psid);
    if (pszDomain != NULL)
        CoTaskMemFree(pszDomain);
    CoTaskMemFree(pszName);
    return hr;
}

// 76b8d1b4: the user of session *pdwSessionId is pszAccount ("DOMAIN\user", case-insensitive):
// *pbMatches TRUE and *pdwSessionId its session id
static HRESULT SessionUserMatches(LPCWSTR pszAccount, HANDLE hServer, DWORD* pdwSessionId, BOOL* pbMatches)
{
    ES_ASSERT((0 != pszAccount), ES_CAT_AGENT);
    ES_ASSERT((0 != pdwSessionId), ES_CAT_AGENT);
    ES_ASSERT((0 != pbMatches), ES_CAT_AGENT);

    HRESULT hr = S_OK;
    LPWSTR pszDomain = NULL, pszUser = NULL, pszAll = NULL;
    DWORD* pdwId = NULL;
    DWORD cbDomain = 0, cbUser = 0, cbId = 0;
    *pbMatches = FALSE;

    if (!g_pfnWTSQuerySessionInformationW(hServer, *pdwSessionId, 7 /*WTSDomainName*/, &pszDomain, &cbDomain) ||
        !g_pfnWTSQuerySessionInformationW(hServer, *pdwSessionId, 5 /*WTSUserName*/, &pszUser, &cbUser))
    {
        hr = HRESULT_FROM_WIN32(GetLastError());
    }
    else if ((pszAll = (LPWSTR)CoTaskMemAlloc((cbUser + cbDomain) * 2 + 4)) == NULL)
        hr = E_OUTOFMEMORY;
    else
    {
        pszAll[0] = L'\0';
        wcscat(pszAll, pszDomain);
        wcscat(pszAll, L"\\");
        wcscat(pszAll, pszUser);
        if (_wcsicmp(pszAll, pszAccount) == 0)
        {
            if (!g_pfnWTSQuerySessionInformationW(hServer, *pdwSessionId, 4 /*WTSSessionId*/,
                                                  (LPWSTR*)&pdwId, &cbId))
            {
                DWORD dw = GetLastError();
                hr = (LONG)dw <= 0 ? (HRESULT)dw : HRESULT_FROM_WIN32(dw);
            }
            else
            {
                *pdwSessionId = *pdwId;
                *pbMatches = TRUE;
            }
        }
    }

    if (pdwId != NULL)
        g_pfnWTSFreeMemory(pdwId);
    if (pszUser != NULL)
        g_pfnWTSFreeMemory(pszUser);
    if (pszDomain != NULL)
        g_pfnWTSFreeMemory(pszDomain);
    if (pszAll != NULL)
        CoTaskMemFree(pszAll);
    return hr;
}

// 76b8d34a: the session of the logged-on user of a SID string: *pbValidSessionId and *pdwSessionId
// (-1 when none); EVENT_E_PER_USER_SID_NOT_LOGGED_ON when no session of the local server has that
// user; S_OK with *pbValidSessionId FALSE when wtsapi32.dll is not there
HRESULT EsGetUserSessionId(LPCWSTR pszSid, BOOL* pbValidSessionId, DWORD* pdwSessionId)
{
    HRESULT hr = S_OK;
    HANDLE hServer = NULL;
    WTS_SESSION_INFOW* pSessions = NULL;
    DWORD cSessions = 0;
    WCHAR szComputer[MAX_COMPUTERNAME_LENGTH + 1];
    DWORD cchComputer = 0x10;

    ES_ASSERT((0 != pbValidSessionId), ES_CAT_AGENT);
    ES_ASSERT((0 != pdwSessionId), ES_CAT_AGENT);
    *pdwSessionId = (DWORD)-1;
    *pbValidSessionId = FALSE;

    if (g_pfnWTSOpenServerW == NULL || g_pfnWTSEnumerateSessionsW == NULL ||
        g_pfnWTSQuerySessionInformationW == NULL || g_pfnWTSCloseServer == NULL ||
        g_pfnWTSFreeMemory == NULL)
        return S_OK;

    LPWSTR pszAccount = (LPWSTR)CoTaskMemAlloc(0x800);
    if (pszAccount == NULL)
        return E_OUTOFMEMORY;

    hr = SidStringToAccountName(pszSid, pszAccount, 0x800);
    if (SUCCEEDED(hr))
    {
        DWORD dwSession;
        if (!GetComputerNameW(szComputer, &cchComputer) ||
            (hServer = g_pfnWTSOpenServerW(szComputer)) == NULL)
        {
            DWORD dw = GetLastError();
            hr = (LONG)dw <= 0 ? (HRESULT)dw : HRESULT_FROM_WIN32(dw);
        }
        else
        {
            // first the console's (the binary passes -1: the session of the caller)
            dwSession = (DWORD)-1;
            hr = SessionUserMatches(pszAccount, hServer, &dwSession, pbValidSessionId);
            if (SUCCEEDED(hr) && *pbValidSessionId)
                *pdwSessionId = dwSession;
        }
        if (SUCCEEDED(hr) && !*pbValidSessionId)
        {
            // then every session of the server
            if (!g_pfnWTSEnumerateSessionsW(hServer, 0, 1, (PVOID*)&pSessions, &cSessions))
            {
                DWORD dw = GetLastError();
                hr = (LONG)dw <= 0 ? (HRESULT)dw : HRESULT_FROM_WIN32(dw);
            }
            else
            {
                for (DWORD i = 0; i < cSessions; i++)
                {
                    dwSession = pSessions[i].SessionId;
                    hr = SessionUserMatches(pszAccount, hServer, &dwSession, pbValidSessionId);
                    if (FAILED(hr))
                        break;
                    if (*pbValidSessionId)
                    {
                        *pdwSessionId = dwSession;
                        break;
                    }
                }
                if (SUCCEEDED(hr) && !*pbValidSessionId)
                    hr = EVENT_E_PER_USER_SID_NOT_LOGGED_ON;
            }
        }
    }

    CoTaskMemFree(pszAccount);
    if (pSessions != NULL)
        g_pfnWTSFreeMemory(pSessions);
    if (hServer != NULL)
        g_pfnWTSCloseServer(hServer);
    return hr;
}
