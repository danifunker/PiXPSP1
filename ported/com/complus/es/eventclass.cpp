//
// eventclass.cpp: the event class object of tier 1 of COM+ Events, CEventClass (tier1\eventclass.cpp
// of the original tree; es.dll of XP SP1 76b84222-76b85914). See eventclass.h.
//
// Reconstructed from the x86 es.dll of the SP1 CD; no tree has the source.
//

#include "es.h"
#include <comsvcs.h>             // CLSID_ComServiceEvents
#include "utilities.h"
#include "security.h"
#include "eventclass.h"

// 76b8545f
CEventClass::CEventClass()
{
    m_pTypeInfo = NULL;
    m_cRef = 0;
    memset(m_fields, 0, sizeof(m_fields));
    InterlockedIncrement(&g_cObjects);
}

// 76b84222
CEventClass::~CEventClass()
{
    if (m_pTypeInfo != NULL)
        m_pTypeInfo->Release();
    FreePropVariantArray(EC_FIELD_COUNT, m_fields);
    ES_ASSERT(m_cRef == 0, ES_CAT_TIER1);
    InterlockedDecrement(&g_cObjects);
}

// 76b85499. (When QueryInterface fails the binary does not delete the new object.)
HRESULT CEventClass::CreateInstance(REFIID riid, void** ppv)
{
    CEventClass* p = new CEventClass;
    if (p == NULL)
        return E_OUTOFMEMORY;

    HRESULT hr = p->QueryInterface(riid, ppv);
    if (SUCCEEDED(hr)) {
        InitFieldNewGuid(&p->m_fields[EC_ID]);
        InitFieldNullGuid(&p->m_fields[EC_PARTITION_ID]);
        InitFieldNullGuid(&p->m_fields[EC_APPLICATION_ID]);
        InitFieldCurrentUserSid(&p->m_fields[EC_OWNER_SID]);
        EsMakePartitionedIDFromFields(p->m_fields[EC_ID], p->m_fields[EC_PARTITION_ID],
                                      p->m_fields[EC_APPLICATION_ID], p->m_szKey);
        p->m_fields[EC_ALLOW_INPROC].boolVal = VARIANT_TRUE;
        p->m_fields[EC_FIRE_IN_PARALLEL].boolVal = VARIANT_FALSE;
        p->m_fields[EC_ALLOW_INPROC].vt = VT_BOOL;
        p->m_fields[EC_FIRE_IN_PARALLEL].vt = VT_BOOL;
    }
    return hr;
}

// 76b85561. (When the QueryInterface of IEventClass2 fails the binary does not delete the new
// object.)
HRESULT CEventClass::CreateFromTier2(IEventSystemTier2* pTier2, IUnknown* pObjTier2,
                                     LPCWSTR* ppszKey, IUnknown** ppObj)
{
    CEventClass* p = new CEventClass;
    if (p == NULL)
        return E_OUTOFMEMORY;

    HRESULT hr = p->QueryInterface(IID_IEventClass2, (void**)ppObj);
    if (FAILED(hr))
        return hr;

    IEventClassTier2* pTier2Class = NULL;
    hr = pObjTier2->QueryInterface(IID_IEventClassTier2, (void**)&pTier2Class);
    if (SUCCEEDED(hr)) {
        CoSetProxyBlanket(pTier2Class, RPC_C_AUTHN_DEFAULT, RPC_C_AUTHZ_DEFAULT,
                          COLE_DEFAULT_PRINCIPAL, RPC_C_AUTHN_LEVEL_DEFAULT,
                          RPC_C_IMP_LEVEL_IMPERSONATE, COLE_DEFAULT_AUTHINFO,
                          EOAC_DYNAMIC_CLOAKING);
        hr = pTier2Class->GetFields(p->m_fields);
        EsMakePartitionedIDFromFields(p->m_fields[EC_ID], p->m_fields[EC_PARTITION_ID],
                                      p->m_fields[EC_APPLICATION_ID], p->m_szKey);
        pTier2Class->Release();
    }

    if (ppszKey != NULL)
        *ppszKey = p->m_szKey;
    return hr;
}

// 76b85644. (When a QueryInterface fails the binary loses the new object.)
HRESULT CEventClass::CreateFromTier2Checked(IEventSystemTier2* pTier2, IUnknown* pObjTier2,
                                            LPCWSTR* ppszKey, BOOL fConfigured,
                                            IUnknown** ppObj)
{
    IUnknown* pObj = NULL;

    CEventClass* p = new CEventClass;
    if (p == NULL)
        return E_OUTOFMEMORY;

    HRESULT hr = p->QueryInterface(IID_IEventClass2, (void**)&pObj);
    if (FAILED(hr))
        return hr;

    IEventClassTier2* pTier2Class = NULL;
    hr = pObjTier2->QueryInterface(IID_IEventClassTier2, (void**)&pTier2Class);
    if (FAILED(hr))
        return hr;

    CoSetProxyBlanket(pTier2Class, RPC_C_AUTHN_DEFAULT, RPC_C_AUTHZ_DEFAULT,
                      COLE_DEFAULT_PRINCIPAL, RPC_C_AUTHN_LEVEL_DEFAULT,
                      RPC_C_IMP_LEVEL_IMPERSONATE, COLE_DEFAULT_AUTHINFO, EOAC_DYNAMIC_CLOAKING);
    hr = pTier2Class->GetFields(p->m_fields);
    EsMakePartitionedIDFromFields(p->m_fields[EC_ID], p->m_fields[EC_PARTITION_ID],
                                  p->m_fields[EC_APPLICATION_ID], p->m_szKey);
    pTier2Class->Release();

    if (SUCCEEDED(hr)) {
        GUID guidPartition = GUID_NULL;
        if (p->m_fields[EC_PARTITION_ID].vt != VT_EMPTY) {
            hr = CLSIDFromString(p->m_fields[EC_PARTITION_ID].bstrVal, &guidPartition);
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

        if (SUCCEEDED(hr)) {
            *ppObj = pObj;
            if (ppszKey != NULL)
                *ppszKey = p->m_szKey;
            return hr;
        }
    }

    pObj->Release();
    return hr;
}

// 76b857d1
HRESULT CEventClass::GetFromTier2(IEventSystemTier2* pTier2, LPCWSTR pszID,
                                  LPCWSTR pszPartitionID, LPCWSTR pszApplicationID,
                                  IUnknown** ppObj)
{
    WCHAR szKey[120];
    LPCWSTR pszPartition = L"";
    LPCWSTR pszApplication = L"";
    IUnknown* pObjTier2 = NULL;

    ES_CHECK_PTR(pszID, ES_CAT_TIER1);

    if (pszPartitionID != NULL)
        pszPartition = pszPartitionID;
    if (pszApplicationID != NULL)
        pszApplication = pszApplicationID;
    EsMakePartitionedID(pszID, pszPartition, pszApplication, szKey);

    // (IEventSystemTier2::CreateObject: the object of tier 2 of a key)
    HRESULT hr = pTier2->CreateObject(ES_OBJECT_EVENTCLASS, szKey, IID_IEventClassTier2,
                                      &pObjTier2);
    if (SUCCEEDED(hr)) {
        CoSetProxyBlanket(pObjTier2, RPC_C_AUTHN_DEFAULT, RPC_C_AUTHZ_DEFAULT,
                          COLE_DEFAULT_PRINCIPAL, RPC_C_AUTHN_LEVEL_DEFAULT,
                          RPC_C_IMP_LEVEL_IMPERSONATE, COLE_DEFAULT_AUTHINFO,
                          EOAC_DYNAMIC_CLOAKING);
        hr = CreateFromTier2(pTier2, pObjTier2, NULL, ppObj);
        pObjTier2->Release();
    }
    return hr;
}

// 76b8587d. The binary copies the key into a PROPVARIANT it does nothing with but clear, and does
// not free the BSTR it passes to tier 2 (one leaks per call); kept.
HRESULT CEventClass::GetFromTier2ByKey(IEventSystemTier2* pTier2, LPCWSTR pszKey,
                                       IUnknown** ppObj)
{
    PROPVARIANT varKey;
    IUnknown* pObjTier2 = NULL;
    HRESULT hr;

    memset(&varKey, 0, sizeof(varKey));

    BSTR bstrKey = SysAllocString(pszKey);
    if (bstrKey == NULL) {
        hr = E_OUTOFMEMORY;
    } else {
        varKey.vt = VT_BSTR;
        AllocBstr(&varKey.bstrVal, bstrKey);

        hr = pTier2->CreateObject(ES_OBJECT_EVENTCLASS, bstrKey, IID_IEventClassTier2,
                                  &pObjTier2);
        if (SUCCEEDED(hr)) {
            CoSetProxyBlanket(pObjTier2, RPC_C_AUTHN_DEFAULT, RPC_C_AUTHZ_DEFAULT,
                              COLE_DEFAULT_PRINCIPAL, RPC_C_AUTHN_LEVEL_DEFAULT,
                              RPC_C_IMP_LEVEL_IMPERSONATE, COLE_DEFAULT_AUTHINFO,
                              EOAC_DYNAMIC_CLOAKING);
            hr = CreateFromTier2(pTier2, pObjTier2, NULL, ppObj);
            pObjTier2->Release();
        }
    }

    PropVariantClear(&varKey);
    return hr;
}

// ---- IUnknown ----------------------------------------------------------------------------------

// 76b84278
STDMETHODIMP CEventClass::QueryInterface(REFIID riid, void** ppv)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(ppv);

        IUnknown* punk;
        if (riid == IID_IUnknown || riid == IID_IEventClass || riid == IID_IEventClass2 ||
            riid == IID_IEventClass3 || riid == IID_IDispatch)
            punk = static_cast<IEventClass3*>(this);
        else if (riid == IID_IEventSystemPersistable)
            punk = static_cast<IEventSystemPersistable*>(this);
        else if (riid == IID_IEventClassParallelFiringTimeout)
            punk = static_cast<IEventClassParallelFiringTimeout*>(this);
        else
            return E_NOINTERFACE;

        ES_CHECK_PTR(punk, ES_CAT_TIER1);
        punk->AddRef();
        *ppv = punk;
    ES_CATCH(hr)
    return hr;
}

// 76b84370
STDMETHODIMP_(ULONG) CEventClass::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

// 76b853f1
STDMETHODIMP_(ULONG) CEventClass::Release()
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

// ---- IDispatch: the type information of IEventClass2 ------------------------------------------

// 76b8439d
STDMETHODIMP CEventClass::GetTypeInfoCount(UINT* pctinfo)
{
    HRESULT hr = S_OK;
    ES_TRY
        if (pctinfo == NULL)
            return E_INVALIDARG;
        *pctinfo = 1;
    ES_CATCH(hr)
    return hr;
}

// 76b843ea
STDMETHODIMP CEventClass::GetTypeInfo(UINT iTInfo, LCID lcid, ITypeInfo** ppTInfo)
{
    HRESULT hr = S_OK;
    ES_TRY
        if (ppTInfo == NULL)
            return E_INVALIDARG;
        *ppTInfo = NULL;
        if (iTInfo != 0)
            return DISP_E_BADINDEX;
        if (m_pTypeInfo == NULL) {
            hr = EsGetTypeInfoOfGuid(IID_IEventClass2, &m_pTypeInfo);
            if (FAILED(hr))
                return hr;
        }
        *ppTInfo = m_pTypeInfo;
        m_pTypeInfo->AddRef();
    ES_CATCH(hr)
    return hr;
}

// 76b84469
STDMETHODIMP CEventClass::GetIDsOfNames(REFIID riid, LPOLESTR* rgszNames, UINT cNames, LCID lcid,
                                        DISPID* rgDispId)
{
    HRESULT hr = S_OK;

    if (riid != IID_NULL)
        return DISP_E_UNKNOWNINTERFACE;

    ES_TRY
        if (m_pTypeInfo == NULL) {
            hr = EsGetTypeInfoOfGuid(IID_IEventClass2, &m_pTypeInfo);
            if (FAILED(hr))
                return hr;
        }
        hr = m_pTypeInfo->GetIDsOfNames(rgszNames, cNames, rgDispId);
    ES_CATCH(hr)
    return hr;
}

// 76b844ec
STDMETHODIMP CEventClass::Invoke(DISPID dispIdMember, REFIID riid, LCID lcid, WORD wFlags,
                                 DISPPARAMS* pDispParams, VARIANT* pVarResult,
                                 EXCEPINFO* pExcepInfo, UINT* puArgErr)
{
    HRESULT hr = S_OK;

    if (riid != IID_NULL)
        return DISP_E_UNKNOWNINTERFACE;

    ES_TRY
        if (m_pTypeInfo == NULL) {
            hr = EsGetTypeInfoOfGuid(IID_IEventClass2, &m_pTypeInfo);
            if (FAILED(hr))
                return hr;
        }
        hr = m_pTypeInfo->Invoke(static_cast<IEventClass3*>(this), dispIdMember, wFlags,
                                 pDispParams, pVarResult, pExcepInfo, puArgErr);
    ES_CATCH(hr)
    return hr;
}

// ---- IEventClass -------------------------------------------------------------------------------

// 76b84579
STDMETHODIMP CEventClass::get_EventClassID(BSTR* pbstrEventClassID)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pbstrEventClassID);
        if (m_fields[EC_ID].vt == VT_EMPTY) {
            *pbstrEventClassID = NULL;
            return S_FALSE;
        }
        hr = AllocBstr(pbstrEventClassID, m_fields[EC_ID].bstrVal);
    ES_CATCH(hr)
    return hr;
}

// 76b845d7: the ID is kept in StringFromCLSID's form
STDMETHODIMP CEventClass::put_EventClassID(BSTR bstrEventClassID)
{
    HRESULT hr = S_OK;
    ES_TRY
        GUID guid;
        if (!IsGuidString(bstrEventClassID, &guid))
            return E_INVALIDARG;

        PropVariantClear(&m_fields[EC_ID]);

        LPOLESTR pszGuid = NULL;
        hr = StringFromCLSID(guid, &pszGuid);
        if (FAILED(hr))
            ES_FAIL_HR(hr, ES_CAT_TIER1);
        m_fields[EC_ID].vt = VT_BSTR;
        AllocBstr(&m_fields[EC_ID].bstrVal, pszGuid);
        g_pMalloc->Free(pszGuid);

        EsMakePartitionedIDFromFields(m_fields[EC_ID], m_fields[EC_PARTITION_ID],
                                      m_fields[EC_APPLICATION_ID], m_szKey);
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b846ba
STDMETHODIMP CEventClass::get_EventClassName(BSTR* pbstrEventClassName)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pbstrEventClassName);
        if (m_fields[EC_NAME].vt == VT_EMPTY) {
            *pbstrEventClassName = NULL;
            return S_FALSE;
        }
        hr = AllocBstr(pbstrEventClassName, m_fields[EC_NAME].bstrVal);
    ES_CATCH(hr)
    return hr;
}

// 76b84718: the name cannot be empty
STDMETHODIMP CEventClass::put_EventClassName(BSTR bstrEventClassName)
{
    HRESULT hr = S_OK;
    ES_TRY
        if (bstrEventClassName == NULL || bstrEventClassName[0] == 0)
            return E_INVALIDARG;
        PropVariantClear(&m_fields[EC_NAME]);
        m_fields[EC_NAME].vt = VT_BSTR;
        AllocBstr(&m_fields[EC_NAME].bstrVal, bstrEventClassName);
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b84781
STDMETHODIMP CEventClass::get_OwnerSID(BSTR* pbstrOwnerSID)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pbstrOwnerSID);
        if (m_fields[EC_OWNER_SID].vt == VT_EMPTY) {
            *pbstrOwnerSID = NULL;
            return S_FALSE;
        }
        hr = AllocBstr(pbstrOwnerSID, m_fields[EC_OWNER_SID].bstrVal);
    ES_CATCH(hr)
    return hr;
}

// 76b847df: only an administrator gives an event class another owner
STDMETHODIMP CEventClass::put_OwnerSID(BSTR bstrOwnerSID)
{
    HRESULT hr = S_OK;
    ES_TRY
        if (bstrOwnerSID == NULL || bstrOwnerSID[0] == 0)
            return E_INVALIDARG;
        if (!IsCallerAdministrator())
            return E_ACCESSDENIED;
        PropVariantClear(&m_fields[EC_OWNER_SID]);
        m_fields[EC_OWNER_SID].vt = VT_BSTR;
        AllocBstr(&m_fields[EC_OWNER_SID].bstrVal, bstrOwnerSID);
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b84858
STDMETHODIMP CEventClass::get_FiringInterfaceID(BSTR* pbstrFiringInterfaceID)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pbstrFiringInterfaceID);
        if (m_fields[EC_FIRING_IID].vt == VT_EMPTY) {
            *pbstrFiringInterfaceID = NULL;
            return S_FALSE;
        }
        hr = AllocBstr(pbstrFiringInterfaceID, m_fields[EC_FIRING_IID].bstrVal);
    ES_CATCH(hr)
    return hr;
}

// 76b848b3: empty takes the interface away; else a GUID, kept in StringFromCLSID's form
STDMETHODIMP CEventClass::put_FiringInterfaceID(BSTR bstrFiringInterfaceID)
{
    HRESULT hr = S_OK;
    ES_TRY
        GUID guid;
        bool fSet = (bstrFiringInterfaceID != NULL && bstrFiringInterfaceID[0] != 0);
        if (fSet && !IsGuidString(bstrFiringInterfaceID, &guid))
            return E_INVALIDARG;

        PropVariantClear(&m_fields[EC_FIRING_IID]);
        if (fSet) {
            LPOLESTR pszGuid = NULL;
            hr = StringFromCLSID(guid, &pszGuid);
            if (FAILED(hr))
                ES_FAIL_HR(hr, ES_CAT_TIER1);
            m_fields[EC_FIRING_IID].vt = VT_BSTR;
            AllocBstr(&m_fields[EC_FIRING_IID].bstrVal, pszGuid);
            g_pMalloc->Free(pszGuid);
        }
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b84976
STDMETHODIMP CEventClass::get_Description(BSTR* pbstrDescription)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pbstrDescription);
        if (m_fields[EC_DESCRIPTION].vt == VT_EMPTY) {
            *pbstrDescription = NULL;
            return S_FALSE;
        }
        hr = AllocBstr(pbstrDescription, m_fields[EC_DESCRIPTION].bstrVal);
    ES_CATCH(hr)
    return hr;
}

// 76b849d4
STDMETHODIMP CEventClass::put_Description(BSTR bstrDescription)
{
    HRESULT hr = S_OK;
    ES_TRY
        PropVariantClear(&m_fields[EC_DESCRIPTION]);
        if (bstrDescription != NULL && bstrDescription[0] != 0) {
            m_fields[EC_DESCRIPTION].vt = VT_BSTR;
            AllocBstr(&m_fields[EC_DESCRIPTION].bstrVal, bstrDescription);
        }
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b84a31: not implemented (as in the binary)
STDMETHODIMP CEventClass::get_CustomConfigCLSID(BSTR* pbstrCustomConfigCLSID)
{
    HRESULT hr = E_NOTIMPL;
    ES_TRY
        InitOutParam(pbstrCustomConfigCLSID);
    ES_CATCH(hr)
    return hr;
}

// 76b94234 (the linker folded it with other functions that return E_NOTIMPL): not implemented
STDMETHODIMP CEventClass::put_CustomConfigCLSID(BSTR bstrCustomConfigCLSID)
{
    return E_NOTIMPL;
}

// 76b84a71: a type library that is not a file there is none
STDMETHODIMP CEventClass::get_TypeLib(BSTR* pbstrTypeLib)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pbstrTypeLib);
        if (m_fields[EC_TYPELIB].vt == VT_EMPTY ||
            GetFileAttributesW(m_fields[EC_TYPELIB].bstrVal) == 0xffffffff) {
            *pbstrTypeLib = NULL;
            return S_FALSE;
        }
        hr = AllocBstr(pbstrTypeLib, m_fields[EC_TYPELIB].bstrVal);
    ES_CATCH(hr)
    return hr;
}

// 76b84ae3
STDMETHODIMP CEventClass::put_TypeLib(BSTR bstrTypeLib)
{
    HRESULT hr = S_OK;
    ES_TRY
        PropVariantClear(&m_fields[EC_TYPELIB]);
        if (bstrTypeLib != NULL && bstrTypeLib[0] != 0) {
            m_fields[EC_TYPELIB].vt = VT_BSTR;
            AllocBstr(&m_fields[EC_TYPELIB].bstrVal, bstrTypeLib);
        }
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// ---- IEventClass2 ------------------------------------------------------------------------------

// 76b84b43
STDMETHODIMP CEventClass::get_PublisherID(BSTR* pbstrPublisherID)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pbstrPublisherID);
        if (m_fields[EC_PUBLISHER_ID].vt == VT_EMPTY) {
            *pbstrPublisherID = NULL;
            return S_FALSE;
        }
        hr = AllocBstr(pbstrPublisherID, m_fields[EC_PUBLISHER_ID].bstrVal);
    ES_CATCH(hr)
    return hr;
}

// 76b84ba7
STDMETHODIMP CEventClass::put_PublisherID(BSTR bstrPublisherID)
{
    HRESULT hr = S_OK;
    ES_TRY
        PropVariantClear(&m_fields[EC_PUBLISHER_ID]);
        if (bstrPublisherID != NULL && bstrPublisherID[0] != 0) {
            m_fields[EC_PUBLISHER_ID].vt = VT_BSTR;
            AllocBstr(&m_fields[EC_PUBLISHER_ID].bstrVal, bstrPublisherID);
        }
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b84c0a
STDMETHODIMP CEventClass::get_MultiInterfacePublisherFilterCLSID(BSTR* pbstrPubFilCLSID)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pbstrPubFilCLSID);
        if (m_fields[EC_MULTI_PUBLISHER_FILTER_CLSID].vt == VT_EMPTY) {
            *pbstrPubFilCLSID = NULL;
            return S_FALSE;
        }
        hr = AllocBstr(pbstrPubFilCLSID, m_fields[EC_MULTI_PUBLISHER_FILTER_CLSID].bstrVal);
    ES_CATCH(hr)
    return hr;
}

// 76b84c6e: empty takes the filter away; else a CLSID (CLSIDFromString takes a ProgID too), kept
// in StringFromCLSID's form
STDMETHODIMP CEventClass::put_MultiInterfacePublisherFilterCLSID(BSTR bstrPubFilCLSID)
{
    HRESULT hr = S_OK;
    ES_TRY
        CLSID clsid;
        bool fSet = (bstrPubFilCLSID != NULL && bstrPubFilCLSID[0] != 0);
        if (fSet) {
            hr = CLSIDFromString(bstrPubFilCLSID, &clsid);
            if (FAILED(hr))
                return E_INVALIDARG;
        }

        PropVariantClear(&m_fields[EC_MULTI_PUBLISHER_FILTER_CLSID]);
        if (fSet) {
            LPOLESTR pszGuid = NULL;
            hr = StringFromCLSID(clsid, &pszGuid);
            if (FAILED(hr))
                ES_FAIL_HR(hr, ES_CAT_TIER1);
            m_fields[EC_MULTI_PUBLISHER_FILTER_CLSID].vt = VT_BSTR;
            AllocBstr(&m_fields[EC_MULTI_PUBLISHER_FILTER_CLSID].bstrVal, pszGuid);
            g_pMalloc->Free(pszGuid);
        }
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b84d3e: not set is TRUE
STDMETHODIMP CEventClass::get_AllowInprocActivation(BOOL* pfAllowInprocActivation)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pfAllowInprocActivation);
        if (m_fields[EC_ALLOW_INPROC].vt == VT_EMPTY) {
            *pfAllowInprocActivation = TRUE;
        } else {
            ES_ASSERT(m_fields[EC_ALLOW_INPROC].vt == VT_BOOL, ES_CAT_TIER1);
            *pfAllowInprocActivation = (m_fields[EC_ALLOW_INPROC].boolVal == VARIANT_TRUE);
        }
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b84dc1
STDMETHODIMP CEventClass::put_AllowInprocActivation(BOOL fAllowInprocActivation)
{
    HRESULT hr = S_OK;
    ES_TRY
        PropVariantClear(&m_fields[EC_ALLOW_INPROC]);
        m_fields[EC_ALLOW_INPROC].vt = VT_BOOL;
        m_fields[EC_ALLOW_INPROC].boolVal = fAllowInprocActivation ? VARIANT_TRUE : VARIANT_FALSE;
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b84e1c: not set is FALSE
STDMETHODIMP CEventClass::get_FireInParallel(BOOL* pfFireInParallel)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pfFireInParallel);
        if (m_fields[EC_FIRE_IN_PARALLEL].vt == VT_EMPTY) {
            *pfFireInParallel = FALSE;
        } else {
            ES_ASSERT(m_fields[EC_FIRE_IN_PARALLEL].vt == VT_BOOL, ES_CAT_TIER1);
            *pfFireInParallel = (m_fields[EC_FIRE_IN_PARALLEL].boolVal == VARIANT_TRUE);
        }
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b84e9b
STDMETHODIMP CEventClass::put_FireInParallel(BOOL fFireInParallel)
{
    HRESULT hr = S_OK;
    ES_TRY
        PropVariantClear(&m_fields[EC_FIRE_IN_PARALLEL]);
        m_fields[EC_FIRE_IN_PARALLEL].vt = VT_BOOL;
        m_fields[EC_FIRE_IN_PARALLEL].boolVal = fFireInParallel ? VARIANT_TRUE : VARIANT_FALSE;
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// ---- IEventClass3 ------------------------------------------------------------------------------

// 76b84ef6
STDMETHODIMP CEventClass::get_EventClassPartitionID(BSTR* pbstrEventClassPartitionID)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pbstrEventClassPartitionID);
        if (m_fields[EC_PARTITION_ID].vt == VT_EMPTY) {
            *pbstrEventClassPartitionID = NULL;
            return S_FALSE;
        }
        hr = AllocBstr(pbstrEventClassPartitionID, m_fields[EC_PARTITION_ID].bstrVal);
    ES_CATCH(hr)
    return hr;
}

// 76b84f5a: the key changes with the partition
STDMETHODIMP CEventClass::put_EventClassPartitionID(BSTR bstrEventClassPartitionID)
{
    HRESULT hr = S_OK;
    ES_TRY
        PropVariantClear(&m_fields[EC_PARTITION_ID]);
        if (bstrEventClassPartitionID != NULL && bstrEventClassPartitionID[0] != 0) {
            m_fields[EC_PARTITION_ID].vt = VT_BSTR;
            AllocBstr(&m_fields[EC_PARTITION_ID].bstrVal, bstrEventClassPartitionID);
        }
        EsMakePartitionedIDFromFields(m_fields[EC_ID], m_fields[EC_PARTITION_ID],
                                      m_fields[EC_APPLICATION_ID], m_szKey);
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b84ff4
STDMETHODIMP CEventClass::get_EventClassApplicationID(BSTR* pbstrEventClassApplicationID)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pbstrEventClassApplicationID);
        if (m_fields[EC_APPLICATION_ID].vt == VT_EMPTY) {
            *pbstrEventClassApplicationID = NULL;
            return S_FALSE;
        }
        hr = AllocBstr(pbstrEventClassApplicationID, m_fields[EC_APPLICATION_ID].bstrVal);
    ES_CATCH(hr)
    return hr;
}

// 76b85058 (the same function is CEventSubscription's put_EventClassApplicationID): the
// application of an event class cannot be set; S_OK, as in the binary
STDMETHODIMP CEventClass::put_EventClassApplicationID(BSTR bstrEventClassApplicationID)
{
    return S_OK;
}

// ---- IEventSystemPersistable -------------------------------------------------------------------

// 76b8505d: IEventSystem::Store of an event class. pszID is the ProgID the caller gave Store;
// fFlags1 is the caller's SetCOMCatalogBehaviour (the COM+ catalog: only configured event classes,
// of a partition; the old API: only those of none), fFlags2 its argument (not used here). The
// object of tier 2 of the key (IEventSystemTier2::GetObjectByID, by its name in estier2.idl) takes
// the fields (IEventClassTier2::Initialize); the old API marks the store with "ES.DLL".
STDMETHODIMP CEventClass::Load(LPCWSTR pszID, BOOL fFlags1, BOOL fFlags2,
                               IEventSystemTier2* pTier2)
{
    HRESULT hr;

    ES_CHECK_PTR(pszID, ES_CAT_TIER1);

    if (lstrcmpW(pszID, L"EventSystem.EventClass") != 0)
        return E_INVALIDARG;

    if (m_fields[EC_ID].vt == VT_EMPTY || m_fields[EC_NAME].vt == VT_EMPTY ||
        (m_fields[EC_FIRING_IID].vt == VT_EMPTY && m_fields[EC_TYPELIB].vt == VT_EMPTY))
        return E_INVALIDARG;

    GUID guidPartition = GUID_NULL;
    GUID guidID = GUID_NULL;
    hr = CLSIDFromString(m_fields[EC_ID].bstrVal, &guidID);
    if (FAILED(hr))
        ES_FAIL_HR(hr, ES_CAT_TIER1);

    if (guidID != CLSID_ComServiceEvents) {
        if (m_fields[EC_PARTITION_ID].vt != VT_EMPTY) {
            hr = CLSIDFromString(m_fields[EC_PARTITION_ID].bstrVal, &guidPartition);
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
    }

    IEventClassTier2* pTier2Class = NULL;
    hr = pTier2->GetObjectByID(ES_OBJECT_EVENTCLASS, m_szKey, FALSE, IID_IEventClassTier2,
                               (IUnknown**)&pTier2Class);
    if (FAILED(hr))
        return hr;
    ES_CHECK_PTR(pTier2Class, ES_CAT_TIER1);

    CoSetProxyBlanket(pTier2Class, RPC_C_AUTHN_DEFAULT, RPC_C_AUTHZ_DEFAULT,
                      COLE_DEFAULT_PRINCIPAL, RPC_C_AUTHN_LEVEL_DEFAULT,
                      RPC_C_IMP_LEVEL_IMPERSONATE, COLE_DEFAULT_AUTHINFO, EOAC_DYNAMIC_CLOAKING);
    hr = pTier2Class->Initialize(pTier2, m_fields, fFlags1 ? NULL : L"ES.DLL");
    pTier2Class->Release();
    return hr;
}

// 76b8520f: IEventSystem::Remove of an event class (the same check of its partition); tier 2 takes
// the object of the key away (IEventSystemTier2::RemoveByID)
STDMETHODIMP CEventClass::Save(BOOL fFlags, IEventSystemTier2* pTier2)
{
    HRESULT hr;
    GUID guidPartition = GUID_NULL;
    GUID guidID = GUID_NULL;

    ES_ASSERT(m_fields[EC_ID].vt != VT_EMPTY, ES_CAT_TIER1);

    hr = CLSIDFromString(m_fields[EC_ID].bstrVal, &guidID);
    if (FAILED(hr))
        ES_FAIL_HR(hr, ES_CAT_TIER1);

    if (guidID != CLSID_ComServiceEvents) {
        if (m_fields[EC_PARTITION_ID].vt != VT_EMPTY) {
            hr = CLSIDFromString(m_fields[EC_PARTITION_ID].bstrVal, &guidPartition);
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
    }

    return pTier2->RemoveByID(ES_OBJECT_EVENTCLASS, m_szKey, fFlags);
}

// 76b85307: the key
STDMETHODIMP CEventClass::GetID(BSTR* pbstrID)
{
    *pbstrID = SysAllocString(m_szKey);
    return S_OK;
}

// ---- IEventClassParallelFiringTimeout ----------------------------------------------------------

// 76b85322
STDMETHODIMP CEventClass::get_ParallelFiringTimeout(long* plTimeout)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(plTimeout);
        if (m_fields[EC_PARALLEL_FIRING_TIMEOUT].vt == VT_EMPTY) {
            *plTimeout = 0;
            return S_FALSE;
        }
        *plTimeout = m_fields[EC_PARALLEL_FIRING_TIMEOUT].lVal;
    ES_CATCH(hr)
    return hr;
}

// 76b8537f. The binary's bug, kept: it makes the field a VT_I4 but does not store lTimeout in it
// (after PropVariantClear its value is 0).
STDMETHODIMP CEventClass::put_ParallelFiringTimeout(long lTimeout)
{
    HRESULT hr = S_OK;
    ES_TRY
        PropVariantClear(&m_fields[EC_PARALLEL_FIRING_TIMEOUT]);
        m_fields[EC_PARALLEL_FIRING_TIMEOUT].vt = VT_I4;
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}
