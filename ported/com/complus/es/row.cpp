//
// row.cpp: a row of the registry store of COM+ Events (tier3\regdb\row.cpp of the original tree).
//
// Reconstructed from es.dll of XP SP1 (76b9b004-76b9bf52; no tree has the source). A row is a
// subkey of its table; each field is a value named after the field (ES_FIELD): strings and the
// VT_CLSID fields (whose values are BSTRs) as REG_SZ, the integer types and VT_BOOL as REG_DWORD,
// floating, currency, date, decimal and VT_VECTOR|VT_UI1 as REG_BINARY. "Active" (REG_DWORD) says
// whether the row is committed. A property bag is a subkey of the row with one value per property:
// REG_SZ for a VT_BSTR, else REG_BINARY of the VARTYPE (a DWORD) followed by the value's bytes.
//

#include "es.h"
#include "row.h"
#include "tier2.h"     // the fields of a subscription (CRow::CRow)

//+---------------------------------------------------------------------------------------------
// The values of the fields
//----------------------------------------------------------------------------------------------

// 76b9b3d7 (the type of the value is that of the field; a string is stored without its terminating
// null, as the binary does: SysStringByteLen of the BSTR)
HRESULT RegDBWriteValue(HKEY hkey, const ES_FIELD* pField, PROPVARIANT* pvar)
{
    DWORD dwType;
    DWORD cb;
    const BYTE* pData;
    DWORD dwValue;

    switch (pField->vt)
    {
    case VT_I1:
        dwValue = (DWORD)(LONG)(signed char)pvar->cVal;
        goto Dword;
    case VT_UI1:
        dwValue = pvar->bVal;
        goto Dword;
    case VT_UI2:
        dwValue = pvar->uiVal;
        goto Dword;
    case VT_I2:
    case VT_BOOL:
        dwValue = (DWORD)(LONG)pvar->iVal;
        goto Dword;
    case VT_I4:
    case VT_ERROR:
    case VT_UI4:
    case VT_INT:
    case VT_UINT:
        dwValue = (DWORD)pvar->lVal;
    Dword:
        dwType = REG_DWORD;
        pData = (const BYTE*)&dwValue;
        cb = sizeof(DWORD);
        break;

    case VT_R4:
        dwType = REG_BINARY;
        pData = (const BYTE*)&pvar->fltVal;
        cb = 4;
        break;
    case VT_R8:
    case VT_CY:
    case VT_DATE:
        dwType = REG_BINARY;
        pData = (const BYTE*)&pvar->dblVal;
        cb = 8;
        break;
    case VT_DECIMAL:
        // the DECIMAL overlays the whole PROPVARIANT
        dwType = REG_BINARY;
        pData = (const BYTE*)pvar;
        cb = 16;
        break;

    case VT_BSTR:
    case VT_CLSID:
        dwType = REG_SZ;
        pData = (const BYTE*)pvar->bstrVal;
        cb = SysStringByteLen(pvar->bstrVal);
        break;

    case VT_VECTOR | VT_UI1:
        dwType = REG_BINARY;
        pData = pvar->caub.pElems;
        cb = pvar->caub.cElems;
        break;

    default:
        return E_FAIL;
    }

    LONG lErr = RegSetValueExW(hkey, pField->pszName, 0, dwType, pData, cb);
    if (lErr != ERROR_SUCCESS)
        return HRESULT_FROM_WIN32(lErr);
    return S_OK;
}

// 76b9b50b: VT_EMPTY and S_FALSE for a value that is not there (REGDB_E_ROWINCOMPLETE when the
// field is required)
HRESULT RegDBReadValue(HKEY hkey, const ES_FIELD* pField, PROPVARIANT* pvar)
{
    DWORD dwType;
    DWORD cb = MAX_PATH;
    BYTE* pData;
    LONG lErr;

    PropVariantInit(pvar);
    pData = (BYTE*)_alloca(MAX_PATH);
    lErr = RegQueryValueExW(hkey, pField->pszName, NULL, &dwType, pData, &cb);
    if (lErr == ERROR_MORE_DATA)
    {
        pData = (BYTE*)_alloca((cb + 3) & ~3);
        lErr = RegQueryValueExW(hkey, pField->pszName, NULL, &dwType, pData, &cb);
    }
    if (lErr != ERROR_SUCCESS)
    {
        if (lErr == ERROR_FILE_NOT_FOUND)
            return (pField->dwFlags & ES_FIELD_REQUIRED) ? REGDB_E_ROWINCOMPLETE : S_FALSE;
        return HRESULT_FROM_WIN32(lErr);
    }

    VARTYPE vt = pField->vt;
    if (dwType == REG_SZ)
    {
        if (vt != VT_BSTR && vt != VT_CLSID)
            return E_UNEXPECTED;
        pvar->vt = VT_BSTR;
        pvar->bstrVal = SysAllocString((LPCWSTR)pData);
        if (pvar->bstrVal == NULL)
            return E_OUTOFMEMORY;
        return S_OK;
    }
    if (dwType == REG_DWORD)
    {
        DWORD dwValue = *(DWORD*)pData;
        pvar->vt = vt;
        switch (vt)
        {
        case VT_I1:
        case VT_UI1:
            pvar->bVal = (BYTE)dwValue;
            return S_OK;
        case VT_I2:
        case VT_BOOL:
        case VT_UI2:
            pvar->uiVal = (USHORT)dwValue;
            return S_OK;
        case VT_I4:
        case VT_ERROR:
        case VT_UI4:
        case VT_INT:
        case VT_UINT:
            pvar->ulVal = dwValue;
            return S_OK;
        }
        return E_FAIL;
    }
    if (dwType == REG_BINARY)
    {
        if (vt == (VT_VECTOR | VT_UI1))
        {
            pvar->vt = vt;
            pvar->caub.cElems = cb;
            pvar->caub.pElems = (UCHAR*)CoTaskMemAlloc(cb);
            if (pvar->caub.pElems == NULL)
                return E_OUTOFMEMORY;
            memcpy(pvar->caub.pElems, pData, cb);
            return S_OK;
        }

        void* pDest;
        DWORD cbValue;
        switch (vt)
        {
        case VT_R4:
            pDest = &pvar->fltVal;
            cbValue = 4;
            break;
        case VT_R8:
        case VT_CY:
        case VT_DATE:
            pDest = &pvar->dblVal;
            cbValue = 8;
            break;
        case VT_DECIMAL:
            pDest = pvar;
            cbValue = 16;
            break;
        default:
            return E_FAIL;
        }
        pvar->vt = vt;
        memcpy(pDest, pData, cbValue);
        return S_OK;
    }
    return E_FAIL;
}

//+---------------------------------------------------------------------------------------------
// The values of a property bag
//----------------------------------------------------------------------------------------------

// 76b9b6c3
static HRESULT WriteBagValue(HKEY hkey, LPCWSTR pszName, PROPVARIANT* pvar)
{
    DWORD cbValue = 8;
    const BYTE* pValue;

    switch (pvar->vt)
    {
    case VT_EMPTY:
        cbValue = 0;
        pValue = NULL;
        break;
    case VT_BSTR:
        cbValue = SysStringByteLen(pvar->bstrVal) + sizeof(WCHAR);
        pValue = (const BYTE*)pvar->bstrVal;
        break;
    case VT_I2:
    case VT_BOOL:
    case VT_UI2:
        cbValue = 2;
        pValue = (const BYTE*)&pvar->iVal;
        break;
    case VT_I4:
    case VT_R4:
    case VT_ERROR:
    case VT_UI4:
    case VT_INT:
    case VT_UINT:
        cbValue = 4;
        pValue = (const BYTE*)&pvar->lVal;
        break;
    case VT_R8:
    case VT_CY:
    case VT_DATE:
        pValue = (const BYTE*)&pvar->dblVal;
        break;
    case VT_DECIMAL:
        cbValue = 16;
        pValue = (const BYTE*)pvar;
        break;
    case VT_I1:
    case VT_UI1:
        cbValue = 1;
        pValue = (const BYTE*)&pvar->bVal;
        break;
    default:
        return E_FAIL;
    }

    DWORD dwType;
    DWORD cb;
    BYTE* pData;
    if (pvar->vt == VT_BSTR)
    {
        cb = cbValue;
        pData = (BYTE*)_alloca((cb + 3) & ~3);
        dwType = REG_SZ;
        memcpy(pData, pValue, cbValue);
    }
    else
    {
        cb = cbValue + sizeof(DWORD);
        pData = (BYTE*)_alloca((cb + 3) & ~3);
        *(DWORD*)pData = pvar->vt;
        dwType = REG_BINARY;
        if (pValue != NULL)
            memcpy(pData + sizeof(DWORD), pValue, cbValue);
    }

    LONG lErr = RegSetValueExW(hkey, pszName, 0, dwType, pData, cb);
    if (lErr != ERROR_SUCCESS)
        return HRESULT_FROM_WIN32(lErr);
    return S_OK;
}

// 76b9b7e1
static HRESULT DecodeBagValue(const BYTE* pData, DWORD dwType, DWORD /* cb */, PROPVARIANT* pvar)
{
    if (dwType == REG_SZ)
    {
        pvar->vt = VT_BSTR;
        pvar->bstrVal = SysAllocString((LPCWSTR)pData);
        return S_OK;
    }

    VARTYPE vt = (VARTYPE)*(const DWORD*)pData;
    void* pDest = &pvar->iVal;
    DWORD cbValue;

    pvar->vt = vt;
    switch (vt)
    {
    case VT_EMPTY:
        return S_OK;
    case VT_I1:
    case VT_UI1:
        cbValue = 1;
        break;
    case VT_I2:
    case VT_BOOL:
    case VT_UI2:
        cbValue = 2;
        break;
    case VT_I4:
    case VT_R4:
    case VT_ERROR:
    case VT_UI4:
    case VT_INT:
    case VT_UINT:
        cbValue = 4;
        break;
    case VT_R8:
    case VT_CY:
    case VT_DATE:
        cbValue = 8;
        break;
    case VT_DECIMAL:
        pDest = pvar;
        cbValue = 16;
        break;
    default:
        return E_FAIL;
    }
    memcpy(pDest, pData + sizeof(DWORD), cbValue);
    return S_OK;
}

// 76b9b898: the iValue'th value of a property bag key; S_FALSE after the last
static HRESULT ReadBagValue(HKEY hkey, DWORD iValue, LPWSTR* ppszName, PROPVARIANT* pvar)
{
    WCHAR szName[MAX_PATH];
    DWORD cchName = MAX_PATH;
    DWORD cb = 0;
    DWORD dwType;
    HRESULT hr;

    // (the binary goes on with any other error of RegEnumValueW)
    if (RegEnumValueW(hkey, iValue, szName, &cchName, NULL, NULL, NULL, &cb) == ERROR_NO_MORE_ITEMS)
        return S_FALSE;

    BYTE* pData = (BYTE*)_alloca((cb + 3) & ~3);
    LONG lErr = RegQueryValueExW(hkey, szName, NULL, &dwType, pData, &cb);
    if (lErr != ERROR_SUCCESS)
    {
        if (lErr == ERROR_FILE_NOT_FOUND)
            return S_FALSE;
        return HRESULT_FROM_WIN32(lErr);
    }
    PropVariantInit(pvar);
    hr = DecodeBagValue(pData, dwType, cb, pvar);
    if (SUCCEEDED(hr))
        *ppszName = EsStrDup(szName);
    return hr;
}

//+---------------------------------------------------------------------------------------------
// CRow
//----------------------------------------------------------------------------------------------

// 76b9b979: a subscription row that is neither new nor volatile but has no subscriber (no
// SubscriberCLSID, no SubscriberMoniker) is a transient subscription's key left over: it is taken as
// volatile. A created row is inactive until activated.
CRow::CRow(CTable* pTable, HKEY hkey, LPWSTR pszKey, BOOL fCreated, BOOL fVolatile)
    : m_rwlock(0)
{
    m_pTable = pTable;
    m_hkey = hkey;
    m_pszKey = pszKey;
    m_cRef = 0;
    m_cDeleted = 0;
    m_fCreated = (BYTE)fCreated;
    m_fVolatile = (BYTE)fVolatile;
    m_pTable->AddRef();

    if (m_pTable->m_iTable == REGDB_TABLE_SUBSCRIPTIONS && !m_fCreated && !m_fVolatile)
    {
        DWORD cb = 0;
        if (RegQueryValueExW(hkey, g_rgSubscriptionFields[ES_SUBF_SUBSCRIBER_CLSID].pszName, NULL,
                             NULL, NULL, &cb) == ERROR_FILE_NOT_FOUND &&
            RegQueryValueExW(hkey, g_rgSubscriptionFields[ES_SUBF_SUBSCRIBER_MONIKER].pszName, NULL,
                             NULL, NULL, &cb) == ERROR_FILE_NOT_FOUND)
        {
            m_fVolatile = TRUE;
        }
    }
    if (m_fCreated)
        Deactivate();
}

// 76b9ba1f
CRow::~CRow()
{
    if (m_hkey != NULL)
        RegCloseKey(m_hkey);
    m_pTable->RemoveRow(m_pszKey, m_cDeleted > 0);
    m_pTable->Release();
    CoTaskMemFree(m_pszKey);
}

// 76b9ba64
HRESULT CRow::Create(CTable* pTable, HKEY hkey, LPCWSTR pszKey, BOOL fCreated, BOOL fVolatile,
                     CRow** ppRow)
{
    LPWSTR pszCopy = EsStrDup(pszKey);
    if (pszCopy == NULL)
        return E_OUTOFMEMORY;
    *ppRow = new CRow(pTable, hkey, pszCopy, fCreated, fVolatile);
    return *ppRow != NULL ? S_OK : E_OUTOFMEMORY;
}

// 76b9bab9 (the reference returned is the caller's; the map holds none)
HRESULT CRow::OpenKey(CTable* pTable, LPCWSTR pszKey, CRow** ppRow)
{
    HKEY hkey = NULL;
    LONG lErr = RegOpenKeyExW(pTable->m_hkey, pszKey, 0, KEY_ALL_ACCESS, &hkey);
    if (lErr != ERROR_SUCCESS)
    {
        *ppRow = NULL;
        return HRESULT_FROM_WIN32(lErr);
    }
    HRESULT hr = Create(pTable, hkey, pszKey, FALSE, FALSE, ppRow);
    if (FAILED(hr))
        return hr;
    (*ppRow)->AddRef();
    return S_OK;
}

// 76b9bb1f
HRESULT CRow::CreateKey(CTable* pTable, LPCWSTR pszKey, BOOL fVolatile, CRow** ppRow)
{
    HKEY hkey = NULL;
    DWORD dwDisposition;
    LONG lErr = RegCreateKeyExW(pTable->m_hkey, pszKey, 0, NULL,
                                (BYTE)fVolatile ? REG_OPTION_VOLATILE : REG_OPTION_NON_VOLATILE,
                                KEY_ALL_ACCESS, pTable->m_psa, &hkey, &dwDisposition);
    if (lErr != ERROR_SUCCESS)
    {
        *ppRow = NULL;
        return HRESULT_FROM_WIN32(lErr);
    }
    HRESULT hr = Create(pTable, hkey, pszKey, dwDisposition == REG_CREATED_NEW_KEY, fVolatile, ppRow);
    if (FAILED(hr))
        return hr;
    (*ppRow)->AddRef();
    return S_OK;
}

// 76b9b168
STDMETHODIMP CRow::QueryInterface(REFIID riid, void** ppv)
{
    if (ppv == NULL)
        return E_POINTER;
    if (riid != IID_IRegRow && riid != IID_IUnknown)
    {
        *ppv = NULL;
        return E_NOINTERFACE;
    }
    AddRef();
    *ppv = (IRegRow*)this;
    return S_OK;
}

// 76b9b1bb: the count is under the table's lock (the table finds rows by key under it)
STDMETHODIMP_(ULONG) CRow::AddRef()
{
    ULONG cRef = 0;

    __try
    {
        m_pTable->GetLock()->Lock();
        cRef = ++m_cRef;
    }
    __finally
    {
        m_pTable->GetLock()->Unlock();
    }
    return cRef;
}

// 76b9be4e
STDMETHODIMP_(ULONG) CRow::Release()
{
    ULONG cRef = 0;
    CTable* pTable = m_pTable;

    pTable->AddRef();
    __try
    {
        pTable->GetLock()->Lock();
        cRef = --m_cRef;
        if (cRef == 0)
            delete this;
    }
    __finally
    {
        pTable->GetLock()->Unlock();
    }
    pTable->Release();
    return cRef;
}

// 76b9bbbc
STDMETHODIMP CRow::GetValue(ULONG iField, PROPVARIANT* pvar)
{
    if (pvar == NULL)
        return E_POINTER;
    if (iField >= m_pTable->m_cFields)
        return E_INVALIDARG;
    return RegDBReadValue(m_hkey, &m_pTable->m_pFields[iField], pvar);
}

// 76b9bbfa
STDMETHODIMP CRow::SetValue(ULONG iField, PROPVARIANT* pvar)
{
    if (pvar == NULL || iField >= m_pTable->m_cFields)
        return E_INVALIDARG;
    return RegDBWriteValue(m_hkey, &m_pTable->m_pFields[iField], pvar);
}

// 76b9bc31: S_FALSE when the bag is not there (the outputs untouched); the vectors are allocated
// on the task allocator of the process (g_pMalloc)
STDMETHODIMP CRow::GetPropertyBag(LPCWSTR pszSubKey, PROPVARIANT* pvarNames, PROPVARIANT* pvarValues)
{
    if (pszSubKey == NULL || pvarNames == NULL || pvarValues == NULL)
        return E_INVALIDARG;

    HRESULT hr = S_OK;
    HKEY hkey = NULL;
    DWORD cValues = 0;
    FILETIME ft;

    LONG lErr = RegOpenKeyExW(m_hkey, pszSubKey, 0, KEY_ALL_ACCESS, &hkey);
    if (lErr == ERROR_FILE_NOT_FOUND)
    {
        hr = S_FALSE;
    }
    else if (lErr != ERROR_SUCCESS)
    {
        hr = HRESULT_FROM_WIN32(lErr);
    }
    else
    {
        lErr = RegQueryInfoKeyW(hkey, NULL, NULL, NULL, NULL, NULL, NULL, &cValues, NULL, NULL,
                                NULL, &ft);
        if (lErr != ERROR_SUCCESS)
        {
            hr = HRESULT_FROM_WIN32(lErr);
        }
        else if (cValues > 0)
        {
            pvarNames->calpwstr.cElems = cValues;
            pvarNames->vt = VT_VECTOR | VT_LPWSTR;
            pvarNames->calpwstr.pElems = (LPWSTR*)g_pMalloc->Alloc(cValues * sizeof(LPWSTR));
            if (pvarNames->calpwstr.pElems == NULL)
            {
                hr = E_OUTOFMEMORY;
                goto Done;
            }
            pvarValues->capropvar.cElems = cValues;
            pvarValues->vt = VT_VECTOR | VT_VARIANT;
            pvarValues->capropvar.pElems = (PROPVARIANT*)g_pMalloc->Alloc(cValues * sizeof(PROPVARIANT));
            if (pvarValues->capropvar.pElems == NULL)
            {
                hr = E_OUTOFMEMORY;
                goto Done;
            }
            for (DWORD i = 0; i < cValues; i++)
            {
                hr = ReadBagValue(hkey, i, &pvarNames->calpwstr.pElems[i],
                                  &pvarValues->capropvar.pElems[i]);
                if (hr != S_OK)
                    break;
            }
            if (hr == S_FALSE)
                hr = S_OK;
        }
    }
Done:
    if (hkey != NULL)
        RegCloseKey(hkey);
    return hr;
}

// 76b9bd78: S_FALSE when there is nothing to keep; the subkey is volatile when the row is
STDMETHODIMP CRow::SetPropertyBag(LPCWSTR pszSubKey, PROPVARIANT* pvarNames, PROPVARIANT* pvarValues)
{
    if (pszSubKey == NULL)
        return E_INVALIDARG;
    if (pvarNames == NULL || pvarValues == NULL || pvarNames->calpwstr.cElems == 0)
        return S_FALSE;

    HRESULT hr = S_OK;
    HKEY hkey = NULL;
    DWORD dwDisposition;
    LONG lErr = RegCreateKeyExW(m_hkey, pszSubKey, 0, NULL,
                                m_fVolatile ? REG_OPTION_VOLATILE : REG_OPTION_NON_VOLATILE,
                                KEY_ALL_ACCESS, m_pTable->m_psa, &hkey, &dwDisposition);
    if (lErr != ERROR_SUCCESS)
    {
        hr = HRESULT_FROM_WIN32(lErr);
    }
    else
    {
        ULONG cValues = pvarNames->calpwstr.cElems;
        for (ULONG i = 0; i < cValues; i++)
        {
            hr = WriteBagValue(hkey, pvarNames->calpwstr.pElems[i], &pvarValues->capropvar.pElems[i]);
            if (FAILED(hr))
                break;
        }
    }
    if (hkey != NULL)
        RegCloseKey(hkey);
    return hr;
}

// The row as the query engine sees it when one row is matched against a criteria (vtable
// 76b7cee8, on the stack of CRow::Match): one row, accepted or rejected.
class CRowEvaluator : public IQueryRowSource
{
public:
    CRowEvaluator(CRow* pRow) : m_pRow(pRow), m_fFirst(TRUE), m_fMatched(FALSE) { }

    // 76b943d4, 76b9af83 (the same code as the table cursor's)
    STDMETHOD(QueryInterface)(REFIID, void**) { return E_NOTIMPL; }
    STDMETHOD_(ULONG, AddRef)() { return 1; }
    STDMETHOD_(ULONG, Release)() { return 1; }

    // 76b7d099 (the same code as the firing agent's one-row source): one row, then the end
    STDMETHOD(MoveNext)()
    {
        if (m_fFirst)
        {
            m_fFirst = FALSE;
            return S_OK;
        }
        return S_FALSE;
    }

    // 76b9af89: S_OK when the row's key is the CLSID
    STDMETHOD(Seek)(ULONG /* iField */, PROPVARIANT* varKey)
    {
        CLSID clsid;
        ES_ASSERT(varKey->vt == VT_CLSID, ES_CAT_TIER1);   // "varKey->vt == VT_CLSID"
        CLSIDFromString((LPOLESTR)m_pRow->GetKeyName(), &clsid);
        return memcmp(&clsid, varKey->puuid, sizeof(CLSID)) != 0 ? S_FALSE : S_OK;
    }

    // 76b9afd6, 76b9afe3
    STDMETHOD(Accept)()
    {
        m_fMatched = TRUE;
        return S_OK;
    }
    STDMETHOD(Reject)()
    {
        m_fMatched = FALSE;
        return S_OK;
    }

    // 76b9b958
    STDMETHOD(Evaluate)(ULONG cTerms, QUERY_TERM* pTerms)
    {
        HRESULT hr = m_pRow->EvaluateTerms(cTerms, pTerms);
        m_fMatched = (hr == S_OK);
        return hr;
    }

    // 76b943d4
    STDMETHOD(Unused)(void*, void*) { return E_NOTIMPL; }

    CRow* m_pRow;                           // +04
    BYTE m_fFirst;                          // +08
    BYTE m_fMatched;                        // +09
};

// 76b9bec7
STDMETHODIMP CRow::Match(LPCWSTR pszCriteria, int* pErrorIndex)
{
    PARAM_INFO info;
    info.numColumns = (int)m_pTable->m_cFields;
    info.columns = (QUERY_COLUMN*)m_pTable->m_pFields;

    CQueryParser parser;
    IQuery* pQuery = NULL;
    HRESULT hr = parser.Parse(&info, pszCriteria, &pQuery, pErrorIndex);
    if (SUCCEEDED(hr))
    {
        CRowEvaluator evaluator(this);
        hr = pQuery->Evaluate(&evaluator);
        if (SUCCEEDED(hr))
            hr = evaluator.m_fMatched ? S_OK : S_FALSE;
        pQuery->Release();
    }
    return hr;
}

// 76b9b211
STDMETHODIMP CRow::GetKey(LPWSTR* ppszKey)
{
    if (ppszKey == NULL)
        return E_POINTER;
    *ppszKey = EsStrDup(m_pszKey);
    return *ppszKey != NULL ? S_OK : E_OUTOFMEMORY;
}

// 76b9b241
STDMETHODIMP CRow::Activate()
{
    DWORD dwActive = 1;
    m_fCreated = FALSE;
    LONG lErr = RegSetValueExW(m_hkey, REGDB_ACTIVE_VALUE, 0, REG_DWORD, (BYTE*)&dwActive,
                               sizeof(DWORD));
    if (lErr != ERROR_SUCCESS)
        return HRESULT_FROM_WIN32(lErr);
    return S_OK;
}

// 76b9b27e
STDMETHODIMP CRow::Deactivate()
{
    DWORD dwActive = 0;
    LONG lErr = RegSetValueExW(m_hkey, REGDB_ACTIVE_VALUE, 0, REG_DWORD, (BYTE*)&dwActive,
                               sizeof(DWORD));
    if (lErr != ERROR_SUCCESS)
        return HRESULT_FROM_WIN32(lErr);
    return S_OK;
}

// 76b9b2b5
STDMETHODIMP CRow::MarkDeleted()
{
    InterlockedIncrement(&m_cDeleted);
    return S_OK;
}

// 76b9b2c8 .. 76b9b2fb
STDMETHODIMP CRow::LockRead()
{
    m_rwlock.LockRead();
    return S_OK;
}

STDMETHODIMP CRow::UnlockRead()
{
    m_rwlock.UnlockRead();
    return S_OK;
}

STDMETHODIMP CRow::LockWrite()
{
    m_rwlock.LockWrite();
    return S_OK;
}

STDMETHODIMP CRow::UnlockWrite()
{
    m_rwlock.UnlockWrite();
    return S_OK;
}

// 76b9b30c
STDMETHODIMP CRow::Clear(BOOL fSubKeys)
{
    WCHAR szName[MAX_PATH];
    DWORD cchName;
    LONG lErr;
    FILETIME ft;

    if (fSubKeys)
    {
        for (;;)
        {
            cchName = MAX_PATH;
            lErr = RegEnumKeyExW(m_hkey, 0, szName, &cchName, NULL, NULL, NULL, &ft);
            if (lErr == ERROR_NO_MORE_ITEMS)
                break;
            if (lErr != ERROR_SUCCESS)
                return HRESULT_FROM_WIN32(lErr);
            lErr = RegDeleteKeyW(m_hkey, szName);
            if (lErr != ERROR_SUCCESS)
                return HRESULT_FROM_WIN32(lErr);
        }
    }
    for (;;)
    {
        cchName = MAX_PATH;
        lErr = RegEnumValueW(m_hkey, 0, szName, &cchName, NULL, NULL, NULL, NULL);
        if (lErr == ERROR_NO_MORE_ITEMS)
            break;
        if (lErr != ERROR_SUCCESS)
            return HRESULT_FROM_WIN32(lErr);
        lErr = RegDeleteValueW(m_hkey, szName);
        if (lErr != ERROR_SUCCESS)
            return HRESULT_FROM_WIN32(lErr);
    }
    return Deactivate();
}

// 76b9b3c8
STDMETHODIMP_(BOOL) CRow::IsActivated()
{
    return m_fCreated == FALSE;
}

// 76b9b004: the terms are ANDed. A field that is not stored equals only VT_EMPTY. QOP_EQ and
// QOP_NE are the only operators of a term; strings compare case-sensitively (lstrcmpW),
// a VT_CLSID term against the field's string as a CLSID.
HRESULT CRow::EvaluateTerms(ULONG cTerms, QUERY_TERM* pTerms)
{
    HRESULT hr = S_OK;
    BOOL fMatch = TRUE;

    for (ULONG i = 0; (LONG)i < (LONG)cTerms; i++)
    {
        QUERY_TERM* pTerm = &pTerms[i];
        PROPVARIANT var;
        BOOL fEqual;

        PropVariantInit(&var);
        hr = GetValue(pTerm->iColumn, &var);
        if (hr == S_FALSE)
        {
            fEqual = (pTerm->value.vt == VT_EMPTY);
            if (pTerm->op == QOP_EQ)
                fMatch = fEqual;
            else if (pTerm->op == QOP_NE)
                fMatch = !fEqual;
            else
                hr = E_UNEXPECTED;
        }
        else if (hr == S_OK)
        {
            fEqual = FALSE;
            switch (pTerm->value.vt)
            {
            case VT_EMPTY:
                fEqual = FALSE;
                break;
            case VT_BOOL:
                if (var.vt == VT_BOOL)
                    fEqual = (var.boolVal == pTerm->value.boolVal);
                break;
            case VT_LPWSTR:
                if (var.vt == VT_BSTR)
                    fEqual = (lstrcmpW(var.bstrVal, pTerm->value.pwszVal) == 0);
                break;
            case VT_CLSID:
                if (var.vt == VT_BSTR)
                {
                    CLSID clsid;
                    hr = CLSIDFromString(var.bstrVal, &clsid);
                    if (SUCCEEDED(hr))
                        fEqual = (memcmp(&clsid, pTerm->value.puuid, sizeof(CLSID)) == 0);
                }
                break;
            default:
                hr = TYPE_E_TYPEMISMATCH;
                break;
            }
            if (pTerm->op == QOP_EQ)
                fMatch = fEqual;
            else if (pTerm->op == QOP_NE)
                fMatch = !fEqual;
            else
                hr = E_FAIL;
        }
        PropVariantClear(&var);
        if (FAILED(hr))
            return hr;
        if (!fMatch)
            break;
    }
    return fMatch ? S_OK : S_FALSE;
}
