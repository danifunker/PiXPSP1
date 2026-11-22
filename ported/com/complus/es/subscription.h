//
// subscription.h: the subscription object of tier 1 of COM+ Events, CEventSubscription
// (tier1\subscription.cpp of the original tree; es.dll of XP SP1 76b86d0b-76b894b5): the class
// EventSystem.EventSubscription {7542e960-79c7-11d1-88f9-0080c7d771bf} (IEventSubscription,
// IEventSubscription2, IEventSubscription3, IDispatch) and how IEventSystem::Store saves it to tier 2
// and Remove takes it away (IEventSystemPersistable). Its properties are the 18 fields tier 2 keeps of
// a subscription (m_fields[SUB_...]), its publisher and subscriber properties (two
// CEventPropertyCollection), and a transient subscriber, an interface kept in the global interface
// table.
//
// Reconstructed from the x86 es.dll of the SP1 CD; no tree has the source. The names of the fields
// are those of the binary's assertions (SUB_PER_USER, SUB_ENABLED) and, for the others, of the
// properties that use them.
//

#ifndef _SUBSCRIPTION_H_
#define _SUBSCRIPTION_H_

#include "properties.h"

// The fields of a subscription (ES_SUBSCRIPTION_FIELDS of estier2.idl), in tier 2's order
enum
{
    SUB_ID = 0,                         // SubscriptionID (VT_BSTR, "{...}")
    SUB_NAME,                           // SubscriptionName
    SUB_PUBLISHER_ID,                   // PublisherID
    SUB_EVENTCLASS_ID,                  // EventClassID
    SUB_METHOD_NAME,                    // MethodName
    SUB_SUBSCRIBER_CLSID,               // SubscriberCLSID
    SUB_PER_USER,                       // PerUser (VT_BOOL)
    SUB_OWNER_SID,                      // OwnerSID
    SUB_ENABLED,                        // Enabled (VT_BOOL)
    SUB_DESCRIPTION,                    // Description
    SUB_MACHINE_NAME,                   // MachineName
    SUB_INTERFACE_ID,                   // InterfaceID
    SUB_FILTER_CRITERIA,                // FilterCriteria
    SUB_SUBSCRIBER_MONIKER,             // SubscriberMoniker
    SUB_EVENTCLASS_PARTITION_ID,        // EventClassPartitionID
    SUB_EVENTCLASS_APPLICATION_ID,      // EventClassApplicationID
    SUB_SUBSCRIBER_PARTITION_ID,        // SubscriberPartitionID
    SUB_SUBSCRIBER_APPLICATION_ID,      // SubscriberApplicationID
    SUB_FIELD_COUNT
};

// 0x2a0 bytes
class CEventSubscription : public IEventSubscription3, public IEventSystemPersistable
{
public:
    CEventSubscription();                                               // 76b88c99
    ~CEventSubscription();                                              // 76b86d0b

    // 76b88cf0: the class factory's creation (a new ID, the caller as owner, enabled, not per user)
    static HRESULT CreateInstance(REFIID riid, void** ppv);
    // 76b88db5: the object of tier 1 of a subscription of tier 2 (IEventSubscriptionTier2): *ppObj,
    // its IEventSubscription2; *ppszKey (when not NULL), its key (in the object)
    static HRESULT CreateFromTier2(IEventSystemTier2* pTier2, IUnknown* pObjTier2,
                                   LPCWSTR* ppszKey, IUnknown** ppObj);
    // 76b890d6: the same, with the configured check (see ES_COLLECTION_TYPE in enum.h)
    static HRESULT CreateFromTier2Checked(IEventSystemTier2* pTier2, IUnknown* pObjTier2,
                                          LPCWSTR* ppszKey, BOOL fConfigured, IUnknown** ppObj);

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv);               // 76b86df6
    STDMETHODIMP_(ULONG) AddRef();                                      // 76b94223
    STDMETHODIMP_(ULONG) Release();                                     // 76b8872f

    // IDispatch
    STDMETHODIMP GetTypeInfoCount(UINT* pctinfo);                       // 76b86ef3
    STDMETHODIMP GetTypeInfo(UINT iTInfo, LCID lcid, ITypeInfo** ppTInfo);  // 76b86f40
    STDMETHODIMP GetIDsOfNames(REFIID riid, LPOLESTR* rgszNames, UINT cNames, LCID lcid,
                               DISPID* rgDispId);                       // 76b86fbf
    STDMETHODIMP Invoke(DISPID dispIdMember, REFIID riid, LCID lcid, WORD wFlags,
                        DISPPARAMS* pDispParams, VARIANT* pVarResult, EXCEPINFO* pExcepInfo,
                        UINT* puArgErr);                                // 76b87042

    // IEventSubscription
    STDMETHODIMP get_SubscriptionID(BSTR* pbstrSubscriptionID);         // 76b870cf
    STDMETHODIMP put_SubscriptionID(BSTR bstrSubscriptionID);           // 76b8712d
    STDMETHODIMP get_SubscriptionName(BSTR* pbstrSubscriptionName);     // 76b87210
    STDMETHODIMP put_SubscriptionName(BSTR bstrSubscriptionName);       // 76b8726e
    STDMETHODIMP get_PublisherID(BSTR* pbstrPublisherID);               // 76b872d7
    STDMETHODIMP put_PublisherID(BSTR bstrPublisherID);                 // 76b87335
    STDMETHODIMP get_EventClassID(BSTR* pbstrEventClassID);             // 76b87395
    STDMETHODIMP put_EventClassID(BSTR bstrEventClassID);               // 76b873f3
    STDMETHODIMP get_MethodName(BSTR* pbstrMethodName);                 // 76b874bd
    STDMETHODIMP put_MethodName(BSTR bstrMethodName);                   // 76b8751b
    STDMETHODIMP get_SubscriberCLSID(BSTR* pbstrSubscriberCLSID);       // 76b87578
    STDMETHODIMP put_SubscriberCLSID(BSTR bstrSubscriberCLSID);         // 76b875d3
    STDMETHODIMP get_SubscriberInterface(IUnknown** ppSubscriberInterface);  // 76b876a5
    STDMETHODIMP put_SubscriberInterface(IUnknown* pSubscriberInterface);    // 76b8772a
    STDMETHODIMP get_PerUser(BOOL* pfPerUser);                          // 76b87836
    STDMETHODIMP put_PerUser(BOOL fPerUser);                            // 76b878a3
    STDMETHODIMP get_OwnerSID(BSTR* pbstrOwnerSID);                     // 76b878f8
    STDMETHODIMP put_OwnerSID(BSTR bstrOwnerSID);                       // 76b87959
    STDMETHODIMP get_Enabled(BOOL* pfEnabled);                          // 76b879d8
    STDMETHODIMP put_Enabled(BOOL fEnabled);                            // 76b87a48
    STDMETHODIMP get_Description(BSTR* pbstrDescription);               // 76b87aa0
    STDMETHODIMP put_Description(BSTR bstrDescription);                 // 76b87b01
    STDMETHODIMP get_MachineName(BSTR* pbstrMachineName);               // 76b87b64
    STDMETHODIMP put_MachineName(BSTR bstrMachineName);                 // 76b87bc5
    STDMETHODIMP GetPublisherProperty(BSTR bstrPropertyName, VARIANT* propertyValue);   // 76b87c28
    STDMETHODIMP PutPublisherProperty(BSTR bstrPropertyName, VARIANT* propertyValue);   // 76b87c70
    STDMETHODIMP RemovePublisherProperty(BSTR bstrPropertyName);        // 76b87cb8
    STDMETHODIMP GetPublisherPropertyCollection(IEventObjectCollection** collection);   // 76b87cfd
    STDMETHODIMP GetSubscriberProperty(BSTR bstrPropertyName, VARIANT* propertyValue);  // 76b87d4b
    STDMETHODIMP PutSubscriberProperty(BSTR bstrPropertyName, VARIANT* propertyValue);  // 76b87d93
    STDMETHODIMP RemoveSubscriberProperty(BSTR bstrPropertyName);       // 76b87ddb
    STDMETHODIMP GetSubscriberPropertyCollection(IEventObjectCollection** collection);  // 76b87e20
    STDMETHODIMP get_InterfaceID(BSTR* pbstrInterfaceID);               // 76b87e6e
    STDMETHODIMP put_InterfaceID(BSTR bstrInterfaceID);                 // 76b87ed2

    // IEventSubscription2
    STDMETHODIMP get_FilterCriteria(BSTR* pbstrFilterCriteria);         // 76b87fc0
    STDMETHODIMP put_FilterCriteria(BSTR bstrFilterCriteria);           // 76b88024
    STDMETHODIMP get_SubscriberMoniker(BSTR* pbstrMoniker);             // 76b8808a
    STDMETHODIMP put_SubscriberMoniker(BSTR bstrMoniker);               // 76b880ee

    // IEventSubscription3
    STDMETHODIMP get_EventClassPartitionID(BSTR* pbstrEventClassPartitionID);      // 76b8817c
    STDMETHODIMP put_EventClassPartitionID(BSTR bstrEventClassPartitionID);        // 76b881e0
    STDMETHODIMP get_EventClassApplicationID(BSTR* pbstrEventClassApplicationID);  // 76b88246
    STDMETHODIMP put_EventClassApplicationID(BSTR bstrEventClassApplicationID);    // 76b85058
    STDMETHODIMP get_SubscriberPartitionID(BSTR* pbstrSubscriberPartitionID);      // 76b882aa
    STDMETHODIMP put_SubscriberPartitionID(BSTR bstrSubscriberPartitionID);        // 76b8830e
    STDMETHODIMP get_SubscriberApplicationID(BSTR* pbstrSubscriberApplicationID);  // 76b883ab
    STDMETHODIMP put_SubscriberApplicationID(BSTR bstrSubscriberApplicationID);    // 76b8840f

    // IEventSystemPersistable (the thunks of the second vtable, 76b733fc, are the compiler's)
    STDMETHODIMP Load(LPCWSTR pszID, BOOL fFlags1, BOOL fFlags2, IEventSystemTier2* pTier2);  // 76b88789
    STDMETHODIMP Save(BOOL fFlags, IEventSystemTier2* pTier2);          // 76b884a6
    STDMETHODIMP GetID(BSTR* pbstrID);                                  // 76b88544

private:
    static void PropertiesToVectors(IEventObjectCollection* pProps, long cItems,
                                    PROPVARIANT* pvarNames, PROPVARIANT* pvarValues);  // 76b8855f

    ITypeInfo* m_pTypeInfo;                         // +0x008
    LONG m_cRef;                                    // +0x00c
    PROPVARIANT m_fields[SUB_FIELD_COUNT];          // +0x010
    IGlobalInterfaceTable* m_pGIT;                  // +0x130 (a transient subscriber ...)
    DWORD m_dwCookie;                               // +0x134 (... is kept in the GIT)
    CEventPropertyCollection m_pubProps;            // +0x138: the publisher properties
    CEventPropertyCollection m_subProps;            // +0x174: the subscriber properties
    WCHAR m_szKey[120];                             // +0x1b0: ID-PARTITION-APPLICATION
};

#endif // _SUBSCRIPTION_H_
