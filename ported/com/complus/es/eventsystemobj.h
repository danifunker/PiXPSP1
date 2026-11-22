//
// eventsystemobj.h: the event system object of tier 1 of COM+ Events, CEventSystem
// (tier1\eventsystemobj.cpp of the original tree; es.dll of XP SP1 76b85914-76b8671c): the class
// EventSystem.EventSystem {4e14fba2-2e22-11d1-9964-00c04fbbb345} (IEventSystem, IEventSystem2,
// IDispatch, ISupportErrorInfo, IEventSystemInitialize). It queries, stores and removes event
// classes and subscriptions through the event system of tier 2 (IEventSystemTier2 of the
// EventSystem service, CLSID_EventSystemTier2), which it gets at its construction.
//
// Reconstructed from the x86 es.dll of the SP1 CD; no tree has the source.
//

#ifndef _EVENTSYSTEMOBJ_H_
#define _EVENTSYSTEMOBJ_H_

// 0x24 bytes
class CEventSystem : public IEventSystem2, public ISupportErrorInfo,
                     public IEventSystemInitialize
{
public:
    CEventSystem(HRESULT* phr);                                         // 76b8640a
    ~CEventSystem();                                                    // 76b85914

    // 76b86502: the class factory's creation
    static HRESULT CreateInstance(REFIID riid, void** ppv);

    // the event system of tier 2 (the factory of a stored event class's object uses it, dllmain.cpp)
    IEventSystemTier2* Tier2() const { return m_pTier2; }

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv);               // 76b8595b
    STDMETHODIMP_(ULONG) AddRef();                                      // 76b85a0b
    STDMETHODIMP_(ULONG) Release();                                     // 76b85f9e

    // IDispatch
    STDMETHODIMP GetTypeInfoCount(UINT* pctinfo);                       // 76b85a38
    STDMETHODIMP GetTypeInfo(UINT iTInfo, LCID lcid, ITypeInfo** ppTInfo);  // 76b85a85
    STDMETHODIMP GetIDsOfNames(REFIID riid, LPOLESTR* rgszNames, UINT cNames, LCID lcid,
                               DISPID* rgDispId);                       // 76b85b04
    STDMETHODIMP Invoke(DISPID dispIdMember, REFIID riid, LCID lcid, WORD wFlags,
                        DISPPARAMS* pDispParams, VARIANT* pVarResult, EXCEPINFO* pExcepInfo,
                        UINT* puArgErr);                                // 76b85b87

    // IEventSystem
    STDMETHODIMP Query(BSTR progID, BSTR queryCriteria, int* errorIndex,
                       IUnknown** ppInterface);                         // 76b85ff8
    STDMETHODIMP Store(BSTR ProgID, IUnknown* pInterface);              // 76b85c36
    STDMETHODIMP Remove(BSTR progID, BSTR queryCriteria, int* errorIndex);  // 76b86187
    STDMETHODIMP get_EventObjectChangeEventClassID(BSTR* pbstrEventClassID);  // 76b85cde
    STDMETHODIMP QueryS(BSTR progID, BSTR queryCriteria, IUnknown** ppInterface);  // 76b85c14
    STDMETHODIMP RemoveS(BSTR progID, BSTR queryCriteria);             // 76b85cbf

    // IEventSystem2
    STDMETHODIMP GetVersion(int* pnVersion);                            // 76b85d4b
    STDMETHODIMP VerifyTransientSubscribers();                          // 76b85d5a

    // ISupportErrorInfo (second vtable, 76b72f28)
    STDMETHODIMP InterfaceSupportsErrorInfo(REFIID riid);              // 76b85d7a

    // IEventSystemInitialize (third vtable, 76b72f18)
    STDMETHODIMP SetCOMCatalogBehaviour(BOOL fFlags);                   // 76b85d94

private:
    // the error info of the thread: the message dwMessage of the event message file with its
    // inserts (cInserts strings)
    void __cdecl ReportError(DWORD dwMessage, int cInserts, ...);       // 76b85dac

    IEventSystemTier2* m_pTier2;                    // +0x0c
    LPWSTR m_pszEventSystemID;                      // +0x10: the event system of the store
    DWORD m_dwReserved;                             // +0x14 (not used)
    ITypeInfo* m_pTypeInfo;                         // +0x18
    LONG m_cRef;                                    // +0x1c
    BYTE m_fFromCatalog;                            // +0x20: SetCOMCatalogBehaviour was called
    BYTE m_fCatalogFlag;                            // +0x21: its argument
};

#endif // _EVENTSYSTEMOBJ_H_
