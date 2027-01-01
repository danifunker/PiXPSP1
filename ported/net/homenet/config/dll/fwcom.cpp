// fwcom.cpp: the firewall's programming interface (fwcom.h, netfw.idl) over the registry.
// PiXP: written for the port.

#include "pch.h"
#pragma hdrstop

#include <shlwapi.h>
#include "fwcom.h"

static const WCHAR c_wszPorts[] = L"GloballyOpenPorts\\List";
static const WCHAR c_wszApps[]  = L"AuthorizedApplications\\List";
static const WCHAR c_wszIcmp[]  = L"IcmpSettings";
static const WCHAR c_wszAdmin[] = L"RemoteAdminSettings";

const FW_SERVICE_PORT g_FwServicePorts[] =
{
    { NET_FW_SERVICE_FILE_AND_PRINT, 137,  NET_FW_IP_PROTOCOL_UDP, IDS_FW_NB_NAME },
    { NET_FW_SERVICE_FILE_AND_PRINT, 138,  NET_FW_IP_PROTOCOL_UDP, IDS_FW_NB_DATAGRAM },
    { NET_FW_SERVICE_FILE_AND_PRINT, 139,  NET_FW_IP_PROTOCOL_TCP, IDS_FW_NB_SESSION },
    { NET_FW_SERVICE_FILE_AND_PRINT, 445,  NET_FW_IP_PROTOCOL_TCP, IDS_FW_SMB },
    { NET_FW_SERVICE_UPNP,           1900, NET_FW_IP_PROTOCOL_UDP, IDS_FW_SSDP },
    { NET_FW_SERVICE_UPNP,           2869, NET_FW_IP_PROTOCOL_TCP, IDS_FW_UPNP_TCP },
    { NET_FW_SERVICE_REMOTE_DESKTOP, 3389, NET_FW_IP_PROTOCOL_TCP, IDS_FW_RDP },
};
const int g_cFwServicePorts = sizeof(g_FwServicePorts) / sizeof(g_FwServicePorts[0]);

static const LPCWSTR c_IcmpNames[10] =
{
    L"AllowOutboundDestinationUnreachable", L"AllowRedirect", L"AllowInboundEchoRequest",
    L"AllowOutboundTimeExceeded", L"AllowOutboundParameterProblem", L"AllowOutboundSourceQuench",
    L"AllowInboundRouterRequest", L"AllowInboundTimestampRequest", L"AllowInboundMaskRequest",
    L"AllowOutboundPacketTooBig"
};

// ---------------------------------------------------------------------------------------------------------
// The registry.

static LPCWSTR FwProfileName(NET_FW_PROFILE_TYPE t)
{
    return t == NET_FW_PROFILE_DOMAIN ? L"DomainProfile" : L"StandardProfile";
}

static LONG FwKey(const FW_STORE& s, LPCWSTR sub, BOOL write, HKEY* k)
{
    WCHAR path[MAX_PATH + 96];
    if (sub != NULL) wnsprintfW(path, ARRAYSIZE(path), L"%s\\%s\\%s", s.Root, FwProfileName(s.Type), sub);
    else wnsprintfW(path, ARRAYSIZE(path), L"%s\\%s", s.Root, FwProfileName(s.Type));
    if (write) return RegCreateKeyExW(HKEY_LOCAL_MACHINE, path, 0, NULL, 0, KEY_READ | KEY_WRITE, NULL, k, NULL);
    return RegOpenKeyExW(HKEY_LOCAL_MACHINE, path, 0, KEY_READ, k);
}

DWORD FwGetDword(const FW_STORE& s, LPCWSTR sub, LPCWSTR name, DWORD def)
{
    HKEY k; DWORD v = def, cb = sizeof(v), type = 0;
    if (FwKey(s, sub, FALSE, &k) != ERROR_SUCCESS) return def;
    if (RegQueryValueExW(k, name, NULL, &type, (LPBYTE)&v, &cb) != ERROR_SUCCESS || type != REG_DWORD) v = def;
    RegCloseKey(k);
    return v;
}

HRESULT FwSetDword(const FW_STORE& s, LPCWSTR sub, LPCWSTR name, DWORD value)
{
    HKEY k; LONG e = FwKey(s, sub, TRUE, &k);
    if (e == ERROR_SUCCESS) { e = RegSetValueExW(k, name, 0, REG_DWORD, (const BYTE*)&value, sizeof(value)); RegCloseKey(k); }
    return HRESULT_FROM_WIN32(e);
}

// A value of a key as a string the caller frees; NULL when there is none.
static LPWSTR FwGetString(HKEY k, LPCWSTR name)
{
    DWORD cb = 0, type = 0;
    if (RegQueryValueExW(k, name, NULL, &type, NULL, &cb) != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ)) return NULL;
    LPWSTR v = (LPWSTR)malloc(cb + sizeof(WCHAR));
    if (v == NULL) return NULL;
    if (RegQueryValueExW(k, name, NULL, &type, (LPBYTE)v, &cb) != ERROR_SUCCESS) { free(v); return NULL; }
    v[cb / sizeof(WCHAR)] = 0;
    return v;
}

HRESULT FwSetString(const FW_STORE& s, LPCWSTR sub, LPCWSTR name, LPCWSTR value)
{
    HKEY k; LONG e = FwKey(s, sub, TRUE, &k);
    if (e == ERROR_SUCCESS) {
        e = RegSetValueExW(k, name, 0, REG_SZ, (const BYTE*)value, (lstrlenW(value) + 1) * sizeof(WCHAR));
        RegCloseKey(k);
    }
    return HRESULT_FROM_WIN32(e);
}

// The RemoteAddresses of a key ("*" when it has none).
HRESULT FwGetScope(const FW_STORE& s, LPCWSTR sub, CComBSTR& scope)
{
    HKEY k; LPWSTR v = NULL;
    if (FwKey(s, sub, FALSE, &k) == ERROR_SUCCESS) { v = FwGetString(k, L"RemoteAddresses"); RegCloseKey(k); }
    scope = v != NULL && v[0] != 0 ? v : L"*";
    free(v);
    return scope.m_str != NULL ? S_OK : E_OUTOFMEMORY;
}

static HRESULT FwDeleteValue(const FW_STORE& s, LPCWSTR sub, LPCWSTR name)
{
    HKEY k; LONG e = FwKey(s, sub, TRUE, &k);
    if (e == ERROR_FILE_NOT_FOUND) return HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
    if (e == ERROR_SUCCESS) { e = RegDeleteValueW(k, name); RegCloseKey(k); }
    return HRESULT_FROM_WIN32(e);
}

// ---------------------------------------------------------------------------------------------------------
// Scopes and names.

NET_FW_SCOPE FwScopeKind(LPCWSTR scope)
{
    if (scope == NULL || scope[0] == 0 || lstrcmpW(scope, L"*") == 0) return NET_FW_SCOPE_ALL;
    if (lstrcmpiW(scope, L"LocalSubNet") == 0) return NET_FW_SCOPE_LOCAL_SUBNET;
    return NET_FW_SCOPE_CUSTOM;
}

// a.b.c.d at *p, which is moved past it
static BOOL FwDotted(LPCWSTR* p)
{
    LPCWSTR s = *p;
    for (int i = 0; i < 4; i++) {
        int v = 0, d = 0;
        while (*s >= L'0' && *s <= L'9' && d < 4) { v = v * 10 + (*s - L'0'); s++; d++; }
        if (d == 0 || d > 3 || v > 255) return FALSE;
        if (i < 3) { if (*s != L'.') return FALSE; s++; }
    }
    *p = s;
    return TRUE;
}

// "*", or a list with commas of: LocalSubnet, an address, an address with a mask or with a count of bits.
BOOL FwScopeValid(LPCWSTR scope)
{
    if (scope == NULL || scope[0] == 0) return FALSE;
    if (lstrcmpW(scope, L"*") == 0) return TRUE;
    LPCWSTR s = scope;
    for (;;) {
        while (*s == L' ') s++;
        if (StrCmpNIW(s, L"LocalSubnet", 11) == 0) s += 11;
        else {
            if (!FwDotted(&s)) return FALSE;
            if (*s == L'/') {
                s++;
                LPCWSTR m = s;
                if (!FwDotted(&m)) {
                    int v = 0, d = 0;
                    m = s;
                    while (*m >= L'0' && *m <= L'9' && d < 3) { v = v * 10 + (*m - L'0'); m++; d++; }
                    if (d == 0 || v > 32) return FALSE;
                }
                s = m;
            }
        }
        while (*s == L' ') s++;
        if (*s == 0) return TRUE;
        if (*s != L',') return FALSE;
        s++;
    }
}

// The name of an entry as a program sees it: the text, or what "@file,-number" names. The names SP2 keeps
// in xpsp2res.dll (which the port has not) are in this module.
HRESULT FwNameOut(LPCWSTR stored, BSTR* out)
{
    WCHAR text[512];
    if (out == NULL) return E_POINTER;
    if (stored == NULL) stored = L"";
    if (stored[0] == L'@') {
        if (StrCmpNIW(stored, L"@xpsp2res.dll,-220", 18) == 0) {
            int id = StrToIntW(stored + 18);
            if (id >= 0 && id <= 99 && LoadStringW(_Module.GetResourceInstance(), IDS_FW_NAME_BASE + id, text, ARRAYSIZE(text)) > 0)
                stored = text;
        } else if (SUCCEEDED(SHLoadIndirectString(stored, text, ARRAYSIZE(text), NULL))) stored = text;
    }
    *out = SysAllocString(stored);
    return *out ? S_OK : E_OUTOFMEMORY;
}

int FwServicePortOf(LONG port, NET_FW_IP_PROTOCOL proto)
{
    for (int i = 0; i < g_cFwServicePorts; i++)
        if (g_FwServicePorts[i].Port == port && g_FwServicePorts[i].Protocol == proto) return i;
    return -1;
}

// The next field of "a:b:c" into out; where the one after it starts, or NULL after the last.
static LPCWSTR FwField(LPCWSTR s, LPWSTR out, int cch)
{
    int n = 0;
    while (*s != 0 && *s != L':') { if (n < cch - 1) out[n++] = *s; s++; }
    out[n] = 0;
    return *s == L':' ? s + 1 : NULL;
}

// ---------------------------------------------------------------------------------------------------------
// Open ports: "445:TCP" = "445:TCP:LocalSubNet:Enabled:name".

static void FwPortValueName(LONG port, NET_FW_IP_PROTOCOL proto, LPWSTR out, int cch)
{
    wnsprintfW(out, cch, L"%d:%s", port, proto == NET_FW_IP_PROTOCOL_UDP ? L"UDP" : L"TCP");
}

static BOOL FwPortParse(LPCWSTR data, FW_PORT& p)
{
    WCHAR f[64]; LPCWSTR s = data;
    s = FwField(s, f, ARRAYSIZE(f));
    p.Port = StrToIntW(f);
    if (s == NULL || p.Port < 1 || p.Port > 65535) return FALSE;
    s = FwField(s, f, ARRAYSIZE(f));
    if (lstrcmpiW(f, L"TCP") == 0) p.Protocol = NET_FW_IP_PROTOCOL_TCP;
    else if (lstrcmpiW(f, L"UDP") == 0) p.Protocol = NET_FW_IP_PROTOCOL_UDP;
    else return FALSE;
    p.Scope = L"*"; p.Enabled = TRUE; p.Name = L"";
    if (s == NULL) return TRUE;
    LPWSTR scope = (LPWSTR)malloc((lstrlenW(s) + 1) * sizeof(WCHAR));
    if (scope == NULL) return FALSE;
    s = FwField(s, scope, lstrlenW(s) + 1);
    if (scope[0] != 0) p.Scope = scope;
    free(scope);
    if (s == NULL) return TRUE;
    s = FwField(s, f, ARRAYSIZE(f));
    p.Enabled = lstrcmpiW(f, L"Disabled") != 0;
    if (s != NULL) p.Name = s;
    return TRUE;
}

HRESULT FwPortRead(const FW_STORE& s, LONG port, NET_FW_IP_PROTOCOL proto, FW_PORT& p)
{
    WCHAR name[24]; HKEY k;
    FwPortValueName(port, proto, name, ARRAYSIZE(name));
    if (FwKey(s, c_wszPorts, FALSE, &k) != ERROR_SUCCESS) return HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
    LPWSTR v = FwGetString(k, name);
    RegCloseKey(k);
    if (v == NULL) return HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
    BOOL ok = FwPortParse(v, p);
    free(v);
    return ok ? S_OK : HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
}

HRESULT FwPortWrite(const FW_STORE& s, const FW_PORT& p)
{
    WCHAR name[24];
    FwPortValueName(p.Port, p.Protocol, name, ARRAYSIZE(name));
    int cch = lstrlenW(name) + p.Scope.Length() + p.Name.Length() + 16;
    LPWSTR v = (LPWSTR)malloc(cch * sizeof(WCHAR));
    if (v == NULL) return E_OUTOFMEMORY;
    wnsprintfW(v, cch, L"%s:%s:%s:%s", name, p.Scope.m_str ? p.Scope.m_str : L"*", p.Enabled ? L"Enabled" : L"Disabled",
               p.Name.m_str ? p.Name.m_str : L"");
    HRESULT hr = FwSetString(s, c_wszPorts, name, v);
    free(v);
    return hr;
}

HRESULT FwPortDelete(const FW_STORE& s, LONG port, NET_FW_IP_PROTOCOL proto)
{
    WCHAR name[24];
    FwPortValueName(port, proto, name, ARRAYSIZE(name));
    return FwDeleteValue(s, c_wszPorts, name);
}

HRESULT FwPortList(const FW_STORE& s, FwList<FW_PORT>& list)
{
    HKEY k; WCHAR name[64];
    if (FwKey(s, c_wszPorts, FALSE, &k) != ERROR_SUCCESS) return S_OK;
    for (DWORD i = 0; ; i++) {
        DWORD cch = ARRAYSIZE(name);
        LONG e = RegEnumValueW(k, i, name, &cch, NULL, NULL, NULL, NULL);
        if (e == ERROR_NO_MORE_ITEMS) break;
        if (e != ERROR_SUCCESS) continue;               // (a name too long for a port is no port)
        LPWSTR v = FwGetString(k, name);
        if (v == NULL) continue;
        FW_PORT* p = new FW_PORT;
        if (p != NULL && FwPortParse(v, *p)) { if (!list.Add(p)) { free(v); RegCloseKey(k); return E_OUTOFMEMORY; } }
        else delete p;
        free(v);
    }
    RegCloseKey(k);
    return S_OK;
}

// ---------------------------------------------------------------------------------------------------------
// Authorized applications: "path" = "path:*:Enabled:name".

static BOOL FwSamePath(LPCWSTR a, LPCWSTR b)
{
    WCHAR x[MAX_PATH * 2], y[MAX_PATH * 2];
    if (ExpandEnvironmentStringsW(a, x, ARRAYSIZE(x)) == 0) lstrcpynW(x, a, ARRAYSIZE(x));
    if (ExpandEnvironmentStringsW(b, y, ARRAYSIZE(y)) == 0) lstrcpynW(y, b, ARRAYSIZE(y));
    return lstrcmpiW(x, y) == 0;
}

static BOOL FwAppParse(LPCWSTR valueName, LPCWSTR data, FW_APP& a)
{
    WCHAR f[64];
    int n = lstrlenW(valueName);
    LPCWSTR s = data;
    a.Path = valueName; a.Scope = L"*"; a.Enabled = TRUE; a.Name = L"";
    // (the path has a colon of its own after the drive letter: the fields start after the path)
    if (StrCmpNIW(data, valueName, n) == 0 && (data[n] == L':' || data[n] == 0)) s = data + n;
    else { s = data; if (s[0] != 0 && s[1] == L':') s += 2; while (*s != 0 && *s != L':') s++; }
    if (*s != L':') return TRUE;
    s++;
    LPWSTR scope = (LPWSTR)malloc((lstrlenW(s) + 1) * sizeof(WCHAR));
    if (scope == NULL) return FALSE;
    s = FwField(s, scope, lstrlenW(s) + 1);
    if (scope[0] != 0) a.Scope = scope;
    free(scope);
    if (s == NULL) return TRUE;
    s = FwField(s, f, ARRAYSIZE(f));
    a.Enabled = lstrcmpiW(f, L"Disabled") != 0;
    if (s != NULL) a.Name = s;
    return TRUE;
}

HRESULT FwAppList(const FW_STORE& s, FwList<FW_APP>& list)
{
    HKEY k; WCHAR name[MAX_PATH * 2];
    if (FwKey(s, c_wszApps, FALSE, &k) != ERROR_SUCCESS) return S_OK;
    for (DWORD i = 0; ; i++) {
        DWORD cch = ARRAYSIZE(name);
        LONG e = RegEnumValueW(k, i, name, &cch, NULL, NULL, NULL, NULL);
        if (e == ERROR_NO_MORE_ITEMS) break;
        if (e != ERROR_SUCCESS) continue;
        LPWSTR v = FwGetString(k, name);
        if (v == NULL) continue;
        FW_APP* a = new FW_APP;
        if (a != NULL && FwAppParse(name, v, *a)) { if (!list.Add(a)) { free(v); RegCloseKey(k); return E_OUTOFMEMORY; } }
        else delete a;
        free(v);
    }
    RegCloseKey(k);
    return S_OK;
}

// The entry of a program, by its path with or without the names of the environment in it.
HRESULT FwAppRead(const FW_STORE& s, LPCWSTR path, FW_APP& a)
{
    FwList<FW_APP> list;
    HRESULT hr = FwAppList(s, list);
    if (FAILED(hr)) return hr;
    for (int i = 0; i < list.n; i++)
        if (FwSamePath(list.p[i]->Path, path)) {
            a.Path = list.p[i]->Path; a.Scope = list.p[i]->Scope; a.Enabled = list.p[i]->Enabled; a.Name = list.p[i]->Name;
            return S_OK;
        }
    return HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
}

HRESULT FwAppWrite(const FW_STORE& s, const FW_APP& a)
{
    if (a.Path.Length() == 0) return E_INVALIDARG;
    // (an entry of the same program under another spelling of its path is this one)
    FW_APP old;
    if (SUCCEEDED(FwAppRead(s, a.Path, old)) && lstrcmpW(old.Path, a.Path) != 0) FwDeleteValue(s, c_wszApps, old.Path);
    int cch = a.Path.Length() + a.Scope.Length() + a.Name.Length() + 16;
    LPWSTR v = (LPWSTR)malloc(cch * sizeof(WCHAR));
    if (v == NULL) return E_OUTOFMEMORY;
    wnsprintfW(v, cch, L"%s:%s:%s:%s", a.Path.m_str, a.Scope.m_str ? a.Scope.m_str : L"*", a.Enabled ? L"Enabled" : L"Disabled",
               a.Name.m_str ? a.Name.m_str : L"");
    HRESULT hr = FwSetString(s, c_wszApps, a.Path, v);
    free(v);
    return hr;
}

HRESULT FwAppDelete(const FW_STORE& s, LPCWSTR path)
{
    FW_APP old;
    HRESULT hr = FwAppRead(s, path, old);
    if (FAILED(hr)) return hr;
    return FwDeleteValue(s, c_wszApps, old.Path);
}

// Both profiles as setup leaves them: the firewall on, no exception but Remote Assistance (netfw.inf of SP2).
HRESULT FwRestoreDefaults(LPCWSTR root)
{
    FW_STORE s; HRESULT hr = S_OK;
    lstrcpynW(s.Root, root, ARRAYSIZE(s.Root));
    for (int t = NET_FW_PROFILE_DOMAIN; t <= NET_FW_PROFILE_STANDARD; t++) {
        WCHAR path[MAX_PATH + 32]; HKEY k;
        s.Type = (NET_FW_PROFILE_TYPE)t;
        wnsprintfW(path, ARRAYSIZE(path), L"%s\\%s", s.Root, FwProfileName(s.Type));
        DWORD e = SHDeleteKeyW(HKEY_LOCAL_MACHINE, path);
        if (e != ERROR_SUCCESS && e != ERROR_FILE_NOT_FOUND) { hr = HRESULT_FROM_WIN32(e); continue; }
        e = FwKey(s, NULL, TRUE, &k);
        if (e != ERROR_SUCCESS) { hr = HRESULT_FROM_WIN32(e); continue; }
        RegCloseKey(k);
        FW_APP a;
        a.Path = L"%windir%\\system32\\sessmgr.exe"; a.Name = L"@xpsp2res.dll,-22019";
        HRESULT h = FwAppWrite(s, a);
        if (FAILED(h)) hr = h;
    }
    return hr;
}

// ---------------------------------------------------------------------------------------------------------
// The objects.

template <class C> static HRESULT FwNew(CComObject<C>** obj)
{
    HRESULT hr = CComObject<C>::CreateInstance(obj);
    if (SUCCEEDED(hr)) (*obj)->AddRef();
    return hr;
}

// CFwEnum

CFwEnum::~CFwEnum()
{
    for (ULONG i = 0; i < m_Count; i++) m_Items[i]->Release();
    free(m_Items);
}

HRESULT CFwEnum::Append(IDispatch* item)
{
    IDispatch** q = (IDispatch**)realloc(m_Items, (m_Count + 1) * sizeof(IDispatch*));
    if (q == NULL) { item->Release(); return E_OUTOFMEMORY; }
    m_Items = q; m_Items[m_Count++] = item;
    return S_OK;
}

STDMETHODIMP CFwEnum::Next(ULONG celt, VARIANT* rgVar, ULONG* pCeltFetched)
{
    ULONG n = 0;
    if (rgVar == NULL || (celt != 1 && pCeltFetched == NULL)) return E_POINTER;
    while (n < celt && m_Next < m_Count) {
        VariantInit(&rgVar[n]);
        V_VT(&rgVar[n]) = VT_DISPATCH; V_DISPATCH(&rgVar[n]) = m_Items[m_Next]; m_Items[m_Next]->AddRef();
        n++; m_Next++;
    }
    if (pCeltFetched != NULL) *pCeltFetched = n;
    return n == celt ? S_OK : S_FALSE;
}

STDMETHODIMP CFwEnum::Skip(ULONG celt)
{
    if (m_Count - m_Next < celt) { m_Next = m_Count; return S_FALSE; }
    m_Next += celt;
    return S_OK;
}

STDMETHODIMP CFwEnum::Reset() { m_Next = 0; return S_OK; }

STDMETHODIMP CFwEnum::Clone(IEnumVARIANT** ppEnum)
{
    if (ppEnum == NULL) return E_POINTER;
    *ppEnum = NULL;
    CComObject<CFwEnum>* e;
    HRESULT hr = FwNew(&e);
    if (FAILED(hr)) return hr;
    for (ULONG i = 0; i < m_Count && SUCCEEDED(hr); i++) { m_Items[i]->AddRef(); hr = e->Append(m_Items[i]); }
    if (FAILED(hr)) { e->Release(); return hr; }
    e->m_Next = m_Next;
    *ppEnum = e;
    return S_OK;
}

// CFwRemoteAdmin

HRESULT CFwRemoteAdmin::Load()
{
    m_Enabled = FwGetDword(m_Store, c_wszAdmin, L"Enabled", 0) != 0;
    return FwGetScope(m_Store, c_wszAdmin, m_Scope);
}

HRESULT CFwRemoteAdmin::Save()
{
    HRESULT hr = FwSetDword(m_Store, c_wszAdmin, L"Enabled", m_Enabled ? 1 : 0);
    if (SUCCEEDED(hr)) hr = FwSetString(m_Store, c_wszAdmin, L"RemoteAddresses", m_Scope);
    return hr;
}

// CFwIcmp

HRESULT CFwIcmp::Get(int which, VARIANT_BOOL* v)
{
    if (v == NULL) return E_POINTER;
    *v = FwGetDword(m_Store, c_wszIcmp, c_IcmpNames[which], 0) != 0 ? VARIANT_TRUE : VARIANT_FALSE;
    return S_OK;
}

HRESULT CFwIcmp::Put(int which, VARIANT_BOOL v)
{
    return FwSetDword(m_Store, c_wszIcmp, c_IcmpNames[which], v != VARIANT_FALSE ? 1 : 0);
}

// CFwOpenPort

HRESULT CFwOpenPort::Load()
{
    if (!m_Bound) return S_OK;
    FW_PORT p;
    HRESULT hr = FwPortRead(m_Store, m_Port.Port, m_Port.Protocol, p);
    // (taken out of the list since: the object keeps what it had, and is of no list any more)
    if (FAILED(hr)) { m_Bound = FALSE; return S_OK; }
    m_Port.Scope = p.Scope; m_Port.Enabled = p.Enabled; m_Port.Name = p.Name;
    return S_OK;
}

HRESULT CFwOpenPort::Save()
{
    return m_Bound ? FwPortWrite(m_Store, m_Port) : S_OK;
}

STDMETHODIMP CFwOpenPort::get_Name(BSTR* name)
{
    HRESULT hr = Load();
    if (FAILED(hr)) return hr;
    int i = FwServicePortOf(m_Port.Port, m_Port.Protocol);
    if (m_Port.Name.Length() == 0 && i >= 0) {
        WCHAR text[128];
        if (name == NULL) return E_POINTER;
        text[0] = 0; LoadStringW(_Module.GetResourceInstance(), g_FwServicePorts[i].NameId, text, ARRAYSIZE(text));
        *name = SysAllocString(text);
        return *name ? S_OK : E_OUTOFMEMORY;
    }
    return FwNameOut(m_Port.Name, name);
}

STDMETHODIMP CFwOpenPort::put_Name(BSTR name)
{
    if (name == NULL || name[0] == 0) return E_INVALIDARG;
    HRESULT hr = Load();
    if (FAILED(hr)) return hr;
    m_Port.Name = name;
    return Save();
}

STDMETHODIMP CFwOpenPort::get_Protocol(NET_FW_IP_PROTOCOL* proto)
{
    if (proto == NULL) return E_POINTER;
    *proto = m_Port.Protocol;
    return S_OK;
}

STDMETHODIMP CFwOpenPort::put_Protocol(NET_FW_IP_PROTOCOL proto)
{
    if (proto != NET_FW_IP_PROTOCOL_TCP && proto != NET_FW_IP_PROTOCOL_UDP) return E_INVALIDARG;
    if (proto == m_Port.Protocol) return S_OK;
    HRESULT hr = Load();
    if (FAILED(hr)) return hr;
    // (the port and the protocol are what the list knows an entry by: the entry moves)
    if (m_Bound) {
        if (FwServicePortOf(m_Port.Port, m_Port.Protocol) >= 0) return E_ACCESSDENIED;
        FwPortDelete(m_Store, m_Port.Port, m_Port.Protocol);
    }
    m_Port.Protocol = proto;
    return Save();
}

STDMETHODIMP CFwOpenPort::get_Port(LONG* port)
{
    if (port == NULL) return E_POINTER;
    *port = m_Port.Port;
    return S_OK;
}

STDMETHODIMP CFwOpenPort::put_Port(LONG port)
{
    if (port < 1 || port > 65535) return E_INVALIDARG;
    if (port == m_Port.Port) return S_OK;
    HRESULT hr = Load();
    if (FAILED(hr)) return hr;
    if (m_Bound) {
        if (FwServicePortOf(m_Port.Port, m_Port.Protocol) >= 0) return E_ACCESSDENIED;
        FwPortDelete(m_Store, m_Port.Port, m_Port.Protocol);
    }
    m_Port.Port = port;
    return Save();
}

STDMETHODIMP CFwOpenPort::get_BuiltIn(VARIANT_BOOL* builtIn)
{
    if (builtIn == NULL) return E_POINTER;
    *builtIn = FwServicePortOf(m_Port.Port, m_Port.Protocol) >= 0 ? VARIANT_TRUE : VARIANT_FALSE;
    return S_OK;
}

// CFwOpenPorts

// The ports of this list: those of the registry, or the ports of the service as the registry has them (one it
// has not is off, with the scope the service starts with).
HRESULT CFwOpenPorts::List(FwList<FW_PORT>& list)
{
    if (m_Service == NET_FW_SERVICE_NONE) return FwPortList(m_Store, list);
    for (int i = 0; i < g_cFwServicePorts; i++) {
        if (g_FwServicePorts[i].Service != m_Service) continue;
        FW_PORT* p = new FW_PORT;
        if (p == NULL) return E_OUTOFMEMORY;
        if (FAILED(FwPortRead(m_Store, g_FwServicePorts[i].Port, g_FwServicePorts[i].Protocol, *p))) {
            p->Port = g_FwServicePorts[i].Port; p->Protocol = g_FwServicePorts[i].Protocol; p->Enabled = FALSE;
            p->Scope = m_Service == NET_FW_SERVICE_FILE_AND_PRINT ? L"LocalSubNet" : L"*";
        }
        if (!list.Add(p)) return E_OUTOFMEMORY;
    }
    return S_OK;
}

static HRESULT FwPortObject(const FW_STORE& s, const FW_PORT& p, BOOL bound, INetFwOpenPort** out)
{
    CComObject<CFwOpenPort>* o;
    HRESULT hr = FwNew(&o);
    if (FAILED(hr)) return hr;
    o->m_Store = s; o->m_Bound = bound;
    o->m_Port.Port = p.Port; o->m_Port.Protocol = p.Protocol; o->m_Port.Scope = p.Scope; o->m_Port.Enabled = p.Enabled; o->m_Port.Name = p.Name;
    *out = o;
    return S_OK;
}

STDMETHODIMP CFwOpenPorts::get_Count(LONG* count)
{
    if (count == NULL) return E_POINTER;
    FwList<FW_PORT> list;
    HRESULT hr = List(list);
    *count = list.n;
    return hr;
}

STDMETHODIMP CFwOpenPorts::Add(INetFwOpenPort* port)
{
    FW_PORT p; CComBSTR addrs; VARIANT_BOOL on = VARIANT_TRUE; NET_FW_SCOPE scope = NET_FW_SCOPE_ALL;
    if (port == NULL) return E_POINTER;
    if (m_Service != NET_FW_SERVICE_NONE) return E_ACCESSDENIED;        // (the ports of a service are what they are)
    HRESULT hr = port->get_Port(&p.Port);
    if (SUCCEEDED(hr)) hr = port->get_Protocol(&p.Protocol);
    if (SUCCEEDED(hr)) hr = port->get_Name(&p.Name);
    if (SUCCEEDED(hr)) hr = port->get_Enabled(&on);
    if (SUCCEEDED(hr)) hr = port->get_Scope(&scope);
    if (SUCCEEDED(hr)) hr = port->get_RemoteAddresses(&addrs);
    if (FAILED(hr)) return hr;
    if (p.Port < 1 || p.Port > 65535 || p.Name.Length() == 0) return E_INVALIDARG;
    p.Enabled = on != VARIANT_FALSE;
    p.Scope = scope == NET_FW_SCOPE_ALL ? L"*" : scope == NET_FW_SCOPE_LOCAL_SUBNET ? L"LocalSubNet" : (LPCWSTR)addrs;
    return FwPortWrite(m_Store, p);
}

STDMETHODIMP CFwOpenPorts::Remove(LONG portNumber, NET_FW_IP_PROTOCOL ipProtocol)
{
    if (m_Service != NET_FW_SERVICE_NONE) return E_ACCESSDENIED;
    HRESULT hr = FwPortDelete(m_Store, portNumber, ipProtocol);
    return hr == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) ? S_OK : hr;
}

STDMETHODIMP CFwOpenPorts::Item(LONG portNumber, NET_FW_IP_PROTOCOL ipProtocol, INetFwOpenPort** openPort)
{
    if (openPort == NULL) return E_POINTER;
    *openPort = NULL;
    FwList<FW_PORT> list;
    HRESULT hr = List(list);
    if (FAILED(hr)) return hr;
    for (int i = 0; i < list.n; i++)
        if (list.p[i]->Port == portNumber && list.p[i]->Protocol == ipProtocol)
            return FwPortObject(m_Store, *list.p[i], TRUE, openPort);
    return HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
}

STDMETHODIMP CFwOpenPorts::get__NewEnum(IUnknown** newEnum)
{
    if (newEnum == NULL) return E_POINTER;
    *newEnum = NULL;
    FwList<FW_PORT> list;
    HRESULT hr = List(list);
    if (FAILED(hr)) return hr;
    CComObject<CFwEnum>* e;
    hr = FwNew(&e);
    for (int i = 0; i < list.n && SUCCEEDED(hr); i++) {
        INetFwOpenPort* o;
        hr = FwPortObject(m_Store, *list.p[i], TRUE, &o);
        if (SUCCEEDED(hr)) hr = e->Append(o);
    }
    if (FAILED(hr)) { if (e != NULL) e->Release(); return hr; }
    *newEnum = static_cast<IEnumVARIANT*>(e);
    return S_OK;
}

// CFwService: what its ports have in common. It is on when all of them are; it has the scope of the first;
// it is "customized" when they differ.

// What the ports of a service have in common, and all of them set alike.
static void FwServiceLoad(const FW_STORE& s, NET_FW_SERVICE_TYPE type, BOOL& enabled, CComBSTR& scope, BOOL& customized)
{
    BOOL first = TRUE;
    enabled = TRUE; customized = FALSE;
    scope = type == NET_FW_SERVICE_FILE_AND_PRINT ? L"LocalSubNet" : L"*";
    for (int i = 0; i < g_cFwServicePorts; i++) {
        if (g_FwServicePorts[i].Service != type) continue;
        FW_PORT p; BOOL on = FALSE;
        if (SUCCEEDED(FwPortRead(s, g_FwServicePorts[i].Port, g_FwServicePorts[i].Protocol, p))) on = p.Enabled;
        else p.Scope = scope;
        if (first) { enabled = on; scope = p.Scope; first = FALSE; }
        else if (on != enabled || lstrcmpiW(p.Scope, scope) != 0) { customized = TRUE; if (!on) enabled = FALSE; }
    }
}

static HRESULT FwServiceSave(const FW_STORE& s, NET_FW_SERVICE_TYPE type, BOOL enabled, LPCWSTR scope)
{
    HRESULT hr = S_OK;
    for (int i = 0; i < g_cFwServicePorts && SUCCEEDED(hr); i++) {
        if (g_FwServicePorts[i].Service != type) continue;
        FW_PORT p; WCHAR name[40];
        p.Port = g_FwServicePorts[i].Port; p.Protocol = g_FwServicePorts[i].Protocol;
        p.Scope = scope; p.Enabled = enabled;
        wnsprintfW(name, ARRAYSIZE(name), L"@xpsp2res.dll,-%d", 22000 + (g_FwServicePorts[i].NameId - IDS_FW_NAME_BASE));
        p.Name = name;
        hr = FwPortWrite(s, p);
    }
    return hr;
}

HRESULT CFwService::Load()
{
    FwServiceLoad(m_Store, m_Type, m_Enabled, m_Scope, m_Customized);
    return S_OK;
}

HRESULT CFwService::Save()
{
    return FwServiceSave(m_Store, m_Type, m_Enabled, m_Scope);
}

// For the parts of the system that switch something on which the firewall would then keep out, as SP2's do:
// sharing a folder lets file and printer sharing in, allowing Remote Desktop lets Remote Desktop in. In the
// profile in use, with the scope the service has (file sharing starts with the local subnet). A service that
// is let in already is left as it is. Win32 error codes.
extern "C" DWORD WINAPI PixpFwEnableService(ULONG Service, BOOL Enable)
{
    FW_STORE s; BOOL enabled, customized; CComBSTR scope;
    if (Service >= NET_FW_SERVICE_NONE) return ERROR_INVALID_PARAMETER;
    lstrcpyW(s.Root, FW_POLICY_ROOT); s.Type = FwCurrentProfile();
    FwServiceLoad(s, (NET_FW_SERVICE_TYPE)Service, enabled, scope, customized);
    if ((enabled != FALSE) == (Enable != FALSE) && !customized) return NO_ERROR;
    HRESULT hr = FwServiceSave(s, (NET_FW_SERVICE_TYPE)Service, Enable != FALSE, scope);
    return SUCCEEDED(hr) ? NO_ERROR : (HRESULT_FACILITY(hr) == FACILITY_WIN32 ? HRESULT_CODE(hr) : ERROR_GEN_FAILURE);
}

// (the name SP3's hnetcfg.dll has for it; it takes nothing)
extern "C" DWORD WINAPI IcfOpenFileSharingPorts(void)
{
    return PixpFwEnableService(NET_FW_SERVICE_FILE_AND_PRINT, TRUE);
}

STDMETHODIMP CFwService::get_Name(BSTR* name)
{
    WCHAR text[128];
    if (name == NULL) return E_POINTER;
    text[0] = 0;
    LoadStringW(_Module.GetResourceInstance(), m_Type == NET_FW_SERVICE_FILE_AND_PRINT ? IDS_FW_SVC_FILEPRINT :
                m_Type == NET_FW_SERVICE_UPNP ? IDS_FW_SVC_UPNP : IDS_FW_SVC_RDP, text, ARRAYSIZE(text));
    *name = SysAllocString(text);
    return *name ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP CFwService::get_Type(NET_FW_SERVICE_TYPE* type)
{
    if (type == NULL) return E_POINTER;
    *type = m_Type;
    return S_OK;
}

STDMETHODIMP CFwService::get_Customized(VARIANT_BOOL* customized)
{
    if (customized == NULL) return E_POINTER;
    Load();
    *customized = m_Customized ? VARIANT_TRUE : VARIANT_FALSE;
    return S_OK;
}

STDMETHODIMP CFwService::get_GloballyOpenPorts(INetFwOpenPorts** openPorts)
{
    if (openPorts == NULL) return E_POINTER;
    *openPorts = NULL;
    CComObject<CFwOpenPorts>* o;
    HRESULT hr = FwNew(&o);
    if (FAILED(hr)) return hr;
    o->m_Store = m_Store; o->m_Service = m_Type;
    *openPorts = o;
    return S_OK;
}

// CFwServices

static HRESULT FwServiceObject(const FW_STORE& s, NET_FW_SERVICE_TYPE type, INetFwService** out)
{
    CComObject<CFwService>* o;
    HRESULT hr = FwNew(&o);
    if (FAILED(hr)) return hr;
    o->m_Store = s; o->m_Type = type; o->m_Enabled = FALSE; o->m_Customized = FALSE;
    *out = o;
    return S_OK;
}

STDMETHODIMP CFwServices::get_Count(LONG* count)
{
    if (count == NULL) return E_POINTER;
    *count = NET_FW_SERVICE_NONE;               // (the three before it)
    return S_OK;
}

STDMETHODIMP CFwServices::Item(NET_FW_SERVICE_TYPE svcType, INetFwService** service)
{
    if (service == NULL) return E_POINTER;
    *service = NULL;
    if (svcType < NET_FW_SERVICE_FILE_AND_PRINT || svcType >= NET_FW_SERVICE_NONE) return E_INVALIDARG;
    return FwServiceObject(m_Store, svcType, service);
}

STDMETHODIMP CFwServices::get__NewEnum(IUnknown** newEnum)
{
    if (newEnum == NULL) return E_POINTER;
    *newEnum = NULL;
    CComObject<CFwEnum>* e;
    HRESULT hr = FwNew(&e);
    for (int t = NET_FW_SERVICE_FILE_AND_PRINT; t < NET_FW_SERVICE_NONE && SUCCEEDED(hr); t++) {
        INetFwService* o;
        hr = FwServiceObject(m_Store, (NET_FW_SERVICE_TYPE)t, &o);
        if (SUCCEEDED(hr)) hr = e->Append(o);
    }
    if (FAILED(hr)) { if (e != NULL) e->Release(); return hr; }
    *newEnum = static_cast<IEnumVARIANT*>(e);
    return S_OK;
}

// CFwApp

HRESULT CFwApp::Load()
{
    if (!m_Bound) return S_OK;
    FW_APP a;
    if (FAILED(FwAppRead(m_Store, m_App.Path, a))) { m_Bound = FALSE; return S_OK; }
    m_App.Scope = a.Scope; m_App.Enabled = a.Enabled; m_App.Name = a.Name;
    return S_OK;
}

HRESULT CFwApp::Save()
{
    return m_Bound ? FwAppWrite(m_Store, m_App) : S_OK;
}

STDMETHODIMP CFwApp::get_Name(BSTR* name)
{
    HRESULT hr = Load();
    return FAILED(hr) ? hr : FwNameOut(m_App.Name, name);
}

STDMETHODIMP CFwApp::put_Name(BSTR name)
{
    if (name == NULL || name[0] == 0) return E_INVALIDARG;
    HRESULT hr = Load();
    if (FAILED(hr)) return hr;
    m_App.Name = name;
    return Save();
}

STDMETHODIMP CFwApp::get_ProcessImageFileName(BSTR* imageFileName)
{
    WCHAR path[MAX_PATH * 2];
    if (imageFileName == NULL) return E_POINTER;
    // (as a program would open it: the names of the environment replaced)
    if (m_App.Path.m_str == NULL || ExpandEnvironmentStringsW(m_App.Path, path, ARRAYSIZE(path)) == 0)
        lstrcpynW(path, m_App.Path.m_str ? m_App.Path.m_str : L"", ARRAYSIZE(path));
    *imageFileName = SysAllocString(path);
    return *imageFileName ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP CFwApp::put_ProcessImageFileName(BSTR imageFileName)
{
    if (imageFileName == NULL || imageFileName[0] == 0) return E_INVALIDARG;
    // (a whole path to a file, with a drive or a name of the environment or a share before it)
    if (!(imageFileName[0] == L'%' || (imageFileName[0] == L'\\' && imageFileName[1] == L'\\') ||
          (imageFileName[1] == L':' && imageFileName[2] == L'\\')))
        return E_INVALIDARG;
    HRESULT hr = Load();
    if (FAILED(hr)) return hr;
    if (m_Bound) FwAppDelete(m_Store, m_App.Path);
    m_App.Path = imageFileName;
    return Save();
}

// CFwApps

static HRESULT FwAppObject(const FW_STORE& s, const FW_APP& a, INetFwAuthorizedApplication** out)
{
    CComObject<CFwApp>* o;
    HRESULT hr = FwNew(&o);
    if (FAILED(hr)) return hr;
    o->m_Store = s; o->m_Bound = TRUE;
    o->m_App.Path = a.Path; o->m_App.Scope = a.Scope; o->m_App.Enabled = a.Enabled; o->m_App.Name = a.Name;
    *out = o;
    return S_OK;
}

STDMETHODIMP CFwApps::get_Count(LONG* count)
{
    if (count == NULL) return E_POINTER;
    FwList<FW_APP> list;
    HRESULT hr = FwAppList(m_Store, list);
    *count = list.n;
    return hr;
}

STDMETHODIMP CFwApps::Add(INetFwAuthorizedApplication* app)
{
    FW_APP a; CComBSTR addrs; VARIANT_BOOL on = VARIANT_TRUE; NET_FW_SCOPE scope = NET_FW_SCOPE_ALL;
    if (app == NULL) return E_POINTER;
    HRESULT hr = app->get_ProcessImageFileName(&a.Path);
    if (SUCCEEDED(hr)) hr = app->get_Name(&a.Name);
    if (SUCCEEDED(hr)) hr = app->get_Enabled(&on);
    if (SUCCEEDED(hr)) hr = app->get_Scope(&scope);
    if (SUCCEEDED(hr)) hr = app->get_RemoteAddresses(&addrs);
    if (FAILED(hr)) return hr;
    if (a.Path.Length() == 0 || a.Name.Length() == 0) return E_INVALIDARG;
    a.Enabled = on != VARIANT_FALSE;
    a.Scope = scope == NET_FW_SCOPE_ALL ? L"*" : scope == NET_FW_SCOPE_LOCAL_SUBNET ? L"LocalSubNet" : (LPCWSTR)addrs;
    return FwAppWrite(m_Store, a);
}

STDMETHODIMP CFwApps::Remove(BSTR imageFileName)
{
    if (imageFileName == NULL || imageFileName[0] == 0) return E_INVALIDARG;
    HRESULT hr = FwAppDelete(m_Store, imageFileName);
    return hr == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) ? S_OK : hr;
}

STDMETHODIMP CFwApps::Item(BSTR imageFileName, INetFwAuthorizedApplication** app)
{
    if (app == NULL) return E_POINTER;
    *app = NULL;
    if (imageFileName == NULL || imageFileName[0] == 0) return E_INVALIDARG;
    FW_APP a;
    HRESULT hr = FwAppRead(m_Store, imageFileName, a);
    return FAILED(hr) ? hr : FwAppObject(m_Store, a, app);
}

STDMETHODIMP CFwApps::get__NewEnum(IUnknown** newEnum)
{
    if (newEnum == NULL) return E_POINTER;
    *newEnum = NULL;
    FwList<FW_APP> list;
    HRESULT hr = FwAppList(m_Store, list);
    if (FAILED(hr)) return hr;
    CComObject<CFwEnum>* e;
    hr = FwNew(&e);
    for (int i = 0; i < list.n && SUCCEEDED(hr); i++) {
        INetFwAuthorizedApplication* o;
        hr = FwAppObject(m_Store, *list.p[i], &o);
        if (SUCCEEDED(hr)) hr = e->Append(o);
    }
    if (FAILED(hr)) { if (e != NULL) e->Release(); return hr; }
    *newEnum = static_cast<IEnumVARIANT*>(e);
    return S_OK;
}

// CFwProfile

HRESULT CFwProfile::GetFlag(LPCWSTR name, DWORD def, VARIANT_BOOL* v)
{
    if (v == NULL) return E_POINTER;
    *v = FwGetDword(m_Store, NULL, name, def) != 0 ? VARIANT_TRUE : VARIANT_FALSE;
    return S_OK;
}

STDMETHODIMP CFwProfile::get_Type(NET_FW_PROFILE_TYPE* type)
{
    if (type == NULL) return E_POINTER;
    *type = m_Store.Type;
    return S_OK;
}

// (a profile that says nothing has the firewall on)
STDMETHODIMP CFwProfile::get_FirewallEnabled(VARIANT_BOOL* enabled) { return GetFlag(L"EnableFirewall", 1, enabled); }
STDMETHODIMP CFwProfile::put_FirewallEnabled(VARIANT_BOOL enabled) { return FwSetDword(m_Store, NULL, L"EnableFirewall", enabled != VARIANT_FALSE); }
STDMETHODIMP CFwProfile::get_ExceptionsNotAllowed(VARIANT_BOOL* notAllowed) { return GetFlag(L"DoNotAllowExceptions", 0, notAllowed); }
STDMETHODIMP CFwProfile::put_ExceptionsNotAllowed(VARIANT_BOOL notAllowed) { return FwSetDword(m_Store, NULL, L"DoNotAllowExceptions", notAllowed != VARIANT_FALSE); }
STDMETHODIMP CFwProfile::get_NotificationsDisabled(VARIANT_BOOL* disabled) { return GetFlag(L"DisableNotifications", 0, disabled); }
STDMETHODIMP CFwProfile::put_NotificationsDisabled(VARIANT_BOOL disabled) { return FwSetDword(m_Store, NULL, L"DisableNotifications", disabled != VARIANT_FALSE); }
STDMETHODIMP CFwProfile::get_UnicastResponsesToMulticastBroadcastDisabled(VARIANT_BOOL* disabled) { return GetFlag(L"DisableUnicastResponsesToMulticastBroadcast", 0, disabled); }
STDMETHODIMP CFwProfile::put_UnicastResponsesToMulticastBroadcastDisabled(VARIANT_BOOL disabled) { return FwSetDword(m_Store, NULL, L"DisableUnicastResponsesToMulticastBroadcast", disabled != VARIANT_FALSE); }

STDMETHODIMP CFwProfile::get_RemoteAdminSettings(INetFwRemoteAdminSettings** remoteAdminSettings)
{
    if (remoteAdminSettings == NULL) return E_POINTER;
    *remoteAdminSettings = NULL;
    CComObject<CFwRemoteAdmin>* o;
    HRESULT hr = FwNew(&o);
    if (FAILED(hr)) return hr;
    o->m_Store = m_Store; o->m_Enabled = FALSE;
    *remoteAdminSettings = o;
    return S_OK;
}

STDMETHODIMP CFwProfile::get_IcmpSettings(INetFwIcmpSettings** icmpSettings)
{
    if (icmpSettings == NULL) return E_POINTER;
    *icmpSettings = NULL;
    CComObject<CFwIcmp>* o;
    HRESULT hr = FwNew(&o);
    if (FAILED(hr)) return hr;
    o->m_Store = m_Store;
    *icmpSettings = o;
    return S_OK;
}

STDMETHODIMP CFwProfile::get_GloballyOpenPorts(INetFwOpenPorts** openPorts)
{
    if (openPorts == NULL) return E_POINTER;
    *openPorts = NULL;
    CComObject<CFwOpenPorts>* o;
    HRESULT hr = FwNew(&o);
    if (FAILED(hr)) return hr;
    o->m_Store = m_Store;
    *openPorts = o;
    return S_OK;
}

STDMETHODIMP CFwProfile::get_Services(INetFwServices** services)
{
    if (services == NULL) return E_POINTER;
    *services = NULL;
    CComObject<CFwServices>* o;
    HRESULT hr = FwNew(&o);
    if (FAILED(hr)) return hr;
    o->m_Store = m_Store;
    *services = o;
    return S_OK;
}

STDMETHODIMP CFwProfile::get_AuthorizedApplications(INetFwAuthorizedApplications** apps)
{
    if (apps == NULL) return E_POINTER;
    *apps = NULL;
    CComObject<CFwApps>* o;
    HRESULT hr = FwNew(&o);
    if (FAILED(hr)) return hr;
    o->m_Store = m_Store;
    *apps = o;
    return S_OK;
}

// CFwPolicy

STDMETHODIMP CFwPolicy::get_CurrentProfile(INetFwProfile** profile)
{
    return GetProfileByType(NET_FW_PROFILE_CURRENT, profile);
}

STDMETHODIMP CFwPolicy::GetProfileByType(NET_FW_PROFILE_TYPE profileType, INetFwProfile** profile)
{
    if (profile == NULL) return E_POINTER;
    *profile = NULL;
    if (profileType == NET_FW_PROFILE_CURRENT) profileType = FwCurrentProfile();
    if (profileType != NET_FW_PROFILE_DOMAIN && profileType != NET_FW_PROFILE_STANDARD) return E_INVALIDARG;
    CComObject<CFwProfile>* o;
    HRESULT hr = FwNew(&o);
    if (FAILED(hr)) return hr;
    lstrcpynW(o->m_Store.Root, m_Root, ARRAYSIZE(o->m_Store.Root)); o->m_Store.Type = profileType;
    *profile = o;
    return S_OK;
}

// CFwMgr

static HRESULT FwPolicyObject(LPCWSTR root, INetFwPolicy** out)
{
    CComObject<CFwPolicy>* o;
    HRESULT hr = FwNew(&o);
    if (FAILED(hr)) return hr;
    lstrcpynW(o->m_Root, root, ARRAYSIZE(o->m_Root));
    *out = o;
    return S_OK;
}

STDMETHODIMP CFwMgr::get_LocalPolicy(INetFwPolicy** localPolicy)
{
    if (localPolicy == NULL) return E_POINTER;
    *localPolicy = NULL;
    return FwPolicyObject(FW_POLICY_ROOT, localPolicy);
}

STDMETHODIMP CFwMgr::get_CurrentProfileType(NET_FW_PROFILE_TYPE* profileType)
{
    if (profileType == NULL) return E_POINTER;
    *profileType = FwCurrentProfile();
    return S_OK;
}

STDMETHODIMP CFwMgr::RestoreDefaults()
{
    return FwRestoreDefaults(FW_POLICY_ROOT);
}

static void FwAnswer(VARIANT* allowed, VARIANT* restricted, BOOL a, BOOL r)
{
    VariantInit(allowed); V_VT(allowed) = VT_BOOL; V_BOOL(allowed) = a ? VARIANT_TRUE : VARIANT_FALSE;
    VariantInit(restricted); V_VT(restricted) = VT_BOOL; V_BOOL(restricted) = r ? VARIANT_TRUE : VARIANT_FALSE;
}

// Whether the policy lets traffic from outside reach this port: of this program when one is named, else of any.
// "restricted": let in, but not from every computer.
STDMETHODIMP CFwMgr::IsPortAllowed(BSTR imageFileName, NET_FW_IP_VERSION ipVersion, LONG portNumber, BSTR localAddress,
                                   NET_FW_IP_PROTOCOL ipProtocol, VARIANT* allowed, VARIANT* restricted)
{
    FW_STORE s;
    if (allowed == NULL || restricted == NULL) return E_POINTER;
    if (ipVersion < NET_FW_IP_VERSION_V4 || ipVersion > NET_FW_IP_VERSION_ANY) return E_INVALIDARG;
    if (portNumber < 0 || portNumber > 65535) return E_INVALIDARG;
    if (ipProtocol != NET_FW_IP_PROTOCOL_TCP && ipProtocol != NET_FW_IP_PROTOCOL_UDP) return E_INVALIDARG;
    lstrcpyW(s.Root, FW_POLICY_ROOT); s.Type = FwCurrentProfile();
    if (FwGetDword(s, NULL, L"EnableFirewall", 1) == 0) { FwAnswer(allowed, restricted, TRUE, FALSE); return S_OK; }
    FwAnswer(allowed, restricted, FALSE, FALSE);
    if (FwGetDword(s, NULL, L"DoNotAllowExceptions", 0) != 0) return S_OK;
    if (imageFileName != NULL && imageFileName[0] != 0) {
        FW_APP a;
        if (SUCCEEDED(FwAppRead(s, imageFileName, a)) && a.Enabled) {
            FwAnswer(allowed, restricted, TRUE, FwScopeKind(a.Scope) != NET_FW_SCOPE_ALL);
            return S_OK;
        }
    }
    FW_PORT p;
    if (SUCCEEDED(FwPortRead(s, portNumber, ipProtocol, p)) && p.Enabled) {
        FwAnswer(allowed, restricted, TRUE, FwScopeKind(p.Scope) != NET_FW_SCOPE_ALL);
        return S_OK;
    }
    // (remote administration opens the ports of RPC and of file sharing)
    if (ipProtocol == NET_FW_IP_PROTOCOL_TCP && (portNumber == 135 || portNumber == 445) &&
        FwGetDword(s, c_wszAdmin, L"Enabled", 0) != 0) {
        CComBSTR scope;
        FwGetScope(s, c_wszAdmin, scope);
        FwAnswer(allowed, restricted, TRUE, FwScopeKind(scope) != NET_FW_SCOPE_ALL);
    }
    return S_OK;
}

STDMETHODIMP CFwMgr::IsIcmpTypeAllowed(NET_FW_IP_VERSION ipVersion, BSTR localAddress, BYTE type, VARIANT* allowed,
                                       VARIANT* restricted)
{
    FW_STORE s; int which = -1;
    if (allowed == NULL || restricted == NULL) return E_POINTER;
    if (ipVersion < NET_FW_IP_VERSION_V4 || ipVersion > NET_FW_IP_VERSION_ANY) return E_INVALIDARG;
    lstrcpyW(s.Root, FW_POLICY_ROOT); s.Type = FwCurrentProfile();
    if (FwGetDword(s, NULL, L"EnableFirewall", 1) == 0) { FwAnswer(allowed, restricted, TRUE, FALSE); return S_OK; }
    FwAnswer(allowed, restricted, FALSE, FALSE);
    if (ipVersion == NET_FW_IP_VERSION_V6) {
        if (type == 2) which = 9; else if (type == 128) which = 2; else if (type == 1) which = 0;
        else if (type == 3) which = 3; else if (type == 4) which = 4; else if (type == 137) which = 1;
    } else switch (type) {
        case 3: which = 0; break;   case 5: which = 1; break;   case 8: which = 2; break;   case 11: which = 3; break;
        case 12: which = 4; break;  case 4: which = 5; break;   case 10: which = 6; break;  case 13: which = 7; break;
        case 17: which = 8; break;
    }
    if (which < 0) return S_OK;
    BOOL on = FwGetDword(s, c_wszIcmp, c_IcmpNames[which], 0) != 0;
    // (an echo request is answered as well when file sharing or remote administration is let in)
    if (!on && which == 2 && FwGetDword(s, NULL, L"DoNotAllowExceptions", 0) == 0) {
        FW_PORT p;
        if (SUCCEEDED(FwPortRead(s, 445, NET_FW_IP_PROTOCOL_TCP, p)) && p.Enabled) on = TRUE;
        else if (FwGetDword(s, c_wszAdmin, L"Enabled", 0) != 0) on = TRUE;
    }
    FwAnswer(allowed, restricted, on, FALSE);
    return S_OK;
}

// A policy kept somewhere else than the one in use (under HKEY_LOCAL_MACHINE): an editor works on it and the
// firewall does not look at it.
STDMETHODIMP CFwMgr::GetScratchPolicy(BSTR policyKeyName, INetFwPolicy** scratchPolicy)
{
    if (scratchPolicy == NULL) return E_POINTER;
    *scratchPolicy = NULL;
    if (policyKeyName == NULL || policyKeyName[0] == 0 || lstrlenW(policyKeyName) >= MAX_PATH) return E_INVALIDARG;
    return FwPolicyObject(policyKeyName, scratchPolicy);
}
