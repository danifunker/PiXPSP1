//
// utilities.cpp: the helpers of the tier 1 objects of COM+ Events (tier1\utilities.cpp of the original
// tree; es.dll of XP SP1 76b894b5-76b896df): the BSTR and PROPVARIANT field helpers and the work item
// of the work pool. See utilities.h.
//
// Reconstructed from the x86 es.dll of the SP1 CD; no tree has the source.
//

#include "es.h"
#include "security.h"
#include "utilities.h"

// 76b894b5
HRESULT AllocBstr(BSTR* pbstr, LPCWSTR psz)
{
    if (psz == NULL) {
        *pbstr = NULL;
        return S_FALSE;
    }
    *pbstr = SysAllocString(psz);
    ES_CHECK_ALLOC(*pbstr, ES_CAT_TIER1);
    return S_OK;
}

// 76b894f4
void InitFieldNewGuid(PROPVARIANT* pvar)
{
    GUID guid;
    WCHAR szGuid[40];

    HRESULT hr = CoCreateGuid(&guid);
    if (FAILED(hr))
        ES_FAIL_HR(hr, ES_CAT_TIER1);

    const int guidLen = 39;
    int len = StringFromGUID2(guid, szGuid, guidLen);
    ES_ASSERT(len == guidLen, ES_CAT_TIER1);

    pvar->vt = VT_BSTR;
    pvar->bstrVal = SysAllocString(szGuid);
    ES_CHECK_ALLOC(pvar->bstrVal, ES_CAT_TIER1);
}

// 76b8956c
void InitFieldNullGuid(PROPVARIANT* pvar)
{
    GUID guid = GUID_NULL;
    WCHAR szGuid[40];

    const int guidLen = 39;
    int len = StringFromGUID2(guid, szGuid, guidLen);
    ES_ASSERT(len == guidLen, ES_CAT_TIER1);

    pvar->vt = VT_BSTR;
    pvar->bstrVal = SysAllocString(szGuid);
    ES_CHECK_ALLOC(pvar->bstrVal, ES_CAT_TIER1);
}

// 76b895d7
void InitFieldCurrentUserSid(PROPVARIANT* pvar)
{
    LPWSTR pszSid = GetCurrentUserSid();

    pvar->vt = VT_BSTR;
    pvar->bstrVal = SysAllocString(pszSid);
    ES_CHECK_ALLOC(pvar->bstrVal, ES_CAT_TIER1);

    CoTaskMemFree(pszSid);
}

// 76b89616
bool IsGuidString(LPCWSTR psz, GUID* pguid)
{
    GUID guid;

    if (psz == NULL || psz[0] != L'{')
        return false;
    if (FAILED(CLSIDFromString((LPOLESTR)psz, &guid)))
        return false;
    if (pguid != NULL)
        *pguid = guid;
    return true;
}

// The object a work item runs: its first method after IUnknown's is its work (the return is not
// looked at).
struct IUnknownWork : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Work(void) = 0;
};

// 76b896b5
CUnknownWorker::CUnknownWorker(IUnknown* punk)
{
    // WorkerQueueItem(AutoDeleteWorker::DoWork, this), then AutoDeleteWorker's m_pfn and m_pvContext
    m_List.Flink = NULL;
    m_pfnWorkerRoutine = DoWork;
    m_pvParameter = this;
    m_pfn = CallWork;
    m_pvContext = punk;
    punk->AddRef();
}

// 76b89699: AutoDeleteWorker::DoWork
void __stdcall CUnknownWorker::DoWork(void* pvContext)
{
    CUnknownWorker* This = (CUnknownWorker*)pvContext;
    if (This->m_pfn)
        This->m_pfn(This->m_pvContext);
    delete This;
}

// 76b89684
void __stdcall CUnknownWorker::CallWork(void* pvContext)
{
    IUnknownWork* p = (IUnknownWork*)pvContext;
    p->Work();
    p->Release();
}
