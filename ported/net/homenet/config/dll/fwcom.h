// fwcom.h: the firewall's programming interface in hnetcfg.dll (INetFwMgr and what it leads to, netfw.idl),
// for the PiXP Firewall. PiXP: written for the port; XP SP1 has no such interface, SP2 brought it.
//
// The objects are a view of the registry, in the layout of SP2 (the value names are those in hnetcfg.dll,
// ipnathlp.dll and firewall.cpl of SP3, and in its netfw.inf):
//
//   HKLM\SYSTEM\CurrentControlSet\Services\SharedAccess\Parameters\FirewallPolicy
//     DomainProfile, StandardProfile
//       EnableFirewall, DoNotAllowExceptions, DisableNotifications,
//       DisableUnicastResponsesToMulticastBroadcast                     REG_DWORD
//       GloballyOpenPorts\List        "445:TCP" = "445:TCP:LocalSubNet:Enabled:name"
//       AuthorizedApplications\List   "path"    = "path:*:Enabled:name"
//       IcmpSettings                  AllowInboundEchoRequest ...       REG_DWORD
//       RemoteAdminSettings           Enabled REG_DWORD, RemoteAddresses REG_SZ
//
// A scope is "*" (any computer), "LocalSubNet", or a list of addresses and subnets with commas. The three
// services (file and printer sharing, UPnP, Remote Desktop) are their ports in GloballyOpenPorts. Nothing
// here talks to the service: it watches the key (net\rras\ip\nathlp) and applies what it finds.

#pragma once

#include <netfw.h>

#define IDR_NETFWMGR            580
#define IDR_NETFWPORT           581
#define IDR_NETFWAPP            582

// (names of the built-in entries, in the string table of hnetcfg.dll at 5800..5819; SP2 has them in
// xpsp2res.dll at 22000..22019, and an entry that names one there, "@xpsp2res.dll,-22005", gets it from here)
#define IDS_FW_NAME_BASE        5800
#define IDS_FW_NB_NAME          5801    // 137 UDP
#define IDS_FW_NB_DATAGRAM      5802    // 138 UDP
#define IDS_FW_NB_SESSION       5804    // 139 TCP
#define IDS_FW_SMB              5805    // 445 TCP
#define IDS_FW_SSDP             5807    // 1900 UDP
#define IDS_FW_UPNP_TCP         5808    // 2869 TCP
#define IDS_FW_RDP              5809    // 3389 TCP
#define IDS_FW_REMOTE_ASSIST    5819    // sessmgr.exe
#define IDS_FW_SVC_FILEPRINT    5800
#define IDS_FW_SVC_UPNP         5806
#define IDS_FW_SVC_RDP          5809

#define FW_POLICY_ROOT L"SYSTEM\\CurrentControlSet\\Services\\SharedAccess\\Parameters\\FirewallPolicy"

// Where a profile is kept: the key of the policy (under HKLM) and which of the two profiles.
struct FW_STORE
{
    WCHAR Root[MAX_PATH];
    NET_FW_PROFILE_TYPE Type;       // NET_FW_PROFILE_DOMAIN or NET_FW_PROFILE_STANDARD
};

// An entry of GloballyOpenPorts\List, and one of AuthorizedApplications\List.
struct FW_PORT
{
    LONG Port;
    NET_FW_IP_PROTOCOL Protocol;
    CComBSTR Scope;                 // as stored: "*", "LocalSubNet", or a list
    BOOL Enabled;
    CComBSTR Name;
    FW_PORT() : Port(0), Protocol(NET_FW_IP_PROTOCOL_TCP), Scope(L"*"), Enabled(TRUE) {}
};

struct FW_APP
{
    CComBSTR Path;                  // as stored: may have %windir% in it
    CComBSTR Scope;
    BOOL Enabled;
    CComBSTR Name;
    FW_APP() : Scope(L"*"), Enabled(TRUE) {}
};

// A list of entries that owns them.
template <class T> class FwList
{
public:
    T** p; int n;
    FwList() : p(NULL), n(0) {}
    ~FwList() { for (int i = 0; i < n; i++) delete p[i]; free(p); }
    BOOL Add(T* t)
    {
        T** q = t ? (T**)realloc(p, (n + 1) * sizeof(T*)) : NULL;
        if (q == NULL) { delete t; return FALSE; }
        p = q; p[n++] = t; return TRUE;
    }
};

// A port of one of the three services.
struct FW_SERVICE_PORT { NET_FW_SERVICE_TYPE Service; LONG Port; NET_FW_IP_PROTOCOL Protocol; UINT NameId; };
extern const FW_SERVICE_PORT g_FwServicePorts[];
extern const int g_cFwServicePorts;

EXTERN_C NET_FW_PROFILE_TYPE FwCurrentProfile(void);
DWORD   FwGetDword(const FW_STORE& s, LPCWSTR sub, LPCWSTR name, DWORD def);
HRESULT FwSetDword(const FW_STORE& s, LPCWSTR sub, LPCWSTR name, DWORD value);
HRESULT FwGetScope(const FW_STORE& s, LPCWSTR sub, CComBSTR& scope);
HRESULT FwSetString(const FW_STORE& s, LPCWSTR sub, LPCWSTR name, LPCWSTR value);
HRESULT FwPortRead(const FW_STORE& s, LONG port, NET_FW_IP_PROTOCOL proto, FW_PORT& p);
HRESULT FwPortWrite(const FW_STORE& s, const FW_PORT& p);
HRESULT FwPortDelete(const FW_STORE& s, LONG port, NET_FW_IP_PROTOCOL proto);
HRESULT FwPortList(const FW_STORE& s, FwList<FW_PORT>& list);
HRESULT FwAppRead(const FW_STORE& s, LPCWSTR path, FW_APP& a);
HRESULT FwAppWrite(const FW_STORE& s, const FW_APP& a);
HRESULT FwAppDelete(const FW_STORE& s, LPCWSTR path);
HRESULT FwAppList(const FW_STORE& s, FwList<FW_APP>& list);
HRESULT FwRestoreDefaults(LPCWSTR root);
BOOL    FwScopeValid(LPCWSTR scope);
NET_FW_SCOPE FwScopeKind(LPCWSTR scope);
HRESULT FwNameOut(LPCWSTR stored, BSTR* out);
int     FwServicePortOf(LONG port, NET_FW_IP_PROTOCOL proto);

#define FW_DISP(I) \
    public CComObjectRootEx<CComMultiThreadModel>, \
    public IDispatchImpl<I, &IID_##I, &LIBID_NetFwTypeLib>

#define FW_MAP(C, I) \
    BEGIN_COM_MAP(C) \
        COM_INTERFACE_ENTRY(I) \
        COM_INTERFACE_ENTRY(IDispatch) \
    END_COM_MAP()

// The four properties every exception has: the version of IP (always "any"), the scope in its two forms,
// and whether it is on. A class gives ScopeRef and EnabledRef, the entry it holds, and Load and Save.
#define FW_SCOPE_METHODS \
    STDMETHOD(get_IpVersion)(NET_FW_IP_VERSION* v) \
        { if (v == NULL) return E_POINTER; *v = NET_FW_IP_VERSION_ANY; return S_OK; } \
    STDMETHOD(put_IpVersion)(NET_FW_IP_VERSION v) \
        { return v == NET_FW_IP_VERSION_ANY ? S_OK : E_INVALIDARG; } \
    STDMETHOD(get_Scope)(NET_FW_SCOPE* v) \
        { if (v == NULL) return E_POINTER; HRESULT hr = Load(); if (FAILED(hr)) return hr; *v = FwScopeKind(ScopeRef()); return S_OK; } \
    STDMETHOD(put_Scope)(NET_FW_SCOPE v) \
        { if (v != NET_FW_SCOPE_ALL && v != NET_FW_SCOPE_LOCAL_SUBNET) return E_INVALIDARG; \
          HRESULT hr = Load(); if (FAILED(hr)) return hr; \
          ScopeRef() = v == NET_FW_SCOPE_ALL ? L"*" : L"LocalSubNet"; return Save(); } \
    STDMETHOD(get_RemoteAddresses)(BSTR* v) \
        { if (v == NULL) return E_POINTER; HRESULT hr = Load(); if (FAILED(hr)) return hr; \
          *v = SysAllocString(FwScopeKind(ScopeRef()) == NET_FW_SCOPE_LOCAL_SUBNET ? L"LocalSubnet" : (LPCWSTR)ScopeRef()); \
          return *v ? S_OK : E_OUTOFMEMORY; } \
    STDMETHOD(put_RemoteAddresses)(BSTR v) \
        { if (!FwScopeValid(v)) return E_INVALIDARG; HRESULT hr = Load(); if (FAILED(hr)) return hr; \
          ScopeRef() = lstrcmpiW(v, L"LocalSubnet") == 0 ? L"LocalSubNet" : v; return Save(); } \
    STDMETHOD(get_Enabled)(VARIANT_BOOL* v) \
        { if (v == NULL) return E_POINTER; HRESULT hr = Load(); if (FAILED(hr)) return hr; *v = EnabledRef() ? VARIANT_TRUE : VARIANT_FALSE; return S_OK; } \
    STDMETHOD(put_Enabled)(VARIANT_BOOL v) \
        { HRESULT hr = Load(); if (FAILED(hr)) return hr; EnabledRef() = v != VARIANT_FALSE; return Save(); }

class ATL_NO_VTABLE CFwRemoteAdmin : FW_DISP(INetFwRemoteAdminSettings)
{
public:
    FW_MAP(CFwRemoteAdmin, INetFwRemoteAdminSettings)
    FW_STORE m_Store; CComBSTR m_Scope; BOOL m_Enabled;
    CComBSTR& ScopeRef() { return m_Scope; }
    BOOL& EnabledRef() { return m_Enabled; }
    HRESULT Load();
    HRESULT Save();
    FW_SCOPE_METHODS
};

class ATL_NO_VTABLE CFwIcmp : FW_DISP(INetFwIcmpSettings)
{
public:
    FW_MAP(CFwIcmp, INetFwIcmpSettings)
    FW_STORE m_Store;
    HRESULT Get(int which, VARIANT_BOOL* v);
    HRESULT Put(int which, VARIANT_BOOL v);
#define FW_ICMP(N, i) \
    STDMETHOD(get_##N)(VARIANT_BOOL* v) { return Get(i, v); } \
    STDMETHOD(put_##N)(VARIANT_BOOL v) { return Put(i, v); }
    FW_ICMP(AllowOutboundDestinationUnreachable, 0)
    FW_ICMP(AllowRedirect, 1)
    FW_ICMP(AllowInboundEchoRequest, 2)
    FW_ICMP(AllowOutboundTimeExceeded, 3)
    FW_ICMP(AllowOutboundParameterProblem, 4)
    FW_ICMP(AllowOutboundSourceQuench, 5)
    FW_ICMP(AllowInboundRouterRequest, 6)
    FW_ICMP(AllowInboundTimestampRequest, 7)
    FW_ICMP(AllowInboundMaskRequest, 8)
    FW_ICMP(AllowOutboundPacketTooBig, 9)
#undef FW_ICMP
};

// An open port: one a program made with CoCreateInstance, which is in no list until it is added to one, or
// one of a list, whose changes go to the registry as they are made.
class ATL_NO_VTABLE CFwOpenPort :
    FW_DISP(INetFwOpenPort),
    public CComCoClass<CFwOpenPort, &CLSID_NetFwOpenPort>
{
public:
    DECLARE_REGISTRY_RESOURCEID(IDR_NETFWPORT)
    FW_MAP(CFwOpenPort, INetFwOpenPort)
    CFwOpenPort() : m_Bound(FALSE) {}
    FW_STORE m_Store; BOOL m_Bound; FW_PORT m_Port;
    CComBSTR& ScopeRef() { return m_Port.Scope; }
    BOOL& EnabledRef() { return m_Port.Enabled; }
    HRESULT Load();
    HRESULT Save();
    FW_SCOPE_METHODS
    STDMETHOD(get_Name)(BSTR* name);
    STDMETHOD(put_Name)(BSTR name);
    STDMETHOD(get_Protocol)(NET_FW_IP_PROTOCOL* proto);
    STDMETHOD(put_Protocol)(NET_FW_IP_PROTOCOL proto);
    STDMETHOD(get_Port)(LONG* port);
    STDMETHOD(put_Port)(LONG port);
    STDMETHOD(get_BuiltIn)(VARIANT_BOOL* builtIn);
};

// The open ports of a profile, or those of one service (m_Service is not NET_FW_SERVICE_NONE: a fixed list).
class ATL_NO_VTABLE CFwOpenPorts : FW_DISP(INetFwOpenPorts)
{
public:
    FW_MAP(CFwOpenPorts, INetFwOpenPorts)
    CFwOpenPorts() : m_Service(NET_FW_SERVICE_NONE) {}
    FW_STORE m_Store; NET_FW_SERVICE_TYPE m_Service;
    HRESULT List(FwList<FW_PORT>& list);
    STDMETHOD(get_Count)(LONG* count);
    STDMETHOD(Add)(INetFwOpenPort* port);
    STDMETHOD(Remove)(LONG portNumber, NET_FW_IP_PROTOCOL ipProtocol);
    STDMETHOD(Item)(LONG portNumber, NET_FW_IP_PROTOCOL ipProtocol, INetFwOpenPort** openPort);
    STDMETHOD(get__NewEnum)(IUnknown** newEnum);
};

class ATL_NO_VTABLE CFwService : FW_DISP(INetFwService)
{
public:
    FW_MAP(CFwService, INetFwService)
    FW_STORE m_Store; NET_FW_SERVICE_TYPE m_Type; CComBSTR m_Scope; BOOL m_Enabled; BOOL m_Customized;
    CComBSTR& ScopeRef() { return m_Scope; }
    BOOL& EnabledRef() { return m_Enabled; }
    HRESULT Load();
    HRESULT Save();
    FW_SCOPE_METHODS
    STDMETHOD(get_Name)(BSTR* name);
    STDMETHOD(get_Type)(NET_FW_SERVICE_TYPE* type);
    STDMETHOD(get_Customized)(VARIANT_BOOL* customized);
    STDMETHOD(get_GloballyOpenPorts)(INetFwOpenPorts** openPorts);
};

class ATL_NO_VTABLE CFwServices : FW_DISP(INetFwServices)
{
public:
    FW_MAP(CFwServices, INetFwServices)
    FW_STORE m_Store;
    STDMETHOD(get_Count)(LONG* count);
    STDMETHOD(Item)(NET_FW_SERVICE_TYPE svcType, INetFwService** service);
    STDMETHOD(get__NewEnum)(IUnknown** newEnum);
};

class ATL_NO_VTABLE CFwApp :
    FW_DISP(INetFwAuthorizedApplication),
    public CComCoClass<CFwApp, &CLSID_NetFwAuthorizedApplication>
{
public:
    DECLARE_REGISTRY_RESOURCEID(IDR_NETFWAPP)
    FW_MAP(CFwApp, INetFwAuthorizedApplication)
    CFwApp() : m_Bound(FALSE) {}
    FW_STORE m_Store; BOOL m_Bound; FW_APP m_App;
    CComBSTR& ScopeRef() { return m_App.Scope; }
    BOOL& EnabledRef() { return m_App.Enabled; }
    HRESULT Load();
    HRESULT Save();
    FW_SCOPE_METHODS
    STDMETHOD(get_Name)(BSTR* name);
    STDMETHOD(put_Name)(BSTR name);
    STDMETHOD(get_ProcessImageFileName)(BSTR* imageFileName);
    STDMETHOD(put_ProcessImageFileName)(BSTR imageFileName);
};

class ATL_NO_VTABLE CFwApps : FW_DISP(INetFwAuthorizedApplications)
{
public:
    FW_MAP(CFwApps, INetFwAuthorizedApplications)
    FW_STORE m_Store;
    STDMETHOD(get_Count)(LONG* count);
    STDMETHOD(Add)(INetFwAuthorizedApplication* app);
    STDMETHOD(Remove)(BSTR imageFileName);
    STDMETHOD(Item)(BSTR imageFileName, INetFwAuthorizedApplication** app);
    STDMETHOD(get__NewEnum)(IUnknown** newEnum);
};

class ATL_NO_VTABLE CFwProfile : FW_DISP(INetFwProfile)
{
public:
    FW_MAP(CFwProfile, INetFwProfile)
    FW_STORE m_Store;
    HRESULT GetFlag(LPCWSTR name, DWORD def, VARIANT_BOOL* v);
    STDMETHOD(get_Type)(NET_FW_PROFILE_TYPE* type);
    STDMETHOD(get_FirewallEnabled)(VARIANT_BOOL* enabled);
    STDMETHOD(put_FirewallEnabled)(VARIANT_BOOL enabled);
    STDMETHOD(get_ExceptionsNotAllowed)(VARIANT_BOOL* notAllowed);
    STDMETHOD(put_ExceptionsNotAllowed)(VARIANT_BOOL notAllowed);
    STDMETHOD(get_NotificationsDisabled)(VARIANT_BOOL* disabled);
    STDMETHOD(put_NotificationsDisabled)(VARIANT_BOOL disabled);
    STDMETHOD(get_UnicastResponsesToMulticastBroadcastDisabled)(VARIANT_BOOL* disabled);
    STDMETHOD(put_UnicastResponsesToMulticastBroadcastDisabled)(VARIANT_BOOL disabled);
    STDMETHOD(get_RemoteAdminSettings)(INetFwRemoteAdminSettings** remoteAdminSettings);
    STDMETHOD(get_IcmpSettings)(INetFwIcmpSettings** icmpSettings);
    STDMETHOD(get_GloballyOpenPorts)(INetFwOpenPorts** openPorts);
    STDMETHOD(get_Services)(INetFwServices** services);
    STDMETHOD(get_AuthorizedApplications)(INetFwAuthorizedApplications** apps);
};

class ATL_NO_VTABLE CFwPolicy : FW_DISP(INetFwPolicy)
{
public:
    FW_MAP(CFwPolicy, INetFwPolicy)
    WCHAR m_Root[MAX_PATH];
    STDMETHOD(get_CurrentProfile)(INetFwProfile** profile);
    STDMETHOD(GetProfileByType)(NET_FW_PROFILE_TYPE profileType, INetFwProfile** profile);
};

class ATL_NO_VTABLE CFwMgr :
    FW_DISP(INetFwMgrPrivate),
    public CComCoClass<CFwMgr, &CLSID_NetFwMgr>
{
public:
    DECLARE_REGISTRY_RESOURCEID(IDR_NETFWMGR)
    BEGIN_COM_MAP(CFwMgr)
        COM_INTERFACE_ENTRY(INetFwMgr)
        COM_INTERFACE_ENTRY(INetFwMgrPrivate)
        COM_INTERFACE_ENTRY(IDispatch)
    END_COM_MAP()
    STDMETHOD(get_LocalPolicy)(INetFwPolicy** localPolicy);
    STDMETHOD(get_CurrentProfileType)(NET_FW_PROFILE_TYPE* profileType);
    STDMETHOD(RestoreDefaults)();
    STDMETHOD(IsPortAllowed)(BSTR imageFileName, NET_FW_IP_VERSION ipVersion, LONG portNumber, BSTR localAddress,
                             NET_FW_IP_PROTOCOL ipProtocol, VARIANT* allowed, VARIANT* restricted);
    STDMETHOD(IsIcmpTypeAllowed)(NET_FW_IP_VERSION ipVersion, BSTR localAddress, BYTE type, VARIANT* allowed,
                                 VARIANT* restricted);
    STDMETHOD(GetScratchPolicy)(BSTR policyKeyName, INetFwPolicy** scratchPolicy);
};

// What _NewEnum of a list gives: the objects of the list as they were when it was asked for.
class ATL_NO_VTABLE CFwEnum :
    public CComObjectRootEx<CComMultiThreadModel>,
    public IEnumVARIANT
{
public:
    BEGIN_COM_MAP(CFwEnum)
        COM_INTERFACE_ENTRY(IEnumVARIANT)
    END_COM_MAP()
    CFwEnum() : m_Items(NULL), m_Count(0), m_Next(0) {}
    ~CFwEnum();
    IDispatch** m_Items; ULONG m_Count, m_Next;
    HRESULT Append(IDispatch* item);            // takes the reference
    STDMETHOD(Next)(ULONG celt, VARIANT* rgVar, ULONG* pCeltFetched);
    STDMETHOD(Skip)(ULONG celt);
    STDMETHOD(Reset)();
    STDMETHOD(Clone)(IEnumVARIANT** ppEnum);
};
