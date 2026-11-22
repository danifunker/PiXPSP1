//
// esdlldata.c: the list of the proxy files of es.dll and the routines of its proxy/stub factory
// (PrxDllGetClassObject, PrxDllRegisterServer, ... which DllGetClassObject, DllRegisterServer and
// the others of dllmain.cpp call), what MIDL's dlldata.c is, written here to keep es.dll's order:
// its aProxyFileList (76b9f100) is the private interfaces (estier2.idl), those of eventsys.idl, then
// those of eventsys2.idl; the class of the factory, PROXY_CLSID_IS of the sources, is the first
// interface of the first file, IEventSystemTier2Factory {64b8f404-a4ae-11d1-b7b6-00c04fb926af}.
//

// (the proxies of IDispatch-derived interfaces delegate to the base: the stub release of delegation)
#define PROXY_DELEGATION
#include <rpcproxy.h>

#ifdef __cplusplus
extern "C" {
#endif

EXTERN_PROXY_FILE(estier2)
EXTERN_PROXY_FILE(eventsys)
EXTERN_PROXY_FILE(eventsys2)

PROXYFILE_LIST_START
    REFERENCE_PROXY_FILE(estier2),
    REFERENCE_PROXY_FILE(eventsys),
    REFERENCE_PROXY_FILE(eventsys2),
PROXYFILE_LIST_END

DLLDATA_ROUTINES(aProxyFileList, GET_DLL_CLSID)

#ifdef __cplusplus
}
#endif
