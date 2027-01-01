// fwcfg.cpp: "netsh firewall", the commands of the PiXP Firewall (fwcfg.dll, a helper of netsh).
// PiXP: written for the port. The commands and their parameters are those of XP SP2's netsh, which the
// installers and scripts of that time use ("netsh firewall add allowedprogram ...", "set opmode disable").
//
//   add | set   allowedprogram  [program=]path [name=]name [mode=] [scope=] [addresses=] [profile=]
//   delete      allowedprogram  [program=]path [profile=]
//   add | set   portopening     [protocol=]TCP|UDP|ALL [port=]n [name=]name [mode=] [scope=] [addresses=] [profile=]
//   delete      portopening     [protocol=] [port=] [profile=]
//   set         opmode          [mode=]ENABLE|DISABLE [exceptions=]ENABLE|DISABLE [profile=]
//   set         service         [type=]FILEANDPRINT|REMOTEADMIN|REMOTEDESKTOP|UPNP|ALL [mode=] [scope=] [addresses=] [profile=]
//   set         icmpsetting     [type=]n|ALL [mode=] [profile=]
//   set         notifications   [mode=] [profile=]
//   show        opmode | allowedprogram | portopening | service | icmpsetting | notifications | config | state | currentprofile
//   reset
//
// A parameter is given with its name or in the order above. Everything goes through INetFwMgr (hnetcfg.dll).

#include <windows.h>
#include <netsh.h>
#include <shlwapi.h>
#include <netfw.h>
#include "fwcfg.h"

#ifndef ARRAYSIZE
#define ARRAYSIZE(a) (sizeof(a) / sizeof((a)[0]))
#endif

static HMODULE g_hModule;
static const GUID g_FwcfgGuid = { 0xfff22c39, 0x0129, 0x47bb, { 0x8f, 0x60, 0x2d, 0x52, 0x04, 0xe2, 0x85, 0x5c } };
static const GUID g_NetshGuid = NETSH_ROOT_GUID;

// ---------------------------------------------------------------------------------------------------------
// Parameters.

#define MAX_TAGS 8

// The parameters of a command into v[], by the names of tags or by their order. FALSE: a name that is not
// a tag, a parameter given twice, or more parameters than tags.
static BOOL Parse(LPWSTR* argv, DWORD first, DWORD count, const LPCWSTR* tags, int ntags, LPCWSTR* v)
{
    int next = 0;
    for (int i = 0; i < MAX_TAGS; i++) v[i] = NULL;
    for (DWORD a = first; a < count; a++) {
        LPCWSTR arg = argv[a], eq = StrChrW(arg, L'=');
        int t = -1;
        if (eq != NULL) {
            for (int i = 0; i < ntags; i++)
                if ((int)(eq - arg) == lstrlenW(tags[i]) && StrCmpNIW(arg, tags[i], (int)(eq - arg)) == 0) { t = i; break; }
            // (a path or a list may have an equals sign of its own: only the name of a tag before it is a tag)
            if (t >= 0) arg = eq + 1;
        }
        if (t < 0) { while (next < ntags && v[next] != NULL) next++; t = next; }
        if (t >= ntags || v[t] != NULL) return FALSE;
        v[t] = arg;
    }
    return TRUE;
}

// Which of the words of a list (ended by an empty one) a value is; -1 when none; def when there is no value.
static int Choice(LPCWSTR value, LPCWSTR list, int def)
{
    int i = 0;
    if (value == NULL) return def;
    for (LPCWSTR w = list; *w; w += lstrlenW(w) + 1, i++) if (lstrcmpiW(value, w) == 0) return i;
    return -1;
}

// The profiles a command works on: one or both. FALSE for a word that names none.
static int Profiles(LPCWSTR value, INetFwProfile** out)
{
    INetFwMgr* mgr; INetFwPolicy* policy; int n = 0;
    int which = Choice(value, L"CURRENT\0DOMAIN\0STANDARD\0ALL\0", 0);
    if (which < 0) return -1;
    // (COM on the thread that runs the command: netsh has it there only when another helper brought it,
    // which on ARM64 none does. Not given back: netsh ends with the command or keeps the thread.)
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if (FAILED(CoCreateInstance(CLSID_NetFwMgr, NULL, CLSCTX_INPROC_SERVER, IID_INetFwMgr, (void**)&mgr))) return 0;
    if (SUCCEEDED(mgr->get_LocalPolicy(&policy))) {
        if (which == 0) { if (SUCCEEDED(policy->get_CurrentProfile(&out[n]))) n++; }
        if (which == 1 || which == 3) { if (SUCCEEDED(policy->GetProfileByType(NET_FW_PROFILE_DOMAIN, &out[n]))) n++; }
        if (which == 2 || which == 3) { if (SUCCEEDED(policy->GetProfileByType(NET_FW_PROFILE_STANDARD, &out[n]))) n++; }
        policy->Release();
    }
    mgr->Release();
    return n;
}

// The scope of an exception as RemoteAddresses has it, of the parameters scope and addresses. NULL: not valid.
static BSTR Scope(LPCWSTR scope, LPCWSTR addresses)
{
    int which = Choice(scope, L"ALL\0SUBNET\0CUSTOM\0", addresses != NULL ? 2 : 0);
    if (which < 0 || (which == 2) != (addresses != NULL)) return NULL;
    return SysAllocString(which == 0 ? L"*" : which == 1 ? L"LocalSubnet" : addresses);
}

static DWORD Done(HRESULT hr)
{
    if (SUCCEEDED(hr)) { PrintMessage(L"Ok.\n\n"); return NO_ERROR; }
    if (hr == E_ACCESSDENIED || hr == HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED)) return ERROR_ACCESS_DENIED;
    if (hr == E_INVALIDARG) return ERROR_INVALID_PARAMETER;
    return HRESULT_FACILITY(hr) == FACILITY_WIN32 ? HRESULT_CODE(hr) : ERROR_GEN_FAILURE;
}

static LPCWSTR ProfileName(INetFwProfile* p)
{
    NET_FW_PROFILE_TYPE t = NET_FW_PROFILE_STANDARD;
    p->get_Type(&t);
    return t == NET_FW_PROFILE_DOMAIN ? L"Domain" : L"Standard";
}

static LPCWSTR OnOff(VARIANT_BOOL b) { return b != VARIANT_FALSE ? L"Enable" : L"Disable"; }

// ---------------------------------------------------------------------------------------------------------
// add, set and delete.

static DWORD WINAPI HandleSetApp(LPCWSTR, LPWSTR* argv, DWORD cur, DWORD count, DWORD, LPCVOID, BOOL*)
{
    static const LPCWSTR tags[] = { L"program", L"name", L"mode", L"scope", L"addresses", L"profile" };
    LPCWSTR v[MAX_TAGS]; INetFwProfile* p[2]; HRESULT hr = S_OK;
    if (!Parse(argv, cur, count, tags, 6, v) || v[0] == NULL) return ERROR_SHOW_USAGE;
    int mode = Choice(v[2], L"ENABLE\0DISABLE\0", 0), n = Profiles(v[5], p);
    BSTR scope = Scope(v[3], v[4]);
    if (mode < 0 || n < 0 || scope == NULL) { SysFreeString(scope); for (int i = 0; i < n; i++) p[i]->Release(); return ERROR_SHOW_USAGE; }
    for (int i = 0; i < n; i++) {
        INetFwAuthorizedApplications* apps; INetFwAuthorizedApplication* a = NULL;
        HRESULT h = p[i]->get_AuthorizedApplications(&apps);
        if (SUCCEEDED(h)) {
            BSTR path = SysAllocString(v[0]), name = NULL;
            // (a program that is in the list keeps the name it has when none is given)
            if (v[1] == NULL && SUCCEEDED(apps->Item(path, &a))) { a->get_Name(&name); a->Release(); a = NULL; }
            if (name == NULL) name = SysAllocString(v[1] != NULL ? v[1] : PathFindFileNameW(v[0]));
            h = CoCreateInstance(CLSID_NetFwAuthorizedApplication, NULL, CLSCTX_INPROC_SERVER, IID_INetFwAuthorizedApplication, (void**)&a);
            if (SUCCEEDED(h)) {
                h = a->put_ProcessImageFileName(path);
                if (SUCCEEDED(h)) h = a->put_Name(name);
                if (SUCCEEDED(h)) h = a->put_RemoteAddresses(scope);
                if (SUCCEEDED(h)) h = a->put_Enabled(mode == 0 ? VARIANT_TRUE : VARIANT_FALSE);
                if (SUCCEEDED(h)) h = apps->Add(a);
                a->Release();
            }
            SysFreeString(path); SysFreeString(name);
            apps->Release();
        }
        if (FAILED(h)) hr = h;
        p[i]->Release();
    }
    SysFreeString(scope);
    return n == 0 ? ERROR_GEN_FAILURE : Done(hr);
}

static DWORD WINAPI HandleDelApp(LPCWSTR, LPWSTR* argv, DWORD cur, DWORD count, DWORD, LPCVOID, BOOL*)
{
    static const LPCWSTR tags[] = { L"program", L"profile" };
    LPCWSTR v[MAX_TAGS]; INetFwProfile* p[2]; HRESULT hr = S_OK;
    if (!Parse(argv, cur, count, tags, 2, v) || v[0] == NULL) return ERROR_SHOW_USAGE;
    int n = Profiles(v[1], p);
    if (n < 0) return ERROR_SHOW_USAGE;
    for (int i = 0; i < n; i++) {
        INetFwAuthorizedApplications* apps;
        HRESULT h = p[i]->get_AuthorizedApplications(&apps);
        if (SUCCEEDED(h)) { BSTR path = SysAllocString(v[0]); h = apps->Remove(path); SysFreeString(path); apps->Release(); }
        if (FAILED(h)) hr = h;
        p[i]->Release();
    }
    return n == 0 ? ERROR_GEN_FAILURE : Done(hr);
}

// The port of a parameter, and which protocols: bit 0 TCP, bit 1 UDP.
static BOOL PortOf(LPCWSTR protocol, LPCWSTR port, int* protocols, LONG* number)
{
    int which = Choice(protocol, L"TCP\0UDP\0ALL\0", -1), n = 0;
    if (which < 0 || port == NULL || !StrToIntExW(port, STIF_DEFAULT, &n) || n < 1 || n > 65535) return FALSE;
    *protocols = which == 2 ? 3 : 1 << which; *number = n;
    return TRUE;
}

static DWORD WINAPI HandleSetPort(LPCWSTR, LPWSTR* argv, DWORD cur, DWORD count, DWORD, LPCVOID, BOOL*)
{
    static const LPCWSTR tags[] = { L"protocol", L"port", L"name", L"mode", L"scope", L"addresses", L"profile", L"interface" };
    LPCWSTR v[MAX_TAGS]; INetFwProfile* p[2]; HRESULT hr = S_OK; int protocols; LONG number;
    if (!Parse(argv, cur, count, tags, 8, v) || !PortOf(v[0], v[1], &protocols, &number)) return ERROR_SHOW_USAGE;
    // (an exception for one connection only: the firewall has one list for all)
    if (v[7] != NULL) { PrintMessage(L"The firewall has no exceptions for a single connection: 'interface' cannot be used.\n"); return ERROR_SUPPRESS_OUTPUT; }
    int mode = Choice(v[3], L"ENABLE\0DISABLE\0", 0), n = Profiles(v[6], p);
    BSTR scope = Scope(v[4], v[5]);
    if (mode < 0 || n < 0 || scope == NULL) { SysFreeString(scope); for (int i = 0; i < n; i++) p[i]->Release(); return ERROR_SHOW_USAGE; }
    for (int i = 0; i < n; i++) {
        INetFwOpenPorts* ports = NULL;
        HRESULT h = p[i]->get_GloballyOpenPorts(&ports);
        for (int bit = 0; bit < 2 && SUCCEEDED(h); bit++) {
            NET_FW_IP_PROTOCOL proto = bit == 0 ? NET_FW_IP_PROTOCOL_TCP : NET_FW_IP_PROTOCOL_UDP;
            INetFwOpenPort* o = NULL; BSTR name = NULL; WCHAR made[32];
            if (!(protocols & (1 << bit))) continue;
            if (v[2] == NULL && SUCCEEDED(ports->Item(number, proto, &o))) { o->get_Name(&name); o->Release(); o = NULL; }
            if (name == NULL) {
                wnsprintfW(made, ARRAYSIZE(made), L"%s %d", bit == 0 ? L"TCP" : L"UDP", number);
                name = SysAllocString(v[2] != NULL ? v[2] : made);
            }
            h = CoCreateInstance(CLSID_NetFwOpenPort, NULL, CLSCTX_INPROC_SERVER, IID_INetFwOpenPort, (void**)&o);
            if (SUCCEEDED(h)) {
                h = o->put_Port(number);
                if (SUCCEEDED(h)) h = o->put_Protocol(proto);
                if (SUCCEEDED(h)) h = o->put_Name(name);
                if (SUCCEEDED(h)) h = o->put_RemoteAddresses(scope);
                if (SUCCEEDED(h)) h = o->put_Enabled(mode == 0 ? VARIANT_TRUE : VARIANT_FALSE);
                if (SUCCEEDED(h)) h = ports->Add(o);
                o->Release();
            }
            SysFreeString(name);
        }
        if (ports != NULL) ports->Release();
        if (FAILED(h)) hr = h;
        p[i]->Release();
    }
    SysFreeString(scope);
    return n == 0 ? ERROR_GEN_FAILURE : Done(hr);
}

static DWORD WINAPI HandleDelPort(LPCWSTR, LPWSTR* argv, DWORD cur, DWORD count, DWORD, LPCVOID, BOOL*)
{
    static const LPCWSTR tags[] = { L"protocol", L"port", L"profile", L"interface" };
    LPCWSTR v[MAX_TAGS]; INetFwProfile* p[2]; HRESULT hr = S_OK; int protocols; LONG number;
    if (!Parse(argv, cur, count, tags, 4, v) || !PortOf(v[0], v[1], &protocols, &number)) return ERROR_SHOW_USAGE;
    int n = Profiles(v[2], p);
    if (n < 0) return ERROR_SHOW_USAGE;
    for (int i = 0; i < n; i++) {
        INetFwOpenPorts* ports;
        HRESULT h = p[i]->get_GloballyOpenPorts(&ports);
        if (SUCCEEDED(h)) {
            if (protocols & 1) h = ports->Remove(number, NET_FW_IP_PROTOCOL_TCP);
            if (SUCCEEDED(h) && (protocols & 2)) h = ports->Remove(number, NET_FW_IP_PROTOCOL_UDP);
            ports->Release();
        }
        if (FAILED(h)) hr = h;
        p[i]->Release();
    }
    return n == 0 ? ERROR_GEN_FAILURE : Done(hr);
}

static DWORD WINAPI HandleSetOpmode(LPCWSTR, LPWSTR* argv, DWORD cur, DWORD count, DWORD, LPCVOID, BOOL*)
{
    static const LPCWSTR tags[] = { L"mode", L"exceptions", L"profile" };
    LPCWSTR v[MAX_TAGS]; INetFwProfile* p[2]; HRESULT hr = S_OK;
    if (!Parse(argv, cur, count, tags, 3, v)) return ERROR_SHOW_USAGE;
    int mode = Choice(v[0], L"ENABLE\0DISABLE\0", -1), exc = Choice(v[1], L"ENABLE\0DISABLE\0", -2), n;
    if (mode < 0 || exc == -1) return ERROR_SHOW_USAGE;
    n = Profiles(v[2], p);
    if (n < 0) return ERROR_SHOW_USAGE;
    for (int i = 0; i < n; i++) {
        HRESULT h = S_OK;
        if (exc >= 0) h = p[i]->put_ExceptionsNotAllowed(exc == 1 ? VARIANT_TRUE : VARIANT_FALSE);
        if (SUCCEEDED(h)) h = p[i]->put_FirewallEnabled(mode == 0 ? VARIANT_TRUE : VARIANT_FALSE);
        if (FAILED(h)) hr = h;
        p[i]->Release();
    }
    return n == 0 ? ERROR_GEN_FAILURE : Done(hr);
}

static DWORD WINAPI HandleSetService(LPCWSTR, LPWSTR* argv, DWORD cur, DWORD count, DWORD, LPCVOID, BOOL*)
{
    static const LPCWSTR tags[] = { L"type", L"mode", L"scope", L"addresses", L"profile" };
    static const NET_FW_SERVICE_TYPE types[] = { NET_FW_SERVICE_FILE_AND_PRINT, NET_FW_SERVICE_NONE, NET_FW_SERVICE_REMOTE_DESKTOP, NET_FW_SERVICE_UPNP };
    LPCWSTR v[MAX_TAGS]; INetFwProfile* p[2]; HRESULT hr = S_OK;
    if (!Parse(argv, cur, count, tags, 5, v)) return ERROR_SHOW_USAGE;
    int type = Choice(v[0], L"FILEANDPRINT\0REMOTEADMIN\0REMOTEDESKTOP\0UPNP\0ALL\0", -1), mode = Choice(v[1], L"ENABLE\0DISABLE\0", 0), n;
    if (type < 0 || mode < 0) return ERROR_SHOW_USAGE;
    // (without a scope each service keeps the one it has: file sharing starts with the local subnet)
    BSTR scope = (v[2] != NULL || v[3] != NULL) ? Scope(v[2], v[3]) : NULL;
    if ((v[2] != NULL || v[3] != NULL) && scope == NULL) return ERROR_SHOW_USAGE;
    n = Profiles(v[4], p);
    if (n < 0) { SysFreeString(scope); return ERROR_SHOW_USAGE; }
    for (int i = 0; i < n; i++) {
        HRESULT h = S_OK;
        for (int t = 0; t < 4 && SUCCEEDED(h); t++) {
            if (type != 4 && type != t) continue;
            if (t == 1) {
                INetFwRemoteAdminSettings* ra;
                h = p[i]->get_RemoteAdminSettings(&ra);
                if (SUCCEEDED(h)) {
                    if (scope != NULL) h = ra->put_RemoteAddresses(scope);
                    if (SUCCEEDED(h)) h = ra->put_Enabled(mode == 0 ? VARIANT_TRUE : VARIANT_FALSE);
                    ra->Release();
                }
            } else {
                INetFwServices* services; INetFwService* s;
                h = p[i]->get_Services(&services);
                if (SUCCEEDED(h)) {
                    h = services->Item(types[t], &s);
                    if (SUCCEEDED(h)) {
                        if (scope != NULL) h = s->put_RemoteAddresses(scope);
                        if (SUCCEEDED(h)) h = s->put_Enabled(mode == 0 ? VARIANT_TRUE : VARIANT_FALSE);
                        s->Release();
                    }
                    services->Release();
                }
            }
        }
        if (FAILED(h)) hr = h;
        p[i]->Release();
    }
    SysFreeString(scope);
    return n == 0 ? ERROR_GEN_FAILURE : Done(hr);
}

typedef HRESULT (STDMETHODCALLTYPE INetFwIcmpSettings::*ICMP_GET)(VARIANT_BOOL*);
typedef HRESULT (STDMETHODCALLTYPE INetFwIcmpSettings::*ICMP_PUT)(VARIANT_BOOL);
static const struct { int type; LPCWSTR text; ICMP_GET get; ICMP_PUT put; } c_Icmp[] = {
    { 3,  L"Allow outbound destination unreachable", &INetFwIcmpSettings::get_AllowOutboundDestinationUnreachable, &INetFwIcmpSettings::put_AllowOutboundDestinationUnreachable },
    { 4,  L"Allow outbound source quench", &INetFwIcmpSettings::get_AllowOutboundSourceQuench, &INetFwIcmpSettings::put_AllowOutboundSourceQuench },
    { 5,  L"Allow redirect", &INetFwIcmpSettings::get_AllowRedirect, &INetFwIcmpSettings::put_AllowRedirect },
    { 8,  L"Allow inbound echo request", &INetFwIcmpSettings::get_AllowInboundEchoRequest, &INetFwIcmpSettings::put_AllowInboundEchoRequest },
    { 9,  L"Allow inbound router request", &INetFwIcmpSettings::get_AllowInboundRouterRequest, &INetFwIcmpSettings::put_AllowInboundRouterRequest },
    { 11, L"Allow outbound time exceeded", &INetFwIcmpSettings::get_AllowOutboundTimeExceeded, &INetFwIcmpSettings::put_AllowOutboundTimeExceeded },
    { 12, L"Allow outbound parameter problem", &INetFwIcmpSettings::get_AllowOutboundParameterProblem, &INetFwIcmpSettings::put_AllowOutboundParameterProblem },
    { 13, L"Allow inbound timestamp request", &INetFwIcmpSettings::get_AllowInboundTimestampRequest, &INetFwIcmpSettings::put_AllowInboundTimestampRequest },
    { 17, L"Allow inbound mask request", &INetFwIcmpSettings::get_AllowInboundMaskRequest, &INetFwIcmpSettings::put_AllowInboundMaskRequest },
};

static DWORD WINAPI HandleSetIcmp(LPCWSTR, LPWSTR* argv, DWORD cur, DWORD count, DWORD, LPCVOID, BOOL*)
{
    static const LPCWSTR tags[] = { L"type", L"mode", L"profile" };
    LPCWSTR v[MAX_TAGS]; INetFwProfile* p[2]; HRESULT hr = S_OK; int type = -1;
    if (!Parse(argv, cur, count, tags, 3, v) || v[0] == NULL) return ERROR_SHOW_USAGE;
    int mode = Choice(v[1], L"ENABLE\0DISABLE\0", 0), n, known = 0;
    if (lstrcmpiW(v[0], L"ALL") != 0) {
        if (!StrToIntExW(v[0], STIF_DEFAULT, &type)) return ERROR_SHOW_USAGE;
        for (int k = 0; k < ARRAYSIZE(c_Icmp); k++) if (c_Icmp[k].type == type) known = 1;
        if (!known) return ERROR_SHOW_USAGE;
    }
    if (mode < 0) return ERROR_SHOW_USAGE;
    n = Profiles(v[2], p);
    if (n < 0) return ERROR_SHOW_USAGE;
    for (int i = 0; i < n; i++) {
        INetFwIcmpSettings* ic;
        HRESULT h = p[i]->get_IcmpSettings(&ic);
        if (SUCCEEDED(h)) {
            for (int k = 0; k < ARRAYSIZE(c_Icmp) && SUCCEEDED(h); k++)
                if (type < 0 || c_Icmp[k].type == type) h = (ic->*c_Icmp[k].put)(mode == 0 ? VARIANT_TRUE : VARIANT_FALSE);
            ic->Release();
        }
        if (FAILED(h)) hr = h;
        p[i]->Release();
    }
    return n == 0 ? ERROR_GEN_FAILURE : Done(hr);
}

static DWORD WINAPI HandleSetNotify(LPCWSTR, LPWSTR* argv, DWORD cur, DWORD count, DWORD, LPCVOID, BOOL*)
{
    static const LPCWSTR tags[] = { L"mode", L"profile" };
    LPCWSTR v[MAX_TAGS]; INetFwProfile* p[2]; HRESULT hr = S_OK;
    if (!Parse(argv, cur, count, tags, 2, v)) return ERROR_SHOW_USAGE;
    int mode = Choice(v[0], L"ENABLE\0DISABLE\0", -1), n;
    if (mode < 0) return ERROR_SHOW_USAGE;
    n = Profiles(v[1], p);
    if (n < 0) return ERROR_SHOW_USAGE;
    for (int i = 0; i < n; i++) {
        HRESULT h = p[i]->put_NotificationsDisabled(mode == 1 ? VARIANT_TRUE : VARIANT_FALSE);
        if (FAILED(h)) hr = h;
        p[i]->Release();
    }
    return n == 0 ? ERROR_GEN_FAILURE : Done(hr);
}

static DWORD WINAPI HandleReset(LPCWSTR, LPWSTR*, DWORD cur, DWORD count, DWORD, LPCVOID, BOOL*)
{
    INetFwMgr* mgr; HRESULT hr;
    if (cur < count) return ERROR_SHOW_USAGE;
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    hr = CoCreateInstance(CLSID_NetFwMgr, NULL, CLSCTX_INPROC_SERVER, IID_INetFwMgr, (void**)&mgr);
    if (SUCCEEDED(hr)) { hr = mgr->RestoreDefaults(); mgr->Release(); }
    return Done(hr);
}

// ---------------------------------------------------------------------------------------------------------
// show.

enum { SHOW_OPMODE = 1, SHOW_APPS = 2, SHOW_PORTS = 4, SHOW_SERVICES = 8, SHOW_ICMP = 16, SHOW_NOTIFY = 32 };

static LPCWSTR ScopeText(BSTR scope)
{
    return scope == NULL || lstrcmpW(scope, L"*") == 0 ? L"*" : scope;
}

static void ShowProfile(INetFwProfile* p, int what)
{
    VARIANT_BOOL b = VARIANT_FALSE; VARIANT v; ULONG n; IUnknown* unk; IEnumVARIANT* e;
    PrintMessage(L"\n%1!s! profile configuration:\n-------------------------------------------------------------------\n", ProfileName(p));
    if (what & SHOW_OPMODE) {
        p->get_FirewallEnabled(&b); PrintMessage(L"Operational mode                  = %1!s!\n", OnOff(b));
        p->get_ExceptionsNotAllowed(&b); PrintMessage(L"Exception mode                    = %1!s!\n", OnOff(b == VARIANT_FALSE ? VARIANT_TRUE : VARIANT_FALSE));
    }
    if (what & SHOW_NOTIFY) {
        p->get_NotificationsDisabled(&b); PrintMessage(L"Notification mode                 = %1!s!\n", OnOff(b == VARIANT_FALSE ? VARIANT_TRUE : VARIANT_FALSE));
    }
    if (what & SHOW_SERVICES) {
        INetFwServices* services; INetFwRemoteAdminSettings* ra;
        PrintMessage(L"\nService configuration:\nMode     Scope            Name\n-------------------------------------------------------------------\n");
        if (SUCCEEDED(p->get_Services(&services))) {
            for (int t = NET_FW_SERVICE_FILE_AND_PRINT; t < NET_FW_SERVICE_NONE; t++) {
                INetFwService* s; BSTR name = NULL, scope = NULL;
                if (FAILED(services->Item((NET_FW_SERVICE_TYPE)t, &s))) continue;
                s->get_Enabled(&b); s->get_Name(&name); s->get_RemoteAddresses(&scope);
                PrintMessage(L"%1!-8s! %2!-16s! %3!s!\n", OnOff(b), ScopeText(scope), name ? name : L"");
                SysFreeString(name); SysFreeString(scope); s->Release();
            }
            services->Release();
        }
        if (SUCCEEDED(p->get_RemoteAdminSettings(&ra))) {
            BSTR scope = NULL;
            ra->get_Enabled(&b); ra->get_RemoteAddresses(&scope);
            PrintMessage(L"%1!-8s! %2!-16s! %3!s!\n", OnOff(b), ScopeText(scope), L"Remote Administration");
            SysFreeString(scope); ra->Release();
        }
    }
    if (what & SHOW_APPS) {
        INetFwAuthorizedApplications* apps;
        PrintMessage(L"\nAllowed programs configuration:\nMode     Scope            Name / Program\n-------------------------------------------------------------------\n");
        if (SUCCEEDED(p->get_AuthorizedApplications(&apps))) {
            if (SUCCEEDED(apps->get__NewEnum(&unk))) {
                if (SUCCEEDED(unk->QueryInterface(IID_IEnumVARIANT, (void**)&e))) {
                    VariantInit(&v);
                    while (e->Next(1, &v, &n) == S_OK) {
                        INetFwAuthorizedApplication* a;
                        if (V_VT(&v) == VT_DISPATCH && SUCCEEDED(V_DISPATCH(&v)->QueryInterface(IID_INetFwAuthorizedApplication, (void**)&a))) {
                            BSTR name = NULL, path = NULL, scope = NULL;
                            a->get_Enabled(&b); a->get_Name(&name); a->get_ProcessImageFileName(&path); a->get_RemoteAddresses(&scope);
                            PrintMessage(L"%1!-8s! %2!-16s! %3!s! / %4!s!\n", OnOff(b), ScopeText(scope), name ? name : L"", path ? path : L"");
                            SysFreeString(name); SysFreeString(path); SysFreeString(scope); a->Release();
                        }
                        VariantClear(&v);
                    }
                    e->Release();
                }
                unk->Release();
            }
            apps->Release();
        }
    }
    if (what & SHOW_PORTS) {
        INetFwOpenPorts* ports;
        PrintMessage(L"\nPort configuration:\nPort   Protocol  Mode     Scope            Name\n-------------------------------------------------------------------\n");
        if (SUCCEEDED(p->get_GloballyOpenPorts(&ports))) {
            if (SUCCEEDED(ports->get__NewEnum(&unk))) {
                if (SUCCEEDED(unk->QueryInterface(IID_IEnumVARIANT, (void**)&e))) {
                    VariantInit(&v);
                    while (e->Next(1, &v, &n) == S_OK) {
                        INetFwOpenPort* o;
                        if (V_VT(&v) == VT_DISPATCH && SUCCEEDED(V_DISPATCH(&v)->QueryInterface(IID_INetFwOpenPort, (void**)&o))) {
                            BSTR name = NULL, scope = NULL; LONG number = 0; NET_FW_IP_PROTOCOL proto = NET_FW_IP_PROTOCOL_TCP;
                            o->get_Enabled(&b); o->get_Name(&name); o->get_RemoteAddresses(&scope); o->get_Port(&number); o->get_Protocol(&proto);
                            PrintMessage(L"%1!-6d! %2!-9s! %3!-8s! %4!-16s! %5!s!\n", number, proto == NET_FW_IP_PROTOCOL_UDP ? L"UDP" : L"TCP", OnOff(b), ScopeText(scope), name ? name : L"");
                            SysFreeString(name); SysFreeString(scope); o->Release();
                        }
                        VariantClear(&v);
                    }
                    e->Release();
                }
                unk->Release();
            }
            ports->Release();
        }
    }
    if (what & SHOW_ICMP) {
        INetFwIcmpSettings* ic;
        PrintMessage(L"\nICMP configuration:\nMode     Type  Description\n-------------------------------------------------------------------\n");
        if (SUCCEEDED(p->get_IcmpSettings(&ic))) {
            for (int k = 0; k < ARRAYSIZE(c_Icmp); k++) {
                b = VARIANT_FALSE; (ic->*c_Icmp[k].get)(&b);
                PrintMessage(L"%1!-8s! %2!-5d! %3!s!\n", OnOff(b), c_Icmp[k].type, c_Icmp[k].text);
            }
            ic->Release();
        }
    }
    PrintMessage(L"\n");
}

static DWORD Show(LPWSTR* argv, DWORD cur, DWORD count, int what, LPCWSTR defProfile)
{
    static const LPCWSTR tags[] = { L"profile" };
    LPCWSTR v[MAX_TAGS]; INetFwProfile* p[2];
    if (!Parse(argv, cur, count, tags, 1, v)) return ERROR_SHOW_USAGE;
    int n = Profiles(v[0] != NULL ? v[0] : defProfile, p);
    if (n < 0) return ERROR_SHOW_USAGE;
    if (n == 0) return ERROR_GEN_FAILURE;
    for (int i = 0; i < n; i++) { ShowProfile(p[i], what); p[i]->Release(); }
    return NO_ERROR;
}

#define SHOW_HANDLER(Name, what, def) \
    static DWORD WINAPI Name(LPCWSTR, LPWSTR* argv, DWORD cur, DWORD count, DWORD, LPCVOID, BOOL*) { return Show(argv, cur, count, what, def); }
SHOW_HANDLER(HandleShowOpmode, SHOW_OPMODE, L"ALL")
SHOW_HANDLER(HandleShowApps, SHOW_APPS, L"ALL")
SHOW_HANDLER(HandleShowPorts, SHOW_PORTS, L"ALL")
SHOW_HANDLER(HandleShowServices, SHOW_SERVICES, L"ALL")
SHOW_HANDLER(HandleShowIcmp, SHOW_ICMP, L"ALL")
SHOW_HANDLER(HandleShowNotify, SHOW_NOTIFY, L"ALL")
SHOW_HANDLER(HandleShowConfig, 63, L"ALL")
SHOW_HANDLER(HandleShowState, SHOW_OPMODE | SHOW_NOTIFY | SHOW_PORTS, L"CURRENT")

static DWORD WINAPI HandleShowCurrentProfile(LPCWSTR, LPWSTR*, DWORD cur, DWORD count, DWORD, LPCVOID, BOOL*)
{
    INetFwProfile* p[2];
    if (cur < count) return ERROR_SHOW_USAGE;
    if (Profiles(NULL, p) != 1) return ERROR_GEN_FAILURE;
    PrintMessage(L"\n%1!s! profile is the current profile.\n\n", ProfileName(p[0]));
    p[0]->Release();
    return NO_ERROR;
}

// ---------------------------------------------------------------------------------------------------------
// The tables of netsh.

static CMD_ENTRY g_AddCmds[] = {
    { L"allowedprogram", HandleSetApp, HLP_ADD_APP, HLP_ADD_APP_EX, CMD_FLAG_LOCAL, NULL },
    { L"portopening", HandleSetPort, HLP_ADD_PORT, HLP_ADD_PORT_EX, CMD_FLAG_LOCAL, NULL },
};
static CMD_ENTRY g_DeleteCmds[] = {
    { L"allowedprogram", HandleDelApp, HLP_DEL_APP, HLP_DEL_APP_EX, CMD_FLAG_LOCAL, NULL },
    { L"portopening", HandleDelPort, HLP_DEL_PORT, HLP_DEL_PORT_EX, CMD_FLAG_LOCAL, NULL },
};
static CMD_ENTRY g_SetCmds[] = {
    { L"allowedprogram", HandleSetApp, HLP_SET_APP, HLP_ADD_APP_EX, CMD_FLAG_LOCAL, NULL },
    { L"icmpsetting", HandleSetIcmp, HLP_SET_ICMP, HLP_SET_ICMP_EX, CMD_FLAG_LOCAL, NULL },
    { L"notifications", HandleSetNotify, HLP_SET_NOTIFY, HLP_SET_NOTIFY_EX, CMD_FLAG_LOCAL, NULL },
    { L"opmode", HandleSetOpmode, HLP_SET_OPMODE, HLP_SET_OPMODE_EX, CMD_FLAG_LOCAL, NULL },
    { L"portopening", HandleSetPort, HLP_SET_PORT, HLP_ADD_PORT_EX, CMD_FLAG_LOCAL, NULL },
    { L"service", HandleSetService, HLP_SET_SERVICE, HLP_SET_SERVICE_EX, CMD_FLAG_LOCAL, NULL },
};
static CMD_ENTRY g_ShowCmds[] = {
    { L"allowedprogram", HandleShowApps, HLP_SHOW_ONE, HLP_SHOW_ONE_EX, CMD_FLAG_LOCAL, NULL },
    { L"config", HandleShowConfig, HLP_SHOW_ONE, HLP_SHOW_ONE_EX, CMD_FLAG_LOCAL, NULL },
    { L"currentprofile", HandleShowCurrentProfile, HLP_SHOW_ONE, HLP_SHOW_ONE_EX, CMD_FLAG_LOCAL, NULL },
    { L"icmpsetting", HandleShowIcmp, HLP_SHOW_ONE, HLP_SHOW_ONE_EX, CMD_FLAG_LOCAL, NULL },
    { L"notifications", HandleShowNotify, HLP_SHOW_ONE, HLP_SHOW_ONE_EX, CMD_FLAG_LOCAL, NULL },
    { L"opmode", HandleShowOpmode, HLP_SHOW_ONE, HLP_SHOW_ONE_EX, CMD_FLAG_LOCAL, NULL },
    { L"portopening", HandleShowPorts, HLP_SHOW_ONE, HLP_SHOW_ONE_EX, CMD_FLAG_LOCAL, NULL },
    { L"service", HandleShowServices, HLP_SHOW_ONE, HLP_SHOW_ONE_EX, CMD_FLAG_LOCAL, NULL },
    { L"state", HandleShowState, HLP_SHOW_ONE, HLP_SHOW_ONE_EX, CMD_FLAG_LOCAL, NULL },
};
static CMD_GROUP_ENTRY g_Groups[] = {
    { L"add", HLP_ADD, ARRAYSIZE(g_AddCmds), 0, g_AddCmds, NULL },
    { L"delete", HLP_DELETE, ARRAYSIZE(g_DeleteCmds), 0, g_DeleteCmds, NULL },
    { L"set", HLP_SET, ARRAYSIZE(g_SetCmds), 0, g_SetCmds, NULL },
    { L"show", HLP_SHOW, ARRAYSIZE(g_ShowCmds), 0, g_ShowCmds, NULL },
};
static CMD_ENTRY g_TopCmds[] = {
    { L"reset", HandleReset, HLP_RESET, HLP_RESET_EX, CMD_FLAG_LOCAL, NULL },
};

static DWORD WINAPI StartHelper(CONST GUID* parent, DWORD version)
{
    NS_CONTEXT_ATTRIBUTES attr;
    UNREFERENCED_PARAMETER(parent); UNREFERENCED_PARAMETER(version);
    ZeroMemory(&attr, sizeof(attr));
    attr.dwVersion = 1;
    attr.pwszContext = L"firewall";
    attr.guidHelper = g_FwcfgGuid;
    attr.dwFlags = CMD_FLAG_LOCAL;
    attr.ulNumTopCmds = ARRAYSIZE(g_TopCmds);
    attr.pTopCmds = (CMD_ENTRY (*)[])&g_TopCmds;
    attr.ulNumGroups = ARRAYSIZE(g_Groups);
    attr.pCmdGroups = (CMD_GROUP_ENTRY (*)[])&g_Groups;
    return RegisterContext(&attr);
}

extern "C" DWORD WINAPI InitHelperDll(DWORD netshVersion, PVOID reserved)
{
    NS_HELPER_ATTRIBUTES attr;
    UNREFERENCED_PARAMETER(netshVersion); UNREFERENCED_PARAMETER(reserved);
    // (netsh has COM on its thread or not, by what was loaded before: once more does no harm)
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    ZeroMemory(&attr, sizeof(attr));
    attr.dwVersion = 1;
    attr.guidHelper = g_FwcfgGuid;
    attr.pfnStart = StartHelper;
    return RegisterHelper(&g_NetshGuid, &attr);
}

extern "C" BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID reserved)
{
    UNREFERENCED_PARAMETER(reserved);
    if (reason == DLL_PROCESS_ATTACH) { g_hModule = hinst; DisableThreadLibraryCalls(hinst); }
    return TRUE;
}
