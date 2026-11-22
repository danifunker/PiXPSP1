//
// enum.h: the collections of tier 1 of COM+ Events (tier1\enum.cpp of the original tree; es.dll of
// XP SP1 76b82a0b-76b8422a): the collection of event classes or subscriptions a query of
// IEventSystem returns (CEventObjectCollection: IEventObjectCollection, and ICollectionNotify when it
// is a live collection that tier 2 keeps up to date, as the firing agent's are), and its enumerator
// (CEnumEventObjects: IEnumEventObject).
//
// Reconstructed from the x86 es.dll of the SP1 CD; no tree has the source.
//

#ifndef _ENUM_H_
#define _ENUM_H_

#include "esmap_t.h"

class CEnumEventObjects;

// The kinds of object a collection holds and how it makes the object of tier 1 of one of tier 2
// (the table at 76b9f070, indexed by ES_OBJECT_TYPE): pfnCreate(pTier2, pObjTier2, &pszKey, &pObj);
// pfnCreateChecked(..., fConfigured, &pObj) also checks that the object is of a partition when
// fConfigured (else EVENT_E_CANT_MODIFY_OR_DELETE_UNCONFIGURED_OBJECT) and of none when not (else
// EVENT_E_CANT_MODIFY_OR_DELETE_CONFIGURED_OBJECT); piidPublic, the interface of the objects in the
// collection; piidTier2, the interface tier 2 hands out for the object.
struct ES_COLLECTION_TYPE
{
    HRESULT (*pfnCreate)(IEventSystemTier2* pTier2, IUnknown* pObjTier2, LPCWSTR* ppszKey,
                         IUnknown** ppObj);
    HRESULT (*pfnCreateChecked)(IEventSystemTier2* pTier2, IUnknown* pObjTier2, LPCWSTR* ppszKey,
                                BOOL fConfigured, IUnknown** ppObj);
    const IID* piidPublic;
    const IID* piidTier2;
};
extern const ES_COLLECTION_TYPE g_rgCollectionTypes[2];                 // 76b9f070

// 0x60 bytes
class CEventObjectCollection : public IEventObjectCollection, public ICollectionNotify
{
public:
    // type: ES_OBJECT_EVENTCLASS or ES_OBJECT_SUBSCRIPTION; pszCriteria: the query (tier 2's query
    // language); piErrorIndex: where tier 2 puts the position of a syntax error; fLive: keep the
    // query and tier 2 for the notifications (ICollectionNotify); fAllUsers: the flag of the query
    // of tier 2 (the objects of every user: the caller is an administrator, or the collection is
    // for a Remove); fConfigured/fCheckConfigured: see ES_COLLECTION_TYPE.
    CEventObjectCollection(ES_OBJECT_TYPE type, LPCWSTR pszCriteria, int* piErrorIndex,
                           IEventSystemTier2* pTier2, BYTE fLive, BYTE fAllUsers,
                           BOOL fConfigured, BOOL fCheckConfigured, HRESULT* phr);   // 76b83bfa
    ~CEventObjectCollection();                                          // 76b83df1

    // 76b83f9f: a collection with the configured check (EventSystem::Remove; the firing agent)
    static HRESULT CreateChecked(ES_OBJECT_TYPE type, LPCWSTR pszCriteria, int* piErrorIndex,
                                 IEventSystemTier2* pTier2, BYTE fLive, BYTE fAllUsers,
                                 BOOL fConfigured, CEventObjectCollection** ppColl);
    // 76b8412c: a collection without it (EventSystem::Query; the firing agent)
    static HRESULT Create(ES_OBJECT_TYPE type, LPCWSTR pszCriteria, int* piErrorIndex,
                          IEventSystemTier2* pTier2, BYTE fLive, BYTE fAllUsers,
                          CEventObjectCollection** ppColl);

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv);               // 76b82b1d
    STDMETHODIMP_(ULONG) AddRef();                                      // 76b8681f
    STDMETHODIMP_(ULONG) Release();                                     // 76b8403c

    // IDispatch
    STDMETHODIMP GetTypeInfoCount(UINT* pctinfo);                       // 76b82ba4
    STDMETHODIMP GetTypeInfo(UINT iTInfo, LCID lcid, ITypeInfo** ppTInfo);  // 76b82bed
    STDMETHODIMP GetIDsOfNames(REFIID riid, LPOLESTR* rgszNames, UINT cNames, LCID lcid,
                               DISPID* rgDispId);                       // 76b82c65
    STDMETHODIMP Invoke(DISPID dispIdMember, REFIID riid, LCID lcid, WORD wFlags,
                        DISPPARAMS* pDispParams, VARIANT* pVarResult, EXCEPINFO* pExcepInfo,
                        UINT* puArgErr);                                // 76b82ce8

    // IEventObjectCollection
    STDMETHODIMP get__NewEnum(IUnknown** ppUnkEnum);                    // 76b82d75
    STDMETHODIMP get_Item(BSTR objectID, VARIANT* pItem);               // 76b83545
    STDMETHODIMP get_NewEnum(IEnumEventObject** ppEnum);                // 76b831c3
    STDMETHODIMP get_Count(long* pCount);                               // 76b82e13
    STDMETHODIMP Add(VARIANT* item, BSTR objectID);                     // 76b835e8
    STDMETHODIMP Remove(BSTR objectID);                                 // 76b83684

    // ICollectionNotify (the thunks of the second vtable, 76b72a44, are the compiler's)
    STDMETHODIMP ItemAdded(LPCWSTR pszItemID);                          // 76b836a2
    STDMETHODIMP ItemRemoved(LPCWSTR pszItemID);                        // 76b8377d
    STDMETHODIMP ItemChanged(LPCWSTR pszItemID);                        // 76b838a2

    // the first object of the collection (AddRef'd), or NULL (EventSystem::Query of one object)
    IUnknown* FirstItem();                                              // 76b83efd

private:
    HRESULT AddItem(LPCWSTR pszID, IUnknown* punk);                     // 76b8333e
    HRESULT RemoveItem(LPCWSTR pszID);                                  // 76b83427

    LONG m_cRef;                                    // +0x08
    ES_OBJECT_TYPE m_type;                          // +0x0c
    ITypeInfo* m_pTypeInfo;                         // +0x10
    BYTE m_fLive;                                   // +0x14
    LPWSTR m_pszCriteria;                           // +0x18 (live collections)
    IEventSystemTier2* m_pTier2;                    // +0x1c (live collections)
    Map<LPCWSTR, IUnknown*, HashWSTR> m_map;        // +0x20: the objects by their key
    LONG m_cItems;                                  // +0x38
    CSemExclusive m_sem;                            // +0x3c
    BOOL m_fConfigured;                             // +0x58
    BOOL m_fCheckConfigured;                        // +0x5c

    friend class CEnumEventObjects;
};

// 0x10 bytes
class CEnumEventObjects : public IEnumEventObject
{
public:
    CEnumEventObjects(CEventObjectCollection* pColl, HRESULT* phr);     // 76b830f2
    ~CEnumEventObjects();                                               // 76b840a0

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv);               // 76b82aa5
    STDMETHODIMP_(ULONG) AddRef();                                      // 76b8985c
    STDMETHODIMP_(ULONG) Release();                                     // 76b841c8

    // IEnumEventObject
    STDMETHODIMP Clone(IEnumEventObject** ppInterface);                 // 76b82b09
    STDMETHODIMP Next(ULONG cReqElem, IUnknown** ppInterface, ULONG* cRetElem);  // 76b839c3
    STDMETHODIMP Reset();                                               // 76b83a8d
    STDMETHODIMP Skip(ULONG cSkipElem);                                 // 76b83b79

private:
    IUnknown* NextItem();                                               // 76b8398f

    LONG m_cRef;                                    // +0x04
    CEventObjectCollection* m_pColl;                // +0x08
    EnumMap<LPCWSTR, IUnknown*, HashWSTR>* m_pEnum; // +0x0c (NULL at the end)
};

#endif // _ENUM_H_
