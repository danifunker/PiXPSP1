//
// notify.h: the change notifications of the event system of tier 2 (tier2\notify.cpp of the original
// tree): the ICollectionNotify sinks tier 1 advises (its caches of subscriptions), the thread that
// fires EventObjectChange and EventObjectChange2 to the subscribers of those event classes (with
// the publisher filter that picks them), and the thread that checks the transient subscribers are
// still alive.
//
// Reconstructed from es.dll of XP SP1 (76b93f7b-76b96177; no tree has the source).
//

#ifndef _NOTIFY_H_
#define _NOTIFY_H_

class CEventSystemTier2;

// the messages of the threads (WM_QUIT ends them)
#define ES_WM_NOTIFY                (WM_USER + 1)   // lParam: CNotifyArgs*
#define ES_WM_VERIFY                (WM_USER + 2)   // lParam: CVerifyArgs*
// a thread with nothing to do for so long ends (it starts again on demand)
#define ES_THREAD_IDLE_TIMEOUT      120000

// ---- a change to fire (0x14 bytes) ------------------------------------------------------------
class CNotifyArgs
{
public:
    CNotifyArgs(EOC_ChangeType changeType, LPCWSTR pszKey, ES_OBJECT_TYPE type, HANDLE hDone,
                LPCWSTR pszPartitionID);                                            // 76b93f7b
    ~CNotifyArgs();                                                                 // 76b93fe5

    EOC_ChangeType m_changeType;            // +00
    BSTR m_bstrKey;                         // +04 the object's key "ID-PARTITION-APPLICATION"
    ES_OBJECT_TYPE m_type;                  // +08
    HANDLE m_hDone;                         // +0c set when fired (a removal waits for it)
    BSTR m_bstrPartitionID;                 // +10 the partition of the event class concerned
};

// ---- the publisher filter of EventObjectChange / EventObjectChange2 (0x60 bytes) ---------------
// The event class calls PrepareToFire, then the event method on the filter, which fires it to the
// subscriptions of the method in the partitions concerned, and, for EventObjectChange2, only to
// those whose publisher property "Criteria" the changed object matches.
class CChangeFilter : public IMultiInterfacePublisherFilter, public IEventObjectChange,
                      public IEventObjectChange2
{
public:
    CChangeFilter(CEventSystemTier2* pEventSystem, IMultiInterfaceEventControl* pControl,
                  REFCLSID clsidEventClass, REFIID iid);                            // 76b95435
    ~CChangeFilter();                                                               // 76b94151

    // IUnknown (the three bases share it: 76b95026, 76b95030 ... adjust this)
    STDMETHOD(QueryInterface)(REFIID riid, void** ppv);                              // 76b94194
    STDMETHOD_(ULONG, AddRef)();                                                     // 76b94223
    STDMETHOD_(ULONG, Release)();                                                    // 76b950ae

    // IMultiInterfacePublisherFilter
    STDMETHOD(Initialize)(IMultiInterfaceEventControl* pEIC);                        // 76b94234
    STDMETHOD(PrepareToFire)(REFIID iid, BSTR methodName, IFiringControl* firingControl); // 76b9423c

    // IEventObjectChange
    STDMETHOD(ChangedSubscription)(EOC_ChangeType changeType, BSTR bstrSubscriptionID); // 76b943aa
    STDMETHOD(ChangedEventClass)(EOC_ChangeType changeType, BSTR bstrEventClassID);  // 76b943bf
    STDMETHOD(ChangedPublisher)(EOC_ChangeType changeType, BSTR bstrPublisherID);    // 76b943d4

    // IEventObjectChange2
    STDMETHOD(ChangedSubscription)(COMEVENTSYSCHANGEINFO* pInfo);                    // 76b9482a
    STDMETHOD(ChangedEventClass)(COMEVENTSYSCHANGEINFO* pInfo);                      // 76b9483f

    // the subscriptions of the two methods (ChangedEventClass, ChangedSubscription) in a partition
    HRESULT PrepareSubscriptions(IMultiInterfaceEventControl* pControl, REFGUID guidPartitionID,
                                 REFGUID guidEventClassPartitionID);                // 76b94854

private:
    HRESULT Fire(ES_OBJECT_TYPE type, BSTR bstrObjectID);                           // 76b9426e
    HRESULT Fire2(ES_OBJECT_TYPE type, COMEVENTSYSCHANGEINFO* pInfo);               // 76b943dc
    HRESULT LogCriteriaFailure(IUnknown* punkSubscription, HRESULT hrMatch, BSTR bstrCriteria,
                               int iErrorIndex);

    LONG m_cRef;                            // +0c
    CEventSystemTier2* m_pEventSystem;      // +10
    IFiringControl* m_pFiringControl;       // +14
    CLSID m_clsidEventClass;                // +18
    IID m_iid;                              // +28
    IEnumEventObject* m_rgpEnum[2];         // +38 by ES_OBJECT_TYPE
    GUID m_guidPartitionID;                 // +40 of the subscriptions in m_rgpEnum
    GUID m_guidEventClassPartitionID;       // +50
};

// ---- the thread that fires the changes (0x48 bytes) ---------------------------------------------
class CNotifyThread
{
public:
    CNotifyThread(CEventSystemTier2* pEventSystem);                                 // 76b93ffc
    ~CNotifyThread();                                                               // 76b9504c

    // posts a change to the thread (started when needed); a removal waits until it was fired
    void Post(EOC_ChangeType changeType, LPCWSTR pszKey, ES_OBJECT_TYPE type,
              LPCWSTR pszPartitionID);                                              // 76b95f33
    void Shutdown();                                                                // 76b94064

private:
    static DWORD WINAPI ThreadProc(void* pv);                                      // 76b95f0d
    void Run();                                                                     // 76b95a34
    BOOL RunMessages();
    BOOL GoIdle();
    void FireChange(CNotifyArgs* pArgs);
    void GetEventClasses(IEventObjectChange** ppEventClass,
                         IEventObjectChange2** ppEventClass2);                     // 76b95759
    void ReleaseEventClasses();                                                     // 76b940e8

    IEventObjectChange* m_eventClass;       // +00
    IEventObjectChange2* m_eventClass2;     // +04
    IMultiInterfaceEventControl* m_pControl;  // +08
    IMultiInterfaceEventControl* m_pControl2; // +0c
    CChangeFilter* m_pFilter;               // +10 (the event class holds it)
    CChangeFilter* m_pFilter2;              // +14
    DWORD m_threadId;                       // +18
    HANDLE m_threadHandle;                  // +1c
    HANDLE m_hStarted;                      // +20 (manual) the thread has its message queue
    CEventSystemTier2* m_pEventSystem;      // +24
    CSemExclusive m_lock;                   // +28
    BOOL m_fIdle;                           // +44 no thread runs
};

// ---- the sinks of tier 1 and the notification thread (0x74 bytes, CEventSystemTier2 +0x48) ------
struct ES_SINK
{
    ICollectionNotify* pNotify;
    LONG cAdvise;
};

typedef HRESULT (*PFN_ES_NOTIFY_SINK)(ICollectionNotify* pNotify, LPCWSTR pszKey);

class CNotifyManager
{
public:
    CNotifyManager(CEventSystemTier2* pEventSystem);                                // 76b953ef
    ~CNotifyManager();                                                              // 76b95415

    HRESULT Advise(ICollectionNotify* pNotify);                                     // 76b95e83
    HRESULT Unadvise(ICollectionNotify* pNotify);                                   // 76b95626
    // an event class / a subscription changed
    void NotifyEventClass(EOC_ChangeType changeType, LPCWSTR pszKey,
                          LPCWSTR pszPartitionID);                                  // 76b9615e
    void NotifySubscription(EOC_ChangeType changeType, LPCWSTR pszKey, LPCWSTR pszMethodName,
                            LPCWSTR pszEventClassID, LPCWSTR pszEventClassPartitionID); // 76b9612e
    void Shutdown() { m_thread.Shutdown(); }                                         // 76b95044

private:
    void NotifySinks(LPCWSTR pszKey, PFN_ES_NOTIFY_SINK pfnNotify);                 // 76b9568d

    CMap<ICollectionNotify*, ICollectionNotify*, ES_SINK*, ES_SINK*> m_sinks;  // +00
    UTSemReadWrite m_rwlock;                // +1c
    CNotifyThread m_thread;                 // +2c
};

// ---- the check of the transient subscribers (0x30 bytes, CEventSystemTier2 +0xbc) --------------
class CVerifyArgs
{
public:
    CVerifyArgs(LPCWSTR pszID);                                                     // 76b94aef
    ~CVerifyArgs() { SysFreeString(m_bstrID); }                                     // 76b94b1e

    BSTR m_bstrID;                          // +00 the key of the transient subscription
};

class CTransientVerifier
{
public:
    CTransientVerifier(CEventSystemTier2* pEventSystem);                            // 76b94b3d
    ~CTransientVerifier();                                                          // 76b94b93

    // the thread checks that the subscriber of a transient subscription is still there (it
    // removes the subscription when not)
    void Verify(LPCWSTR pszID);                                                     // 76b95495
    void Shutdown();                                                                // 76b94bd2

private:
    static DWORD WINAPI ThreadProc(void* pv);                                      // 76b950f6
    void Run();                                                                     // 76b94c55
    BOOL RunMessages();
    BOOL GoIdle();
    void VerifyOne(CVerifyArgs* pArgs, BSTR* pbstrLog);

    DWORD m_threadId;                       // +00
    HANDLE m_threadHandle;                  // +04
    HANDLE m_hStarted;                      // +08
    CEventSystemTier2* m_pEventSystem;      // +0c
    CSemExclusive m_lock;                   // +10
    BOOL m_fIdle;                           // +2c
};

#endif // _NOTIFY_H_
