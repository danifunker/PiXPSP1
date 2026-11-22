//
// agent.h: the firing agent of COM+ Events (tier1\agent.cpp of the original tree): the object a
// publisher gets for a stored event class (CoCreateInstance of the event class's CLSID goes to
// es.dll's class object, dllmain.cpp, which makes one of these). It implements the event class's
// interfaces with call interceptors made of their type information (CoGetInterceptorFromTypeInfo);
// each call it intercepts is fired to the subscriptions of the method (a live collection of tier 2,
// kept up to date through ICollectionNotify) that pass their filter criteria, in sequence or in
// parallel (the work pool, with the event class's parallel firing timeout), or through the
// publisher filter (IPublisherFilter, IMultiInterfacePublisherFilter, with IFiringControl). It is
// IEventControl and IMultiInterfaceEventControl as well. A subscriber is the subscription's
// interface, the object of its moniker, or of its CLSID ("session:N!partition:{P}!new:{CLSID}" for
// a per-user subscription of a logged-on user).
//
// Reconstructed from es.dll of XP SP1 (76b7d045-76b81ec5; no tree has the source). The class names
// are ours; the members and the asserted names (_paramInfo, _psuccesses, _psubsOutstanding,
// _allSubscriptionsFired, _dwThreadId) are the binary's.
//

#ifndef _AGENT_H_
#define _AGENT_H_

#include <callobj.h>
#include "parser.h"

class CAgent;
class CInterfaceInfo;
class CInterfaceEntry;
class CFiringControl;

// the lists and the map of entries release them (76b81652); declared before any use of them
template<> void DestructElements<CInterfaceEntry*>(CInterfaceEntry** pElements, INT_PTR nCount);

// The flags of a parameter of an event method (QUERY_COLUMN::dwFlags): every parameter has
// QCOL_PARAM; QCOL_BYREF when it is passed by reference (VT_PTR), the frame then has its address.
#define QCOL_BYREF              0x2
#define QCOL_PARAM              0x4

// ---- a method of an event interface (0x3c bytes) ------------------------------------------------
// Its name, its parameters (the fields filter criteria may name), its publisher filter, and the
// subscriptions it fires to (an enumerator of a live collection, made the first time it fires).
class CMethodInfo
{
public:
    CMethodInfo(int iFunc, CInterfaceInfo* pInfo, const IID* piid, ITypeInfo* pti); // 76b7d0b1
    ~CMethodInfo();                                                                  // 76b7d343

    // the parameter iColumn of the call compared with a value: S_OK when "param op value"
    // holds, S_FALSE when not, TYPE_E_TYPEMISMATCH when they cannot be compared
    HRESULT CompareParam(ICallFrame* pFrame, int iColumn, int op, PROPVARIANT* pvarValue); // 76b7d402
    HRESULT SetPublisherFilter(IPublisherFilter* pFilter);                          // 76b7d66d
    void SetSubscriptions(IEnumEventObject* pEnum);                                 // 76b7d6d9
    // fires the call to every subscription of m_pEnum through pFiring
    HRESULT FireAll(CFiringControl* pFiring);                                       // 76b7d707
    // lets the publisher filter fire the call (it gets the call too when it has the interface)
    HRESULT PrepareToFire(IMultiInterfacePublisherFilter* pMultiFilter, ICallFrame* pFrame,
                          CFiringControl* pFiring);                                 // 76b7d76c
    // fires a call of this method
    HRESULT Fire(ICallFrame* pFrame, CInterfaceInfo* pInterface);                   // 76b80f57

    int m_cRef;                             // +00 (the interfaces that share the method)
    BSTR m_bstrName;                        // +04
    IPublisherFilter* m_pFilter;            // +08
    CSemExclusive m_lock;                   // +0c
    IEnumEventObject* m_pEnum;              // +28
    const IID* m_piid;                      // +2c the interface that declares the method
    PARAM_INFO _paramInfo;                  // +30
    CInterfaceInfo* m_pInfo;                // +38
};

// ---- an interface of the event class as the agent's map has it (0x38 bytes) ----------------------
// The interfaces it derives from have their own entry; each lists the entries of the interfaces
// derived from it (m_derived: the criteria of GetSubscriptions accept their subscriptions too).
struct INTERFACE_CHAIN                      // on the stack of CInterfaceInfo::Build
{
    CInterfaceEntry* pEntry;
    INTERFACE_CHAIN* pNext;
};

class CInterfaceEntry
{
public:
    CInterfaceEntry(CInterfaceInfo* pInfo, REFIID iid, INTERFACE_CHAIN* pDerived);   // 76b80ef9
    ~CInterfaceEntry() { }                                                           // (76b80f38)

    void AddRef() { m_cRef++; }
    void Release() { if (--m_cRef == 0) delete this; }                              // 76b811d2
    void AddDerived(INTERFACE_CHAIN* pDerived);                                      // 76b8018b
    // the IIDs of the derived interfaces, then this one's (rgpiid has m_derived.GetCount() + 1)
    void GetIIDs(const IID** rgpiid);                                                // 76b7fb8a

    int m_cRef;                             // +00
    CInterfaceInfo* m_pInfo;                // +04
    IID m_iid;                              // +08
    WORD m_cMethods;                        // +18 its methods and those it derives
    CList<CInterfaceEntry*, CInterfaceEntry*> m_derived;    // +1c
};

// the map of entries hashes an IID by its first DWORD
template<> inline UINT HashKey<REFGUID>(REFGUID key)
{
    return key.Data1;
}

// ---- an interface the agent implements (0x34 bytes) ---------------------------------------------
// The sink of the interface's call interceptor (ICallFrameEvents), and IDispatch on the
// interceptor for scripts. Not reference counted (the agent owns it).
class CInterfaceInfo : public ICallFrameEvents, public IDispatch
{
public:
    CInterfaceInfo(IUnknown* punkInterceptor, REFIID iid, ITypeInfo* pti,
                   CAgent* pAgent);                                                  // 76b7e9bc
    ~CInterfaceInfo();                                                               // 76b7ea62

    STDMETHOD(QueryInterface)(REFIID riid, void** ppv);                              // 76b7d888
    STDMETHOD_(ULONG, AddRef)();                                                     // 76b9af83
    STDMETHOD_(ULONG, Release)();                                                    // 76b9af83
    STDMETHOD(OnCall)(ICallFrame* pFrame);                                           // 76b81105
    STDMETHOD(GetTypeInfoCount)(UINT* pctinfo);                                      // 76b7d901
    STDMETHOD(GetTypeInfo)(UINT iTInfo, LCID lcid, ITypeInfo** ppTInfo);             // 76b7d923
    STDMETHOD(GetIDsOfNames)(REFIID riid, LPOLESTR* rgszNames, UINT cNames, LCID lcid,
                             DISPID* rgDispId);                                      // 76b7d95f
    STDMETHOD(Invoke)(DISPID dispIdMember, REFIID riid, LCID lcid, WORD wFlags,
                      DISPPARAMS* pDispParams, VARIANT* pVarResult, EXCEPINFO* pExcepInfo,
                      UINT* puArgErr);                                               // 76b7d99f

    CMethodInfo* FindMethod(LPCWSTR pszName);                                        // 76b7d853
    HRESULT SetPublisherFilter(BSTR bstrMethodName, IPublisherFilter* pFilter);      // 76b7eab3
    HRESULT SetDefaultQuery(IMultiInterfaceEventControl* pControl, BSTR bstrMethodName,
                            BSTR bstrCriteria, int* piErrorIndex);                   // 76b7eb31
    // the methods of the interface pAttr describes and of those it derives from; cMethods: the
    // methods of the interfaces derived from it; returns the index of its first method
    WORD Build(ITypeInfo* pti, TYPEATTR* pAttr, WORD cMethods, INTERFACE_CHAIN* pDerived); // 76b811de

    CAgent* m_pAgent;                       // +08
    IUnknown* m_pItf;                       // +0c the interceptor's interface (no reference)
    IUnknown* m_punkInterceptor;            // +10 the interceptor (its inner unknown)
    ULONG m_cMethods;                       // +14
    ULONG m_iFirstMethod;                   // +18 3 (IUnknown) or 7 (IDispatch)
    CMethodInfo** m_ppMethods;              // +1c
    IID m_iid;                              // +20
    ITypeInfo* m_pTypeInfo;                 // +30
};

// ---- the firing of one call: IFiringControl (0x20 bytes; vtable 76b71804) ------------------------
class CFiringControl : public IFiringControl
{
public:
    CFiringControl(CMethodInfo* pMethod, CInterfaceInfo* pInterface, ICallFrame* pFrame); // 76b80139
    virtual ~CFiringControl();                                                       // 76b7d9e3

    STDMETHOD(QueryInterface)(REFIID riid, void** ppv);                              // 76b7da1d
    STDMETHOD_(ULONG, AddRef)();                                                     // 76b8985c
    STDMETHOD_(ULONG, Release)();                                                    // 76b7dab3
    STDMETHOD(GetTypeInfoCount)(UINT* pctinfo);                                      // 76b7db0d
    STDMETHOD(GetTypeInfo)(UINT iTInfo, LCID lcid, ITypeInfo** ppTInfo);             // 76b7db60
    STDMETHOD(GetIDsOfNames)(REFIID riid, LPOLESTR* rgszNames, UINT cNames, LCID lcid,
                             DISPID* rgDispId);                                      // 76b7dbe3
    STDMETHOD(Invoke)(DISPID dispIdMember, REFIID riid, LCID lcid, WORD wFlags,
                      DISPPARAMS* pDispParams, VARIANT* pVarResult, EXCEPINFO* pExcepInfo,
                      UINT* puArgErr);                                               // 76b7dc6e
    // FireSubscription stays pure here (the binary's slot is _purecall)

    // the result of the firing once it is over
    virtual HRESULT Finish();                                                        // 76b7d9f7

    // fires the call to one subscription (its subscriber found and invoked)
    HRESULT InvokeSubscriber(IEventSubscription* pSub, ICallFrame* pFrame);          // 76b7ef3c

protected:
    // S_OK when the call satisfies the subscription's filter criteria, S_FALSE when not
    HRESULT FilterSubscription(BSTR bstrCriteria, IEventSubscription* pSub);         // 76b7ec4f
    // the subscriber of a moniker
    HRESULT BindMoniker(LPCWSTR pszMoniker, DWORD dwClsContext, COSERVERINFO* pServerInfo,
                        IUnknown** ppSubscriber, BOOLEAN* pfDispatch);               // 76b7ee5a
    // the call through IDispatch::Invoke (a subscriber without the interface)
    HRESULT InvokeDispatch(IDispatch* pDispatch);                                    // 76b7dcfb

    LONG m_cRef;                            // +04
    ITypeInfo* m_pTypeInfo;                 // +08 of IFiringControl
public:
    CInterfaceInfo* m_pInterface;           // +0c
    CMethodInfo* m_pMethod;                 // +10
    ICallFrame* m_pFrame;                   // +14
    LONG m_cFired;                          // +18
    LONG m_cSucceeded;                      // +1c
};

// in sequence, on the publisher's thread (0x20 bytes; vtable 76b7188c)
class CSequentialFiring : public CFiringControl
{
public:
    CSequentialFiring(CMethodInfo* pMethod, CInterfaceInfo* pInterface, ICallFrame* pFrame) // 76b8016b
        : CFiringControl(pMethod, pInterface, pFrame) { }
    virtual ~CSequentialFiring() { }                                                 // (76b7f5e0)

    STDMETHOD(FireSubscription)(IEventSubscription* pSubscription);                  // 76b7f602
};

class CParallelFiring;

// one subscription fired by the work pool (0x48 bytes; vtable 76b718b4). Its call frame is a copy
// whose interfaces are cookies of the global interface table, unmarshaled on the worker thread.
class CParallelFireItem : public IUnknown
{
public:
    CParallelFireItem(CParallelFiring* pFiring, IEventSubscription* pSub, ICallFrame* pFrame,
                      LONG* psuccesses, LONG* psubsOutstanding,
                      HANDLE hAllSubscriptionsFired);                                // 76b7f6e6
    ~CParallelFireItem();                                                            // 76b7ddee

    STDMETHOD(QueryInterface)(REFIID riid, void** ppv);                              // 76b7de12
    STDMETHOD_(ULONG, AddRef)();                                                     // 76b8985c
    STDMETHOD_(ULONG, Release)();                                                    // 76b7f7e6
    // the work of the work pool (utilities.h's CUnknownWorker calls it)
    STDMETHOD(Work)();                                                               // 76b7f872

    // the firing is over (or timed out): the item is detached from the firing
    static void STDMETHODCALLTYPE Detach(CParallelFireItem* pItem);                  // 76b7de41

    LONG m_cRef;                            // +04
    CParallelFiring* m_pFiring;             // +08
    IEventSubscription* m_pSub;             // +0c
    ICallFrame* m_pFrame;                   // +10
    LONG* _psuccesses;                      // +14
    LONG* _psubsOutstanding;                // +18
    HANDLE _allSubscriptionsFired;          // +1c
    int m_iCookie;                          // +20 the next cookie the copy walker puts in
    int m_cUnmarshaled;                     // +24 the interfaces unmarshaled into m_pFrame
    CSemExclusive m_lock;                   // +28
    DWORD _dwThreadId;                      // +44 while it fires
};

// in parallel, on the work pool (0x60 bytes; vtable 76b71f60)
class CParallelFiring : public CFiringControl
{
public:
    CParallelFiring(CMethodInfo* pMethod, CInterfaceInfo* pInterface, ICallFrame* pFrame); // 76b803c3
    virtual ~CParallelFiring();                                                      // 76b804d8

    STDMETHOD(FireSubscription)(IEventSubscription* pSubscription);                  // 76b80641
    // queues the items, waits for them (the parallel firing timeout) and detaches the rest
    virtual HRESULT Finish();                                                        // 76b80582

    LONG m_cOutstanding;                    // +20
    HANDLE m_hAllFired;                     // +24 manual-reset
    CList<CParallelFireItem*, CParallelFireItem*> m_items;  // +28
    CArray<DWORD, DWORD> m_cookies;         // +44 the interfaces of the call in the GIT
    int m_cCookies;                         // +58
    IGlobalInterfaceTable* m_pGIT;          // +5c
};

// ---- the call frame walkers (12 bytes each; vtable 76b71678 and its four) ------------------------
class CFrameWalker : public ICallFrameWalker
{
public:
    CFrameWalker(void* pv) : m_cRef(0), m_pv(pv) { }

    STDMETHOD(QueryInterface)(REFIID riid, void** ppv);                              // 76b7d045
    STDMETHOD_(ULONG, AddRef)();                                                     // 76b8985c
    STDMETHOD_(ULONG, Release)();                                                    // 76b7e8d9

protected:
    LONG m_cRef;                            // +04
    void* m_pv;                             // +08
};

// registers each interface of the publisher's call in the GIT (vtable 76b71af8)
class CGitRegisterWalker : public CFrameWalker
{
public:
    CGitRegisterWalker(CParallelFiring* pFiring) : CFrameWalker(pFiring) { }
    STDMETHOD(OnWalkInterface)(REFIID iid, PVOID* ppvInterface, BOOL fIn, BOOL fOut); // 76b81608
};

// puts the cookies in place of the interfaces of an item's copy of the call (vtable 76b71b08)
class CGitCookieWalker : public CFrameWalker
{
public:
    CGitCookieWalker(CParallelFireItem* pItem) : CFrameWalker(pItem) { }
    STDMETHOD(OnWalkInterface)(REFIID iid, PVOID* ppvInterface, BOOL fIn, BOOL fOut); // 76b801b4
};

// gets the interfaces of the cookies on the worker thread (vtable 76b71b18)
class CGitUnmarshalWalker : public CFrameWalker
{
public:
    CGitUnmarshalWalker(CParallelFireItem* pItem) : CFrameWalker(pItem) { }          // 76b7e909
    STDMETHOD(OnWalkInterface)(REFIID iid, PVOID* ppvInterface, BOOL fIn, BOOL fOut); // 76b7e2ed
};

// releases them when the copy is freed (vtable 76b71b28)
class CGitReleaseWalker : public CFrameWalker
{
public:
    CGitReleaseWalker(CParallelFireItem* pItem) : CFrameWalker(pItem) { }            // 76b7e91f
    STDMETHOD(OnWalkInterface)(REFIID iid, PVOID* ppvInterface, BOOL fIn, BOOL fOut); // 76b7e32d
};

// ---- the call as the rows of a query (16 bytes on the stack; vtable 76b71688) --------------------
// One row: the parameters of the call; Accept / Reject say whether it matched.
class CCallFrameRow : public IQueryRowSource
{
public:
    CCallFrameRow(ICallFrame* pFrame, CMethodInfo* pMethod)                          // 76b7e935
        : m_pFrame(pFrame), m_fFirst(TRUE), m_fMatch(FALSE), m_pMethod(pMethod) { }

    STDMETHOD(QueryInterface)(REFIID riid, void** ppv);                              // 76b943d4
    STDMETHOD_(ULONG, AddRef)();                                                     // 76b9af83
    STDMETHOD_(ULONG, Release)();                                                    // 76b9af83
    STDMETHOD(MoveNext)();                                                           // 76b7d099
    STDMETHOD(Seek)(ULONG iColumn, PROPVARIANT* pvarKey);                            // 76b7e956
    STDMETHOD(Accept)();                                                             // 76b9afd6
    STDMETHOD(Reject)();                                                             // 76b9afe3
    STDMETHOD(Evaluate)(ULONG cTerms, QUERY_TERM* pTerms);                           // 76b7e972
    STDMETHOD(Unused)(void* pv1, void* pv2);                                         // 76b943d4

    ICallFrame* m_pFrame;                   // +04
    BOOLEAN m_fFirst;                       // +08
    BOOLEAN m_fMatch;                       // +09
    CMethodInfo* m_pMethod;                 // +0c
};

// ---- the agent (0x98 bytes; vtables 76b722bc, 76b7228c, 76b71914) --------------------------------
class CAgent : public IMultiInterfaceEventControl, public IEventControl
{
public:
    // the agent of the event class pEventClass (a CEventClass of tier 1, its IEventClass2: the
    // binary calls IEventClass2's methods on it) for the event system
    // pTier2; it may be aggregated (punkOuter). *phr is the result.
    CAgent(IUnknown* punkOuter, IEventClass2* pEventClass, IEventSystemTier2* pTier2,
           HRESULT* phr);                                                            // 76b8171b
    ~CAgent();                                                                       // 76b81d3e

    // the controlling unknown's (m_inner's) methods; es.dll's class factory calls them directly
    HRESULT STDMETHODCALLTYPE InnerQueryInterface(REFIID riid, void** ppv);           // 76b807aa
    ULONG STDMETHODCALLTYPE InnerAddRef();                                           // 76b8681f
    ULONG STDMETHODCALLTYPE InnerRelease();                                          // 76b81e5b

    // IUnknown (to the controlling unknown)
    STDMETHOD(QueryInterface)(REFIID riid, void** ppv);                              // 76b7e1bc
    STDMETHOD_(ULONG, AddRef)();                                                     // 76b7e1d3
    STDMETHOD_(ULONG, Release)();                                                    // 76b7e1e3

    // IDispatch (of IEventControl)
    STDMETHOD(GetTypeInfoCount)(UINT* pctinfo);                                      // 76b7df8d
    STDMETHOD(GetTypeInfo)(UINT iTInfo, LCID lcid, ITypeInfo** ppTInfo);             // 76b7dfda
    STDMETHOD(GetIDsOfNames)(REFIID riid, LPOLESTR* rgszNames, UINT cNames, LCID lcid,
                             DISPID* rgDispId);                                      // 76b7e059
    STDMETHOD(Invoke)(DISPID dispIdMember, REFIID riid, LCID lcid, WORD wFlags,
                      DISPPARAMS* pDispParams, VARIANT* pVarResult, EXCEPINFO* pExcepInfo,
                      UINT* puArgErr);                                               // 76b7e0dc

    // IMultiInterfaceEventControl
    STDMETHOD(SetMultiInterfacePublisherFilter)(IMultiInterfacePublisherFilter* classFilter); // 76b7e203
    STDMETHOD(GetSubscriptions)(REFIID eventIID, BSTR bstrMethodName, BSTR optionalCriteria,
                                int* optionalErrorIndex,
                                IEventObjectCollection** ppCollection);              // 76b808ac
    STDMETHOD(SetDefaultQuery)(REFIID eventIID, BSTR bstrMethodName, BSTR bstrCriteria,
                               int* errorIndex);                                     // 76b80e74
    STDMETHOD(get_AllowInprocActivation)(BOOL* pfAllowInprocActivation);             // 76b7e273
    STDMETHOD(put_AllowInprocActivation)(BOOL fAllowInprocActivation);               // 76b7e294
    STDMETHOD(get_FireInParallel)(BOOL* pfFireInParallel);                           // 76b7e2ae
    STDMETHOD(put_FireInParallel)(BOOL fFireInParallel);                             // 76b7e2d1

    // IEventControl (of the firing interface, the first of the event class)
    STDMETHOD(SetPublisherFilter)(BSTR methodName, IPublisherFilter* pPublisherFilter); // 76b7fab8
    STDMETHOD(GetSubscriptions)(BSTR methodName, BSTR optionalCriteria,
                                int* optionalErrorIndex,
                                IEventObjectCollection** ppCollection);              // 76b7e172
    STDMETHOD(SetDefaultQuery)(BSTR methodName, BSTR criteria, int* errorIndex);     // 76b7fb03

    CInterfaceEntry* FindInterface(REFIID riid);                                     // 76b8078c
    void AddInterface(CInterfaceEntry* pEntry);                                      // 76b811bb

private:
    CInterfaceInfo* CreateInterfaceInfo(ITypeInfo** ppti);                           // 76b814f3

    // the controlling unknown when the agent is not aggregated (vtable 76b71914)
    class CInnerUnknown : public IUnknown
    {
    public:
        STDMETHOD(QueryInterface)(REFIID riid, void** ppv);                          // 76b80894
        STDMETHOD_(ULONG, AddRef)();                                                 // 76b7e1f3
        STDMETHOD_(ULONG, Release)();                                                // 76b81eb5
    };
    friend class CInnerUnknown;

public:
    LONG m_cRef;                            // +08
    IEventSystemTier2* m_pTier2;            // +0c
    WORD m_cInterfaces;                     // +10 the interfaces of the event class
    CInterfaceInfo** m_ppInterfaces;        // +14
    CMap<GUID, REFGUID, CInterfaceEntry*, CInterfaceEntry*> m_mapInterfaces;   // +18
    BSTR m_bstrEventClassID;                // +34
    BSTR m_bstrPublisherID;                 // +38
    BYTE m_fAllowInprocActivation : 1;      // +3c
    BYTE m_fFireInParallel : 1;
    ITypeInfo* m_pTypeInfo;                 // +40 of IEventControl
    IMultiInterfacePublisherFilter* m_pMultiFilter;     // +44
    CList<ICollectionNotify*, ICollectionNotify*> m_notifies;  // +48 the live collections
    IUnknown* m_punkOuter;                  // +64
    CInnerUnknown m_inner;                  // +68
    BSTR m_bstrPartitionID;                 // +6c
    BSTR m_bstrApplicationID;               // +70
    GUID m_guidPartition;                   // +74
    CLSID m_clsidEventClass;                // +84
    DWORD m_dwParallelFiringTimeout;        // +94 (0: none)
};

#endif // _AGENT_H_
