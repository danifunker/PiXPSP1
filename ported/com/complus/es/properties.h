//
// properties.h: the property objects of COM+ Events (shared\properties.cpp of the original tree;
// es.dll of XP SP1 76b8de1d-76b8f32e): a named value (CEventProperty: IEventProperty), the
// collection of them a subscription has twice, its publisher and its subscriber properties
// (CEventPropertyCollection: IEventObjectCollection, a part of the subscription that counts its
// references on it), the enumerator of that collection (CEnumEventProperties: IEnumEventObject), and
// the IEnumVARIANT of an IEnumEventObject the _NewEnum of the collections hands out
// (CVariantEnumerator).
//
// Reconstructed from the x86 es.dll of the SP1 CD; no tree has the source. es.dll has no
// implementation of IEventPropertyBag (estier2.idl): nothing in it uses its IID but the proxy.
//

#ifndef _PROPERTIES_H_
#define _PROPERTIES_H_

// 0x20 bytes
class CEventProperty : public IEventProperty
{
public:
    CEventProperty(LPCWSTR pszName, VARIANT* pvarValue);                // 76b8ef36
    ~CEventProperty();                                                  // 76b8e18f

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv);               // 76b8e1bf
    STDMETHODIMP_(ULONG) AddRef();                                      // 76b8985c
    STDMETHODIMP_(ULONG) Release();                                     // 76b8ea90

    // IDispatch
    STDMETHODIMP GetTypeInfoCount(UINT* pctinfo);                       // 76b8e223
    STDMETHODIMP GetTypeInfo(UINT iTInfo, LCID lcid, ITypeInfo** ppTInfo);  // 76b8e23d
    STDMETHODIMP GetIDsOfNames(REFIID riid, LPOLESTR* rgszNames, UINT cNames, LCID lcid,
                               DISPID* rgDispId);                       // 76b8e290
    STDMETHODIMP Invoke(DISPID dispIdMember, REFIID riid, LCID lcid, WORD wFlags,
                        DISPPARAMS* pDispParams, VARIANT* pVarResult, EXCEPINFO* pExcepInfo,
                        UINT* puArgErr);                                // 76b8e2de

    // IEventProperty
    STDMETHODIMP get_Name(BSTR* propertyName);                          // 76b8e336
    STDMETHODIMP put_Name(BSTR propertyName);                           // 76b8e3a1
    STDMETHODIMP get_Value(VARIANT* propertyValue);                     // 76b8e409
    STDMETHODIMP put_Value(VARIANT* propertyValue);                     // 76b8e45a

private:
    LONG m_cRef;                                    // +0x04
    ITypeInfo* m_pTypeInfo;                         // +0x08
    BSTR m_bstrName;                                // +0x0c
    VARIANT m_varValue;                             // +0x10
};

// 0x10 bytes: the IEnumVARIANT of an IEnumEventObject (its objects as VT_DISPATCH)
class CVariantEnumerator : public IEnumVARIANT
{
public:
    CVariantEnumerator(IEnumEventObject* pEnum, HRESULT* phr);          // 76b8eabc
    ~CVariantEnumerator();                                              // 76b8e4ab

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv);               // 76b8e4bf
    STDMETHODIMP_(ULONG) AddRef();                                      // 76b8985c
    STDMETHODIMP_(ULONG) Release();                                     // 76b8eaf0

    // IEnumVARIANT
    STDMETHODIMP Next(ULONG celt, VARIANT* rgVar, ULONG* pCeltFetched); // 76b8e559
    STDMETHODIMP Skip(ULONG celt);                                      // 76b8e625
    STDMETHODIMP Reset();                                               // 76b8e639
    STDMETHODIMP Clone(IEnumVARIANT** ppEnum);                          // 76b8eb4a

private:
    LONG m_cRef;                                    // +0x04
    IEnumEventObject* m_pEnum;                      // +0x08
    DWORD m_dwReserved;                             // +0x0c (set to 0, not used)
};

class CEnumEventProperties;

// 0x3c bytes, a member of CEventSubscription (its publisher and subscriber properties): the
// properties by name. AddRef and Release are those of the outer object.
class CEventPropertyCollection : public IEventObjectCollection
{
public:
    CEventPropertyCollection(IUnknown* punkOuter);                      // 76b8edec
    ~CEventPropertyCollection();                                        // 76b8ee1e

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv);               // 76b8dec3
    STDMETHODIMP_(ULONG) AddRef();                                      // 76b8df27
    STDMETHODIMP_(ULONG) Release();                                     // 76b8df40

    // IDispatch
    STDMETHODIMP GetTypeInfoCount(UINT* pctinfo);                       // 76b8df59
    STDMETHODIMP GetTypeInfo(UINT iTInfo, LCID lcid, ITypeInfo** ppTInfo);  // 76b8dfa2
    STDMETHODIMP GetIDsOfNames(REFIID riid, LPOLESTR* rgszNames, UINT cNames, LCID lcid,
                               DISPID* rgDispId);                       // 76b8e01f
    STDMETHODIMP Invoke(DISPID dispIdMember, REFIID riid, LCID lcid, WORD wFlags,
                        DISPPARAMS* pDispParams, VARIANT* pVarResult, EXCEPINFO* pExcepInfo,
                        UINT* puArgErr);                                // 76b8e0a2

    // IEventObjectCollection
    STDMETHODIMP get__NewEnum(IUnknown** ppUnkEnum);                    // 76b8ee8b
    STDMETHODIMP get_Item(BSTR objectID, VARIANT* pItem);               // 76b8f21e
    STDMETHODIMP get_NewEnum(IEnumEventObject** ppEnum);                // 76b8ea2a
    STDMETHODIMP get_Count(long* pCount);                               // 76b8e12f
    STDMETHODIMP Add(VARIANT* item, BSTR objectID);                     // 76b8f2a2
    STDMETHODIMP Remove(BSTR objectID);                                 // 76b8ee45

private:
    CMap<CString, LPCWSTR, VARIANT, VARIANT&> m_map;  // +0x04
    UTSemReadWrite m_lock;                          // +0x20
    LONG m_cItems;                                  // +0x30
    ITypeInfo* m_pTypeInfo;                         // +0x34
    IUnknown* m_punkOuter;                          // +0x38

    friend class CEnumEventProperties;
};

// 0x14 bytes
class CEnumEventProperties : public IEnumEventObject
{
public:
    CEnumEventProperties(CEventPropertyCollection* pColl, HRESULT* phr);  // 76b8e8ff
    ~CEnumEventProperties();                                            // 76b8de35

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv);               // 76b8de56
    STDMETHODIMP_(ULONG) AddRef();                                      // 76b8985c
    STDMETHODIMP_(ULONG) Release();                                     // 76b8e955

    // IEnumEventObject
    STDMETHODIMP Clone(IEnumEventObject** ppInterface);                 // 76b82b09
    STDMETHODIMP Next(ULONG cReqElem, IUnknown** ppInterface, ULONG* cRetElem);  // 76b8f0c0
    STDMETHODIMP Reset();                                               // 76b8e9af
    STDMETHODIMP Skip(ULONG cSkipElem);                                 // 76b8f192

private:
    CEventProperty* NextProperty();                                     // 76b8f03f

    LONG m_cRef;                                    // +0x04
    CEventPropertyCollection* m_pColl;              // +0x08
    IUnknown* m_punkReserved;                       // +0x0c (released by the destructor, never set)
    POSITION m_pos;                                 // +0x10
};

#endif // _PROPERTIES_H_
