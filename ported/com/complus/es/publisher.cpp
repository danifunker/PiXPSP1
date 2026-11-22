//
// publisher.cpp: the publisher object of tier 1 of COM+ Events, CEventPublisher
// (tier1\publisher.cpp of the original tree; es.dll of XP SP1 76b8671c-76b86bc6). See publisher.h.
//
// Reconstructed from the x86 es.dll of the SP1 CD; no tree has the source.
//

#include "es.h"
#include "utilities.h"
#include "publisher.h"

// 76b86b6d
CEventPublisher::CEventPublisher()
{
    m_cRef = 0;
    m_pTypeInfo = NULL;
    InterlockedIncrement(&g_cObjects);
}

// 76b8671c
CEventPublisher::~CEventPublisher()
{
    if (m_pTypeInfo != NULL)
        m_pTypeInfo->Release();
    ES_ASSERT(m_cRef == 0, ES_CAT_TIER1);
    InterlockedDecrement(&g_cObjects);
}

// 76b86b94
HRESULT CEventPublisher::CreateInstance(REFIID riid, void** ppv)
{
    CEventPublisher* p = new CEventPublisher;
    if (p == NULL)
        return E_OUTOFMEMORY;
    return p->QueryInterface(riid, ppv);
}

// 76b8675f
STDMETHODIMP CEventPublisher::QueryInterface(REFIID riid, void** ppv)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(ppv);

        IUnknown* unk;
        if (riid == IID_IUnknown || riid == IID_IEventPublisher || riid == IID_IDispatch)
            unk = static_cast<IEventPublisher*>(this);
        else if (riid == IID_IEventSystemPersistable)
            unk = static_cast<IEventSystemPersistable*>(this);
        else
            return E_NOINTERFACE;

        ES_ASSERT(unk != 0, ES_CAT_TIER1);
        unk->AddRef();
        *ppv = unk;
    ES_CATCH(hr)
    return hr;
}

// 76b8681f (the linker folded it with the AddRef of CEventObjectCollection and others: an object
// whose count is at +8)
STDMETHODIMP_(ULONG) CEventPublisher::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

// 76b86b09
STDMETHODIMP_(ULONG) CEventPublisher::Release()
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

// 76b8684c
STDMETHODIMP CEventPublisher::GetTypeInfoCount(UINT* pctinfo)
{
    HRESULT hr = S_OK;
    ES_TRY
        if (pctinfo == NULL)
            return E_INVALIDARG;
        *pctinfo = 1;
    ES_CATCH(hr)
    return hr;
}

// 76b86899
STDMETHODIMP CEventPublisher::GetTypeInfo(UINT iTInfo, LCID lcid, ITypeInfo** ppTInfo)
{
    HRESULT hr = S_OK;
    ES_TRY
        if (ppTInfo == NULL)
            return E_INVALIDARG;
        *ppTInfo = NULL;
        if (iTInfo != 0)
            return DISP_E_BADINDEX;
        if (m_pTypeInfo == NULL) {
            hr = EsGetTypeInfoOfGuid(IID_IEventPublisher, &m_pTypeInfo);
            if (FAILED(hr))
                return hr;
        }
        *ppTInfo = m_pTypeInfo;
        m_pTypeInfo->AddRef();
    ES_CATCH(hr)
    return hr;
}

// 76b86918
STDMETHODIMP CEventPublisher::GetIDsOfNames(REFIID riid, LPOLESTR* rgszNames, UINT cNames,
                                            LCID lcid, DISPID* rgDispId)
{
    HRESULT hr = S_OK;

    if (riid != IID_NULL)
        return DISP_E_UNKNOWNINTERFACE;

    ES_TRY
        if (m_pTypeInfo == NULL) {
            hr = EsGetTypeInfoOfGuid(IID_IEventPublisher, &m_pTypeInfo);
            if (FAILED(hr))
                return hr;
        }
        hr = m_pTypeInfo->GetIDsOfNames(rgszNames, cNames, rgDispId);
    ES_CATCH(hr)
    return hr;
}

// 76b8699b
STDMETHODIMP CEventPublisher::Invoke(DISPID dispIdMember, REFIID riid, LCID lcid, WORD wFlags,
                                     DISPPARAMS* pDispParams, VARIANT* pVarResult,
                                     EXCEPINFO* pExcepInfo, UINT* puArgErr)
{
    HRESULT hr = S_OK;

    if (riid != IID_NULL)
        return DISP_E_UNKNOWNINTERFACE;

    ES_TRY
        if (m_pTypeInfo == NULL) {
            hr = EsGetTypeInfoOfGuid(IID_IEventPublisher, &m_pTypeInfo);
            if (FAILED(hr))
                return hr;
        }
        hr = m_pTypeInfo->Invoke(static_cast<IEventPublisher*>(this), dispIdMember, wFlags,
                                 pDispParams, pVarResult, pExcepInfo, puArgErr);
    ES_CATCH(hr)
    return hr;
}

// ---- IEventPublisher: no publishers; S_FALSE, as in the binary ---------------------------------

// 76b86a28 (one function in the binary for the getters below that say 76b86a28)
STDMETHODIMP CEventPublisher::get_PublisherID(BSTR* pbstrPublisherID)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pbstrPublisherID);
        hr = S_FALSE;
    ES_CATCH(hr)
    return hr;
}

// 76b86af3 (one function in the binary for the methods below that say 76b86af3)
STDMETHODIMP CEventPublisher::put_PublisherID(BSTR bstrPublisherID)
{
    return S_FALSE;
}

// 76b86a28
STDMETHODIMP CEventPublisher::get_PublisherName(BSTR* pbstrPublisherName)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pbstrPublisherName);
        hr = S_FALSE;
    ES_CATCH(hr)
    return hr;
}

// 76b86af3
STDMETHODIMP CEventPublisher::put_PublisherName(BSTR bstrPublisherName)
{
    return S_FALSE;
}

// 76b86a28
STDMETHODIMP CEventPublisher::get_PublisherType(BSTR* pbstrPublisherType)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pbstrPublisherType);
        hr = S_FALSE;
    ES_CATCH(hr)
    return hr;
}

// 76b86af3
STDMETHODIMP CEventPublisher::put_PublisherType(BSTR bstrPublisherType)
{
    return S_FALSE;
}

// 76b86a6c (one function in the binary for get_OwnerSID and get_Description)
STDMETHODIMP CEventPublisher::get_OwnerSID(BSTR* pbstrOwnerSID)
{
    HRESULT hr;
    ES_TRY
        InitOutParam(pbstrOwnerSID);
        hr = S_FALSE;
    ES_CATCH(hr)
    return hr;
}

// 76b86af3
STDMETHODIMP CEventPublisher::put_OwnerSID(BSTR bstrOwnerSID)
{
    return S_FALSE;
}

// 76b86a6c
STDMETHODIMP CEventPublisher::get_Description(BSTR* pbstrDescription)
{
    HRESULT hr;
    ES_TRY
        InitOutParam(pbstrDescription);
        hr = S_FALSE;
    ES_CATCH(hr)
    return hr;
}

// 76b86af3
STDMETHODIMP CEventPublisher::put_Description(BSTR bstrDescription)
{
    return S_FALSE;
}

// 76b86aac
STDMETHODIMP CEventPublisher::GetDefaultProperty(BSTR bstrPropertyName, VARIANT* propertyValue)
{
    HRESULT hr;
    ES_TRY
        VariantClear(propertyValue);
        hr = S_FALSE;
    ES_CATCH(hr)
    return hr;
}

// 76b86aed (the same function is Save's)
STDMETHODIMP CEventPublisher::PutDefaultProperty(BSTR bstrPropertyName, VARIANT* propertyValue)
{
    return S_FALSE;
}

// 76b86af3
STDMETHODIMP CEventPublisher::RemoveDefaultProperty(BSTR bstrPropertyName)
{
    return S_FALSE;
}

// 76b86a28
STDMETHODIMP CEventPublisher::GetDefaultPropertyCollection(IEventObjectCollection** collection)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(collection);
        hr = S_FALSE;
    ES_CATCH(hr)
    return hr;
}

// ---- IEventSystemPersistable: S_FALSE / E_NOTIMPL, as in the binary ---------------------------

// 76b86af9
STDMETHODIMP CEventPublisher::Load(LPCWSTR pszID, BOOL fFlags1, BOOL fFlags2,
                                   IEventSystemTier2* pTier2)
{
    return S_FALSE;
}

// 76b86aed
STDMETHODIMP CEventPublisher::Save(BOOL fFlags, IEventSystemTier2* pTier2)
{
    return S_FALSE;
}

// 76b94234 (the linker folded it with other functions that return E_NOTIMPL)
STDMETHODIMP CEventPublisher::GetID(BSTR* pbstrID)
{
    return E_NOTIMPL;
}
