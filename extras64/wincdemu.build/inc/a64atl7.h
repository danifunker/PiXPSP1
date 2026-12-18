/* a64atl7.h: the module classes of ATL 7 on, in which WinCDEmu's two COM servers are written, on XP's ATL 3.0:
   CAtlDllModuleT (the Explorer extension), CAtlExeModuleT (the autorun disabler, a local server),
   OBJECT_ENTRY_AUTO, DECLARE_LIBID, DECLARE_REGISTRY_APPID_RESOURCEID, AtlSetPerUserRegistration. ATL 3.0's
   code calls its module _Module, a CComModule the program declares before atlcom.h; here that is the module
   object the program defines (_AtlModule), whose constructor records itself. Included by inc/atlbase.h,
   right after ATL 3.0's own, before atlcom.h. */
#pragma once

#ifdef A64_ATL7_EXE
/* (a local server ends when its last object and lock go: ATL 3.0's CComModule only counts; this module posts
   WM_QUIT to the thread of its message loop once the count has stayed 0 for m_dwTimeOut, as ATL 7's does) */
class A64ExeModule : public CComModule
{
public:
    DWORD m_dwMainThreadID;
    DWORD m_dwTimeOut;
    HANDLE m_hEventShutdown;
    bool m_bActivity;
    A64ExeModule() : m_dwMainThreadID(GetCurrentThreadId()), m_dwTimeOut(5000), m_hEventShutdown(NULL), m_bActivity(false) {}
    LONG Unlock()
    {
        LONG l = CComModule::Unlock();
        if (l == 0) {
            m_bActivity = true;
            if (m_hEventShutdown)
                SetEvent(m_hEventShutdown);
        }
        return l;
    }
    static DWORD WINAPI MonitorProc(void *pv)
    {
        A64ExeModule *p = (A64ExeModule *)pv;
        for (;;) {
            WaitForSingleObject(p->m_hEventShutdown, INFINITE);
            DWORD dwWait;
            do {
                p->m_bActivity = false;
                dwWait = WaitForSingleObject(p->m_hEventShutdown, p->m_dwTimeOut);
            } while (dwWait == WAIT_OBJECT_0);
            if (!p->m_bActivity && p->GetLockCount() == 0) {
                CoSuspendClassObjects();
                if (!p->m_bActivity && p->GetLockCount() == 0)
                    break;
            }
        }
        CloseHandle(p->m_hEventShutdown);
        p->m_hEventShutdown = NULL;
        PostThreadMessage(p->m_dwMainThreadID, WM_QUIT, 0, 0);
        return 0;
    }
    bool StartMonitor()
    {
        m_hEventShutdown = CreateEvent(NULL, FALSE, FALSE, NULL);
        if (!m_hEventShutdown)
            return false;
        DWORD id;
        HANDLE h = CreateThread(NULL, 0, MonitorProc, this, 0, &id);
        if (!h)
            return false;
        CloseHandle(h);
        return true;
    }
};
typedef A64ExeModule A64ModuleBase;
#else
typedef CComModule A64ModuleBase;
#endif

inline A64ModuleBase *&a64_module() { static A64ModuleBase *p; return p; }
#define _Module (*a64_module())

/* The object map OBJECT_ENTRY_AUTO makes as ATL 7 does: a pointer to each entry in a section of its own, the
   entries gathered between the two ends when the module starts (a64_objmap) into the map of ATL 3.0, an array
   that ends with an entry without a CLSID. */
#pragma section("A64OM$a", read)
#pragma section("A64OM$m", read)
#pragma section("A64OM$z", read)
extern "C" __declspec(selectany) __declspec(allocate("A64OM$a")) _ATL_OBJMAP_ENTRY *const a64_objmap_first = NULL;
extern "C" __declspec(selectany) __declspec(allocate("A64OM$z")) _ATL_OBJMAP_ENTRY *const a64_objmap_last = NULL;
/* (the entry as OBJECT_ENTRY of ATL 3.0 makes one inside the braces of a map) */
#define OBJECT_ENTRY_AUTO(clsid, class) \
    __declspec(selectany) _ATL_OBJMAP_ENTRY a64_objmap_##class = {&clsid, class::UpdateRegistry, \
        class::_ClassFactoryCreatorClass::CreateInstance, class::_CreatorClass::CreateInstance, NULL, 0, \
        class::GetObjectDescription, class::GetCategoryMap, class::ObjectMain}; \
    extern "C" __declspec(selectany) __declspec(allocate("A64OM$m")) _ATL_OBJMAP_ENTRY *const a64_pobjmap_##class = &a64_objmap_##class; \
    __pragma(comment(linker, "/include:a64_pobjmap_" #class))
inline _ATL_OBJMAP_ENTRY *a64_objmap()
{
    static _ATL_OBJMAP_ENTRY *map;
    if (!map) {
        size_t n = 0;
        for (_ATL_OBJMAP_ENTRY *const *p = &a64_objmap_first + 1; p < &a64_objmap_last; p++)
            if (*p)
                n++;
        map = new _ATL_OBJMAP_ENTRY[n + 1];
        memset(map, 0, sizeof(*map) * (n + 1));
        n = 0;
        for (_ATL_OBJMAP_ENTRY *const *p = &a64_objmap_first + 1; p < &a64_objmap_last; p++)
            if (*p)
                map[n++] = **p;
    }
    return map;
}

extern "C" IMAGE_DOS_HEADER __ImageBase;

#define DECLARE_LIBID(libid) static const GUID *A64GetLibId() { return &libid; }
#define DECLARE_REGISTRY_APPID_RESOURCEID(resid, appid) \
    static HRESULT WINAPI UpdateRegistryAppId(BOOL bRegister) \
    { \
        _ATL_REGMAP_ENTRY e[] = {{OLESTR("APPID"), OLESTR(appid)}, {NULL, NULL}}; \
        return _Module.UpdateRegistryFromResource(resid, bRegister, e); \
    }

/* (registration for the user alone, HKCU\Software\Classes, came with ATL 9: XP's ATL 3.0 registers for the
   machine, which this leaves it to; the Explorer extension's DllInstall asks for it only on "regsvr32 /i:user") */
inline HRESULT AtlSetPerUserRegistration(bool) { return S_OK; }

template <class T> class CAtlDllModuleT : public A64ModuleBase
{
public:
    CAtlDllModuleT() { a64_module() = this; }
    BOOL DllMain(DWORD dwReason, LPVOID)
    {
        if (dwReason == DLL_PROCESS_ATTACH) {
            if (FAILED(Init(a64_objmap(), (HINSTANCE)&__ImageBase, T::A64GetLibId())))
                return FALSE;
            DisableThreadLibraryCalls((HINSTANCE)&__ImageBase);
        } else if (dwReason == DLL_PROCESS_DETACH)
            Term();
        return TRUE;
    }
    HRESULT DllCanUnloadNow() { return GetLockCount() == 0 ? S_OK : S_FALSE; }
    HRESULT DllGetClassObject(REFCLSID rclsid, REFIID riid, LPVOID *ppv) { return GetClassObject(rclsid, riid, ppv); }
    HRESULT DllRegisterServer(BOOL bRegTypeLib = TRUE)
    {
        HRESULT hr = T::UpdateRegistryAppId(TRUE);
        return SUCCEEDED(hr) ? RegisterServer(bRegTypeLib) : hr;
    }
    HRESULT DllUnregisterServer(BOOL bUnRegTypeLib = TRUE)
    {
        HRESULT hr = UnregisterServer(bUnRegTypeLib);
        return SUCCEEDED(hr) ? T::UpdateRegistryAppId(FALSE) : hr;
    }
};

#ifdef A64_ATL7_EXE
template <class T> class CAtlExeModuleT : public A64ModuleBase
{
public:
    CAtlExeModuleT() { a64_module() = this; }
    /* the command line as ATL 7's: /RegServer, /UnregServer (- for / as well), else the server runs: its
       class objects registered, its message loop until the module ends */
    int WinMain(int)
    {
        HRESULT hr = CoInitialize(NULL);
        if (FAILED(hr))
            return hr;
        hr = Init(a64_objmap(), (HINSTANCE)&__ImageBase, T::A64GetLibId());
        if (SUCCEEDED(hr)) {
            LPCWSTR p = GetCommandLineW();
            bool run = true;
            for (; *p; p++) {
                if (*p != L'-' && *p != L'/')
                    continue;
                if (!_wcsnicmp(p + 1, L"UnregServer", 11)) {
                    hr = T::UpdateRegistryAppId(FALSE);
                    if (SUCCEEDED(hr))
                        hr = UnregisterServer(TRUE);
                    run = false;
                    break;
                }
                if (!_wcsnicmp(p + 1, L"RegServer", 9)) {
                    hr = T::UpdateRegistryAppId(TRUE);
                    if (SUCCEEDED(hr))
                        hr = RegisterServer(TRUE);
                    run = false;
                    break;
                }
            }
            if (run) {
                StartMonitor();
                hr = RegisterClassObjects(CLSCTX_LOCAL_SERVER, REGCLS_MULTIPLEUSE | REGCLS_SUSPENDED);
                if (SUCCEEDED(hr))
                    hr = CoResumeClassObjects();
                if (SUCCEEDED(hr)) {
                    MSG msg;
                    while (GetMessage(&msg, NULL, 0, 0))
                        DispatchMessage(&msg);
                }
                RevokeClassObjects();
                Sleep(100);
            }
            Term();
        }
        CoUninitialize();
        return hr;
    }
};
#endif
