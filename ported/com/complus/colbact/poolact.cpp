//
// poolact.cpp: the application pooling activator of colbact.dll (CLSID 68C67565), written after the
// x86 image of the XP SP1 CD (comsvcs\colbact of the COM+ tree, which no tree has). It runs in the
// SCM (rpcss) for a COM+ server application that has a pool size (IComApplInfo2): it keeps the
// processes of the application the SCM knows (ISCMProcessControl of rpcss, through its
// GetRPCSSInfo), starts processes up to the pool size, then gives the activations to the ready
// processes in turn (the process request types 1, start one, and 2, this process, of
// ISpecialSystemProperties through IServerLocationInfo::SetProcess). A start is remembered for a
// minute as a hint, so that one activation does not start two processes.
//

#include "colbact.h"

extern "C" ULONG __cdecl DbgPrint(PCSTR Format, ...);

#define PRT_START_NEW_PROCESS   1
#define PRT_USE_PROCESS         2

typedef HRESULT (STDAPICALLTYPE *PFN_GETRPCSSINFO)(REFCLSID rclsid, REFIID riid, void **ppv);

static PFN_GETRPCSSINFO g_pfnGetRPCSSInfo;
static BOOL g_fTraceApplicationPools;

CSemExclusive g_csApplicationPools(500);
CSafeGuidToInterfaceMap g_mapApplicationPools(17);

//
// A process of the application (its id and creation time), and a start in progress (the time it
// was asked).
//

struct CPoolServer : public CLinkable
{
    FILETIME m_ftCreated;
    DWORD m_pid;
    DWORD m_dwReserved;
};

struct CPoolHint : public CLinkable
{
    FILETIME m_ftRequested;
    DWORD m_dwReserved[2];
};

class CApplicationPool : public IUnknown
{
public:
    CApplicationPool(GUID guidApplId);
    virtual ~CApplicationPool();

    STDMETHOD(QueryInterface)(REFIID riid, void **ppv);
    STDMETHOD_(ULONG, AddRef)();
    STDMETHOD_(ULONG, Release)();
    virtual HRESULT Init(IComApplInfo2 *pApplInfo);
    virtual HRESULT Activate(BOOL fGetClassObject, IUnknown *pUnkOuter, IActivationPropertiesIn *pActIn,
                             IActivationPropertiesOut **ppActOut);

private:
    void Trace(LPCSTR pszMessage);
    HRESULT CompareLists(IEnumSCMProcessInfo *pEnum, BOOL *pfSame);
    HRESULT Refresh(IEnumSCMProcessInfo *pEnum);
    HRESULT AddServer(SCMProcessInfo *pInfo);
    HRESULT ClearList(CListHeader *pList, ULONG *pcEntries);
    HRESULT AddHint();
    HRESULT ExpireHints();
    HRESULT TrimHints(ULONG cHints);
    DWORD PickServer();
    HRESULT TryExisting(ISCMProcessControl *pSCM, BOOL fGetClassObject, IUnknown *pUnkOuter,
                        IActivationPropertiesIn *pActIn, IActivationPropertiesOut **ppActOut, BOOL *pfDone);
    HRESULT StartOrPick(ISCMProcessControl *pSCM, BOOL fGetClassObject, IUnknown *pUnkOuter,
                        IActivationPropertiesIn *pActIn, IActivationPropertiesOut **ppActOut);

    LONG m_cRef;
    ULONG m_cPoolSize;
    ULONG m_cServers;           // ready, not paused, not retired
    ULONG m_cNotReady;
    ULONG m_cPaused;
    ULONG m_cHints;
    LONG m_lNextServer;
    GUID m_guidApplId;
    CListHeader m_listServers;
    CListHeader m_listHints;
    UTSemReadWrite m_sem;
};

static HRESULT LoadGetRPCSSInfo()
{
    if (g_pfnGetRPCSSInfo == NULL) {
        CLock lock(&g_csApplicationPools);

        if (g_pfnGetRPCSSInfo == NULL) {
            HMODULE hModule = GetModuleHandleW(L"rpcss.dll");
            if (hModule != NULL) {
                g_pfnGetRPCSSInfo = (PFN_GETRPCSSINFO)GetProcAddress(hModule, "GetRPCSSInfo");
            }
        }
    }

    return g_pfnGetRPCSSInfo != NULL ? S_OK : E_UNEXPECTED;
}

static HRESULT SetProcess(IActivationPropertiesIn *pActIn, DWORD pid, DWORD dwPRT)
{
    IServerLocationInfo *pServerLocation = NULL;

    HRESULT hr = pActIn->QueryInterface(IID_IServerLocationInfo, (void **)&pServerLocation);
    if (SUCCEEDED(hr)) {
        hr = pServerLocation->SetProcess(pid, dwPRT);
    }

    if (pServerLocation != NULL) {
        pServerLocation->Release();
    }

    return hr;
}

CApplicationPool::CApplicationPool(GUID guidApplId)
    : m_sem(0)
{
    m_cPoolSize = 0;
    m_cServers = 0;
    m_cNotReady = 0;
    m_cPaused = 0;
    m_cHints = 0;
    m_lNextServer = 0;
    m_cRef = 1;
    Trace("Constructor");
    m_guidApplId = guidApplId;
}

CApplicationPool::~CApplicationPool()
{
    Trace("Destructor");
    ClearList(&m_listServers, &m_cServers);
    ClearList(&m_listHints, &m_cHints);
}

void CApplicationPool::Trace(LPCSTR pszMessage)
{
    char szBuffer[1000];

    if (g_fTraceApplicationPools) {
        sprintf(szBuffer, "ACT: %s (this=%p, Act=%d, Paused=%d, Std=%d, Hints=%d)\n", pszMessage, this, m_cServers,
                m_cPaused, m_cNotReady, m_cHints);
        DbgPrint(szBuffer);
    }
}

STDMETHODIMP CApplicationPool::QueryInterface(REFIID riid, void **ppv)
{
    if (ppv == NULL) {
        return E_POINTER;
    }

    *ppv = NULL;
    if (riid == IID_IUnknown || riid == IID_IApplicationPool) {
        *ppv = this;
        AddRef();
        return S_OK;
    }

    return E_NOINTERFACE;
}

STDMETHODIMP_(ULONG) CApplicationPool::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

STDMETHODIMP_(ULONG) CApplicationPool::Release()
{
    ULONG cRef = g_mapApplicationPools.DecrementRefCount(m_guidApplId, &m_cRef);
    if (cRef == 0) {
        delete this;
    }

    return cRef;
}

HRESULT CApplicationPool::Init(IComApplInfo2 *pApplInfo)
{
    HRESULT hr = LoadGetRPCSSInfo();
    if (FAILED(hr)) {
        return hr;
    }

    m_sem.LockWrite();
    DWORD cPoolSize;
    hr = pApplInfo->GetConcurrentApps(&cPoolSize);
    if (SUCCEEDED(hr)) {
        if (cPoolSize == 0) {
            hr = E_UNEXPECTED;
        } else {
            m_cPoolSize = cPoolSize;
        }
    }

    m_sem.UnlockWrite();
    return hr;
}

HRESULT CApplicationPool::ClearList(CListHeader *pList, ULONG *pcEntries)
{
    *pcEntries = 0;
    while (!pList->IsEmpty()) {
        CLinkable *p = pList->First();

        p->Remove();
        CoTaskMemFree(p);
    }

    return S_OK;
}

HRESULT CApplicationPool::AddServer(SCMProcessInfo *pInfo)
{
    CPoolServer *pServer = (CPoolServer *)CoTaskMemAlloc(sizeof(CPoolServer));
    if (pServer == NULL) {
        return E_OUTOFMEMORY;
    }

    new (pServer) CLinkable();
    pServer->m_pid = pInfo->pidProcess;
    pServer->m_ftCreated = pInfo->ftCreated;
    m_listServers.InsertFirst(pServer);
    m_cServers++;
    return S_OK;
}

HRESULT CApplicationPool::AddHint()
{
    CPoolHint *pHint = (CPoolHint *)CoTaskMemAlloc(sizeof(CPoolHint));
    if (pHint == NULL) {
        return E_OUTOFMEMORY;
    }

    new (pHint) CLinkable();
    GetSystemTimeAsFileTime(&pHint->m_ftRequested);
    m_listHints.InsertLast(pHint);
    m_cHints++;
    return S_OK;
}

//
// Hints older than a minute are dropped.
//

HRESULT CApplicationPool::ExpireHints()
{
    ULARGE_INTEGER ulNow;
    FILETIME ftNow;

    GetSystemTimeAsFileTime(&ftNow);
    ulNow.LowPart = ftNow.dwLowDateTime;
    ulNow.HighPart = ftNow.dwHighDateTime;

    CLinkable *p = m_listHints.First();
    while (p != &m_listHints) {
        CPoolHint *pHint = (CPoolHint *)p;
        ULARGE_INTEGER ulExpiry;

        ulExpiry.LowPart = pHint->m_ftRequested.dwLowDateTime;
        ulExpiry.HighPart = pHint->m_ftRequested.dwHighDateTime;
        ulExpiry.QuadPart += 600000000;
        if (ulExpiry.QuadPart > ulNow.QuadPart) {
            break;
        }

        CLinkable *pNext = p->Next();
        m_cHints--;
        p->Remove();
        CoTaskMemFree(p);
        p = pNext;
    }

    return S_OK;
}

//
// Processes that appeared consume the oldest hints.
//

HRESULT CApplicationPool::TrimHints(ULONG cHints)
{
    if (m_listHints.IsEmpty()) {
        return S_OK;
    }

    if (cHints >= m_cHints) {
        return ClearList(&m_listHints, &m_cHints);
    }

    while (cHints-- != 0) {
        CPoolHint *pOldest = (CPoolHint *)m_listHints.First();

        for (CLinkable *p = m_listHints.First(); p != &m_listHints; p = p->Next()) {
            if (CompareFileTime(&((CPoolHint *)p)->m_ftRequested, &pOldest->m_ftRequested) < 0) {
                pOldest = (CPoolHint *)p;
            }
        }

        pOldest->Remove();
        m_cHints--;
        CoTaskMemFree(pOldest);
    }

    return S_OK;
}

DWORD CApplicationPool::PickServer()
{
    if (m_cServers == 0) {
        return 0xffffffff;
    }

    ULONG n = (ULONG)InterlockedIncrement(&m_lNextServer) % m_cServers;
    CLinkable *p = m_listServers.First();
    while (n-- != 0) {
        p = p->Next();
    }

    return ((CPoolServer *)p)->m_pid;
}

//
// The processes the SCM knows, against the ones kept: ready ones must all be kept, and the counts
// of ready, paused and starting processes the same.
//

HRESULT CApplicationPool::CompareLists(IEnumSCMProcessInfo *pEnum, BOOL *pfSame)
{
    ULONG cReady = 0;
    ULONG cNotReady = 0;
    ULONG cPaused = 0;
    BOOL fDifferent = FALSE;
    SCMProcessInfo *pInfo;
    HRESULT hr;

    if (pEnum == NULL) {
        *pfSame = (m_cServers == 0 && m_cPaused == 0);
        return S_OK;
    }

    hr = pEnum->Reset();
    if (FAILED(hr)) {
        return hr;
    }

    while ((hr = pEnum->Next(1, &pInfo, NULL)) == S_OK) {
        if (!(pInfo->dwState & SPIF_READY)) {
            cNotReady++;

        } else if (pInfo->dwState & SPIF_PAUSED) {
            cPaused++;

        } else if (!(pInfo->dwState & SPIF_RETIRED)) {
            CLinkable *p;

            cReady++;
            for (p = m_listServers.First(); p != &m_listServers; p = p->Next()) {
                if (((CPoolServer *)p)->m_pid == pInfo->pidProcess) {
                    break;
                }
            }

            if (p == &m_listServers) {
                fDifferent = TRUE;
                hr = S_FALSE;
                break;
            }
        }
    }

    if (hr != S_FALSE) {
        return hr;
    }

    if (cReady != m_cServers || cPaused != m_cPaused || cNotReady != m_cNotReady) {
        fDifferent = TRUE;
    }

    *pfSame = !fDifferent;
    return S_OK;
}

HRESULT CApplicationPool::Refresh(IEnumSCMProcessInfo *pEnum)
{
    SCMProcessInfo *pInfo;
    HRESULT hr;

    m_cNotReady = 0;
    m_cPaused = 0;
    if (pEnum == NULL) {
        return S_OK;
    }

    pEnum->Reset();
    while ((hr = pEnum->Next(1, &pInfo, NULL)) == S_OK) {
        if (!(pInfo->dwState & SPIF_READY)) {
            m_cNotReady++;

        } else if (pInfo->dwState & SPIF_PAUSED) {
            m_cPaused++;

        } else if (!(pInfo->dwState & SPIF_RETIRED)) {
            hr = AddServer(pInfo);
            if (FAILED(hr)) {
                return hr;
            }
        }
    }

    return hr == S_FALSE ? S_OK : hr;
}

//
// With all the processes of the pool running and the lists as kept, an activation goes to one of
// them under the read lock.
//

HRESULT CApplicationPool::TryExisting(ISCMProcessControl *pSCM, BOOL fGetClassObject, IUnknown *pUnkOuter,
                                      IActivationPropertiesIn *pActIn, IActivationPropertiesOut **ppActOut, BOOL *pfDone)
{
    IEnumSCMProcessInfo *pEnum = NULL;
    BOOL fSame = FALSE;
    HRESULT hr;

    *pfDone = FALSE;
    m_sem.LockRead();
    hr = pSCM->FindApplication(m_guidApplId, &pEnum);
    if (FAILED(hr)) {
        m_sem.UnlockRead();
        goto Done;
    }

    hr = CompareLists(pEnum, &fSame);
    if (FAILED(hr) || !fSame || m_cPaused + m_cServers < m_cPoolSize) {
        m_sem.UnlockRead();
        goto Done;
    }

    *pfDone = TRUE;
    if (m_cServers == 0) {
        m_sem.UnlockRead();
        hr = CO_E_SERVER_PAUSED;
        goto Done;
    }

    DWORD pid = PickServer();
    m_sem.UnlockRead();
    hr = SetProcess(pActIn, pid, PRT_USE_PROCESS);
    if (SUCCEEDED(hr)) {
        hr = fGetClassObject ? pActIn->DelegateGetClassObject(ppActOut) : pActIn->DelegateCreateInstance(pUnkOuter, ppActOut);
    }

Done:
    if (pEnum != NULL) {
        pEnum->Release();
    }

    return hr;
}

//
// Under the write lock: the lists made again if they changed, then a new process while the pool
// is short (unless one is already starting), or one of the running ones.
//

HRESULT CApplicationPool::StartOrPick(ISCMProcessControl *pSCM, BOOL fGetClassObject, IUnknown *pUnkOuter,
                                      IActivationPropertiesIn *pActIn, IActivationPropertiesOut **ppActOut)
{
    IEnumSCMProcessInfo *pEnum = NULL;
    BOOL fSame = FALSE;
    BOOL fLocked = TRUE;
    DWORD dwPRT;
    DWORD pid;
    HRESULT hr;

    m_sem.LockWrite();
    hr = pSCM->FindApplication(m_guidApplId, &pEnum);
    if (FAILED(hr)) {
        goto Done;
    }

    hr = CompareLists(pEnum, &fSame);
    if (FAILED(hr)) {
        goto Done;
    }

    if (!fSame) {
        Trace("lists different, re-calibrating");
        ULONG cBefore = m_cServers + m_cPaused;
        hr = ClearList(&m_listServers, &m_cServers);
        if (FAILED(hr)) {
            goto Done;
        }

        hr = Refresh(pEnum);
        if (FAILED(hr)) {
            goto Done;
        }

        if (m_cServers + m_cPaused > cBefore) {
            hr = TrimHints(m_cServers + m_cPaused - cBefore);
            if (FAILED(hr)) {
                goto Done;
            }
        }
    }

    hr = ExpireHints();
    if (FAILED(hr)) {
        goto Done;
    }

    if (pEnum != NULL) {
        pEnum->Release();
        pEnum = NULL;
    }

    if (m_cServers == m_cPoolSize) {
        Trace("correct # of servers");
        goto Pick;
    }

    if (m_cServers == 0) {
        if (m_cPaused >= m_cPoolSize) {
            hr = CO_E_SERVER_PAUSED;
            goto Done;
        }

        //
        // (No hint is kept for this start, and the request is made under the lock.)
        //

        Trace("zero servers, starting new one");
        dwPRT = PRT_START_NEW_PROCESS;
        pid = 0;
        goto Activate;
    }

    if (m_cPaused + m_cNotReady + m_cServers < m_cPoolSize) {
        if (m_cHints > 0 && m_cServers > 0) {
            Trace("not enough servers but 1+ pending");
            goto Pick;
        }

        Trace("not enough servers, starting another");
        dwPRT = PRT_START_NEW_PROCESS;
        pid = 0;
        hr = AddHint();
        if (FAILED(hr)) {
            goto Done;
        }

        goto Unlock;
    }

    Trace("default action");

Pick:
    pid = PickServer();
    dwPRT = PRT_USE_PROCESS;

Unlock:
    m_sem.UnlockWrite();
    fLocked = FALSE;

Activate:
    hr = SetProcess(pActIn, pid, dwPRT);
    if (SUCCEEDED(hr)) {
        hr = fGetClassObject ? pActIn->DelegateGetClassObject(ppActOut) : pActIn->DelegateCreateInstance(pUnkOuter, ppActOut);
    }

Done:
    if (fLocked) {
        m_sem.UnlockWrite();
    }

    if (pEnum != NULL) {
        pEnum->Release();
    }

    return hr;
}

HRESULT CApplicationPool::Activate(BOOL fGetClassObject, IUnknown *pUnkOuter, IActivationPropertiesIn *pActIn,
                                   IActivationPropertiesOut **ppActOut)
{
    ISCMProcessControl *pSCM = NULL;
    BOOL fDone;

    HRESULT hr = g_pfnGetRPCSSInfo(CLSID_RPCSSInfo, IID_ISCMProcessControl, (void **)&pSCM);
    if (SUCCEEDED(hr)) {
        hr = TryExisting(pSCM, fGetClassObject, pUnkOuter, pActIn, ppActOut, &fDone);
        if (SUCCEEDED(hr) && !fDone) {
            hr = StartOrPick(pSCM, fGetClassObject, pUnkOuter, pActIn, ppActOut);
        }
    }

    if (pSCM != NULL) {
        pSCM->Release();
    }

    return hr;
}

static IUnknown *__stdcall CreateApplicationPool(REFGUID guidApplId, void *pv)
{
    UNREFERENCED_PARAMETER(pv);

    void *p = CoTaskMemAlloc(sizeof(CApplicationPool));
    return p != NULL ? new (p) CApplicationPool(guidApplId) : NULL;
}

//
// The activator: the pool of the class's application, found once.
//

class CApplicationPoolActivator : public CSystemActivatorBase
{
public:
    CApplicationPoolActivator() : m_cRef(0), m_pPool(NULL), m_guidApplId(GUID_NULL) {}

    virtual ~CApplicationPoolActivator()
    {
        if (m_pPool != NULL) {
            m_pPool->Release();
            m_pPool = NULL;
        }
    }

    STDMETHOD(QueryInterface)(REFIID riid, void **ppv)
    {
        if (ppv == NULL) {
            return E_POINTER;
        }

        *ppv = NULL;
        if (riid == IID_IUnknown || riid == IID_ISystemActivator) {
            *ppv = this;
            AddRef();
            return S_OK;
        }

        return E_NOINTERFACE;
    }

    STDMETHOD_(ULONG, AddRef)()     { return InterlockedIncrement(&m_cRef); }

    STDMETHOD_(ULONG, Release)()
    {
        LONG cRef = InterlockedDecrement(&m_cRef);
        if (cRef == 0) {
            delete this;
        }

        return cRef;
    }

    STDMETHOD(GetClassObject)(IActivationPropertiesIn *pActProperties, IActivationPropertiesOut **ppActPropsOut)
    {
        return Activate(TRUE, NULL, pActProperties, ppActPropsOut);
    }

    STDMETHOD(CreateInstance)(IUnknown *pUnkOuter, IActivationPropertiesIn *pActProperties, IActivationPropertiesOut **ppActPropsOut)
    {
        return Activate(FALSE, pUnkOuter, pActProperties, ppActPropsOut);
    }

private:
    HRESULT Activate(BOOL fGetClassObject, IUnknown *pUnkOuter, IActivationPropertiesIn *pActIn, IActivationPropertiesOut **ppActOut)
    {
        if (m_pPool == NULL) {
            HRESULT hr = GetPool(pActIn);
            if (FAILED(hr)) {
                return hr;
            }
        }

        return m_pPool->Activate(fGetClassObject, pUnkOuter, pActIn, ppActOut);
    }

    HRESULT GetPool(IActivationPropertiesIn *pActIn);

    LONG m_cRef;
    CApplicationPool *m_pPool;
    GUID m_guidApplId;
};

HRESULT CApplicationPoolActivator::GetPool(IActivationPropertiesIn *pActIn)
{
    IComClassInfo *pClassInfo = NULL;
    IComApplInfo2 *pApplInfo = NULL;
    GUID *pguidApplId;
    HRESULT hr;

    if (m_pPool != NULL) {
        return S_OK;
    }

    CLock lock(&g_csApplicationPools);
    if (m_pPool != NULL) {
        return S_OK;
    }

    hr = pActIn->GetClassInfo(IID_IComClassInfo, (void **)&pClassInfo);
    if (FAILED(hr)) {
        goto Done;
    }

    hr = pClassInfo->GetApplication(IID_IComApplInfo2, (void **)&pApplInfo);
    if (FAILED(hr)) {
        goto Done;
    }

    hr = pApplInfo->GetApplId(&pguidApplId);
    if (FAILED(hr)) {
        goto Done;
    }

    m_guidApplId = *pguidApplId;
    IUnknown *punk = g_mapApplicationPools.LookupOrCreate(m_guidApplId, CreateApplicationPool, NULL);
    if (punk == NULL) {
        hr = E_OUTOFMEMORY;
        goto Done;
    }

    hr = punk->QueryInterface(IID_IApplicationPool, (void **)&m_pPool);
    if (SUCCEEDED(hr)) {
        hr = m_pPool->Init(pApplInfo);
        if (FAILED(hr)) {
            m_pPool->Release();
            m_pPool = NULL;
        }
    }

    punk->Release();

Done:
    if (pClassInfo != NULL) {
        pClassInfo->Release();
    }

    if (pApplInfo != NULL) {
        pApplInfo->Release();
    }

    return hr;
}

HRESULT CreateApplicationPoolActivator(REFIID riid, void **ppv)
{
    CApplicationPoolActivator *p = new CApplicationPoolActivator();
    if (p == NULL) {
        return E_OUTOFMEMORY;
    }

    HRESULT hr = p->QueryInterface(riid, ppv);
    if (*ppv == NULL) {
        CoTaskMemFree(p);
    }

    return hr;
}
