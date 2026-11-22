//
// eventclass.h: the event class object of tier 1 of COM+ Events, CEventClass (tier1\eventclass.cpp of
// the original tree; es.dll of XP SP1 76b84222-76b85914): the class EventSystem.EventClass
// {cdbec9c0-7a68-11d1-88f9-0080c7d771bf} (IEventClass, IEventClass2, IEventClass3, IDispatch), how
// IEventSystem::Store saves it to tier 2 and Remove takes it away (IEventSystemPersistable), and the
// parallel firing timeout (IEventClassParallelFiringTimeout). Its properties are the 14 fields tier 2
// keeps of an event class (m_fields[EC_...], PROPVARIANTs).
//
// Reconstructed from the x86 es.dll of the SP1 CD; no tree has the source. The names of the fields
// are those of the binary's assertions (EC_ID, EC_ALLOW_INPROC, EC_FIRE_IN_PARALLEL) and, for the
// others, of the properties that use them.
//

#ifndef _EVENTCLASS_H_
#define _EVENTCLASS_H_

// The fields of an event class (ES_EVENTCLASS_FIELDS of estier2.idl), in tier 2's order
enum
{
    EC_ID = 0,                          // EventClassID (VT_BSTR, "{...}")
    EC_NAME,                            // EventClassName
    EC_OWNER_SID,                       // OwnerSID
    EC_FIRING_IID,                      // FiringInterfaceID
    EC_CUSTOM_CONFIG_CLSID,             // CustomConfigCLSID (its property is E_NOTIMPL)
    EC_DESCRIPTION,                     // Description
    EC_TYPELIB,                         // TypeLib
    EC_PUBLISHER_ID,                    // PublisherID
    EC_MULTI_PUBLISHER_FILTER_CLSID,    // MultiInterfacePublisherFilterCLSID
    EC_ALLOW_INPROC,                    // AllowInprocActivation (VT_BOOL)
    EC_FIRE_IN_PARALLEL,                // FireInParallel (VT_BOOL)
    EC_PARTITION_ID,                    // EventClassPartitionID
    EC_APPLICATION_ID,                  // EventClassApplicationID
    EC_PARALLEL_FIRING_TIMEOUT,         // ParallelFiringTimeout (VT_I4)
    EC_FIELD_COUNT
};

// 0x1e8 bytes
class CEventClass : public IEventClass3, public IEventSystemPersistable,
                    public IEventClassParallelFiringTimeout
{
public:
    CEventClass();                                                      // 76b8545f
    ~CEventClass();                                                     // 76b84222

    // 76b85499: the class factory's creation (a new event class: a new ID, the caller as owner)
    static HRESULT CreateInstance(REFIID riid, void** ppv);
    // 76b85561: the object of tier 1 of an event class of tier 2 (IEventClassTier2): *ppObj, its
    // IEventClass2; *ppszKey (when not NULL), its key (in the object)
    static HRESULT CreateFromTier2(IEventSystemTier2* pTier2, IUnknown* pObjTier2,
                                   LPCWSTR* ppszKey, IUnknown** ppObj);
    // 76b85644: the same, with the configured check (see ES_COLLECTION_TYPE in enum.h); *ppObj and
    // *ppszKey only when it succeeds
    static HRESULT CreateFromTier2Checked(IEventSystemTier2* pTier2, IUnknown* pObjTier2,
                                          LPCWSTR* ppszKey, BOOL fConfigured, IUnknown** ppObj);
    // 76b857d1: the event class of an ID in a partition and an application (NULL: ""), from tier 2
    static HRESULT GetFromTier2(IEventSystemTier2* pTier2, LPCWSTR pszID, LPCWSTR pszPartitionID,
                                LPCWSTR pszApplicationID, IUnknown** ppObj);
    // 76b8587d: the same of the key pszKey
    static HRESULT GetFromTier2ByKey(IEventSystemTier2* pTier2, LPCWSTR pszKey,
                                     IUnknown** ppObj);

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv);               // 76b84278
    STDMETHODIMP_(ULONG) AddRef();                                      // 76b84370
    STDMETHODIMP_(ULONG) Release();                                     // 76b853f1

    // IDispatch
    STDMETHODIMP GetTypeInfoCount(UINT* pctinfo);                       // 76b8439d
    STDMETHODIMP GetTypeInfo(UINT iTInfo, LCID lcid, ITypeInfo** ppTInfo);  // 76b843ea
    STDMETHODIMP GetIDsOfNames(REFIID riid, LPOLESTR* rgszNames, UINT cNames, LCID lcid,
                               DISPID* rgDispId);                       // 76b84469
    STDMETHODIMP Invoke(DISPID dispIdMember, REFIID riid, LCID lcid, WORD wFlags,
                        DISPPARAMS* pDispParams, VARIANT* pVarResult, EXCEPINFO* pExcepInfo,
                        UINT* puArgErr);                                // 76b844ec

    // IEventClass
    STDMETHODIMP get_EventClassID(BSTR* pbstrEventClassID);             // 76b84579
    STDMETHODIMP put_EventClassID(BSTR bstrEventClassID);               // 76b845d7
    STDMETHODIMP get_EventClassName(BSTR* pbstrEventClassName);         // 76b846ba
    STDMETHODIMP put_EventClassName(BSTR bstrEventClassName);           // 76b84718
    STDMETHODIMP get_OwnerSID(BSTR* pbstrOwnerSID);                     // 76b84781
    STDMETHODIMP put_OwnerSID(BSTR bstrOwnerSID);                       // 76b847df
    STDMETHODIMP get_FiringInterfaceID(BSTR* pbstrFiringInterfaceID);   // 76b84858
    STDMETHODIMP put_FiringInterfaceID(BSTR bstrFiringInterfaceID);     // 76b848b3
    STDMETHODIMP get_Description(BSTR* pbstrDescription);               // 76b84976
    STDMETHODIMP put_Description(BSTR bstrDescription);                 // 76b849d4
    STDMETHODIMP get_CustomConfigCLSID(BSTR* pbstrCustomConfigCLSID);   // 76b84a31
    STDMETHODIMP put_CustomConfigCLSID(BSTR bstrCustomConfigCLSID);     // 76b94234
    STDMETHODIMP get_TypeLib(BSTR* pbstrTypeLib);                       // 76b84a71
    STDMETHODIMP put_TypeLib(BSTR bstrTypeLib);                         // 76b84ae3

    // IEventClass2
    STDMETHODIMP get_PublisherID(BSTR* pbstrPublisherID);               // 76b84b43
    STDMETHODIMP put_PublisherID(BSTR bstrPublisherID);                 // 76b84ba7
    STDMETHODIMP get_MultiInterfacePublisherFilterCLSID(BSTR* pbstrPubFilCLSID);   // 76b84c0a
    STDMETHODIMP put_MultiInterfacePublisherFilterCLSID(BSTR bstrPubFilCLSID);     // 76b84c6e
    STDMETHODIMP get_AllowInprocActivation(BOOL* pfAllowInprocActivation);         // 76b84d3e
    STDMETHODIMP put_AllowInprocActivation(BOOL fAllowInprocActivation);           // 76b84dc1
    STDMETHODIMP get_FireInParallel(BOOL* pfFireInParallel);            // 76b84e1c
    STDMETHODIMP put_FireInParallel(BOOL fFireInParallel);              // 76b84e9b

    // IEventClass3
    STDMETHODIMP get_EventClassPartitionID(BSTR* pbstrEventClassPartitionID);      // 76b84ef6
    STDMETHODIMP put_EventClassPartitionID(BSTR bstrEventClassPartitionID);        // 76b84f5a
    STDMETHODIMP get_EventClassApplicationID(BSTR* pbstrEventClassApplicationID);  // 76b84ff4
    STDMETHODIMP put_EventClassApplicationID(BSTR bstrEventClassApplicationID);    // 76b85058

    // IEventSystemPersistable (the thunks of the second vtable, 76b72b7c, are the compiler's)
    STDMETHODIMP Load(LPCWSTR pszID, BOOL fFlags1, BOOL fFlags2, IEventSystemTier2* pTier2);  // 76b8505d
    STDMETHODIMP Save(BOOL fFlags, IEventSystemTier2* pTier2);          // 76b8520f
    STDMETHODIMP GetID(BSTR* pbstrID);                                  // 76b85307

    // IEventClassParallelFiringTimeout (third vtable, 76b72b68)
    STDMETHODIMP get_ParallelFiringTimeout(long* plTimeout);            // 76b85322
    STDMETHODIMP put_ParallelFiringTimeout(long lTimeout);              // 76b8537f

private:
    ITypeInfo* m_pTypeInfo;                         // +0x0c
    LONG m_cRef;                                    // +0x10
    PROPVARIANT m_fields[EC_FIELD_COUNT];           // +0x18
    WCHAR m_szKey[120];                             // +0xf8: ID-PARTITION-APPLICATION
};

#endif // _EVENTCLASS_H_
