//
// publisher.h: the publisher object of tier 1 of COM+ Events, CEventPublisher (tier1\publisher.cpp
// of the original tree; es.dll of XP SP1 76b8671c-76b86bc6): the class EventSystem.EventPublisher
// {ab944620-79c6-11d1-88f9-0080c7d771bf} (IEventPublisher, IDispatch, IEventSystemPersistable).
// IEventPublisher is deprecated (eventsys.idl) and COM+ 1.5 keeps no publishers: every property and
// method returns S_FALSE (the getters with no value), Load and Save S_FALSE, GetID E_NOTIMPL, as the
// binary does.
//
// Reconstructed from the x86 es.dll of the SP1 CD; no tree has the source.
//

#ifndef _PUBLISHER_H_
#define _PUBLISHER_H_

// 0x10 bytes
class CEventPublisher : public IEventPublisher, public IEventSystemPersistable
{
public:
    CEventPublisher();                                                  // 76b86b6d
    ~CEventPublisher();                                                 // 76b8671c

    // 76b86b94: the class factory's creation
    static HRESULT CreateInstance(REFIID riid, void** ppv);

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv);               // 76b8675f
    STDMETHODIMP_(ULONG) AddRef();                                      // 76b8681f
    STDMETHODIMP_(ULONG) Release();                                     // 76b86b09

    // IDispatch
    STDMETHODIMP GetTypeInfoCount(UINT* pctinfo);                       // 76b8684c
    STDMETHODIMP GetTypeInfo(UINT iTInfo, LCID lcid, ITypeInfo** ppTInfo);  // 76b86899
    STDMETHODIMP GetIDsOfNames(REFIID riid, LPOLESTR* rgszNames, UINT cNames, LCID lcid,
                               DISPID* rgDispId);                       // 76b86918
    STDMETHODIMP Invoke(DISPID dispIdMember, REFIID riid, LCID lcid, WORD wFlags,
                        DISPPARAMS* pDispParams, VARIANT* pVarResult, EXCEPINFO* pExcepInfo,
                        UINT* puArgErr);                                // 76b8699b

    // IEventPublisher
    STDMETHODIMP get_PublisherID(BSTR* pbstrPublisherID);               // 76b86a28
    STDMETHODIMP put_PublisherID(BSTR bstrPublisherID);                 // 76b86af3
    STDMETHODIMP get_PublisherName(BSTR* pbstrPublisherName);           // 76b86a28
    STDMETHODIMP put_PublisherName(BSTR bstrPublisherName);             // 76b86af3
    STDMETHODIMP get_PublisherType(BSTR* pbstrPublisherType);           // 76b86a28
    STDMETHODIMP put_PublisherType(BSTR bstrPublisherType);             // 76b86af3
    STDMETHODIMP get_OwnerSID(BSTR* pbstrOwnerSID);                     // 76b86a6c
    STDMETHODIMP put_OwnerSID(BSTR bstrOwnerSID);                       // 76b86af3
    STDMETHODIMP get_Description(BSTR* pbstrDescription);               // 76b86a6c
    STDMETHODIMP put_Description(BSTR bstrDescription);                 // 76b86af3
    STDMETHODIMP GetDefaultProperty(BSTR bstrPropertyName, VARIANT* propertyValue);  // 76b86aac
    STDMETHODIMP PutDefaultProperty(BSTR bstrPropertyName, VARIANT* propertyValue);  // 76b86aed
    STDMETHODIMP RemoveDefaultProperty(BSTR bstrPropertyName);          // 76b86af3
    STDMETHODIMP GetDefaultPropertyCollection(IEventObjectCollection** collection);  // 76b86a28

    // IEventSystemPersistable (the thunks of the second vtable, 76b73210, are the compiler's)
    STDMETHODIMP Load(LPCWSTR pszID, BOOL fFlags1, BOOL fFlags2, IEventSystemTier2* pTier2);  // 76b86af9
    STDMETHODIMP Save(BOOL fFlags, IEventSystemTier2* pTier2);          // 76b86aed
    STDMETHODIMP GetID(BSTR* pbstrID);                                  // 76b94234

private:
    LONG m_cRef;                                    // +0x08
    ITypeInfo* m_pTypeInfo;                         // +0x0c
};

#endif // _PUBLISHER_H_
