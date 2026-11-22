//
// subscription2.cpp: a subscription of the store of tier 2 (tier2\subscription2.cpp of the original
// tree): IEventSubscriptionTier2 on a row of the Subscriptions table, its property bags, its transient
// subscriber (an object kept in the global interface table of the service instead of a CLSID or a
// moniker) and the per-user subscriptions (PerUser, kept in the store of the user's hive as well and
// active in the machine's store only while the user is logged on).
//
// Reconstructed from es.dll of XP SP1 (76b90bf1-76b91721; no tree has the source).
//

#include "es.h"
#include "tier2.h"

// 76b90f20: the subscription in the store of its user's hive (a row of fields, its two property
// bags), active there
HRESULT EsWriteUserSubscription(IRegDB* pUserDB, PROPVARIANT* fields,
                                PROPVARIANT* pPubNames, PROPVARIANT* pPubValues,
                                PROPVARIANT* pSubNames, PROPVARIANT* pSubValues, BOOL fVolatile)
{
    HRESULT hr = S_OK;
    IRegTable* pTable = NULL;
    IRegRow* pRow = NULL;

    __try
    {
        hr = pUserDB->GetTable(REGDB_TABLE_SUBSCRIPTIONS, ES_SUBF_COUNT, g_rgSubscriptionFields,
                               &pTable);
        if (FAILED(hr))
            ES_FAIL_HR(hr, ES_CAT_TIER2);

        WCHAR szKey[ES_PARTITIONED_ID_CCH + 1];
        EsMakePartitionedIDFromFields(fields[ES_SUBF_ID], fields[ES_SUBF_SUB_PARTITION_ID],
                                      fields[ES_SUBF_SUB_APPLICATION_ID], szKey);
        hr = pTable->CreateRow(szKey, fVolatile, &pRow);
        if (FAILED(hr))
            ES_FAIL_HR(hr, ES_CAT_TIER2);

        for (int i = 0; i < ES_SUBF_COUNT; i++)
        {
            if (fields[i].vt != VT_EMPTY)
            {
                hr = pRow->SetValue(i, &fields[i]);
                if (FAILED(hr))
                    __leave;
            }
        }
        hr = pRow->SetPropertyBag(ES_PUBLISHER_PROPERTIES, pPubNames, pPubValues);
        if (FAILED(hr))
            __leave;
        hr = pRow->SetPropertyBag(ES_SUBSCRIBER_PROPERTIES, pSubNames, pSubValues);
        if (FAILED(hr))
            __leave;
        pRow->Activate();
    }
    __finally
    {
        if (pRow != NULL)
            pRow->Release();
        if (pTable != NULL)
            pTable->Release();
    }
    return hr;
}

// 76b91082: the subscription goes from the store of its user's hive
void EsRemoveUserSubscription(IRegDB* pUserDB, LPCWSTR pszKey)
{
    IRegTable* pTable = NULL;
    HRESULT hr = pUserDB->GetTable(REGDB_TABLE_SUBSCRIPTIONS, ES_SUBF_COUNT,
                                   g_rgSubscriptionFields, &pTable);
    if (FAILED(hr))
        ES_FAIL_HR(hr, ES_CAT_TIER2);

    IRegRow* pRow = NULL;
    pTable->GetRow(pszKey, &pRow);
    if (pRow != NULL)
    {
        pRow->MarkDeleted();
        pRow->Release();
    }
    pTable->Release();
}

// 76b9167b
CEventSubscriptionTier2::CEventSubscriptionTier2(IRegTable* pTable, IRegRow* pRow)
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

// 76b90bf1
CEventSubscriptionTier2::~CEventSubscriptionTier2()
{
    if (m_pRow != NULL)
        m_pRow->Release();
    if (m_pTable != NULL)
        m_pTable->Release();
    InterlockedDecrement(&g_cTier2Objects);
}

// 76b916e7 (g_rgTier2Types[ES_OBJECT_SUBSCRIPTION])
HRESULT CEventSubscriptionTier2::CreateInstance(IRegTable* pTable, IRegRow* pRow, REFIID riid,
                                                void** ppv)
{
    CEventSubscriptionTier2* pObj = new CEventSubscriptionTier2(pTable, pRow);
    if (pObj == NULL)
        return E_OUTOFMEMORY;
    return pObj->QueryInterface(riid, ppv);
}

// 76b90c21
STDMETHODIMP CEventSubscriptionTier2::QueryInterface(REFIID riid, void** ppv)
{
    if (ppv == NULL)
        return E_POINTER;
    if (riid != IID_IUnknown && riid != IID_IEventSubscriptionTier2)
    {
        *ppv = NULL;
        return E_NOINTERFACE;
    }
    AddRef();
    *ppv = (IEventSubscriptionTier2*)this;
    return S_OK;
}

// 76b8985c
STDMETHODIMP_(ULONG) CEventSubscriptionTier2::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

// 76b910ed
STDMETHODIMP_(ULONG) CEventSubscriptionTier2::Release()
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

// 76b91147: IEventSubscriptionTier2::Initialize: stores a subscription tier 1 saves.
//   fields                 the 18 fields (the VT_EMPTY ones are left out)
//   pPublisherProperties   the names and the values (VT_VECTOR) of the publisher properties,
//   pSubscriberProperties
//   pReserved1, pReserved2 the names and the values of the subscriber properties (each pair only
//                          when both are not NULL)
//   punkSubscriber         a transient subscriber (it goes to the global interface table)
//   fFlags1                the row's key is volatile (a transient subscription)
//   fFlags2                an existing row keeps its subkeys (property bags) when it is rewritten
// An existing row may be changed by its owner or an administrator; a per-user subscription (PerUser)
// of a user that is not logged on fails with EVENT_E_INVALID_PER_USER_SID when the user has no
// store (no profile); it is copied to the store of the user's hive and stays inactive in the
// machine's store while the user is not logged on. A failure marks the row deleted. Then the change
// is notified (EOC_NewObject or EOC_ModifiedObject).
STDMETHODIMP CEventSubscriptionTier2::Initialize(IEventSystemTier2* pTier2, PROPVARIANT fields[18],
                                                 PROPVARIANT* pPublisherProperties,
                                                 PROPVARIANT* pSubscriberProperties,
                                                 PROPVARIANT* pReserved1, PROPVARIANT* pReserved2,
                                                 IUnknown* punkSubscriber, BOOL fFlags1,
                                                 BOOL fFlags2)
{
    HRESULT hr = S_OK;
    ES_TRY
        if (pTier2 == NULL || fields == NULL)
            return E_POINTER;

        WCHAR szKey[ES_PARTITIONED_ID_CCH + 1];
        EsMakePartitionedIDFromFields(fields[ES_SUBF_ID], fields[ES_SUBF_SUB_PARTITION_ID],
                                      fields[ES_SUBF_SUB_APPLICATION_ID], szKey);
        hr = EsSetCloakingBlanket(pTier2, EOAC_DYNAMIC_CLOAKING);
        if (FAILED(hr))
            return hr;

        IRegDB* pUserDB = NULL;
        BYTE fPerUser = FALSE;
        IUnknown* punkUnused = NULL;        // (released by the binary's __finally, never set)
        BYTE fAllowed = FALSE;
        BYTE fNew = FALSE;
        PROPVARIANT varPerUser, varOwner;
        __try
        {
            m_pRow->LockWrite();
            PropVariantInit(&varPerUser);
            PropVariantInit(&varOwner);
            fNew = !m_pRow->IsActivated();
            if (!fNew)
            {
                hr = m_pRow->GetValue(ES_SUBF_PER_USER, &varPerUser);
                fPerUser = (hr == S_OK && varPerUser.boolVal == VARIANT_TRUE);
                PropVariantClear(&varPerUser);
                hr = m_pRow->GetValue(ES_SUBF_OWNER_SID, &varOwner);
                if (hr == S_OK)
                {
                    fAllowed = EsIsCallerAllowed(ES_ACCESS_MODIFY, varOwner.bstrVal);
                    if (!fAllowed)
                    {
                        hr = E_ACCESSDENIED;
                        __leave;
                    }
                }
            }

            // the store of the user of a per-user subscription (it is or was one)
            if ((fields[ES_SUBF_PER_USER].boolVal == VARIANT_TRUE || fPerUser) &&
                punkSubscriber == NULL)
            {
                hr = CreateRegDB(fields[ES_SUBF_OWNER_SID].bstrVal, &pUserDB);
                if (SUCCEEDED(hr))
                    hr = pUserDB->Create(ES_STORE_KEY, NULL);
                if (FAILED(hr))
                {
                    if (hr == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND))
                    {
                        hr = EVENT_E_INVALID_PER_USER_SID;
                        __leave;
                    }
                    LPWSTR pszLogKey = (LPWSTR)_alloca((ES_PARTITIONED_ID_CCH + 1) * sizeof(WCHAR));
                    EsMakePartitionedIDFromFields(fields[ES_SUBF_ID], fields[ES_SUBF_SUB_PARTITION_ID],
                                                  fields[ES_SUBF_SUB_APPLICATION_ID], pszLogKey);
                    EsLogEventHr(ES_CAT_TIER1, 0xC000120B, hr, 2, pszLogKey,
                                 fields[ES_SUBF_OWNER_SID].bstrVal);
                    __leave;
                }
            }

            if (!fNew)
            {
                hr = m_pRow->Clear(fFlags2 == FALSE);
                if (FAILED(hr))
                    __leave;
                if (fPerUser && punkSubscriber == NULL)
                    EsRemoveUserSubscription(pUserDB, szKey);
            }

            for (int i = 0; i < ES_SUBF_COUNT; i++)
            {
                if (fields[i].vt != VT_EMPTY)
                {
                    hr = m_pRow->SetValue(i, &fields[i]);
                    if (FAILED(hr))
                        __leave;
                }
            }

            if (punkSubscriber != NULL)
            {
                BOOL fImpersonating = TRUE;
                hr = CoImpersonateClient();
                if (FAILED(hr))
                {
                    if (hr != RPC_E_CALL_COMPLETE)
                        __leave;
                    fImpersonating = FALSE;
                }
                hr = pTier2->RegisterTransientObject(szKey, punkSubscriber);
                if (fImpersonating)
                    CoRevertToSelf();
                if (FAILED(hr))
                    __leave;
            }

            if (pPublisherProperties != NULL && pSubscriberProperties != NULL)
                hr = m_pRow->SetPropertyBag(ES_PUBLISHER_PROPERTIES, pPublisherProperties,
                                            pSubscriberProperties);
            if (FAILED(hr))
                __leave;
            if (pReserved1 != NULL && pReserved2 != NULL)
                hr = m_pRow->SetPropertyBag(ES_SUBSCRIBER_PROPERTIES, pReserved1, pReserved2);
            if (FAILED(hr))
                __leave;

            if (fields[ES_SUBF_PER_USER].boolVal == VARIANT_TRUE && punkSubscriber == NULL)
            {
                hr = EsWriteUserSubscription(pUserDB, fields, pPublisherProperties,
                                             pSubscriberProperties, pReserved1, pReserved2, FALSE);
                if (FAILED(hr))
                    __leave;

                BOOL fValidSession = FALSE;
                DWORD dwSessionId = (DWORD)-1;
                hr = EsGetUserSessionId(fields[ES_SUBF_OWNER_SID].bstrVal, &fValidSession,
                                        &dwSessionId);
                if (hr == EVENT_E_PER_USER_SID_NOT_LOGGED_ON)
                    hr = S_OK;
                if (FAILED(hr))
                    __leave;
                // active in the machine's store only while the user is logged on (or it is the
                // caller)
                if (!EsIsCallerUser(fields[ES_SUBF_OWNER_SID].bstrVal) && !fValidSession)
                    __leave;
            }
            m_pRow->Activate();
        }
        __finally
        {
            if (FAILED(hr))
                m_pRow->MarkDeleted();
            m_pRow->UnlockWrite();
            if (pUserDB != NULL)
                pUserDB->Release();
            if (punkUnused != NULL)
                punkUnused->Release();
            PropVariantClear(&varPerUser);
            PropVariantClear(&varOwner);
        }
        if (FAILED(hr))
            return hr;

        WCHAR szNotifyKey[ES_PARTITIONED_ID_CCH + 1];
        EsMakePartitionedIDFromFields(fields[ES_SUBF_ID], fields[ES_SUBF_SUB_PARTITION_ID],
                                      fields[ES_SUBF_SUB_APPLICATION_ID], szNotifyKey);
        hr = pTier2->NotifyChange2((ES_OBJECT_TYPE)(fNew ? EOC_NewObject : EOC_ModifiedObject),
                                   szNotifyKey, fields[ES_SUBF_METHOD_NAME].bstrVal,
                                   fields[ES_SUBF_EVENTCLASS_ID].bstrVal,
                                   fields[ES_SUBF_EC_PARTITION_ID].bstrVal);
    ES_CATCH(hr)
    return hr;
}

// 76b90c90: IEventSubscriptionTier2::GetFields: what tier 1 loads of a subscription.
//   pTier2                 the caller's event system (its proxy gets the cloaking blanket)
//   fields                 the 18 fields of the row
//   pPublisherProperties,  the names and values of the publisher properties
//   pSubscriberProperties
//   pReserved1, pReserved2 the names and values of the subscriber properties
//   ppstmSubscriber        the transient subscriber marshaled (CoMarshalInterface, MSHCTX_NOSHAREDMEM,
//                          impersonating the caller), NULL when the subscription has none
// A transient subscriber whose server is gone makes the event system verify all of them and is not
// returned. A subscription with no subscriber at all (no transient object, no SubscriberCLSID, no
// SubscriberMoniker), or whose required field is missing, is logged (0x8000110A), marked deleted
// and HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND).
STDMETHODIMP CEventSubscriptionTier2::GetFields(IEventSystemTier2* pTier2, PROPVARIANT fields[18],
                                                PROPVARIANT* pPublisherProperties,
                                                PROPVARIANT* pSubscriberProperties,
                                                PROPVARIANT* pReserved1, PROPVARIANT* pReserved2,
                                                IStream** ppstmSubscriber)
{
    HRESULT hr = S_OK;
    IUnknown* punkTransient = NULL;

    ES_TRY
        if (pTier2 == NULL || ppstmSubscriber == NULL || fields == NULL)
            return E_POINTER;

        hr = EsSetCloakingBlanket(pTier2, EOAC_DYNAMIC_CLOAKING);
        *ppstmSubscriber = NULL;
        if (FAILED(hr))
            goto Done;

        __try
        {
            m_pRow->LockRead();
            for (int i = 0; i < ES_SUBF_COUNT; i++)
            {
                hr = m_pRow->GetValue(i, &fields[i]);
                if (FAILED(hr))
                    break;
            }
            if (SUCCEEDED(hr))
            {
                WCHAR szKey[ES_PARTITIONED_ID_CCH + 1];
                EsMakePartitionedIDFromFields(fields[ES_SUBF_ID], fields[ES_SUBF_SUB_PARTITION_ID],
                                              fields[ES_SUBF_SUB_APPLICATION_ID], szKey);
                hr = pTier2->GetTransientObject(szKey, &punkTransient);
                if (punkTransient == NULL)
                {
                    if (fields[ES_SUBF_SUBSCRIBER_CLSID].vt == VT_EMPTY &&
                        fields[ES_SUBF_SUBSCRIBER_MONIKER].vt == VT_EMPTY)
                        hr = REGDB_E_ROWINCOMPLETE;
                }
                else
                {
                    hr = CreateStreamOnHGlobal(NULL, TRUE, ppstmSubscriber);
                    if (SUCCEEDED(hr))
                    {
                        hr = CoImpersonateClient();
                        if (SUCCEEDED(hr) || hr == RPC_E_CALL_COMPLETE)
                        {
                            hr = CoMarshalInterface(*ppstmSubscriber, IID_IUnknown, punkTransient,
                                                    MSHCTX_NOSHAREDMEM, NULL, MSHLFLAGS_NORMAL);
                            CoRevertToSelf();
                            if (ES_IS_SERVER_GONE(hr))
                            {
                                pTier2->VerifyTransientSubscribers(L"ALL");
                                (*ppstmSubscriber)->Release();
                                *ppstmSubscriber = NULL;
                                hr = S_OK;
                            }
                            else if (FAILED(hr))
                            {
                                (*ppstmSubscriber)->Release();
                                *ppstmSubscriber = NULL;
                            }
                        }
                    }
                }
            }
            if (SUCCEEDED(hr))
            {
                hr = m_pRow->GetPropertyBag(ES_PUBLISHER_PROPERTIES, pPublisherProperties,
                                            pSubscriberProperties);
                if (SUCCEEDED(hr))
                    hr = m_pRow->GetPropertyBag(ES_SUBSCRIBER_PROPERTIES, pReserved1, pReserved2);
            }
            if (FAILED(hr))
            {
                if (hr == REGDB_E_ROWINCOMPLETE)
                {
                    LPWSTR pszKey = NULL;
                    m_pRow->GetKey(&pszKey);
                    if (pszKey != NULL)
                    {
                        EsLogEvent(ES_CAT_TIER2, 0x8000110A, 1, pszKey);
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
    Done:;
    ES_CATCH(hr)
    if (punkTransient != NULL)
        punkTransient->Release();
    return hr;
}
