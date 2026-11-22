//
// eventsystemobj.cpp: the event system object of tier 1 of COM+ Events, CEventSystem
// (tier1\eventsystemobj.cpp of the original tree; es.dll of XP SP1 76b85914-76b86546). See
// eventsystemobj.h.
//
// Reconstructed from the x86 es.dll of the SP1 CD; no tree has the source.
//

#include "es.h"
#include "utilities.h"
#include "security.h"
#include "enum.h"
#include "eventsystemobj.h"

// 76b8640a: the event system of tier 2 of the event system {26c409cc-...} (the class object of the
// EventSystem service, IEventSystemTier2Factory, at identify level, then the object at impersonate
// level, both with dynamic cloaking). A failure is es.dll's (it raises); *phr has it.
CEventSystem::CEventSystem(HRESULT* phr)
{
    m_pTier2 = NULL;
    m_pszEventSystemID = NULL;
    m_pTypeInfo = NULL;
    m_cRef = 0;
    m_fFromCatalog = FALSE;
    m_fCatalogFlag = FALSE;
    InterlockedIncrement(&g_cObjects);

    m_pszEventSystemID = EsStrDup(L"{26c409cc-ae86-11d1-b616-00805fc79216}");
    ES_CHECK_ALLOC(m_pszEventSystemID, ES_CAT_TIER1);

    IEventSystemTier2Factory* pFactory = NULL;
    *phr = CoGetClassObject(CLSID_EventSystemTier2, CLSCTX_LOCAL_SERVER, NULL,
                            IID_IEventSystemTier2Factory, (void**)&pFactory);
    if (FAILED(*phr))
        ES_FAIL_HR(*phr, ES_CAT_TIER1);

    CoSetProxyBlanket(pFactory, RPC_C_AUTHN_DEFAULT, RPC_C_AUTHZ_DEFAULT, NULL,
                      RPC_C_AUTHN_LEVEL_DEFAULT, RPC_C_IMP_LEVEL_IDENTIFY, NULL,
                      EOAC_DYNAMIC_CLOAKING);
    *phr = pFactory->CreateInstanceForUser(m_pszEventSystemID, IID_IEventSystemTier2,
                                           (IUnknown**)&m_pTier2);
    pFactory->Release();
    if (FAILED(*phr))
        ES_FAIL_HR(*phr, ES_CAT_TIER1);

    CoSetProxyBlanket(m_pTier2, RPC_C_AUTHN_DEFAULT, RPC_C_AUTHZ_DEFAULT, NULL,
                      RPC_C_AUTHN_LEVEL_DEFAULT, RPC_C_IMP_LEVEL_IMPERSONATE, NULL,
                      EOAC_DYNAMIC_CLOAKING);
}

// 76b85914
CEventSystem::~CEventSystem()
{
    if (m_pTier2 != NULL)
        m_pTier2->Release();
    if (m_pTypeInfo != NULL)
        m_pTypeInfo->Release();
    CoTaskMemFree(m_pszEventSystemID);
    InterlockedDecrement(&g_cObjects);
}

// 76b86502. (When the constructor fails the binary does not delete the new object.)
HRESULT CEventSystem::CreateInstance(REFIID riid, void** ppv)
{
    HRESULT hr = E_OUTOFMEMORY;

    CEventSystem* p = new CEventSystem(&hr);
    if (p == NULL || FAILED(hr))
        return hr;
    return p->QueryInterface(riid, ppv);
}

// ---- IUnknown ----------------------------------------------------------------------------------

// 76b8595b
STDMETHODIMP CEventSystem::QueryInterface(REFIID riid, void** ppv)
{
    if (ppv == NULL)
        return E_INVALIDARG;

    IUnknown* punk;
    if (riid == IID_IEventSystem || riid == IID_IUnknown || riid == IID_IDispatch ||
        riid == IID_IEventSystem2) {
        punk = static_cast<IEventSystem2*>(this);
    } else if (riid == IID_IEventSystemInitialize) {
        punk = static_cast<IEventSystemInitialize*>(this);
    } else if (riid == IID_ISupportErrorInfo) {
        punk = static_cast<ISupportErrorInfo*>(this);
    } else {
        *ppv = NULL;
        return E_NOINTERFACE;
    }
    *ppv = punk;
    punk->AddRef();
    return S_OK;
}

// 76b85a0b
STDMETHODIMP_(ULONG) CEventSystem::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

// 76b85f9e
STDMETHODIMP_(ULONG) CEventSystem::Release()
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

// ---- IDispatch: the type information of IEventSystem -------------------------------------------

// 76b85a38
STDMETHODIMP CEventSystem::GetTypeInfoCount(UINT* pctinfo)
{
    HRESULT hr = S_OK;
    ES_TRY
        if (pctinfo == NULL)
            return E_INVALIDARG;
        *pctinfo = 1;
    ES_CATCH(hr)
    return hr;
}

// 76b85a85
STDMETHODIMP CEventSystem::GetTypeInfo(UINT iTInfo, LCID lcid, ITypeInfo** ppTInfo)
{
    HRESULT hr = S_OK;
    ES_TRY
        if (ppTInfo == NULL)
            return E_INVALIDARG;
        *ppTInfo = NULL;
        if (iTInfo != 0)
            return DISP_E_BADINDEX;
        if (m_pTypeInfo == NULL) {
            hr = EsGetTypeInfoOfGuid(IID_IEventSystem, &m_pTypeInfo);
            if (FAILED(hr))
                return hr;
        }
        *ppTInfo = m_pTypeInfo;
        m_pTypeInfo->AddRef();
    ES_CATCH(hr)
    return hr;
}

// 76b85b04
STDMETHODIMP CEventSystem::GetIDsOfNames(REFIID riid, LPOLESTR* rgszNames, UINT cNames,
                                         LCID lcid, DISPID* rgDispId)
{
    HRESULT hr = S_OK;

    if (riid != IID_NULL)
        return DISP_E_UNKNOWNINTERFACE;

    ES_TRY
        if (m_pTypeInfo == NULL) {
            hr = EsGetTypeInfoOfGuid(IID_IEventSystem, &m_pTypeInfo);
            if (FAILED(hr))
                return hr;
        }
        hr = m_pTypeInfo->GetIDsOfNames(rgszNames, cNames, rgDispId);
    ES_CATCH(hr)
    return hr;
}

// 76b85b87
STDMETHODIMP CEventSystem::Invoke(DISPID dispIdMember, REFIID riid, LCID lcid, WORD wFlags,
                                  DISPPARAMS* pDispParams, VARIANT* pVarResult,
                                  EXCEPINFO* pExcepInfo, UINT* puArgErr)
{
    HRESULT hr = S_OK;

    if (riid != IID_NULL)
        return DISP_E_UNKNOWNINTERFACE;

    ES_TRY
        if (m_pTypeInfo == NULL) {
            hr = EsGetTypeInfoOfGuid(IID_IEventSystem, &m_pTypeInfo);
            if (FAILED(hr))
                return hr;
        }
        hr = m_pTypeInfo->Invoke(static_cast<IEventSystem2*>(this), dispIdMember, wFlags,
                                 pDispParams, pVarResult, pExcepInfo, puArgErr);
    ES_CATCH(hr)
    return hr;
}

// ---- IEventSystem ------------------------------------------------------------------------------

// 76b85dac: the error info of the thread, the message of the event message file of EventSystem
void __cdecl CEventSystem::ReportError(DWORD dwMessage, int cInserts, ...)
{
    WCHAR szMessageFile[0x104];
    WCHAR szMessage[0x800];
    ICreateErrorInfo* pCreateErrorInfo;
    IErrorInfo* pErrorInfo;
    HRESULT hr;

    memset(szMessageFile, 0, sizeof(szMessageFile));
    memset(szMessage, 0, sizeof(szMessage));

    if (!EsGetEventMessageFile(szMessageFile, sizeof(szMessageFile)))
        return;
    HMODULE hModule = LoadLibraryW(szMessageFile);
    if (hModule == NULL)
        return;

    va_list args;
    va_start(args, cInserts);
    DWORD cch = FormatMessageW(FORMAT_MESSAGE_FROM_HMODULE | FORMAT_MESSAGE_MAX_WIDTH_MASK,
                               hModule, dwMessage, 0, szMessage, 0x800, &args);
    va_end(args);
    FreeLibrary(hModule);
    if (cch != (DWORD)lstrlenW(szMessage))
        return;

    pCreateErrorInfo = NULL;
    pErrorInfo = NULL;
    __try {
        hr = CreateErrorInfo(&pCreateErrorInfo);
        if (FAILED(hr))
            __leave;
        hr = pCreateErrorInfo->SetGUID(IID_IEventSystem);
        if (FAILED(hr))
            __leave;
        hr = pCreateErrorInfo->SetSource(L"EventSystem.EventSystem");
        if (FAILED(hr))
            __leave;
        hr = pCreateErrorInfo->SetDescription(szMessage);
        if (FAILED(hr))
            __leave;
        hr = pCreateErrorInfo->QueryInterface(IID_IErrorInfo, (void**)&pErrorInfo);
        if (FAILED(hr))
            __leave;
        hr = SetErrorInfo(0, pErrorInfo);
    } __finally {
        if (pErrorInfo != NULL)
            pErrorInfo->Release();
        if (pCreateErrorInfo != NULL)
            pCreateErrorInfo->Release();
    }
}

// 76b85ff8: the objects of a query: a collection (the ProgIDs of the collections), else the first
// one (S_FALSE: none). The publishers are gone (HRESULT_FROM_WIN32(ERROR_NO_MORE_ITEMS)). A query
// that does not parse sets the error info of the thread (0xc000120c, with the position).
STDMETHODIMP CEventSystem::Query(BSTR progID, BSTR queryCriteria, int* errorIndex,
                                 IUnknown** ppInterface)
{
    if (queryCriteria == NULL || progID == NULL || queryCriteria[0] == 0)
        return E_INVALIDARG;

    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(ppInterface);
        InitOutParam(errorIndex);

        bool fCollection;
        ES_OBJECT_TYPE type;
        if (lstrcmpW(progID, L"EventSystem.EventSubscriptionCollection") == 0) {
            fCollection = true;
            type = ES_OBJECT_SUBSCRIPTION;
        } else if (lstrcmpW(progID, L"EventSystem.EventClass") == 0) {
            fCollection = false;
            type = ES_OBJECT_EVENTCLASS;
        } else if (lstrcmpW(progID, L"EventSystem.EventSubscription") == 0) {
            fCollection = false;
            type = ES_OBJECT_SUBSCRIPTION;
        } else if (lstrcmpW(progID, L"EventSystem.EventClassCollection") == 0) {
            fCollection = true;
            type = ES_OBJECT_EVENTCLASS;
        } else if (lstrcmpW(progID, L"EventSystem.EventPublisher") == 0 ||
                   lstrcmpW(progID, L"EventSystem.EventPublisherCollection") == 0) {
            return HRESULT_FROM_WIN32(ERROR_NO_MORE_ITEMS);
        } else {
            return E_INVALIDARG;
        }

        CEventObjectCollection* pColl = NULL;
        BYTE fAllUsers = (IsCallerAdministrator() != FALSE);
        hr = CEventObjectCollection::Create(type, queryCriteria, errorIndex, m_pTier2, FALSE,
                                            fAllUsers, &pColl);
        if (FAILED(hr)) {
            WCHAR szIndex[20];
            _itow(*errorIndex, szIndex, 10);
            ReportError(0xc000120c, 4, progID, queryCriteria, szIndex,
                        queryCriteria + *errorIndex);
            return hr;
        }

        if (fCollection) {
            *ppInterface = static_cast<IEventObjectCollection*>(pColl);
            hr = S_OK;
        } else {
            *ppInterface = pColl->FirstItem();
            pColl->Release();
            hr = (*ppInterface == NULL) ? S_FALSE : S_OK;
        }
    ES_CATCH(hr)
    return hr;
}

// 76b85c36: an event class or a subscription saves itself to tier 2 (its
// IEventSystemPersistable, by the name of its first method in estier2.idl, Load)
STDMETHODIMP CEventSystem::Store(BSTR ProgID, IUnknown* pInterface)
{
    if (ProgID == NULL || pInterface == NULL)
        return E_INVALIDARG;

    HRESULT hr = S_OK;
    ES_TRY
        IEventSystemPersistable* pPersistable = NULL;
        hr = pInterface->QueryInterface(IID_IEventSystemPersistable, (void**)&pPersistable);
        if (FAILED(hr))
            return E_INVALIDARG;
        hr = pPersistable->Load(ProgID, m_fFromCatalog, m_fCatalogFlag, m_pTier2);
        pPersistable->Release();
    ES_CATCH(hr)
    return hr;
}

// 76b86187: the objects of a query go from the store, all of them (the ProgIDs of the
// collections: EVENT_E_NOT_ALL_REMOVED when one fails, each failure logged, 0xc000120d) or the
// first one (its result). The publishers are gone (S_FALSE).
STDMETHODIMP CEventSystem::Remove(BSTR progID, BSTR queryCriteria, int* errorIndex)
{
    if (queryCriteria == NULL || progID == NULL || queryCriteria[0] == 0)
        return E_INVALIDARG;

    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(errorIndex);

        bool fCollection = false;
        ES_OBJECT_TYPE type;
        if (lstrcmpW(progID, L"EventSystem.EventSubscriptionCollection") == 0) {
            type = ES_OBJECT_SUBSCRIPTION;
            fCollection = true;
        } else if (lstrcmpW(progID, L"EventSystem.EventClass") == 0) {
            type = ES_OBJECT_EVENTCLASS;
        } else if (lstrcmpW(progID, L"EventSystem.EventSubscription") == 0) {
            type = ES_OBJECT_SUBSCRIPTION;
        } else if (lstrcmpW(progID, L"EventSystem.EventClassCollection") == 0) {
            type = ES_OBJECT_EVENTCLASS;
            fCollection = true;
        } else if (lstrcmpW(progID, L"EventSystem.EventPublisherCollection") == 0 ||
                   lstrcmpW(progID, L"EventSystem.EventPublisher") == 0) {
            return S_FALSE;
        } else {
            return E_INVALIDARG;
        }

        CEventObjectCollection* pColl = NULL;
        IEnumEventObject* pEnum = NULL;
        hr = CEventObjectCollection::CreateChecked(type, queryCriteria, errorIndex, m_pTier2,
                                                   FALSE, TRUE, m_fFromCatalog, &pColl);
        if (SUCCEEDED(hr)) {
            hr = pColl->get_NewEnum(&pEnum);
            pColl->Release();
        } else {
            WCHAR szIndex[20];
            _itow(*errorIndex, szIndex, 10);
            ReportError(0xc000120c, 4, progID, queryCriteria, szIndex,
                        queryCriteria + *errorIndex);
        }

        if (hr == S_OK) {
            int cFailed = 0;
            int cRemoved = 0;

            pEnum->Reset();
            for (;;) {
                IUnknown* punk = NULL;
                ULONG cFetched;
                hr = pEnum->Next(1, &punk, &cFetched);
                if (FAILED(hr))
                    break;
                if (hr == S_FALSE || cFetched != 1) {
                    hr = S_OK;
                    break;
                }
                cRemoved++;

                IEventSystemPersistable* pPersistable = NULL;
                hr = punk->QueryInterface(IID_IEventSystemPersistable, (void**)&pPersistable);
                if (FAILED(hr))
                    ES_FAIL_HR(hr, ES_CAT_TIER1);

                // (IEventSystemPersistable::Save, by its name in estier2.idl, is the removal)
                hr = pPersistable->Save(m_fFromCatalog, m_pTier2);
                if (FAILED(hr)) {
                    cFailed++;
                    BSTR bstrID = NULL;
                    pPersistable->GetID(&bstrID);
                    EsLogEventHr(ES_CAT_TIER1, 0xc000120d, hr, 2, progID, bstrID);
                    SysFreeString(bstrID);
                }
                pPersistable->Release();
                punk->Release();

                if (!fCollection)
                    break;
            }
            if (fCollection)
                hr = (cFailed != 0) ? EVENT_E_NOT_ALL_REMOVED : S_OK;
        }

        if (pEnum != NULL)
            pEnum->Release();
    ES_CATCH(hr)
    return hr;
}

// 76b85cde: the event class of the change notifications of the store
STDMETHODIMP CEventSystem::get_EventObjectChangeEventClassID(BSTR* pbstrEventClassID)
{
    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(pbstrEventClassID);

        LPOLESTR psz = NULL;
        hr = StringFromCLSID(CLSID_EventObjectChange, &psz);
        if (SUCCEEDED(hr))
            hr = AllocBstr(pbstrEventClassID, psz);
        CoTaskMemFree(psz);
    ES_CATCH(hr)
    return hr;
}

// 76b85c14
STDMETHODIMP CEventSystem::QueryS(BSTR progID, BSTR queryCriteria, IUnknown** ppInterface)
{
    int iErrorIndex = 0;
    return Query(progID, queryCriteria, &iErrorIndex, ppInterface);
}

// 76b85cbf
STDMETHODIMP CEventSystem::RemoveS(BSTR progID, BSTR queryCriteria)
{
    int iErrorIndex = 0;
    return Remove(progID, queryCriteria, &iErrorIndex);
}

// ---- IEventSystem2 -----------------------------------------------------------------------------

// 76b85d4b: version 2 (COM+ 1.5)
STDMETHODIMP CEventSystem::GetVersion(int* pnVersion)
{
    *pnVersion = 2;
    return S_OK;
}

// 76b85d5a: tier 2 checks all the transient subscribers (it drops those whose server is gone)
STDMETHODIMP CEventSystem::VerifyTransientSubscribers()
{
    if (m_pTier2 == NULL)
        return E_INVALIDARG;
    return m_pTier2->VerifyTransientSubscribers(L"ALL");
}

// ---- ISupportErrorInfo -------------------------------------------------------------------------

// 76b85d7a
STDMETHODIMP CEventSystem::InterfaceSupportsErrorInfo(REFIID riid)
{
    return (riid == IID_IEventSystem) ? S_OK : S_FALSE;
}

// ---- IEventSystemInitialize --------------------------------------------------------------------

// 76b85d94: the caller is the COM+ catalog (comadmin); fFlags goes with every Store to tier 2
STDMETHODIMP CEventSystem::SetCOMCatalogBehaviour(BOOL fFlags)
{
    m_fFromCatalog = TRUE;
    m_fCatalogFlag = (fFlags != FALSE);
    return S_OK;
}
