//
// subscription.cpp: the subscription object of tier 1 of COM+ Events, CEventSubscription
// (tier1\subscription.cpp of the original tree; es.dll of XP SP1 76b86d0b-76b894b5). See
// subscription.h.
//
// Reconstructed from the x86 es.dll of the SP1 CD; no tree has the source.
//

#include "es.h"
#include "utilities.h"
#include "security.h"
#include "eventclass.h"
#include "subscription.h"

// 76b88c99
CEventSubscription::CEventSubscription()
    : m_pubProps(static_cast<IEventSubscription3*>(this)),
      m_subProps(static_cast<IEventSubscription3*>(this))
{
    m_pTypeInfo = NULL;
    m_cRef = 0;
    m_pGIT = NULL;
    m_dwCookie = 0;
    memset(m_fields, 0, sizeof(m_fields));
    InterlockedIncrement(&g_cObjects);
}

// 76b86d0b
CEventSubscription::~CEventSubscription()
{
    if (m_pTypeInfo != NULL)
        m_pTypeInfo->Release();
    FreePropVariantArray(SUB_FIELD_COUNT, m_fields);

    if (m_pGIT != NULL) {
        HRESULT hr = S_OK;
        __try {
            if (m_dwCookie != 0) {
                hr = m_pGIT->RevokeInterfaceFromGlobal(m_dwCookie);
                if (FAILED(hr))
                    ES_FAIL_HR(hr, ES_CAT_TIER2);
            }
            m_pGIT->Release();
            m_pGIT = NULL;
        } __except (EsUserExceptionFilter(GetExceptionInformation(), ES_CAT_TIER1,
                                          IID_IGlobalInterfaceTable, L"Release", &hr)) {
        }
    }

    ES_ASSERT(m_cRef == 0, ES_CAT_TIER1);
    InterlockedDecrement(&g_cObjects);
}

// 76b88cf0. (When QueryInterface fails the binary does not delete the new object.)
HRESULT CEventSubscription::CreateInstance(REFIID riid, void** ppv)
{
    CEventSubscription* p = new CEventSubscription;
    if (p == NULL)
        return E_OUTOFMEMORY;

    HRESULT hr = p->QueryInterface(riid, ppv);
    if (SUCCEEDED(hr)) {
        InitFieldNewGuid(&p->m_fields[SUB_ID]);
        InitFieldNullGuid(&p->m_fields[SUB_SUBSCRIBER_PARTITION_ID]);
        InitFieldNullGuid(&p->m_fields[SUB_SUBSCRIBER_APPLICATION_ID]);
        InitFieldCurrentUserSid(&p->m_fields[SUB_OWNER_SID]);
        EsMakePartitionedIDFromFields(p->m_fields[SUB_ID], p->m_fields[SUB_SUBSCRIBER_PARTITION_ID],
                                      p->m_fields[SUB_SUBSCRIBER_APPLICATION_ID], p->m_szKey);
        p->m_fields[SUB_ENABLED].boolVal = VARIANT_TRUE;
        p->m_fields[SUB_PER_USER].boolVal = VARIANT_FALSE;
        p->m_fields[SUB_ENABLED].vt = VT_BOOL;
        p->m_fields[SUB_PER_USER].vt = VT_BOOL;
    }
    return hr;
}

// 76b88db5: the fields, the publisher and subscriber properties (two vectors of names and of
// values each) and the transient subscriber (marshaled in a stream) of the subscription of tier 2.
// A subscriber whose server is gone (the RPC errors below) makes tier 2 check its transient
// subscribers and is dropped. (When the QueryInterface of IEventSubscription2 fails the binary does
// not delete the new object; when the Seek of the stream fails it does not release the stream.)
HRESULT CEventSubscription::CreateFromTier2(IEventSystemTier2* pTier2, IUnknown* pObjTier2,
                                            LPCWSTR* ppszKey, IUnknown** ppObj)
{
    CEventSubscription* p = new CEventSubscription;
    if (p == NULL)
        return E_OUTOFMEMORY;

    HRESULT hr = S_OK;
    hr = p->QueryInterface(IID_IEventSubscription2, (void**)ppObj);
    if (FAILED(hr))
        return hr;

    IEventSubscriptionTier2* pTier2Sub = NULL;
    hr = pObjTier2->QueryInterface(IID_IEventSubscriptionTier2, (void**)&pTier2Sub);
    if (FAILED(hr))
        return hr;

    CoSetProxyBlanket(pTier2Sub, RPC_C_AUTHN_DEFAULT, RPC_C_AUTHZ_DEFAULT, NULL,
                      RPC_C_AUTHN_LEVEL_DEFAULT, RPC_C_IMP_LEVEL_IMPERSONATE, NULL,
                      EOAC_DYNAMIC_CLOAKING);

    PROPVARIANT pubNames, pubProps, subNames, subProps;
    memset(&pubNames, 0, sizeof(pubNames));
    memset(&pubProps, 0, sizeof(pubProps));
    memset(&subNames, 0, sizeof(subNames));
    memset(&subProps, 0, sizeof(subProps));
    IStream* pstmSubscriber = NULL;
    IUnknown* punkSubscriber = NULL;

    hr = pTier2Sub->GetFields(pTier2, p->m_fields, &pubNames, &pubProps, &subNames, &subProps,
                              &pstmSubscriber);
    pTier2Sub->Release();
    if (FAILED(hr))
        return hr;

    EsMakePartitionedIDFromFields(p->m_fields[SUB_ID], p->m_fields[SUB_SUBSCRIBER_PARTITION_ID],
                                  p->m_fields[SUB_SUBSCRIBER_APPLICATION_ID], p->m_szKey);

    if (pubNames.vt == (VT_VECTOR | VT_LPWSTR)) {
        ES_ASSERT(pubProps.vt == (VT_VECTOR | VT_VARIANT), ES_CAT_TIER1);
        for (ULONG i = 0; i < pubNames.calpwstr.cElems; i++)
            p->m_pubProps.Add((VARIANT*)&pubProps.capropvar.pElems[i],
                              pubNames.calpwstr.pElems[i]);
    }
    if (subNames.vt == (VT_VECTOR | VT_LPWSTR)) {
        ES_ASSERT(subProps.vt == (VT_VECTOR | VT_VARIANT), ES_CAT_TIER1);
        for (ULONG i = 0; i < subNames.calpwstr.cElems; i++)
            p->m_subProps.Add((VARIANT*)&subProps.capropvar.pElems[i],
                              subNames.calpwstr.pElems[i]);
    }

    PropVariantClear(&pubNames);
    PropVariantClear(&pubProps);
    PropVariantClear(&subNames);
    PropVariantClear(&subProps);

    if (ppszKey != NULL)
        *ppszKey = p->m_szKey;

    if (FAILED(hr) || pstmSubscriber == NULL)
        return hr;

    LARGE_INTEGER liZero;
    liZero.QuadPart = 0;
    hr = pstmSubscriber->Seek(liZero, STREAM_SEEK_SET, NULL);
    if (SUCCEEDED(hr)) {
        hr = CoUnmarshalInterface(pstmSubscriber, IID_IUnknown, (void**)&punkSubscriber);
        pstmSubscriber->Release();
        if (hr == HRESULT_FROM_WIN32(RPC_S_SERVER_UNAVAILABLE) ||
            hr == HRESULT_FROM_WIN32(RPC_S_CALL_FAILED) ||
            hr == HRESULT_FROM_WIN32(RPC_S_CALL_FAILED_DNE) || hr == RPC_E_DISCONNECTED) {
            pTier2->VerifyTransientSubscribers(L"ALL");
            hr = S_OK;
            punkSubscriber = NULL;
        } else if (FAILED(hr)) {
            punkSubscriber = NULL;
        }
    }

    if (punkSubscriber == NULL)
        return hr;

    if (p->m_pGIT == NULL) {
        hr = CoCreateInstance(CLSID_StdGlobalInterfaceTable, NULL, CLSCTX_ALL,
                              IID_IGlobalInterfaceTable, (void**)&p->m_pGIT);
        if (FAILED(hr))
            ES_FAIL_HR(hr, ES_CAT_TIER2);
    }
    hr = p->m_pGIT->RegisterInterfaceInGlobal(punkSubscriber, IID_IUnknown, &p->m_dwCookie);
    if (FAILED(hr))
        ES_FAIL_HR(hr, ES_CAT_TIER2);

    __try {
        punkSubscriber->Release();
    } __except (EsUserExceptionFilter(GetExceptionInformation(), ES_CAT_TIER1, IID_IUnknown,
                                      L"Release", &hr)) {
    }
    return hr;
}

// 76b890d6: CreateFromTier2 with the configured check of the subscriber's partition; *ppObj and
// *ppszKey only when it succeeds. (When the check fails the binary clears neither the property
// vectors nor the stream tier 2 gave.)
HRESULT CEventSubscription::CreateFromTier2Checked(IEventSystemTier2* pTier2, IUnknown* pObjTier2,
                                                   LPCWSTR* ppszKey, BOOL fConfigured,
                                                   IUnknown** ppObj)
{
    CEventSubscription* p = new CEventSubscription;
    if (p == NULL)
        return E_OUTOFMEMORY;

    IUnknown* pObj = NULL;
    HRESULT hr = S_OK;
    hr = p->QueryInterface(IID_IEventSubscription2, (void**)&pObj);
    if (FAILED(hr))
        return hr;

    IEventSubscriptionTier2* pTier2Sub = NULL;
    hr = pObjTier2->QueryInterface(IID_IEventSubscriptionTier2, (void**)&pTier2Sub);
    if (FAILED(hr))
        return hr;

    CoSetProxyBlanket(pTier2Sub, RPC_C_AUTHN_DEFAULT, RPC_C_AUTHZ_DEFAULT, NULL,
                      RPC_C_AUTHN_LEVEL_DEFAULT, RPC_C_IMP_LEVEL_IMPERSONATE, NULL,
                      EOAC_DYNAMIC_CLOAKING);

    PROPVARIANT pubNames, pubProps, subNames, subProps;
    memset(&pubNames, 0, sizeof(pubNames));
    memset(&pubProps, 0, sizeof(pubProps));
    memset(&subNames, 0, sizeof(subNames));
    memset(&subProps, 0, sizeof(subProps));
    IStream* pstmSubscriber = NULL;
    IUnknown* punkSubscriber = NULL;

    hr = pTier2Sub->GetFields(pTier2, p->m_fields, &pubNames, &pubProps, &subNames, &subProps,
                              &pstmSubscriber);
    pTier2Sub->Release();

    if (SUCCEEDED(hr)) {
        GUID guidPartition = GUID_NULL;
        if (p->m_fields[SUB_SUBSCRIBER_PARTITION_ID].vt != VT_EMPTY) {
            hr = CLSIDFromString(p->m_fields[SUB_SUBSCRIBER_PARTITION_ID].bstrVal, &guidPartition);
            if (FAILED(hr))
                ES_FAIL_HR(hr, ES_CAT_TIER1);
        } else {
            guidPartition = GUID_NULL;
        }
        if (fConfigured) {
            if (guidPartition == GUID_NULL)
                hr = EVENT_E_CANT_MODIFY_OR_DELETE_UNCONFIGURED_OBJECT;
        } else {
            if (guidPartition != GUID_NULL)
                hr = EVENT_E_CANT_MODIFY_OR_DELETE_CONFIGURED_OBJECT;
        }
    }

    if (SUCCEEDED(hr)) {
        EsMakePartitionedIDFromFields(p->m_fields[SUB_ID],
                                      p->m_fields[SUB_SUBSCRIBER_PARTITION_ID],
                                      p->m_fields[SUB_SUBSCRIBER_APPLICATION_ID], p->m_szKey);

        if (pubNames.vt == (VT_VECTOR | VT_LPWSTR)) {
            ES_ASSERT(pubProps.vt == (VT_VECTOR | VT_VARIANT), ES_CAT_TIER1);
            for (ULONG i = 0; i < pubNames.calpwstr.cElems; i++)
                p->m_pubProps.Add((VARIANT*)&pubProps.capropvar.pElems[i],
                                  pubNames.calpwstr.pElems[i]);
        }
        if (subNames.vt == (VT_VECTOR | VT_LPWSTR)) {
            ES_ASSERT(subProps.vt == (VT_VECTOR | VT_VARIANT), ES_CAT_TIER1);
            for (ULONG i = 0; i < subNames.calpwstr.cElems; i++)
                p->m_subProps.Add((VARIANT*)&subProps.capropvar.pElems[i],
                                  subNames.calpwstr.pElems[i]);
        }

        PropVariantClear(&pubNames);
        PropVariantClear(&pubProps);
        PropVariantClear(&subNames);
        PropVariantClear(&subProps);

        if (SUCCEEDED(hr)) {
            *ppObj = pObj;
            if (ppszKey != NULL)
                *ppszKey = p->m_szKey;
        } else {
            pObj->Release();
        }
    } else {
        pObj->Release();
    }

    if (FAILED(hr) || pstmSubscriber == NULL)
        return hr;

    LARGE_INTEGER liZero;
    liZero.QuadPart = 0;
    hr = pstmSubscriber->Seek(liZero, STREAM_SEEK_SET, NULL);
    if (SUCCEEDED(hr)) {
        hr = CoUnmarshalInterface(pstmSubscriber, IID_IUnknown, (void**)&punkSubscriber);
        pstmSubscriber->Release();
        if (hr == HRESULT_FROM_WIN32(RPC_S_SERVER_UNAVAILABLE) ||
            hr == HRESULT_FROM_WIN32(RPC_S_CALL_FAILED) ||
            hr == HRESULT_FROM_WIN32(RPC_S_CALL_FAILED_DNE) || hr == RPC_E_DISCONNECTED) {
            pTier2->VerifyTransientSubscribers(L"ALL");
            hr = S_OK;
            punkSubscriber = NULL;
        } else if (FAILED(hr)) {
            punkSubscriber = NULL;
        }
    }

    if (punkSubscriber == NULL)
        return hr;

    if (p->m_pGIT == NULL) {
        hr = CoCreateInstance(CLSID_StdGlobalInterfaceTable, NULL, CLSCTX_ALL,
                              IID_IGlobalInterfaceTable, (void**)&p->m_pGIT);
        if (FAILED(hr))
            ES_FAIL_HR(hr, ES_CAT_TIER2);
    }
    hr = p->m_pGIT->RegisterInterfaceInGlobal(punkSubscriber, IID_IUnknown, &p->m_dwCookie);
    if (FAILED(hr))
        ES_FAIL_HR(hr, ES_CAT_TIER2);

    __try {
        punkSubscriber->Release();
    } __except (EsUserExceptionFilter(GetExceptionInformation(), ES_CAT_TIER1, IID_IUnknown,
                                      L"Release", &hr)) {
    }
    return hr;
}

// ---- IUnknown ----------------------------------------------------------------------------------

// 76b86df6
STDMETHODIMP CEventSubscription::QueryInterface(REFIID riid, void** ppv)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(ppv);

        IUnknown* punk;
        if (riid == IID_IUnknown || riid == IID_IEventSubscription ||
            riid == IID_IEventSubscription2 || riid == IID_IEventSubscription3 ||
            riid == IID_IDispatch)
            punk = static_cast<IEventSubscription3*>(this);
        else if (riid == IID_IEventSystemPersistable)
            punk = static_cast<IEventSystemPersistable*>(this);
        else
            return E_NOINTERFACE;

        ES_CHECK_PTR(punk, ES_CAT_TIER1);
        punk->AddRef();
        *ppv = punk;
    ES_CATCH(hr)
    return hr;
}

// 76b94223 (the linker folded it with a function of tier 2 that does the same)
STDMETHODIMP_(ULONG) CEventSubscription::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

// 76b8872f
STDMETHODIMP_(ULONG) CEventSubscription::Release()
{
    if (InterlockedDecrement(&m_cRef) == 0) {
        HRESULT hr = S_OK;
        ES_TRY
            delete this;
        ES_CATCH(hr)
        return 0;
    }
    return m_cRef;
}

// ---- IDispatch: the type information of IEventSubscription2 -----------------------------------

// 76b86ef3
STDMETHODIMP CEventSubscription::GetTypeInfoCount(UINT* pctinfo)
{
    HRESULT hr = S_OK;
    ES_TRY
        if (pctinfo == NULL)
            return E_INVALIDARG;
        *pctinfo = 1;
    ES_CATCH(hr)
    return hr;
}

// 76b86f40
STDMETHODIMP CEventSubscription::GetTypeInfo(UINT iTInfo, LCID lcid, ITypeInfo** ppTInfo)
{
    HRESULT hr = S_OK;
    ES_TRY
        if (ppTInfo == NULL)
            return E_INVALIDARG;
        *ppTInfo = NULL;
        if (iTInfo != 0)
            return DISP_E_BADINDEX;
        if (m_pTypeInfo == NULL) {
            hr = EsGetTypeInfoOfGuid(IID_IEventSubscription2, &m_pTypeInfo);
            if (FAILED(hr))
                return hr;
        }
        *ppTInfo = m_pTypeInfo;
        m_pTypeInfo->AddRef();
    ES_CATCH(hr)
    return hr;
}

// 76b86fbf
STDMETHODIMP CEventSubscription::GetIDsOfNames(REFIID riid, LPOLESTR* rgszNames, UINT cNames,
                                               LCID lcid, DISPID* rgDispId)
{
    HRESULT hr = S_OK;

    if (riid != IID_NULL)
        return DISP_E_UNKNOWNINTERFACE;

    ES_TRY
        if (m_pTypeInfo == NULL) {
            hr = EsGetTypeInfoOfGuid(IID_IEventSubscription2, &m_pTypeInfo);
            if (FAILED(hr))
                return hr;
        }
        hr = m_pTypeInfo->GetIDsOfNames(rgszNames, cNames, rgDispId);
    ES_CATCH(hr)
    return hr;
}

// 76b87042
STDMETHODIMP CEventSubscription::Invoke(DISPID dispIdMember, REFIID riid, LCID lcid, WORD wFlags,
                                        DISPPARAMS* pDispParams, VARIANT* pVarResult,
                                        EXCEPINFO* pExcepInfo, UINT* puArgErr)
{
    HRESULT hr = S_OK;

    if (riid != IID_NULL)
        return DISP_E_UNKNOWNINTERFACE;

    ES_TRY
        if (m_pTypeInfo == NULL) {
            hr = EsGetTypeInfoOfGuid(IID_IEventSubscription2, &m_pTypeInfo);
            if (FAILED(hr))
                return hr;
        }
        hr = m_pTypeInfo->Invoke(static_cast<IEventSubscription3*>(this), dispIdMember, wFlags,
                                 pDispParams, pVarResult, pExcepInfo, puArgErr);
    ES_CATCH(hr)
    return hr;
}

// ---- IEventSubscription ------------------------------------------------------------------------

// 76b870cf
STDMETHODIMP CEventSubscription::get_SubscriptionID(BSTR* pbstrSubscriptionID)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pbstrSubscriptionID);
        if (m_fields[SUB_ID].vt == VT_EMPTY) {
            *pbstrSubscriptionID = NULL;
            return S_FALSE;
        }
        hr = AllocBstr(pbstrSubscriptionID, m_fields[SUB_ID].bstrVal);
    ES_CATCH(hr)
    return hr;
}

// 76b8712d: the ID is kept in StringFromCLSID's form; the key changes with it
STDMETHODIMP CEventSubscription::put_SubscriptionID(BSTR bstrSubscriptionID)
{
    HRESULT hr = S_OK;
    ES_TRY
        GUID guid;
        if (!IsGuidString(bstrSubscriptionID, &guid))
            return E_INVALIDARG;

        PropVariantClear(&m_fields[SUB_ID]);

        LPOLESTR pszGuid = NULL;
        hr = StringFromCLSID(guid, &pszGuid);
        if (FAILED(hr))
            ES_FAIL_HR(hr, ES_CAT_TIER1);
        m_fields[SUB_ID].vt = VT_BSTR;
        AllocBstr(&m_fields[SUB_ID].bstrVal, pszGuid);
        EsMakePartitionedIDFromFields(m_fields[SUB_ID], m_fields[SUB_SUBSCRIBER_PARTITION_ID],
                                      m_fields[SUB_SUBSCRIBER_APPLICATION_ID], m_szKey);
        g_pMalloc->Free(pszGuid);
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b87210
STDMETHODIMP CEventSubscription::get_SubscriptionName(BSTR* pbstrSubscriptionName)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pbstrSubscriptionName);
        if (m_fields[SUB_NAME].vt == VT_EMPTY) {
            *pbstrSubscriptionName = NULL;
            return S_FALSE;
        }
        hr = AllocBstr(pbstrSubscriptionName, m_fields[SUB_NAME].bstrVal);
    ES_CATCH(hr)
    return hr;
}

// 76b8726e: the name cannot be empty
STDMETHODIMP CEventSubscription::put_SubscriptionName(BSTR bstrSubscriptionName)
{
    HRESULT hr = S_OK;
    ES_TRY
        if (bstrSubscriptionName == NULL || bstrSubscriptionName[0] == 0)
            return E_INVALIDARG;
        PropVariantClear(&m_fields[SUB_NAME]);
        m_fields[SUB_NAME].vt = VT_BSTR;
        AllocBstr(&m_fields[SUB_NAME].bstrVal, bstrSubscriptionName);
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b872d7
STDMETHODIMP CEventSubscription::get_PublisherID(BSTR* pbstrPublisherID)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pbstrPublisherID);
        if (m_fields[SUB_PUBLISHER_ID].vt == VT_EMPTY) {
            *pbstrPublisherID = NULL;
            return S_FALSE;
        }
        hr = AllocBstr(pbstrPublisherID, m_fields[SUB_PUBLISHER_ID].bstrVal);
    ES_CATCH(hr)
    return hr;
}

// 76b87335
STDMETHODIMP CEventSubscription::put_PublisherID(BSTR bstrPublisherID)
{
    HRESULT hr = S_OK;
    ES_TRY
        PropVariantClear(&m_fields[SUB_PUBLISHER_ID]);
        if (bstrPublisherID != NULL && bstrPublisherID[0] != 0) {
            m_fields[SUB_PUBLISHER_ID].vt = VT_BSTR;
            AllocBstr(&m_fields[SUB_PUBLISHER_ID].bstrVal, bstrPublisherID);
        }
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b87395
STDMETHODIMP CEventSubscription::get_EventClassID(BSTR* pbstrEventClassID)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pbstrEventClassID);
        if (m_fields[SUB_EVENTCLASS_ID].vt == VT_EMPTY) {
            *pbstrEventClassID = NULL;
            return S_FALSE;
        }
        hr = AllocBstr(pbstrEventClassID, m_fields[SUB_EVENTCLASS_ID].bstrVal);
    ES_CATCH(hr)
    return hr;
}

// 76b873f3: empty takes the event class away; else a CLSID (CLSIDFromString takes a ProgID too),
// kept in StringFromCLSID's form
STDMETHODIMP CEventSubscription::put_EventClassID(BSTR bstrEventClassID)
{
    HRESULT hr = S_OK;
    ES_TRY
        CLSID clsid;
        bool fSet = (bstrEventClassID != NULL && bstrEventClassID[0] != 0);
        if (fSet) {
            hr = CLSIDFromString(bstrEventClassID, &clsid);
            if (FAILED(hr))
                return E_INVALIDARG;
        }

        PropVariantClear(&m_fields[SUB_EVENTCLASS_ID]);
        if (fSet) {
            LPOLESTR pszGuid = NULL;
            hr = StringFromCLSID(clsid, &pszGuid);
            if (FAILED(hr))
                ES_FAIL_HR(hr, ES_CAT_TIER1);
            m_fields[SUB_EVENTCLASS_ID].vt = VT_BSTR;
            AllocBstr(&m_fields[SUB_EVENTCLASS_ID].bstrVal, pszGuid);
            g_pMalloc->Free(pszGuid);
        }
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b874bd
STDMETHODIMP CEventSubscription::get_MethodName(BSTR* pbstrMethodName)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pbstrMethodName);
        if (m_fields[SUB_METHOD_NAME].vt == VT_EMPTY) {
            *pbstrMethodName = NULL;
            return S_FALSE;
        }
        hr = AllocBstr(pbstrMethodName, m_fields[SUB_METHOD_NAME].bstrVal);
    ES_CATCH(hr)
    return hr;
}

// 76b8751b
STDMETHODIMP CEventSubscription::put_MethodName(BSTR bstrMethodName)
{
    HRESULT hr = S_OK;
    ES_TRY
        PropVariantClear(&m_fields[SUB_METHOD_NAME]);
        if (bstrMethodName != NULL && bstrMethodName[0] != 0) {
            m_fields[SUB_METHOD_NAME].vt = VT_BSTR;
            AllocBstr(&m_fields[SUB_METHOD_NAME].bstrVal, bstrMethodName);
        }
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b87578
STDMETHODIMP CEventSubscription::get_SubscriberCLSID(BSTR* pbstrSubscriberCLSID)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pbstrSubscriberCLSID);
        if (m_fields[SUB_SUBSCRIBER_CLSID].vt == VT_EMPTY) {
            *pbstrSubscriberCLSID = NULL;
            return S_FALSE;
        }
        hr = AllocBstr(pbstrSubscriberCLSID, m_fields[SUB_SUBSCRIBER_CLSID].bstrVal);
    ES_CATCH(hr)
    return hr;
}

// 76b875d3: a subscriber class and a transient subscriber exclude each other; the class is kept
// in StringFromCLSID's form
STDMETHODIMP CEventSubscription::put_SubscriberCLSID(BSTR bstrSubscriberCLSID)
{
    HRESULT hr = S_OK;
    ES_TRY
        CLSID clsid;
        bool fSet = (bstrSubscriberCLSID != NULL && bstrSubscriberCLSID[0] != 0);
        if (fSet) {
            if (m_pGIT != NULL)
                return E_INVALIDARG;
            hr = CLSIDFromString(bstrSubscriberCLSID, &clsid);
            if (FAILED(hr))
                return E_INVALIDARG;
        }

        PropVariantClear(&m_fields[SUB_SUBSCRIBER_CLSID]);
        if (fSet) {
            LPOLESTR pszGuid = NULL;
            hr = StringFromCLSID(clsid, &pszGuid);
            if (FAILED(hr))
                ES_FAIL_HR(hr, ES_CAT_TIER1);
            m_fields[SUB_SUBSCRIBER_CLSID].vt = VT_BSTR;
            AllocBstr(&m_fields[SUB_SUBSCRIBER_CLSID].bstrVal, pszGuid);
            g_pMalloc->Free(pszGuid);
        }
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b876a5: the transient subscriber, from the global interface table
STDMETHODIMP CEventSubscription::get_SubscriberInterface(IUnknown** ppSubscriberInterface)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(ppSubscriberInterface);
        if (m_pGIT != NULL && m_dwCookie != 0) {
            hr = m_pGIT->GetInterfaceFromGlobal(m_dwCookie, IID_IUnknown,
                                                (void**)ppSubscriberInterface);
            if (FAILED(hr))
                ES_FAIL_HR(hr, ES_CAT_TIER2);
        } else {
            hr = S_FALSE;
        }
    ES_CATCH(hr)
    return hr;
}

// 76b8772a: a transient subscriber (NULL: none), kept in the global interface table; not with a
// subscriber class or moniker
STDMETHODIMP CEventSubscription::put_SubscriberInterface(IUnknown* pSubscriberInterface)
{
    HRESULT hr = S_OK;
    ES_TRY
        if (pSubscriberInterface != NULL &&
            (m_fields[SUB_SUBSCRIBER_CLSID].vt != VT_EMPTY ||
             m_fields[SUB_SUBSCRIBER_MONIKER].vt != VT_EMPTY))
            return E_INVALIDARG;

        if (m_pGIT != NULL && m_dwCookie != 0) {
            hr = m_pGIT->RevokeInterfaceFromGlobal(m_dwCookie);
            if (FAILED(hr))
                ES_FAIL_HR(hr, ES_CAT_TIER2);
        }
        m_dwCookie = 0;

        if (pSubscriberInterface != NULL) {
            if (m_pGIT == NULL) {
                hr = CoCreateInstance(CLSID_StdGlobalInterfaceTable, NULL, CLSCTX_ALL,
                                      IID_IGlobalInterfaceTable, (void**)&m_pGIT);
                if (FAILED(hr))
                    ES_FAIL_HR(hr, ES_CAT_TIER2);
            }
            hr = m_pGIT->RegisterInterfaceInGlobal(pSubscriberInterface, IID_IUnknown,
                                                   &m_dwCookie);
            if (FAILED(hr))
                ES_FAIL_HR(hr, ES_CAT_TIER2);
        } else if (m_pGIT != NULL) {
            m_pGIT->Release();
            m_pGIT = NULL;
        }
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b87836
STDMETHODIMP CEventSubscription::get_PerUser(BOOL* pfPerUser)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pfPerUser);
        ES_ASSERT(m_fields[SUB_PER_USER].vt == VT_BOOL, ES_CAT_TIER1);
        *pfPerUser = (m_fields[SUB_PER_USER].boolVal == VARIANT_TRUE);
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b878a3
STDMETHODIMP CEventSubscription::put_PerUser(BOOL fPerUser)
{
    HRESULT hr = S_OK;
    ES_TRY
        PropVariantClear(&m_fields[SUB_PER_USER]);
        m_fields[SUB_PER_USER].vt = VT_BOOL;
        m_fields[SUB_PER_USER].boolVal = fPerUser ? VARIANT_TRUE : VARIANT_FALSE;
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b878f8
STDMETHODIMP CEventSubscription::get_OwnerSID(BSTR* pbstrOwnerSID)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pbstrOwnerSID);
        if (m_fields[SUB_OWNER_SID].vt == VT_EMPTY) {
            *pbstrOwnerSID = NULL;
            return S_FALSE;
        }
        hr = AllocBstr(pbstrOwnerSID, m_fields[SUB_OWNER_SID].bstrVal);
    ES_CATCH(hr)
    return hr;
}

// 76b87959: only an administrator gives a subscription another owner
STDMETHODIMP CEventSubscription::put_OwnerSID(BSTR bstrOwnerSID)
{
    HRESULT hr = S_OK;
    ES_TRY
        if (bstrOwnerSID == NULL || bstrOwnerSID[0] == 0)
            return E_INVALIDARG;
        if (!IsCallerAdministrator())
            return E_ACCESSDENIED;
        PropVariantClear(&m_fields[SUB_OWNER_SID]);
        m_fields[SUB_OWNER_SID].vt = VT_BSTR;
        AllocBstr(&m_fields[SUB_OWNER_SID].bstrVal, bstrOwnerSID);
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b879d8
STDMETHODIMP CEventSubscription::get_Enabled(BOOL* pfEnabled)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pfEnabled);
        ES_ASSERT(m_fields[SUB_ENABLED].vt == VT_BOOL, ES_CAT_TIER1);
        *pfEnabled = (m_fields[SUB_ENABLED].boolVal == VARIANT_TRUE);
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b87a48
STDMETHODIMP CEventSubscription::put_Enabled(BOOL fEnabled)
{
    HRESULT hr = S_OK;
    ES_TRY
        PropVariantClear(&m_fields[SUB_ENABLED]);
        m_fields[SUB_ENABLED].vt = VT_BOOL;
        m_fields[SUB_ENABLED].boolVal = fEnabled ? VARIANT_TRUE : VARIANT_FALSE;
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b87aa0
STDMETHODIMP CEventSubscription::get_Description(BSTR* pbstrDescription)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pbstrDescription);
        if (m_fields[SUB_DESCRIPTION].vt == VT_EMPTY) {
            *pbstrDescription = NULL;
            return S_FALSE;
        }
        hr = AllocBstr(pbstrDescription, m_fields[SUB_DESCRIPTION].bstrVal);
    ES_CATCH(hr)
    return hr;
}

// 76b87b01
STDMETHODIMP CEventSubscription::put_Description(BSTR bstrDescription)
{
    HRESULT hr = S_OK;
    ES_TRY
        PropVariantClear(&m_fields[SUB_DESCRIPTION]);
        if (bstrDescription != NULL && bstrDescription[0] != 0) {
            m_fields[SUB_DESCRIPTION].vt = VT_BSTR;
            AllocBstr(&m_fields[SUB_DESCRIPTION].bstrVal, bstrDescription);
        }
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b87b64
STDMETHODIMP CEventSubscription::get_MachineName(BSTR* pbstrMachineName)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pbstrMachineName);
        if (m_fields[SUB_MACHINE_NAME].vt == VT_EMPTY) {
            *pbstrMachineName = NULL;
            return S_FALSE;
        }
        hr = AllocBstr(pbstrMachineName, m_fields[SUB_MACHINE_NAME].bstrVal);
    ES_CATCH(hr)
    return hr;
}

// 76b87bc5
STDMETHODIMP CEventSubscription::put_MachineName(BSTR bstrMachineName)
{
    HRESULT hr = S_OK;
    ES_TRY
        PropVariantClear(&m_fields[SUB_MACHINE_NAME]);
        if (bstrMachineName != NULL && bstrMachineName[0] != 0) {
            m_fields[SUB_MACHINE_NAME].vt = VT_BSTR;
            AllocBstr(&m_fields[SUB_MACHINE_NAME].bstrVal, bstrMachineName);
        }
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b87c28
STDMETHODIMP CEventSubscription::GetPublisherProperty(BSTR bstrPropertyName,
                                                      VARIANT* propertyValue)
{
    HRESULT hr = S_OK;
    ES_TRY
        hr = m_pubProps.get_Item(bstrPropertyName, propertyValue);
    ES_CATCH(hr)
    return hr;
}

// 76b87c70
STDMETHODIMP CEventSubscription::PutPublisherProperty(BSTR bstrPropertyName,
                                                      VARIANT* propertyValue)
{
    HRESULT hr = S_OK;
    ES_TRY
        hr = m_pubProps.Add(propertyValue, bstrPropertyName);
    ES_CATCH(hr)
    return hr;
}

// 76b87cb8
STDMETHODIMP CEventSubscription::RemovePublisherProperty(BSTR bstrPropertyName)
{
    HRESULT hr = S_OK;
    ES_TRY
        hr = m_pubProps.Remove(bstrPropertyName);
    ES_CATCH(hr)
    return hr;
}

// 76b87cfd: the collection is a part of the subscription (its references are the subscription's)
STDMETHODIMP CEventSubscription::GetPublisherPropertyCollection(IEventObjectCollection** collection)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(collection);
        *collection = &m_pubProps;
        m_pubProps.AddRef();
    ES_CATCH(hr)
    return hr;
}

// 76b87d4b
STDMETHODIMP CEventSubscription::GetSubscriberProperty(BSTR bstrPropertyName,
                                                       VARIANT* propertyValue)
{
    HRESULT hr = S_OK;
    ES_TRY
        hr = m_subProps.get_Item(bstrPropertyName, propertyValue);
    ES_CATCH(hr)
    return hr;
}

// 76b87d93
STDMETHODIMP CEventSubscription::PutSubscriberProperty(BSTR bstrPropertyName,
                                                       VARIANT* propertyValue)
{
    HRESULT hr = S_OK;
    ES_TRY
        hr = m_subProps.Add(propertyValue, bstrPropertyName);
    ES_CATCH(hr)
    return hr;
}

// 76b87ddb
STDMETHODIMP CEventSubscription::RemoveSubscriberProperty(BSTR bstrPropertyName)
{
    HRESULT hr = S_OK;
    ES_TRY
        hr = m_subProps.Remove(bstrPropertyName);
    ES_CATCH(hr)
    return hr;
}

// 76b87e20
STDMETHODIMP CEventSubscription::GetSubscriberPropertyCollection(IEventObjectCollection** collection)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(collection);
        *collection = &m_subProps;
        m_subProps.AddRef();
    ES_CATCH(hr)
    return hr;
}

// 76b87e6e
STDMETHODIMP CEventSubscription::get_InterfaceID(BSTR* pbstrInterfaceID)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pbstrInterfaceID);
        if (m_fields[SUB_INTERFACE_ID].vt == VT_EMPTY) {
            *pbstrInterfaceID = NULL;
            return S_FALSE;
        }
        hr = AllocBstr(pbstrInterfaceID, m_fields[SUB_INTERFACE_ID].bstrVal);
    ES_CATCH(hr)
    return hr;
}

// 76b87ed2: empty takes the interface away; else an IID in braces but not IUnknown's or
// IDispatch's, kept in StringFromCLSID's form
STDMETHODIMP CEventSubscription::put_InterfaceID(BSTR bstrInterfaceID)
{
    HRESULT hr = S_OK;
    ES_TRY
        GUID guid;
        bool fSet = (bstrInterfaceID != NULL && bstrInterfaceID[0] != 0);
        if (fSet) {
            if (!IsGuidString(bstrInterfaceID, &guid) || guid == IID_IUnknown ||
                guid == IID_IDispatch)
                return E_INVALIDARG;
        }

        PropVariantClear(&m_fields[SUB_INTERFACE_ID]);
        if (fSet) {
            LPOLESTR pszGuid = NULL;
            hr = StringFromCLSID(guid, &pszGuid);
            if (FAILED(hr))
                ES_FAIL_HR(hr, ES_CAT_TIER1);
            m_fields[SUB_INTERFACE_ID].vt = VT_BSTR;
            AllocBstr(&m_fields[SUB_INTERFACE_ID].bstrVal, pszGuid);
            g_pMalloc->Free(pszGuid);
        }
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// ---- IEventSubscription2 -----------------------------------------------------------------------

// 76b87fc0
STDMETHODIMP CEventSubscription::get_FilterCriteria(BSTR* pbstrFilterCriteria)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pbstrFilterCriteria);
        if (m_fields[SUB_FILTER_CRITERIA].vt == VT_EMPTY) {
            *pbstrFilterCriteria = NULL;
            return S_FALSE;
        }
        hr = AllocBstr(pbstrFilterCriteria, m_fields[SUB_FILTER_CRITERIA].bstrVal);
    ES_CATCH(hr)
    return hr;
}

// 76b88024
STDMETHODIMP CEventSubscription::put_FilterCriteria(BSTR bstrFilterCriteria)
{
    HRESULT hr = S_OK;
    ES_TRY
        PropVariantClear(&m_fields[SUB_FILTER_CRITERIA]);
        if (bstrFilterCriteria != NULL && bstrFilterCriteria[0] != 0) {
            m_fields[SUB_FILTER_CRITERIA].vt = VT_BSTR;
            AllocBstr(&m_fields[SUB_FILTER_CRITERIA].bstrVal, bstrFilterCriteria);
        }
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b8808a
STDMETHODIMP CEventSubscription::get_SubscriberMoniker(BSTR* pbstrSubscriberMoniker)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pbstrSubscriberMoniker);
        if (m_fields[SUB_SUBSCRIBER_MONIKER].vt == VT_EMPTY) {
            *pbstrSubscriberMoniker = NULL;
            return S_FALSE;
        }
        hr = AllocBstr(pbstrSubscriberMoniker, m_fields[SUB_SUBSCRIBER_MONIKER].bstrVal);
    ES_CATCH(hr)
    return hr;
}

// 76b880ee: not with a transient subscriber
STDMETHODIMP CEventSubscription::put_SubscriberMoniker(BSTR bstrMoniker)
{
    HRESULT hr = S_OK;
    ES_TRY
        bool fSet = (bstrMoniker != NULL && bstrMoniker[0] != 0);
        if (fSet && m_pGIT != NULL)
            return E_INVALIDARG;

        PropVariantClear(&m_fields[SUB_SUBSCRIBER_MONIKER]);
        if (fSet) {
            m_fields[SUB_SUBSCRIBER_MONIKER].vt = VT_BSTR;
            AllocBstr(&m_fields[SUB_SUBSCRIBER_MONIKER].bstrVal, bstrMoniker);
        }
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// ---- IEventSubscription3 -----------------------------------------------------------------------

// 76b8817c
STDMETHODIMP CEventSubscription::get_EventClassPartitionID(BSTR* pbstrEventClassPartitionID)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pbstrEventClassPartitionID);
        if (m_fields[SUB_EVENTCLASS_PARTITION_ID].vt == VT_EMPTY) {
            *pbstrEventClassPartitionID = NULL;
            return S_FALSE;
        }
        hr = AllocBstr(pbstrEventClassPartitionID, m_fields[SUB_EVENTCLASS_PARTITION_ID].bstrVal);
    ES_CATCH(hr)
    return hr;
}

// 76b881e0
STDMETHODIMP CEventSubscription::put_EventClassPartitionID(BSTR bstrEventClassPartitionID)
{
    HRESULT hr = S_OK;
    ES_TRY
        PropVariantClear(&m_fields[SUB_EVENTCLASS_PARTITION_ID]);
        if (bstrEventClassPartitionID != NULL && bstrEventClassPartitionID[0] != 0) {
            m_fields[SUB_EVENTCLASS_PARTITION_ID].vt = VT_BSTR;
            AllocBstr(&m_fields[SUB_EVENTCLASS_PARTITION_ID].bstrVal, bstrEventClassPartitionID);
        }
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b88246
STDMETHODIMP CEventSubscription::get_EventClassApplicationID(BSTR* pbstrEventClassApplicationID)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pbstrEventClassApplicationID);
        if (m_fields[SUB_EVENTCLASS_APPLICATION_ID].vt == VT_EMPTY) {
            *pbstrEventClassApplicationID = NULL;
            return S_FALSE;
        }
        hr = AllocBstr(pbstrEventClassApplicationID, m_fields[SUB_EVENTCLASS_APPLICATION_ID].bstrVal);
    ES_CATCH(hr)
    return hr;
}

// 76b85058 (the same function is CEventClass's put_EventClassApplicationID): cannot be set; S_OK, as
// in the binary
STDMETHODIMP CEventSubscription::put_EventClassApplicationID(BSTR bstrEventClassApplicationID)
{
    return S_OK;
}

// 76b882aa
STDMETHODIMP CEventSubscription::get_SubscriberPartitionID(BSTR* pbstrSubscriberPartitionID)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pbstrSubscriberPartitionID);
        if (m_fields[SUB_SUBSCRIBER_PARTITION_ID].vt == VT_EMPTY) {
            *pbstrSubscriberPartitionID = NULL;
            return S_FALSE;
        }
        hr = AllocBstr(pbstrSubscriberPartitionID, m_fields[SUB_SUBSCRIBER_PARTITION_ID].bstrVal);
    ES_CATCH(hr)
    return hr;
}

// 76b8830e: the key changes with it
STDMETHODIMP CEventSubscription::put_SubscriberPartitionID(BSTR bstrSubscriberPartitionID)
{
    HRESULT hr = S_OK;
    ES_TRY
        PropVariantClear(&m_fields[SUB_SUBSCRIBER_PARTITION_ID]);
        if (bstrSubscriberPartitionID != NULL && bstrSubscriberPartitionID[0] != 0) {
            m_fields[SUB_SUBSCRIBER_PARTITION_ID].vt = VT_BSTR;
            AllocBstr(&m_fields[SUB_SUBSCRIBER_PARTITION_ID].bstrVal, bstrSubscriberPartitionID);
        }
        EsMakePartitionedIDFromFields(m_fields[SUB_ID], m_fields[SUB_SUBSCRIBER_PARTITION_ID],
                                      m_fields[SUB_SUBSCRIBER_APPLICATION_ID], m_szKey);
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b883ab
STDMETHODIMP CEventSubscription::get_SubscriberApplicationID(BSTR* pbstrSubscriberApplicationID)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pbstrSubscriberApplicationID);
        if (m_fields[SUB_SUBSCRIBER_APPLICATION_ID].vt == VT_EMPTY) {
            *pbstrSubscriberApplicationID = NULL;
            return S_FALSE;
        }
        hr = AllocBstr(pbstrSubscriberApplicationID, m_fields[SUB_SUBSCRIBER_APPLICATION_ID].bstrVal);
    ES_CATCH(hr)
    return hr;
}

// 76b8840f: the key changes with it
STDMETHODIMP CEventSubscription::put_SubscriberApplicationID(BSTR bstrSubscriberApplicationID)
{
    HRESULT hr = S_OK;
    ES_TRY
        PropVariantClear(&m_fields[SUB_SUBSCRIBER_APPLICATION_ID]);
        if (bstrSubscriberApplicationID != NULL && bstrSubscriberApplicationID[0] != 0) {
            m_fields[SUB_SUBSCRIBER_APPLICATION_ID].vt = VT_BSTR;
            AllocBstr(&m_fields[SUB_SUBSCRIBER_APPLICATION_ID].bstrVal, bstrSubscriberApplicationID);
        }
        EsMakePartitionedIDFromFields(m_fields[SUB_ID], m_fields[SUB_SUBSCRIBER_PARTITION_ID],
                                      m_fields[SUB_SUBSCRIBER_APPLICATION_ID], m_szKey);
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// ---- IEventSystemPersistable -------------------------------------------------------------------

// 76b8855f: the properties of a collection as two vectors, their names (VT_VECTOR | VT_LPWSTR) and
// their values (VT_VECTOR | VT_VARIANT), cItems each, as IEventSubscriptionTier2::Initialize takes
// them. An empty collection (Reset returns S_FALSE) leaves the vectors as they are.
void CEventSubscription::PropertiesToVectors(IEventObjectCollection* pProps, long cItems,
                                             PROPVARIANT* pvarNames, PROPVARIANT* pvarValues)
{
    IEnumEventObject* pEnum = NULL;

    HRESULT hr = pProps->get_NewEnum(&pEnum);
    if (FAILED(hr))
        goto done;
    hr = pEnum->Reset();
    if (hr == S_FALSE || FAILED(hr))
        goto done;

    pvarNames->vt = VT_VECTOR | VT_LPWSTR;
    pvarNames->calpwstr.cElems = cItems;
    pvarNames->calpwstr.pElems = (LPWSTR*)g_pMalloc->Alloc(cItems * sizeof(LPWSTR));
    ES_CHECK_ALLOC(pvarNames->calpwstr.pElems, ES_CAT_TIER1);

    pvarValues->vt = VT_VECTOR | VT_VARIANT;
    pvarValues->capropvar.cElems = cItems;
    pvarValues->capropvar.pElems = (PROPVARIANT*)g_pMalloc->Alloc(cItems * sizeof(PROPVARIANT));
    ES_CHECK_ALLOC(pvarValues->capropvar.pElems, ES_CAT_TIER1);

    for (long i = 0; i < cItems; i++) {
        IUnknown* punk = NULL;
        ULONG cFetched = 1;
        hr = pEnum->Next(1, &punk, &cFetched);
        if (hr == S_FALSE || FAILED(hr))
            break;

        IEventProperty* pProp = NULL;
        hr = punk->QueryInterface(IID_IEventProperty, (void**)&pProp);
        punk->Release();
        if (FAILED(hr))
            break;

        BSTR bstrName = NULL;
        VARIANT var;
        VariantInit(&var);
        hr = pProp->get_Name(&bstrName);
        if (SUCCEEDED(hr)) {
            hr = pProp->get_Value(&var);
            if (SUCCEEDED(hr)) {
                pvarNames->calpwstr.pElems[i] = EsStrDup(bstrName);
                hr = PropVariantCopy(&pvarValues->capropvar.pElems[i], (PROPVARIANT*)&var);
            }
        }
        VariantClear(&var);
        SysFreeString(bstrName);
        pProp->Release();
        if (FAILED(hr))
            break;
    }

done:
    if (pEnum != NULL)
        pEnum->Release();
}

// 76b88789: IEventSystem::Store of a subscription. pszID is the ProgID the caller gave Store;
// fFlags1 is the caller's SetCOMCatalogBehaviour (the COM+ catalog: only configured
// subscriptions, of a partition; the old API: only those of none), fFlags2 its argument; both go to
// tier 2. The subscription needs an ID, a name, what it subscribes to (an event class, a publisher
// or an interface) and a subscriber (a class, a moniker or a transient one); a subscription that is
// not per user needs an administrator. An event class cannot be the subscriber
// (COMADMIN_E_EVENTCLASS_CANT_BE_SUBSCRIBER). The subscription of tier 2 of the key
// (IEventSystemTier2::GetSubscription) takes the fields, the properties and the subscriber.
STDMETHODIMP CEventSubscription::Load(LPCWSTR pszID, BOOL fFlags1, BOOL fFlags2,
                                      IEventSystemTier2* pTier2)
{
    HRESULT hr = S_OK;
    IUnknown* pEventClass = NULL;
    LPOLESTR pszNullGuid = NULL;

    ES_CHECK_PTR(pszID, ES_CAT_TIER1);

    if (lstrcmpW(pszID, L"EventSystem.EventSubscription") != 0)
        return E_INVALIDARG;

    if (m_fields[SUB_ID].vt == VT_EMPTY || m_fields[SUB_NAME].vt == VT_EMPTY)
        return E_INVALIDARG;
    if (m_fields[SUB_EVENTCLASS_ID].vt == VT_EMPTY && m_fields[SUB_PUBLISHER_ID].vt == VT_EMPTY &&
        m_fields[SUB_INTERFACE_ID].vt == VT_EMPTY)
        return E_INVALIDARG;
    if (m_fields[SUB_SUBSCRIBER_CLSID].vt == VT_EMPTY &&
        m_fields[SUB_SUBSCRIBER_MONIKER].vt == VT_EMPTY &&
        (m_pGIT == NULL || m_dwCookie == 0))
        return E_INVALIDARG;

    // the partition of the subscriber: the catalog's are configured, the old API's not
    GUID guidPartition = GUID_NULL;
    if (m_fields[SUB_SUBSCRIBER_PARTITION_ID].vt != VT_EMPTY) {
        hr = CLSIDFromString(m_fields[SUB_SUBSCRIBER_PARTITION_ID].bstrVal, &guidPartition);
        if (FAILED(hr))
            ES_FAIL_HR(hr, ES_CAT_TIER1);
    } else {
        guidPartition = GUID_NULL;
    }
    if (fFlags1) {
        if (guidPartition == GUID_NULL)
            return EVENT_E_CANT_MODIFY_OR_DELETE_UNCONFIGURED_OBJECT;
    } else {
        if (guidPartition != GUID_NULL)
            return EVENT_E_CANT_MODIFY_OR_DELETE_CONFIGURED_OBJECT;
    }

    // the partition of the event class: the subscriber's when not set; else the default partition,
    // none, or the subscriber's
    if (m_fields[SUB_EVENTCLASS_PARTITION_ID].vt == VT_EMPTY) {
        m_fields[SUB_EVENTCLASS_PARTITION_ID].vt = m_fields[SUB_SUBSCRIBER_PARTITION_ID].vt;
        AllocBstr(&m_fields[SUB_EVENTCLASS_PARTITION_ID].bstrVal,
                  m_fields[SUB_SUBSCRIBER_PARTITION_ID].bstrVal);
    } else {
        GUID guidEventClassPartition;
        hr = CLSIDFromString(m_fields[SUB_EVENTCLASS_PARTITION_ID].bstrVal,
                             &guidEventClassPartition);
        if (FAILED(hr))
            ES_FAIL_HR(hr, ES_CAT_TIER1);
        if (guidEventClassPartition != GUID_DefaultAppPartition &&
            guidEventClassPartition != GUID_NULL && guidEventClassPartition != guidPartition)
            return E_FAIL;
    }

    if (m_fields[SUB_EVENTCLASS_APPLICATION_ID].vt == VT_EMPTY) {
        m_fields[SUB_EVENTCLASS_APPLICATION_ID].vt = VT_BSTR;
        LPOLESTR psz = NULL;
        StringFromCLSID(GUID_NULL, &psz);
        m_fields[SUB_EVENTCLASS_APPLICATION_ID].bstrVal = SysAllocString(psz);
        CoTaskMemFree(psz);
    }
    if (m_fields[SUB_SUBSCRIBER_APPLICATION_ID].vt == VT_EMPTY) {
        m_fields[SUB_SUBSCRIBER_APPLICATION_ID].vt = VT_BSTR;
        LPOLESTR psz = NULL;
        StringFromCLSID(GUID_NULL, &psz);
        m_fields[SUB_SUBSCRIBER_APPLICATION_ID].bstrVal = SysAllocString(psz);
        CoTaskMemFree(psz);
    }

    if (!IsCallerAdministrator()) {
        if (m_fields[SUB_PER_USER].vt != VT_BOOL ||
            m_fields[SUB_PER_USER].boolVal != VARIANT_TRUE)
            return E_ACCESSDENIED;
    }

    if (m_fields[SUB_SUBSCRIBER_CLSID].vt != VT_EMPTY) {
        hr = CEventClass::GetFromTier2(pTier2, m_fields[SUB_SUBSCRIBER_CLSID].bstrVal,
                                       m_fields[SUB_SUBSCRIBER_PARTITION_ID].bstrVal,
                                       m_fields[SUB_SUBSCRIBER_APPLICATION_ID].bstrVal,
                                       &pEventClass);
        if (hr != S_OK) {
            hr = StringFromCLSID(GUID_NULL, &pszNullGuid);
            if (FAILED(hr))
                return hr;
            hr = CEventClass::GetFromTier2(pTier2, m_fields[SUB_SUBSCRIBER_CLSID].bstrVal,
                                           m_fields[SUB_SUBSCRIBER_PARTITION_ID].bstrVal,
                                           pszNullGuid, &pEventClass);
            CoTaskMemFree(pszNullGuid);
        }
        if (hr == S_OK) {
            pEventClass->Release();
            return COMADMIN_E_EVENTCLASS_CANT_BE_SUBSCRIBER;
        }
    }

    IEventSubscriptionTier2* pTier2Sub = NULL;
    hr = pTier2->GetSubscription(m_szKey, m_pGIT != NULL, &pTier2Sub);
    if (FAILED(hr))
        return hr;
    ES_CHECK_PTR(pTier2Sub, ES_CAT_TIER1);

    CoSetProxyBlanket(pTier2Sub, RPC_C_AUTHN_DEFAULT, RPC_C_AUTHZ_DEFAULT, NULL,
                      RPC_C_AUTHN_LEVEL_DEFAULT, RPC_C_IMP_LEVEL_IMPERSONATE, NULL,
                      EOAC_DYNAMIC_CLOAKING);
    if (SUCCEEDED(hr)) {
        PROPVARIANT pubNames, pubProps, subNames, subProps;
        memset(&pubNames, 0, sizeof(pubNames));
        memset(&pubProps, 0, sizeof(pubProps));
        memset(&subNames, 0, sizeof(subNames));
        memset(&subProps, 0, sizeof(subProps));
        PROPVARIANT* ppubNames = &pubNames;
        PROPVARIANT* ppubProps = &pubProps;
        PROPVARIANT* psubNames = &subNames;
        PROPVARIANT* psubProps = &subProps;

        long cItems = 0;
        m_pubProps.get_Count(&cItems);
        if (cItems == 0) {
            ppubNames = NULL;
            ppubProps = NULL;
        } else {
            PropertiesToVectors(&m_pubProps, cItems, &pubNames, &pubProps);
        }

        m_subProps.get_Count(&cItems);
        if (cItems == 0) {
            psubNames = NULL;
            psubProps = NULL;
        } else {
            PropertiesToVectors(&m_subProps, cItems, &subNames, &subProps);
        }

        IUnknown* punkSubscriber = NULL;
        if (m_pGIT != NULL) {
            hr = m_pGIT->GetInterfaceFromGlobal(m_dwCookie, IID_IUnknown, (void**)&punkSubscriber);
            if (FAILED(hr))
                ES_FAIL_HR(hr, ES_CAT_TIER2);
        }

        hr = pTier2Sub->Initialize(pTier2, m_fields, ppubNames, ppubProps, psubNames, psubProps,
                                   punkSubscriber, fFlags1, fFlags2);

        if (punkSubscriber != NULL) {
            __try {
                punkSubscriber->Release();
            } __except (EsUserExceptionFilter(GetExceptionInformation(), ES_CAT_TIER1,
                                              IID_IUnknown, L"Release", &hr)) {
            }
        }

        PropVariantClear(&pubNames);
        PropVariantClear(&pubProps);
        PropVariantClear(&subNames);
        PropVariantClear(&subProps);
    }

    pTier2Sub->Release();
    return hr;
}

// 76b884a6: IEventSystem::Remove of a subscription (the same check of the subscriber's
// partition); tier 2 takes the subscription of the key away (IEventSystemTier2::RemoveByID)
STDMETHODIMP CEventSubscription::Save(BOOL fFlags, IEventSystemTier2* pTier2)
{
    HRESULT hr;
    GUID guidPartition = GUID_NULL;

    if (m_fields[SUB_SUBSCRIBER_PARTITION_ID].vt != VT_EMPTY) {
        hr = CLSIDFromString(m_fields[SUB_SUBSCRIBER_PARTITION_ID].bstrVal, &guidPartition);
        if (FAILED(hr))
            ES_FAIL_HR(hr, ES_CAT_TIER1);
    } else {
        guidPartition = GUID_NULL;
    }

    if (fFlags) {
        if (guidPartition == GUID_NULL)
            return EVENT_E_CANT_MODIFY_OR_DELETE_UNCONFIGURED_OBJECT;
    } else {
        if (guidPartition != GUID_NULL)
            return EVENT_E_CANT_MODIFY_OR_DELETE_CONFIGURED_OBJECT;
    }

    return pTier2->RemoveByID(ES_OBJECT_SUBSCRIPTION, m_szKey, fFlags);
}

// 76b88544: the key
STDMETHODIMP CEventSubscription::GetID(BSTR* pbstrID)
{
    *pbstrID = SysAllocString(m_szKey);
    return S_OK;
}
