//
// security.cpp: the caller checks of the tier 1 objects of COM+ Events (tier1\security.cpp of the
// original tree; es.dll of XP SP1 76b86bc6-76b86d0b). See security.h.
//
// Reconstructed from the x86 es.dll of the SP1 CD; no tree has the source.
//

#include "es.h"
#include "security.h"

// 76b86bc6
BOOL IsCallerAdministrator(void)
{
    HANDLE hToken = NULL;

    if (!OpenThreadToken(GetCurrentThread(), TOKEN_QUERY, TRUE, &hToken) &&
        !OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hToken)) {
        if (hToken != NULL)
            CloseHandle(hToken);
        return FALSE;
    }

    BOOL fAdmin = EsIsAdministrator(hToken);
    if (hToken != NULL)
        CloseHandle(hToken);
    return fAdmin;
}

// 76b86c30
LPWSTR GetCurrentUserSid(void)
{
    LPWSTR pszSid;

    if (g_dwPlatformId == VER_PLATFORM_WIN32_NT) {
        HANDLE hToken = NULL;

        if (!OpenThreadToken(GetCurrentThread(), TOKEN_QUERY, TRUE, &hToken) &&
            !OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hToken)) {
            if (hToken != NULL)
                CloseHandle(hToken);
            return NULL;
        }

        pszSid = EsGetTokenUserSidString(hToken);
        if (hToken != NULL)
            CloseHandle(hToken);
    } else {
        WCHAR szUser[0x101];
        DWORD cchUser = 0x101;

        szUser[0] = 0;
        if (!GetUserNameW(szUser, &cchUser))
            EsLogEventWin32(ES_CAT_TIER1, 0x80001103, GetLastError(), 1, L"GetUserName");

        pszSid = EsStrDup(szUser);
        ES_CHECK_ALLOC(pszSid, ES_CAT_TIER1);
    }
    return pszSid;
}
