//
// partcache.cpp: the partition cache of colbact.dll, the users' partitions the directory gave,
// kept for every process of the machine in a section (Global\{A64C7F33-DA35-459b-96CA-
// 63B51FB0CDB9}) under a mutex (Global\{A3BD3259-3E4F-428a-84C8-F0463A9D3EB5}). LocalSystem
// (rpcss) makes the section and writes it; the other processes read it. Written after the x86 image
// of the XP SP1 CD (comsvcs\colbact of the COM+ tree, which no tree has).
//
// The section: a header (the numbers of SID, name and partition entries, WORDs; the size), the SID
// entries (0x70: the time written, the SID, 16 valid and 4 invalid partitions), the name entries
// (0x134: the time, the distinguished name, the same lists), the partitions (GUIDs). A list holds
// indices of partitions (0xFFFF free); the first of the valid list is the default. The tables are
// open-addressed, hashed multiplicatively (Knuth's 0.618...), searched over n/32 entries (at least
// 2); the oldest entry of the run is replaced. HKLM\SOFTWARE\Microsoft\COM3\PartitionCache sets the
// numbers and EntryExpiration (subtracted from the high DWORD of the time, as the binary does).
//

#include "colbact.h"
#include <math.h>
#include <aclapi.h>
#include <time.h>
#include <stdlib.h>

#define CACHE_SIGNATURE         0xdadadada
#define CACHE_NOT_FOUND         0xffff
#define CACHE_KNOWN_INVALID     ((HRESULT)0x8007000C)
#define CACHE_NAME_TOO_LONG     ((HRESULT)0x800706CF)

#define SID_ENTRY_SIZE          0x70
#define SID_ENTRY_SID           0x08
#define SID_ENTRY_VALID         0x48
#define SID_ENTRY_INVALID       0x68
#define NAME_ENTRY_SIZE         0x134
#define NAME_ENTRY_NAME         0x08
#define NAME_ENTRY_VALID        0x10a
#define NAME_ENTRY_INVALID      0x12a
#define CVALID                  16
#define CINVALID                4

struct CACHEHEADER {
    WORD cSidEntries;
    WORD cNameEntries;
    WORD cPartitionEntries;
    WORD wReserved;
    DWORD cbSection;
    DWORD dwReserved;
};

static const WCHAR c_wszSection[] = L"Global\\{A64C7F33-DA35-459b-96CA-63B51FB0CDB9}";
static const WCHAR c_wszMutex[] = L"Global\\{A3BD3259-3E4F-428a-84C8-F0463A9D3EB5}";

BOOL g_fUsePartitionCache = TRUE;
CSemExclusive g_csPartitionCache(500);
static CPartitionCache *g_pPartitionCache;

static HRESULT LastErrorHResult()
{
    DWORD dwError = GetLastError();
    return (int)dwError > 0 ? HRESULT_FROM_WIN32(GetLastError()) : (HRESULT)GetLastError();
}

static BOOL IsLocalSystem()
{
    SID_IDENTIFIER_AUTHORITY NtAuthority = SECURITY_NT_AUTHORITY;
    PSID psid = NULL;
    BOOL fMember = FALSE;

    __try {
        if (AllocateAndInitializeSid(&NtAuthority, 1, SECURITY_LOCAL_SYSTEM_RID, 0, 0, 0, 0, 0, 0, 0, &psid)) {
            CheckTokenMembership(NULL, psid, &fMember);
        }
    } __finally {
        if (psid != NULL) {
            FreeSid(psid);
        }
    }

    return fMember;
}

//
// The hash: h = floor(frac((x * h + 1) * 0.618...) * n) over the bytes, from the last.
//

static WORD HashStep(DWORD x, DWORD dwHash, WORD cEntries)
{
    double d = (double)(int)((x & 0xff) * (dwHash & 0xffff) + 1) * 0.61803398875;
    return (WORD)(int)floor(fmod(d, 1.0) * (double)(int)cEntries);
}

static WORD HashName(LPCWSTR pwszName, WORD cEntries)
{
    DWORD dwHash = 1;

    if (pwszName == NULL) {
        return CACHE_NOT_FOUND;
    }

    for (int i = lstrlenW(pwszName) - 1; i >= 0; i--) {
        WCHAR wch = pwszName[i];
        if (wch >= L'A' && wch <= L'Z') {
            wch |= 0x20;
        }

        dwHash = HashStep(wch, dwHash, cEntries);
    }

    return (WORD)dwHash;
}

static WORD HashSid(PSID psid, WORD cEntries)
{
    DWORD dwHash = 1;

    if (psid == NULL) {
        return CACHE_NOT_FOUND;
    }

    for (int i = (int)GetLengthSid(psid) - 1; i >= 0; i--) {
        dwHash = HashStep(((BYTE *)psid)[i], dwHash, cEntries);
    }

    return (WORD)dwHash;
}

static WORD HashGuid(const GUID *pguid, WORD cEntries)
{
    DWORD dwHash = 1;

    if (pguid == NULL) {
        return CACHE_NOT_FOUND;
    }

    for (int i = sizeof(GUID) - 1; i >= 0; i--) {
        dwHash = HashStep(((const BYTE *)pguid)[i], dwHash, cEntries);
    }

    return (WORD)dwHash;
}

CPartitionCache *GetPartitionCache()
{
    CLock lock(&g_csPartitionCache);

    if (g_pPartitionCache == NULL) {
        void *pv = CoTaskMemAlloc(sizeof(CPartitionCache));
        g_pPartitionCache = (pv != NULL) ? new (pv) CPartitionCache() : NULL;
    }

    return g_pPartitionCache;
}

CPartitionCache::CPartitionCache()
{
    m_dwSignature = CACHE_SIGNATURE;
    m_fMapped = FALSE;
    m_hMapping = NULL;
    m_hMutex = NULL;
    m_pView = NULL;
    m_pSids = NULL;
    m_pNames = NULL;
    m_pPartitions = NULL;
    m_dwExpiration = 4;
    m_fIsLocalSystem = IsLocalSystem();
    if (SUCCEEDED(CreateMutex())) {
        if (!m_fIsLocalSystem) {
            OpenMapping();
        } else {
            CreateMapping();
        }
    }
}

CPartitionCache::~CPartitionCache()
{
    if (m_hMapping != NULL) {
        CloseHandle(m_hMapping);
    }

    if (m_hMutex != NULL) {
        CloseHandle(m_hMutex);
    }
}

HRESULT CPartitionCache::CreateMutex()
{
    SECURITY_ATTRIBUTES sa = { 0 };
    SECURITY_DESCRIPTOR *psd;
    HRESULT hr = S_OK;

    __try {
        psd = (SECURITY_DESCRIPTOR *)_alloca(SECURITY_DESCRIPTOR_MIN_LENGTH);
        if (!InitializeSecurityDescriptor(psd, SECURITY_DESCRIPTOR_REVISION) ||
            !SetSecurityDescriptorDacl(psd, TRUE, NULL, FALSE)) {

            hr = LastErrorHResult();
            __leave;
        }

        sa.nLength = sizeof(sa);
        sa.lpSecurityDescriptor = psd;
        sa.bInheritHandle = FALSE;
        m_hMutex = ::CreateMutexW(&sa, FALSE, c_wszMutex);
        if (m_hMutex == NULL) {
            m_hMutex = OpenMutexW(SYNCHRONIZE, FALSE, c_wszMutex);
        }

        if (m_hMutex == NULL) {
            hr = LastErrorHResult();
        }

    } __finally {
    }

    return hr;
}

BOOL CPartitionCache::Lock()
{
    if (m_hMutex == NULL) {
        return FALSE;
    }

    return WaitForSingleObject(m_hMutex, 2000) == WAIT_OBJECT_0;
}

HRESULT CPartitionCache::OpenMapping()
{
    HRESULT hr = S_OK;

    if (m_pView == NULL) {
        m_hMapping = OpenFileMappingW(FILE_MAP_READ, FALSE, c_wszSection);
        if (m_hMapping != NULL) {
            m_pView = (BYTE *)MapViewOfFile(m_hMapping, FILE_MAP_READ, 0, 0, 0);
        }

        if (m_pView == NULL) {
            return LastErrorHResult();
        }
    }

    if (!Lock()) {
        return HRESULT_FROM_WIN32(ERROR_SEM_TIMEOUT);
    }

    __try {
        CACHEHEADER *pHeader = (CACHEHEADER *)m_pView;

        m_pSids = m_pView + sizeof(CACHEHEADER);
        m_pNames = m_pSids + pHeader->cSidEntries * SID_ENTRY_SIZE;
        m_pPartitions = (GUID *)(m_pNames + pHeader->cNameEntries * NAME_ENTRY_SIZE);
        m_fMapped = TRUE;
    } __finally {
        Unlock();
    }

    return hr;
}

void CPartitionCache::ReadConfiguration(WORD *pcSid, WORD *pcName, WORD *pcPartition)
{
    HKEY hKey = NULL;
    DWORD dwType;
    DWORD dwValue;
    DWORD cb;

    __try {
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\COM3\\PartitionCache", 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
            __leave;
        }

        cb = sizeof(DWORD);
        if (RegQueryValueExW(hKey, L"NumSidEntries", NULL, &dwType, (BYTE *)&dwValue, &cb) == ERROR_SUCCESS &&
            dwType == REG_DWORD && dwValue < 0xfffffffe) {

            *pcSid = (WORD)dwValue;
        }

        cb = sizeof(DWORD);
        if (RegQueryValueExW(hKey, L"NumNameEntries", NULL, &dwType, (BYTE *)&dwValue, &cb) == ERROR_SUCCESS &&
            dwType == REG_DWORD && dwValue < 0xfffffffe) {

            *pcName = (WORD)dwValue;
        }

        cb = sizeof(DWORD);
        if (RegQueryValueExW(hKey, L"NumPartitionEntries", NULL, &dwType, (BYTE *)&dwValue, &cb) == ERROR_SUCCESS &&
            dwType == REG_DWORD && dwValue < 0xfffffffe) {

            *pcPartition = (WORD)dwValue;
        }

        cb = sizeof(DWORD);
        if (RegQueryValueExW(hKey, L"EntryExpiration", NULL, &dwType, (BYTE *)&dwValue, &cb) == ERROR_SUCCESS &&
            dwType == REG_DWORD) {

            m_dwExpiration = (WORD)dwValue;
        }

    } __finally {
        if (hKey != NULL) {
            RegCloseKey(hKey);
        }
    }
}

//
// The section, made by LocalSystem: readable by Everyone, all access for LocalSystem.
//

HRESULT CPartitionCache::CreateMapping()
{
    SID_IDENTIFIER_AUTHORITY WorldAuthority = SECURITY_WORLD_SID_AUTHORITY;
    SID_IDENTIFIER_AUTHORITY NtAuthority = SECURITY_NT_AUTHORITY;
    EXPLICIT_ACCESSW rgea[2];
    SECURITY_ATTRIBUTES sa = { 0 };
    SECURITY_DESCRIPTOR *psd;
    PSID psidEveryone = NULL;
    PSID psidSystem = NULL;
    PACL pAcl = NULL;
    WORD cSid = 0x200;
    WORD cName = 0x40;
    WORD cPartition = 0x400;
    HRESULT hr = S_OK;

    memset(rgea, 0, sizeof(rgea));
    if (!Lock()) {
        return HRESULT_FROM_WIN32(ERROR_SEM_TIMEOUT);
    }

    __try {
        m_hMapping = OpenFileMappingW(0x3001f, FALSE, c_wszSection);
        if (m_hMapping != NULL) {
            m_pView = (BYTE *)MapViewOfFile(m_hMapping, FILE_MAP_ALL_ACCESS, 0, 0, 0);
            if (m_pView == NULL) {
                hr = E_UNEXPECTED;
            } else {
                OpenMapping();
            }

            __leave;
        }

        if (!AllocateAndInitializeSid(&WorldAuthority, 1, SECURITY_WORLD_RID, 0, 0, 0, 0, 0, 0, 0, &psidEveryone)) {
            hr = LastErrorHResult();
            __leave;
        }

        rgea[0].grfAccessPermissions = FILE_MAP_READ;
        rgea[0].grfAccessMode = SET_ACCESS;
        rgea[0].grfInheritance = NO_INHERITANCE;
        rgea[0].Trustee.TrusteeForm = TRUSTEE_IS_SID;
        rgea[0].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
        rgea[0].Trustee.ptstrName = (LPWSTR)psidEveryone;
        if (!AllocateAndInitializeSid(&NtAuthority, 1, SECURITY_LOCAL_SYSTEM_RID, 0, 0, 0, 0, 0, 0, 0, &psidSystem)) {
            hr = LastErrorHResult();
            __leave;
        }

        rgea[1].grfAccessPermissions = FILE_MAP_ALL_ACCESS;
        rgea[1].grfAccessMode = SET_ACCESS;
        rgea[1].grfInheritance = NO_INHERITANCE;
        rgea[1].Trustee.TrusteeForm = TRUSTEE_IS_SID;
        rgea[1].Trustee.TrusteeType = TRUSTEE_IS_UNKNOWN;
        rgea[1].Trustee.ptstrName = (LPWSTR)psidSystem;

        DWORD dwError = SetEntriesInAclW(2, rgea, NULL, &pAcl);
        if (dwError != ERROR_SUCCESS) {
            hr = (int)dwError > 0 ? HRESULT_FROM_WIN32(dwError) : (HRESULT)dwError;
            __leave;
        }

        psd = (SECURITY_DESCRIPTOR *)_alloca(SECURITY_DESCRIPTOR_MIN_LENGTH);
        if (!InitializeSecurityDescriptor(psd, SECURITY_DESCRIPTOR_REVISION) ||
            !SetSecurityDescriptorDacl(psd, TRUE, pAcl, FALSE)) {

            hr = LastErrorHResult();
            __leave;
        }

        sa.nLength = sizeof(sa);
        sa.lpSecurityDescriptor = psd;
        sa.bInheritHandle = FALSE;
        ReadConfiguration(&cSid, &cName, &cPartition);

        DWORD cbSection = sizeof(CACHEHEADER) + cSid * SID_ENTRY_SIZE + cName * NAME_ENTRY_SIZE + cPartition * sizeof(GUID);
        m_hMapping = CreateFileMappingW(INVALID_HANDLE_VALUE, &sa, PAGE_READWRITE, 0, cbSection, c_wszSection);
        m_pView = (BYTE *)MapViewOfFile(m_hMapping, FILE_MAP_ALL_ACCESS, 0, 0, 0);
        if (m_pView == NULL) {
            hr = LastErrorHResult();
            __leave;
        }

        CACHEHEADER *pHeader = (CACHEHEADER *)m_pView;
        memset(pHeader, 0, sizeof(*pHeader));
        pHeader->cSidEntries = cSid;
        pHeader->cNameEntries = cName;
        pHeader->cPartitionEntries = cPartition;
        pHeader->cbSection = cbSection;
        pHeader->dwReserved = 0;
        m_pSids = m_pView + sizeof(CACHEHEADER);
        m_pNames = m_pSids + pHeader->cSidEntries * SID_ENTRY_SIZE;
        m_pPartitions = (GUID *)(m_pNames + pHeader->cNameEntries * NAME_ENTRY_SIZE);
        m_fMapped = TRUE;
        Clear();
        hr = S_OK;

    } __finally {
        Unlock();
        if (psidEveryone != NULL) {
            FreeSid(psidEveryone);
        }

        if (psidSystem != NULL) {
            FreeSid(psidSystem);
        }

        if (pAcl != NULL) {
            LocalFree(pAcl);
        }
    }

    return hr;
}

void CPartitionCache::EnsureMapped()
{
    if (!m_fMapped) {
        CLock lock(&g_csPartitionCache);

        if (!m_fMapped) {
            OpenMapping();
        }
    }
}

USHORT CPartitionCache::SidProbes()
{
    WORD c = ((CACHEHEADER *)m_pView)->cSidEntries;
    return ((c & 0xffe0) <= 0x40) ? 2 : (USHORT)(c >> 5);
}

USHORT CPartitionCache::NameProbes()
{
    WORD c = ((CACHEHEADER *)m_pView)->cNameEntries;
    return ((c & 0xffe0) <= 0x40) ? 2 : (USHORT)(c >> 5);
}

void CPartitionCache::ResetSidEntry(BYTE *pEntry)
{
    if (m_pView != NULL && m_fIsLocalSystem) {
        __try {
            memset(pEntry, 0, SID_ENTRY_SIZE);
            for (int i = 0; i < CVALID; i++) {
                ((WORD *)(pEntry + SID_ENTRY_VALID))[i] = 0xffff;
            }

            for (int i = 0; i < CINVALID; i++) {
                ((WORD *)(pEntry + SID_ENTRY_INVALID))[i] = 0xffff;
            }
        } __finally {
        }
    }
}

//
// (Only the low DWORD of the time is cleared, and not the name: as the binary.)
//

void CPartitionCache::ResetNameEntry(BYTE *pEntry)
{
    if (m_pView != NULL && m_fIsLocalSystem) {
        __try {
            *(DWORD *)pEntry = 0;
            for (int i = 0; i < CVALID; i++) {
                ((WORD *)(pEntry + NAME_ENTRY_VALID))[i] = 0xffff;
            }

            for (int i = 0; i < CINVALID; i++) {
                ((WORD *)(pEntry + NAME_ENTRY_INVALID))[i] = 0xffff;
            }
        } __finally {
        }
    }
}

static void ExpiryTime(FILETIME *pft, DWORD dwExpiration)
{
    GetSystemTimeAsFileTime(pft);
    pft->dwHighDateTime -= dwExpiration;
}

USHORT CPartitionCache::FindSid(PSID psid)
{
    WORD iEntry = HashSid(psid, ((CACHEHEADER *)m_pView)->cSidEntries);
    FILETIME ftExpired;

    if (iEntry == CACHE_NOT_FOUND) {
        return CACHE_NOT_FOUND;
    }

    ExpiryTime(&ftExpired, m_dwExpiration);
    for (int c = SidProbes(); c > 0; c--) {
        BYTE *pEntry = m_pSids + iEntry * SID_ENTRY_SIZE;

        if (IsValidSid(pEntry + SID_ENTRY_SID) && EqualSid(psid, pEntry + SID_ENTRY_SID)) {
            if (m_dwExpiration != 0xffffffff && CompareFileTime(&ftExpired, (FILETIME *)pEntry) > 0) {
                ResetSidEntry(pEntry);
                return CACHE_NOT_FOUND;
            }

            return iEntry;
        }

        iEntry = (WORD)((iEntry + 1) % ((CACHEHEADER *)m_pView)->cSidEntries);
    }

    return CACHE_NOT_FOUND;
}

USHORT CPartitionCache::FindName(LPCWSTR pwszName)
{
    WORD iEntry = HashName(pwszName, ((CACHEHEADER *)m_pView)->cNameEntries);
    FILETIME ftExpired;

    if (iEntry == CACHE_NOT_FOUND) {
        return CACHE_NOT_FOUND;
    }

    ExpiryTime(&ftExpired, m_dwExpiration);
    for (int c = NameProbes(); c > 0; c--) {
        BYTE *pEntry = m_pNames + iEntry * NAME_ENTRY_SIZE;

        if (lstrcmpiW(pwszName, (LPCWSTR)(pEntry + NAME_ENTRY_NAME)) == 0) {
            if (m_dwExpiration != 0xffffffff && CompareFileTime(&ftExpired, (FILETIME *)pEntry) > 0) {
                ResetNameEntry(pEntry);
                return CACHE_NOT_FOUND;
            }

            return iEntry;
        }

        iEntry = (WORD)((iEntry + 1) % ((CACHEHEADER *)m_pView)->cNameEntries);
    }

    return CACHE_NOT_FOUND;
}

USHORT CPartitionCache::FindPartition(const GUID *pguid)
{
    WORD cEntries = ((CACHEHEADER *)m_pView)->cPartitionEntries;
    WORD iEntry = HashGuid(pguid, cEntries);

    for (WORD c = 0; c < cEntries; c++) {
        if (m_pPartitions[iEntry] == *pguid) {
            return iEntry;
        }

        if (m_pPartitions[iEntry] == GUID_NULL) {
            break;
        }

        iEntry = (WORD)((iEntry + 1) % ((CACHEHEADER *)m_pView)->cPartitionEntries);
    }

    return CACHE_NOT_FOUND;
}

USHORT CPartitionCache::AddPartition(const GUID *pguid)
{
    WORD cEntries = ((CACHEHEADER *)m_pView)->cPartitionEntries;
    WORD iEntry = HashGuid(pguid, cEntries);

    for (WORD c = 0; c < cEntries; c++) {
        if (m_pPartitions[iEntry] == *pguid) {
            return iEntry;
        }

        if (m_pPartitions[iEntry] == GUID_NULL) {
            m_pPartitions[iEntry] = *pguid;
            return iEntry;
        }

        iEntry = (WORD)((iEntry + 1) % ((CACHEHEADER *)m_pView)->cPartitionEntries);
    }

    return CACHE_NOT_FOUND;
}

HRESULT CPartitionCache::Clear()
{
    if (!m_fIsLocalSystem) {
        return E_ACCESSDENIED;
    }

    EnsureMapped();
    if (m_pView == NULL) {
        return E_UNEXPECTED;
    }

    //
    // (The lock is taken without checking that it was.)
    //

    Lock();
    __try {
        CACHEHEADER *pHeader = (CACHEHEADER *)m_pView;

        memset(m_pPartitions, 0, pHeader->cPartitionEntries * sizeof(GUID));
        for (int i = 0; i < pHeader->cSidEntries; i++) {
            ResetSidEntry(m_pSids + i * SID_ENTRY_SIZE);
        }

        for (int i = 0; i < pHeader->cNameEntries; i++) {
            ResetNameEntry(m_pNames + i * NAME_ENTRY_SIZE);
        }
    } __finally {
        Unlock();
    }

    return S_OK;
}

HRESULT CPartitionCache::LookupSidDefault(PSID psid, GUID *pguid)
{
    HRESULT hr = S_FALSE;

    if (psid == NULL || pguid == NULL || !IsValidSid(psid) || GetLengthSid(psid) > 0x40) {
        return E_INVALIDARG;
    }

    EnsureMapped();
    if (m_pView == NULL) {
        return E_UNEXPECTED;
    }

    if (!Lock()) {
        return S_FALSE;
    }

    __try {
        USHORT iEntry = FindSid(psid);
        if (iEntry != CACHE_NOT_FOUND) {
            WORD iPartition = ((WORD *)(m_pSids + iEntry * SID_ENTRY_SIZE + SID_ENTRY_VALID))[0];
            if (iPartition != CACHE_NOT_FOUND) {
                *pguid = m_pPartitions[iPartition];
                hr = S_OK;
            }
        }
    } __finally {
        Unlock();
    }

    return hr;
}

HRESULT CPartitionCache::LookupNameDefault(LPCWSTR pwszName, GUID *pguid)
{
    HRESULT hr = S_FALSE;

    if (pwszName == NULL || pguid == NULL) {
        return E_INVALIDARG;
    }

    EnsureMapped();
    if (m_pView == NULL) {
        return E_UNEXPECTED;
    }

    if (lstrlenW(pwszName) > 0x80) {
        return CACHE_NAME_TOO_LONG;
    }

    if (!Lock()) {
        return S_FALSE;
    }

    __try {
        USHORT iEntry = FindName(pwszName);
        if (iEntry != CACHE_NOT_FOUND) {
            WORD iPartition = *(WORD *)(m_pNames + iEntry * NAME_ENTRY_SIZE + NAME_ENTRY_VALID);
            if (iPartition != CACHE_NOT_FOUND) {
                *pguid = m_pPartitions[iPartition];
                hr = S_OK;
            }
        }
    } __finally {
        Unlock();
    }

    return hr;
}

HRESULT CPartitionCache::IsValidForSid(PSID psid, const GUID *pguid)
{
    HRESULT hr = S_FALSE;

    if (psid == NULL || pguid == NULL || !IsValidSid(psid) || GetLengthSid(psid) > 0x40) {
        return E_INVALIDARG;
    }

    EnsureMapped();
    if (m_pView == NULL) {
        return E_UNEXPECTED;
    }

    if (!Lock()) {
        return S_FALSE;
    }

    __try {
        USHORT iPartition = FindPartition(pguid);
        if (iPartition == CACHE_NOT_FOUND) {
            __leave;
        }

        USHORT iEntry = FindSid(psid);
        if (iEntry == CACHE_NOT_FOUND) {
            __leave;
        }

        WORD *pwValid = (WORD *)(m_pSids + iEntry * SID_ENTRY_SIZE + SID_ENTRY_VALID);
        for (int i = 0; i < CVALID; i++) {
            if (pwValid[i] == iPartition) {
                hr = S_OK;
                __leave;
            }
        }

        WORD *pwInvalid = (WORD *)(m_pSids + iEntry * SID_ENTRY_SIZE + SID_ENTRY_INVALID);
        for (int i = 0; i < CINVALID; i++) {
            if (pwInvalid[i] == iPartition) {
                hr = CACHE_KNOWN_INVALID;
                __leave;
            }
        }
    } __finally {
        Unlock();
    }

    return hr;
}

HRESULT CPartitionCache::IsValidForName(LPCWSTR pwszName, const GUID *pguid)
{
    HRESULT hr = S_FALSE;

    if (pwszName == NULL || pguid == NULL) {
        return E_INVALIDARG;
    }

    if (lstrlenW(pwszName) > 0x80) {
        return CACHE_NAME_TOO_LONG;
    }

    EnsureMapped();
    if (m_pView == NULL) {
        return E_UNEXPECTED;
    }

    if (!Lock()) {
        return S_FALSE;
    }

    __try {
        USHORT iPartition = FindPartition(pguid);
        if (iPartition == CACHE_NOT_FOUND) {
            __leave;
        }

        USHORT iEntry = FindName(pwszName);
        if (iEntry == CACHE_NOT_FOUND) {
            __leave;
        }

        WORD *pwValid = (WORD *)(m_pNames + iEntry * NAME_ENTRY_SIZE + NAME_ENTRY_VALID);
        for (int i = 0; i < CVALID; i++) {
            if (pwValid[i] == iPartition) {
                hr = S_OK;
                __leave;
            }
        }

        WORD *pwInvalid = (WORD *)(m_pNames + iEntry * NAME_ENTRY_SIZE + NAME_ENTRY_INVALID);
        for (int i = 0; i < CINVALID; i++) {
            if (pwInvalid[i] == iPartition) {
                hr = CACHE_KNOWN_INVALID;
                __leave;
            }
        }
    } __finally {
        Unlock();
    }

    return hr;
}

//
// A partition into an entry's list: the default in the first place of the valid list, another in
// a free place, else in a place drawn at random.
//

static void AddToList(WORD *pwList, WORD cList, WORD iPartition, BOOL fDefault)
{
    if (fDefault) {
        pwList[0] = iPartition;
        return;
    }

    WORD i;
    for (i = 1; i < cList; i++) {
        if (pwList[i] == iPartition) {
            return;
        }

        if (pwList[i] == 0xffff) {
            pwList[i] = iPartition;
            return;
        }
    }

    srand((unsigned)time(NULL));
    pwList[rand() % (cList - 1) + 1] = iPartition;
}

HRESULT CPartitionCache::AddSid(PSID psid, const GUID *pguid, BOOL fDefault, BOOL fValid)
{
    FILETIME ftNow = { 0 };
    BYTE *pFound = NULL;
    BYTE *pOldest = NULL;
    HRESULT hr = S_OK;

    if (psid == NULL || !IsValidSid(psid) || (fDefault && !fValid) || GetLengthSid(psid) > 0x40) {
        return E_INVALIDARG;
    }

    if (!m_fIsLocalSystem) {
        return E_ACCESSDENIED;
    }

    if (m_pView == NULL) {
        return E_UNEXPECTED;
    }

    WORD iEntry = HashSid(psid, ((CACHEHEADER *)m_pView)->cSidEntries);
    GetSystemTimeAsFileTime(&ftNow);
    if (!Lock()) {
        return S_OK;
    }

    __try {
        WORD iPartition = AddPartition(pguid);
        if (iPartition == CACHE_NOT_FOUND) {
            Clear();
            iPartition = AddPartition(pguid);
            if (iPartition == CACHE_NOT_FOUND) {
                __leave;
            }
        }

        for (WORD c = SidProbes(); c > 0; c--) {
            BYTE *pEntry = m_pSids + iEntry * SID_ENTRY_SIZE;

            if (IsValidSid(pEntry + SID_ENTRY_SID) && EqualSid(psid, pEntry + SID_ENTRY_SID)) {
                pFound = pEntry;
                break;
            }

            if (pOldest == NULL || CompareFileTime((FILETIME *)pOldest, (FILETIME *)pEntry) > 0) {
                pOldest = pEntry;
            }

            iEntry = (WORD)((iEntry + 1) % ((CACHEHEADER *)m_pView)->cSidEntries);
        }

        BYTE *pEntry = (pFound != NULL) ? pFound : pOldest;
        if (pFound == NULL) {
            ResetSidEntry(pEntry);
            if (!CopySid(0x40, pEntry + SID_ENTRY_SID, psid)) {
                hr = E_UNEXPECTED;
                __leave;
            }

            *(FILETIME *)pEntry = ftNow;
        }

        AddToList((WORD *)(pEntry + (fValid ? SID_ENTRY_VALID : SID_ENTRY_INVALID)), fValid ? CVALID : CINVALID,
                  iPartition, fDefault);
    } __finally {
        Unlock();
    }

    return hr;
}

HRESULT CPartitionCache::AddName(LPCWSTR pwszName, const GUID *pguid, BOOL fDefault, BOOL fValid)
{
    FILETIME ftNow = { 0 };
    BYTE *pFound = NULL;
    BYTE *pOldest = NULL;
    HRESULT hr = S_OK;

    if (pwszName == NULL) {
        return E_INVALIDARG;
    }

    if (lstrlenW(pwszName) > 0x80) {
        return CACHE_NAME_TOO_LONG;
    }

    if (fDefault && !fValid) {
        return E_INVALIDARG;
    }

    if (!m_fIsLocalSystem) {
        return E_ACCESSDENIED;
    }

    if (m_pView == NULL) {
        return E_UNEXPECTED;
    }

    WORD iEntry = HashName(pwszName, ((CACHEHEADER *)m_pView)->cNameEntries);
    GetSystemTimeAsFileTime(&ftNow);
    if (!Lock()) {
        return S_OK;
    }

    __try {
        WORD iPartition = AddPartition(pguid);
        if (iPartition == CACHE_NOT_FOUND) {
            Clear();
            iPartition = AddPartition(pguid);
            if (iPartition == CACHE_NOT_FOUND) {
                __leave;
            }
        }

        for (WORD c = NameProbes(); c > 0; c--) {
            BYTE *pEntry = m_pNames + iEntry * NAME_ENTRY_SIZE;

            if (lstrcmpiW((LPCWSTR)(pEntry + NAME_ENTRY_NAME), pwszName) == 0) {
                pFound = pEntry;
                break;
            }

            if (pOldest == NULL || CompareFileTime((FILETIME *)pOldest, (FILETIME *)pEntry) > 0) {
                pOldest = pEntry;
            }

            iEntry = (WORD)((iEntry + 1) % ((CACHEHEADER *)m_pView)->cNameEntries);
        }

        BYTE *pEntry = (pFound != NULL) ? pFound : pOldest;
        if (pFound == NULL) {
            ResetNameEntry(pEntry);
            *(FILETIME *)pEntry = ftNow;
            lstrcpyW((LPWSTR)(pEntry + NAME_ENTRY_NAME), pwszName);
        }

        AddToList((WORD *)(pEntry + (fValid ? NAME_ENTRY_VALID : NAME_ENTRY_INVALID)), fValid ? CVALID : CINVALID,
                  iPartition, fDefault);
    } __finally {
        Unlock();
    }

    return hr;
}
