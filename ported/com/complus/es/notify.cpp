//
// notify.cpp: the change notifications of the event system of tier 2 (tier2\notify.cpp of the
// original tree).
//
// A change of a subscription goes to the ICollectionNotify sinks tier 1 advised (the caches of
// subscriptions of the firing agents), then, as a change of an event class does, to the notification
// thread, which fires IEventObjectChange (EventObjectChange) and IEventObjectChange2
// (EventObjectChange2) through es.dll's own event class objects: their publisher filter, CChangeFilter,
// picks the subscriptions of the method in the partitions concerned and, for EventObjectChange2,
// those whose publisher property "Criteria" the changed object matches. A removal waits until it was
// fired. The verifier thread checks the subscribers of transient subscriptions (a QueryInterface for
// an interface none implements: a server that is gone fails otherwise) and removes the dead ones.
// Both threads end after two minutes without work and start again on demand.
//
// Reconstructed from es.dll of XP SP1 (76b93f7b-76b96177; no tree has the source).
//

#include "es.h"
#include "tier2.h"
#include "service.h"

// the interface the verifier asks a transient subscriber for (no one implements it)
static const IID IID_ITransientSubscriberPing =                         // 76b7a538
    { 0x9c348edc, 0xf61e, 0x4d1b, { 0x8f, 0xea, 0xda, 0x24, 0xc3, 0xc2, 0x73, 0xc1 } };

// the methods of the change interfaces, by ES_OBJECT_TYPE (76b7a34c, 76b7a5d4)
static LPCWSTR const s_rgpszMethods[2] =
{
    L"ChangedEventClass",
    L"ChangedSubscription"
};

// the publisher property of a subscriber of EventObjectChange2: the criteria (the query language,
// over the fields of the kind of object) the changed object must match. The binary passes it as a
// BSTR on its stack with a length prefix of 0x11 (one more than its 16 bytes), kept.
static struct
{
    DWORD cb;
    WCHAR sz[9];
} s_bstrCriteria = { 0x11, L"Criteria" };

//+---------------------------------------------------------------------------------------------
// CNotifyArgs
//----------------------------------------------------------------------------------------------

// 76b93f7b
CNotifyArgs::CNotifyArgs(EOC_ChangeType changeType, LPCWSTR pszKey, ES_OBJECT_TYPE type,
                         HANDLE hDone, LPCWSTR pszPartitionID)
{
    m_changeType = changeType;
    m_bstrKey = SysAllocString(pszKey);
    m_type = type;
    m_hDone = hDone;
    m_bstrPartitionID = SysAllocString(pszPartitionID);
    if (m_bstrKey == NULL)
        ES_FAILFAST(ES_MSG_OUT_OF_MEMORY, 0x36);
    if (m_bstrPartitionID == NULL)
        ES_FAILFAST(ES_MSG_OUT_OF_MEMORY, 0x36);
}

// 76b93fe5
CNotifyArgs::~CNotifyArgs()
{
    SysFreeString(m_bstrKey);
    SysFreeString(m_bstrPartitionID);
}

//+---------------------------------------------------------------------------------------------
// CChangeFilter
//----------------------------------------------------------------------------------------------

// 76b95435 (the binary does not keep pControl)
CChangeFilter::CChangeFilter(CEventSystemTier2* pEventSystem, IMultiInterfaceEventControl* /* pControl */,
                             REFCLSID clsidEventClass, REFIID iid)
{
    m_cRef = 0;
    m_pFiringControl = NULL;
    m_pEventSystem = pEventSystem;
    m_clsidEventClass = clsidEventClass;
    m_iid = iid;
    m_guidPartitionID = GUID_NULL;
    m_guidEventClassPartitionID = GUID_NULL;
    m_rgpEnum[0] = NULL;
    m_rgpEnum[1] = NULL;
}

// 76b94151
CChangeFilter::~CChangeFilter()
{
    if (m_pFiringControl != NULL)
        m_pFiringControl->Release();
    for (int i = 0; i < 2; i++)
    {
        if (m_rgpEnum[i] != NULL)
            m_rgpEnum[i]->Release();
        m_rgpEnum[i] = NULL;
    }
}

// 76b94194
STDMETHODIMP CChangeFilter::QueryInterface(REFIID riid, void** ppv)
{
    if (ppv == NULL)
        return E_POINTER;

    IUnknown* punk;
    if (riid == IID_IUnknown || riid == IID_IMultiInterfacePublisherFilter)
        punk = static_cast<IMultiInterfacePublisherFilter*>(this);
    else if (riid == IID_IEventObjectChange)
        punk = static_cast<IEventObjectChange*>(this);
    else if (riid == IID_IEventObjectChange2)
        punk = static_cast<IEventObjectChange2*>(this);
    else
    {
        *ppv = NULL;
        return E_NOINTERFACE;
    }
    *ppv = punk;
    punk->AddRef();
    return S_OK;
}

// 76b94223
STDMETHODIMP_(ULONG) CChangeFilter::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

// 76b950ae
STDMETHODIMP_(ULONG) CChangeFilter::Release()
{
    LONG cRef = InterlockedDecrement(&m_cRef);
    if (cRef == 0)
    {
        delete this;
        return 0;
    }
    return m_cRef;
}

// 76b94234
STDMETHODIMP CChangeFilter::Initialize(IMultiInterfaceEventControl* /* pEIC */)
{
    return E_NOTIMPL;
}

// 76b9423c: the firing control of the method about to be fired
STDMETHODIMP CChangeFilter::PrepareToFire(REFIID /* iid */, BSTR /* methodName */,
                                          IFiringControl* firingControl)
{
    if (firingControl == NULL)
        return E_INVALIDARG;
    if (m_pFiringControl != NULL)
        m_pFiringControl->Release();
    firingControl->AddRef();
    m_pFiringControl = firingControl;
    return S_OK;
}

// 76b9426e: IEventObjectChange: every subscription of the method is fired (the "Criteria" property
// is read and not used). A failure of the enumeration or of a firing returns at once (the firing
// control is kept, as the binary does).
HRESULT CChangeFilter::Fire(ES_OBJECT_TYPE type, BSTR /* bstrObjectID */)
{
    IEnumEventObject* pEnum = m_rgpEnum[type];
    HRESULT hr = pEnum->Reset();
    if (hr == S_FALSE)
        hr = S_OK;
    else if (hr == S_OK)
    {
        for (;;)
        {
            IUnknown* punkSub = NULL;
            VARIANT var;
            __try
            {
                VariantInit(&var);
                ULONG cFetched = 1;
                hr = pEnum->Next(1, &punkSub, &cFetched);
                if (FAILED(hr))
                    return hr;
                if (hr == S_FALSE || cFetched != 1)
                {
                    hr = S_OK;
                    break;
                }
                IEventSubscription* pSub = (IEventSubscription*)punkSub;
                hr = pSub->GetPublisherProperty(s_bstrCriteria.sz, &var);
                if (hr != S_OK && hr == S_FALSE)
                    hr = S_OK;
                hr = m_pFiringControl->FireSubscription(pSub);
                if (FAILED(hr))
                    return hr;
            }
            __finally
            {
                VariantClear(&var);
                if (punkSub != NULL)
                    punkSub->Release();
            }
        }
    }
    m_pFiringControl->Release();
    m_pFiringControl = NULL;
    return hr;
}

// The log of a subscription whose criteria could not be evaluated (part of 76b943dc)
HRESULT CChangeFilter::LogCriteriaFailure(IUnknown* punkSubscription, HRESULT hrMatch,
                                          BSTR bstrCriteria, int iErrorIndex)
{
    BSTR bstrID = NULL, bstrPartitionID = NULL, bstrApplicationID = NULL;
    LPWSTR pszKey = (LPWSTR)_alloca((ES_PARTITIONED_ID_CCH + 1) * sizeof(WCHAR));
    IEventSubscription3* pSub3 = NULL;

    HRESULT hr = punkSubscription->QueryInterface(IID_IEventSubscription3, (void**)&pSub3);
    if (FAILED(hr))
        ES_FAIL_HR(hr, 0x36);
    __try
    {
        hr = pSub3->get_SubscriptionID(&bstrID);
        if (FAILED(hr))
            ES_FAIL_HR(hr, 0x36);
        hr = pSub3->get_SubscriberPartitionID(&bstrPartitionID);
        if (FAILED(hr))
            ES_FAIL_HR(hr, 0x36);
        hr = pSub3->get_SubscriberApplicationID(&bstrApplicationID);
        if (FAILED(hr))
            ES_FAIL_HR(hr, 0x36);
        EsMakePartitionedID(bstrID, bstrPartitionID, bstrApplicationID, pszKey);
        if (hrMatch == EVENT_E_QUERYSYNTAX || hrMatch == EVENT_E_QUERYFIELD ||
            hrMatch == TYPE_E_TYPEMISMATCH)
        {
            WCHAR szIndex[16];
            _itow(iErrorIndex, szIndex, 10);
            EsLogEventHr(0x36, 0x80001105, hrMatch, 4, pszKey, bstrCriteria, szIndex,
                         bstrCriteria + iErrorIndex);
        }
        else
        {
            EsLogEventHr(0x36, 0x80001106, hrMatch, 1, pszKey);
        }
    }
    __finally
    {
        if (pSub3 != NULL)
            pSub3->Release();
        SysFreeString(bstrID);
        SysFreeString(bstrPartitionID);
        SysFreeString(bstrApplicationID);
    }
    return hr;
}

// 76b943dc: IEventObjectChange2: a subscription with a "Criteria" publisher property is fired only
// when the changed object (its key from pInfo) matches it (IEventSystemTier2::Remove, the match); a
// criteria that fails is logged and the subscription not fired. Out of memory for one subscription
// passes to the next. (The binary clears the three PROPVARIANTs of the key at the end of each round
// also when it did not set them, the first time uninitialized stack; here they start empty.)
HRESULT CChangeFilter::Fire2(ES_OBJECT_TYPE type, COMEVENTSYSCHANGEINFO* pInfo)
{
    IEnumEventObject* pEnum = m_rgpEnum[type];
    HRESULT hr = pEnum->Reset();
    if (hr == S_FALSE)
        hr = S_OK;
    else if (hr == S_OK)
    {
        for (;;)
        {
            IUnknown* punkSub = NULL;
            BSTR bstrKey = NULL;
            VARIANT var;
            PROPVARIANT varID, varPartition, varApplication;
            PropVariantInit(&varID);
            PropVariantInit(&varPartition);
            PropVariantInit(&varApplication);
            __try
            {
                VariantInit(&var);
                ULONG cFetched = 1;
                hr = pEnum->Next(1, &punkSub, &cFetched);
                if (FAILED(hr))
                    return hr;
                if (hr == S_FALSE || cFetched != 1)
                {
                    hr = S_OK;
                    break;
                }
                IEventSubscription* pSub = (IEventSubscription*)punkSub;
                hr = pSub->GetPublisherProperty(s_bstrCriteria.sz, &var);
                BOOL fFire = TRUE;
                if (hr == S_OK)
                {
                    varID.vt = VT_BSTR;
                    varID.bstrVal = SysAllocString(pInfo->objectId);
                    if (varID.bstrVal == NULL)
                    {
                        hr = E_OUTOFMEMORY;
                        __leave;
                    }
                    varPartition.vt = VT_BSTR;
                    varPartition.bstrVal = SysAllocString(pInfo->partitionId);
                    if (varPartition.bstrVal == NULL)
                    {
                        hr = E_OUTOFMEMORY;
                        __leave;
                    }
                    varApplication.vt = VT_BSTR;
                    varApplication.bstrVal = SysAllocString(pInfo->applicationId);
                    if (varApplication.bstrVal == NULL)
                    {
                        hr = E_OUTOFMEMORY;
                        __leave;
                    }
                    WCHAR szKey[ES_PARTITIONED_ID_CCH + 1];
                    EsMakePartitionedIDFromFields(varID, varPartition, varApplication, szKey);
                    PropVariantClear(&varID);
                    PropVariantClear(&varPartition);
                    PropVariantClear(&varApplication);
                    bstrKey = SysAllocString(szKey);
                    if (bstrKey == NULL)
                    {
                        hr = E_OUTOFMEMORY;
                        __leave;
                    }

                    int iErrorIndex = 0;
                    hr = m_pEventSystem->Remove(type, bstrKey, var.bstrVal, &iErrorIndex);
                    fFire = (hr == S_OK);
                    if (FAILED(hr))
                        hr = LogCriteriaFailure(punkSub, hr, var.bstrVal, iErrorIndex);
                }
                else if (hr == S_FALSE)
                {
                    hr = S_OK;
                    fFire = TRUE;
                }
                if (fFire)
                {
                    hr = m_pFiringControl->FireSubscription(pSub);
                    if (FAILED(hr))
                        return hr;
                }
            }
            __finally
            {
                VariantClear(&var);
                PropVariantClear(&varID);
                PropVariantClear(&varPartition);
                PropVariantClear(&varApplication);
                SysFreeString(bstrKey);
                if (punkSub != NULL)
                    punkSub->Release();
            }
        }
    }
    m_pFiringControl->Release();
    m_pFiringControl = NULL;
    return hr;
}

// 76b943aa .. 76b9483f
STDMETHODIMP CChangeFilter::ChangedSubscription(EOC_ChangeType /* changeType */,
                                                BSTR bstrSubscriptionID)
{
    return Fire(ES_OBJECT_SUBSCRIPTION, bstrSubscriptionID);
}

STDMETHODIMP CChangeFilter::ChangedEventClass(EOC_ChangeType /* changeType */, BSTR bstrEventClassID)
{
    return Fire(ES_OBJECT_EVENTCLASS, bstrEventClassID);
}

// 76b943d4
STDMETHODIMP CChangeFilter::ChangedPublisher(EOC_ChangeType, BSTR)
{
    return E_NOTIMPL;
}

STDMETHODIMP CChangeFilter::ChangedSubscription(COMEVENTSYSCHANGEINFO* pInfo)
{
    return Fire2(ES_OBJECT_SUBSCRIPTION, pInfo);
}

STDMETHODIMP CChangeFilter::ChangedEventClass(COMEVENTSYSCHANGEINFO* pInfo)
{
    return Fire2(ES_OBJECT_EVENTCLASS, pInfo);
}

// 76b94854: the subscriptions of ChangedEventClass and ChangedSubscription (for the event class and
// the interface of this filter, of all event classes for that interface with no publisher, any
// method or that one) among the subscriptions of the partition of the changed object or of the event
// class concerned (no partition clause for the null and the default partition); kept until another
// pair of partitions is asked. The criteria is put after a length prefix that counts characters,
// not bytes (the binary's), and the method names are passed as they are (not BSTRs).
// The result is that of the last StringFromGUID2 (a count of characters), or S_OK when kept.
HRESULT CChangeFilter::PrepareSubscriptions(IMultiInterfaceEventControl* pControl,
                                            REFGUID guidPartitionID,
                                            REFGUID guidEventClassPartitionID)
{
    WCHAR szEventClass[40], szPartition[40], szEventClassPartition[40], szIID[40];
    HRESULT hrString = S_OK;

    if (memcmp(&m_guidPartitionID, &guidPartitionID, sizeof(GUID)) == 0 &&
        memcmp(&m_guidEventClassPartitionID, &guidEventClassPartitionID, sizeof(GUID)) == 0)
    {
        int i;
        for (i = 0; i < 2; i++)
        {
            if (m_rgpEnum[i] == NULL)
                break;
        }
        if (i >= 2)
            return S_OK;
    }

    StringFromGUID2(m_clsidEventClass, szEventClass, 40);
    StringFromGUID2(guidPartitionID, szPartition, 40);
    StringFromGUID2(guidEventClassPartitionID, szEventClassPartition, 40);

    for (int i = 0; i < 2; i++)
    {
        DWORD cchPartition = 0;
        if (memcmp(&guidPartitionID, &GUID_NULL, sizeof(GUID)) != 0 &&
            memcmp(&guidPartitionID, &GUID_DefaultAppPartition, sizeof(GUID)) != 0)
            cchPartition = 0x87;

        BYTE* pBuffer = (BYTE*)CoTaskMemAlloc(lstrlenW(s_rgpszMethods[i]) * sizeof(WCHAR) + 0x1fa +
                                              cchPartition * sizeof(WCHAR) + 4);
        if (pBuffer == NULL)
            ES_FAILFAST(ES_MSG_OUT_OF_MEMORY, ES_CAT_TIER2);
        LPWSTR pszCriteria = (LPWSTR)(pBuffer + 4);

        if (cchPartition != 0)
        {
            lstrcpyW(pszCriteria, L"((SubscriberPartitionID=");
            lstrcatW(pszCriteria, szPartition);
            lstrcatW(pszCriteria, L") | (SubscriberPartitionID=");
            lstrcatW(pszCriteria, szEventClassPartition);
            lstrcatW(pszCriteria, L")) & ");
            lstrcatW(pszCriteria, L"(((EventClassID=");
        }
        else
        {
            lstrcpyW(pszCriteria, L"(((EventClassID=");
        }
        lstrcatW(pszCriteria, szEventClass);
        lstrcatW(pszCriteria, L") & InterfaceID=(null");
        hrString = StringFromGUID2(m_iid, szIID, 40);
        if (FAILED(hrString))
            ES_FAIL_HR(hrString, 0x34);
        lstrcatW(pszCriteria, L" | ");
        lstrcatW(pszCriteria, szIID);
        lstrcatW(pszCriteria, L")) | (EventClassID=null & PublisherID=null & InterfaceID=(");
        hrString = StringFromGUID2(m_iid, szIID, 39);
        if (FAILED(hrString))
            ES_FAIL_HR(hrString, 0x34);
        lstrcatW(pszCriteria, szIID);
        lstrcatW(pszCriteria, L")))");
        lstrcatW(pszCriteria, L" & MethodName=(null | '");
        lstrcatW(pszCriteria, s_rgpszMethods[i]);
        lstrcatW(pszCriteria, L"')");
        *(DWORD*)pBuffer = lstrlenW(pszCriteria);

        IEventObjectCollection* pCollection = NULL;
        if (m_rgpEnum[i] != NULL)
        {
            m_rgpEnum[i]->Release();
            m_rgpEnum[i] = NULL;
        }
        HRESULT hr = pControl->GetSubscriptions(m_iid, (BSTR)s_rgpszMethods[i], pszCriteria, NULL,
                                                &pCollection);
        if (SUCCEEDED(hr))
        {
            hr = pCollection->get_NewEnum(&m_rgpEnum[i]);
            pCollection->Release();
        }
        if (FAILED(hr))
            ES_FAIL_HR(hr, 0x36);
        CoTaskMemFree(pBuffer);
    }

    m_guidPartitionID = guidPartitionID;
    m_guidEventClassPartitionID = guidEventClassPartitionID;
    return hrString;
}

//+---------------------------------------------------------------------------------------------
// CNotifyThread
//----------------------------------------------------------------------------------------------

// the event methods of the two interfaces, by ES_OBJECT_TYPE (76ba0168, 76ba0160)
static HRESULT FireEventClassChange(IEventObjectChange* p, EOC_ChangeType t, BSTR bstr)
{
    return p->ChangedEventClass(t, bstr);
}

static HRESULT FireSubscriptionChange(IEventObjectChange* p, EOC_ChangeType t, BSTR bstr)
{
    return p->ChangedSubscription(t, bstr);
}

static HRESULT FireEventClassChange2(IEventObjectChange2* p, COMEVENTSYSCHANGEINFO* pInfo)
{
    return p->ChangedEventClass(pInfo);
}

static HRESULT FireSubscriptionChange2(IEventObjectChange2* p, COMEVENTSYSCHANGEINFO* pInfo)
{
    return p->ChangedSubscription(pInfo);
}

typedef HRESULT (*PFN_ES_FIRE)(IEventObjectChange* p, EOC_ChangeType t, BSTR bstr);
typedef HRESULT (*PFN_ES_FIRE2)(IEventObjectChange2* p, COMEVENTSYSCHANGEINFO* pInfo);

static const PFN_ES_FIRE s_rgpfnFire[2] = { FireEventClassChange, FireSubscriptionChange };
static const PFN_ES_FIRE2 s_rgpfnFire2[2] = { FireEventClassChange2, FireSubscriptionChange2 };

// 76b93ffc
CNotifyThread::CNotifyThread(CEventSystemTier2* pEventSystem)
    : m_lock(500)
{
    m_eventClass = NULL;
    m_eventClass2 = NULL;
    m_pControl = NULL;
    m_pControl2 = NULL;
    m_pFilter = NULL;
    m_pFilter2 = NULL;
    m_threadId = 0;
    m_threadHandle = NULL;
    m_hStarted = NULL;
    m_pEventSystem = pEventSystem;
    m_fIdle = TRUE;
    m_hStarted = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (m_hStarted == NULL)
        ES_FAIL_WIN32("CreateEvent", 0x36);
}

// 76b9504c
CNotifyThread::~CNotifyThread()
{
    ES_ASSERT(m_threadHandle == 0, 0x36);
    if (m_hStarted != NULL)
        CloseHandle(m_hStarted);
    ReleaseEventClasses();
}

// 76b940e8 (the filters are held by the event class objects)
void CNotifyThread::ReleaseEventClasses()
{
    if (m_pControl != NULL)
    {
        m_pControl->Release();
        m_pControl = NULL;
    }
    if (m_pControl2 != NULL)
    {
        m_pControl2->Release();
        m_pControl2 = NULL;
    }
    if (m_eventClass != NULL)
    {
        m_eventClass->Release();
        m_eventClass = NULL;
    }
    if (m_eventClass2 != NULL)
    {
        m_eventClass2->Release();
        m_eventClass2 = NULL;
    }
    m_pFilter = NULL;
    m_pFilter2 = NULL;
}

// 76b94064
void CNotifyThread::Shutdown()
{
    if (m_threadHandle == NULL)
        return;

    CLock lock(&m_lock);
    if (!m_fIdle)
    {
        if (!PostThreadMessageW(m_threadId, WM_QUIT, 0, 0))
        {
            lock.UnLock();
            ES_FAIL_WIN32("PostThreadMessage", ES_CAT_TIER2);
        }
    }
    lock.UnLock();
    WaitForSingleObject(m_threadHandle, 10000);
    CloseHandle(m_threadHandle);
    m_threadHandle = NULL;
}

// 76b95f33
void CNotifyThread::Post(EOC_ChangeType changeType, LPCWSTR pszKey, ES_OBJECT_TYPE type,
                         LPCWSTR pszPartitionID)
{
    CLock lock(&m_lock);
    HANDLE hDone = NULL;
    HANDLE hDoneThread = NULL;

    if (m_fIdle)
    {
        if (m_threadHandle != NULL)
        {
            CloseHandle(m_threadHandle);
            m_threadHandle = NULL;
        }
        m_threadHandle = CreateThread(NULL, 0, ThreadProc, this, 0, &m_threadId);
        if (m_threadHandle == NULL)
        {
            lock.UnLock();
            if (m_threadHandle == NULL)
                ES_FAIL_WIN32("CreateThread", 0x36);
        }
        m_fIdle = FALSE;
    }
    if (WaitForSingleObject(m_hStarted, INFINITE) != WAIT_OBJECT_0)
    {
        lock.UnLock();
        ES_FAIL_WIN32("WaitForSingleObject", 0x36);
    }

    if (changeType == EOC_DeletedObject)
    {
        hDone = CreateEventW(NULL, FALSE, FALSE, NULL);
        if (hDone == NULL)
        {
            lock.UnLock();
            ES_FAIL_WIN32("CreateEvent", 0x36);
        }
        DuplicateHandle(GetCurrentProcess(), hDone, GetCurrentProcess(), &hDoneThread, 0, FALSE,
                        DUPLICATE_SAME_ACCESS);
        if (hDoneThread == NULL)
        {
            lock.UnLock();
            if (hDoneThread == NULL)
                ES_FAIL_WIN32("DuplicateHandle", 0x36);
        }
    }

    CNotifyArgs* pArgs = new CNotifyArgs(changeType, pszKey, type, hDoneThread, pszPartitionID);
    if (pArgs == NULL)
    {
        lock.UnLock();
        ES_FAILFAST(ES_MSG_OUT_OF_MEMORY, 0x36);
    }
    if (!PostThreadMessageW(m_threadId, ES_WM_NOTIFY, 0, (LPARAM)pArgs))
    {
        if (pArgs != NULL)
            delete pArgs;
        lock.UnLock();
        ES_FAIL_WIN32("PostThreadMessage", 0x36);
    }
    lock.UnLock();

    if (hDone != NULL)
    {
        DWORD dwWait = WaitForSingleObject(hDone, ES_THREAD_IDLE_TIMEOUT);
        CloseHandle(hDone);
        if (dwWait == WAIT_FAILED)
            ES_FAIL_WIN32("WaitForSingleObject", 0x36);
    }
}

// 76b95f0d
DWORD WINAPI CNotifyThread::ThreadProc(void* pv)
{
    HRESULT hr = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if (SUCCEEDED(hr))
    {
        ((CNotifyThread*)pv)->Run();
        CoUninitialize();
    }
    return hr;
}

// 76b95759: the event class objects of EventObjectChange and EventObjectChange2 (in process) with
// this service's publisher filter on each; waits while memory is short. When the classes are not
// registered (REGDB_E_CLASSNOTREG, CLASS_E_CLASSNOTAVAILABLE) es.dll registers them again
// (EsRegisterEventObjectChange) before it fails, so that the next change finds them. (An object made
// before a failure of its QueryInterface is not released: the binary's.)
void CNotifyThread::GetEventClasses(IEventObjectChange** ppEventClass,
                                    IEventObjectChange2** ppEventClass2)
{
    IEventObjectChange* pEventClass = NULL;
    IEventObjectChange2* pEventClass2 = NULL;
    HRESULT hr;

    if (ppEventClass == NULL)
        ES_FAILFAST(ES_MSG_INTERNAL_ERROR, 0x36);
    if (ppEventClass2 == NULL)
        ES_FAILFAST(ES_MSG_INTERNAL_ERROR, 0x36);
    *ppEventClass = NULL;
    *ppEventClass2 = NULL;

    if (EsIsLowOnMemory() && EsIsLowOnMemory())
    {
        DWORD dwSleep = 1010;
        do
        {
            Sleep(dwSleep);
            dwSleep += dwSleep;
            if (dwSleep >= 60000)
                dwSleep = 60000;
        }
        while (EsIsLowOnMemory());
    }

    hr = CoCreateInstance(CLSID_EventObjectChange, NULL, CLSCTX_INPROC_SERVER, IID_IEventObjectChange,
                          (void**)&pEventClass);
    if (FAILED(hr))
        goto Failed;
    hr = pEventClass->QueryInterface(IID_IMultiInterfaceEventControl, (void**)&m_pControl);
    if (FAILED(hr))
        goto Failed;
    m_pFilter = new CChangeFilter(m_pEventSystem, m_pControl, CLSID_EventObjectChange,
                                  IID_IEventObjectChange);
    if (m_pFilter == NULL)
        goto Failed;
    hr = m_pControl->SetMultiInterfacePublisherFilter(m_pFilter);
    if (FAILED(hr))
    {
        if (m_pFilter != NULL)
            delete m_pFilter;
        m_pFilter = NULL;
        goto Failed;
    }
    *ppEventClass = pEventClass;

    hr = CoCreateInstance(CLSID_EventObjectChange2, NULL, CLSCTX_INPROC_SERVER,
                          IID_IEventObjectChange2, (void**)&pEventClass2);
    if (FAILED(hr))
        goto Failed;
    hr = pEventClass2->QueryInterface(IID_IMultiInterfaceEventControl, (void**)&m_pControl2);
    if (FAILED(hr))
        goto Failed;
    m_pFilter2 = new CChangeFilter(m_pEventSystem, m_pControl2, CLSID_EventObjectChange2,
                                   IID_IEventObjectChange2);
    if (m_pFilter2 == NULL)
        goto Failed;
    hr = m_pControl2->SetMultiInterfacePublisherFilter(m_pFilter2);
    if (FAILED(hr))
    {
        if (m_pFilter2 != NULL)
            delete m_pFilter2;
        m_pFilter2 = NULL;
        goto Failed;
    }
    *ppEventClass2 = pEventClass2;
    return;

Failed:
    {
        CChangeFilter* pFilter = m_pFilter;
        CChangeFilter* pFilter2 = m_pFilter2;
        ReleaseEventClasses();
        if (FAILED(hr))
        {
            if (hr == REGDB_E_CLASSNOTREG || hr == CLASS_E_CLASSNOTAVAILABLE)
            {
                WCHAR szModule[MAX_PATH + 1];
                if (g_hModule == NULL)
                    EsFailAssert(ES_WFILE, __LINE__, 0x36, L"g_moduleHandle != 0");
                if (!GetModuleFileNameW(g_hModule, szModule, MAX_PATH + 1))
                {
                    if (FAILED(HRESULT_FROM_WIN32(GetLastError())))
                        ES_FAIL_HR(HRESULT_FROM_WIN32(GetLastError()), 0x36);
                }
                HRESULT hrRegister = EsRegisterEventObjectChange(szModule);
                if (FAILED(hrRegister))
                    ES_FAIL_HR(hrRegister, 0x36);
            }
            ES_FAIL_HR(hr, 0x36);
        }
        if (pFilter == NULL)
            ES_FAILFAST(ES_MSG_OUT_OF_MEMORY, 0x36);
        if (pFilter2 == NULL)
            ES_FAILFAST(ES_MSG_OUT_OF_MEMORY, 0x36);
    }
}

// one change fired to both event classes (part of 76b95a34)
void CNotifyThread::FireChange(CNotifyArgs* args)
{
    WCHAR szID[40], szPartition[40], szApplication[40];
    GUID guidPartition = GUID_NULL;
    GUID guidEventClassPartition = GUID_NULL;
    HRESULT hr;

    if (m_eventClass == NULL)
    {
        ES_ASSERT(0 == m_eventClass2, 0x36);
        GetEventClasses(&m_eventClass, &m_eventClass2);
    }
    else
    {
        ES_ASSERT(0 != m_eventClass2, 0x36);
    }

    EsSplitPartitionedID(args->m_bstrKey, szID, szPartition, szApplication);
    hr = CLSIDFromString(szPartition, &guidPartition);
    if (FAILED(hr))
        ES_FAIL_HR(hr, 0x36);
    hr = CLSIDFromString(args->m_bstrPartitionID, &guidEventClassPartition);
    if (FAILED(hr))
        ES_FAIL_HR(hr, 0x36);
    PFN_ES_FIRE2 pfnFire2 = s_rgpfnFire2[args->m_type];
    PFN_ES_FIRE pfnFire = s_rgpfnFire[args->m_type];

    // IEventObjectChange
    hr = m_pFilter->PrepareSubscriptions(m_pControl, guidPartition, guidEventClassPartition);
    if (FAILED(hr))
        ES_FAIL_HR(hr, 0x36);
    BSTR bstrID = SysAllocString(szID);
    hr = pfnFire(m_eventClass, args->m_changeType, bstrID);
    if (FAILED(hr))
        EsLogEventHr(0x36, 0x80001101, hr, 1, s_rgpszMethods[args->m_type]);
    SysFreeString(bstrID);

    // IEventObjectChange2
    COMEVENTSYSCHANGEINFO info;
    memset(&info, 0, sizeof(info));
    info.cbSize = sizeof(COMEVENTSYSCHANGEINFO);
    info.changeType = args->m_changeType;
    info.objectId = SysAllocString(szID);
    info.partitionId = SysAllocString(szPartition);
    info.applicationId = SysAllocString(szApplication);
    hr = m_pFilter2->PrepareSubscriptions(m_pControl2, guidPartition, guidEventClassPartition);
    if (FAILED(hr))
        ES_FAIL_HR(hr, 0x36);
    hr = pfnFire2(m_eventClass2, &info);
    if (FAILED(hr))
        EsLogEventHr(0x36, 0x80001101, hr, 1, s_rgpszMethods[args->m_type]);
    SysFreeString(info.objectId);
    SysFreeString(info.partitionId);
    SysFreeString(info.applicationId);

    if (args->m_hDone != NULL)
    {
        SetEvent(args->m_hDone);
        CloseHandle(args->m_hDone);
    }
    delete args;
}

// the end of a wait without messages (part of 76b95a34): with nothing posted meanwhile, the thread
// releases the event classes and ends (TRUE)
BOOL CNotifyThread::GoIdle()
{
    MSG msg;
    CLock lock(&m_lock);
    if (PeekMessageW(&msg, NULL, 0, 0, PM_NOREMOVE))
    {
        lock.UnLock();
        return FALSE;
    }
    if (m_pControl == NULL)
        ES_FAILFAST(ES_MSG_INTERNAL_ERROR, 0x36);
    if (m_pControl2 == NULL)
        ES_FAILFAST(ES_MSG_INTERNAL_ERROR, 0x36);
    if (m_eventClass == NULL)
        ES_FAILFAST(ES_MSG_INTERNAL_ERROR, 0x36);
    if (m_eventClass2 == NULL)
        ES_FAILFAST(ES_MSG_INTERNAL_ERROR, 0x36);
    ReleaseEventClasses();
    m_fIdle = TRUE;
    ResetEvent(m_hStarted);
    lock.UnLock();
    return TRUE;
}

// one wait of 76b95a34; TRUE when the thread ends
BOOL CNotifyThread::RunMessages()
{
    MSG msg;
    DWORD dwWait = MsgWaitForMultipleObjects(0, NULL, FALSE, ES_THREAD_IDLE_TIMEOUT, QS_ALLINPUT);
    if (dwWait == WAIT_FAILED)
        ES_FAIL_WIN32("MsgWaitForMultipleObjects", 0x36);
    if (dwWait == WAIT_OBJECT_0)
    {
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE))
        {
            if (msg.message == WM_QUIT)
            {
                ReleaseEventClasses();
                return TRUE;
            }
            if (msg.message != ES_WM_NOTIFY)
                continue;
            CNotifyArgs* args = (CNotifyArgs*)msg.lParam;
            ES_ASSERT(args != 0, 0x36);
            FireChange(args);
        }
        return FALSE;
    }
    if (dwWait == WAIT_TIMEOUT)
        return GoIdle();
    return FALSE;
}

// 76b95a34 (the binary's one function with __try is split here: its lock is an object with a
// destructor, which this compiler cannot have beside a __try)
void CNotifyThread::Run()
{
    MSG msg;
    PeekMessageW(&msg, NULL, WM_USER, WM_USER, PM_NOREMOVE);    // the message queue
    SetEvent(m_hStarted);
    for (;;)
    {
        HRESULT hr;
        ES_TRY
            if (RunMessages())
                return;
        ES_CATCH(hr)
    }
}

//+---------------------------------------------------------------------------------------------
// CNotifyManager
//----------------------------------------------------------------------------------------------

// the methods of ICollectionNotify by EOC_ChangeType (76ba0170): a new subscription calls the first
// method, a modified one the second, a deleted one the third (estier2.idl names them ItemAdded,
// ItemRemoved, ItemChanged: the names of the second and third look swapped against this use)
static HRESULT NotifySinkNew(ICollectionNotify* pNotify, LPCWSTR pszKey)
{
    return pNotify->ItemAdded(pszKey);
}

static HRESULT NotifySinkModified(ICollectionNotify* pNotify, LPCWSTR pszKey)
{
    return pNotify->ItemRemoved(pszKey);
}

static HRESULT NotifySinkDeleted(ICollectionNotify* pNotify, LPCWSTR pszKey)
{
    return pNotify->ItemChanged(pszKey);
}

static const PFN_ES_NOTIFY_SINK s_rgpfnNotifySink[3] =
{
    NotifySinkNew, NotifySinkModified, NotifySinkDeleted
};

// 76b953ef
CNotifyManager::CNotifyManager(CEventSystemTier2* pEventSystem)
    : m_sinks(10), m_rwlock(0), m_thread(pEventSystem)
{
}

// 76b95415 (the entries of the sinks still advised are not freed: the binary's)
CNotifyManager::~CNotifyManager()
{
    m_sinks.RemoveAll();
}

// 76b95e83: a sink advised again counts; a new one gets the static cloaking blanket
HRESULT CNotifyManager::Advise(ICollectionNotify* pNotify)
{
    HRESULT hr = S_OK;
    ES_SINK* pSink;

    m_rwlock.LockWrite();
    if (m_sinks.Lookup(pNotify, pSink))
    {
        pSink->cAdvise++;
    }
    else
    {
        hr = EsSetCloakingBlanket(pNotify, EOAC_STATIC_CLOAKING);
        if (SUCCEEDED(hr))
        {
            pSink = (ES_SINK*)CoTaskMemAlloc(sizeof(ES_SINK));
            if (pSink != NULL)
            {
                pSink->pNotify = pNotify;
                pSink->cAdvise = 1;
            }
            if (pSink == NULL)
            {
                hr = E_OUTOFMEMORY;
            }
            else
            {
                pNotify->AddRef();
                m_sinks[pNotify] = pSink;
            }
        }
    }
    m_rwlock.UnlockWrite();
    return hr;
}

// 76b95626: S_FALSE for a sink that is not advised
HRESULT CNotifyManager::Unadvise(ICollectionNotify* pNotify)
{
    HRESULT hr = S_OK;
    ES_SINK* pSink;

    m_rwlock.LockWrite();
    if (m_sinks.Lookup(pNotify, pSink))
    {
        if (--pSink->cAdvise == 0)
        {
            pSink->pNotify->Release();
            hr = m_sinks.RemoveKey(pNotify) ? S_OK : S_FALSE;
            CoTaskMemFree(pSink);
        }
    }
    else
    {
        hr = S_FALSE;
    }
    m_rwlock.UnlockWrite();
    return hr;
}

// 76b9568d: each sink (out of the lock) gets the key; a sink whose server is gone is unadvised
void CNotifyManager::NotifySinks(LPCWSTR pszKey, PFN_ES_NOTIFY_SINK pfnNotify)
{
    m_rwlock.LockRead();
    int cSinks = (int)m_sinks.GetCount();
    ICollectionNotify** rgpNotify = (ICollectionNotify**)_alloca((cSinks * sizeof(void*) + 3) & ~3);
    POSITION pos = m_sinks.GetStartPosition();
    ICollectionNotify** ppNext = rgpNotify;
    while (pos != NULL)
    {
        ICollectionNotify* pKey;
        ES_SINK* pSink = NULL;
        m_sinks.GetNextAssoc(pos, pKey, pSink);
        pSink->pNotify->AddRef();
        *ppNext++ = pSink->pNotify;
    }
    m_rwlock.UnlockRead();

    for (int i = 0; i < cSinks; i++)
    {
        HRESULT hr = pfnNotify(rgpNotify[i], pszKey);
        if (ES_IS_SERVER_GONE(hr))
            Unadvise(rgpNotify[i]);
        rgpNotify[i]->Release();
    }
}

// 76b9615e
void CNotifyManager::NotifyEventClass(EOC_ChangeType changeType, LPCWSTR pszKey,
                                      LPCWSTR pszPartitionID)
{
    m_thread.Post(changeType, pszKey, ES_OBJECT_EVENTCLASS, pszPartitionID);
}

// 76b9612e (the method name and the event class ID are not used)
void CNotifyManager::NotifySubscription(EOC_ChangeType changeType, LPCWSTR pszKey,
                                        LPCWSTR /* pszMethodName */,
                                        LPCWSTR /* pszEventClassID */,
                                        LPCWSTR pszEventClassPartitionID)
{
    NotifySinks(pszKey, s_rgpfnNotifySink[changeType]);
    m_thread.Post(changeType, pszKey, ES_OBJECT_SUBSCRIPTION, pszEventClassPartitionID);
}

//+---------------------------------------------------------------------------------------------
// CTransientVerifier
//----------------------------------------------------------------------------------------------

// 76b94aef
CVerifyArgs::CVerifyArgs(LPCWSTR pszID)
{
    m_bstrID = SysAllocString(pszID);
    if (m_bstrID == NULL)
        ES_FAILFAST(ES_MSG_OUT_OF_MEMORY, ES_CAT_TIER2);
}

// 76b94b3d
CTransientVerifier::CTransientVerifier(CEventSystemTier2* pEventSystem)
    : m_lock(500)
{
    m_threadId = 0;
    m_threadHandle = NULL;
    m_hStarted = NULL;
    m_pEventSystem = pEventSystem;
    m_fIdle = TRUE;
    m_hStarted = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (m_hStarted == NULL)
        ES_FAIL_WIN32("CreateEvent", ES_CAT_TIER2);
}

// 76b94b93
CTransientVerifier::~CTransientVerifier()
{
    ES_ASSERT(m_threadHandle == 0, ES_CAT_TIER2);
    if (m_hStarted != NULL)
        CloseHandle(m_hStarted);
}

// 76b94bd2
void CTransientVerifier::Shutdown()
{
    if (m_threadHandle == NULL)
        return;

    CLock lock(&m_lock);
    if (!m_fIdle)
    {
        if (!PostThreadMessageW(m_threadId, WM_QUIT, 0, 0))
        {
            lock.UnLock();
            ES_FAIL_WIN32("PostThreadMessage", ES_CAT_TIER2);
        }
    }
    lock.UnLock();
    WaitForSingleObject(m_threadHandle, 10000);
    CloseHandle(m_threadHandle);
    m_threadHandle = NULL;
}

// 76b95495: no failure is reported (a thread that does not start, a message that is not posted)
void CTransientVerifier::Verify(LPCWSTR pszID)
{
    CLock lock(&m_lock);

    if (m_fIdle)
    {
        if (m_threadHandle != NULL)
        {
            CloseHandle(m_threadHandle);
            m_threadHandle = NULL;
        }
        m_threadHandle = CreateThread(NULL, 0, ThreadProc, this, 0, &m_threadId);
        if (m_threadHandle == NULL)
            return;
        m_fIdle = FALSE;
    }
    if (WaitForSingleObject(m_hStarted, INFINITE) != WAIT_OBJECT_0)
        return;

    CVerifyArgs* pArgs = new CVerifyArgs(pszID);
    if (pArgs != NULL)
    {
        if (!PostThreadMessageW(m_threadId, ES_WM_VERIFY, 0, (LPARAM)pArgs))
            delete pArgs;
    }
}

// 76b950f6
DWORD WINAPI CTransientVerifier::ThreadProc(void* pv)
{
    HRESULT hr = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if (SUCCEEDED(hr))
    {
        ((CTransientVerifier*)pv)->Run();
        CoUninitialize();
    }
    return hr;
}

// one transient subscriber checked (part of 76b94c55): a server that is gone (on the way to the
// object or on the QueryInterface) means the subscription is removed (unless it was registered
// again since); a removal that fails is logged (0xC000120D). (The binary frees the logged string in
// each round's __finally without clearing it, so that the next round frees it again; here it is
// cleared.)
void CTransientVerifier::VerifyOne(CVerifyArgs* args, BSTR* pbstrLog)
{
    IUnknown* punk = NULL;
    IUnknown* punkPing = NULL;
    __try
    {
        BOOL fGone = FALSE;
        DWORD dwCookie = 0;
        HRESULT hr = m_pEventSystem->GetTransientObjectAndCookie(args->m_bstrID, &punk, &dwCookie);
        if (SUCCEEDED(hr))
        {
            if (punk != NULL)
            {
                HRESULT hrPing = punk->QueryInterface(IID_ITransientSubscriberPing, (void**)&punkPing);
                if (SUCCEEDED(hrPing))
                {
                    if (punkPing != NULL)
                        punkPing->Release();
                    punkPing = NULL;
                }
                else if (hrPing == E_NOINTERFACE)
                {
                    punkPing = NULL;
                }
                else
                {
                    fGone = TRUE;
                }
            }
        }
        else if (ES_IS_SERVER_GONE(hr))
        {
            fGone = TRUE;
        }

        if (fGone)
        {
            HRESULT hrRemove = m_pEventSystem->RemoveByIDIfCookie(ES_OBJECT_SUBSCRIPTION,
                                                                  args->m_bstrID, FALSE, dwCookie);
            if (FAILED(hrRemove))
            {
                *pbstrLog = SysAllocString(L"EventSystem.EventSubscription");
                if (*pbstrLog == NULL)
                    ES_FAILFAST(ES_MSG_OUT_OF_MEMORY, ES_CAT_TIER2);
                EsLogEventHr(ES_CAT_TIER2, 0xC000120D, hrRemove, 2, *pbstrLog, args->m_bstrID);
            }
        }
    }
    __finally
    {
        if (punk != NULL)
            punk->Release();
        if (punkPing != NULL)
            punkPing->Release();
        SysFreeString(*pbstrLog);
        *pbstrLog = NULL;
    }
}

// the end of a wait without messages (part of 76b94c55)
BOOL CTransientVerifier::GoIdle()
{
    MSG msg;
    CLock lock(&m_lock);
    if (PeekMessageW(&msg, NULL, 0, 0, PM_NOREMOVE))
    {
        lock.UnLock();
        return FALSE;
    }
    m_fIdle = TRUE;
    ResetEvent(m_hStarted);
    lock.UnLock();
    return TRUE;
}

// one wait of 76b94c55; TRUE when the thread ends
BOOL CTransientVerifier::RunMessages()
{
    MSG msg;
    BSTR bstrLog = NULL;
    DWORD dwWait = MsgWaitForMultipleObjects(0, NULL, FALSE, ES_THREAD_IDLE_TIMEOUT, QS_ALLINPUT);
    if (dwWait == WAIT_FAILED)
        ES_FAIL_WIN32("MsgWaitForMultipleObjects", ES_CAT_TIER2);
    if (dwWait == WAIT_OBJECT_0)
    {
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE))
        {
            if (msg.message == WM_QUIT)
                return TRUE;
            if (msg.message != ES_WM_VERIFY)
                continue;
            CVerifyArgs* args = (CVerifyArgs*)msg.lParam;
            ES_ASSERT(args != 0, ES_CAT_TIER2);
            VerifyOne(args, &bstrLog);
            if (args != NULL)
                delete args;
        }
        return FALSE;
    }
    if (dwWait == WAIT_TIMEOUT)
        return GoIdle();
    return FALSE;
}

// 76b94c55 (split as CNotifyThread::Run is)
void CTransientVerifier::Run()
{
    MSG msg;
    PeekMessageW(&msg, NULL, WM_USER, WM_USER, PM_NOREMOVE);
    SetEvent(m_hStarted);
    for (;;)
    {
        HRESULT hr;
        ES_TRY
            if (RunMessages())
                return;
        ES_CATCH(hr)
    }
}
