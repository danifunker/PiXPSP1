//
// machaddr.cpp: the names of this machine (CMachineAddress of esshared.h): its NetBIOS name, its DNS
// name and aliases and its IP addresses, by which the firing agent knows that a subscription's
// MachineName is this machine. COM+ util's machaddr (shared\util of the COM+ tree, machaddr.obj of
// util.lib), linked into es.dll; written after es.dll of XP SP1 (76b9750e-76b978f3).
//

#include "es.h"
#include <winsock.h>

// the IP addresses: their count, their strings (16 characters each at most)
struct ES_MACHINE_ADDRESSES
{
    DWORD cAddresses;
    LPWSTR* ppszAddresses;
    // the pointers, then the strings
};

// 76b9750e
CMachineAddress::CMachineAddress()
{
    m_szComputerName[0] = L'\0';
    m_pszDnsName = NULL;
    m_ppszAliases = NULL;
    m_pAddresses = NULL;
    InitializeCriticalSection(&m_cs);
    m_fInitialized = FALSE;
}

// 76b97530 (the binary gives GetComputerNameW 0x20 characters for its buffer of 0x20 bytes; a NetBIOS
// name has at most 15)
static void GetNetBiosName(LPWSTR pszName)
{
    DWORD cch = 0x20;
    GetComputerNameW(pszName, &cch);
}

// 76b97548: the DNS aliases of the host, a NULL-terminated array of strings in one block
static LPWSTR* MakeAliases(hostent* phe)
{
    if (phe->h_aliases == NULL)
        return NULL;
    int cAliases = 0;
    int cb = 0;
    for (; phe->h_aliases[cAliases] != NULL; cAliases++)
        cb += lstrlenA(phe->h_aliases[cAliases]) * sizeof(WCHAR) + sizeof(WCHAR);
    if (cAliases == 0)
        return NULL;
    LPWSTR* ppsz = (LPWSTR*)CoTaskMemAlloc(cAliases * sizeof(LPWSTR) + cb + sizeof(LPWSTR));
    if (ppsz == NULL)
        return NULL;
    LPWSTR psz = (LPWSTR)(ppsz + cAliases + 1);
    for (int i = 0; i < cAliases; i++)
    {
        MultiByteToWideChar(CP_ACP, 0, phe->h_aliases[i], -1, psz, 0x100);
        ppsz[i] = psz;
        psz += wcslen(psz) + 1;
    }
    ppsz[cAliases] = NULL;
    return ppsz;
}

// 76b975fe: the IP addresses of the host but 127.0.0.1 (ERROR_INVALID_... 0x6b9 when the host has no
// name or no entry)
static DWORD GetAddresses(ES_MACHINE_ADDRESSES** ppAddresses)
{
    char szHost[0x100];
    if (gethostname(szHost, sizeof(szHost)) != 0)
        return 0x6b9;
    hostent* phe = gethostbyname(szHost);
    if (phe == NULL)
        return 0x6b9;

    DWORD cAddresses = 0, cEntries = 0;
    for (; phe->h_addr_list[cEntries] != NULL; cEntries++)
    {
        if (lstrcmpA(inet_ntoa(*(in_addr*)phe->h_addr_list[cEntries]), "127.0.0.1") != 0)
            cAddresses++;
    }

    ES_MACHINE_ADDRESSES* pa = (ES_MACHINE_ADDRESSES*)CoTaskMemAlloc(8 + cAddresses * 36);
    if (pa == NULL)
        return ERROR_OUTOFMEMORY;
    pa->cAddresses = 0;
    pa->ppszAddresses = NULL;
    if (cAddresses > 0)
    {
        pa->ppszAddresses = (LPWSTR*)(pa + 1);
        pa->ppszAddresses[0] = (LPWSTR)(pa->ppszAddresses + cAddresses);
        for (DWORD i = 0; i < cEntries && phe->h_addr_list[i] != NULL; i++)
        {
            const char* pszAddress = inet_ntoa(*(in_addr*)phe->h_addr_list[i]);
            if (lstrcmpA(pszAddress, "127.0.0.1") == 0)
                continue;
            DWORD k = pa->cAddresses;
            if (!MultiByteToWideChar(CP_ACP, 0, pszAddress, -1, pa->ppszAddresses[k], 16))
            {
                CoTaskMemFree(pa);
                return 0x6b9;
            }
            pa->cAddresses++;
            if (pa->cAddresses < cAddresses)
                pa->ppszAddresses[k + 1] = pa->ppszAddresses[k] + lstrlenW(pa->ppszAddresses[k]) + 1;
        }
    }
    *ppAddresses = pa;
    return 0;
}

// 76b97755: the DNS name of the NetBIOS name and its aliases
void CMachineAddress::GetDnsNames()
{
    int cch = lstrlenW(m_szComputerName) + 1;
    char* pszAnsi = (char*)CoTaskMemAlloc(cch);
    if (pszAnsi == NULL)
        return;
    hostent* phe = NULL;
    if (WideCharToMultiByte(CP_ACP, 0, m_szComputerName, cch, pszAnsi, cch, NULL, NULL))
        phe = gethostbyname(pszAnsi);
    CoTaskMemFree(pszAnsi);
    if (phe == NULL)
        return;
    int cchDns = lstrlenA(phe->h_name) + 1;
    m_pszDnsName = (LPWSTR)CoTaskMemAlloc(cchDns * sizeof(WCHAR));
    if (m_pszDnsName == NULL)
        return;
    if (!MultiByteToWideChar(CP_ACP, 0, phe->h_name, cchDns, m_pszDnsName, cchDns))
    {
        CoTaskMemFree(m_pszDnsName);
        m_pszDnsName = NULL;
    }
    m_ppszAliases = MakeAliases(phe);
}

// 76b977e3: the names, collected once
void CMachineAddress::Initialize()
{
    if (m_fInitialized)
        return;
    EnterCriticalSection(&m_cs);
    if (!m_fInitialized)
    {
        GetNetBiosName(m_szComputerName);
        WSADATA wsa;
        if (WSAStartup(1, &wsa) == 0)
        {
            GetDnsNames();
            GetAddresses((ES_MACHINE_ADDRESSES**)&m_pAddresses);
            WSACleanup();
        }
        m_fInitialized = TRUE;
    }
    LeaveCriticalSection(&m_cs);
}

// 76b97846 (when the DNS name could not be had at the first call, the binary tries again here, without
// WSAStartup, as it is)
BOOL CMachineAddress::IsLocal(LPCWSTR pszMachine)
{
    if (!m_fInitialized)
        Initialize();
    if (lstrcmpiW(pszMachine, m_szComputerName) == 0 ||
        lstrcmpiW(pszMachine, L"localhost") == 0 ||
        lstrcmpiW(pszMachine, L"127.0.0.1") == 0)
        return TRUE;
    if (m_pszDnsName == NULL)
        GetDnsNames();
    if (m_pszDnsName != NULL && lstrcmpiW(pszMachine, m_pszDnsName) == 0)
        return TRUE;
    ES_MACHINE_ADDRESSES* pa = (ES_MACHINE_ADDRESSES*)m_pAddresses;
    if (pa != NULL)
    {
        for (DWORD i = 0; i < pa->cAddresses; i++)
            if (lstrcmpiW(pszMachine, pa->ppszAddresses[i]) == 0)
                return TRUE;
    }
    if (m_ppszAliases != NULL)
    {
        for (int i = 0; m_ppszAliases[i] != NULL; i++)
            if (lstrcmpiW(pszMachine, m_ppszAliases[i]) == 0)
                return TRUE;
    }
    return FALSE;
}
