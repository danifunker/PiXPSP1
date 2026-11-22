//
// agent.cpp: the firing agent of COM+ Events (tier1\agent.cpp of the original tree; see agent.h).
//
// Reconstructed from es.dll of XP SP1 (76b7d045-76b81ec5; no tree has the source). The collection
// templates the file instantiates there (CList, CMap, CArray: 76b7e656-76b7e89a, 76b7fb8a-76b80380,
// 76b81652-76b816ff) are mfstempl.h's, used here; DestructElements of the interface entries and the
// hash of an IID are this file's specializations of them.
//
// Where the binary has __try in a function that also has objects with destructors (it was built
// without C++ exception handling; this port's compiler refuses that, C2712), the __try part is a
// function of its own here; each such place says so.
//

#include "es.h"
#include <malloc.h>      // _alloca
#include "agent.h"
#include "utilities.h"
#include "enum.h"
#include "workpool.h"

// The messages the agent reports (COMRes.dll's message table)
#define ES_MSG_AGENT_SUBSCRIBER_FAILED  0x80001102  // a subscriber failed or timed out (id, method)
#define ES_MSG_AGENT_MONIKER_FAILED     0x80001104  // the moniker of a subscriber (moniker, API)
#define ES_MSG_AGENT_TYPELIB_FAILED     0x80001107  // the type library of an event class
#define ES_MSG_AGENT_FILTER_FAILED      0xC000120F  // the multi-interface publisher filter
#define ES_MSG_AGENT_BAD_CRITERIA       0xC0001210  // the filter criteria of a subscription

// The names of this machine, for the machine name of a per-user subscription (76ba0388; made once,
// never freed)
static CMachineAddress* s_pMachineAddress;

// a call failed because the subscriber's process went away
static inline BOOL IsDisconnected(HRESULT hr)
{
    return hr == HRESULT_FROM_WIN32(RPC_S_SERVER_UNAVAILABLE) ||
           hr == HRESULT_FROM_WIN32(RPC_S_CALL_FAILED) ||
           hr == HRESULT_FROM_WIN32(RPC_S_CALL_FAILED_DNE) ||
           hr == RPC_E_DISCONNECTED;
}

// The release of a user object (a publisher filter) in a destructor, the binary's __try of
// 76b7d343 and 76b81d3e (a function of its own here: C2712, see the top)
static void ReleaseUserObject(IUnknown* punk, REFIID riid)
{
    HRESULT hr = S_OK;
    __try {
        if (punk != NULL)
            punk->Release();
    } __except (EsUserExceptionFilter(GetExceptionInformation(), ES_CAT_AGENT, riid, L"Release",
                                      &hr)) {
    }
}

// ---- the call frame walkers ---------------------------------------------------------------------

// 76b7d045
STDMETHODIMP CFrameWalker::QueryInterface(REFIID riid, void** ppv)
{
    if (ppv == NULL)
        return E_POINTER;
    *ppv = NULL;
    if (riid != IID_IUnknown && riid != IID_ICallFrameWalker)
        return E_NOINTERFACE;
    AddRef();
    *ppv = this;
    return S_OK;
}

// 76b8985c
STDMETHODIMP_(ULONG) CFrameWalker::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

// 76b7e8d9
STDMETHODIMP_(ULONG) CFrameWalker::Release()
{
    LONG cRef = InterlockedDecrement(&m_cRef);
    if (cRef == 0)
    {
        delete this;
        return 0;
    }
    return m_cRef;
}

// ---- the call as the rows of a query ------------------------------------------------------------

// 76b943d4 (es.dll's shared "return E_NOTIMPL")
STDMETHODIMP CCallFrameRow::QueryInterface(REFIID riid, void** ppv)
{
    return E_NOTIMPL;
}

// 76b9af83 (es.dll's shared "return 1")
STDMETHODIMP_(ULONG) CCallFrameRow::AddRef()
{
    return 1;
}

// 76b9af83
STDMETHODIMP_(ULONG) CCallFrameRow::Release()
{
    return 1;
}

// 76b7d099: the call is one row
STDMETHODIMP CCallFrameRow::MoveNext()
{
    if (m_fFirst)
    {
        m_fFirst = FALSE;
        return S_OK;
    }
    return S_FALSE;
}

// 76b7e956
STDMETHODIMP CCallFrameRow::Seek(ULONG iColumn, PROPVARIANT* pvarKey)
{
    return m_pMethod->CompareParam(m_pFrame, iColumn, QOP_EQ, pvarKey);
}

// 76b9afd6
STDMETHODIMP CCallFrameRow::Accept()
{
    m_fMatch = TRUE;
    return S_OK;
}

// 76b9afe3
STDMETHODIMP CCallFrameRow::Reject()
{
    m_fMatch = FALSE;
    return S_OK;
}

// 76b7e972: the call matches when every term holds
STDMETHODIMP CCallFrameRow::Evaluate(ULONG cTerms, QUERY_TERM* pTerms)
{
    HRESULT hr = S_OK;

    m_fMatch = TRUE;
    for (int i = 0; i < (int)cTerms; i++)
    {
        hr = m_pMethod->CompareParam(m_pFrame, pTerms[i].iColumn, pTerms[i].op,
                                     &pTerms[i].value);
        if (hr != S_OK)
        {
            m_fMatch = FALSE;
            break;
        }
    }
    return hr;
}

// 76b943d4
STDMETHODIMP CCallFrameRow::Unused(void* pv1, void* pv2)
{
    return E_NOTIMPL;
}

// ---- a method of an event interface ---------------------------------------------------------------

// 76b7d0b1: its name and its parameters from the interface's type information
CMethodInfo::CMethodInfo(int iFunc, CInterfaceInfo* pInfo, const IID* piid, ITypeInfo* pti)
    : m_lock(500)
{
    m_cRef = 1;
    m_bstrName = NULL;
    m_pFilter = NULL;
    m_piid = piid;
    m_pInfo = pInfo;
    m_pEnum = NULL;
    _paramInfo.numColumns = 0;
    _paramInfo.columns = NULL;

    FUNCDESC* pfd = NULL;
    HRESULT hr = pti->GetFuncDesc(iFunc, &pfd);
    if (FAILED(hr))
        ES_FAIL_HR(hr, ES_CAT_AGENT);

    _paramInfo.numColumns = pfd->cParams;
    UINT cNames = _paramInfo.numColumns + 1;
    BSTR* rgbstrNames = (BSTR*)_alloca(cNames * sizeof(BSTR));
    hr = pti->GetNames(pfd->memid, rgbstrNames, _paramInfo.numColumns + 1, &cNames);
    if (FAILED(hr))
        ES_FAIL_HR(hr, ES_CAT_AGENT);
    ES_ASSERT(cNames == (unsigned int)(_paramInfo.numColumns + 1), ES_CAT_AGENT);

    m_bstrName = rgbstrNames[0];
    _paramInfo.columns = (QUERY_COLUMN*)CoTaskMemAlloc(_paramInfo.numColumns * sizeof(QUERY_COLUMN));
    ES_CHECK_ALLOC(_paramInfo.columns, ES_CAT_AGENT);

    for (int i = 0; i < _paramInfo.numColumns; i++)
    {
        TYPEDESC* ptd = &pfd->lprgelemdescParam[i].tdesc;
        QUERY_COLUMN* pColumn = &_paramInfo.columns[i];
        BOOLEAN fFlag = FALSE;

        if (ptd->vt == VT_PTR)
        {
            ptd = ptd->lptdesc;
            fFlag = TRUE;
        }

        // a parameter without a name is "$n"
        LPCWSTR pszName = rgbstrNames[i + 1];
        WCHAR szName[12];
        if (pszName == NULL)
        {
            wsprintfW(szName, L"$%d", i + 1);
            pszName = szName;
        }
        pColumn->pszName = EsStrDup(pszName);
        pColumn->vt = ptd->vt;
        pColumn->dwFlags = QCOL_PARAM;
        if (fFlag)
            pColumn->dwFlags = QCOL_PARAM | QCOL_BYREF;

        // a GUID (a 16-byte record named GUID) is compared as a VT_CLSID
        if (ptd->vt == VT_USERDEFINED)
        {
            ITypeInfo* ptiRef = NULL;
            fFlag = TRUE;
            hr = pti->GetRefTypeInfo(ptd->hreftype, &ptiRef);
            if (FAILED(hr))
                ES_FAIL_HR(hr, ES_CAT_AGENT);

            TYPEATTR* pta = NULL;
            ptiRef->GetTypeAttr(&pta);
            if (pta->cbSizeInstance != sizeof(GUID) || pta->typekind != TKIND_RECORD)
                fFlag = FALSE;
            ptiRef->ReleaseTypeAttr(pta);

            if (fFlag)
            {
                BSTR bstrName = NULL;
                hr = ptiRef->GetDocumentation(MEMBERID_NIL, &bstrName, NULL, NULL, NULL);
                if (FAILED(hr))
                    ES_FAIL_HR(hr, ES_CAT_AGENT);
                if (lstrcmpW(bstrName, L"GUID") != 0)
                    fFlag = FALSE;
                SysFreeString(bstrName);
            }
            ptiRef->Release();
            if (fFlag)
                pColumn->vt = VT_CLSID;
        }
        SysFreeString(rgbstrNames[i + 1]);
    }

    pti->ReleaseFuncDesc(pfd);
}

// 76b7d343
CMethodInfo::~CMethodInfo()
{
    for (int i = 0; i < _paramInfo.numColumns; i++)
        CoTaskMemFree(_paramInfo.columns[i].pszName);
    CoTaskMemFree(_paramInfo.columns);
    SysFreeString(m_bstrName);
    ReleaseUserObject(m_pFilter, IID_IPublisherFilter);
    if (m_pEnum != NULL)
        m_pEnum->Release();
}

// the three outcomes of a comparison for the operators that hold with them
static inline HRESULT HrIfEqual(int op)
{
    return (op == QOP_EQ || op == QOP_LE || op == QOP_GE) ? S_OK : S_FALSE;
}
static inline HRESULT HrIfLess(int op)
{
    return (op == QOP_LT || op == QOP_LE || op == QOP_NE) ? S_OK : S_FALSE;
}
static inline HRESULT HrIfGreater(int op)
{
    return (op == QOP_GT || op == QOP_GE || op == QOP_NE) ? S_OK : S_FALSE;
}

// 76b7d402: the parameter is read from the call's stack and taken as a number (VT_I8: every
// integer type and VT_BOOL), a string (VT_LPWSTR: VT_BSTR and VT_LPWSTR) or a GUID (VT_CLSID).
// Note: an empty string compared with NULL satisfies =, <=, >=, != and > (the binary's).
HRESULT CMethodInfo::CompareParam(ICallFrame* pFrame, int iColumn, int op,
                                  PROPVARIANT* pvarValue)
{
    CALLFRAMEPARAMINFO info;
    memset(&info, 0, sizeof(info));
    pFrame->GetParamInfo(iColumn, &info);

    QUERY_COLUMN* pColumn = &_paramInfo.columns[iColumn];
    VARTYPE vt = pColumn->vt;
    BYTE* pb = (BYTE*)pFrame->GetStackLocation() + info.stackOffset;
    if (pColumn->dwFlags & QCOL_BYREF)
    {
        if (pb == NULL)
            vt = VT_EMPTY;
        else
            pb = *(BYTE**)pb;
    }

    VARTYPE vtKind;
    LONGLONG ll = 0;
    void* pv = NULL;
    switch (vt)
    {
    case VT_EMPTY:
        vtKind = VT_EMPTY;
        break;
    case VT_I1:
        ll = *(CHAR*)pb;
        vtKind = VT_I8;
        break;
    case VT_UI1:
        ll = *(BYTE*)pb;
        vtKind = VT_I8;
        break;
    case VT_I2:
        ll = *(SHORT*)pb;
        vtKind = VT_I8;
        break;
    case VT_UI2:
        ll = *(USHORT*)pb;
        vtKind = VT_I8;
        break;
    case VT_BOOL:
        // its 16 bits as they are (TRUE is 0xffff against a number)
        ll = *(USHORT*)pb;
        vtKind = VT_I8;
        break;
    case VT_I4:
    case VT_INT:
        ll = *(LONG*)pb;
        vtKind = VT_I8;
        break;
    case VT_UI4:
    case VT_UINT:
        ll = *(ULONG*)pb;
        vtKind = VT_I8;
        break;
    case VT_I8:
    case VT_UI8:
        ll = *(LONGLONG*)pb;
        vtKind = VT_I8;
        break;
    case VT_BSTR:
    case VT_LPWSTR:
        pv = *(LPWSTR*)pb;
        vtKind = VT_LPWSTR;
        break;
    case VT_CLSID:
        pv = pb;
        vtKind = VT_CLSID;
        break;
    default:
        return TYPE_E_TYPEMISMATCH;
    }

    HRESULT hr = S_FALSE;
    switch (pvarValue->vt)
    {
    case VT_EMPTY:
        if (vtKind == VT_EMPTY)
        {
            if (op == QOP_EQ || op == QOP_GE || op == QOP_LE)
                hr = S_OK;
        }
        else if (vtKind == VT_LPWSTR)
        {
            LPCWSTR psz = (LPCWSTR)pv;
            if ((psz == NULL || *psz == 0) && (op == QOP_EQ || op == QOP_LE || op == QOP_GE))
                hr = S_OK;
            else if (op == QOP_NE || op == QOP_GT || op == QOP_GE)
                hr = S_OK;
        }
        else if (op == QOP_NE)
        {
            hr = S_OK;
        }
        break;

    case VT_BOOL:
        if (vtKind == VT_I8)
        {
            SHORT s = (SHORT)ll;
            if (s == pvarValue->boolVal)
                hr = HrIfEqual(op);
            else if (s < pvarValue->boolVal)
                hr = HrIfLess(op);
            else
                hr = HrIfGreater(op);
        }
        break;

    case VT_I8:
        if (vtKind == VT_I8)
        {
            if (ll == pvarValue->hVal.QuadPart)
                hr = HrIfEqual(op);
            else if (ll < pvarValue->hVal.QuadPart)
                hr = HrIfLess(op);
            else
                hr = HrIfGreater(op);
        }
        break;

    case VT_LPWSTR:
        if (vtKind == VT_LPWSTR)
        {
            switch (CompareStringW(LOCALE_SYSTEM_DEFAULT, 0, (LPCWSTR)pv, -1,
                                   pvarValue->pwszVal, -1))
            {
            case CSTR_LESS_THAN:
                hr = HrIfLess(op);
                break;
            case CSTR_EQUAL:
                hr = HrIfEqual(op);
                break;
            case CSTR_GREATER_THAN:
                hr = HrIfGreater(op);
                break;
            default:
                return TYPE_E_TYPEMISMATCH;
            }
        }
        break;

    case VT_CLSID:
        if (vtKind == VT_CLSID)
        {
            BOOL fEqual = memcmp(pv, pvarValue->puuid, sizeof(GUID)) == 0;
            if (op == QOP_EQ)
                hr = fEqual ? S_OK : S_FALSE;
            else if (op == QOP_NE)
                hr = fEqual ? S_FALSE : S_OK;
            else
                return TYPE_E_TYPEMISMATCH;
        }
        break;

    default:
        return TYPE_E_TYPEMISMATCH;
    }
    return hr;
}

// 76b7d66d
HRESULT CMethodInfo::SetPublisherFilter(IPublisherFilter* pFilter)
{
    HRESULT hr = S_OK;
    LPCWSTR pszMethod = NULL;

    __try {
        pszMethod = L"Release";
        if (m_pFilter != NULL)
            m_pFilter->Release();
        m_pFilter = pFilter;
        pszMethod = L"AddRef";
        if (pFilter != NULL)
            pFilter->AddRef();
    } __except (EsUserExceptionFilter(GetExceptionInformation(), ES_CAT_AGENT,
                                      IID_IPublisherFilter, pszMethod, &hr)) {
    }
    return hr;
}

// 76b7d6d9: takes pEnum's reference
void CMethodInfo::SetSubscriptions(IEnumEventObject* pEnum)
{
    m_lock.Lock();
    if (m_pEnum != NULL)
        m_pEnum->Release();
    m_pEnum = pEnum;
    m_lock.Unlock();
}

// 76b7d707
HRESULT CMethodInfo::FireAll(CFiringControl* pFiring)
{
    IEventSubscription* pSub = NULL;
    ULONG cFetched;

    HRESULT hr = m_pEnum->Next(1, (IUnknown**)&pSub, &cFetched);
    if (FAILED(hr))
        return hr;
    while (hr != S_FALSE)
    {
        if (cFetched != 1)
            break;
        pFiring->FireSubscription(pSub);
        pSub->Release();
        hr = m_pEnum->Next(1, (IUnknown**)&pSub, &cFetched);
        if (FAILED(hr))
            return hr;
    }
    return S_OK;
}

// 76b7d76c
HRESULT CMethodInfo::PrepareToFire(IMultiInterfacePublisherFilter* pMultiFilter,
                                   ICallFrame* pFrame, CFiringControl* pFiring)
{
    HRESULT hr = S_OK;
    const IID* piid = NULL;
    LPCWSTR pszMethod = NULL;

    __try {
        IUnknown* pFilter;

        pszMethod = L"PrepareToFire";
        if (pMultiFilter != NULL)
        {
            piid = &IID_IMultiInterfacePublisherFilter;
            hr = pMultiFilter->PrepareToFire(*m_piid, m_bstrName, pFiring);
            pFilter = pMultiFilter;
        }
        else
        {
            piid = &IID_IPublisherFilter;
            hr = m_pFilter->PrepareToFire(m_bstrName, pFiring);
            pFilter = m_pFilter;
        }

        if (SUCCEEDED(hr))
        {
            // a filter that has the event interface gets the call as well
            IUnknown* pItf = NULL;
            pszMethod = L"QueryInterface";
            hr = pFilter->QueryInterface(*m_piid, (void**)&pItf);
            if (SUCCEEDED(hr))
            {
                piid = m_piid;
                pszMethod = m_bstrName;
                hr = pFrame->Invoke(pItf);
                pszMethod = L"Release";
                pItf->Release();
            }
            else if (hr == E_NOINTERFACE)
            {
                hr = S_OK;
            }
        }
    } __except (EsUserExceptionFilter(GetExceptionInformation(), ES_CAT_AGENT, *piid, pszMethod,
                                      &hr)) {
    }
    return hr;
}

// ---- an interface the agent implements: the methods, IUnknown and IDispatch ---------------------

// 76b7d853
CMethodInfo* CInterfaceInfo::FindMethod(LPCWSTR pszName)
{
    for (ULONG i = 0; i < m_cMethods; i++)
    {
        CMethodInfo* pMethod = m_ppMethods[i];
        if (lstrcmpW(pszName, pMethod->m_bstrName) == 0)
            return pMethod;
    }
    return NULL;
}

// 76b7d888
STDMETHODIMP CInterfaceInfo::QueryInterface(REFIID riid, void** ppv)
{
    if (ppv == NULL)
        return E_POINTER;
    InitOutParam(ppv);

    IUnknown* punk;
    if (riid == IID_ICallFrameEvents || riid == IID_IUnknown)
    {
        punk = static_cast<ICallFrameEvents*>(this);
    }
    else if (riid == IID_IDispatch)
    {
        punk = static_cast<IDispatch*>(this);
    }
    else
    {
        *ppv = NULL;
        return E_NOINTERFACE;
    }
    punk->AddRef();
    *ppv = punk;
    return S_OK;
}

// 76b9af83: the agent owns the object
STDMETHODIMP_(ULONG) CInterfaceInfo::AddRef()
{
    return 1;
}

// 76b9af83
STDMETHODIMP_(ULONG) CInterfaceInfo::Release()
{
    return 1;
}

// 76b7d901
STDMETHODIMP CInterfaceInfo::GetTypeInfoCount(UINT* pctinfo)
{
    if (pctinfo == NULL)
        return E_INVALIDARG;
    InitOutParam(pctinfo);
    *pctinfo = 1;
    return S_OK;
}

// 76b7d923
STDMETHODIMP CInterfaceInfo::GetTypeInfo(UINT iTInfo, LCID lcid, ITypeInfo** ppTInfo)
{
    if (ppTInfo == NULL)
        return E_INVALIDARG;
    InitOutParam(ppTInfo);
    if (iTInfo != 0)
        return DISP_E_BADINDEX;
    *ppTInfo = m_pTypeInfo;
    m_pTypeInfo->AddRef();
    return S_OK;
}

// 76b7d95f
STDMETHODIMP CInterfaceInfo::GetIDsOfNames(REFIID riid, LPOLESTR* rgszNames, UINT cNames,
                                           LCID lcid, DISPID* rgDispId)
{
    if (riid != IID_NULL)
        return DISP_E_UNKNOWNINTERFACE;
    InitOutParam(rgDispId);
    return m_pTypeInfo->GetIDsOfNames(rgszNames, cNames, rgDispId);
}

// 76b7d99f: the call through the interceptor's interface
STDMETHODIMP CInterfaceInfo::Invoke(DISPID dispIdMember, REFIID riid, LCID lcid, WORD wFlags,
                                    DISPPARAMS* pDispParams, VARIANT* pVarResult,
                                    EXCEPINFO* pExcepInfo, UINT* puArgErr)
{
    if (riid != IID_NULL)
        return DISP_E_UNKNOWNINTERFACE;
    return m_pTypeInfo->Invoke(m_pItf, dispIdMember, wFlags, pDispParams, pVarResult,
                               pExcepInfo, puArgErr);
}

// ---- the firing of one call -----------------------------------------------------------------------

// 76b80139
CFiringControl::CFiringControl(CMethodInfo* pMethod, CInterfaceInfo* pInterface,
                               ICallFrame* pFrame)
{
    m_pInterface = pInterface;
    m_pMethod = pMethod;
    m_cRef = 1;
    m_pTypeInfo = NULL;
    m_pFrame = pFrame;
    m_cFired = 0;
    m_cSucceeded = 0;
}

// 76b7d9e3
CFiringControl::~CFiringControl()
{
    if (m_pTypeInfo != NULL)
        m_pTypeInfo->Release();
}

// 76b7d9f7
HRESULT CFiringControl::Finish()
{
    if (m_cFired == 0)
        return EVENT_S_NOSUBSCRIBERS;
    if (m_cSucceeded == m_cFired)
        return S_OK;
    return m_cSucceeded != 0 ? EVENT_S_SOME_SUBSCRIBERS_FAILED : EVENT_E_ALL_SUBSCRIBERS_FAILED;
}

// 76b7da1d
STDMETHODIMP CFiringControl::QueryInterface(REFIID riid, void** ppv)
{
    if (ppv == NULL)
        return E_POINTER;

    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(ppv);
        if (riid == IID_IUnknown || riid == IID_IDispatch || riid == IID_IFiringControl)
        {
            AddRef();
            *ppv = this;
            hr = S_OK;
        }
        else
        {
            *ppv = NULL;
            hr = E_NOINTERFACE;
        }
    ES_CATCH(hr)
    return hr;
}

// 76b8985c
STDMETHODIMP_(ULONG) CFiringControl::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

// 76b7dab3
STDMETHODIMP_(ULONG) CFiringControl::Release()
{
    LONG cRef = InterlockedDecrement(&m_cRef);
    if (cRef == 0)
    {
        HRESULT hr = S_OK;
        ES_TRY
            delete this;
        ES_CATCH(hr)
        return 0;
    }
    return m_cRef;
}

// 76b7db0d
STDMETHODIMP CFiringControl::GetTypeInfoCount(UINT* pctinfo)
{
    HRESULT hr = S_OK;
    ES_TRY
        if (pctinfo == NULL)
            return E_INVALIDARG;
        InitOutParam(pctinfo);
        *pctinfo = 1;
    ES_CATCH(hr)
    return hr;
}

// 76b7db60
STDMETHODIMP CFiringControl::GetTypeInfo(UINT iTInfo, LCID lcid, ITypeInfo** ppTInfo)
{
    HRESULT hr = S_OK;
    ES_TRY
        if (ppTInfo == NULL)
            return E_INVALIDARG;
        InitOutParam(ppTInfo);
        if (iTInfo != 0)
            return DISP_E_BADINDEX;
        if (m_pTypeInfo == NULL)
        {
            hr = EsGetTypeInfoOfGuid(IID_IFiringControl, &m_pTypeInfo);
            if (FAILED(hr))
                return hr;
        }
        *ppTInfo = m_pTypeInfo;
        m_pTypeInfo->AddRef();
    ES_CATCH(hr)
    return hr;
}

// 76b7dbe3
STDMETHODIMP CFiringControl::GetIDsOfNames(REFIID riid, LPOLESTR* rgszNames, UINT cNames,
                                           LCID lcid, DISPID* rgDispId)
{
    HRESULT hr = S_OK;
    ES_TRY
        if (riid != IID_NULL)
            return DISP_E_UNKNOWNINTERFACE;
        InitOutParam(rgDispId);
        if (m_pTypeInfo == NULL)
        {
            hr = EsGetTypeInfoOfGuid(IID_IFiringControl, &m_pTypeInfo);
            if (FAILED(hr))
                return hr;
        }
        hr = m_pTypeInfo->GetIDsOfNames(rgszNames, cNames, rgDispId);
    ES_CATCH(hr)
    return hr;
}

// 76b7dc6e
STDMETHODIMP CFiringControl::Invoke(DISPID dispIdMember, REFIID riid, LCID lcid, WORD wFlags,
                                    DISPPARAMS* pDispParams, VARIANT* pVarResult,
                                    EXCEPINFO* pExcepInfo, UINT* puArgErr)
{
    HRESULT hr = S_OK;
    ES_TRY
        if (riid != IID_NULL)
            return DISP_E_UNKNOWNINTERFACE;
        if (m_pTypeInfo == NULL)
        {
            hr = EsGetTypeInfoOfGuid(IID_IFiringControl, &m_pTypeInfo);
            if (FAILED(hr))
                return hr;
        }
        hr = m_pTypeInfo->Invoke(this, dispIdMember, wFlags, pDispParams, pVarResult,
                                 pExcepInfo, puArgErr);
    ES_CATCH(hr)
    return hr;
}

// 76b7dcfb: the method by name, its parameters from the call. Note: the parameters are those of
// m_pFrame, the publisher's call, also when the subscriber is fired in parallel with a copy (the
// binary's); and when a parameter cannot be read, the variants cleared are the first ones of the
// array, not those filled (from the end) (the binary's).
HRESULT CFiringControl::InvokeDispatch(IDispatch* pDispatch)
{
    LCID lcid = GetUserDefaultLCID();
    LPOLESTR pszName = m_pMethod->m_bstrName;
    DISPID dispid;

    HRESULT hr = pDispatch->GetIDsOfNames(IID_NULL, &pszName, 1, lcid, &dispid);
    if (FAILED(hr))
        return hr;

    CALLFRAMEINFO info;
    hr = m_pFrame->GetInfo(&info);
    if (FAILED(hr))
        return hr;

    ULONG cParams = info.cParams;
    VARIANT* rgvar = (VARIANT*)_alloca(cParams * sizeof(VARIANT));
    ULONG i;
    for (i = 0; i < cParams; i++)
    {
        VARIANT* pvar = &rgvar[cParams - i - 1];
        VariantInit(pvar);
        hr = m_pFrame->GetParam(i, pvar);
        if (FAILED(hr))
            goto cleanup;
    }
    {
        DISPPARAMS dp = { rgvar, NULL, cParams, 0 };
        hr = pDispatch->Invoke(dispid, IID_NULL, lcid, DISPATCH_METHOD, &dp, NULL, NULL, NULL);
    }

cleanup:
    for (ULONG j = 0; j < i; j++)
        VariantClear(&rgvar[j]);
    return hr;
}

// ---- a subscription fired in parallel -------------------------------------------------------------

// 76b7ddee
CParallelFireItem::~CParallelFireItem()
{
    m_pSub->Release();
}

// 76b7de12
STDMETHODIMP CParallelFireItem::QueryInterface(REFIID riid, void** ppv)
{
    return ppv == NULL ? E_POINTER : E_NOTIMPL;
}

// the report of a subscriber still firing when the firing is over (the binary's __try of 76b7de41,
// a function of its own here: C2712, see the top)
static void LogParallelTimeout(CParallelFireItem* pItem)
{
    IEventSubscription3* pSub3 = NULL;
    BSTR bstrPartitionID = NULL;
    BSTR bstrApplicationID = NULL;
    BSTR bstrID = NULL;

    __try {
        HRESULT hr = pItem->m_pSub->QueryInterface(IID_IEventSubscription3, (void**)&pSub3);
        if (FAILED(hr))
            ES_FAIL_HR(hr, ES_CAT_AGENT);
        hr = pSub3->get_SubscriberPartitionID(&bstrPartitionID);
        if (FAILED(hr))
            ES_FAIL_HR(hr, ES_CAT_AGENT);
        hr = pSub3->get_SubscriberApplicationID(&bstrApplicationID);
        if (FAILED(hr))
            ES_FAIL_HR(hr, ES_CAT_AGENT);
        hr = pItem->m_pSub->get_SubscriptionID(&bstrID);
        if (FAILED(hr))
            ES_FAIL_HR(hr, ES_CAT_AGENT);
        // the partition and application are read but not reported (the binary's)
        LPCWSTR pszMethod = pItem->m_pFiring->m_pMethod->m_bstrName;
        EsLogEventHr(ES_CAT_AGENT, ES_MSG_AGENT_SUBSCRIBER_FAILED, HRESULT_FROM_WIN32(ERROR_TIMEOUT),
                     2, bstrID, pszMethod);
    } __finally {
        if (pSub3 != NULL)
            pSub3->Release();
        SysFreeString(bstrID);
        SysFreeString(bstrPartitionID);
        SysFreeString(bstrApplicationID);
    }
}

// 76b7de41: a subscriber still firing gets its call cancelled (and is reported); the item no
// longer counts for the firing
void STDMETHODCALLTYPE CParallelFireItem::Detach(CParallelFireItem* pItem)
{
    CLock lock(&pItem->m_lock);

    if (pItem->_dwThreadId != 0)
    {
        CoCancelCall(pItem->_dwThreadId, 0);
        LogParallelTimeout(pItem);
    }
    pItem->_psubsOutstanding = NULL;
    pItem->_psuccesses = NULL;
    pItem->_allSubscriptionsFired = NULL;
}

// ---- the agent: IDispatch of IEventControl, IUnknown, the simple properties ----------------------

// 76b7df8d
STDMETHODIMP CAgent::GetTypeInfoCount(UINT* pctinfo)
{
    HRESULT hr = S_OK;
    ES_TRY
        if (pctinfo == NULL)
            return E_INVALIDARG;
        *pctinfo = 1;
    ES_CATCH(hr)
    return hr;
}

// 76b7dfda
STDMETHODIMP CAgent::GetTypeInfo(UINT iTInfo, LCID lcid, ITypeInfo** ppTInfo)
{
    HRESULT hr = S_OK;
    ES_TRY
        if (ppTInfo == NULL)
            return E_INVALIDARG;
        *ppTInfo = NULL;
        if (iTInfo != 0)
            return DISP_E_BADINDEX;
        if (m_pTypeInfo == NULL)
        {
            hr = EsGetTypeInfoOfGuid(IID_IEventControl, &m_pTypeInfo);
            if (FAILED(hr))
                return hr;
        }
        *ppTInfo = m_pTypeInfo;
        m_pTypeInfo->AddRef();
    ES_CATCH(hr)
    return hr;
}

// 76b7e059
STDMETHODIMP CAgent::GetIDsOfNames(REFIID riid, LPOLESTR* rgszNames, UINT cNames, LCID lcid,
                                   DISPID* rgDispId)
{
    HRESULT hr = S_OK;
    ES_TRY
        if (riid != IID_NULL)
            return DISP_E_UNKNOWNINTERFACE;
        if (m_pTypeInfo == NULL)
        {
            hr = EsGetTypeInfoOfGuid(IID_IEventControl, &m_pTypeInfo);
            if (FAILED(hr))
                return hr;
        }
        hr = m_pTypeInfo->GetIDsOfNames(rgszNames, cNames, rgDispId);
    ES_CATCH(hr)
    return hr;
}

// 76b7e0dc
STDMETHODIMP CAgent::Invoke(DISPID dispIdMember, REFIID riid, LCID lcid, WORD wFlags,
                            DISPPARAMS* pDispParams, VARIANT* pVarResult, EXCEPINFO* pExcepInfo,
                            UINT* puArgErr)
{
    HRESULT hr = S_OK;
    ES_TRY
        if (riid != IID_NULL)
            return DISP_E_UNKNOWNINTERFACE;
        if (m_pTypeInfo == NULL)
        {
            hr = EsGetTypeInfoOfGuid(IID_IEventControl, &m_pTypeInfo);
            if (FAILED(hr))
                return hr;
        }
        hr = m_pTypeInfo->Invoke(static_cast<IEventControl*>(this), dispIdMember, wFlags,
                                 pDispParams, pVarResult, pExcepInfo, puArgErr);
    ES_CATCH(hr)
    return hr;
}

// 76b7e172: IMultiInterfaceEventControl::GetSubscriptions of the interface of the method (the
// first method when none is named)
STDMETHODIMP CAgent::GetSubscriptions(BSTR methodName, BSTR optionalCriteria,
                                      int* optionalErrorIndex,
                                      IEventObjectCollection** ppCollection)
{
    CInterfaceInfo* pInfo = m_ppInterfaces[0];
    CMethodInfo* pMethod;

    if (methodName != NULL)
    {
        pMethod = pInfo->FindMethod(methodName);
        if (pMethod == NULL)
            return E_INVALIDARG;
    }
    else
    {
        pMethod = pInfo->m_ppMethods[0];
    }
    return static_cast<IMultiInterfaceEventControl*>(this)->GetSubscriptions(*pMethod->m_piid,
                     methodName, optionalCriteria, optionalErrorIndex, ppCollection);
}

// 76b7e1bc
STDMETHODIMP CAgent::QueryInterface(REFIID riid, void** ppv)
{
    return m_punkOuter->QueryInterface(riid, ppv);
}

// 76b7e1d3
STDMETHODIMP_(ULONG) CAgent::AddRef()
{
    return m_punkOuter->AddRef();
}

// 76b7e1e3
STDMETHODIMP_(ULONG) CAgent::Release()
{
    return m_punkOuter->Release();
}

// 76b7e1f3
STDMETHODIMP_(ULONG) CAgent::CInnerUnknown::AddRef()
{
    return CONTAINING_RECORD(this, CAgent, m_inner)->InnerAddRef();
}

// 76b8681f (es.dll's shared AddRef of a count at +8)
ULONG STDMETHODCALLTYPE CAgent::InnerAddRef()
{
    return InterlockedIncrement(&m_cRef);
}

// 76b7e203
STDMETHODIMP CAgent::SetMultiInterfacePublisherFilter(IMultiInterfacePublisherFilter* classFilter)
{
    HRESULT hr = S_OK;
    LPCWSTR pszMethod = NULL;

    __try {
        pszMethod = L"Release";
        if (m_pMultiFilter != NULL)
            m_pMultiFilter->Release();
        m_pMultiFilter = classFilter;
        pszMethod = L"AddRef";
        if (classFilter != NULL)
            classFilter->AddRef();
    } __except (EsUserExceptionFilter(GetExceptionInformation(), ES_CAT_AGENT,
                                      IID_IMultiInterfacePublisherFilter, pszMethod, &hr)) {
    }
    return hr;
}

// 76b7e273
STDMETHODIMP CAgent::get_AllowInprocActivation(BOOL* pfAllowInprocActivation)
{
    if (pfAllowInprocActivation == NULL)
        return E_POINTER;
    *pfAllowInprocActivation = m_fAllowInprocActivation;
    return S_OK;
}

// 76b7e294
STDMETHODIMP CAgent::put_AllowInprocActivation(BOOL fAllowInprocActivation)
{
    m_fAllowInprocActivation = fAllowInprocActivation != FALSE;
    return S_OK;
}

// 76b7e2ae
STDMETHODIMP CAgent::get_FireInParallel(BOOL* pfFireInParallel)
{
    if (pfFireInParallel == NULL)
        return E_POINTER;
    *pfFireInParallel = m_fFireInParallel;
    return S_OK;
}

// 76b7e2d1
STDMETHODIMP CAgent::put_FireInParallel(BOOL fFireInParallel)
{
    m_fFireInParallel = fFireInParallel != FALSE;
    return S_OK;
}

// ---- the walkers of a parallel firing -------------------------------------------------------------

// 76b7e2ed
STDMETHODIMP CGitUnmarshalWalker::OnWalkInterface(REFIID iid, PVOID* ppvInterface, BOOL fIn,
                                                  BOOL fOut)
{
    CParallelFireItem* pItem = (CParallelFireItem*)m_pv;
    IUnknown* punk = NULL;

    HRESULT hr = pItem->m_pFiring->m_pGIT->GetInterfaceFromGlobal(
                     (DWORD)(DWORD_PTR)*ppvInterface, iid, (void**)&punk);
    if (SUCCEEDED(hr))
    {
        *ppvInterface = punk;
        pItem->m_cUnmarshaled++;
    }
    return hr;
}

// 76b7e32d
STDMETHODIMP CGitReleaseWalker::OnWalkInterface(REFIID iid, PVOID* ppvInterface, BOOL fIn,
                                                BOOL fOut)
{
    CParallelFireItem* pItem = (CParallelFireItem*)m_pv;

    if (pItem->m_cUnmarshaled > 0)
    {
        ((IUnknown*)*ppvInterface)->Release();
        pItem->m_cUnmarshaled--;
    }
    return S_OK;
}

// ---- helpers --------------------------------------------------------------------------------------

// 76b7e353: the IID of the interface of *ppti; a dual dispinterface is replaced by its interface
static void STDMETHODCALLTYPE GetInterfaceTypeInfo(ITypeInfo** ppti, GUID* piid)
{
    TYPEATTR* pta = NULL;
    HRESULT hr = (*ppti)->GetTypeAttr(&pta);
    if (FAILED(hr))
        ES_FAIL_HR(hr, ES_CAT_AGENT);

    *piid = pta->guid;
    WORD wTypeFlags = pta->wTypeFlags;
    TYPEKIND typekind = pta->typekind;
    (*ppti)->ReleaseTypeAttr(pta);

    if ((wTypeFlags & TYPEFLAG_FDUAL) && typekind == TKIND_DISPATCH)
    {
        HREFTYPE href;
        ITypeInfo* pti = NULL;
        hr = (*ppti)->GetRefTypeOfImplType((UINT)-1, &href);
        if (FAILED(hr))
            ES_FAIL_HR(hr, ES_CAT_AGENT);
        hr = (*ppti)->GetRefTypeInfo(href, &pti);
        if (SUCCEEDED(hr))
        {
            TYPEATTR* refTypeAttr = NULL;
            hr = pti->GetTypeAttr(&refTypeAttr);
            if (FAILED(hr))
                ES_FAIL_HR(hr, ES_CAT_AGENT);
            ES_ASSERT(refTypeAttr->typekind == TKIND_INTERFACE, ES_CAT_AGENT);
            pti->ReleaseTypeAttr(refTypeAttr);
        }
        // Note: when GetRefTypeInfo fails, *ppti becomes NULL (the binary's)
        (*ppti)->Release();
        *ppti = pti;
    }
}

// 76b7e451: the security of the calls to a subscriber
static void STDMETHODCALLTYPE SetProxyBlanket(IUnknown* punk)
{
    if (punk != NULL)
        CoSetProxyBlanket(punk, RPC_C_AUTHN_DEFAULT, RPC_C_AUTHZ_DEFAULT, COLE_DEFAULT_PRINCIPAL,
                          RPC_C_AUTHN_LEVEL_DEFAULT, RPC_C_IMP_LEVEL_IDENTIFY,
                          COLE_DEFAULT_AUTHINFO, EOAC_DEFAULT);
}

// 76b7e475: the subscriber of a subscription went away: the event system checks its transient
// subscriptions (IEventSystemTier2::VerifyTransientSubscribers gets the subscription's
// partitioned key; the store is asked for by its id, CreateInstanceForUser's string)
static void STDMETHODCALLTYPE VerifyTransientSubscriber(IEventSubscription* pSub)
{
    BSTR bstrID = NULL;
    BSTR bstrPartitionID = NULL;
    BSTR bstrApplicationID = NULL;
    IEventSubscription3* pSub3 = NULL;
    IEventSystemTier2Factory* pFactory = NULL;
    IEventSystemTier2* pTier2 = NULL;

    ES_CHECK_PTR(pSub, ES_CAT_AGENT);
    __try {
        HRESULT hr = CoGetClassObject(CLSID_EventSystemTier2, CLSCTX_LOCAL_SERVER, NULL,
                                      IID_IEventSystemTier2Factory, (void**)&pFactory);
        if (FAILED(hr))
            ES_FAIL_HR(hr, ES_CAT_AGENT);
        CoSetProxyBlanket(pFactory, RPC_C_AUTHN_DEFAULT, RPC_C_AUTHZ_DEFAULT, NULL,
                          RPC_C_AUTHN_LEVEL_DEFAULT, RPC_C_IMP_LEVEL_IDENTIFY, NULL,
                          EOAC_DYNAMIC_CLOAKING);
        hr = pFactory->CreateInstanceForUser(L"{26c409cc-ae86-11d1-b616-00805fc79216}",
                                             IID_IEventSystemTier2, (IUnknown**)&pTier2);
        pFactory->Release();
        pFactory = NULL;
        if (FAILED(hr))
            ES_FAIL_HR(hr, ES_CAT_AGENT);
        CoSetProxyBlanket(pTier2, RPC_C_AUTHN_DEFAULT, RPC_C_AUTHZ_DEFAULT, NULL,
                          RPC_C_AUTHN_LEVEL_DEFAULT, RPC_C_IMP_LEVEL_IMPERSONATE, NULL,
                          EOAC_DYNAMIC_CLOAKING);

        hr = pSub->QueryInterface(IID_IEventSubscription3, (void**)&pSub3);
        if (SUCCEEDED(hr))
        {
            hr = pSub->get_SubscriptionID(&bstrID);
            if (FAILED(hr))
                ES_FAIL_HR(hr, ES_CAT_AGENT);
            hr = pSub3->get_SubscriberPartitionID(&bstrPartitionID);
            if (FAILED(hr))
                ES_FAIL_HR(hr, ES_CAT_AGENT);
            hr = pSub3->get_SubscriberApplicationID(&bstrApplicationID);
            if (FAILED(hr))
                ES_FAIL_HR(hr, ES_CAT_AGENT);

            WCHAR szKey[ES_PARTITIONED_ID_CCH];
            EsMakePartitionedID(bstrID, bstrPartitionID, bstrApplicationID, szKey);
            hr = pTier2->VerifyTransientSubscribers(szKey);
            if (FAILED(hr))
                ES_FAIL_HR(hr, ES_CAT_AGENT);
        }
    } __finally {
        SysFreeString(bstrID);
        SysFreeString(bstrPartitionID);
        SysFreeString(bstrApplicationID);
        if (pSub3 != NULL)
            pSub3->Release();
        if (pFactory != NULL)
            pFactory->Release();
        if (pTier2 != NULL)
            pTier2->Release();
    }
}

// ---- an interface the agent implements: construction, the agent's controls ----------------------

// 76b7e9bc: the interceptor's interface is kept without a reference (it is the agent's: the
// interceptor is aggregated by the agent)
CInterfaceInfo::CInterfaceInfo(IUnknown* punkInterceptor, REFIID iid, ITypeInfo* pti,
                               CAgent* pAgent)
{
    m_pAgent = pAgent;
    m_pItf = NULL;
    m_cMethods = 0;
    m_iFirstMethod = 0;
    m_ppMethods = NULL;
    m_punkInterceptor = punkInterceptor;
    m_iid = iid;
    m_pTypeInfo = pti;
    pti->AddRef();

    HRESULT hr = punkInterceptor->QueryInterface(iid, (void**)&m_pItf);
    if (FAILED(hr))
        ES_FAIL_HR(hr, ES_CAT_AGENT);
    ULONG refs = m_pItf->Release();
    ES_ASSERT(refs != 0, ES_CAT_AGENT);
}

// 76b7ea62
CInterfaceInfo::~CInterfaceInfo()
{
    m_pTypeInfo->Release();
    if (m_punkInterceptor != NULL)
        m_punkInterceptor->Release();
    for (ULONG i = 0; i < m_cMethods; i++)
    {
        CMethodInfo* pMethod = m_ppMethods[i];
        if (--pMethod->m_cRef == 0)
            delete pMethod;
    }
    CoTaskMemFree(m_ppMethods);
}

// 76b7eab3
HRESULT CInterfaceInfo::SetPublisherFilter(BSTR bstrMethodName, IPublisherFilter* pFilter)
{
    HRESULT hr = S_OK;
    ES_TRY
        if (bstrMethodName != NULL && *bstrMethodName != 0)
        {
            CMethodInfo* pMethod = FindMethod(bstrMethodName);
            if (pMethod == NULL)
                return E_INVALIDARG;
            pMethod->SetPublisherFilter(pFilter);
        }
        else
        {
            for (ULONG i = 0; i < m_cMethods; i++)
                m_ppMethods[i]->SetPublisherFilter(pFilter);
        }
    ES_CATCH(hr)
    return hr;
}

// 76b7eb31: the subscriptions of the criteria become those the method (or every method) fires to
HRESULT CInterfaceInfo::SetDefaultQuery(IMultiInterfaceEventControl* pControl,
                                        BSTR bstrMethodName, BSTR bstrCriteria,
                                        int* piErrorIndex)
{
    HRESULT hr = S_OK;
    IEventObjectCollection* pColl = NULL;

    __try {
        // Note: the interface's IID is that of the first method when a method is named, and of
        // the method "named" NULL (none) when none is (the binary's)
        CMethodInfo* pMethod = bstrMethodName != NULL ? m_ppMethods[0] : FindMethod(bstrMethodName);
        if (pMethod == NULL)
            return E_INVALIDARG;
        const IID* piid = pMethod->m_piid;

        hr = pControl->GetSubscriptions(*piid, bstrMethodName, bstrCriteria, piErrorIndex, &pColl);
        if (pColl != NULL)
        {
            IEnumEventObject* pEnum = NULL;
            if (bstrMethodName != NULL && *bstrMethodName != 0)
            {
                CMethodInfo* pNamed = FindMethod(bstrMethodName);
                if (pNamed == NULL)
                {
                    hr = E_INVALIDARG;
                }
                else
                {
                    hr = pColl->get_NewEnum(&pEnum);
                    if (SUCCEEDED(hr))
                        pNamed->SetSubscriptions(pEnum);
                }
            }
            else
            {
                for (ULONG i = 0; i < m_cMethods; i++)
                {
                    hr = pColl->get_NewEnum(&pEnum);
                    if (FAILED(hr))
                        break;
                    m_ppMethods[i]->SetSubscriptions(pEnum);
                }
            }
        }
    } __finally {
        if (pColl != NULL)
            pColl->Release();
    }
    return hr;
}

// ---- the firing of one call: the subscriber ------------------------------------------------------

// the report of a subscription whose filter criteria do not parse (the binary's __try of 76b7ec4f,
// a function of its own here: FilterSubscription has the parser on its stack, C2712)
static void LogBadCriteria(HRESULT hr, BSTR bstrCriteria, int iErrorIndex, IEventSubscription* pSub)
{
    IEventSubscription3* pSub3 = NULL;
    BSTR bstrID = NULL;
    BSTR bstrPartitionID = NULL;
    BSTR bstrApplicationID = NULL;
    LPWSTR pszKey = (LPWSTR)_alloca(ES_PARTITIONED_ID_CCH * sizeof(WCHAR));
    WCHAR szIndex[10];

    _itow(iErrorIndex, szIndex, 10);
    HRESULT hr2 = pSub->QueryInterface(IID_IEventSubscription3, (void**)&pSub3);
    if (hr2 == E_NOINTERFACE)
    {
        hr2 = S_OK;
        pSub3 = NULL;
    }
    if (FAILED(hr2))
        ES_FAIL_HR(hr2, ES_CAT_AGENT);

    __try {
        hr2 = pSub->get_SubscriptionID(&bstrID);
        if (FAILED(hr2))
            ES_FAIL_HR(hr2, ES_CAT_AGENT);

        LPCWSTR pszID;
        if (pSub3 != NULL)
        {
            hr2 = pSub3->get_SubscriberPartitionID(&bstrPartitionID);
            if (FAILED(hr2))
                ES_FAIL_HR(hr2, ES_CAT_AGENT);
            hr2 = pSub3->get_SubscriberApplicationID(&bstrApplicationID);
            if (FAILED(hr2))
                ES_FAIL_HR(hr2, ES_CAT_AGENT);
            EsMakePartitionedID(bstrID, bstrPartitionID, bstrApplicationID, pszKey);
            pszID = pszKey;
        }
        else
        {
            pszID = bstrID;
        }
        EsLogEventHr(ES_CAT_AGENT, ES_MSG_AGENT_BAD_CRITERIA, hr, 4, pszID, bstrCriteria, szIndex,
                     bstrCriteria + iErrorIndex);
    } __finally {
        if (pSub3 != NULL)
            pSub3->Release();
        SysFreeString(bstrID);
        SysFreeString(bstrPartitionID);
        SysFreeString(bstrApplicationID);
    }
}

// 76b7ec4f: the subscription's filter criteria evaluated on the parameters of the call; criteria
// that do not parse are reported and fail
HRESULT CFiringControl::FilterSubscription(BSTR bstrCriteria, IEventSubscription* pSub)
{
    CQueryParser parser;
    IQuery* pQuery = NULL;
    int iErrorIndex = 0;

    HRESULT hr = parser.Parse(&m_pMethod->_paramInfo, bstrCriteria, &pQuery, &iErrorIndex);
    if (hr == EVENT_E_QUERYSYNTAX || hr == EVENT_E_QUERYFIELD || hr == TYPE_E_TYPEMISMATCH)
        LogBadCriteria(hr, bstrCriteria, iErrorIndex, pSub);
    else if (FAILED(hr))
        ES_FAIL_HR(hr, ES_CAT_AGENT);

    if (SUCCEEDED(hr))
    {
        CCallFrameRow row(m_pFrame, m_pMethod);
        hr = pQuery->Evaluate(&row);
        if (pQuery != NULL)
            pQuery->Release();
        if (SUCCEEDED(hr))
            hr = row.m_fMatch ? S_OK : S_FALSE;
    }
    return hr;
}

// 76b7ee5a: the object of the moniker; its interface of the method, or IDispatch
HRESULT CFiringControl::BindMoniker(LPCWSTR pszMoniker, DWORD dwClsContext,
                                    COSERVERINFO* pServerInfo, IUnknown** ppSubscriber,
                                    BOOLEAN* pfDispatch)
{
    BIND_OPTS2 bo;
    memset(&bo, 0, sizeof(bo));
    bo.cbStruct = sizeof(bo);
    bo.dwClassContext = dwClsContext;
    bo.pServerInfo = pServerInfo;

    IUnknown* punk = NULL;
    HRESULT hr = CoGetObject(pszMoniker, (BIND_OPTS*)&bo, IID_IUnknown, (void**)&punk);
    if (punk != NULL)
    {
        SetProxyBlanket(punk);
        hr = punk->QueryInterface(*m_pMethod->m_piid, (void**)ppSubscriber);
        if (SUCCEEDED(hr))
        {
            *pfDispatch = FALSE;
        }
        else
        {
            hr = punk->QueryInterface(IID_IDispatch, (void**)ppSubscriber);
            if (SUCCEEDED(hr))
                *pfDispatch = TRUE;
            else
                EsLogEventHr(ES_CAT_AGENT, ES_MSG_AGENT_MONIKER_FAILED, hr, 2, pszMoniker,
                             L"CoGetObject");
        }
        SetProxyBlanket(*ppSubscriber);
        punk->Release();
    }
    else if (FAILED(hr))
    {
        EsLogEventHr(ES_CAT_AGENT, ES_MSG_AGENT_MONIKER_FAILED, hr, 2, pszMoniker, L"CoGetObject");
    }
    return hr;
}

// 76b7ef3c: the subscriber is the subscription's interface, else the object of its moniker, else
// a new object of its CLSID in its partition (and in its owner's session for a per-user one of a
// logged-on user on this machine); the call is invoked on it (through IDispatch when it has only
// that). A failure of the subscriber is reported; a subscriber whose process went away makes the
// event system check its transient subscriptions.
HRESULT CFiringControl::InvokeSubscriber(IEventSubscription* pSub, ICallFrame* pFrame)
{
    HRESULT hr = S_OK;
    LPCWSTR pszMethod = NULL;
    IUnknown* pSubscriber = NULL;
    BOOLEAN fDispatch = FALSE;
    IUnknown* punk = NULL;
    BSTR bstrMoniker = NULL;
    BSTR bstrPartitionID = NULL;
    BSTR bstrMachine = NULL;
    BSTR bstrOwnerSID = NULL;
    IEventSubscription3* pSub3 = NULL;
    BOOL fFailed = FALSE;
    BOOL fValidSession = FALSE;
    DWORD dwSessionId = (DWORD)-1;

    hr = pSub->get_SubscriberInterface(&punk);
    if (IsDisconnected(hr))
        VerifyTransientSubscriber(pSub);

    if (punk != NULL)
    {
        __try {
            pszMethod = L"QueryInterface";
            SetProxyBlanket(punk);
            hr = punk->QueryInterface(*m_pMethod->m_piid, (void**)&pSubscriber);
            if (FAILED(hr))
            {
                if (IsDisconnected(hr))
                    VerifyTransientSubscriber(pSub);
                hr = punk->QueryInterface(IID_IDispatch, (void**)&pSubscriber);
                if (SUCCEEDED(hr))
                    fDispatch = TRUE;
                else if (IsDisconnected(hr))
                    VerifyTransientSubscriber(pSub);
                else
                    fFailed = TRUE;
            }
            SetProxyBlanket(pSubscriber);
            pszMethod = L"Release";
            punk->Release();
        } __except (EsUserExceptionFilter(GetExceptionInformation(), ES_CAT_AGENT, IID_IUnknown,
                                          pszMethod, &hr)) {
        }
    }
    else
    {
        pSub->get_MachineName(&bstrMachine);
        pSub->QueryInterface(IID_IEventSubscription3, (void**)&pSub3);

        DWORD dwClsContext = CLSCTX_INPROC_SERVER | CLSCTX_INPROC_HANDLER | CLSCTX_LOCAL_SERVER |
                             CLSCTX_REMOTE_SERVER;
        if (!m_pInterface->m_pAgent->m_fAllowInprocActivation)
            dwClsContext = CLSCTX_INPROC_HANDLER | CLSCTX_LOCAL_SERVER | CLSCTX_REMOTE_SERVER;

        COSERVERINFO* pServerInfo = NULL;
        COSERVERINFO si;
        if (bstrMachine != NULL)
        {
            si.dwReserved1 = 0;
            si.pwszName = bstrMachine;
            si.pAuthInfo = NULL;
            si.dwReserved2 = 0;
            pServerInfo = &si;
        }

        if (pSub3 != NULL)
            pSub3->get_SubscriberMoniker(&bstrMoniker);
        if (bstrMoniker != NULL)
        {
            hr = BindMoniker(bstrMoniker, dwClsContext, pServerInfo, &pSubscriber, &fDispatch);
        }
        else
        {
            pSub->get_SubscriberCLSID(&bstrMoniker);
            if (bstrMoniker == NULL)
            {
                hr = E_INVALIDARG;
                goto invoke;
            }

            // the partition: the global one when there is none
            if (pSub3 != NULL)
                pSub3->get_SubscriberPartitionID(&bstrPartitionID);
            if (bstrPartitionID == NULL)
            {
                WCHAR sz[40];
                StringFromGUID2(GUID_DefaultAppPartition, sz, 40);
                bstrPartitionID = SysAllocString(sz);
            }
            else
            {
                GUID guid;
                hr = CLSIDFromString(bstrPartitionID, &guid);
                if (guid == GUID_NULL)
                {
                    SysFreeString(bstrPartitionID);
                    WCHAR sz[40];
                    StringFromGUID2(GUID_DefaultAppPartition, sz, 40);
                    bstrPartitionID = SysAllocString(sz);
                }
            }
            if (bstrPartitionID == NULL)
                hr = E_OUTOFMEMORY;
            if (FAILED(hr))
                goto invoke;

            // a per-user subscription on this machine: its owner's session
            BOOL fPerUser = FALSE;
            BOOL fLocal = TRUE;
            pSub->get_PerUser(&fPerUser);
            if (fPerUser)
            {
                if (bstrMachine != NULL)
                {
                    if (s_pMachineAddress == NULL)
                        s_pMachineAddress = new CMachineAddress();
                    if (!s_pMachineAddress->IsLocal(bstrMachine))
                        fLocal = FALSE;
                }
                if (fLocal)
                {
                    pSub->get_OwnerSID(&bstrOwnerSID);
                    hr = EsGetUserSessionId(bstrOwnerSID, &fValidSession, &dwSessionId);
                    if (FAILED(hr))
                        fFailed = TRUE;
                }
            }
            if (FAILED(hr))
                goto invoke;

            WCHAR szMoniker[256];
            szMoniker[0] = 0;
            if (fValidSession)
            {
                WCHAR szSession[30];
                _itow(dwSessionId, szSession, 10);
                wcscat(szMoniker, L"session:");
                wcscat(szMoniker, szSession);
                wcscat(szMoniker, L"!");
            }
            wcscat(szMoniker, L"partition:");
            wcscat(szMoniker, bstrPartitionID);
            wcscat(szMoniker, L"!new:");
            wcscat(szMoniker, bstrMoniker);
            hr = BindMoniker(szMoniker, dwClsContext, pServerInfo, &pSubscriber, &fDispatch);
        }
    }

invoke:
    if (pSubscriber != NULL)
    {
        __try {
            pszMethod = m_pMethod->m_bstrName;
            if (fDispatch)
            {
                hr = InvokeDispatch((IDispatch*)pSubscriber);
                if (IsDisconnected(hr))
                    VerifyTransientSubscriber(pSub);
                else if (FAILED(hr))
                    fFailed = TRUE;
            }
            else
            {
                hr = pFrame->Invoke(pSubscriber);
                if (SUCCEEDED(hr))
                    hr = pFrame->GetReturnValue();
                if (IsDisconnected(hr))
                    VerifyTransientSubscriber(pSub);
                else if (FAILED(hr) && hr != RPC_E_CALL_CANCELED)
                    fFailed = TRUE;
            }
            pszMethod = L"Release";
            pSubscriber->Release();
            pSubscriber = NULL;
        } __except (EsUserExceptionFilter(GetExceptionInformation(), ES_CAT_AGENT,
                                          m_pInterface->m_iid, pszMethod, &hr)) {
        }
    }

    if (fFailed)
    {
        ES_ASSERT(((HRESULT)(hr)<0), ES_CAT_AGENT);

        BSTR bstrID = NULL;
        BSTR bstrSubPartitionID = NULL;
        BSTR bstrSubApplicationID = NULL;
        LPWSTR pszKey = (LPWSTR)_alloca(ES_PARTITIONED_ID_CCH * sizeof(WCHAR));
        IEventSubscription3* pSub3Log = NULL;

        HRESULT hr2 = pSub->QueryInterface(IID_IEventSubscription3, (void**)&pSub3Log);
        if (hr2 == E_NOINTERFACE)
        {
            hr2 = S_OK;
            pSub3Log = NULL;
        }
        if (FAILED(hr2))
            ES_FAIL_HR(hr2, ES_CAT_AGENT);

        __try {
            hr2 = pSub->get_SubscriptionID(&bstrID);
            if (FAILED(hr2))
                ES_FAIL_HR(hr2, ES_CAT_AGENT);

            LPCWSTR pszID;
            if (pSub3Log != NULL)
            {
                hr2 = pSub3Log->get_SubscriberPartitionID(&bstrSubPartitionID);
                if (FAILED(hr2))
                    ES_FAIL_HR(hr2, ES_CAT_AGENT);
                hr2 = pSub3Log->get_SubscriberApplicationID(&bstrSubApplicationID);
                if (FAILED(hr2))
                    ES_FAIL_HR(hr2, ES_CAT_AGENT);
                EsMakePartitionedID(bstrID, bstrSubPartitionID, bstrSubApplicationID, pszKey);
                pszID = pszKey;
            }
            else
            {
                pszID = bstrID;
            }
            LPCWSTR pszMethodName = m_pMethod->m_bstrName;
            EsLogEventHr(ES_CAT_AGENT, ES_MSG_AGENT_SUBSCRIBER_FAILED, hr, 2, pszID,
                         pszMethodName);
        } __finally {
            if (pSub3Log != NULL)
                pSub3Log->Release();
            SysFreeString(bstrID);
            SysFreeString(bstrSubPartitionID);
            SysFreeString(bstrSubApplicationID);
        }
    }

    if (pSubscriber != NULL)
        pSubscriber->Release();
    if (pSub3 != NULL)
        pSub3->Release();
    SysFreeString(bstrOwnerSID);
    SysFreeString(bstrMachine);
    SysFreeString(bstrMoniker);
    SysFreeString(bstrPartitionID);
    return hr;
}

// ---- in sequence ----------------------------------------------------------------------------------

// 76b7f602: an enabled subscription whose criteria the call satisfies
STDMETHODIMP CSequentialFiring::FireSubscription(IEventSubscription* pSub)
{
    HRESULT hr = S_OK;
    ES_TRY
        BOOL fEnabled;
        hr = pSub->get_Enabled(&fEnabled);
        if (FAILED(hr))
            ES_FAIL_HR(hr, ES_CAT_AGENT);
        if (!fEnabled)
            return S_FALSE;

        IEventSubscription2* pSub2 = NULL;
        pSub->QueryInterface(IID_IEventSubscription2, (void**)&pSub2);
        if (pSub2 != NULL)
        {
            BSTR bstrCriteria = NULL;
            pSub2->get_FilterCriteria(&bstrCriteria);
            pSub2->Release();
            if (bstrCriteria != NULL)
            {
                // Note: the released pSub2 is what the report of bad criteria uses (the
                // binary's; pSub still holds the object)
                hr = FilterSubscription(bstrCriteria, pSub2);
                SysFreeString(bstrCriteria);
                if (hr != S_OK)
                    return S_FALSE;
            }
        }

        m_cFired++;
        hr = InvokeSubscriber(pSub, m_pFrame);
    ES_CATCH(hr)
    if (SUCCEEDED(hr))
        m_cSucceeded++;
    return hr;
}

// ---- in parallel: one subscription ----------------------------------------------------------------

// 76b7f6e6: the item gets its own copy of the call, whose interfaces are the cookies of the
// firing's global interface table
CParallelFireItem::CParallelFireItem(CParallelFiring* pFiring, IEventSubscription* pSub,
                                     ICallFrame* pFrame, LONG* psuccesses,
                                     LONG* psubsOutstanding, HANDLE hAllSubscriptionsFired)
    : m_lock(500)
{
    m_cRef = 1;
    m_pFiring = pFiring;
    m_pSub = pSub;
    m_pFrame = NULL;
    _psuccesses = psuccesses;
    _psubsOutstanding = psubsOutstanding;
    _allSubscriptionsFired = hAllSubscriptionsFired;
    m_iCookie = 0;
    m_cUnmarshaled = 0;
    _dwThreadId = 0;

    CGitCookieWalker* pCookieWalker = new CGitCookieWalker(this);
    ES_CHECK_PTR(pCookieWalker, ES_CAT_AGENT);
    ICallFrameWalker* pWalker = NULL;
    HRESULT hr = pCookieWalker->QueryInterface(IID_ICallFrameWalker, (void**)&pWalker);
    if (FAILED(hr))
        ES_FAIL_HR(hr, ES_CAT_AGENT);
    ES_CHECK_PTR(pWalker, ES_CAT_AGENT);

    hr = pFrame->Copy(CALLFRAME_COPY_NESTED, pWalker, &m_pFrame);
    pWalker->Release();
    if (FAILED(hr))
        ES_FAIL_HR(hr, ES_CAT_AGENT);
    m_pSub->AddRef();
}

// 76b8985c
STDMETHODIMP_(ULONG) CParallelFireItem::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

// 76b7f7e6
STDMETHODIMP_(ULONG) CParallelFireItem::Release()
{
    LONG cRef = InterlockedDecrement(&m_cRef);
    if (cRef == 0)
    {
        ES_ASSERT(0 == _psubsOutstanding, ES_CAT_AGENT);
        ES_ASSERT(0 == _psuccesses, ES_CAT_AGENT);
        ES_ASSERT(0 == _allSubscriptionsFired, ES_CAT_AGENT);
        ES_ASSERT(0 == _dwThreadId, ES_CAT_AGENT);
        delete this;
        return 0;
    }
    return m_cRef;
}

// 76b7f872: on a worker thread: the interfaces of the copy unmarshaled, the subscriber fired (its
// call cancellable, unless the firing is already over), the copy freed, the firing told
STDMETHODIMP CParallelFireItem::Work()
{
    HRESULT hr = S_OK;
    HRESULT hrFire = S_OK;
    ICallFrameWalker* pWalker = NULL;
    BOOL fCancelEnabled = FALSE;

    m_lock.Lock();
    _dwThreadId = GetCurrentThreadId();
    LONG* psubsOutstanding = _psubsOutstanding;
    m_lock.Unlock();

    __try {
        __try {
            CGitUnmarshalWalker* pUnmarshalWalker = new CGitUnmarshalWalker(this);
            ES_CHECK_PTR(pUnmarshalWalker, ES_CAT_AGENT);
            hr = pUnmarshalWalker->QueryInterface(IID_ICallFrameWalker, (void**)&pWalker);
            if (FAILED(hr))
                ES_FAIL_HR(hr, ES_CAT_AGENT);
            ES_CHECK_PTR(pWalker, ES_CAT_AGENT);

            hr = m_pFrame->WalkFrame(CALLFRAME_WALK_IN | CALLFRAME_WALK_INOUT, pWalker);
            pWalker->Release();
            pWalker = NULL;
            if (SUCCEEDED(hr) && psubsOutstanding != NULL)
            {
                hrFire = CoEnableCallCancellation(NULL);
                if (SUCCEEDED(hrFire))
                {
                    fCancelEnabled = TRUE;
                    hrFire = m_pFiring->InvokeSubscriber(m_pSub, m_pFrame);
                }
            }
        } __finally {
            if (fCancelEnabled)
                CoDisableCallCancellation(NULL);
            if (pWalker != NULL)
                pWalker->Release();

            CGitReleaseWalker* pReleaseWalker = new CGitReleaseWalker(this);
            if (pReleaseWalker == NULL ||
                FAILED(hr = pReleaseWalker->QueryInterface(IID_ICallFrameWalker, (void**)&pWalker)))
                pWalker = NULL;
            hr = m_pFrame->Free(NULL, NULL, NULL, CALLFRAME_FREE_ALL, pWalker, CALLFRAME_NULL_ALL);
            if (pWalker != NULL)
                pWalker->Release();
            m_pFrame->Release();

            m_lock.Lock();
            __try {
                _dwThreadId = 0;
                if (_psubsOutstanding != NULL)
                {
                    ES_ASSERT(0 != _psuccesses, ES_CAT_AGENT);
                    ES_ASSERT(0 != _allSubscriptionsFired, ES_CAT_AGENT);
                    if (SUCCEEDED(hrFire))
                        InterlockedIncrement(_psuccesses);
                    if (InterlockedDecrement(_psubsOutstanding) == 0)
                        SetEvent(_allSubscriptionsFired);
                }
            } __finally {
                m_lock.Unlock();
            }
        }
    } __except (EsExceptionFilter(GetExceptionInformation(), &hr)) {
    }
    return S_OK;
}

// ---- the agent: IEventControl --------------------------------------------------------------------

// 76b7fab8
STDMETHODIMP CAgent::SetPublisherFilter(BSTR methodName, IPublisherFilter* pPublisherFilter)
{
    HRESULT hr = S_OK;
    ES_TRY
        hr = m_ppInterfaces[0]->SetPublisherFilter(methodName, pPublisherFilter);
    ES_CATCH(hr)
    return hr;
}

// 76b7fb03
STDMETHODIMP CAgent::SetDefaultQuery(BSTR methodName, BSTR criteria, int* errorIndex)
{
    if (criteria == NULL || *criteria == 0)
        return E_INVALIDARG;

    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(errorIndex);
        hr = m_ppInterfaces[0]->SetDefaultQuery(static_cast<IMultiInterfaceEventControl*>(this),
                                                methodName, criteria, errorIndex);
    ES_CATCH(hr)
    return hr;
}

// ---- an interface entry ---------------------------------------------------------------------------

// 76b7fb8a
void CInterfaceEntry::GetIIDs(const IID** rgpiid)
{
    int i = 0;
    for (POSITION pos = m_derived.GetHeadPosition(); pos != NULL; )
        rgpiid[i++] = &m_derived.GetNext(pos)->m_iid;
    rgpiid[i] = &m_iid;
}

// 76b8018b. Note: the binary adds the first entry of the chain once for each entry of the chain
// (pDerived->pEntry, not p->pEntry).
void CInterfaceEntry::AddDerived(INTERFACE_CHAIN* pDerived)
{
    for (INTERFACE_CHAIN* p = pDerived; p != NULL; p = p->pNext)
    {
        pDerived->pEntry->AddRef();
        m_derived.AddTail(pDerived->pEntry);
    }
}

// 76b80ef9
CInterfaceEntry::CInterfaceEntry(CInterfaceInfo* pInfo, REFIID iid, INTERFACE_CHAIN* pDerived)
    : m_derived(10)
{
    m_cRef = 1;
    m_pInfo = pInfo;
    m_iid = iid;
    m_cMethods = 0;
    AddDerived(pDerived);
}

// 76b81652
template<> void DestructElements<CInterfaceEntry*>(CInterfaceEntry** pElements, INT_PTR nCount)
{
    for (INT_PTR i = 0; i < nCount; i++)
        pElements[i]->Release();
}

// ---- in parallel ----------------------------------------------------------------------------------

// 76b801b4
STDMETHODIMP CGitCookieWalker::OnWalkInterface(REFIID iid, PVOID* ppvInterface, BOOL fIn,
                                               BOOL fOut)
{
    CParallelFireItem* pItem = (CParallelFireItem*)m_pv;

    *ppvInterface = (PVOID)(DWORD_PTR)pItem->m_pFiring->m_cookies.ElementAt(pItem->m_iCookie);
    pItem->m_iCookie++;
    return S_OK;
}

// 76b803c3: the interfaces of the publisher's call go to the global interface table
CParallelFiring::CParallelFiring(CMethodInfo* pMethod, CInterfaceInfo* pInterface,
                                 ICallFrame* pFrame)
    : CFiringControl(pMethod, pInterface, pFrame), m_items(10)
{
    m_cOutstanding = 0;
    m_hAllFired = NULL;
    m_cCookies = 0;
    m_pGIT = NULL;

    HRESULT hr = CoCreateInstance(CLSID_StdGlobalInterfaceTable, NULL, CLSCTX_ALL,
                                  IID_IGlobalInterfaceTable, (void**)&m_pGIT);
    if (FAILED(hr))
        ES_FAIL_HR(hr, ES_CAT_AGENT);

    CGitRegisterWalker* pRegisterWalker = new CGitRegisterWalker(this);
    ES_CHECK_PTR(pRegisterWalker, ES_CAT_AGENT);
    ICallFrameWalker* pWalker = NULL;
    hr = pRegisterWalker->QueryInterface(IID_ICallFrameWalker, (void**)&pWalker);
    if (FAILED(hr))
        ES_FAIL_HR(hr, ES_CAT_AGENT);
    ES_CHECK_PTR(pWalker, ES_CAT_AGENT);

    hr = pFrame->WalkFrame(CALLFRAME_WALK_IN | CALLFRAME_WALK_INOUT, pWalker);
    pWalker->Release();
    if (FAILED(hr))
        ES_FAIL_HR(hr, ES_CAT_AGENT);
}

// 76b804d8
CParallelFiring::~CParallelFiring()
{
    if (m_hAllFired != NULL)
    {
        if (!CloseHandle(m_hAllFired))
            ES_FAIL_WIN32("CloseHandle", ES_CAT_AGENT);
        m_hAllFired = NULL;
    }
    ES_CHECK_PTR(m_pGIT, ES_CAT_AGENT);
    for (int i = 0; i < m_cCookies; i++)
    {
        HRESULT hr = m_pGIT->RevokeInterfaceFromGlobal(m_cookies[i]);
        if (FAILED(hr))
            ES_FAIL_HR(hr, ES_CAT_AGENT);
    }
    m_pGIT->Release();
}

// 76b80582
HRESULT CParallelFiring::Finish()
{
    for (POSITION pos = m_items.GetHeadPosition(); pos != NULL; )
    {
        HRESULT hr = QueueToWorkPool(m_items.GetNext(pos));
        if (FAILED(hr))
            ES_FAIL_HR(hr, ES_CAT_AGENT);
    }

    DWORD dwTimeout = m_pInterface->m_pAgent->m_dwParallelFiringTimeout;
    if (dwTimeout == 0)
        dwTimeout = INFINITE;
    if (m_hAllFired != NULL)
    {
        DWORD dw = WaitForSingleObject(m_hAllFired, dwTimeout);
        if (dw != WAIT_OBJECT_0 && dw != WAIT_TIMEOUT)
            ES_FAIL_WIN32("WaitForSingleObject", ES_CAT_AGENT);
    }

    while (m_items.GetCount() != 0)
    {
        CParallelFireItem* pItem = m_items.RemoveHead();
        CParallelFireItem::Detach(pItem);
        pItem->Release();
    }
    return CFiringControl::Finish();
}

// 76b80641: an enabled subscription whose criteria the call satisfies becomes an item
STDMETHODIMP CParallelFiring::FireSubscription(IEventSubscription* pSub)
{
    HRESULT hr = S_OK;
    ES_TRY
        BOOL fEnabled;
        hr = pSub->get_Enabled(&fEnabled);
        if (FAILED(hr))
            ES_FAIL_HR(hr, ES_CAT_AGENT);
        if (!fEnabled)
            return S_FALSE;

        IEventSubscription2* pSub2 = NULL;
        pSub->QueryInterface(IID_IEventSubscription2, (void**)&pSub2);
        if (pSub2 != NULL)
        {
            BSTR bstrCriteria = NULL;
            pSub2->get_FilterCriteria(&bstrCriteria);
            pSub2->Release();
            if (bstrCriteria != NULL)
            {
                // Note: the released pSub2 (the binary's; pSub still holds the object)
                hr = FilterSubscription(bstrCriteria, pSub2);
                SysFreeString(bstrCriteria);
                if (hr != S_OK)
                    return S_FALSE;
            }
        }

        if (m_hAllFired == NULL)
        {
            m_hAllFired = CreateEventW(NULL, TRUE, FALSE, NULL);
            if (m_hAllFired == NULL)
                ES_FAIL_WIN32("CreateEvent", ES_CAT_AGENT);
        }
        m_cFired++;
        CParallelFireItem* pItem = new CParallelFireItem(this, pSub, m_pFrame, &m_cSucceeded,
                                                         &m_cOutstanding, m_hAllFired);
        ES_CHECK_ALLOC(pItem, ES_CAT_AGENT);
        m_items.AddTail(pItem);
        m_cOutstanding++;
    ES_CATCH(hr)
    return hr;
}

// ---- the agent: the interfaces and the subscriptions ---------------------------------------------

// 76b8078c
CInterfaceEntry* CAgent::FindInterface(REFIID riid)
{
    CInterfaceEntry* pEntry = NULL;
    m_mapInterfaces.Lookup(riid, pEntry);
    return pEntry;
}

// 76b807aa
HRESULT STDMETHODCALLTYPE CAgent::InnerQueryInterface(REFIID riid, void** ppv)
{
    if (ppv == NULL)
        return E_POINTER;

    HRESULT hr = S_OK;
    ES_TRY
        IUnknown* punk = NULL;
        InitOutParam(ppv);
        if (riid == IID_IUnknown)
        {
            punk = &m_inner;
        }
        else if (riid == IID_IMultiInterfaceEventControl)
        {
            punk = static_cast<IMultiInterfaceEventControl*>(this);
        }
        else if (riid == IID_IEventControl)
        {
            punk = static_cast<IEventControl*>(this);
        }
        else
        {
            CInterfaceEntry* pEntry = FindInterface(riid);
            if (pEntry == NULL)
                return E_NOINTERFACE;
            punk = pEntry->m_pInfo->m_pItf;
        }
        ES_CHECK_PTR(punk, ES_CAT_AGENT);
        punk->AddRef();
        *ppv = punk;
        hr = S_OK;
    ES_CATCH(hr)
    return hr;
}

// 76b80894
STDMETHODIMP CAgent::CInnerUnknown::QueryInterface(REFIID riid, void** ppv)
{
    return CONTAINING_RECORD(this, CAgent, m_inner)->InnerQueryInterface(riid, ppv);
}

// 76b808ac: the subscriptions of the interface (and of those derived from it) of the event class
// (or of any) and the publisher (or of any), and of the method (or of any), in the event class's
// partition; or those of optionalCriteria in that partition. The collection is live: the agent
// has tier 2 notify it of the changes.
STDMETHODIMP CAgent::GetSubscriptions(REFIID eventIID, BSTR bstrMethodName,
                                      BSTR optionalCriteria, int* optionalErrorIndex,
                                      IEventObjectCollection** ppCollection)
{
    HRESULT hr = S_OK;
    ULONG cbPrefix = 0;
    int cchPrefix = 0;
    BOOL fPartitionNotNull = TRUE;
    LPWSTR pszCriteria = optionalCriteria;

    ES_TRY
        InitOutParam(ppCollection);
        CInterfaceEntry* pEntry = FindInterface(eventIID);
        if (pEntry == NULL)
            return E_NOINTERFACE;

        // the partition: the event class's (a partition of its own), or the global one and none
        WCHAR szPrefix[144];
        BOOL fPartitioned;
        if (m_clsidEventClass == CLSID_EventObjectChange ||
            m_clsidEventClass == CLSID_EventObjectChange2)
        {
            fPartitioned = FALSE;
        }
        else
        {
            ULONG cch;
            fPartitionNotNull = m_guidPartition != GUID_NULL;
            if (m_guidPartition != GUID_DefaultAppPartition && m_guidPartition != GUID_NULL)
            {
                fPartitioned = TRUE;
                cch = 71;
                szPrefix[0] = 0;
                lstrcatW(szPrefix, L"(EventClassPartitionID='");
                lstrcatW(szPrefix, m_bstrPartitionID);
                lstrcatW(szPrefix, L"') AND ");
            }
            else
            {
                WCHAR szOther[40] = { 0 };
                fPartitioned = FALSE;
                StringFromGUID2(m_guidPartition == GUID_NULL ? GUID_DefaultAppPartition : GUID_NULL,
                                szOther, 39);
                cch = 142;
                szPrefix[0] = 0;
                lstrcatW(szPrefix, L"((EventClassPartitionID='");
                lstrcatW(szPrefix, m_bstrPartitionID);
                lstrcatW(szPrefix, L"') OR ");
                lstrcatW(szPrefix, L"(EventClassPartitionID='");
                lstrcatW(szPrefix, szOther);
                lstrcatW(szPrefix, L"')) AND ");
            }
            cchPrefix = lstrlenW(szPrefix);
            cbPrefix = cch * sizeof(WCHAR);
        }

        // the criteria (after a count of its characters, as a BSTR has its length)
        if (optionalCriteria != NULL && *optionalCriteria != 0)
        {
            if (cbPrefix != 0)
            {
                ULONG cb = (lstrlenW(optionalCriteria) + 1) * sizeof(WCHAR);
                BYTE* pb = (BYTE*)_alloca(cbPrefix + cb + sizeof(int));
                pszCriteria = (LPWSTR)(pb + sizeof(int));
                lstrcpyW(pszCriteria, szPrefix);
                lstrcatW(pszCriteria, optionalCriteria);
                *(int*)pb = lstrlenW(pszCriteria);
            }
        }
        else
        {
            if (bstrMethodName != NULL && pEntry->m_pInfo->FindMethod(bstrMethodName) == NULL)
                return E_INVALIDARG;

            int cIIDs = (int)pEntry->m_derived.GetCount() + 1;
            const IID** rgpiid = (const IID**)_alloca(cIIDs * sizeof(const IID*));
            pEntry->GetIIDs(rgpiid);

            ULONG cch = 0x38;
            if (m_bstrPublisherID != NULL)
                cch = lstrlenW(m_bstrPublisherID) + 0x4a;
            cch += 0x18;
            cch += cIIDs * 0x2b;
            cch += 0x29;
            cch += 0x14;
            cch += cIIDs * 0x2b;
            if (bstrMethodName != NULL)
                cch += lstrlenW(bstrMethodName) + 0x1a;
            ULONG cb = cch * sizeof(WCHAR);
            BYTE* pb = (BYTE*)_alloca(cbPrefix + cb + sizeof(int));
            pszCriteria = (LPWSTR)(pb + sizeof(int));

            if (cbPrefix != 0)
            {
                lstrcpyW(pszCriteria, szPrefix);
                lstrcatW(pszCriteria, L"(((EventClassID=");
            }
            else
            {
                lstrcpyW(pszCriteria, L"(((EventClassID=");
            }
            lstrcatW(pszCriteria, m_bstrEventClassID);
            if (m_bstrPublisherID != NULL)
            {
                lstrcatW(pszCriteria, L" | PublisherID='");
                lstrcatW(pszCriteria, m_bstrPublisherID);
                lstrcatW(pszCriteria, L"'");
            }
            lstrcatW(pszCriteria, L") & InterfaceID=(null");
            for (int i = 0; i < cIIDs; i++)
            {
                WCHAR szIID[40];
                hr = StringFromGUID2(*rgpiid[i], szIID, 39);
                if (FAILED(hr))
                    ES_FAIL_HR(hr, ES_CAT_AGENT);
                lstrcatW(pszCriteria, L" | ");
                lstrcatW(pszCriteria, szIID);
            }
            lstrcatW(pszCriteria, L")) | (EventClassID=null & PublisherID=null & InterfaceID=(");
            for (int i = 0; i < cIIDs; i++)
            {
                WCHAR szIID[40];
                hr = StringFromGUID2(*rgpiid[i], szIID, 39);
                if (FAILED(hr))
                    ES_FAIL_HR(hr, ES_CAT_AGENT);
                if (i != 0)
                    lstrcatW(pszCriteria, L" | ");
                lstrcatW(pszCriteria, szIID);
            }
            lstrcatW(pszCriteria, L")))");
            if (bstrMethodName != NULL)
            {
                lstrcatW(pszCriteria, L" & MethodName=(null | '");
                lstrcatW(pszCriteria, bstrMethodName);
                lstrcatW(pszCriteria, L"')");
            }
            *(int*)pb = lstrlenW(pszCriteria);
        }
        ES_CHECK_PTR(pszCriteria, ES_CAT_AGENT);

        int iErrorIndex = 0;
        CEventObjectCollection* pColl = NULL;
        if (!fPartitioned)
            hr = CEventObjectCollection::Create(ES_OBJECT_SUBSCRIPTION, pszCriteria, &iErrorIndex,
                                                m_pTier2, TRUE, FALSE, &pColl);
        else
            hr = CEventObjectCollection::CreateChecked(ES_OBJECT_SUBSCRIPTION, pszCriteria,
                                                       &iErrorIndex, m_pTier2, TRUE, FALSE,
                                                       fPartitionNotNull, &pColl);

        // the error index in the caller's criteria
        if (optionalErrorIndex != NULL)
        {
            if (iErrorIndex != 0 && cchPrefix != 0)
                iErrorIndex -= cchPrefix;
            *optionalErrorIndex = iErrorIndex;
        }

        if (SUCCEEDED(hr))
        {
            ICollectionNotify* pNotify = pColl;
            pNotify->AddRef();
            __try {
                m_notifies.AddTail(pNotify);
            } __except (EsExceptionFilter(GetExceptionInformation(), &hr)) {
                pNotify->Release();
                pNotify = NULL;
            }
            hr = m_pTier2->Advise(pNotify);
        }

        if (SUCCEEDED(hr))
            *ppCollection = pColl;
        else if (pColl != NULL)
            pColl->Release();
    ES_CATCH(hr)
    return hr;
}

// 76b80e74
STDMETHODIMP CAgent::SetDefaultQuery(REFIID eventIID, BSTR bstrMethodName, BSTR bstrCriteria,
                                     int* errorIndex)
{
    if (bstrCriteria == NULL || *bstrCriteria == 0)
        return E_INVALIDARG;

    HRESULT hr = S_OK;
    ES_TRY
        InitOutParam(errorIndex);
        CInterfaceEntry* pEntry = FindInterface(eventIID);
        if (pEntry == NULL)
            hr = E_NOINTERFACE;
        else
            hr = pEntry->m_pInfo->SetDefaultQuery(this, bstrMethodName, bstrCriteria, errorIndex);
    ES_CATCH(hr)
    return hr;
}

// ---- firing a call --------------------------------------------------------------------------------

// 76b80f57: without a publisher filter, the method's subscriptions (a live collection the first
// time) are fired in sequence or in parallel; with one, the filter fires those it wants
HRESULT CMethodInfo::Fire(ICallFrame* pFrame, CInterfaceInfo* pInterface)
{
    CAgent* pAgent = pInterface->m_pAgent;
    IMultiInterfacePublisherFilter* pMultiFilter = pAgent->m_pMultiFilter;
    BOOL fParallel = pAgent->m_fFireInParallel;
    HRESULT hr = S_OK;
    CFiringControl* pFiring;

    if (pMultiFilter == NULL && m_pFilter == NULL)
    {
        if (m_pEnum == NULL)
        {
            m_lock.Lock();
            if (m_pEnum == NULL)
            {
                IEventObjectCollection* pColl = NULL;
                hr = pAgent->GetSubscriptions(*m_piid, m_bstrName, NULL, NULL, &pColl);
                if (SUCCEEDED(hr))
                {
                    hr = pColl->get_NewEnum(&m_pEnum);
                    pColl->Release();
                }
            }
            m_lock.Unlock();
            if (FAILED(hr))
                return hr;
        }

        hr = m_pEnum->Reset();
        if (FAILED(hr))
            ES_FAIL_HR(hr, ES_CAT_AGENT);
        if (hr == S_FALSE)
            return EVENT_S_NOSUBSCRIBERS;

        if (fParallel)
            pFiring = new CParallelFiring(this, pInterface, pFrame);
        else
            pFiring = new CSequentialFiring(this, pInterface, pFrame);
        ES_CHECK_ALLOC(pFiring, ES_CAT_AGENT);

        hr = FireAll(pFiring);
        if (FAILED(hr))
            return hr;          // Note: pFiring is not released (the binary's)
    }
    else
    {
        if (fParallel)
            pFiring = new CParallelFiring(this, pInterface, pFrame);
        else
            pFiring = new CSequentialFiring(this, pInterface, pFrame);
        ES_CHECK_ALLOC(pFiring, ES_CAT_AGENT);

        hr = PrepareToFire(pMultiFilter, pFrame, pFiring);
        if (FAILED(hr))
        {
            pFiring->Release();
            return hr;
        }
    }

    hr = pFiring->Finish();
    pFiring->Release();
    return hr;
}

// 76b81105: a call of the interface; those of IUnknown and IDispatch go to this object's IDispatch
STDMETHODIMP CInterfaceInfo::OnCall(ICallFrame* pFrame)
{
    HRESULT hr = S_OK;
    ES_TRY
        ULONG iMethod;
        hr = pFrame->GetIIDAndMethod(NULL, &iMethod);
        if (FAILED(hr))
            ES_FAIL_HR(hr, ES_CAT_AGENT);

        int i = (int)(iMethod - m_iFirstMethod);
        if (i < 0)
            hr = pFrame->Invoke(static_cast<IDispatch*>(this));
        else
            hr = m_ppMethods[i]->Fire(pFrame, this);
    ES_CATCH(hr)
    pFrame->SetReturnValue(hr);
    return S_OK;
}

// 76b811bb
void CAgent::AddInterface(CInterfaceEntry* pEntry)
{
    m_mapInterfaces[pEntry->m_iid] = pEntry;
}

// 76b811de: the methods of the interface, after those of the interfaces it derives from (made by
// the recursion first); an interface already known (derived from twice) gives its methods
WORD CInterfaceInfo::Build(ITypeInfo* pti, TYPEATTR* pAttr, WORD cMethods,
                           INTERFACE_CHAIN* pDerived)
{
    WORD iMethod = 0;

    if (pAttr->guid == IID_IUnknown)
    {
        m_cMethods = cMethods;
        m_iFirstMethod = 3;
        m_ppMethods = (CMethodInfo**)CoTaskMemAlloc(cMethods * sizeof(CMethodInfo*));
        ES_CHECK_ALLOC(m_ppMethods, ES_CAT_AGENT);
        return iMethod;
    }

    if (pAttr->guid == IID_IDispatch)
    {
        m_cMethods = cMethods;
        m_iFirstMethod = 7;
        m_ppMethods = (CMethodInfo**)CoTaskMemAlloc(cMethods * sizeof(CMethodInfo*));
        ES_CHECK_ALLOC(m_ppMethods, ES_CAT_AGENT);
        if (m_pAgent->FindInterface(IID_IDispatch) == NULL)
        {
            CInterfaceEntry* pEntry = new CInterfaceEntry(this, IID_IDispatch, NULL);
            ES_CHECK_ALLOC(pEntry, ES_CAT_AGENT);
            m_pAgent->AddInterface(pEntry);
        }
        return iMethod;
    }

    CInterfaceEntry* pEntry = m_pAgent->FindInterface(pAttr->guid);
    if (pEntry == NULL)
    {
        pEntry = new CInterfaceEntry(this, pAttr->guid, pDerived);
        ES_CHECK_ALLOC(pEntry, ES_CAT_AGENT);
        m_pAgent->AddInterface(pEntry);

        HREFTYPE href = 0;
        HRESULT hr = pti->GetRefTypeOfImplType(0, &href);
        if (FAILED(hr))
            ES_FAIL_HR(hr, ES_CAT_AGENT);
        ITypeInfo* ptiBase = NULL;
        hr = pti->GetRefTypeInfo(href, &ptiBase);
        if (FAILED(hr))
            ES_FAIL_HR(hr, ES_CAT_AGENT);
        GUID iidBase;
        GetInterfaceTypeInfo(&ptiBase, &iidBase);
        TYPEATTR* pAttrBase = NULL;
        hr = ptiBase->GetTypeAttr(&pAttrBase);
        if (FAILED(hr))
            ES_FAIL_HR(hr, ES_CAT_AGENT);

        INTERFACE_CHAIN chain;
        chain.pNext = pDerived;
        chain.pEntry = pEntry;
        iMethod = Build(ptiBase, pAttrBase, (WORD)(pAttr->cFuncs + cMethods), &chain);
        ptiBase->ReleaseTypeAttr(pAttrBase);
        ptiBase->Release();

        for (WORD i = 0; i < pAttr->cFuncs; i++)
        {
            m_ppMethods[iMethod] = new CMethodInfo(i, this, &pEntry->m_iid, pti);
            ES_CHECK_ALLOC(m_ppMethods[iMethod], ES_CAT_AGENT);
            iMethod++;
        }
        pEntry->m_cMethods = iMethod;
    }
    else
    {
        m_cMethods = pEntry->m_cMethods + cMethods;
        m_iFirstMethod = pEntry->m_pInfo->m_iFirstMethod;
        m_ppMethods = (CMethodInfo**)CoTaskMemAlloc(m_cMethods * sizeof(CMethodInfo*));
        ES_CHECK_ALLOC(m_ppMethods, ES_CAT_AGENT);
        for (iMethod = 0; iMethod < pEntry->m_cMethods; iMethod++)
        {
            m_ppMethods[iMethod] = pEntry->m_pInfo->m_ppMethods[iMethod];
            m_ppMethods[iMethod]->m_cRef++;
        }
        pEntry->AddDerived(pDerived);
    }
    return iMethod;
}

// 76b814f3: the interface's interceptor (aggregated by the agent) with this object as its sink
CInterfaceInfo* CAgent::CreateInterfaceInfo(ITypeInfo** ppti)
{
    GUID iid;
    GetInterfaceTypeInfo(ppti, &iid);

    IUnknown* punkInterceptor = NULL;
    HRESULT hr = CoGetInterceptorFromTypeInfo(iid, m_punkOuter, *ppti, IID_IUnknown,
                                              (void**)&punkInterceptor);
    if (FAILED(hr))
        ES_FAIL_HR(hr, ES_CAT_AGENT);
    ICallInterceptor* pInterceptor = NULL;
    hr = punkInterceptor->QueryInterface(IID_ICallInterceptor, (void**)&pInterceptor);
    if (FAILED(hr))
        ES_FAIL_HR(hr, ES_CAT_AGENT);

    CInterfaceInfo* pInfo = new CInterfaceInfo(punkInterceptor, iid, *ppti, this);
    ES_CHECK_ALLOC(pInfo, ES_CAT_AGENT);
    hr = pInterceptor->RegisterSink(pInfo);
    if (FAILED(hr))
        ES_FAIL_HR(hr, ES_CAT_AGENT);
    pInterceptor->Release();

    TYPEATTR* pta = NULL;
    hr = (*ppti)->GetTypeAttr(&pta);
    if (FAILED(hr))
        ES_FAIL_HR(hr, ES_CAT_AGENT);
    pInfo->Build(*ppti, pta, 0, NULL);
    (*ppti)->ReleaseTypeAttr(pta);
    return pInfo;
}

// 76b81608
STDMETHODIMP CGitRegisterWalker::OnWalkInterface(REFIID iid, PVOID* ppvInterface, BOOL fIn,
                                                 BOOL fOut)
{
    CParallelFiring* pFiring = (CParallelFiring*)m_pv;
    DWORD dwCookie = 0;

    HRESULT hr = pFiring->m_pGIT->RegisterInterfaceInGlobal((IUnknown*)*ppvInterface, iid,
                                                            &dwCookie);
    if (SUCCEEDED(hr))
    {
        pFiring->m_cookies.SetAtGrow(pFiring->m_cookies.GetSize(), dwCookie);
        pFiring->m_cCookies++;
    }
    return hr;
}

// ---- the agent: construction and destruction ------------------------------------------------------

// 76b8171b: the event class's interfaces from its type library (its coclass, else its firing
// interface alone), its multi-interface publisher filter
CAgent::CAgent(IUnknown* punkOuter, IEventClass2* pEventClass, IEventSystemTier2* pTier2,
               HRESULT* phr)
    : m_mapInterfaces(10), m_notifies(10)
{
    m_cRef = 1;
    m_pTier2 = pTier2;
    m_cInterfaces = 0;
    m_ppInterfaces = NULL;
    m_fAllowInprocActivation = TRUE;
    m_fFireInParallel = FALSE;
    m_bstrEventClassID = NULL;
    m_bstrPublisherID = NULL;
    m_pTypeInfo = NULL;
    m_pMultiFilter = NULL;
    m_punkOuter = punkOuter;
    m_bstrPartitionID = NULL;
    m_bstrApplicationID = NULL;
    m_dwParallelFiringTimeout = 0;

    IEventClass3* pEventClass3 = NULL;
    InterlockedIncrement(&g_cObjects);
    ES_CHECK_PTR(m_pTier2, ES_CAT_AGENT);
    ES_CHECK_PTR(pEventClass, ES_CAT_AGENT);
    m_pTier2->AddRef();
    if (m_punkOuter == NULL)
        m_punkOuter = &m_inner;

    BSTR bstrTypeLib = NULL;
    BSTR bstrFiringInterfaceID = NULL;
    BSTR bstrMultiFilterCLSID = NULL;
    BOOL fAllowInprocActivation = TRUE;
    BOOL fFireInParallel = FALSE;
    LPWSTR pszKey;

    pEventClass->get_EventClassID(&m_bstrEventClassID);
    ES_CHECK_ALLOC(m_bstrEventClassID, ES_CAT_AGENT);
    pEventClass->get_PublisherID(&m_bstrPublisherID);
    pEventClass->get_TypeLib(&bstrTypeLib);
    pEventClass->get_FiringInterfaceID(&bstrFiringInterfaceID);
    pEventClass->get_AllowInprocActivation(&fAllowInprocActivation);
    pEventClass->get_FireInParallel(&fFireInParallel);
    pEventClass->get_MultiInterfacePublisherFilterCLSID(&bstrMultiFilterCLSID);

    *phr = pEventClass->QueryInterface(IID_IEventClass3, (void**)&pEventClass3);
    if (FAILED(*phr))
        ES_FAIL_HR(*phr, ES_CAT_AGENT);
    pEventClass3->get_EventClassPartitionID(&m_bstrPartitionID);
    if (m_bstrPartitionID == NULL)
    {
        LPOLESTR psz;
        StringFromCLSID(GUID_NULL, &psz);
        m_bstrPartitionID = SysAllocString(psz);
        CoTaskMemFree(psz);
    }
    pEventClass3->get_EventClassApplicationID(&m_bstrApplicationID);
    if (m_bstrApplicationID == NULL)
    {
        LPOLESTR psz;
        StringFromCLSID(GUID_NULL, &psz);
        m_bstrApplicationID = SysAllocString(psz);
        CoTaskMemFree(psz);
    }
    CLSIDFromString(m_bstrEventClassID, &m_clsidEventClass);
    CLSIDFromString(m_bstrPartitionID, &m_guidPartition);
    pEventClass3->Release();

    m_fFireInParallel = fFireInParallel != FALSE;
    m_fAllowInprocActivation = fAllowInprocActivation != FALSE;

    IEventClassParallelFiringTimeout* pTimeout = NULL;
    *phr = pEventClass->QueryInterface(IID_IEventClassParallelFiringTimeout, (void**)&pTimeout);
    if (SUCCEEDED(*phr))
    {
        HRESULT hr = pTimeout->get_ParallelFiringTimeout((long*)&m_dwParallelFiringTimeout);
        pTimeout->Release();
        if (FAILED(hr))
            ES_FAIL_HR(hr, ES_CAT_AGENT);
    }
    else if (*phr == E_NOINTERFACE)
    {
        m_dwParallelFiringTimeout = 0;
        *phr = S_OK;
    }
    if (FAILED(*phr))
        ES_FAIL_HR(*phr, ES_CAT_AGENT);

    // the type library: the class's, else that of its firing interface
    ITypeLib* ptl = NULL;
    if (bstrTypeLib != NULL)
    {
        *phr = LoadTypeLib(bstrTypeLib, &ptl);
        if (ptl == NULL)
        {
            BSTR bstrName = NULL;
            pEventClass->get_EventClassName(&bstrName);
            pszKey = (LPWSTR)_alloca(ES_PARTITIONED_ID_CCH * sizeof(WCHAR));
            EsMakePartitionedID(m_bstrEventClassID, m_bstrPartitionID, m_bstrApplicationID, pszKey);
            EsLogEventHr(ES_CAT_AGENT, ES_MSG_AGENT_TYPELIB_FAILED, *phr, 3, bstrTypeLib, pszKey,
                         bstrName);
            SysFreeString(bstrName);
        }
    }
    if (ptl == NULL)
    {
        if (bstrFiringInterfaceID == NULL)
        {
            *phr = E_INVALIDARG;
            goto done;
        }
        *phr = EsLoadTypeLibOfInterface(bstrFiringInterfaceID, &ptl);
        if (ptl == NULL)
            goto done;
    }

    {
        CLSID clsid;
        CLSIDFromString(m_bstrEventClassID, &clsid);
        ITypeInfo* ptiClass = NULL;
        *phr = ptl->GetTypeInfoOfGuid(clsid, &ptiClass);
        if (ptiClass != NULL)
        {
            // the interfaces of the coclass
            TYPEATTR* pta = NULL;
            *phr = ptiClass->GetTypeAttr(&pta);
            if (FAILED(*phr))
                ES_FAIL_HR(*phr, ES_CAT_AGENT);
            m_cInterfaces = pta->cImplTypes;
            ptiClass->ReleaseTypeAttr(pta);
            m_ppInterfaces = (CInterfaceInfo**)CoTaskMemAlloc(m_cInterfaces *
                                                              sizeof(CInterfaceInfo*));
            ES_CHECK_ALLOC(m_ppInterfaces, ES_CAT_AGENT);
            for (WORD i = 0; i < m_cInterfaces; i++)
            {
                HREFTYPE href = 0;
                *phr = ptiClass->GetRefTypeOfImplType(i, &href);
                if (FAILED(*phr))
                    break;
                ITypeInfo* pti = NULL;
                *phr = ptiClass->GetRefTypeInfo(href, &pti);
                if (FAILED(*phr))
                    ES_FAIL_HR(*phr, ES_CAT_AGENT);
                m_ppInterfaces[i] = CreateInterfaceInfo(&pti);
                pti->Release();
            }
            ptiClass->Release();
        }
        else
        {
            // no coclass: the firing interface
            m_cInterfaces = 1;
            m_ppInterfaces = (CInterfaceInfo**)CoTaskMemAlloc(sizeof(CInterfaceInfo*));
            ES_CHECK_ALLOC(m_ppInterfaces, ES_CAT_AGENT);
            IID iid;
            *phr = IIDFromString(bstrFiringInterfaceID, &iid);
            if (FAILED(*phr))
                ES_FAIL_HR(*phr, ES_CAT_AGENT);
            ITypeInfo* pti;
            *phr = ptl->GetTypeInfoOfGuid(iid, &pti);
            if (pti != NULL)
            {
                m_ppInterfaces[0] = CreateInterfaceInfo(&pti);
                pti->Release();
            }
            else
            {
                CoTaskMemFree(m_ppInterfaces);
                m_ppInterfaces = NULL;
                m_cInterfaces = 0;
                BSTR bstrName = NULL;
                pEventClass->get_EventClassName(&bstrName);
                pszKey = (LPWSTR)_alloca(ES_PARTITIONED_ID_CCH * sizeof(WCHAR));
                EsMakePartitionedID(m_bstrEventClassID, m_bstrPartitionID, m_bstrApplicationID,
                                    pszKey);
                EsLogEventHr(ES_CAT_AGENT, ES_MSG_AGENT_TYPELIB_FAILED, *phr, 3, bstrTypeLib,
                             pszKey, bstrName);
                SysFreeString(bstrName);
            }
        }
    }
    ptl->Release();

    // the multi-interface publisher filter of the class
    if (bstrMultiFilterCLSID != NULL)
    {
        LPCWSTR pszApi = NULL;
        CLSID clsidFilter;
        *phr = CLSIDFromString(bstrMultiFilterCLSID, &clsidFilter);
        if (SUCCEEDED(*phr))
        {
            pszApi = L"CoCreateInstance";
            *phr = CoCreateInstance(clsidFilter, NULL, CLSCTX_ALL,
                                    IID_IMultiInterfacePublisherFilter, (void**)&m_pMultiFilter);
            if (SUCCEEDED(*phr))
            {
                pszApi = L"IMultiInterfacePublisherFilter::Initialize";
                *phr = m_pMultiFilter->Initialize(static_cast<IMultiInterfaceEventControl*>(this));
                if (SUCCEEDED(*phr))
                    goto done;
            }
        }
        if (m_pMultiFilter != NULL)
        {
            m_pMultiFilter->Release();
            m_pMultiFilter = NULL;
        }
        pszKey = (LPWSTR)_alloca(ES_PARTITIONED_ID_CCH * sizeof(WCHAR));
        EsMakePartitionedID(m_bstrEventClassID, m_bstrPartitionID, m_bstrApplicationID, pszKey);
        EsLogEventHr(ES_CAT_AGENT, ES_MSG_AGENT_FILTER_FAILED, *phr, 3, bstrMultiFilterCLSID,
                     pszKey, pszApi);
    }

done:
    SysFreeString(bstrTypeLib);
    SysFreeString(bstrFiringInterfaceID);
    SysFreeString(bstrMultiFilterCLSID);
}

// 76b81d3e: the live collections are unadvised
CAgent::~CAgent()
{
    ReleaseUserObject(m_pMultiFilter, IID_IMultiInterfacePublisherFilter);

    for (WORD i = 0; i < m_cInterfaces; i++)
    {
        if (m_ppInterfaces[i] != NULL)
            delete m_ppInterfaces[i];
    }
    CoTaskMemFree(m_ppInterfaces);
    SysFreeString(m_bstrEventClassID);
    SysFreeString(m_bstrPublisherID);
    SysFreeString(m_bstrPartitionID);
    SysFreeString(m_bstrApplicationID);
    if (m_pTypeInfo != NULL)
        m_pTypeInfo->Release();

    while (m_notifies.GetCount() != 0)
    {
        ICollectionNotify* pNotify = m_notifies.RemoveHead();
        m_pTier2->Unadvise(pNotify);
        pNotify->Release();
    }
    m_pTier2->Release();
    InterlockedDecrement(&g_cObjects);
}

// 76b81e5b
ULONG STDMETHODCALLTYPE CAgent::InnerRelease()
{
    LONG cRef = InterlockedDecrement(&m_cRef);
    if (cRef == 0)
    {
        HRESULT hr = S_OK;
        ES_TRY
            delete this;
        ES_CATCH(hr)
        return 0;
    }
    return m_cRef;
}

// 76b81eb5
STDMETHODIMP_(ULONG) CAgent::CInnerUnknown::Release()
{
    return CONTAINING_RECORD(this, CAgent, m_inner)->InnerRelease();
}
