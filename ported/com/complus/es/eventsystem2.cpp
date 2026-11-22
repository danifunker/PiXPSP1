//
// eventsystem2.cpp: the event system of tier 2 (tier2\eventsystem2.cpp of the original tree), the
// object of the EventSystem service that tier 1 (es.dll in the processes of the publishers and of the
// administrators) reaches through IEventSystemTier2: the store of event classes and subscriptions
// (the registry database of tier 3, HKLM\SOFTWARE\Microsoft\EventSystem\{26c409cc-...}), queries on
// it, the transient subscribers (in the global interface table of the service), the per-user
// subscriptions of the users that log on and off, and the change notifications.
//
// Reconstructed from es.dll of XP SP1 (76b91d0d-76b93c25; no tree has the source). The fields of the
// tables and the kinds of object are this file's data (76b9fed8-76ba0074).
//

#include "es.h"
#include "tier2.h"

DWORD g_fParallelFiringTimeoutEnabled;                                  // 76ba02d4

// ---- the fields (their value names are the names the criteria use) ---------------------------
ES_FIELD g_rgEventClassFields[ES_ECF_COUNT] =                           // 76b9fed8
{
    { L"EventClassID",                       VT_CLSID, ES_FIELD_REQUIRED },
    { L"EventClassName",                     VT_BSTR,  ES_FIELD_REQUIRED },
    { L"OwnerSID",                           VT_BSTR,  ES_FIELD_REQUIRED },
    { L"FiringInterfaceIID",                 VT_CLSID, 0 },
    { L"CustomConfigCLSID",                  VT_CLSID, 0 },
    { L"Description",                        VT_BSTR,  ES_FIELD_FLAG1 },
    { L"TypeLib",                            VT_BSTR,  0 },
    { L"PublisherID",                        VT_BSTR,  ES_FIELD_FLAG1 },
    { L"MultiInterfacePublisherFilterCLSID", VT_CLSID, 0 },
    { L"AllowInprocActivation",              VT_BOOL,  0 },
    { L"FireInParallel",                     VT_BOOL,  0 },
    { L"EventClassPartitionID",              VT_BSTR,  ES_FIELD_FLAG1 },
    { L"EventClassApplicationID",            VT_BSTR,  ES_FIELD_FLAG1 },
    { L"ParallelFiringTimeout",              VT_I4,    0 },
};

ES_FIELD g_rgSubscriptionFields[ES_SUBF_COUNT] =                        // 76b9ff80
{
    { L"SubscriptionID",                     VT_CLSID, ES_FIELD_REQUIRED },
    { L"SubscriptionName",                   VT_BSTR,  ES_FIELD_REQUIRED },
    { L"PublisherID",                        VT_BSTR,  0 },
    { L"EventClassID",                       VT_CLSID, 0 },
    { L"MethodName",                         VT_BSTR,  0 },
    { L"SubscriberCLSID",                    VT_CLSID, 0 },
    { L"PerUser",                            VT_BOOL,  ES_FIELD_REQUIRED },
    { L"OwnerSID",                           VT_BSTR,  ES_FIELD_REQUIRED },
    { L"Enabled",                            VT_BOOL,  ES_FIELD_REQUIRED },
    { L"Description",                        VT_BSTR,  ES_FIELD_FLAG1 },
    { L"MachineName",                        VT_BSTR,  0 },
    { L"InterfaceID",                        VT_CLSID, 0 },
    { L"FilterCriteria",                     VT_BSTR,  ES_FIELD_FLAG1 },
    { L"SubscriberMoniker",                  VT_BSTR,  0 },
    { L"EventClassPartitionID",              VT_BSTR,  ES_FIELD_FLAG1 },
    { L"EventClassApplicationID",            VT_BSTR,  ES_FIELD_FLAG1 },
    { L"SubscriberPartitionID",              VT_BSTR,  ES_FIELD_FLAG1 },
    { L"SubscriberApplicationID",            VT_BSTR,  ES_FIELD_FLAG1 },
};

const ES_TIER2_TYPE g_rgTier2Types[2] =                                 // 76ba0058
{
    { CEventClassTier2::CreateInstance,        REGDB_TABLE_EVENTCLASSES,  ES_ECF_COUNT,
      g_rgEventClassFields },
    { CEventSubscriptionTier2::CreateInstance, REGDB_TABLE_SUBSCRIPTIONS, ES_SUBF_COUNT,
      g_rgSubscriptionFields },
};

// ---- the users logged on (ChangeReference) ----------------------------------------------------
// One element per user SID: the number of its logons less its logoffs
struct ES_USER_REF
{
    LPWSTR pszSid;
    LONG count;
};

// 76b91e3b: the list's elements own their SID
template<> inline void DestructElements<ES_USER_REF>(ES_USER_REF* pElements, INT_PTR nCount)
{
    for (INT_PTR i = 0; i < nCount; i++)
    {
        CoTaskMemFree(pElements[i].pszSid);
        pElements[i].pszSid = NULL;
        pElements[i].count = 0;
    }
}

static CList<ES_USER_REF, ES_USER_REF&> s_users(10);                    // 76ba02d8
static CSemExclusive s_lockUsers(500);                                  // 76ba02f4

//+---------------------------------------------------------------------------------------------
// The object
//----------------------------------------------------------------------------------------------

// 76b92cb4: the store of the machine (with the security of the service's keys) and the setting of
// the parallel firing timeout
CEventSystemTier2::CEventSystemTier2(LPCWSTR pszStoreKey)
    : m_transients(10), m_lockTransients(500), m_notify(this), m_verifier(this)
{
    HRESULT hr;
    HKEY hkey = NULL;
    DWORD cb;

    m_cRef = 1;
    m_pDB = NULL;
    m_pGIT = NULL;
    m_bESShutdown = FALSE;

    hr = CreateRegDB(NULL, &m_pDB);
    if (FAILED(hr))
        ES_FAIL_HR(hr, ES_CAT_TIER2);
    hr = m_pDB->Create(pszStoreKey, &g_saEventSystem);
    if (FAILED(hr))
        ES_FAIL_HR(hr, ES_CAT_TIER2);

    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\EventSystem", 0, KEY_READ,
                      &hkey) == ERROR_SUCCESS)
    {
        cb = sizeof(DWORD);
        if (RegQueryValueExW(hkey, L"ParallelFiringTimeoutEnabled", NULL, NULL,
                             (BYTE*)&g_fParallelFiringTimeoutEnabled, &cb) != ERROR_SUCCESS)
            g_fParallelFiringTimeoutEnabled = 0;
        RegCloseKey(hkey);
    }
}

// 76b92da0: the transient objects leave the global interface table
CEventSystemTier2::~CEventSystemTier2()
{
    m_pDB->Release();
    if (m_pGIT != NULL)
    {
        m_lockTransients.Lock();
        POSITION pos = m_transients.GetStartPosition();
        while (pos != NULL)
        {
            CString strKey;
            DWORD dwCookie = 0;
            m_transients.GetNextAssoc(pos, strKey, dwCookie);
            m_pGIT->RevokeInterfaceFromGlobal(dwCookie);
        }
        m_transients.RemoveAll();
        m_lockTransients.Unlock();
        m_pGIT->Release();
    }
    ES_ASSERT(m_bESShutdown, ES_CAT_TIER2);
}

// 76b91d0d
void CEventSystemTier2::Shutdown()
{
    m_bESShutdown = TRUE;
    m_notify.Shutdown();
    m_verifier.Shutdown();
}

// 76b91d2e
STDMETHODIMP CEventSystemTier2::QueryInterface(REFIID riid, void** ppv)
{
    if (ppv == NULL)
        return E_POINTER;
    if (riid != IID_IEventSystemTier2 && riid != IID_IUnknown)
    {
        *ppv = NULL;
        return E_NOINTERFACE;
    }
    *ppv = (IEventSystemTier2*)this;
    AddRef();
    return S_OK;
}

// 76b8985c
STDMETHODIMP_(ULONG) CEventSystemTier2::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

// 76b93468
STDMETHODIMP_(ULONG) CEventSystemTier2::Release()
{
    LONG cRef = InterlockedDecrement(&m_cRef);
    if (cRef == 0)
        delete this;
    return cRef;
}

// 76b91d7f: IEventSystemTier2::Advise: tier 1 wants the changes of the subscriptions (its caches)
STDMETHODIMP CEventSystemTier2::Advise(ICollectionNotify* pNotify)
{
    if (m_bESShutdown)
        return RPC_E_DISCONNECTED;
    if (pNotify == NULL)
        return E_INVALIDARG;

    HRESULT hr = S_OK;
    ES_TRY
        hr = m_notify.Advise(pNotify);
    ES_CATCH(hr)
    return hr;
}

// 76b91ddd: IEventSystemTier2::Unadvise
STDMETHODIMP CEventSystemTier2::Unadvise(ICollectionNotify* pNotify)
{
    if (m_bESShutdown)
        return RPC_E_DISCONNECTED;
    if (pNotify == NULL)
        return E_INVALIDARG;

    HRESULT hr = S_OK;
    ES_TRY
        hr = m_notify.Unadvise(pNotify);
    ES_CATCH(hr)
    return hr;
}

// 76b9246a: IEventSystemTier2::NotifyChange: an event class changed. Its arguments really are
// (EOC_ChangeType changeType, the key of the event class, its partition ID).
STDMETHODIMP CEventSystemTier2::NotifyChange(ES_OBJECT_TYPE type, LPCWSTR pszID, LPCWSTR pszOwnerID)
{
    HRESULT hr = S_OK;
    if (m_bESShutdown)
        return RPC_E_DISCONNECTED;
    ES_TRY
        m_notify.NotifyEventClass((EOC_ChangeType)type, pszID, pszOwnerID);
    ES_CATCH(hr)
    return hr;
}

// 76b924c2: IEventSystemTier2::NotifyChange2: a subscription changed. Its arguments really are
// (EOC_ChangeType changeType, the key of the subscription, its MethodName, its EventClassID, its
// EventClassPartitionID).
STDMETHODIMP CEventSystemTier2::NotifyChange2(ES_OBJECT_TYPE type, LPCWSTR pszID, LPCWSTR pszOwnerID,
                                              LPCWSTR pszPartitionID, LPCWSTR pszApplicationID)
{
    HRESULT hr = S_OK;
    if (m_bESShutdown)
        return RPC_E_DISCONNECTED;
    ES_TRY
        m_notify.NotifySubscription((EOC_ChangeType)type, pszID, pszOwnerID, pszPartitionID,
                                    pszApplicationID);
    ES_CATCH(hr)
    return hr;
}

// 76b91e64: IEventSystemTier2::Query: the objects of tier 2 of the rows of a kind that match a
// criteria (fFlags: the inactive rows as well), as an IEnumUnknown of IEventClassTier2 /
// IEventSubscriptionTier2 objects; only those the caller may enumerate (all, as EsIsCallerAllowed
// is: the binary does not release the row of one that would be left out).
STDMETHODIMP CEventSystemTier2::Query(ES_OBJECT_TYPE type, LPCWSTR pszCriteria, BOOL fFlags,
                                      int* pErrorIndex, IEnumUnknown** ppEnum)
{
    HRESULT hr;
    if (m_bESShutdown)
        return RPC_E_DISCONNECTED;

    ES_TRY
        if (ppEnum == NULL)
            ES_FAILFAST(ES_MSG_INTERNAL_ERROR, ES_CAT_TIER2);
        *ppEnum = NULL;

        IRegTable* pTable = NULL;
        IRegRowEnum* pRows = NULL;
        __try
        {
            const ES_TIER2_TYPE* pType = &g_rgTier2Types[type];
            hr = m_pDB->GetTable(pType->iTable, pType->cFields, pType->pFields, &pTable);
            if (FAILED(hr))
                return hr;
            hr = pTable->Query(pszCriteria, fFlags, pErrorIndex, &pRows);
            if (FAILED(hr))
                return hr;

            ULONG cRows = 0;
            hr = pRows->Reset();
            if (hr == S_OK)
            {
                hr = pRows->GetCount(&cRows);
                if (FAILED(hr))
                    return hr;
            }

            ULONG cObjects = 0;
            IUnknown** rgpunk = NULL;
            if (cRows != 0)
            {
                IRegRow** rgRows = (IRegRow**)_alloca((cRows * sizeof(IRegRow*) + 3) & ~3);
                memset(rgRows, 0, cRows * sizeof(IRegRow*));
                hr = pRows->Next(cRows, rgRows, &cObjects);
                if (FAILED(hr))
                    return hr;

                rgpunk = (IUnknown**)CoTaskMemAlloc(cObjects * sizeof(IUnknown*));
                if (rgpunk == NULL)
                    ES_FAILFAST(ES_MSG_OUT_OF_MEMORY, ES_CAT_TIER2);
                memset(rgpunk, 0, cObjects * sizeof(IUnknown*));
                __try
                {
                    ULONG cMade = 0;
                    for (ULONG i = 0; i < cObjects; i++)
                    {
                        if (!EsIsCallerAllowed(ES_ACCESS_ENUMERATE, NULL))
                            continue;
                        hr = g_rgTier2Types[type].pfnCreate(pTable, rgRows[i], IID_IUnknown,
                                                            (void**)&rgpunk[cMade]);
                        rgRows[i]->Release();
                        if (FAILED(hr))
                            return hr;
                        cMade++;
                    }
                    cObjects = cMade;
                }
                __finally
                {
                    if (FAILED(hr))
                    {
                        for (ULONG j = 0; j < cObjects; j++)
                        {
                            if (rgpunk[j] != NULL)
                                rgpunk[j]->Release();
                        }
                        CoTaskMemFree(rgpunk);
                    }
                }
            }

            *ppEnum = new CEnumUnknownTier2(rgpunk, cObjects);
            if (*ppEnum == NULL)
                ES_FAILFAST(ES_MSG_OUT_OF_MEMORY, ES_CAT_TIER2);
            (*ppEnum)->AddRef();
        }
        __finally
        {
            if (pRows != NULL)
                pRows->Release();
            if (pTable != NULL)
                pTable->Release();
        }
    ES_CATCH(hr)
    return hr;
}

// 76b92118: IEventSystemTier2::Remove, really a match: S_OK when the object of the kind and key
// pszCriteria (its first string) matches the criteria pszOwnerSID (the second), S_FALSE when not or
// when there is no such object
STDMETHODIMP CEventSystemTier2::Remove(ES_OBJECT_TYPE type, LPCWSTR pszCriteria, LPCWSTR pszOwnerSID,
                                       int* pErrorIndex)
{
    HRESULT hr;
    if (m_bESShutdown)
        return RPC_E_DISCONNECTED;

    IRegTable* pTable = NULL;
    IRegRow* pRow = NULL;
    ES_TRY
        __try
        {
            const ES_TIER2_TYPE* pType = &g_rgTier2Types[type];
            hr = m_pDB->GetTable(pType->iTable, pType->cFields, pType->pFields, &pTable);
            if (FAILED(hr))
                __leave;
            hr = pTable->GetRow(pszCriteria, &pRow);
            if (FAILED(hr))
            {
                hr = S_FALSE;
                __leave;
            }
            pRow->LockRead();
            hr = pRow->Match(pszOwnerSID, pErrorIndex);
            pRow->UnlockRead();
        }
        __finally
        {
            if (pRow != NULL)
                pRow->Release();
            if (pTable != NULL)
                pTable->Release();
        }
    ES_CATCH(hr)
    return hr;
}

// 76b921fe: IEventSystemTier2::GetSubscription: GetObjectByID of a subscription (its row created
// when missing, volatile when fFlags), for a caller that may get it
STDMETHODIMP CEventSystemTier2::GetSubscription(LPCWSTR pszID, BOOL fFlags,
                                                IEventSubscriptionTier2** ppSubscription)
{
    HRESULT hr;
    if (m_bESShutdown)
        return RPC_E_DISCONNECTED;

    ES_TRY
        if (!EsIsCallerAllowed(ES_ACCESS_GET, NULL))
            hr = E_ACCESSDENIED;
        else
            hr = GetObjectByID(ES_OBJECT_SUBSCRIPTION, pszID, fFlags, IID_IEventSubscriptionTier2,
                               (IUnknown**)ppSubscription);
    ES_CATCH(hr)
    return hr;
}

// 76b92273: IEventSystemTier2::GetObjectByID: the object of tier 2 of the row of a key, the row
// created (inactive; volatile when fFlags) when there is none: what tier 1 stores an object into
STDMETHODIMP CEventSystemTier2::GetObjectByID(ES_OBJECT_TYPE type, LPCWSTR pszID, BOOL fFlags,
                                              REFIID riid, IUnknown** ppv)
{
    HRESULT hr;
    if (m_bESShutdown)
        return RPC_E_DISCONNECTED;

    ES_TRY
        if (ppv == NULL)
            ES_FAILFAST(ES_MSG_INTERNAL_ERROR, ES_CAT_TIER2);
        IRegTable* pTable = NULL;
        IRegRow* pRow = NULL;
        __try
        {
            const ES_TIER2_TYPE* pType = &g_rgTier2Types[type];
            hr = m_pDB->GetTable(pType->iTable, pType->cFields, pType->pFields, &pTable);
            if (FAILED(hr))
                __leave;
            hr = pTable->CreateRow(pszID, fFlags, &pRow);
            if (FAILED(hr))
                __leave;
            hr = pType->pfnCreate(pTable, pRow, riid, (void**)ppv);
        }
        __finally
        {
            if (pRow != NULL)
                pRow->Release();
            if (pTable != NULL)
                pTable->Release();
        }
    ES_CATCH(hr)
    return hr;
}

// 76b92364: IEventSystemTier2::CreateObject, really an open: the object of tier 2 of an existing
// row, for a caller that may enumerate
STDMETHODIMP CEventSystemTier2::CreateObject(ES_OBJECT_TYPE type, LPCWSTR pszID, REFIID riid,
                                             IUnknown** ppv)
{
    HRESULT hr;
    if (m_bESShutdown)
        return RPC_E_DISCONNECTED;

    ES_TRY
        if (ppv == NULL)
            ES_FAILFAST(ES_MSG_INTERNAL_ERROR, ES_CAT_TIER2);
        IRegTable* pTable = NULL;
        IRegRow* pRow = NULL;
        __try
        {
            const ES_TIER2_TYPE* pType = &g_rgTier2Types[type];
            hr = m_pDB->GetTable(pType->iTable, pType->cFields, pType->pFields, &pTable);
            if (FAILED(hr))
                __leave;
            hr = pTable->GetRow(pszID, &pRow);
            if (FAILED(hr))
                __leave;
            if (!EsIsCallerAllowed(ES_ACCESS_ENUMERATE, NULL))
                hr = E_ACCESSDENIED;
            else
                hr = pType->pfnCreate(pTable, pRow, riid, (void**)ppv);
        }
        __finally
        {
            if (pRow != NULL)
                pRow->Release();
            if (pTable != NULL)
                pTable->Release();
        }
    ES_CATCH(hr)
    return hr;
}

// 76b92871: IEventSystemTier2::VerifyTransientSubscribers: the subscriber of the transient
// subscription pszReserved (its key), or of all of them for "ALL", is checked by the verifier
// thread (a gone one is removed)
STDMETHODIMP CEventSystemTier2::VerifyTransientSubscribers(LPCWSTR pszReserved)
{
    if (m_bESShutdown)
        return RPC_E_DISCONNECTED;
    if (pszReserved == NULL)
        ES_FAILFAST(ES_MSG_INTERNAL_ERROR, ES_CAT_TIER2);

    if (wcscmp(pszReserved, L"ALL") == 0)
    {
        if (m_pGIT != NULL)
        {
            m_lockTransients.Lock();
            POSITION pos = m_transients.GetStartPosition();
            while (pos != NULL)
            {
                CString strKey;
                DWORD dwCookie;
                m_transients.GetNextAssoc(pos, strKey, dwCookie);
                m_verifier.Verify(strKey);
            }
            m_lockTransients.Unlock();
        }
    }
    else
    {
        m_verifier.Verify(pszReserved);
    }
    return S_OK;
}

// 76b92520 (it takes the source row in a register): the fields and the property bags of a row
// copied over another
static void CopySubscriptionRow(IRegRow* pDest, IRegRow* pSource)
{
    PROPVARIANT var, varNames, varValues;

    for (ULONG i = 0; i < ES_SUBF_COUNT; i++)
    {
        PropVariantInit(&var);
        if (pSource->GetValue(i, &var) == S_OK)
            pDest->SetValue(i, &var);
        PropVariantClear(&var);
    }

    PropVariantInit(&varNames);
    PropVariantInit(&varValues);
    if (SUCCEEDED(pSource->GetPropertyBag(ES_PUBLISHER_PROPERTIES, &varNames, &varValues)))
        pDest->SetPropertyBag(ES_PUBLISHER_PROPERTIES, &varNames, &varValues);
    PropVariantClear(&varNames);
    PropVariantClear(&varValues);

    if (SUCCEEDED(pSource->GetPropertyBag(ES_SUBSCRIBER_PROPERTIES, &varNames, &varValues)))
        pDest->SetPropertyBag(ES_SUBSCRIBER_PROPERTIES, &varNames, &varValues);
    PropVariantClear(&varNames);
    PropVariantClear(&varValues);
}

// 76b92e92: IEventSystemTier2::ChangeReference: a user logs on (fAddRef) or off (NotifyLogonUser /
// NotifyLogoffUser; pszID is the user's SID). At the first logon the per-user subscriptions in the
// store of the user's hive are copied to the machine's store and activated (EOC_NewObject); at the
// last logoff they are notified removed (EOC_DeletedObject), copied back to the user's store and
// deactivated in the machine's.
STDMETHODIMP CEventSystemTier2::ChangeReference(LPCWSTR pszID, BOOL fAddRef)
{
    HRESULT hr = S_OK;
    BOOL fFirstOrLast = FALSE;
    BOOL fNotFound = TRUE;

    if (m_bESShutdown)
        return RPC_E_DISCONNECTED;

    s_lockUsers.Lock();
    __try
    {
        POSITION pos = s_users.GetHeadPosition();
        while (pos != NULL)
        {
            POSITION posCurrent = pos;
            ES_USER_REF& currentElement = s_users.GetNext(pos);
            if (wcscmp(currentElement.pszSid, pszID) != 0)
                continue;

            if (fAddRef)
            {
                currentElement.count++;
                ES_ASSERT(currentElement.count != 1, ES_CAT_TIER2);
                fFirstOrLast = FALSE;
            }
            else
            {
                currentElement.count--;
                ES_ASSERT(currentElement.count != -1, ES_CAT_TIER2);
                if (currentElement.count == 0)
                    fFirstOrLast = TRUE;
            }
            if (currentElement.count == 0)
                s_users.RemoveAt(posCurrent);
            fNotFound = FALSE;
            break;
        }
        if (fNotFound)
        {
            ES_USER_REF element;
            element.pszSid = EsStrDup(pszID);
            element.count = fAddRef ? 1 : -1;
            s_users.AddTail(element);
            fFirstOrLast = (fAddRef != FALSE);
        }
        if (!fFirstOrLast)
            return S_OK;

        ES_TRY
            IRegTable* pMachineTable = NULL;
            hr = m_pDB->GetTable(REGDB_TABLE_SUBSCRIPTIONS, ES_SUBF_COUNT, g_rgSubscriptionFields,
                                 &pMachineTable);
            if (FAILED(hr))
                ES_FAIL_HR(hr, ES_CAT_TIER2);

            IRegDB* pUserDB = NULL;
            hr = CreateRegDB(pszID, &pUserDB);
            if (FAILED(hr))
                ES_FAIL_HR(hr, ES_CAT_TIER2);
            hr = pUserDB->Create(ES_STORE_KEY, NULL);
            if (FAILED(hr))
                ES_FAIL_HR(hr, ES_CAT_TIER2);

            IRegTable* pUserTable = NULL;
            hr = pUserDB->GetTable(REGDB_TABLE_SUBSCRIPTIONS, ES_SUBF_COUNT, g_rgSubscriptionFields,
                                   &pUserTable);
            if (FAILED(hr))
                ES_FAIL_HR(hr, ES_CAT_TIER2);

            IRegRowEnum* pRows = NULL;
            int iErrorIndex = 0;
            hr = pUserTable->Query(L"ALL", FALSE, &iErrorIndex, &pRows);
            if (FAILED(hr))
                ES_FAIL_HR(hr, ES_CAT_TIER2);

            hr = pRows->Reset();
            if (hr == S_OK)
            {
                for (;;)
                {
                    ULONG cFetched = 0;
                    IRegRow* pUserRow = NULL;
                    hr = pRows->Next(1, &pUserRow, &cFetched);
                    if (hr != S_OK || cFetched != 1)
                    {
                        hr = S_OK;
                        break;
                    }

                    PROPVARIANT varID, varMethod, varEventClass, varSubPartition, varSubApplication,
                                varECPartition;
                    PropVariantInit(&varID);
                    PropVariantInit(&varMethod);
                    PropVariantInit(&varEventClass);
                    PropVariantInit(&varSubPartition);
                    PropVariantInit(&varSubApplication);
                    PropVariantInit(&varECPartition);

                    hr = pUserRow->GetValue(ES_SUBF_ID, &varID);
                    if (FAILED(hr))
                        ES_FAIL_HR(hr, ES_CAT_TIER2);
                    hr = pUserRow->GetValue(ES_SUBF_SUB_PARTITION_ID, &varSubPartition);
                    if (FAILED(hr))
                        ES_FAIL_HR(hr, ES_CAT_TIER2);
                    hr = pUserRow->GetValue(ES_SUBF_SUB_APPLICATION_ID, &varSubApplication);
                    if (FAILED(hr))
                        ES_FAIL_HR(hr, ES_CAT_TIER2);

                    WCHAR szKey[ES_PARTITIONED_ID_CCH + 1];
                    EsMakePartitionedIDFromFields(varID, varSubPartition, varSubApplication, szKey);

                    IRegRow* pMachineRow = NULL;
                    hr = pMachineTable->GetRow(szKey, &pMachineRow);
                    if (FAILED(hr))
                        ES_FAIL_HR(hr, ES_CAT_TIER2);
                    hr = pMachineRow->GetValue(ES_SUBF_METHOD_NAME, &varMethod);
                    if (FAILED(hr))
                        ES_FAIL_HR(hr, ES_CAT_TIER2);
                    hr = pMachineRow->GetValue(ES_SUBF_EVENTCLASS_ID, &varEventClass);
                    if (FAILED(hr))
                        ES_FAIL_HR(hr, ES_CAT_TIER2);
                    hr = pMachineRow->GetValue(ES_SUBF_EC_PARTITION_ID, &varECPartition);
                    if (FAILED(hr))
                        ES_FAIL_HR(hr, ES_CAT_TIER2);

                    if (fAddRef)
                    {
                        pMachineRow->Activate();
                        CopySubscriptionRow(pMachineRow, pUserRow);
                        NotifyChange2((ES_OBJECT_TYPE)EOC_NewObject, szKey, varMethod.bstrVal,
                                      varEventClass.bstrVal, varECPartition.bstrVal);
                    }
                    else
                    {
                        NotifyChange2((ES_OBJECT_TYPE)EOC_DeletedObject, szKey, varMethod.bstrVal,
                                      varEventClass.bstrVal, varECPartition.bstrVal);
                        CopySubscriptionRow(pUserRow, pMachineRow);
                        pMachineRow->Deactivate();
                    }

                    PropVariantClear(&varECPartition);
                    PropVariantClear(&varSubApplication);
                    PropVariantClear(&varSubPartition);
                    PropVariantClear(&varEventClass);
                    PropVariantClear(&varMethod);
                    PropVariantClear(&varID);
                    pMachineRow->Release();
                    pUserRow->Release();
                }
            }
            pRows->Release();
            pUserTable->Release();
            pUserDB->Release();
            pMachineTable->Release();
        ES_CATCH(hr)
    }
    __finally
    {
        s_lockUsers.Unlock();
    }
    return hr;
}

//+---------------------------------------------------------------------------------------------
// The transient objects
//----------------------------------------------------------------------------------------------

// 76b939bc: IEventSystemTier2::RegisterTransientObject: the transient subscriber of the subscription
// pszID (its key) goes to the global interface table (in place of an older one), its proxy (and its
// IUnknown) with a cloaking blanket of the identity level
STDMETHODIMP CEventSystemTier2::RegisterTransientObject(LPCWSTR pszID, IUnknown* punkObject)
{
    HRESULT hr = S_OK;
    IUnknown* punkIdentity = NULL;

    if (m_bESShutdown)
        return RPC_E_DISCONNECTED;

    ES_TRY
        hr = CoSetProxyBlanket(punkObject, RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, NULL,
                               RPC_C_AUTHN_LEVEL_DEFAULT, RPC_C_IMP_LEVEL_IDENTIFY, NULL,
                               EOAC_STATIC_CLOAKING);
        if (FAILED(hr))
            hr = CoSetProxyBlanket(punkObject, RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, NULL,
                                   RPC_C_AUTHN_LEVEL_DEFAULT, RPC_C_IMP_LEVEL_IDENTIFY, NULL,
                                   EOAC_NONE);
        if (hr == E_NOINTERFACE)
            hr = S_OK;
        if (FAILED(hr))
            ES_FAIL_HR(hr, ES_CAT_TIER2);

        hr = punkObject->QueryInterface(IID_IUnknown, (void**)&punkIdentity);
        if (FAILED(hr))
            ES_FAIL_HR(hr, ES_CAT_TIER2);
        hr = CoSetProxyBlanket(punkIdentity, RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, NULL,
                               RPC_C_AUTHN_LEVEL_DEFAULT, RPC_C_IMP_LEVEL_IDENTIFY, NULL,
                               EOAC_STATIC_CLOAKING);
        if (FAILED(hr))
            hr = CoSetProxyBlanket(punkIdentity, RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, NULL,
                                   RPC_C_AUTHN_LEVEL_DEFAULT, RPC_C_IMP_LEVEL_IDENTIFY, NULL,
                                   EOAC_NONE);
        if (hr == E_NOINTERFACE)
            hr = S_OK;
        if (FAILED(hr))
            ES_FAIL_HR(hr, ES_CAT_TIER2);

        m_lockTransients.Lock();
        if (m_pGIT == NULL)
        {
            hr = CoCreateInstance(CLSID_StdGlobalInterfaceTable, NULL, CLSCTX_ALL,
                                  IID_IGlobalInterfaceTable, (void**)&m_pGIT);
            if (FAILED(hr))
            {
                m_lockTransients.Unlock();
                if (FAILED(hr))
                    ES_FAIL_HR(hr, ES_CAT_TIER2);
            }
        }

        DWORD dwCookie = 0;
        if (m_transients.Lookup(pszID, dwCookie))
        {
            if (m_pGIT == NULL)
            {
                m_lockTransients.Unlock();
                if (m_pGIT == NULL)
                    ES_FAILFAST(ES_MSG_INTERNAL_ERROR, ES_CAT_TIER2);
            }
            m_pGIT->RevokeInterfaceFromGlobal(dwCookie);
            m_transients.RemoveKey(pszID);
        }
        hr = m_pGIT->RegisterInterfaceInGlobal(punkObject, IID_IUnknown, &dwCookie);
        if (FAILED(hr))
        {
            m_lockTransients.Unlock();
            if (FAILED(hr))
                ES_FAIL_HR(hr, ES_CAT_TIER2);
        }
        m_transients[pszID] = dwCookie;
        m_lockTransients.Unlock();
    ES_CATCH(hr)
    if (punkIdentity != NULL)
        punkIdentity->Release();
    return hr;
}

// 76b93492: a transient object (from the global interface table) and its cookie; S_FALSE and NULL
// when there is none
HRESULT CEventSystemTier2::GetTransientObjectAndCookie(LPCWSTR pszID, IUnknown** ppunk,
                                                       DWORD* pdwCookie)
{
    *ppunk = NULL;
    if (m_bESShutdown)
        return RPC_E_DISCONNECTED;

    DWORD dwCookie = 0;
    m_lockTransients.Lock();
    BOOL fFound = m_transients.Lookup(pszID, dwCookie);
    m_lockTransients.Unlock();
    if (pdwCookie != NULL)
        *pdwCookie = dwCookie;
    if (!fFound)
        return S_FALSE;
    if (m_pGIT == NULL)
        ES_FAILFAST(ES_MSG_INTERNAL_ERROR, ES_CAT_TIER2);
    return m_pGIT->GetInterfaceFromGlobal(dwCookie, IID_IUnknown, (void**)ppunk);
}

// 76b93bdc: IEventSystemTier2::GetTransientObject
STDMETHODIMP CEventSystemTier2::GetTransientObject(LPCWSTR pszID, IUnknown** ppunkObject)
{
    return GetTransientObjectAndCookie(pszID, ppunkObject, NULL);
}

// 76b93bf2: IEventSystemTier2::RemoveByID: removes the object of the kind and key pszID (fFlags,
// for an event class: its COM registration stays)
STDMETHODIMP CEventSystemTier2::RemoveByID(ES_OBJECT_TYPE type, LPCWSTR pszID, BOOL fFlags)
{
    return RemoveByIDImpl(type, pszID, fFlags, NULL);
}

// 76b93c0c
HRESULT CEventSystemTier2::RemoveByIDIfCookie(ES_OBJECT_TYPE type, LPCWSTR pszID, BOOL fFlags,
                                              DWORD dwCookie)
{
    return RemoveByIDImpl(type, pszID, fFlags, &dwCookie);
}

// 76b93521: S_FALSE when there is no such object. The caller must be allowed to remove it (its
// owner or an administrator). The removal is notified (EOC_DeletedObject) before the row goes (its
// key is deleted with the row's last reference: MarkDeleted); a per-user subscription leaves the
// store of its user's hive as well, a transient subscriber the global interface table (unless the
// cookie the caller knew changed since: then the row stays). As the binary, the row is marked
// deleted only when the last step returned S_OK (a subscription without EventClassPartitionID, which
// reads S_FALSE, stays).
HRESULT CEventSystemTier2::RemoveByIDImpl(ES_OBJECT_TYPE type, LPCWSTR pszID, BOOL fFlags,
                                          DWORD* pdwCookie)
{
    HRESULT hr;
    if (m_bESShutdown)
        return RPC_E_DISCONNECTED;

    ES_TRY
        IRegTable* pTable = NULL;
        const ES_TIER2_TYPE* pType = &g_rgTier2Types[type];
        hr = m_pDB->GetTable(pType->iTable, pType->cFields, pType->pFields, &pTable);
        if (FAILED(hr))
            return hr;

        IRegRow* pRow = NULL;
        BOOL fRemove = TRUE;
        PROPVARIANT varOwner;
        __try
        {
            PropVariantInit(&varOwner);
            hr = pTable->GetRow(pszID, &pRow);
            if (hr != S_OK)
            {
                hr = S_FALSE;
                __leave;
            }

            if (type == ES_OBJECT_SUBSCRIPTION)
            {
                IRegDB* pUserDB = NULL;
                PROPVARIANT varEventClass, varMethod, varPerUser, varECPartition;
                PropVariantInit(&varEventClass);
                PropVariantInit(&varMethod);
                PropVariantInit(&varPerUser);
                PropVariantInit(&varECPartition);
                __try
                {
                    pRow->LockRead();
                    hr = pRow->GetValue(ES_SUBF_OWNER_SID, &varOwner);
                    if (FAILED(hr))
                    {
                        if (hr == REGDB_E_ROWINCOMPLETE)
                            hr = S_FALSE;
                        return hr;
                    }
                    if (!EsIsCallerAllowed(ES_ACCESS_REMOVE, varOwner.bstrVal))
                    {
                        hr = E_ACCESSDENIED;
                        return hr;
                    }
                    hr = pRow->GetValue(ES_SUBF_EVENTCLASS_ID, &varEventClass);
                    if (SUCCEEDED(hr))
                        hr = pRow->GetValue(ES_SUBF_METHOD_NAME, &varMethod);
                    if (SUCCEEDED(hr))
                        hr = pRow->GetValue(ES_SUBF_PER_USER, &varPerUser);
                    if (FAILED(hr))
                        ES_FAIL_HR(hr, ES_CAT_TIER2);
                    hr = pRow->GetValue(ES_SUBF_EC_PARTITION_ID, &varECPartition);
                    if (FAILED(hr))
                        ES_FAIL_HR(hr, ES_CAT_TIER2);
                }
                __finally
                {
                    pRow->UnlockRead();
                }

                NotifyChange2((ES_OBJECT_TYPE)EOC_DeletedObject, pszID, varMethod.bstrVal,
                              varEventClass.bstrVal, varECPartition.bstrVal);

                if (varPerUser.vt == VT_BOOL && varPerUser.boolVal == VARIANT_TRUE)
                {
                    hr = CreateRegDB(varOwner.bstrVal, &pUserDB);
                    if (FAILED(hr))
                    {
                        hr = S_OK;
                    }
                    else
                    {
                        hr = pUserDB->Create(ES_STORE_KEY, NULL);
                        if (SUCCEEDED(hr))
                        {
                            hr = S_OK;
                            EsRemoveUserSubscription(pUserDB, pszID);
                        }
                        pUserDB->Release();
                    }
                }

                // its transient subscriber
                m_lockTransients.Lock();
                DWORD dwCookie = 0;
                BOOL fFound = m_transients.Lookup(pszID, dwCookie);
                if (fFound)
                {
                    if (m_pGIT == NULL)
                    {
                        m_lockTransients.Unlock();
                        if (m_pGIT == NULL)
                            ES_FAILFAST(ES_MSG_INTERNAL_ERROR, ES_CAT_TIER2);
                    }
                    if (pdwCookie != NULL && *pdwCookie != dwCookie)
                        fRemove = FALSE;
                    else
                        m_transients.RemoveKey(pszID);
                }
                m_lockTransients.Unlock();
                if (fFound && fRemove)
                    m_pGIT->RevokeInterfaceFromGlobal(dwCookie);

                PropVariantClear(&varEventClass);
                PropVariantClear(&varMethod);
                PropVariantClear(&varPerUser);
                PropVariantClear(&varECPartition);
            }
            else if (type == ES_OBJECT_EVENTCLASS)
            {
                PROPVARIANT varName, varID, varPartition;
                PropVariantInit(&varName);
                PropVariantInit(&varID);
                PropVariantInit(&varPartition);
                __try
                {
                    pRow->LockRead();
                    hr = pRow->GetValue(ES_ECF_OWNER_SID, &varOwner);
                    if (FAILED(hr))
                    {
                        if (hr == REGDB_E_ROWINCOMPLETE)
                            hr = S_FALSE;
                        return hr;
                    }
                    if (!EsIsCallerAllowed(ES_ACCESS_REMOVE, varOwner.bstrVal))
                    {
                        hr = E_ACCESSDENIED;
                        return hr;
                    }
                    hr = pRow->GetValue(ES_ECF_NAME, &varName);
                    if (FAILED(hr))
                        ES_FAIL_HR(hr, ES_CAT_TIER2);
                    hr = pRow->GetValue(ES_ECF_ID, &varID);
                    if (FAILED(hr))
                        ES_FAIL_HR(hr, ES_CAT_TIER2);
                    hr = pRow->GetValue(ES_ECF_PARTITION_ID, &varPartition);
                    if (FAILED(hr))
                        ES_FAIL_HR(hr, ES_CAT_TIER2);
                    if (!fFlags)
                        EsUnregisterEventClass(varID.bstrVal, varName.bstrVal);
                }
                __finally
                {
                    pRow->UnlockRead();
                }

                NotifyChange((ES_OBJECT_TYPE)EOC_DeletedObject, pszID, varPartition.bstrVal);

                PropVariantClear(&varName);
                PropVariantClear(&varID);
                PropVariantClear(&varPartition);
            }
            else
            {
                hr = S_FALSE;
            }
        }
        __finally
        {
            if (pRow != NULL)
            {
                if (fRemove && hr == S_OK)
                    pRow->MarkDeleted();
                pRow->Release();
            }
            PropVariantClear(&varOwner);
            pTable->Release();
        }
    ES_CATCH(hr)
    return hr;
}
