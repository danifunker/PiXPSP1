//
// service.h: the EventSystem service of COM+ Events (tier2\service.cpp of the original tree): its
// svchost entry points (ServiceMain, its control handler; LCEControlServer when another host runs
// the server), the class factory of the event system of tier 2, the per-user notifications of
// logon and logoff, and the setup and registration of the service and of the event classes
// EventObjectChange and EventObjectChange2 (DllRegisterServer / DllUnregisterServer use these).
//
// Reconstructed from es.dll of XP SP1 (76b8f652-76b90bf1; no tree has the source).
//

#ifndef _SERVICE_H_
#define _SERVICE_H_

// the names of the service, of its svchost group and of its load order group
extern WCHAR g_szEventSystemService[];                  // 76b9fea0 L"EventSystem"
extern WCHAR g_szNetworkGroup[];                        // 76b9feb8 L"Network"
extern WCHAR g_szNetsvcsGroup[];                        // 76b9fec8 L"netsvcs"

// The event classes of the change notifications, EventObjectChange {d0565000-9df4-11d1-a281-
// 00c04fca0aa7} and EventObjectChange2 {bb07bacd-cd56-4e63-a8ff-cbf0355fb9f4}: their rows in the store
// of the machine and their COM registration (in-process, pszModule, ThreadingModel Free); the
// "Configured" value (1) of HKLM\Software\Microsoft\EventSystem once done
HRESULT EsRegisterEventObjectChange(LPCWSTR pszModule);                                 // 76b8f73d
// and the reverse ("Configured" 0)
HRESULT EsUnregisterEventObjectChange(void);                                            // 76b8fdec
// the service EventSystem: svchost.exe -k pszGroup (manual, after RPCSS, in the Network load order
// group), its Parameters\ServiceDll, its place in the svchost group, its display name and its
// description (from COMRes.dll)
HRESULT EsRegisterEventSystemService(LPCWSTR pszServiceDll, LPCWSTR pszGroup);          // 76b901a3
// the service stopped and deleted
HRESULT EsUnregisterEventSystemService(void);                                           // 76b90402

#endif // _SERVICE_H_
