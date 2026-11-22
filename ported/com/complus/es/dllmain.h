//
// dllmain.h: the entry points of es.dll, COM+ Events of XP SP1, and their class factories
// (tier1\dllmain.cpp of the original tree; es.dll 76b81ec5-76b82a0b): the factories of the four
// classes of tier 1 (CEsClassFactory: four static instances, 76ba0218 ...), the class object of a
// stored event class (CEventClassObjectFactory: CoCreateInstance of an event class's CLSID gets it,
// and it makes the firing agent of agent.cpp), the registration tables.
//
// Reconstructed from the x86 es.dll of the SP1 CD; no tree has the source.
//

#ifndef _DLLMAIN_H_
#define _DLLMAIN_H_

// 8 bytes (vtable 76b7319c): a static class factory of one of the classes of tier 1. AddRef and
// Release return 1 (the instance is static: 76b9af83, folded with a function of tier 3 that
// returns 1).
class CEsClassFactory : public IClassFactory
{
public:
    typedef HRESULT (*PFN_CREATE)(REFIID riid, void** ppv);

    CEsClassFactory(PFN_CREATE pfnCreate) : m_pfnCreate(pfnCreate) {}   // 76b8670a

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv);               // 76b86546
    STDMETHODIMP_(ULONG) AddRef();                                      // 76b9af83
    STDMETHODIMP_(ULONG) Release();                                     // 76b9af83

    // IClassFactory
    STDMETHODIMP CreateInstance(IUnknown* punkOuter, REFIID riid, void** ppv);  // 76b86597
    STDMETHODIMP LockServer(BOOL fLock);                                // 76b86698

private:
    PFN_CREATE m_pfnCreate;
};

// 0x10 bytes (vtable 76b7317c): the class object of a stored event class: its instances are firing
// agents (agent.cpp) of the event class m_punkEventClass (the IEventClass2 of tier 1 of the event
// class), for the event system m_pTier2; they may be aggregated.
class CEventClassObjectFactory : public IClassFactory
{
public:
    // it takes the reference of punkEventClass
    CEventClassObjectFactory(IUnknown* punkEventClass, IEventSystemTier2* pTier2);  // 76b866b7
    ~CEventClassObjectFactory();                                        // 76b865fb

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv);               // 76b86546
    STDMETHODIMP_(ULONG) AddRef();                                      // 76b8985c
    STDMETHODIMP_(ULONG) Release();                                     // 76b866de

    // IClassFactory
    STDMETHODIMP CreateInstance(IUnknown* punkOuter, REFIID riid, void** ppv);  // 76b86618
    STDMETHODIMP LockServer(BOOL fLock);                                // 76b86698

private:
    LONG m_cRef;                                    // +0x04
    IUnknown* m_punkEventClass;                     // +0x08
    IEventSystemTier2* m_pTier2;                    // +0x0c
};

// 76b81ec5: a firing agent of the event class pEventClass for pTier2 (its interface riid in *ppv)
HRESULT CreateFiringAgent(IUnknown* punkOuter, IUnknown* pEventClass, IEventSystemTier2* pTier2,
                          REFIID riid, void** ppv);

#endif // _DLLMAIN_H_
