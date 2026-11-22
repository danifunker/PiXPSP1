//
// enum.cpp: the collections of tier 1 of COM+ Events (tier1\enum.cpp of the original tree; es.dll of
// XP SP1 76b82a0b-76b8422a): CEventObjectCollection and its enumerator CEnumEventObjects. See enum.h.
//
// Reconstructed from the x86 es.dll of the SP1 CD; no tree has the source.
//

#include "es.h"
#include <malloc.h>             // _alloca
#include "utilities.h"
#include "enum.h"
#include "eventclass.h"
#include "subscription.h"
#include "properties.h"

// 76b9f070
const ES_COLLECTION_TYPE g_rgCollectionTypes[2] =
{
    { CEventClass::CreateFromTier2, CEventClass::CreateFromTier2Checked,
      &IID_IEventClass, &IID_IEventClassTier2 },
    { CEventSubscription::CreateFromTier2, CEventSubscription::CreateFromTier2Checked,
      &IID_IEventSubscription, &IID_IEventSubscriptionTier2 },
};

// ================================================================================================
// CEventObjectCollection
// ================================================================================================

// 76b83bfa
CEventObjectCollection::CEventObjectCollection(ES_OBJECT_TYPE type, LPCWSTR pszCriteria,
                                               int* piErrorIndex, IEventSystemTier2* pTier2,
                                               BYTE fLive, BYTE fAllUsers, BOOL fConfigured,
                                               BOOL fCheckConfigured, HRESULT* phr)
    : m_cRef(0), m_type(type), m_pTypeInfo(NULL), m_fLive(fLive), m_pszCriteria(NULL),
      m_pTier2(NULL), m_map(17), m_cItems(0), m_sem(500), m_fConfigured(fConfigured),
      m_fCheckConfigured(fCheckConfigured)
{
    InterlockedIncrement(&g_cObjects);

    ES_CHECK_PTR(pTier2, ES_CAT_TIER1);

    IEnumUnknown* pEnum = NULL;
    *phr = pTier2->Query(type, pszCriteria, fAllUsers, piErrorIndex, &pEnum);
    if (FAILED(*phr))
        return;

    CoSetProxyBlanket(pEnum, RPC_C_AUTHN_DEFAULT, RPC_C_AUTHZ_DEFAULT, NULL,
                      RPC_C_AUTHN_LEVEL_DEFAULT, RPC_C_IMP_LEVEL_IMPERSONATE, NULL, EOAC_NONE);

    for (;;) {
        IUnknown* punkTier2 = NULL;
        BOOL fDone = FALSE;
        __try {
            ULONG cFetched = 0;
            *phr = pEnum->Next(1, &punkTier2, &cFetched);
            if (*phr != S_OK || cFetched == 0) {
                if (SUCCEEDED(*phr))
                    *phr = S_OK;
                fDone = TRUE;
                __leave;
            }

            // The error of an object that cannot be made goes to *phr, which the Next of the next
            // turn overwrites: the binary skips that object.
            IUnknown* punk = NULL;
            LPCWSTR pszKey = NULL;
            if (m_fCheckConfigured == FALSE)
                *phr = g_rgCollectionTypes[type].pfnCreate(pTier2, punkTier2, &pszKey, &punk);
            else
                *phr = g_rgCollectionTypes[type].pfnCreateChecked(pTier2, punkTier2, &pszKey,
                                                                  m_fConfigured, &punk);
            if (FAILED(*phr)) {
                if (punk != NULL)
                    punk->Release();
                if (*phr == EVENT_E_CANT_MODIFY_OR_DELETE_UNCONFIGURED_OBJECT ||
                    *phr == EVENT_E_CANT_MODIFY_OR_DELETE_CONFIGURED_OBJECT)
                    *phr = S_OK;
            } else {
                ES_CHECK_PTR(pszKey, ES_CAT_TIER1);
                *phr = AddItem(pszKey, punk);
            }
        } __finally {
            if (punkTier2 != NULL)
                punkTier2->Release();
        }
        if (fDone)
            break;
    }

    if (m_fLive) {
        m_pszCriteria = EsStrDup(pszCriteria);
        m_pTier2 = pTier2;
        pTier2->AddRef();
    }

    pEnum->Release();
}

// 76b83df1
CEventObjectCollection::~CEventObjectCollection()
{
    if (m_pTypeInfo != NULL)
        m_pTypeInfo->Release();

    EnumMap<LPCWSTR, IUnknown*, HashWSTR> e(m_map);

    m_sem.Lock();
    __try {
        while (e.next()) {
            LPCWSTR pszKey;
            IUnknown* punk;
            e.get(&pszKey, &punk);
            ES_CHECK_PTR(punk, ES_CAT_TIER1);
            m_map.remove(pszKey);
            punk->Release();
            CoTaskMemFree((LPVOID)pszKey);
            m_cItems--;
        }
    } __finally {
        m_sem.Unlock();
    }

    if (m_fLive) {
        if (m_pszCriteria != NULL)
            CoTaskMemFree(m_pszCriteria);
        if (m_pTier2 != NULL)
            m_pTier2->Release();
    }

    InterlockedDecrement(&g_cObjects);
}

// 76b83f9f
HRESULT CEventObjectCollection::CreateChecked(ES_OBJECT_TYPE type, LPCWSTR pszCriteria,
                                              int* piErrorIndex, IEventSystemTier2* pTier2,
                                              BYTE fLive, BYTE fAllUsers, BOOL fConfigured,
                                              CEventObjectCollection** ppColl)
{
    ES_CHECK_PTR(ppColl, ES_CAT_TIER1);

    HRESULT hr = E_OUTOFMEMORY;
    *ppColl = new CEventObjectCollection(type, pszCriteria, piErrorIndex, pTier2, fLive,
                                         fAllUsers, fConfigured, TRUE, &hr);
    ES_CHECK_ALLOC(*ppColl, ES_CAT_TIER1);

    if (SUCCEEDED(hr)) {
        (*ppColl)->AddRef();
    } else {
        delete *ppColl;
        *ppColl = NULL;
    }
    return hr;
}

// 76b8412c
HRESULT CEventObjectCollection::Create(ES_OBJECT_TYPE type, LPCWSTR pszCriteria,
                                       int* piErrorIndex, IEventSystemTier2* pTier2,
                                       BYTE fLive, BYTE fAllUsers,
                                       CEventObjectCollection** ppColl)
{
    ES_CHECK_PTR(ppColl, ES_CAT_TIER1);

    HRESULT hr = E_OUTOFMEMORY;
    *ppColl = new CEventObjectCollection(type, pszCriteria, piErrorIndex, pTier2, fLive,
                                         fAllUsers, FALSE, FALSE, &hr);
    ES_CHECK_ALLOC(*ppColl, ES_CAT_TIER1);

    if (SUCCEEDED(hr)) {
        (*ppColl)->AddRef();
    } else {
        delete *ppColl;
        *ppColl = NULL;
    }
    return hr;
}

// 76b82b1d
STDMETHODIMP CEventObjectCollection::QueryInterface(REFIID riid, void** ppv)
{
    if (ppv == NULL)
        return E_POINTER;

    if (riid == IID_IEventObjectCollection || riid == IID_IUnknown || riid == IID_IDispatch) {
        *ppv = static_cast<IEventObjectCollection*>(this);
    } else if (riid == IID_ICollectionNotify) {
        *ppv = static_cast<ICollectionNotify*>(this);
    } else {
        *ppv = NULL;
        return E_NOINTERFACE;
    }
    ((IUnknown*)*ppv)->AddRef();
    return S_OK;
}

// 76b8681f (the linker folded it with the AddRef of CEventPublisher and others: an object whose
// count is at +8)
STDMETHODIMP_(ULONG) CEventObjectCollection::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

// 76b8403c
STDMETHODIMP_(ULONG) CEventObjectCollection::Release()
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

// 76b82ba4
STDMETHODIMP CEventObjectCollection::GetTypeInfoCount(UINT* pctinfo)
{
    if (pctinfo == NULL)
        return E_POINTER;

    HRESULT hr = S_OK;
    ES_TRY
        *pctinfo = 1;
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b82bed
STDMETHODIMP CEventObjectCollection::GetTypeInfo(UINT iTInfo, LCID lcid, ITypeInfo** ppTInfo)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(ppTInfo);
        if (iTInfo != 0)
            return DISP_E_BADINDEX;
        if (m_pTypeInfo == NULL) {
            hr = EsGetTypeInfoOfGuid(IID_IEventObjectCollection, &m_pTypeInfo);
            if (FAILED(hr))
                return hr;
        }
        *ppTInfo = m_pTypeInfo;
        m_pTypeInfo->AddRef();
    ES_CATCH(hr)
    return hr;
}

// 76b82c65
STDMETHODIMP CEventObjectCollection::GetIDsOfNames(REFIID riid, LPOLESTR* rgszNames, UINT cNames,
                                                   LCID lcid, DISPID* rgDispId)
{
    HRESULT hr = S_OK;

    if (riid != IID_NULL)
        return DISP_E_UNKNOWNINTERFACE;

    ES_TRY
        if (m_pTypeInfo == NULL) {
            hr = EsGetTypeInfoOfGuid(IID_IEventObjectCollection, &m_pTypeInfo);
            if (FAILED(hr))
                return hr;
        }
        hr = m_pTypeInfo->GetIDsOfNames(rgszNames, cNames, rgDispId);
    ES_CATCH(hr)
    return hr;
}

// 76b82ce8
STDMETHODIMP CEventObjectCollection::Invoke(DISPID dispIdMember, REFIID riid, LCID lcid,
                                            WORD wFlags, DISPPARAMS* pDispParams,
                                            VARIANT* pVarResult, EXCEPINFO* pExcepInfo,
                                            UINT* puArgErr)
{
    HRESULT hr = S_OK;

    if (riid != IID_NULL)
        return DISP_E_UNKNOWNINTERFACE;

    ES_TRY
        if (m_pTypeInfo == NULL) {
            hr = EsGetTypeInfoOfGuid(IID_IEventObjectCollection, &m_pTypeInfo);
            if (FAILED(hr))
                return hr;
        }
        hr = m_pTypeInfo->Invoke(static_cast<IEventObjectCollection*>(this), dispIdMember, wFlags,
                                 pDispParams, pVarResult, pExcepInfo, puArgErr);
    ES_CATCH(hr)
    return hr;
}

// 76b82d75
STDMETHODIMP CEventObjectCollection::get__NewEnum(IUnknown** ppUnkEnum)
{
    HRESULT hr;
    ES_TRY
        InitOutParam(ppUnkEnum);

        IEnumEventObject* pEnum = NULL;
        hr = get_NewEnum(&pEnum);
        if (SUCCEEDED(hr)) {
            CVariantEnumerator* p = new CVariantEnumerator(pEnum, &hr);
            *ppUnkEnum = p;
            if (p == NULL)
                return E_OUTOFMEMORY;
            if (FAILED(hr))
                // the binary frees it without its destructor and leaves *ppUnkEnum set
                CoTaskMemFree(p);
            else
                p->AddRef();
            // The binary does not release pEnum (CVariantEnumerator takes its own reference): one
            // reference of the enumerator leaks per call; kept.
        } else {
            *ppUnkEnum = NULL;
        }
    ES_CATCH(hr)
    return hr;
}

// 76b83545
STDMETHODIMP CEventObjectCollection::get_Item(BSTR objectID, VARIANT* pItem)
{
    if (objectID == NULL || pItem == NULL)
        return E_INVALIDARG;

    HRESULT hr;
    ES_TRY
        CLock lock(&m_sem);

        VariantInit(pItem);
        IUnknown** ppunk = (IUnknown**)&pItem->pdispVal;
        hr = m_map.map(objectID, ppunk) ? S_OK : S_FALSE;
        if (hr == S_OK) {
            // the objects are IEventClass / IEventSubscription, dual interfaces
            pItem->vt = VT_DISPATCH;
            pItem->pdispVal->AddRef();
        }
    ES_CATCH(hr)
    return hr;
}

// 76b831c3
STDMETHODIMP CEventObjectCollection::get_NewEnum(IEnumEventObject** ppEnum)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(ppEnum);

        CEnumEventObjects* p = new CEnumEventObjects(this, &hr);
        *ppEnum = p;
        if (FAILED(hr))
            return hr;
        if (p == NULL)
            return E_OUTOFMEMORY;
        p->AddRef();
    ES_CATCH(hr)
    return hr;
}

// 76b82e13
STDMETHODIMP CEventObjectCollection::get_Count(long* pCount)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pCount);
        CLock lock(&m_sem);
        *pCount = m_cItems;
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b835e8
STDMETHODIMP CEventObjectCollection::Add(VARIANT* item, BSTR objectID)
{
    if (item == NULL || objectID == NULL || item->vt != (VT_BYREF | VT_DISPATCH) ||
        item->ppdispVal == NULL)
        return E_INVALIDARG;

    HRESULT hr = S_OK;
    ES_TRY
        IUnknown* punk = NULL;
        hr = (*item->ppdispVal)->QueryInterface(*g_rgCollectionTypes[m_type].piidPublic,
                                                 (void**)&punk);
        if (FAILED(hr)) {
            if (hr == E_NOINTERFACE)
                hr = E_INVALIDARG;
            return hr;
        }
        hr = AddItem(objectID, punk);
    ES_CATCH(hr)
    return hr;
}

// 76b83684
STDMETHODIMP CEventObjectCollection::Remove(BSTR objectID)
{
    if (objectID == NULL)
        return E_INVALIDARG;
    return RemoveItem(objectID);
}

// 76b8333e: the map keeps its own copy of the key. When the key is there already the map takes the
// new copy and value, and the binary loses the old ones (it neither frees nor releases them).
HRESULT CEventObjectCollection::AddItem(LPCWSTR pszID, IUnknown* punk)
{
    HRESULT hr = S_OK;
    ES_TRY
        CLock lock(&m_sem);

        int cch = lstrlenW(pszID) + 1;
        LPWSTR pszCopy = (LPWSTR)CoTaskMemAlloc(cch * sizeof(WCHAR));
        if (pszCopy == NULL)
            return E_OUTOFMEMORY;
        memcpy(pszCopy, pszID, cch * sizeof(WCHAR));

        LPCWSTR pszKey = pszCopy;
        hr = m_map.add(pszKey, punk);
        if (FAILED(hr)) {
            CoTaskMemFree(pszCopy);
            return hr;
        }
        m_cItems++;
    ES_CATCH(hr)
    return hr;
}

// 76b83427
HRESULT CEventObjectCollection::RemoveItem(LPCWSTR pszID)
{
    HRESULT hr = S_OK;
    ES_TRY
        int cch = lstrlenW(pszID) + 1;
        LPWSTR pszCopy = (LPWSTR)_alloca(cch * sizeof(WCHAR));
        if (pszCopy == NULL)
            return E_OUTOFMEMORY;
        memcpy(pszCopy, pszID, cch * sizeof(WCHAR));
        LPCWSTR pszLookup = pszCopy;

        LPCWSTR pszKey = NULL;
        CLock lock(&m_sem);

        hr = m_map.contains(pszLookup, &pszKey) ? S_OK : S_FALSE;
        if (hr == S_OK) {
            IUnknown* punk = NULL;
            m_map.map(pszLookup, &punk);
            ES_CHECK_PTR(punk, ES_CAT_TIER1);
            m_map.remove(pszLookup);
            punk->Release();
            CoTaskMemFree((LPVOID)pszKey);
            m_cItems--;
        }
    ES_CATCH(hr)
    return hr;
}

// 76b836a2: tier 2 added an object; it goes in the collection when it matches the query.
// (IEventSystemTier2::Remove, by its name in estier2.idl, is the test whether the object of an ID
// matches a query: S_OK when it does.)
STDMETHODIMP CEventObjectCollection::ItemAdded(LPCWSTR pszItemID)
{
    if (pszItemID == NULL)
        return E_INVALIDARG;

    int iErrorIndex = 0;
    HRESULT hr = m_pTier2->Remove(m_type, pszItemID, m_pszCriteria, &iErrorIndex);
    if (hr != S_OK)
        return hr;

    // (IEventSystemTier2::CreateObject: the object of tier 2 of a key)
    IUnknown* punkTier2 = NULL;
    hr = m_pTier2->CreateObject(m_type, pszItemID, *g_rgCollectionTypes[m_type].piidTier2,
                                &punkTier2);
    if (FAILED(hr))
        return hr;

    LPCWSTR pszKey = NULL;
    IUnknown* punk = NULL;
    if (m_fCheckConfigured == FALSE)
        hr = g_rgCollectionTypes[m_type].pfnCreate(m_pTier2, punkTier2, &pszKey, &punk);
    else
        hr = g_rgCollectionTypes[m_type].pfnCreateChecked(m_pTier2, punkTier2, &pszKey,
                                                          m_fConfigured, &punk);
    punkTier2->Release();

    if (SUCCEEDED(hr))
        hr = AddItem(pszItemID, punk);
    else if (hr == EVENT_E_CANT_MODIFY_OR_DELETE_UNCONFIGURED_OBJECT ||
             hr == EVENT_E_CANT_MODIFY_OR_DELETE_CONFIGURED_OBJECT)
        hr = S_OK;
    return hr;
}

// 76b8377d: what this does is the change of an object: when it matches the query, its object is
// taken out of the collection and made again (the method of the slot ICollectionNotify's
// ItemRemoved has in estier2.idl; the removal is the next one, ItemChanged).
STDMETHODIMP CEventObjectCollection::ItemRemoved(LPCWSTR pszItemID)
{
    if (pszItemID == NULL)
        return E_INVALIDARG;

    int iErrorIndex = 0;
    HRESULT hr = m_pTier2->Remove(m_type, pszItemID, m_pszCriteria, &iErrorIndex);
    if (hr != S_OK)
        return hr;

    m_sem.Lock();
    __try {
        hr = RemoveItem(pszItemID);
        if (hr == S_OK || hr == S_FALSE) {
            IUnknown* punkTier2 = NULL;
            hr = m_pTier2->CreateObject(m_type, pszItemID,
                                        *g_rgCollectionTypes[m_type].piidTier2, &punkTier2);
            if (SUCCEEDED(hr)) {
                LPCWSTR pszKey = NULL;
                IUnknown* punk = NULL;
                if (m_fCheckConfigured == FALSE)
                    hr = g_rgCollectionTypes[m_type].pfnCreate(m_pTier2, punkTier2, &pszKey,
                                                               &punk);
                else
                    hr = g_rgCollectionTypes[m_type].pfnCreateChecked(m_pTier2, punkTier2,
                                                                      &pszKey, m_fConfigured,
                                                                      &punk);
                punkTier2->Release();

                if (SUCCEEDED(hr))
                    hr = AddItem(pszItemID, punk);
                else if (hr == EVENT_E_CANT_MODIFY_OR_DELETE_UNCONFIGURED_OBJECT ||
                         hr == EVENT_E_CANT_MODIFY_OR_DELETE_CONFIGURED_OBJECT)
                    hr = S_OK;
            }
        }
    } __finally {
        m_sem.Unlock();
    }
    return hr;
}

// 76b838a2: what this does is the removal of an object from the collection (see ItemRemoved)
STDMETHODIMP CEventObjectCollection::ItemChanged(LPCWSTR pszItemID)
{
    if (pszItemID == NULL)
        return E_INVALIDARG;

    int iErrorIndex = 0;
    HRESULT hr = m_pTier2->Remove(m_type, pszItemID, m_pszCriteria, &iErrorIndex);
    if (hr == S_OK)
        hr = RemoveItem(pszItemID);
    return hr;
}

// 76b83efd
IUnknown* CEventObjectCollection::FirstItem()
{
    IUnknown* punk = NULL;
    EnumMap<LPCWSTR, IUnknown*, HashWSTR> e(m_map);

    m_sem.Lock();
    __try {
        if (e.next()) {
            LPCWSTR pszKey;
            e.get(&pszKey, &punk);
        }
    } __finally {
        m_sem.Unlock();
    }

    if (punk != NULL)
        punk->AddRef();
    return punk;
}

// ================================================================================================
// CEnumEventObjects
// ================================================================================================

// 76b830f2
CEnumEventObjects::CEnumEventObjects(CEventObjectCollection* pColl, HRESULT* phr)
    : m_cRef(0), m_pColl(pColl), m_pEnum(NULL)
{
    if (pColl == NULL) {
        *phr = E_OUTOFMEMORY;
        return;
    }
    pColl->AddRef();

    m_pColl->m_sem.Lock();
    __try {
        if (m_pColl->m_map.count() == 0) {
            m_pEnum = NULL;
            *phr = S_FALSE;
        } else {
            m_pEnum = new EnumMap<LPCWSTR, IUnknown*, HashWSTR>(m_pColl->m_map);
            *phr = (m_pEnum != NULL) ? S_OK : E_OUTOFMEMORY;
        }
    } __finally {
        m_pColl->m_sem.Unlock();
    }
}

// 76b840a0
CEnumEventObjects::~CEnumEventObjects()
{
    if (m_pEnum != NULL) {
        m_pColl->m_sem.Lock();
        __try {
            delete m_pEnum;
            m_pEnum = NULL;
        } __finally {
            m_pColl->m_sem.Unlock();
        }
    }
    if (m_pColl != NULL)
        m_pColl->Release();
}

// 76b82aa5
STDMETHODIMP CEnumEventObjects::QueryInterface(REFIID riid, void** ppv)
{
    if (ppv == NULL)
        return E_POINTER;
    *ppv = NULL;

    if (riid == IID_IEnumEventObject || riid == IID_IUnknown || riid == IID_IDispatch) {
        AddRef();
        *ppv = static_cast<IEnumEventObject*>(this);
        return S_OK;
    }
    *ppv = NULL;
    return E_NOINTERFACE;
}

// 76b8985c (folded with the other AddRefs of a count at +4)
STDMETHODIMP_(ULONG) CEnumEventObjects::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

// 76b841c8
STDMETHODIMP_(ULONG) CEnumEventObjects::Release()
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

// 76b82b09 (folded with CEnumEventProperties::Clone): a new enumerator of the collection
STDMETHODIMP CEnumEventObjects::Clone(IEnumEventObject** ppInterface)
{
    return m_pColl->get_NewEnum(ppInterface);
}

// 76b8398f: the next object (not AddRef'd), NULL at the end (the enumerator of the map goes then)
IUnknown* CEnumEventObjects::NextItem()
{
    if (m_pEnum == NULL)
        return NULL;

    if (m_pEnum->next()) {
        LPCWSTR pszKey;
        IUnknown* punk;
        m_pEnum->get(&pszKey, &punk);
        return punk;
    }

    delete m_pEnum;
    m_pEnum = NULL;
    return NULL;
}

// 76b839c3
STDMETHODIMP CEnumEventObjects::Next(ULONG cReqElem, IUnknown** ppInterface, ULONG* cRetElem)
{
    HRESULT hr = S_OK;

    if (cReqElem == 0)
        return S_FALSE;

    ES_TRY
        InitOutParam(ppInterface);
        InitOutParam(cRetElem);

        CLock lock(&m_pColl->m_sem);

        ULONG i;
        for (i = 0; i < cReqElem; i++) {
            IUnknown* punk;
            if (m_pEnum == NULL || (punk = NextItem()) == NULL) {
                hr = S_FALSE;
                break;
            }
            punk->AddRef();
            ppInterface[i] = punk;
        }
        for (ULONG j = i; j < cReqElem; j++)
            ppInterface[j] = NULL;
        *cRetElem = i;
    ES_CATCH(hr)
    return hr;
}

// 76b83a8d
STDMETHODIMP CEnumEventObjects::Reset()
{
    HRESULT hr = S_OK;
    ES_TRY
        CLock lock(&m_pColl->m_sem);

        if (m_pColl->m_map.count() == 0) {
            if (m_pEnum != NULL) {
                delete m_pEnum;
                m_pEnum = NULL;
            }
            hr = S_FALSE;
        } else if (m_pEnum != NULL) {
            m_pEnum->reset();
        } else {
            m_pEnum = new EnumMap<LPCWSTR, IUnknown*, HashWSTR>(m_pColl->m_map);
            if (m_pEnum == NULL)
                return E_OUTOFMEMORY;
        }
    ES_CATCH(hr)
    return hr;
}

// 76b83b79
STDMETHODIMP CEnumEventObjects::Skip(ULONG cSkipElem)
{
    HRESULT hr = S_OK;

    if (m_pEnum == NULL)
        return S_FALSE;

    ES_TRY
        CLock lock(&m_pColl->m_sem);

        while (cSkipElem != 0) {
            NextItem();
            if (m_pEnum == NULL)
                break;
            cSkipElem--;
        }
        hr = (cSkipElem != 0) ? S_FALSE : S_OK;
    ES_CATCH(hr)
    return hr;
}
