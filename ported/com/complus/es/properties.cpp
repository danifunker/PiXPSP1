//
// properties.cpp: the property objects of COM+ Events (shared\properties.cpp of the original tree;
// es.dll of XP SP1 76b8de1d-76b8f32e): CEventProperty, CVariantEnumerator, CEventPropertyCollection,
// CEnumEventProperties, and the CMap specializations their map uses. See properties.h.
//
// Reconstructed from the x86 es.dll of the SP1 CD; no tree has the source.
//

#include "es.h"
#include <malloc.h>             // _alloca
#include "utilities.h"
#include "properties.h"

// ---- the map of the property collection: CMap<CString, LPCWSTR, VARIANT, VARIANT&> ------------

// 76b8de1d: operator==(const CString&, LPCWSTR) as es.dll has it out of line (lstrcmpW; the inline
// operator== of mfscstring.h compares with wcscmp)
static BOOL CStringEqualsString(const CString& s1, LPCWSTR s2)
{
    return lstrcmpW(s1, s2) == 0;
}

// 76b8e830
template<> BOOL CompareElements<CString, LPCWSTR>(const CString* pElement1,
                                                  const LPCWSTR* pElement2)
{
    return (BYTE)CStringEqualsString(*pElement1, *pElement2);
}

// 76b8e649
template<> void ConstructElements<VARIANT>(VARIANT* pElements, INT_PTR nCount)
{
    for (; nCount > 0; nCount--, pElements++)
        VariantInit(pElements);
}

// 76b8e669
template<> void DestructElements<VARIANT>(VARIANT* pElements, INT_PTR nCount)
{
    for (; nCount > 0; nCount--, pElements++)
        VariantClear(pElements);
}

// ================================================================================================
// CEventProperty
// ================================================================================================

// 76b8ef36
CEventProperty::CEventProperty(LPCWSTR pszName, VARIANT* pvarValue)
{
    m_cRef = 0;
    m_pTypeInfo = NULL;
    m_bstrName = NULL;
    if (pszName != NULL) {
        m_bstrName = SysAllocString(pszName);
        ES_CHECK_ALLOC(m_bstrName, ES_CAT_TIER1);
    }
    VariantInit(&m_varValue);
    VariantCopy(&m_varValue, pvarValue);
}

// 76b8e18f
CEventProperty::~CEventProperty()
{
    VariantClear(&m_varValue);
    if (m_bstrName != NULL)
        SysFreeString(m_bstrName);
    if (m_pTypeInfo != NULL)
        m_pTypeInfo->Release();
}

// 76b8e1bf
STDMETHODIMP CEventProperty::QueryInterface(REFIID riid, void** ppv)
{
    if (ppv == NULL)
        return E_POINTER;

    if (riid == IID_IEventProperty || riid == IID_IUnknown || riid == IID_IDispatch) {
        AddRef();
        *ppv = static_cast<IEventProperty*>(this);
        return S_OK;
    }
    *ppv = NULL;
    return E_NOINTERFACE;
}

// 76b8985c (folded with the other AddRefs of a count at +4)
STDMETHODIMP_(ULONG) CEventProperty::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

// 76b8ea90
STDMETHODIMP_(ULONG) CEventProperty::Release()
{
    if (InterlockedDecrement(&m_cRef) == 0) {
        delete this;
        return 0;
    }
    return m_cRef;
}

// 76b8e223
STDMETHODIMP CEventProperty::GetTypeInfoCount(UINT* pctinfo)
{
    if (pctinfo == NULL)
        return E_POINTER;
    *pctinfo = 1;
    return S_OK;
}

// 76b8e23d
STDMETHODIMP CEventProperty::GetTypeInfo(UINT iTInfo, LCID lcid, ITypeInfo** ppTInfo)
{
    HRESULT hr = S_OK;

    if (ppTInfo == NULL)
        return E_POINTER;
    *ppTInfo = NULL;
    if (iTInfo != 0)
        return DISP_E_BADINDEX;

    if (m_pTypeInfo == NULL) {
        hr = EsGetTypeInfoOfGuid(IID_IEventProperty, &m_pTypeInfo);
        if (FAILED(hr))
            return hr;
    }
    *ppTInfo = m_pTypeInfo;
    m_pTypeInfo->AddRef();
    return hr;
}

// 76b8e290
STDMETHODIMP CEventProperty::GetIDsOfNames(REFIID riid, LPOLESTR* rgszNames, UINT cNames,
                                           LCID lcid, DISPID* rgDispId)
{
    if (riid != IID_NULL)
        return DISP_E_UNKNOWNINTERFACE;

    if (m_pTypeInfo == NULL) {
        HRESULT hr = EsGetTypeInfoOfGuid(IID_IEventProperty, &m_pTypeInfo);
        if (FAILED(hr))
            return hr;
    }
    return m_pTypeInfo->GetIDsOfNames(rgszNames, cNames, rgDispId);
}

// 76b8e2de
STDMETHODIMP CEventProperty::Invoke(DISPID dispIdMember, REFIID riid, LCID lcid, WORD wFlags,
                                    DISPPARAMS* pDispParams, VARIANT* pVarResult,
                                    EXCEPINFO* pExcepInfo, UINT* puArgErr)
{
    if (riid != IID_NULL)
        return DISP_E_UNKNOWNINTERFACE;

    if (m_pTypeInfo == NULL) {
        HRESULT hr = EsGetTypeInfoOfGuid(IID_IEventProperty, &m_pTypeInfo);
        if (FAILED(hr))
            return hr;
    }
    return m_pTypeInfo->Invoke(static_cast<IEventProperty*>(this), dispIdMember, wFlags,
                               pDispParams, pVarResult, pExcepInfo, puArgErr);
}

// 76b8e336
STDMETHODIMP CEventProperty::get_Name(BSTR* propertyName)
{
    if (propertyName == NULL)
        return E_POINTER;

    HRESULT hr = S_OK;
    ES_TRY
        if (m_bstrName == NULL) {
            *propertyName = NULL;
        } else {
            *propertyName = SysAllocString(m_bstrName);
            hr = (*propertyName != NULL) ? S_OK : E_OUTOFMEMORY;
        }
    ES_CATCH(hr)
    return hr;
}

// 76b8e3a1
STDMETHODIMP CEventProperty::put_Name(BSTR propertyName)
{
    HRESULT hr = S_OK;
    ES_TRY
        SysFreeString(m_bstrName);
        if (propertyName == NULL) {
            m_bstrName = NULL;
        } else {
            m_bstrName = SysAllocString(propertyName);
            hr = (m_bstrName != NULL) ? S_OK : E_OUTOFMEMORY;
        }
    ES_CATCH(hr)
    return hr;
}

// 76b8e409
STDMETHODIMP CEventProperty::get_Value(VARIANT* propertyValue)
{
    if (propertyValue == NULL)
        return E_INVALIDARG;

    HRESULT hr;
    ES_TRY
        hr = VariantCopy(propertyValue, &m_varValue);
    ES_CATCH(hr)
    return hr;
}

// 76b8e45a
STDMETHODIMP CEventProperty::put_Value(VARIANT* propertyValue)
{
    if (propertyValue == NULL)
        return E_INVALIDARG;

    HRESULT hr;
    ES_TRY
        hr = VariantCopy(&m_varValue, propertyValue);
    ES_CATCH(hr)
    return hr;
}

// ================================================================================================
// CVariantEnumerator
// ================================================================================================

// 76b8eabc. *phr is set only when pEnum is NULL (E_OUTOFMEMORY).
CVariantEnumerator::CVariantEnumerator(IEnumEventObject* pEnum, HRESULT* phr)
{
    m_cRef = 0;
    m_dwReserved = 0;
    m_pEnum = pEnum;
    if (pEnum == NULL)
        *phr = E_OUTOFMEMORY;
    else
        pEnum->AddRef();
}

// 76b8e4ab
CVariantEnumerator::~CVariantEnumerator()
{
    if (m_pEnum != NULL)
        m_pEnum->Release();
}

// 76b8e4bf
STDMETHODIMP CVariantEnumerator::QueryInterface(REFIID riid, void** ppv)
{
    if (ppv == NULL)
        return E_POINTER;

    HRESULT hr = S_OK;
    ES_TRY
        if (riid == IID_IUnknown || riid == IID_IEnumVARIANT) {
            *ppv = static_cast<IEnumVARIANT*>(this);
            AddRef();
            hr = S_OK;
        } else {
            *ppv = NULL;
            hr = E_NOINTERFACE;
        }
    ES_CATCH(hr)
    return hr;
}

// 76b8985c
STDMETHODIMP_(ULONG) CVariantEnumerator::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

// 76b8eaf0
STDMETHODIMP_(ULONG) CVariantEnumerator::Release()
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

// 76b8e559: the objects come as VT_DISPATCH (they are dual: event classes, subscriptions,
// properties); the rest of rgVar is cleared
STDMETHODIMP CVariantEnumerator::Next(ULONG celt, VARIANT* rgVar, ULONG* pCeltFetched)
{
    if (rgVar == NULL)
        return E_INVALIDARG;

    HRESULT hr = S_OK;
    ES_TRY
        ULONG cFetched = 0;
        IUnknown** rgpunk = (IUnknown**)_alloca(celt * sizeof(IUnknown*));

        hr = m_pEnum->Next(celt, rgpunk, &cFetched);
        if (SUCCEEDED(hr)) {
            ULONG i;
            for (i = 0; i < cFetched; i++) {
                VariantInit(&rgVar[i]);
                rgVar[i].vt = VT_DISPATCH;
                rgVar[i].pdispVal = (IDispatch*)rgpunk[i];
            }
            for (; i < celt; i++)
                VariantClear(&rgVar[i]);
        }
        if (pCeltFetched != NULL)
            *pCeltFetched = cFetched;
    ES_CATCH(hr)
    return hr;
}

// 76b8e625
STDMETHODIMP CVariantEnumerator::Skip(ULONG celt)
{
    return m_pEnum->Skip(celt);
}

// 76b8e639
STDMETHODIMP CVariantEnumerator::Reset()
{
    return m_pEnum->Reset();
}

// 76b8eb4a. The binary's bug, kept: hr is E_OUTOFMEMORY before the new enumerator is made and its
// constructor sets it only on failure, so Clone always fails (E_OUTOFMEMORY) and leaves *ppEnum
// set to the new enumerator, which keeps a reference of the clone it was given.
STDMETHODIMP CVariantEnumerator::Clone(IEnumVARIANT** ppEnum)
{
    if (ppEnum == NULL)
        return E_POINTER;

    HRESULT hr = S_OK;
    ES_TRY
        IEnumEventObject* pClone = NULL;
        hr = m_pEnum->Clone(&pClone);
        if (SUCCEEDED(hr)) {
            hr = E_OUTOFMEMORY;
            CVariantEnumerator* p = new CVariantEnumerator(pClone, &hr);
            *ppEnum = p;
            if (p != NULL && SUCCEEDED(hr)) {
                p->AddRef();
                hr = S_OK;
            } else {
                pClone->Release();
                return hr;
            }
        }
    ES_CATCH(hr)
    return hr;
}

// ================================================================================================
// CEventPropertyCollection
// ================================================================================================

// 76b8edec
CEventPropertyCollection::CEventPropertyCollection(IUnknown* punkOuter)
    : m_map(10), m_lock(0)
{
    m_cItems = 0;
    m_pTypeInfo = NULL;
    m_punkOuter = punkOuter;
}

// 76b8ee1e
CEventPropertyCollection::~CEventPropertyCollection()
{
    if (m_pTypeInfo != NULL)
        m_pTypeInfo->Release();
}

// 76b8dec3
STDMETHODIMP CEventPropertyCollection::QueryInterface(REFIID riid, void** ppv)
{
    if (ppv == NULL)
        return E_POINTER;

    if (riid == IID_IEventObjectCollection || riid == IID_IDispatch || riid == IID_IUnknown) {
        AddRef();
        *ppv = static_cast<IEventObjectCollection*>(this);
        return S_OK;
    }
    *ppv = NULL;
    return E_NOINTERFACE;
}

// 76b8df27
STDMETHODIMP_(ULONG) CEventPropertyCollection::AddRef()
{
    if (m_punkOuter != NULL)
        return m_punkOuter->AddRef();
    return 1;
}

// 76b8df40
STDMETHODIMP_(ULONG) CEventPropertyCollection::Release()
{
    if (m_punkOuter != NULL)
        return m_punkOuter->Release();
    return 1;
}

// 76b8df59
STDMETHODIMP CEventPropertyCollection::GetTypeInfoCount(UINT* pctinfo)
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

// 76b8dfa2
STDMETHODIMP CEventPropertyCollection::GetTypeInfo(UINT iTInfo, LCID lcid, ITypeInfo** ppTInfo)
{
    if (ppTInfo == NULL)
        return E_POINTER;

    HRESULT hr = S_OK;
    ES_TRY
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

// 76b8e01f
STDMETHODIMP CEventPropertyCollection::GetIDsOfNames(REFIID riid, LPOLESTR* rgszNames,
                                                     UINT cNames, LCID lcid, DISPID* rgDispId)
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

// 76b8e0a2
STDMETHODIMP CEventPropertyCollection::Invoke(DISPID dispIdMember, REFIID riid, LCID lcid,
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

// 76b8ee8b
STDMETHODIMP CEventPropertyCollection::get__NewEnum(IUnknown** ppUnkEnum)
{
    if (ppUnkEnum == NULL)
        return E_POINTER;

    HRESULT hr = S_OK;
    ES_TRY
        IEnumEventObject* pEnum = NULL;
        hr = get_NewEnum(&pEnum);
        if (FAILED(hr)) {
            *ppUnkEnum = NULL;
        } else {
            CVariantEnumerator* p = new CVariantEnumerator(pEnum, &hr);
            *ppUnkEnum = p;
            pEnum->Release();
            if (FAILED(hr))
                return hr;
            if (p == NULL)
                return E_OUTOFMEMORY;
            p->AddRef();
        }
    ES_CATCH(hr)
    return hr;
}

// 76b8f21e
STDMETHODIMP CEventPropertyCollection::get_Item(BSTR objectID, VARIANT* pItem)
{
    if (objectID == NULL || pItem == NULL)
        return E_INVALIDARG;

    VARIANT var;
    VariantInit(&var);

    m_lock.LockRead();
    HRESULT hr = m_map.Lookup(objectID, var) ? S_OK : S_FALSE;
    m_lock.UnlockRead();

    if (hr == S_OK)
        hr = VariantCopy(pItem, &var);
    return hr;
}

// 76b8ea2a
STDMETHODIMP CEventPropertyCollection::get_NewEnum(IEnumEventObject** ppEnum)
{
    if (ppEnum == NULL)
        return E_POINTER;

    HRESULT hr = S_OK;
    *ppEnum = new CEnumEventProperties(this, &hr);
    ES_CHECK_ALLOC(*ppEnum, ES_CAT_TIER1);
    if (SUCCEEDED(hr))
        (*ppEnum)->AddRef();
    return hr;
}

// 76b8e12f
STDMETHODIMP CEventPropertyCollection::get_Count(long* pCount)
{
    if (pCount == NULL)
        return E_POINTER;

    HRESULT hr = S_OK;
    ES_TRY
        m_lock.LockRead();
        *pCount = m_cItems;
        m_lock.UnlockRead();
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b8f2a2: the value types a property can have (the binary's table at 76b8f336: VT_EMPTY, the
// numbers, VT_CY, VT_DATE, VT_BSTR, VT_ERROR, VT_BOOL, VT_DECIMAL, VT_I1 ... VT_UI4, VT_INT,
// VT_UINT; not VT_NULL, VT_DISPATCH, VT_VARIANT, VT_UNKNOWN, VT_I8, VT_UI8, arrays, references)
STDMETHODIMP CEventPropertyCollection::Add(VARIANT* item, BSTR objectID)
{
    if (objectID == NULL || item == NULL)
        return E_INVALIDARG;

    switch (item->vt) {
    case VT_EMPTY:   case VT_I2:      case VT_I4:      case VT_R4:
    case VT_R8:      case VT_CY:      case VT_DATE:    case VT_BSTR:
    case VT_ERROR:   case VT_BOOL:    case VT_DECIMAL: case VT_I1:
    case VT_UI1:     case VT_UI2:     case VT_UI4:     case VT_INT:
    case VT_UINT:
        break;
    default:
        return E_INVALIDARG;
    }

    VARIANT var;
    VariantInit(&var);
    VariantCopy(&var, item);

    m_lock.LockWrite();
    BOOL fRemoved = m_map.RemoveKey(objectID);
    m_map.SetAt(objectID, var);
    if (!fRemoved)
        m_cItems++;
    m_lock.UnlockWrite();
    return S_OK;
}

// 76b8ee45
STDMETHODIMP CEventPropertyCollection::Remove(BSTR objectID)
{
    if (objectID == NULL)
        return E_INVALIDARG;

    m_lock.LockWrite();
    HRESULT hr = m_map.RemoveKey(objectID) ? S_OK : S_FALSE;
    if (hr == S_OK)
        m_cItems--;
    m_lock.UnlockWrite();
    return hr;
}

// ================================================================================================
// CEnumEventProperties
// ================================================================================================

// 76b8e8ff: *phr is S_FALSE when the collection is empty
CEnumEventProperties::CEnumEventProperties(CEventPropertyCollection* pColl, HRESULT* phr)
{
    m_cRef = 0;
    m_punkReserved = NULL;
    m_pos = NULL;
    m_pColl = pColl;
    pColl->AddRef();

    m_pColl->m_lock.LockRead();
    m_pos = m_pColl->m_map.GetStartPosition();
    m_pColl->m_lock.UnlockRead();

    *phr = (m_pos == NULL) ? S_FALSE : S_OK;
}

// 76b8de35
CEnumEventProperties::~CEnumEventProperties()
{
    if (m_punkReserved != NULL)
        m_punkReserved->Release();
    m_pColl->Release();
}

// 76b8de56
STDMETHODIMP CEnumEventProperties::QueryInterface(REFIID riid, void** ppv)
{
    if (ppv == NULL)
        return E_POINTER;

    if (riid == IID_IUnknown || riid == IID_IEnumEventObject) {
        *ppv = static_cast<IEnumEventObject*>(this);
        AddRef();
        return S_OK;
    }
    *ppv = NULL;
    return E_NOINTERFACE;
}

// 76b8985c
STDMETHODIMP_(ULONG) CEnumEventProperties::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

// 76b8e955
STDMETHODIMP_(ULONG) CEnumEventProperties::Release()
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

// 76b82b09 (folded with CEnumEventObjects::Clone): a new enumerator of the collection
STDMETHODIMP CEnumEventProperties::Clone(IEnumEventObject** ppInterface)
{
    return m_pColl->get_NewEnum(ppInterface);
}

// 76b8f03f: a new property object of the next property (its count 0), NULL at the end
CEventProperty* CEnumEventProperties::NextProperty()
{
    if (m_pos == NULL)
        return NULL;

    CString strName;
    VARIANT var;
    VariantInit(&var);
    m_pColl->m_map.GetNextAssoc(m_pos, strName, var);

    CEventProperty* p = new CEventProperty(strName, &var);
    ES_CHECK_ALLOC(p, ES_CAT_TIER1);
    return p;
}

// 76b8f0c0
STDMETHODIMP CEnumEventProperties::Next(ULONG cReqElem, IUnknown** ppInterface, ULONG* cRetElem)
{
    if (ppInterface == NULL || cRetElem == NULL)
        return E_POINTER;

    HRESULT hr = S_OK;
    if (cReqElem == 0)
        return S_FALSE;

    ES_TRY
        m_pColl->m_lock.LockRead();
        ULONG i;
        for (i = 0; i < cReqElem; i++) {
            CEventProperty* p;
            if (m_pos == NULL || (p = NextProperty()) == NULL) {
                hr = S_FALSE;
                break;
            }
            p->AddRef();
            ppInterface[i] = static_cast<IEventProperty*>(p);
        }
        m_pColl->m_lock.UnlockRead();

        for (ULONG j = i; j < cReqElem; j++)
            ppInterface[j] = NULL;
        *cRetElem = i;
    ES_CATCH(hr)
    return hr;
}

// 76b8e9af
STDMETHODIMP CEnumEventProperties::Reset()
{
    HRESULT hr = S_OK;
    ES_TRY
        m_pColl->m_lock.LockRead();
        m_pos = m_pColl->m_map.GetStartPosition();
        m_pColl->m_lock.UnlockRead();
        hr = (m_pos == NULL) ? S_FALSE : S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b8f192
STDMETHODIMP CEnumEventProperties::Skip(ULONG cSkipElem)
{
    if (m_pos == NULL)
        return S_FALSE;

    HRESULT hr = S_OK;
    ES_TRY
        m_pColl->m_lock.LockRead();
        while (cSkipElem != 0) {
            CEventProperty* p = NextProperty();
            if (p != NULL)
                delete p;
            if (m_pos == NULL)
                break;
            cSkipElem--;
        }
        m_pColl->m_lock.UnlockRead();
        hr = (cSkipElem != 0) ? S_FALSE : S_OK;
    ES_CATCH(hr)
    return hr;
}
