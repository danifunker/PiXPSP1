//
// table.cpp: the registry store of COM+ Events, its database and its tables (tier3\regdb\table.cpp of
// the original tree, with the database object and the user hive code before it in the image).
//
// Reconstructed from es.dll of XP SP1 (76b99b84-76b9af89; no tree has the source). A database is a
// registry key: HKLM\Software\Microsoft\EventSystem, or the same under the hive of a user
// (HKEY_USERS\<sid>, loaded from the user's ntuser.dat when it is not), moved by IRegDB::Create to the
// store's subkey ({26c409cc-ae86-11d1-b616-00805fc79216}); its tables are the subkeys Publishers,
// EventClasses and Subscriptions of that; a table keeps the rows in use in a map by key.
//

#include "es.h"
#include "row.h"

const IID IID_IRegDB      = { 0xbc5a3ec8, 0x9f24, 0x11d1, { 0xb7, 0xa3, 0x00, 0xc0, 0x4f, 0xb9, 0x26, 0xaf } };
const IID IID_IRegTable   = { 0xbc5a3ec9, 0x9f24, 0x11d1, { 0xb7, 0xa3, 0x00, 0xc0, 0x4f, 0xb9, 0x26, 0xaf } };
const IID IID_IRegRowEnum = { 0xffcaa233, 0x9f25, 0x11d1, { 0xb7, 0xa3, 0x00, 0xc0, 0x4f, 0xb9, 0x26, 0xaf } };
const IID IID_IRegRow     = { 0xffcaa232, 0x9f25, 0x11d1, { 0xb7, 0xa3, 0x00, 0xc0, 0x4f, 0xb9, 0x26, 0xaf } };

// the subkeys of the tables, by REGDB_TABLE_* (76b7cc8c)
static LPCWSTR const s_rgpszTables[REGDB_TABLE_COUNT] =
{
    L"Publishers",
    L"EventClasses",
    L"Subscriptions"
};

static const WCHAR s_szEventSystemKey[] = L"Software\\Microsoft\\EventSystem";
static const WCHAR s_szRestorePrivilege[] = L"SeRestorePrivilege";

//+---------------------------------------------------------------------------------------------
// The hive of a user
//----------------------------------------------------------------------------------------------

// 76b99d66: enables or disables a privilege of the process token; a Win32 error.
// (The binary closes the token handle in its __finally even when OpenProcessToken failed, with the
// variable never set; here it starts NULL, so that CloseHandle fails the same way, on no handle.)
static DWORD EnablePrivilege(BOOL fEnable, LPCWSTR pszPrivilege)
{
    DWORD dwErr = 0;
    HANDLE hToken = NULL;
    TOKEN_PRIVILEGES tp;

    __try
    {
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hToken) ||
            !LookupPrivilegeValueW(NULL, pszPrivilege, &tp.Privileges[0].Luid))
        {
            dwErr = GetLastError();
        }
        else
        {
            tp.PrivilegeCount = 1;
            tp.Privileges[0].Attributes = fEnable ? SE_PRIVILEGE_ENABLED : 0;
            if (!AdjustTokenPrivileges(hToken, FALSE, &tp, 0, NULL, NULL))
                dwErr = GetLastError();
        }
    }
    __finally
    {
        if (!CloseHandle(hToken))
            dwErr = GetLastError();
    }
    return dwErr;
}

// 76b99e04: the file of the hive of a user: ProfileImagePath of its ProfileList entry, expanded,
// with \ntuser.dat when that is a directory; a Win32 error. cbPath is passed to the registry as a
// byte count (the binary does; the callers' buffers are MAX_PATH characters, twice that).
// The result is that of RegCloseKey when the key was opened (the binary's __finally sets it).
static DWORD GetUserHivePath(LPCWSTR pszSid, DWORD cbPath, LPWSTR pszPath)
{
    static const WCHAR szProfileList[] =
        L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList\\";
    DWORD dwErr = 0;
    HKEY hkey = NULL;
    DWORD dwType;

    LPWSTR pszKey = (LPWSTR)_alloca((lstrlenW(pszSid) * sizeof(WCHAR) + sizeof(szProfileList) + 3) & ~3);
    lstrcpyW(pszKey, szProfileList);
    lstrcatW(pszKey, pszSid);

    __try
    {
        dwErr = RegOpenKeyExW(HKEY_LOCAL_MACHINE, pszKey, 0, KEY_READ, &hkey);
        if (dwErr != ERROR_SUCCESS)
            __leave;
        dwErr = RegQueryValueExW(hkey, L"ProfileImagePath", NULL, &dwType, (BYTE*)pszPath, &cbPath);
        if (dwErr != ERROR_SUCCESS)
            __leave;

        LPWSTR pszUnexpanded = (LPWSTR)_alloca((cbPath * sizeof(WCHAR) + 3) & ~3);
        lstrcpyW(pszUnexpanded, pszPath);
        memset(pszPath, 0, cbPath * sizeof(WCHAR));
        if (!ExpandEnvironmentStringsW(pszUnexpanded, pszPath, cbPath))
        {
            dwErr = GetLastError();
            __leave;
        }
        if (GetFileAttributesW(pszPath) & FILE_ATTRIBUTE_DIRECTORY)
            lstrcatW(pszPath, L"\\ntuser.dat");
    }
    __finally
    {
        if (hkey != NULL)
            dwErr = RegCloseKey(hkey);
    }
    return dwErr;
}

//+---------------------------------------------------------------------------------------------
// CRegDB
//----------------------------------------------------------------------------------------------

// 76b99fc6 (the body is the binary's; it is in InitKey here, out of the constructor, because a
// function with __try cannot construct members with destructors in this compiler)
CRegDB::CRegDB(LPCWSTR pszUserSid, HRESULT* phr)
    : m_lock(500)
{
    m_hkey = NULL;
    m_psa = NULL;
    m_pszHive = NULL;
    m_cRef = 0;
    *phr = S_OK;
    memset(m_rgTables, 0, sizeof(m_rgTables));
    InitKey(pszUserSid, phr);
}

void CRegDB::InitKey(LPCWSTR pszUserSid, HRESULT* phr)
{
    HKEY hkeyBase = NULL;
    BOOL fCloseBase = FALSE;
    LONG lErr;
    DWORD dwDisposition;

    __try
    {
        if (pszUserSid == NULL)
        {
            hkeyBase = HKEY_LOCAL_MACHINE;
        }
        else
        {
            if (g_dwPlatformId != VER_PLATFORM_WIN32_NT)
            {
                hkeyBase = HKEY_CURRENT_USER;
                lErr = ERROR_SUCCESS;
            }
            else
            {
                lErr = RegOpenKeyExW(HKEY_USERS, pszUserSid, 0, KEY_ALL_ACCESS, &hkeyBase);
                fCloseBase = (lErr == ERROR_SUCCESS);
                if (lErr == ERROR_FILE_NOT_FOUND)
                {
                    // the user is not logged on: load the hive
                    WCHAR szHive[MAX_PATH];
                    lErr = GetUserHivePath(pszUserSid, MAX_PATH, szHive);
                    if (lErr == ERROR_SUCCESS)
                        lErr = EnablePrivilege(TRUE, s_szRestorePrivilege);
                    if (lErr == ERROR_SUCCESS)
                        lErr = RegLoadKeyW(HKEY_USERS, pszUserSid, szHive);
                    if (lErr != ERROR_SUCCESS)
                    {
                        *phr = HRESULT_FROM_WIN32(lErr);
                        __leave;
                    }
                    m_pszHive = EsStrDup(pszUserSid);
                    lErr = RegOpenKeyExW(HKEY_USERS, pszUserSid, 0, KEY_ALL_ACCESS, &hkeyBase);
                    fCloseBase = (lErr == ERROR_SUCCESS);
                }
            }
            if (lErr != ERROR_SUCCESS)
            {
                *phr = HRESULT_FROM_WIN32(lErr);
                __leave;
            }
        }
        if (hkeyBase == NULL)
        {
            *phr = E_UNEXPECTED;
            __leave;
        }
        lErr = RegCreateKeyExW(hkeyBase, s_szEventSystemKey, 0, NULL, 0, KEY_ALL_ACCESS, NULL,
                               &m_hkey, &dwDisposition);
        if (lErr != ERROR_SUCCESS)
            *phr = HRESULT_FROM_WIN32(lErr);
    }
    __finally
    {
        if (fCloseBase && hkeyBase != NULL)
            RegCloseKey(hkeyBase);
    }
}

// 76b99f11
CRegDB::~CRegDB()
{
    for (int i = 0; i < REGDB_TABLE_COUNT; i++)
    {
        if (m_rgTables[i] != NULL)
            m_rgTables[i]->Release();
    }
    if (m_hkey != NULL)
        RegCloseKey(m_hkey);
    if (m_pszHive != NULL)
    {
        RegUnLoadKeyW(HKEY_USERS, m_pszHive);
        EnablePrivilege(FALSE, s_szRestorePrivilege);
        CoTaskMemFree(m_pszHive);
    }
}

// 76b99b84
STDMETHODIMP CRegDB::QueryInterface(REFIID riid, void** ppv)
{
    if (ppv == NULL)
        return E_POINTER;
    if (riid != IID_IRegDB && riid != IID_IUnknown)
    {
        *ppv = NULL;
        return E_NOINTERFACE;
    }
    AddRef();
    *ppv = (IRegDB*)this;
    return S_OK;
}

// 76b99bd7
STDMETHODIMP_(ULONG) CRegDB::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

// 76b99f9a
STDMETHODIMP_(ULONG) CRegDB::Release()
{
    LONG cRef = InterlockedDecrement(&m_cRef);
    if (cRef == 0)
    {
        delete this;
        return 0;
    }
    return m_cRef;
}

// 76b99be8
STDMETHODIMP CRegDB::Open(LPCWSTR pszSubKey)
{
    if (m_hkey == NULL)
        return E_UNEXPECTED;

    HKEY hkey = NULL;
    LONG lErr = RegOpenKeyExW(m_hkey, pszSubKey, 0, KEY_ALL_ACCESS, &hkey);
    if (lErr != ERROR_SUCCESS)
        return HRESULT_FROM_WIN32(lErr);
    RegCloseKey(m_hkey);
    m_hkey = hkey;
    return S_OK;
}

// 76b99c3e
STDMETHODIMP CRegDB::Create(LPCWSTR pszSubKey, LPSECURITY_ATTRIBUTES psa)
{
    if (m_hkey == NULL)
        return E_UNEXPECTED;

    CLock lock(&m_lock);
    HRESULT hr;
    HKEY hkey = NULL;
    DWORD dwDisposition;

    m_psa = psa;
    LONG lErr = RegCreateKeyExW(m_hkey, pszSubKey, 0, NULL, 0, KEY_ALL_ACCESS, psa, &hkey,
                                &dwDisposition);
    if (lErr != ERROR_SUCCESS)
    {
        hr = HRESULT_FROM_WIN32(lErr);
    }
    else
    {
        RegCloseKey(m_hkey);
        m_hkey = hkey;
        hr = (dwDisposition != REG_CREATED_NEW_KEY) ? S_FALSE : S_OK;
    }
    return hr;
}

// 76b99ccc
STDMETHODIMP CRegDB::GetTable(int iTable, ULONG cFields, const ES_FIELD* pFields, IRegTable** ppTable)
{
    if (iTable < 0 || iTable >= REGDB_TABLE_COUNT)
        return E_FAIL;

    CLock lock(&m_lock);
    IRegTable* pTable = m_rgTables[iTable];
    if (pTable == NULL)
    {
        CTable* pNew;
        HRESULT hr = CTable::Create(m_hkey, iTable, cFields, pFields, m_psa, &pNew);
        if (FAILED(hr))
            return hr;
        pTable = pNew;
        m_rgTables[iTable] = pTable;
        pTable->AddRef();                   // the database's reference
    }
    pTable->AddRef();
    *ppTable = pTable;
    return S_OK;
}

// 76b9a178
HRESULT CreateRegDB(LPCWSTR pszUserSid, IRegDB** ppDB)
{
    HRESULT hr = S_OK;
    *ppDB = NULL;

    CRegDB* pDB = new CRegDB(pszUserSid, &hr);
    if (pDB == NULL)
        return E_OUTOFMEMORY;
    if (FAILED(hr))
    {
        delete pDB;
        return hr;
    }
    *ppDB = pDB;
    pDB->AddRef();
    return S_OK;
}

//+---------------------------------------------------------------------------------------------
// CRegRowEnum
//----------------------------------------------------------------------------------------------

// 76b9a40a (the binary takes the table and keeps nothing of it)
CRegRowEnum::CRegRowEnum(CTable* /* pTable */)
    : m_cRef(1), m_rows(10)
{
    m_pos = NULL;
    m_cLeft = 0;
    m_cRows = 0;
}

// 76b9a435
CRegRowEnum::~CRegRowEnum()
{
    m_rows.RemoveAll();
}

// 76b9a268
STDMETHODIMP CRegRowEnum::QueryInterface(REFIID riid, void** ppv)
{
    if (ppv == NULL)
        return E_POINTER;
    if (riid != IID_IRegRowEnum && riid != IID_IUnknown)
        return E_NOINTERFACE;       // (the binary leaves *ppv as it is)
    AddRef();
    *ppv = (IRegRowEnum*)this;
    return S_OK;
}

// 76b8985c (the same code as other AddRefs of a count at +4)
STDMETHODIMP_(ULONG) CRegRowEnum::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

// 76b9a732
STDMETHODIMP_(ULONG) CRegRowEnum::Release()
{
    LONG cRef = InterlockedDecrement(&m_cRef);
    if (cRef == 0)
    {
        delete this;
        return 0;
    }
    return m_cRef;
}

// 76b9a483
STDMETHODIMP CRegRowEnum::Reset()
{
    m_cLeft = m_cRows;
    m_pos = m_rows.GetHeadPosition();
    return m_pos == NULL ? S_FALSE : S_OK;
}

// 76b9a2b9
STDMETHODIMP CRegRowEnum::GetCount(ULONG* pcRows)
{
    if (pcRows == NULL)
        return E_POINTER;
    *pcRows = m_cLeft;
    return S_OK;
}

// 76b9a44e
HRESULT CRegRowEnum::GetNext(IRegRow** ppRow)
{
    *ppRow = NULL;
    if (m_pos == NULL)
        return S_OK;
    *ppRow = m_rows.GetNext(m_pos);
    if (m_cLeft - 1 >= m_cLeft)
        return E_UNEXPECTED;
    m_cLeft--;
    return S_OK;
}

// 76b9a49d
STDMETHODIMP CRegRowEnum::Next(ULONG celt, IRegRow** rgRows, ULONG* pcFetched)
{
    if (rgRows == NULL || pcFetched == NULL)
        return E_POINTER;
    if (celt == 0)
        return S_FALSE;

    HRESULT hr = S_OK;
    ULONG i;
    for (i = 0; i < celt; i++)
    {
        if (m_pos == NULL)
        {
            hr = S_FALSE;
            break;
        }
        hr = GetNext(&rgRows[i]);
        if (FAILED(hr))
            break;
        rgRows[i]->AddRef();
    }
    *pcFetched = i;
    if (i < celt)
        memset(&rgRows[i], 0, (celt - i) * sizeof(IRegRow*));
    return hr;
}

// 76b9a711
void CRegRowEnum::Add(IRegRow* pRow)
{
    pRow->AddRef();
    m_rows.AddTail(pRow);
    m_cRows++;
}

//+---------------------------------------------------------------------------------------------
// CTable
//----------------------------------------------------------------------------------------------

// 76b9a8d4: opens (creates) the key of the table; *phr S_FALSE when it was created
CTable::CTable(HKEY hkeyDB, int iTable, ULONG cFields, const ES_FIELD* pFields,
               LPSECURITY_ATTRIBUTES psa, HRESULT* phr)
    : m_rows(10), m_lock(500)
{
    m_cRef = 0;
    m_pFields = pFields;
    m_cFields = cFields;
    m_hkey = NULL;
    m_iTable = iTable;
    m_psa = psa;

    DWORD dwDisposition;
    LONG lErr = RegCreateKeyExW(hkeyDB, s_rgpszTables[iTable], 0, NULL, 0, KEY_ALL_ACCESS, psa,
                                &m_hkey, &dwDisposition);
    if (lErr == ERROR_SUCCESS)
        *phr = (dwDisposition == REG_CREATED_NEW_KEY) ? S_FALSE : S_OK;
    else
        *phr = HRESULT_FROM_WIN32(lErr);
}

// 76b9a966
CTable::~CTable()
{
    if (m_hkey != NULL)
        RegCloseKey(m_hkey);
}

// 76b9ac18
HRESULT CTable::Create(HKEY hkeyDB, int iTable, ULONG cFields, const ES_FIELD* pFields,
                       LPSECURITY_ATTRIBUTES psa, CTable** ppTable)
{
    HRESULT hr = S_OK;
    CTable* pTable = new CTable(hkeyDB, iTable, cFields, pFields, psa, &hr);
    *ppTable = pTable;
    if (pTable == NULL)
    {
        hr = E_OUTOFMEMORY;
    }
    else if (FAILED(hr))
    {
        delete pTable;
        *ppTable = NULL;
    }
    return hr;
}

// 76b9a204
STDMETHODIMP CTable::QueryInterface(REFIID riid, void** ppv)
{
    if (ppv == NULL)
        return E_POINTER;
    if (riid != IID_IRegTable && riid != IID_IUnknown)
    {
        *ppv = NULL;
        return E_NOINTERFACE;
    }
    AddRef();
    *ppv = (IRegTable*)this;
    return S_OK;
}

// 76b9a257
STDMETHODIMP_(ULONG) CTable::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

// 76b9a9b2
STDMETHODIMP_(ULONG) CTable::Release()
{
    LONG cRef = InterlockedDecrement(&m_cRef);
    if (cRef == 0)
    {
        delete this;
        return 0;
    }
    return m_cRef;
}

// 76b9a9de: the last reference of a row went: it leaves the map; with fDeleteKey (the row was
// marked deleted) its key and its subkeys (one level: property bags) go too
HRESULT CTable::RemoveRow(LPCWSTR pszKey, BOOL fDeleteKey)
{
    HRESULT hr = S_OK;
    HKEY hkey = NULL;
    LONG lErr;

    m_lock.Lock();
    __try
    {
        m_rows.RemoveKey(pszKey);
        if (!(BYTE)fDeleteKey)
            __leave;

        lErr = RegOpenKeyExW(m_hkey, pszKey, 0, KEY_ALL_ACCESS, &hkey);
        if (lErr == ERROR_FILE_NOT_FOUND)
        {
            hr = S_FALSE;
            __leave;
        }
        if (lErr != ERROR_SUCCESS)
        {
            hr = HRESULT_FROM_WIN32(lErr);
            __leave;
        }
        for (;;)
        {
            WCHAR szSubKey[MAX_PATH];
            DWORD cchSubKey = MAX_PATH;
            FILETIME ft;
            lErr = RegEnumKeyExW(hkey, 0, szSubKey, &cchSubKey, NULL, NULL, NULL, &ft);
            if (lErr == ERROR_NO_MORE_ITEMS)
            {
                lErr = RegDeleteKeyW(m_hkey, pszKey);
                if (lErr != ERROR_SUCCESS)
                    hr = HRESULT_FROM_WIN32(lErr);
                break;
            }
            if (lErr != ERROR_SUCCESS)
            {
                hr = E_UNEXPECTED;
                break;
            }
            lErr = RegDeleteKeyW(hkey, szSubKey);
            if (lErr != ERROR_SUCCESS)
            {
                hr = HRESULT_FROM_WIN32(lErr);
                break;
            }
        }
    }
    __finally
    {
        if (hkey != NULL)
            RegCloseKey(hkey);
        m_lock.Unlock();
    }
    return hr;
}

// 76b9ad30: the row of a key, from the map or opened from the registry (and put in the map)
HRESULT CTable::OpenRow(LPCWSTR pszKey, CRow** ppRow)
{
    HRESULT hr = S_OK;
    CRow* pRow = NULL;

    *ppRow = NULL;
    m_lock.Lock();
    __try
    {
        if (m_rows.Lookup(pszKey, pRow))
        {
            if (pRow->IsDeleted())
            {
                pRow = NULL;
                hr = HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
            }
            else
            {
                pRow->AddRef();
            }
        }
        else
        {
            hr = CRow::OpenKey(this, pszKey, &pRow);
            if (SUCCEEDED(hr))
                m_rows[pszKey] = pRow;
        }
        *ppRow = pRow;
    }
    __finally
    {
        m_lock.Unlock();
    }
    return hr;
}

// 76b9af60
STDMETHODIMP CTable::GetRow(LPCWSTR pszKey, IRegRow** ppRow)
{
    CRow* pRow = NULL;
    HRESULT hr = OpenRow(pszKey, &pRow);
    *ppRow = pRow;
    return hr;
}

// 76b9ac77
STDMETHODIMP CTable::CreateRow(LPCWSTR pszKey, BOOL fVolatile, IRegRow** ppRow)
{
    HRESULT hr = S_OK;
    CRow* pRow = NULL;

    m_lock.Lock();
    __try
    {
        if (m_rows.Lookup(pszKey, pRow))
        {
            pRow->AddRef();
            if (pRow->IsDeleted())
            {
                // deleted and created again: it stays
                pRow->Undelete();
                hr = S_OK;
            }
            else
            {
                hr = S_FALSE;
            }
        }
        else
        {
            hr = CRow::CreateKey(this, pszKey, fVolatile != FALSE, &pRow);
            if (SUCCEEDED(hr))
                m_rows[pszKey] = pRow;
        }
        *ppRow = pRow;
    }
    __finally
    {
        m_lock.Unlock();
    }
    return hr;
}

// 76b9aaf2 (the part under the table's lock is QueryLocked here, the cursor and the parser being
// objects with destructors that this compiler cannot have beside a __try)
STDMETHODIMP CTable::Query(LPCWSTR pszCriteria, BOOL fIncludeInactive, int* pErrorIndex,
                           IRegRowEnum** ppEnum)
{
    if (pszCriteria == NULL)
        return E_INVALIDARG;
    if (pErrorIndex == NULL || ppEnum == NULL)
        return E_POINTER;
    *ppEnum = NULL;

    PARAM_INFO info;
    info.numColumns = (int)m_cFields;
    info.columns = (QUERY_COLUMN*)m_pFields;

    CQueryParser parser;
    IQuery* pQuery = NULL;
    HRESULT hr = parser.Parse(&info, pszCriteria, &pQuery, pErrorIndex);
    if (SUCCEEDED(hr))
    {
        CRegRowEnum* pEnum = new CRegRowEnum(this);
        if (pEnum == NULL)
        {
            hr = E_OUTOFMEMORY;
        }
        else
        {
            CTableCursor cursor(this, pEnum, fIncludeInactive != FALSE);
            hr = QueryLocked(pQuery, &cursor, pEnum, ppEnum);
        }
    }
    return hr;
}

HRESULT CTable::QueryLocked(IQuery* pQuery, IQueryRowSource* pSource, CRegRowEnum* pEnum,
                            IRegRowEnum** ppEnum)
{
    HRESULT hr;

    m_lock.Lock();
    __try
    {
        hr = pQuery->Evaluate(pSource);
        pQuery->Release();
        if (SUCCEEDED(hr))
            *ppEnum = pEnum;
        else
            delete pEnum;
    }
    __finally
    {
        m_lock.Unlock();
    }
    return hr;
}

//+---------------------------------------------------------------------------------------------
// CTableCursor: what the query engine asks of the table
//----------------------------------------------------------------------------------------------

// 76b943d4 (es.dll's one E_NOTIMPL method of three arguments): the cursor is not a COM object
STDMETHODIMP CTableCursor::QueryInterface(REFIID, void**)
{
    return E_NOTIMPL;
}

// 76b9af83: it lives on the stack
STDMETHODIMP_(ULONG) CTableCursor::AddRef()
{
    return 1;
}

STDMETHODIMP_(ULONG) CTableCursor::Release()
{
    return 1;
}

// 76b9a1d3
void CTableCursor::ReleaseCurrent()
{
    if (m_pCurrent != NULL)
    {
        m_pCurrent->UnlockRead();
        m_pCurrent->Release();
        m_pCurrent = NULL;
    }
}

// 76b9ade1: the next row (active unless the query wants all); S_FALSE at the end. Rows deleted
// meanwhile are passed over.
STDMETHODIMP CTableCursor::MoveNext()
{
    for (;;)
    {
        WCHAR szKey[117];
        DWORD cchKey;
        FILETIME ft;
        HRESULT hr;

        ReleaseCurrent();
        cchKey = 117;
        LONG lErr = RegEnumKeyExW(m_pTable->m_hkey, m_iKey, szKey, &cchKey, NULL, NULL, NULL, &ft);
        if (lErr == ERROR_NO_MORE_ITEMS)
            return S_FALSE;
        if (lErr != ERROR_SUCCESS)
            return HRESULT_FROM_WIN32(lErr);
        m_iKey++;

        hr = m_pTable->OpenRow(szKey, &m_pCurrent);
        if (FAILED(hr))
        {
            if (hr == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND))
                continue;
            return hr;
        }
        m_pCurrent->LockRead();
        if (m_fIncludeInactive)
            return hr;

        DWORD dwActive, dwType = REG_DWORD, cb = sizeof(DWORD);
        if (RegQueryValueExW(m_pCurrent->GetHKey(), REGDB_ACTIVE_VALUE, NULL, &dwType,
                             (BYTE*)&dwActive, &cb) != ERROR_SUCCESS)
            return REGDB_E_ROWINCOMPLETE;
        if (dwActive != 0)
            return hr;
    }
}

// 76b9aeb8: the row of a key (the key field's value, a VT_CLSID); S_FALSE when there is none or it
// is inactive
STDMETHODIMP CTableCursor::Seek(ULONG /* iField */, PROPVARIANT* varKey)
{
    WCHAR szKey[39];

    ReleaseCurrent();
    ES_ASSERT(varKey->vt == VT_CLSID, ES_CAT_TIER1);       // "varKey->vt == VT_CLSID"
    StringFromGUID2(*varKey->puuid, szKey, 39);
    if (FAILED(m_pTable->OpenRow(szKey, &m_pCurrent)))
        return S_FALSE;
    m_pCurrent->LockRead();
    if (m_fIncludeInactive)
        return S_OK;

    DWORD dwActive, dwType = REG_DWORD, cb = sizeof(DWORD);
    if (RegQueryValueExW(m_pCurrent->GetHKey(), REGDB_ACTIVE_VALUE, NULL, &dwType,
                         (BYTE*)&dwActive, &cb) != ERROR_SUCCESS)
        return REGDB_E_ROWINCOMPLETE;
    return dwActive != 0 ? S_OK : S_FALSE;
}

// 76b9a889: the current row is in the result
STDMETHODIMP CTableCursor::Accept()
{
    m_pEnum->Add(m_pCurrent);
    ReleaseCurrent();
    return S_OK;
}

// 76b9a1f2: it is not
STDMETHODIMP CTableCursor::Reject()
{
    ReleaseCurrent();
    return S_OK;
}

// 76b9a8a6: the current row is in the result when it satisfies the terms
STDMETHODIMP CTableCursor::Evaluate(ULONG cTerms, QUERY_TERM* pTerms)
{
    HRESULT hr = m_pCurrent->EvaluateTerms(cTerms, pTerms);
    if (hr == S_OK)
        m_pEnum->Add(m_pCurrent);
    return hr;
}

// 76b943d4
STDMETHODIMP CTableCursor::Unused(void*, void*)
{
    return E_NOTIMPL;
}
