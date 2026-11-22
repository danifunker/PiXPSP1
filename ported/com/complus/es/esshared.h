//
// esshared.h: the helpers COM+ Events shares between its tiers (shared\ of its tree: stringfuncs.h,
// typeinfo.cpp, espartitionutil.cpp, sectools.cpp, the registration helpers), as es.dll of XP SP1
// has them. Each declaration carries the address of the function in that es.dll.
//

#ifndef _ESSHARED_H_
#define _ESSHARED_H_

// ---- the module ---------------------------------------------------------------------------------
extern HINSTANCE g_hModule;                     // 76ba01f8 (DllMain)
extern LONG g_cObjects;                         // 76ba01f4 (DllCanUnloadNow: objects and locks)

// ---- stringfuncs.h -------------------------------------------------------------------------------
// a copy of a string on the COM task allocator (fails fast when out of memory)
inline LPWSTR EsStrDup(LPCWSTR psz)                                            // 76b7cff6
{
    int cb = (lstrlenW(psz) + 1) * sizeof(WCHAR);
    LPWSTR pszCopy = (LPWSTR)CoTaskMemAlloc(cb);
    ES_CHECK_ALLOC(pszCopy, ES_CAT_TIER1);
    memcpy(pszCopy, psz, cb);
    return pszCopy;
}

// ---- typeinfo.cpp ---------------------------------------------------------------------------------
// the type information of an interface of es.dll's own type library (loaded once from the module)
HRESULT EsGetTypeInfoOfGuid(REFGUID guid, ITypeInfo** ppTypeInfo);                   // 76b8c809

// ---- espartitionutil.cpp -------------------------------------------------------------------------
// the key of an object of a partition and an application: "ID-PARTITION-APPLICATION", where an empty
// partition or application is GUID_NULL ({00000000-0000-0000-0000-000000000000})
#define ES_PARTITIONED_ID_CCH   (3 * 39)
void EsMakePartitionedID(LPCWSTR pszID, LPCWSTR pszPartitionID, LPCWSTR pszApplicationID,
                         LPWSTR pszOut);                                            // 76b8cb11
// the same of the PROPVARIANT fields (VT_EMPTY: GUID_NULL), as the tier 2 objects keep them
void EsMakePartitionedIDFromFields(PROPVARIANT varID, PROPVARIANT varPartitionID,
                                   PROPVARIANT varApplicationID, LPWSTR pszOut);    // 76b8ca97
// its three parts (38 characters each; any output may be NULL)
void EsSplitPartitionedID(LPCWSTR pszKey, LPWSTR pszID, LPWSTR pszPartitionID,
                          LPWSTR pszApplicationID);                                  // 76b8cbe0

// ---- declared by group B for its use (owner: confirm or fix) ----
// The globals DllMain sets (dllmain.cpp defines them): the allocator of CoGetMalloc (the objects of
// tier 1 free StringFromCLSID's strings with it; tier 2 uses it too, 76b93cd6), the platform of
// GetVersionEx, and the functions of wtsapi32.dll it loads for sectools.cpp (76b8d236 ... 76b8d50d).
extern IMalloc* g_pMalloc;                      // 76ba01f0
extern DWORD g_dwPlatformId;                    // 76ba01fc (OSVERSIONINFO.dwPlatformId)
typedef HANDLE (WINAPI* PFN_WTSOPENSERVERW)(LPWSTR pServerName);
typedef VOID (WINAPI* PFN_WTSCLOSESERVER)(HANDLE hServer);
typedef VOID (WINAPI* PFN_WTSFREEMEMORY)(PVOID pMemory);
typedef BOOL (WINAPI* PFN_WTSENUMERATESESSIONSW)(HANDLE hServer, DWORD Reserved, DWORD Version,
                                                 PVOID* ppSessionInfo, DWORD* pCount);
typedef BOOL (WINAPI* PFN_WTSQUERYSESSIONINFORMATIONW)(HANDLE hServer, DWORD SessionId,
                                                       int WTSInfoClass, LPWSTR* ppBuffer,
                                                       DWORD* pBytesReturned);
extern HMODULE g_hWtsapi32;                     // 76ba0200
extern PFN_WTSOPENSERVERW g_pfnWTSOpenServerW;                          // 76ba0204
extern PFN_WTSCLOSESERVER g_pfnWTSCloseServer;                          // 76ba0208
extern PFN_WTSFREEMEMORY g_pfnWTSFreeMemory;                            // 76ba020c
extern PFN_WTSENUMERATESESSIONSW g_pfnWTSEnumerateSessionsW;            // 76ba0210
extern PFN_WTSQUERYSESSIONINFORMATIONW g_pfnWTSQuerySessionInformationW; // 76ba0214

// the class of the event system of tier 2 (the EventSystem service; registered by DllRegisterServer
// with the AppID's LocalService "EventSystem"); dllmain.cpp defines it
EXTERN_C const CLSID CLSID_EventSystemTier2;    // 76b73b14 {1be1f766-5536-11d1-b726-00c04fb926af}
// the partition of the global application partition {41E90F3E-56C1-4633-81C3-6E8BAC8BDD70}, the
// default partition of COM+ 1.5; dllmain.cpp defines it
EXTERN_C const GUID GUID_DefaultAppPartition;   // 76b7ca80

// sectools.cpp
// the security descriptor DllMain builds at attach (LocalSystem and Administrators) and frees at
// detach (free: it is malloc'ed)
extern PSECURITY_DESCRIPTOR g_pEsSecurityDescriptor;                    // 76ba028c
HRESULT EsInitSecurityDescriptor(void);                                // 76b8d520
// the token's groups have BUILTIN\Administrators (76ba029c) / its user is LocalSystem (76ba02a0)
bool EsIsAdministrator(HANDLE hToken);                                 // 76b8cd86
bool EsIsLocalSystem(HANDLE hToken);                                   // 76b8ce28
// the SID of the token's user as a string, on the COM task allocator
LPWSTR EsGetTokenUserSidString(HANDLE hToken);                         // 76b8d5e0

// errlog.cpp: the EventMessageFile of the event source EventSystem (cbPath bytes)
bool EsGetEventMessageFile(LPWSTR pszPath, DWORD cbPath);              // 76b8b584

// comreg.cpp: the registration of the classes of es.dll. A table of ES_CLASS_REGISTRATION (24 bytes
// each: 76b72308, the four classes of tier 1, and 76b72368, the class of tier 2) and its count;
// Register writes AppID\{the first class} (named pszAppIDName, with LocalService / RunAs when given,
// DllSurrogate "" for dwServerType 2), then each class (76b8dbea -> 76b8d944), then registers the
// type library of pszTypeLib (76b8d8ab: LoadTypeLib + RegisterTypeLib) when it is not NULL;
// Unregister removes them (and unregisters the type library of pszModule when pszTypeLib is not
// NULL). dwServerType: 2 in-process (InprocServer32 pszModule, ThreadingModel), 3 local service.
struct ES_CLASS_REGISTRATION
{
    DWORD dwReserved;                   // 0 in both tables
    const CLSID* pclsid;
    LPCWSTR pszDescription;
    LPCWSTR pszProgID;
    LPCWSTR pszVersionIndependentProgID;
    LPCWSTR pszThreadingModel;
};
class CEsClassRegistrar
{
public:
    CEsClassRegistrar(const ES_CLASS_REGISTRATION* pTable, int cEntries);  // 76b8d6f6
    HRESULT Register(LPCWSTR pszModule, DWORD dwServerType, LPCWSTR pszAppIDName,
                     LPCWSTR pszRunAs, LPCWSTR pszLocalService, LPCWSTR pszTypeLib);  // 76b8dc5d
    HRESULT Unregister(LPCWSTR pszModule, DWORD dwServerType, LPCWSTR pszTypeLib);  // 76b8dd8f
private:
    const ES_CLASS_REGISTRATION* m_pTable;
    int m_cEntries;
};

// esdlldata.c: the proxy/stub routines (ENTRY_PREFIX Prx of the sources; 76b89731 ... 76b897c3)
EXTERN_C BOOL WINAPI PrxDllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved);  // 76b89787
EXTERN_C HRESULT STDAPICALLTYPE PrxDllGetClassObject(REFCLSID rclsid, REFIID riid,
                                                     void** ppv);              // 76b89731
EXTERN_C HRESULT STDAPICALLTYPE PrxDllRegisterServer(void);                    // 76b8979d
EXTERN_C HRESULT STDAPICALLTYPE PrxDllUnregisterServer(void);                  // 76b897c3

// txf (com\ole32\com\txf\txfaux\init.cpp of the XP tree, the variant COM+ links): DllMain of the
// worker queues: g_hinst at attach; g_fProcessDetach = TRUE and StopWorkerQueues (76b96bb6) at
// detach; TRUE. es.dll's DllMain calls it last.
EXTERN_C BOOL WINAPI TxfDllMain(HINSTANCE hInstance, DWORD dwReason, LPVOID lpReserved);  // 76b963fa
// ---- end of group B's block ----

// ---- declared by group A for its use (owner: confirm or fix) ----
// typeinfo.cpp: the type library of an interface: HKCR\Interface\{pszIID}\TypeLib (its default
// value, the LIBID, and "Version"), loaded with LoadRegTypeLib; TYPE_E_LIBNOTREGISTERED when the
// key or a value is missing. The firing agent loads the type library of an event class's firing
// interface with it when the class names no TypeLib.
HRESULT EsLoadTypeLibOfInterface(LPCWSTR pszIID, ITypeLib** pptl);                  // 76b8c8ab

// sectools.cpp: the session of the logged-on user of the SID string pszUserSid (wtsapi32, loaded by
// DllMain): *pbValidSessionId TRUE and *pdwSessionId its session when the user is logged on;
// EVENT_E_PER_USER_SID_NOT_LOGGED_ON when not; S_OK with *pbValidSessionId FALSE when wtsapi32 is
// not there. The firing agent fires a per-user subscription in its owner's session.
HRESULT EsGetUserSessionId(LPCWSTR pszUserSid, BOOL* pbValidSessionId,
                           DWORD* pdwSessionId);                                    // 76b8d34a

// COM+ util's machaddr (76b97530-76b978f3): the names of this machine. IsLocal is TRUE when
// pszMachine is its NetBIOS name, "localhost", "127.0.0.1", its DNS name, one of its DNS aliases or
// one of its IP addresses (what the first call collects: GetComputerNameW, gethostname /
// gethostbyname with WSAStartup). 0x48 bytes; the firing agent keeps one (76ba0388), never freed.
class CMachineAddress
{
public:
    CMachineAddress();                                                              // 76b9750e
    BOOL IsLocal(LPCWSTR pszMachine);                                               // 76b97846
private:
    void Initialize();                                                              // 76b977e3
    void GetDnsNames();                                                             // 76b97755
    WCHAR m_szComputerName[16];             // +00
    LPWSTR m_pszDnsName;                    // +20
    LPWSTR* m_ppszAliases;                  // +24 (NULL-terminated)
    void* m_pAddresses;                     // +28 {count, LPWSTR* addresses}
    CRITICAL_SECTION m_cs;                  // +2c
    BOOL m_fInitialized;                    // +44
};

// workerqueue.cpp (txf\txfaux\workerqueue.cpp): txf's WorkerQueueItem::QueueTo (76b97302, a
// thiscall member of the item; es.dll's returns TRUE when the item was queued, XP's threadpool.h
// has it void). pvItem is a WorkerQueueItem (WORK_QUEUE_ITEM: List, WorkerRoutine, Parameter, as
// utilities.h's CUnknownWorker lays it out); iQueue a WORK_QUEUE_TYPE (1: DelayedWorkQueue). Declare
// it the way workerqueue.cpp defines it and fix workpool.cpp, its only user.
BOOL EsQueueToWorkerQueue(void* pvItem, int iQueue);                                // 76b97302
// ---- end of group A's block ----

// ---- declared by group C for its use (owner: confirm or fix) ----
// sectools.cpp: the security attributes of the keys of the store (tier 2 and the setup pass them to
// IRegDB::Create): EsInitSecurityDescriptor sets them at attach: nLength the
// GetSecurityDescriptorLength of the descriptor (76b8d5d0, the binary's), lpSecurityDescriptor the
// absolute descriptor at 76ba0278, bInheritHandle FALSE
extern SECURITY_ATTRIBUTES g_saEventSystem;                             // 76ba0290
// sectools.cpp: the WTS session of the user of a SID: *pbValidSessionId (FALSE when the user is not
// logged on) and *pdwSessionId; EVENT_E_PER_USER_SID_NOT_LOGGED_ON when it has no session (tier 2
// takes that as S_OK). Also used by the firing agent (76b7f086).
HRESULT EsGetUserSessionId(LPCWSTR pszSid, BOOL* pbValidSessionId, DWORD* pdwSessionId);  // 76b8d34a
// ---- end of group C's block ----

#endif // _ESSHARED_H_
