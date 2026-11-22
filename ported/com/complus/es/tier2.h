//
// tier2.h: tier 2 of COM+ Events, the event system of the EventSystem service (tier2\ of the original
// tree: eventsystem2.cpp, eventclass2.cpp, subscription2.cpp, enum2.cpp, security.cpp): the store of
// event classes and subscriptions (in the registry, tier 3), their fields, the objects tier 1 reads
// and writes them through, the transient subscribers, the per-user subscriptions and the access
// checks of the callers.
//
// Reconstructed from es.dll of XP SP1 (76b90bf1-76b96428; no tree has the source). The names of the
// methods of the private interfaces are those of estier2.idl (fixed); what each really does is said
// at its implementation.
//

#ifndef _TIER2_H_
#define _TIER2_H_

#include "table.h"

class CNotifyManager;
class CTransientVerifier;

// the subkey of the database where the event system keeps its tables (the key of the store)
#define ES_STORE_KEY                L"{26c409cc-ae86-11d1-b616-00805fc79216}"
// the property bags of a subscription (subkeys of its row)
#define ES_PUBLISHER_PROPERTIES     L"PublisherProperties"
#define ES_SUBSCRIBER_PROPERTIES    L"SubscriberProperties"

// the failures of a call whose server is gone (RPC_S_SERVER_UNAVAILABLE, RPC_S_CALL_FAILED,
// RPC_S_CALL_FAILED_DNE as HRESULTs, RPC_E_DISCONNECTED)
#define ES_IS_SERVER_GONE(hr)       ((hr) == (HRESULT)0x800706BAL || (hr) == (HRESULT)0x800706BEL || \
                                     (hr) == (HRESULT)0x800706BFL || (hr) == RPC_E_DISCONNECTED)

// the objects of tier 2 alive and the server locks (no one reads it)
extern LONG g_cTier2Objects;                                            // 76ba02d0
// HKLM\SOFTWARE\Microsoft\EventSystem "ParallelFiringTimeoutEnabled" (REG_DWORD; 0 when missing):
// unless set, an event class's ParallelFiringTimeout reads as 0
extern DWORD g_fParallelFiringTimeoutEnabled;                           // 76ba02d4

// ---- the fields of an event class and of a subscription (the values of their rows) -------------
enum
{
    ES_ECF_ID = 0,                      // EventClassID (VT_CLSID, required)
    ES_ECF_NAME,                        // EventClassName (required)
    ES_ECF_OWNER_SID,                   // OwnerSID (required)
    ES_ECF_FIRING_IID,                  // FiringInterfaceIID
    ES_ECF_CUSTOM_CONFIG_CLSID,         // CustomConfigCLSID
    ES_ECF_DESCRIPTION,                 // Description
    ES_ECF_TYPELIB,                     // TypeLib
    ES_ECF_PUBLISHER_ID,                // PublisherID
    ES_ECF_MIPF_CLSID,                  // MultiInterfacePublisherFilterCLSID
    ES_ECF_ALLOW_INPROC,                // AllowInprocActivation (VT_BOOL)
    ES_ECF_FIRE_IN_PARALLEL,            // FireInParallel (VT_BOOL)
    ES_ECF_PARTITION_ID,                // EventClassPartitionID
    ES_ECF_APPLICATION_ID,              // EventClassApplicationID
    ES_ECF_PARALLEL_FIRING_TIMEOUT,     // ParallelFiringTimeout (VT_I4)
    ES_ECF_COUNT
};

enum
{
    ES_SUBF_ID = 0,                     // SubscriptionID (VT_CLSID, required)
    ES_SUBF_NAME,                       // SubscriptionName (required)
    ES_SUBF_PUBLISHER_ID,               // PublisherID
    ES_SUBF_EVENTCLASS_ID,              // EventClassID (VT_CLSID)
    ES_SUBF_METHOD_NAME,                // MethodName
    ES_SUBF_SUBSCRIBER_CLSID,           // SubscriberCLSID (VT_CLSID)
    ES_SUBF_PER_USER,                   // PerUser (VT_BOOL, required)
    ES_SUBF_OWNER_SID,                  // OwnerSID (required)
    ES_SUBF_ENABLED,                    // Enabled (VT_BOOL, required)
    ES_SUBF_DESCRIPTION,                // Description
    ES_SUBF_MACHINE_NAME,               // MachineName
    ES_SUBF_INTERFACE_ID,               // InterfaceID (VT_CLSID)
    ES_SUBF_FILTER_CRITERIA,            // FilterCriteria
    ES_SUBF_SUBSCRIBER_MONIKER,         // SubscriberMoniker
    ES_SUBF_EC_PARTITION_ID,            // EventClassPartitionID
    ES_SUBF_EC_APPLICATION_ID,          // EventClassApplicationID
    ES_SUBF_SUB_PARTITION_ID,           // SubscriberPartitionID
    ES_SUBF_SUB_APPLICATION_ID,         // SubscriberApplicationID
    ES_SUBF_COUNT
};

extern ES_FIELD g_rgEventClassFields[ES_ECF_COUNT];                     // 76b9fed8
extern ES_FIELD g_rgSubscriptionFields[ES_SUBF_COUNT];                  // 76b9ff80

// The kinds of object (ES_OBJECT_TYPE): the object of tier 2 of a row, its table and its fields
typedef HRESULT (*PFN_ES_CREATE_TIER2_OBJECT)(IRegTable* pTable, IRegRow* pRow, REFIID riid,
                                              void** ppv);
struct ES_TIER2_TYPE
{
    PFN_ES_CREATE_TIER2_OBJECT pfnCreate;
    int iTable;                         // REGDB_TABLE_*
    ULONG cFields;
    ES_FIELD* pFields;
};
extern const ES_TIER2_TYPE g_rgTier2Types[2];                           // 76ba0058

// ---- security.cpp (tier2): the callers -------------------------------------------------------
// what a caller wants (EsIsCallerAllowed); only removing and modifying are checked against the owner
#define ES_ACCESS_GET               0x1
#define ES_ACCESS_REMOVE            0x2
#define ES_ACCESS_MODIFY            0x4
#define ES_ACCESS_ENUMERATE         0x8

HRESULT EsGetCallerToken(HANDLE* phToken);                                          // 76b93c25
bool EsIsCallerUser(LPCWSTR pszSid);                                                // 76b93c6a
bool EsIsCallerAllowed(DWORD dwAccess, LPCWSTR pszOwnerSid);                        // 76b93d02
HRESULT EsSetCloakingBlanket(IUnknown* punk, DWORD dwCapabilities);                 // 76b93db4
BOOL EsIsLowOnMemory(void);                                                         // 76b93ec1

// ---- eventclass2.cpp ------------------------------------------------------------------------
// an event class of the store (vtable 76b79f40, 0x10 bytes)
class CEventClassTier2 : public IEventClassTier2
{
public:
    CEventClassTier2(IRegTable* pTable, IRegRow* pRow);                             // 76b91c57
    ~CEventClassTier2();                                                            // 76b91721
    static HRESULT CreateInstance(IRegTable* pTable, IRegRow* pRow, REFIID riid,
                                  void** ppv);                                      // 76b91cc3

    STDMETHOD(QueryInterface)(REFIID riid, void** ppv);                              // 76b91751
    STDMETHOD_(ULONG, AddRef)();                                                     // 76b8985c
    STDMETHOD_(ULONG, Release)();                                                    // 76b91a35
    STDMETHOD(Initialize)(IEventSystemTier2* pTier2, PROPVARIANT fields[14],
                          LPCWSTR pszReserved);                                     // 76b91a8f
    STDMETHOD(GetFields)(PROPVARIANT fields[14]);                                    // 76b917c0

private:
    HRESULT RegisterClass(LPCWSTR pszTypeLib, PROPVARIANT* fields);                 // 76b918d0

    LONG m_cRef;                            // +04
    IRegTable* m_pTable;                    // +08
    IRegRow* m_pRow;                        // +0c
};
// the COM registration of an event class (the CLSID of EventClassID, ProgID EventClassName.1)
HRESULT EsUnregisterEventClass(LPCWSTR pszEventClassID, LPCWSTR pszName);           // 76b9199c

// ---- subscription2.cpp ----------------------------------------------------------------------
// a subscription of the store (vtable 76b79e20, 0x10 bytes)
class CEventSubscriptionTier2 : public IEventSubscriptionTier2
{
public:
    CEventSubscriptionTier2(IRegTable* pTable, IRegRow* pRow);                      // 76b9167b
    ~CEventSubscriptionTier2();                                                     // 76b90bf1
    static HRESULT CreateInstance(IRegTable* pTable, IRegRow* pRow, REFIID riid,
                                  void** ppv);                                      // 76b916e7

    STDMETHOD(QueryInterface)(REFIID riid, void** ppv);                              // 76b90c21
    STDMETHOD_(ULONG, AddRef)();                                                     // 76b8985c
    STDMETHOD_(ULONG, Release)();                                                    // 76b910ed
    STDMETHOD(Initialize)(IEventSystemTier2* pTier2, PROPVARIANT fields[18],
                          PROPVARIANT* pPublisherProperties,
                          PROPVARIANT* pSubscriberProperties,
                          PROPVARIANT* pReserved1, PROPVARIANT* pReserved2,
                          IUnknown* punkSubscriber, BOOL fFlags1, BOOL fFlags2);     // 76b91147
    STDMETHOD(GetFields)(IEventSystemTier2* pTier2, PROPVARIANT fields[18],
                         PROPVARIANT* pPublisherProperties,
                         PROPVARIANT* pSubscriberProperties,
                         PROPVARIANT* pReserved1, PROPVARIANT* pReserved2,
                         IStream** ppstmSubscriber);                                // 76b90c90

private:
    LONG m_cRef;                            // +04
    IRegTable* m_pTable;                    // +08
    IRegRow* m_pRow;                        // +0c
};
// the copy of a per-user subscription in the store of its user's hive
HRESULT EsWriteUserSubscription(IRegDB* pUserDB, PROPVARIANT* fields,
                                PROPVARIANT* pPubNames, PROPVARIANT* pPubValues,
                                PROPVARIANT* pSubNames, PROPVARIANT* pSubValues,
                                BOOL fVolatile);                                    // 76b90f20
void EsRemoveUserSubscription(IRegDB* pUserDB, LPCWSTR pszKey);                     // 76b91082

// ---- enum2.cpp ------------------------------------------------------------------------------
// the objects a query found (vtable 76b7a678, 0x14 bytes); it takes the array and its references
class CEnumUnknownTier2 : public IEnumUnknown
{
public:
    CEnumUnknownTier2(IUnknown** rgpunk, ULONG cpunk);                              // 76b963ca
    ~CEnumUnknownTier2();                                                           // 76b96177

    STDMETHOD(QueryInterface)(REFIID riid, void** ppv);                              // 76b961b6
    STDMETHOD_(ULONG, AddRef)();                                                     // 76b8985c
    STDMETHOD_(ULONG, Release)();                                                    // 76b96370
    STDMETHOD(Next)(ULONG celt, IUnknown** rgelt, ULONG* pceltFetched);              // 76b96223
    STDMETHOD(Skip)(ULONG celt);                                                     // 76b962d2
    STDMETHOD(Reset)();                                                              // 76b9632a
    STDMETHOD(Clone)(IEnumUnknown** ppenum);                                         // 76b94234

private:
    LONG m_cRef;                            // +04
    IUnknown** m_rgpunk;                    // +08
    ULONG m_cpunk;                          // +0c
    ULONG m_iNext;                          // +10
};

#include "notify.h"

// ---- eventsystem2.cpp -----------------------------------------------------------------------
// the event system of tier 2 (vtable 76b7a188, 0xf0 bytes); the service has one
class CEventSystemTier2 : public IEventSystemTier2
{
public:
    CEventSystemTier2(LPCWSTR pszStoreKey);                                         // 76b92cb4
    ~CEventSystemTier2();                                                           // 76b92da0

    STDMETHOD(QueryInterface)(REFIID riid, void** ppv);                              // 76b91d2e
    STDMETHOD_(ULONG, AddRef)();                                                     // 76b8985c
    STDMETHOD_(ULONG, Release)();                                                    // 76b93468
    STDMETHOD(Advise)(ICollectionNotify* pNotify);                                   // 76b91d7f
    STDMETHOD(Unadvise)(ICollectionNotify* pNotify);                                 // 76b91ddd
    STDMETHOD(RegisterTransientObject)(LPCWSTR pszID, IUnknown* punkObject);         // 76b939bc
    STDMETHOD(GetTransientObject)(LPCWSTR pszID, IUnknown** ppunkObject);            // 76b93bdc
    STDMETHOD(ChangeReference)(LPCWSTR pszID, BOOL fAddRef);                         // 76b92e92
    STDMETHOD(NotifyChange)(ES_OBJECT_TYPE type, LPCWSTR pszID, LPCWSTR pszOwnerID); // 76b9246a
    STDMETHOD(NotifyChange2)(ES_OBJECT_TYPE type, LPCWSTR pszID, LPCWSTR pszOwnerID,
                             LPCWSTR pszPartitionID, LPCWSTR pszApplicationID);     // 76b924c2
    STDMETHOD(Query)(ES_OBJECT_TYPE type, LPCWSTR pszCriteria, BOOL fFlags,
                     int* pErrorIndex, IEnumUnknown** ppEnum);                      // 76b91e64
    STDMETHOD(Remove)(ES_OBJECT_TYPE type, LPCWSTR pszCriteria, LPCWSTR pszOwnerSID,
                      int* pErrorIndex);                                            // 76b92118
    STDMETHOD(GetObjectByID)(ES_OBJECT_TYPE type, LPCWSTR pszID, BOOL fFlags, REFIID riid,
                             IUnknown** ppv);                                       // 76b92273
    STDMETHOD(CreateObject)(ES_OBJECT_TYPE type, LPCWSTR pszID, REFIID riid,
                            IUnknown** ppv);                                        // 76b92364
    STDMETHOD(RemoveByID)(ES_OBJECT_TYPE type, LPCWSTR pszID, BOOL fFlags);          // 76b93bf2
    STDMETHOD(GetSubscription)(LPCWSTR pszID, BOOL fFlags,
                               IEventSubscriptionTier2** ppSubscription);           // 76b921fe
    STDMETHOD(VerifyTransientSubscribers)(LPCWSTR pszReserved);                      // 76b92871

    // the service stops (its class factory goes): no call is served after this
    void Shutdown();                                                                // 76b91d0d
    // a transient object and its cookie in the global interface table
    HRESULT GetTransientObjectAndCookie(LPCWSTR pszID, IUnknown** ppunk,
                                        DWORD* pdwCookie);                          // 76b93492
    // RemoveByID that leaves a transient subscription registered again since (another cookie)
    HRESULT RemoveByIDIfCookie(ES_OBJECT_TYPE type, LPCWSTR pszID, BOOL fFlags,
                               DWORD dwCookie);                                     // 76b93c0c

private:
    HRESULT RemoveByIDImpl(ES_OBJECT_TYPE type, LPCWSTR pszID, BOOL fFlags,
                           DWORD* pdwCookie);                                       // 76b93521

    LONG m_cRef;                            // +04
    IRegDB* m_pDB;                          // +08 the store of the machine
    IGlobalInterfaceTable* m_pGIT;          // +0c the transient objects are there
    CMap<CString, LPCWSTR, DWORD, DWORD> m_transients;  // +10 transient object ID -> GIT cookie
    CSemExclusive m_lockTransients;         // +2c
    CNotifyManager m_notify;                // +48 the change notifications
    CTransientVerifier m_verifier;          // +bc
    BOOL m_bESShutdown;                     // +ec
};

#endif // _TIER2_H_
