//
// catqcs.h: the private catalog interfaces of COM+ that the XP tree does not declare (its
// catalog.idl stops at IInterfaceInfo): the application, class and role information comsvcs.dll
// and colbact.dll ask the catalog (clbcatq.dll) for. Their IIDs are those of prvidl.lib/mtxidl.lib,
// which the tree publishes for x86 only (public\internal\com\lib\i386); their layouts are
// reconstructed from the vtables of clbcatq.dll (the implementation) and the calls of comsvcs.dll
// and colbact.dll (XP SP1, x86).
//
// The order and the parameters of the methods are the contract between the reconstructed catalog
// and its clients; names are given where the use shows the meaning, "MethodN" (N, the slot) where
// it does not yet.
//

#ifndef _CATQCS_H_
#define _CATQCS_H_

#include <objbase.h>
#include <catalog.h>

#ifdef __cplusplus
extern "C" {
#endif

//
// IComApplInfo {000001EC-0000-0000-C000-000000000046} and IComApplInfo2
// {000001E3-0000-0000-C000-000000000046}: the application of a class (clbcatq's application object,
// vtable 76fe1a30 of the x86 image, answers both with the same interface).
//

EXTERN_C const IID IID_IComApplInfo;
EXTERN_C const IID IID_IComApplInfo2;

#undef  INTERFACE
#define INTERFACE IComApplInfo2

DECLARE_INTERFACE_(IComApplInfo2, IUnknown)
{
    STDMETHOD(QueryInterface)(THIS_ REFIID riid, void **ppv) PURE;
    STDMETHOD_(ULONG, AddRef)(THIS) PURE;
    STDMETHOD_(ULONG, Release)(THIS) PURE;

    STDMETHOD(GetApplId)(THIS_ GUID **ppguidApplId) PURE;                  // 3: the application's id (inside the object)
    STDMETHOD(Method4)(THIS_ const GUID *pguidIn, GUID *pguidOut) PURE;    // 4: copies the GUID it is given
    STDMETHOD(Method5)(THIS_ DWORD *pdw) PURE;                             // 5
    STDMETHOD(Method6)(THIS_ void *pv) PURE;                               // 6: through an object made when first asked
    STDMETHOD(Method7)(THIS_ void *pv1, void *pv2, void **ppv) PURE;       // 7
    STDMETHOD(Method8)(THIS_ void *pv) PURE;                               // 8
    STDMETHOD(Method9)(THIS_ void *pv) PURE;                               // 9: E_NOTIMPL
    STDMETHOD(Method10)(THIS_ DWORD *pdw) PURE;                            // 10
    STDMETHOD(Method11)(THIS_ DWORD *pdw) PURE;                            // 11
    STDMETHOD(Method12)(THIS_ void *pv) PURE;                              // 12
    STDMETHOD(Method13)(THIS_ DWORD *pdw) PURE;                            // 13
    STDMETHOD(IsSystemApplication)(THIS_ BOOL *pf) PURE;                   // 14: the id is that of the System Application
    STDMETHOD(Method15)(THIS_ BOOL *pf) PURE;                              // 15
    STDMETHOD(Method16)(THIS_ void **ppv) PURE;                            // 16
    STDMETHOD(Method17)(THIS_ DWORD *pdw) PURE;                            // 17
    STDMETHOD(GetConcurrentApps)(THIS_ DWORD *pcApps) PURE;                  // 18: the pool size of a server application
    STDMETHOD(Method19)(THIS_ DWORD *pdw) PURE;                            // 19
    STDMETHOD(Method20)(THIS_ DWORD *pdw) PURE;                            // 20
    STDMETHOD(Method21)(THIS_ DWORD *pdw) PURE;                            // 21
    STDMETHOD(Method22)(THIS_ DWORD *pdw) PURE;                            // 22
    STDMETHOD(Method23)(THIS_ DWORD *pdw) PURE;                            // 23
    STDMETHOD(Method24)(THIS_ DWORD *pdw) PURE;                            // 24
    STDMETHOD(Method25)(THIS_ GUID **ppguid) PURE;                         // 25: a GUID inside the object
    STDMETHOD(Method26)(THIS_ DWORD *pdw) PURE;                            // 26
    STDMETHOD(Method27)(THIS_ void **ppv) PURE;                            // 27
    STDMETHOD(GetDumpOnFailfast)(THIS_ BOOL *pfDumpOnFailfast) PURE;       // 28
    STDMETHOD(GetMaxDumpCount)(THIS_ DWORD *pdwMaxDumps) PURE;             // 29
    STDMETHOD(GetDumpPath)(THIS_ LPWSTR *ppwszDumpPath) PURE;              // 30: E_FAIL without one
    STDMETHOD(Method31)(THIS_ void **ppv) PURE;                            // 31
    STDMETHOD(Method32)(THIS_ void *pv) PURE;                              // 32
};

typedef IComApplInfo2 IComApplInfo;

#ifdef __cplusplus
}
#endif

#endif
