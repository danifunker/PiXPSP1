//
// eventclass2.cpp: an event class of the store of tier 2 (tier2\eventclass2.cpp of the original
// tree): IEventClassTier2 on a row of the EventClasses table, and the COM registration of an event
// class that has a type library (its CLSID served by es.dll in a surrogate).
//
// Reconstructed from es.dll of XP SP1 (76b91721-76b91d0d; no tree has the source).
//

#include "es.h"
#include "tier2.h"

// 76b918d0: the COM registration of the event class: CLSID\{EventClassID} (InprocServer32 the type
// library's file as SearchPath finds it, ThreadingModel Both, ProgID EventClassName.1, the
// version-independent ProgID EventClassName) and its AppID (DllSurrogate, named EventClassName)
HRESULT CEventClassTier2::RegisterClass(LPCWSTR pszTypeLib, PROPVARIANT* fields)
{
    WCHAR szPath[MAX_PATH + 1];
    CLSID clsid;
    HRESULT hr;

    if (!SearchPathW(NULL, pszTypeLib, NULL, MAX_PATH + 1, szPath, NULL))
        ES_FAIL_WIN32("SearchPath", ES_CAT_TIER2);

    hr = CLSIDFromString(fields[ES_ECF_ID].bstrVal, &clsid);
    if (FAILED(hr))
        return hr;

    LPCWSTR pszName = fields[ES_ECF_NAME].bstrVal;
    LPWSTR pszProgID = (LPWSTR)_alloca((lstrlenW(pszName) * sizeof(WCHAR) + 6 + 3) & ~3);
    lstrcpyW(pszProgID, pszName);
    lstrcatW(pszProgID, L".1");

    ES_CLASS_REGISTRATION entry;
    entry.dwReserved = 0;
    entry.pclsid = &clsid;
    entry.pszDescription = pszName;
    entry.pszProgID = pszProgID;
    entry.pszVersionIndependentProgID = pszName;
    entry.pszThreadingModel = L"Both";

    CEsClassRegistrar registrar(&entry, 1);
    return registrar.Register(szPath, 2, pszName, NULL, NULL, NULL);
}

// 76b9199c: undoes RegisterClass (the event class is removed)
HRESULT EsUnregisterEventClass(LPCWSTR pszEventClassID, LPCWSTR pszName)
{
    CLSID clsid;
    HRESULT hr = CLSIDFromString((LPOLESTR)pszEventClassID, &clsid);
    if (FAILED(hr))
        ES_FAIL_HR(hr, ES_CAT_TIER2);

    LPWSTR pszProgID = (LPWSTR)_alloca((lstrlenW(pszName) * sizeof(WCHAR) + 6 + 3) & ~3);
    lstrcpyW(pszProgID, pszName);
    lstrcatW(pszProgID, L".1");

    ES_CLASS_REGISTRATION entry;
    entry.dwReserved = 0;
    entry.pclsid = &clsid;
    entry.pszDescription = pszName;
    entry.pszProgID = pszProgID;
    entry.pszVersionIndependentProgID = pszName;
    entry.pszThreadingModel = L"Both";

    CEsClassRegistrar registrar(&entry, 1);
    return registrar.Unregister(NULL, 2, NULL);
}

// 76b91c57
CEventClassTier2::CEventClassTier2(IRegTable* pTable, IRegRow* pRow)
{
    m_cRef = 0;
    m_pTable = pTable;
    m_pRow = pRow;
    if (m_pTable == NULL)
        ES_FAILFAST(ES_MSG_INTERNAL_ERROR, ES_CAT_TIER2);
    if (m_pRow == NULL)
        ES_FAILFAST(ES_MSG_INTERNAL_ERROR, ES_CAT_TIER2);
    m_pTable->AddRef();
    m_pRow->AddRef();
    InterlockedIncrement(&g_cTier2Objects);
}

// 76b91721
CEventClassTier2::~CEventClassTier2()
{
    if (m_pRow != NULL)
        m_pRow->Release();
    if (m_pTable != NULL)
        m_pTable->Release();
    InterlockedDecrement(&g_cTier2Objects);
}

// 76b91cc3 (g_rgTier2Types[ES_OBJECT_EVENTCLASS])
HRESULT CEventClassTier2::CreateInstance(IRegTable* pTable, IRegRow* pRow, REFIID riid, void** ppv)
{
    CEventClassTier2* pObj = new CEventClassTier2(pTable, pRow);
    if (pObj == NULL)
        ES_FAILFAST(ES_MSG_OUT_OF_MEMORY, ES_CAT_TIER2);
    return pObj->QueryInterface(riid, ppv);
}

// 76b91751
STDMETHODIMP CEventClassTier2::QueryInterface(REFIID riid, void** ppv)
{
    if (ppv == NULL)
        return E_POINTER;
    if (riid != IID_IUnknown && riid != IID_IEventClassTier2)
    {
        *ppv = NULL;
        return E_NOINTERFACE;
    }
    AddRef();
    *ppv = (IEventClassTier2*)this;
    return S_OK;
}

// 76b8985c
STDMETHODIMP_(ULONG) CEventClassTier2::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

// 76b91a35
STDMETHODIMP_(ULONG) CEventClassTier2::Release()
{
    LONG cRef = InterlockedDecrement(&m_cRef);
    if (cRef != 0)
        return m_cRef;

    HRESULT hr = S_OK;
    ES_TRY
        delete this;
    ES_CATCH(hr)
    return 0;
}

// 76b91a8f: IEventClassTier2::Initialize: stores the fields (the VT_EMPTY ones are left out) of an
// event class tier 1 saves (IEventSystem::Store), over the row's old values when it existed (the
// caller must be allowed to modify it: its owner or an administrator); pszReserved, when not NULL,
// is the event class's type library: the class is registered with COM (RegisterClass). The row is
// activated whatever happened (the binary's __finally), then the change is notified (EOC_NewObject
// or EOC_ModifiedObject, with the key of the event class and its partition).
STDMETHODIMP CEventClassTier2::Initialize(IEventSystemTier2* pTier2, PROPVARIANT fields[14],
                                          LPCWSTR pszReserved)
{
    HRESULT hr = S_OK;
    ES_TRY
        if (pTier2 == NULL || fields == NULL)
            return E_POINTER;

        hr = EsSetCloakingBlanket(pTier2, EOAC_DYNAMIC_CLOAKING);
        if (FAILED(hr))
            return hr;

        BOOL fNew = FALSE;
        PROPVARIANT varOwner;
        __try
        {
            m_pRow->LockWrite();
            PropVariantInit(&varOwner);
            fNew = !m_pRow->IsActivated();
            if (!fNew)
            {
                hr = m_pRow->GetValue(ES_ECF_OWNER_SID, &varOwner);
                if (hr == S_OK && !EsIsCallerAllowed(ES_ACCESS_MODIFY, varOwner.bstrVal))
                    return E_ACCESSDENIED;
                hr = m_pRow->Clear(FALSE);
                if (FAILED(hr))
                    __leave;
            }
            for (int i = 0; i < ES_ECF_COUNT; i++)
            {
                if (fields[i].vt != VT_EMPTY)
                {
                    hr = m_pRow->SetValue(i, &fields[i]);
                    if (FAILED(hr))
                        __leave;
                }
            }
            if (pszReserved != NULL)
                hr = RegisterClass(pszReserved, fields);
        }
        __finally
        {
            m_pRow->Activate();
            m_pRow->UnlockWrite();
            PropVariantClear(&varOwner);
        }
        if (FAILED(hr))
            return hr;

        WCHAR szKey[ES_PARTITIONED_ID_CCH + 1];
        EsMakePartitionedIDFromFields(fields[ES_ECF_ID], fields[ES_ECF_PARTITION_ID],
                                      fields[ES_ECF_APPLICATION_ID], szKey);
        hr = pTier2->NotifyChange((ES_OBJECT_TYPE)(fNew ? EOC_NewObject : EOC_ModifiedObject), szKey,
                                  fields[ES_ECF_PARTITION_ID].bstrVal);
    ES_CATCH(hr)
    return hr;
}

// 76b917c0: IEventClassTier2::GetFields: the 14 fields of the row (ParallelFiringTimeout reads 0
// unless ParallelFiringTimeoutEnabled is set). A row a required field is missing from is logged
// (0x80001109), marked deleted, and HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND).
STDMETHODIMP CEventClassTier2::GetFields(PROPVARIANT fields[14])
{
    HRESULT hr = S_OK;
    ES_TRY
        if (fields == NULL)
            return E_POINTER;

        __try
        {
            m_pRow->LockRead();
            for (int i = 0; i < ES_ECF_COUNT; i++)
            {
                hr = m_pRow->GetValue(i, &fields[i]);
                if (FAILED(hr))
                    break;
                if (i == ES_ECF_PARALLEL_FIRING_TIMEOUT && !g_fParallelFiringTimeoutEnabled)
                {
                    fields[ES_ECF_PARALLEL_FIRING_TIMEOUT].vt = VT_I4;
                    fields[ES_ECF_PARALLEL_FIRING_TIMEOUT].lVal = 0;
                }
            }
            if (FAILED(hr))
            {
                if (hr == REGDB_E_ROWINCOMPLETE)
                {
                    LPWSTR pszKey = NULL;
                    m_pRow->GetKey(&pszKey);
                    if (pszKey != NULL)
                    {
                        EsLogEvent(ES_CAT_TIER2, 0x80001109, 1, pszKey);
                        m_pRow->MarkDeleted();
                        CoTaskMemFree(pszKey);
                    }
                    hr = HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
                }
            }
            else
            {
                hr = S_OK;
            }
        }
        __finally
        {
            m_pRow->UnlockRead();
        }
    ES_CATCH(hr)
    return hr;
}
