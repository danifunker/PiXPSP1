// firewall.cpp: the control panel of the PiXP Firewall (firewall.cpl) and the dialog that shows a program the
// firewall has blocked. PiXP: written for the port; it is not Microsoft's panel, and says so on its first page.
//
// Everything goes through the firewall's programming interface (INetFwMgr, hnetcfg.dll): the panel keeps no
// setting itself. The three pages work on a copy that is written when OK or Apply is pressed. The firewall
// service starts the dialog for a blocked program as the user who runs that program:
//     rundll32 firewall.cpl,FwBlockedProgram PATH

#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <cpl.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <prsht.h>
#include <netfw.h>
#include "resource.h"

#ifndef ARRAYSIZE
#define ARRAYSIZE(a) (sizeof(a) / sizeof((a)[0]))
#endif

static HINSTANCE g_hInst;

// ---------------------------------------------------------------------------------------------------------

static HRESULT GetMgr(INetFwMgr** mgr)
{
    return CoCreateInstance(CLSID_NetFwMgr, NULL, CLSCTX_INPROC_SERVER, IID_INetFwMgr, (void**)mgr);
}

static HRESULT GetProfile(INetFwProfile** profile)
{
    INetFwMgr* mgr; INetFwPolicy* policy = NULL;
    HRESULT hr = GetMgr(&mgr);
    if (FAILED(hr)) return hr;
    hr = mgr->get_LocalPolicy(&policy);
    if (SUCCEEDED(hr)) { hr = policy->get_CurrentProfile(profile); policy->Release(); }
    mgr->Release();
    return hr;
}

static BOOL IsAdmin()
{
    SID_IDENTIFIER_AUTHORITY nt = SECURITY_NT_AUTHORITY; PSID admins; BOOL member = FALSE;
    if (!AllocateAndInitializeSid(&nt, 2, SECURITY_BUILTIN_DOMAIN_RID, DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0, &admins)) return FALSE;
    if (!CheckTokenMembership(NULL, admins, &member)) member = FALSE;
    FreeSid(admins);
    return member;
}

static void Message(HWND hwnd, UINT id, UINT flags)
{
    WCHAR text[512], title[64];
    LoadStringW(g_hInst, id, text, ARRAYSIZE(text));
    LoadStringW(g_hInst, IDS_NAME, title, ARRAYSIZE(title));
    MessageBoxW(hwnd, text, title, flags);
}

// The description and the company of a program, of its version resource.
static void FileStrings(LPCWSTR path, LPWSTR name, int cchName, LPWSTR company, int cchCompany)
{
    DWORD handle, size = GetFileVersionInfoSizeW((LPWSTR)path, &handle);
    name[0] = 0; if (company) company[0] = 0;
    if (size != 0) {
        void* data = LocalAlloc(LPTR, size);
        if (data != NULL && GetFileVersionInfoW((LPWSTR)path, 0, size, data)) {
            struct { WORD lang, cp; } *tr; UINT n; WCHAR q[80]; LPWSTR v;
            if (VerQueryValueW(data, L"\\VarFileInfo\\Translation", (void**)&tr, &n) && n >= 4) {
                wnsprintfW(q, ARRAYSIZE(q), L"\\StringFileInfo\\%04x%04x\\FileDescription", tr->lang, tr->cp);
                if (VerQueryValueW(data, q, (void**)&v, &n) && n > 1) lstrcpynW(name, v, cchName);
                if (company) {
                    wnsprintfW(q, ARRAYSIZE(q), L"\\StringFileInfo\\%04x%04x\\CompanyName", tr->lang, tr->cp);
                    if (VerQueryValueW(data, q, (void**)&v, &n) && n > 1) lstrcpynW(company, v, cchCompany);
                }
            }
        }
        if (data != NULL) LocalFree(data);
    }
    if (name[0] == 0) { lstrcpynW(name, PathFindFileNameW(path), cchName); PathRemoveExtensionW(name); }
}

// ---------------------------------------------------------------------------------------------------------
// The copy the pages work on.

enum { KIND_SERVICE, KIND_APP, KIND_PORT };

struct ITEM
{
    int kind;
    NET_FW_SERVICE_TYPE service;
    WCHAR path[MAX_PATH];
    LONG port;
    NET_FW_IP_PROTOCOL protocol;
    WCHAR name[128];
    WCHAR scope[512];       // as RemoteAddresses has it: "*", "LocalSubnet", or a list
    BOOL enabled;
    BOOL existed;           // is in the policy (under origPath, or origPort and origProtocol)
    BOOL deleted;
    WCHAR origPath[MAX_PATH]; LONG origPort; NET_FW_IP_PROTOCOL origProtocol;
};

struct STATE
{
    BOOL admin;
    BOOL on, noExceptions, notify;
    BOOL icmp[9];
    ITEM* items; int count;
    BOOL loaded;
};

static STATE g_State;

static ITEM* AddItem()
{
    ITEM* p = (ITEM*)(g_State.items ? LocalReAlloc(g_State.items, (g_State.count + 1) * sizeof(ITEM), LMEM_MOVEABLE | LMEM_ZEROINIT)
                                    : LocalAlloc(LPTR, sizeof(ITEM)));
    if (p == NULL) return NULL;
    g_State.items = p;
    ZeroMemory(&p[g_State.count], sizeof(ITEM));
    lstrcpyW(p[g_State.count].scope, L"*");
    p[g_State.count].enabled = TRUE; p[g_State.count].protocol = NET_FW_IP_PROTOCOL_TCP;
    return &p[g_State.count++];
}

static void CopyBstr(LPWSTR to, int cch, BSTR from) { lstrcpynW(to, from ? from : L"", cch); SysFreeString(from); }

typedef HRESULT (STDMETHODCALLTYPE INetFwIcmpSettings::*ICMP_GET)(VARIANT_BOOL*);
typedef HRESULT (STDMETHODCALLTYPE INetFwIcmpSettings::*ICMP_PUT)(VARIANT_BOOL);
static const struct { ICMP_GET get; ICMP_PUT put; } c_Icmp[9] = {
    { &INetFwIcmpSettings::get_AllowInboundEchoRequest, &INetFwIcmpSettings::put_AllowInboundEchoRequest },
    { &INetFwIcmpSettings::get_AllowInboundTimestampRequest, &INetFwIcmpSettings::put_AllowInboundTimestampRequest },
    { &INetFwIcmpSettings::get_AllowInboundMaskRequest, &INetFwIcmpSettings::put_AllowInboundMaskRequest },
    { &INetFwIcmpSettings::get_AllowInboundRouterRequest, &INetFwIcmpSettings::put_AllowInboundRouterRequest },
    { &INetFwIcmpSettings::get_AllowOutboundDestinationUnreachable, &INetFwIcmpSettings::put_AllowOutboundDestinationUnreachable },
    { &INetFwIcmpSettings::get_AllowOutboundSourceQuench, &INetFwIcmpSettings::put_AllowOutboundSourceQuench },
    { &INetFwIcmpSettings::get_AllowOutboundParameterProblem, &INetFwIcmpSettings::put_AllowOutboundParameterProblem },
    { &INetFwIcmpSettings::get_AllowOutboundTimeExceeded, &INetFwIcmpSettings::put_AllowOutboundTimeExceeded },
    { &INetFwIcmpSettings::get_AllowRedirect, &INetFwIcmpSettings::put_AllowRedirect },
};

// The policy read into the copy.
static HRESULT LoadState()
{
    INetFwProfile* p; VARIANT_BOOL b; VARIANT v; ULONG n; IUnknown* unk; IEnumVARIANT* e;
    HRESULT hr = GetProfile(&p);
    if (g_State.items) { LocalFree(g_State.items); g_State.items = NULL; }
    g_State.count = 0; g_State.on = TRUE; g_State.noExceptions = FALSE; g_State.notify = TRUE;
    ZeroMemory(g_State.icmp, sizeof(g_State.icmp));
    g_State.loaded = TRUE;
    if (FAILED(hr)) return hr;

    if (SUCCEEDED(p->get_FirewallEnabled(&b))) g_State.on = b != VARIANT_FALSE;
    if (SUCCEEDED(p->get_ExceptionsNotAllowed(&b))) g_State.noExceptions = b != VARIANT_FALSE;
    if (SUCCEEDED(p->get_NotificationsDisabled(&b))) g_State.notify = b == VARIANT_FALSE;

    INetFwIcmpSettings* ic;
    if (SUCCEEDED(p->get_IcmpSettings(&ic))) {
        for (int i = 0; i < 9; i++) if (SUCCEEDED((ic->*c_Icmp[i].get)(&b))) g_State.icmp[i] = b != VARIANT_FALSE;
        ic->Release();
    }

    INetFwServices* services;
    if (SUCCEEDED(p->get_Services(&services))) {
        for (int t = NET_FW_SERVICE_FILE_AND_PRINT; t < NET_FW_SERVICE_NONE; t++) {
            INetFwService* s; BSTR str;
            if (FAILED(services->Item((NET_FW_SERVICE_TYPE)t, &s))) continue;
            ITEM* it = AddItem();
            if (it != NULL) {
                it->kind = KIND_SERVICE; it->service = (NET_FW_SERVICE_TYPE)t; it->existed = TRUE;
                if (SUCCEEDED(s->get_Name(&str))) CopyBstr(it->name, ARRAYSIZE(it->name), str);
                if (SUCCEEDED(s->get_RemoteAddresses(&str))) CopyBstr(it->scope, ARRAYSIZE(it->scope), str);
                if (SUCCEEDED(s->get_Enabled(&b))) it->enabled = b != VARIANT_FALSE;
            }
            s->Release();
        }
        services->Release();
    }

    INetFwAuthorizedApplications* apps;
    if (SUCCEEDED(p->get_AuthorizedApplications(&apps))) {
        if (SUCCEEDED(apps->get__NewEnum(&unk))) {
            if (SUCCEEDED(unk->QueryInterface(IID_IEnumVARIANT, (void**)&e))) {
                VariantInit(&v);
                while (e->Next(1, &v, &n) == S_OK) {
                    INetFwAuthorizedApplication* a; BSTR str;
                    if (V_VT(&v) == VT_DISPATCH && SUCCEEDED(V_DISPATCH(&v)->QueryInterface(IID_INetFwAuthorizedApplication, (void**)&a))) {
                        ITEM* it = AddItem();
                        if (it != NULL) {
                            it->kind = KIND_APP; it->existed = TRUE;
                            if (SUCCEEDED(a->get_ProcessImageFileName(&str))) CopyBstr(it->path, MAX_PATH, str);
                            lstrcpyW(it->origPath, it->path);
                            if (SUCCEEDED(a->get_Name(&str))) CopyBstr(it->name, ARRAYSIZE(it->name), str);
                            if (SUCCEEDED(a->get_RemoteAddresses(&str))) CopyBstr(it->scope, ARRAYSIZE(it->scope), str);
                            if (SUCCEEDED(a->get_Enabled(&b))) it->enabled = b != VARIANT_FALSE;
                        }
                        a->Release();
                    }
                    VariantClear(&v);
                }
                e->Release();
            }
            unk->Release();
        }
        apps->Release();
    }

    INetFwOpenPorts* ports;
    if (SUCCEEDED(p->get_GloballyOpenPorts(&ports))) {
        if (SUCCEEDED(ports->get__NewEnum(&unk))) {
            if (SUCCEEDED(unk->QueryInterface(IID_IEnumVARIANT, (void**)&e))) {
                VariantInit(&v);
                while (e->Next(1, &v, &n) == S_OK) {
                    INetFwOpenPort* o; BSTR str;
                    if (V_VT(&v) == VT_DISPATCH && SUCCEEDED(V_DISPATCH(&v)->QueryInterface(IID_INetFwOpenPort, (void**)&o))) {
                        // (the ports of the three services are shown as the services)
                        if (SUCCEEDED(o->get_BuiltIn(&b)) && b == VARIANT_FALSE) {
                            ITEM* it = AddItem();
                            if (it != NULL) {
                                it->kind = KIND_PORT; it->existed = TRUE;
                                o->get_Port(&it->port); o->get_Protocol(&it->protocol);
                                it->origPort = it->port; it->origProtocol = it->protocol;
                                if (SUCCEEDED(o->get_Name(&str))) CopyBstr(it->name, ARRAYSIZE(it->name), str);
                                if (SUCCEEDED(o->get_RemoteAddresses(&str))) CopyBstr(it->scope, ARRAYSIZE(it->scope), str);
                                if (SUCCEEDED(o->get_Enabled(&b))) it->enabled = b != VARIANT_FALSE;
                            }
                        }
                        o->Release();
                    }
                    VariantClear(&v);
                }
                e->Release();
            }
            unk->Release();
        }
        ports->Release();
    }
    p->Release();
    return S_OK;
}

// The copy written to the policy.
static HRESULT SaveState()
{
    INetFwProfile* p; INetFwServices* services = NULL; INetFwAuthorizedApplications* apps = NULL; INetFwOpenPorts* ports = NULL;
    HRESULT hr = GetProfile(&p), h;
    if (FAILED(hr)) return hr;
    p->get_Services(&services); p->get_AuthorizedApplications(&apps); p->get_GloballyOpenPorts(&ports);

    for (int i = 0; i < g_State.count && services && apps && ports; i++) {
        ITEM* it = &g_State.items[i];
        BSTR scope = SysAllocString(it->scope), name = SysAllocString(it->name), path = SysAllocString(it->path);
        h = S_OK;
        if (it->kind == KIND_SERVICE) {
            INetFwService* s;
            h = services->Item(it->service, &s);
            if (SUCCEEDED(h)) {
                // (the scope first: it is written to the ports of the service together with "on")
                VARIANT_BOOL was = VARIANT_FALSE; BSTR old = NULL;
                s->get_Enabled(&was); s->get_RemoteAddresses(&old);
                if ((was != VARIANT_FALSE) != (it->enabled != FALSE) || old == NULL || lstrcmpiW(old, it->scope) != 0) {
                    if (it->enabled || was != VARIANT_FALSE) { h = s->put_RemoteAddresses(scope); if (SUCCEEDED(h)) h = s->put_Enabled(it->enabled ? VARIANT_TRUE : VARIANT_FALSE); }
                }
                SysFreeString(old);
                s->Release();
            }
        } else if (it->kind == KIND_APP) {
            BSTR orig = SysAllocString(it->origPath);
            if (it->existed && (it->deleted || lstrcmpiW(it->origPath, it->path) != 0)) h = apps->Remove(orig);
            SysFreeString(orig);
            if (!it->deleted) {
                INetFwAuthorizedApplication* a;
                h = CoCreateInstance(CLSID_NetFwAuthorizedApplication, NULL, CLSCTX_INPROC_SERVER, IID_INetFwAuthorizedApplication, (void**)&a);
                if (SUCCEEDED(h)) {
                    h = a->put_ProcessImageFileName(path);
                    if (SUCCEEDED(h)) h = a->put_Name(name);
                    if (SUCCEEDED(h)) h = a->put_RemoteAddresses(scope);
                    if (SUCCEEDED(h)) h = a->put_Enabled(it->enabled ? VARIANT_TRUE : VARIANT_FALSE);
                    if (SUCCEEDED(h)) h = apps->Add(a);
                    a->Release();
                }
            }
        } else {
            if (it->existed && (it->deleted || it->origPort != it->port || it->origProtocol != it->protocol)) h = ports->Remove(it->origPort, it->origProtocol);
            if (!it->deleted) {
                INetFwOpenPort* o;
                h = CoCreateInstance(CLSID_NetFwOpenPort, NULL, CLSCTX_INPROC_SERVER, IID_INetFwOpenPort, (void**)&o);
                if (SUCCEEDED(h)) {
                    h = o->put_Port(it->port);
                    if (SUCCEEDED(h)) h = o->put_Protocol(it->protocol);
                    if (SUCCEEDED(h)) h = o->put_Name(name);
                    if (SUCCEEDED(h)) h = o->put_RemoteAddresses(scope);
                    if (SUCCEEDED(h)) h = o->put_Enabled(it->enabled ? VARIANT_TRUE : VARIANT_FALSE);
                    if (SUCCEEDED(h)) h = ports->Add(o);
                    o->Release();
                }
            }
        }
        SysFreeString(scope); SysFreeString(name); SysFreeString(path);
        if (FAILED(h)) hr = h;
    }
    if (services) services->Release();
    if (apps) apps->Release();
    if (ports) ports->Release();

    INetFwIcmpSettings* ic;
    if (SUCCEEDED(p->get_IcmpSettings(&ic))) {
        for (int i = 0; i < 9; i++) {
            VARIANT_BOOL was = VARIANT_FALSE;
            (ic->*c_Icmp[i].get)(&was);
            if ((was != VARIANT_FALSE) != (g_State.icmp[i] != FALSE)) { h = (ic->*c_Icmp[i].put)(g_State.icmp[i] ? VARIANT_TRUE : VARIANT_FALSE); if (FAILED(h)) hr = h; }
        }
        ic->Release();
    }

    // (the switch last: the exceptions are in place when the firewall comes on)
    VARIANT_BOOL was;
    if (SUCCEEDED(p->get_NotificationsDisabled(&was)) && (was == VARIANT_FALSE) != (g_State.notify != FALSE)) { h = p->put_NotificationsDisabled(g_State.notify ? VARIANT_FALSE : VARIANT_TRUE); if (FAILED(h)) hr = h; }
    if (SUCCEEDED(p->get_ExceptionsNotAllowed(&was)) && (was != VARIANT_FALSE) != (g_State.noExceptions != FALSE)) { h = p->put_ExceptionsNotAllowed(g_State.noExceptions ? VARIANT_TRUE : VARIANT_FALSE); if (FAILED(h)) hr = h; }
    if (SUCCEEDED(p->get_FirewallEnabled(&was)) && (was != VARIANT_FALSE) != (g_State.on != FALSE)) { h = p->put_FirewallEnabled(g_State.on ? VARIANT_TRUE : VARIANT_FALSE); if (FAILED(h)) hr = h; }
    p->Release();
    return hr;
}

// ---------------------------------------------------------------------------------------------------------
// The dialogs of one exception.

static BOOL ScopeValid(LPCWSTR scope)
{
    INetFwOpenPort* o; BOOL ok = FALSE;
    if (SUCCEEDED(CoCreateInstance(CLSID_NetFwOpenPort, NULL, CLSCTX_INPROC_SERVER, IID_INetFwOpenPort, (void**)&o))) {
        BSTR s = SysAllocString(scope);
        ok = SUCCEEDED(o->put_RemoteAddresses(s));
        SysFreeString(s); o->Release();
    }
    return ok;
}

static INT_PTR CALLBACK ScopeDlgProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    LPWSTR scope = (LPWSTR)GetWindowLongPtrW(hwnd, DWLP_USER);
    switch (msg) {
    case WM_INITDIALOG:
        scope = (LPWSTR)lp; SetWindowLongPtrW(hwnd, DWLP_USER, lp);
        SendDlgItemMessageW(hwnd, IDC_SCOPE_LIST, EM_LIMITTEXT, 500, 0);
        if (lstrcmpW(scope, L"*") == 0) CheckRadioButton(hwnd, IDC_SCOPE_ANY, IDC_SCOPE_CUSTOM, IDC_SCOPE_ANY);
        else if (lstrcmpiW(scope, L"LocalSubnet") == 0) CheckRadioButton(hwnd, IDC_SCOPE_ANY, IDC_SCOPE_CUSTOM, IDC_SCOPE_SUBNET);
        else { CheckRadioButton(hwnd, IDC_SCOPE_ANY, IDC_SCOPE_CUSTOM, IDC_SCOPE_CUSTOM); SetDlgItemTextW(hwnd, IDC_SCOPE_LIST, scope); }
        EnableWindow(GetDlgItem(hwnd, IDC_SCOPE_LIST), IsDlgButtonChecked(hwnd, IDC_SCOPE_CUSTOM));
        return TRUE;
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_SCOPE_ANY: case IDC_SCOPE_SUBNET: case IDC_SCOPE_CUSTOM:
            EnableWindow(GetDlgItem(hwnd, IDC_SCOPE_LIST), IsDlgButtonChecked(hwnd, IDC_SCOPE_CUSTOM));
            return TRUE;
        case IDOK: {
            WCHAR text[512];
            if (IsDlgButtonChecked(hwnd, IDC_SCOPE_ANY)) lstrcpyW(text, L"*");
            else if (IsDlgButtonChecked(hwnd, IDC_SCOPE_SUBNET)) lstrcpyW(text, L"LocalSubnet");
            else {
                GetDlgItemTextW(hwnd, IDC_SCOPE_LIST, text, ARRAYSIZE(text));
                StrTrimW(text, L" ");
                if (text[0] == 0 || !ScopeValid(text)) { Message(hwnd, IDS_BADSCOPE, MB_OK | MB_ICONEXCLAMATION); SetFocus(GetDlgItem(hwnd, IDC_SCOPE_LIST)); return TRUE; }
            }
            lstrcpyW(scope, text);
            EndDialog(hwnd, IDOK);
            return TRUE; }
        case IDCANCEL: EndDialog(hwnd, IDCANCEL); return TRUE;
        }
        break;
    }
    return FALSE;
}

// The dialog of a program or of a port; of a service only its scope is asked.
static INT_PTR CALLBACK ItemDlgProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    ITEM* it = (ITEM*)GetWindowLongPtrW(hwnd, DWLP_USER);
    switch (msg) {
    case WM_INITDIALOG:
        it = (ITEM*)lp; SetWindowLongPtrW(hwnd, DWLP_USER, lp);
        SendDlgItemMessageW(hwnd, IDC_NAME, EM_LIMITTEXT, ARRAYSIZE(it->name) - 1, 0);
        SetDlgItemTextW(hwnd, IDC_NAME, it->name);
        if (it->kind == KIND_APP) { SendDlgItemMessageW(hwnd, IDC_PATH, EM_LIMITTEXT, MAX_PATH - 1, 0); SetDlgItemTextW(hwnd, IDC_PATH, it->path); }
        else {
            SendDlgItemMessageW(hwnd, IDC_PORT, EM_LIMITTEXT, 5, 0);
            if (it->port != 0) SetDlgItemInt(hwnd, IDC_PORT, it->port, FALSE);
            CheckRadioButton(hwnd, IDC_TCP, IDC_UDP, it->protocol == NET_FW_IP_PROTOCOL_UDP ? IDC_UDP : IDC_TCP);
        }
        return TRUE;
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_BROWSE: {
            OPENFILENAMEW ofn; WCHAR file[MAX_PATH], filter[128], name[128];
            file[0] = 0; ZeroMemory(&ofn, sizeof(ofn));
            LoadStringW(g_hInst, IDS_FILTER, filter, ARRAYSIZE(filter));
            for (LPWSTR c = filter; *c; c++) if (*c == L'|') *c = 0;
            ofn.lStructSize = sizeof(ofn); ofn.hwndOwner = hwnd; ofn.lpstrFilter = filter; ofn.lpstrFile = file; ofn.nMaxFile = MAX_PATH;
            ofn.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
            if (GetOpenFileNameW(&ofn)) {
                SetDlgItemTextW(hwnd, IDC_PATH, file);
                if (GetWindowTextLengthW(GetDlgItem(hwnd, IDC_NAME)) == 0) { FileStrings(file, name, ARRAYSIZE(name), NULL, 0); SetDlgItemTextW(hwnd, IDC_NAME, name); }
            }
            return TRUE; }
        case IDC_SCOPE:
            DialogBoxParamW(g_hInst, MAKEINTRESOURCEW(IDD_SCOPE), hwnd, ScopeDlgProc, (LPARAM)it->scope);
            return TRUE;
        case IDOK: {
            WCHAR name[128], path[MAX_PATH]; BOOL ok; UINT port;
            GetDlgItemTextW(hwnd, IDC_NAME, name, ARRAYSIZE(name)); StrTrimW(name, L" ");
            if (it->kind == KIND_APP) {
                GetDlgItemTextW(hwnd, IDC_PATH, path, MAX_PATH); StrTrimW(path, L" \"");
                if (path[0] == 0 || PathIsRelativeW(path)) { Message(hwnd, IDS_BADPATH, MB_OK | MB_ICONEXCLAMATION); SetFocus(GetDlgItem(hwnd, IDC_PATH)); return TRUE; }
                if (name[0] == 0) FileStrings(path, name, ARRAYSIZE(name), NULL, 0);
                lstrcpyW(it->path, path);
            } else {
                port = GetDlgItemInt(hwnd, IDC_PORT, &ok, FALSE);
                if (!ok || port < 1 || port > 65535) { Message(hwnd, IDS_BADPORT, MB_OK | MB_ICONEXCLAMATION); SetFocus(GetDlgItem(hwnd, IDC_PORT)); return TRUE; }
                if (name[0] == 0) { Message(hwnd, IDS_BADNAME, MB_OK | MB_ICONEXCLAMATION); SetFocus(GetDlgItem(hwnd, IDC_NAME)); return TRUE; }
                it->port = port; it->protocol = IsDlgButtonChecked(hwnd, IDC_UDP) ? NET_FW_IP_PROTOCOL_UDP : NET_FW_IP_PROTOCOL_TCP;
            }
            lstrcpyW(it->name, name);
            EndDialog(hwnd, IDOK);
            return TRUE; }
        case IDCANCEL: EndDialog(hwnd, IDCANCEL); return TRUE;
        }
        break;
    }
    return FALSE;
}

// ---------------------------------------------------------------------------------------------------------
// The pages.

static void Changed(HWND page) { PropSheet_Changed(GetParent(page), page); }

static void GeneralShow(HWND hwnd)
{
    CheckRadioButton(hwnd, IDC_ON, IDC_OFF, g_State.on ? IDC_ON : IDC_OFF);
    CheckDlgButton(hwnd, IDC_NOEXC, g_State.noExceptions ? BST_CHECKED : BST_UNCHECKED);
    EnableWindow(GetDlgItem(hwnd, IDC_ON), g_State.admin); EnableWindow(GetDlgItem(hwnd, IDC_OFF), g_State.admin);
    EnableWindow(GetDlgItem(hwnd, IDC_NOEXC), g_State.admin && g_State.on);
    if (!g_State.admin) { WCHAR t[128]; LoadStringW(g_hInst, IDS_NOTADMIN, t, ARRAYSIZE(t)); SetDlgItemTextW(hwnd, IDC_ADMINNOTE, t); }
}

static INT_PTR CALLBACK GeneralDlgProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_INITDIALOG: GeneralShow(hwnd); return TRUE;
    case WM_APP: GeneralShow(hwnd); return TRUE;
    case WM_COMMAND:
        if (HIWORD(wp) == BN_CLICKED && (LOWORD(wp) == IDC_ON || LOWORD(wp) == IDC_OFF || LOWORD(wp) == IDC_NOEXC)) {
            g_State.on = IsDlgButtonChecked(hwnd, IDC_ON) == BST_CHECKED;
            g_State.noExceptions = IsDlgButtonChecked(hwnd, IDC_NOEXC) == BST_CHECKED;
            EnableWindow(GetDlgItem(hwnd, IDC_NOEXC), g_State.on);
            Changed(hwnd);
            return TRUE;
        }
        break;
    case WM_NOTIFY:
        if (((NMHDR*)lp)->code == PSN_APPLY) {
            if (g_State.admin && FAILED(SaveState())) { Message(hwnd, IDS_FAILED, MB_OK | MB_ICONEXCLAMATION); SetWindowLongPtrW(hwnd, DWLP_MSGRESULT, PSNRET_INVALID_NOCHANGEPAGE); return TRUE; }
            // (what was written is what the pages now start from)
            if (g_State.admin) { LoadState(); for (int i = 0; i < 3; i++) { HWND h = PropSheet_IndexToHwnd(GetParent(hwnd), i); if (h) SendMessageW(h, WM_APP, 0, 0); } }
            SetWindowLongPtrW(hwnd, DWLP_MSGRESULT, PSNRET_NOERROR);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

static BOOL g_Filling;

static void ListFill(HWND list)
{
    g_Filling = TRUE;
    ListView_DeleteAllItems(list);
    for (int i = 0; i < g_State.count; i++) {
        ITEM* it = &g_State.items[i]; LVITEMW lv; WCHAR text[200];
        if (it->deleted) continue;
        if (it->kind == KIND_PORT) wnsprintfW(text, ARRAYSIZE(text), L"%s (%s %d)", it->name, it->protocol == NET_FW_IP_PROTOCOL_UDP ? L"UDP" : L"TCP", it->port);
        else lstrcpynW(text, it->name, ARRAYSIZE(text));
        ZeroMemory(&lv, sizeof(lv));
        lv.mask = LVIF_TEXT | LVIF_PARAM; lv.iItem = ListView_GetItemCount(list); lv.pszText = text; lv.lParam = i;
        int n = (int)SendMessageW(list, LVM_INSERTITEMW, 0, (LPARAM)&lv);
        ListView_SetCheckState(list, n, it->enabled);
    }
    g_Filling = FALSE;
}

static ITEM* ListSelected(HWND list)
{
    LVITEMW lv; int n = ListView_GetNextItem(list, -1, LVNI_SELECTED);
    if (n < 0) return NULL;
    ZeroMemory(&lv, sizeof(lv)); lv.mask = LVIF_PARAM; lv.iItem = n;
    SendMessageW(list, LVM_GETITEMW, 0, (LPARAM)&lv);
    return &g_State.items[lv.lParam];
}

static void ExceptionsButtons(HWND hwnd)
{
    ITEM* it = ListSelected(GetDlgItem(hwnd, IDC_LIST));
    EnableWindow(GetDlgItem(hwnd, IDC_ADDAPP), g_State.admin); EnableWindow(GetDlgItem(hwnd, IDC_ADDPORT), g_State.admin);
    EnableWindow(GetDlgItem(hwnd, IDC_EDIT), g_State.admin && it != NULL);
    EnableWindow(GetDlgItem(hwnd, IDC_DELETE), g_State.admin && it != NULL && it->kind != KIND_SERVICE);
    EnableWindow(GetDlgItem(hwnd, IDC_NOTIFY), g_State.admin);
    EnableWindow(GetDlgItem(hwnd, IDC_LIST), g_State.admin);
}

static INT_PTR CALLBACK ExceptionsDlgProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    HWND list = GetDlgItem(hwnd, IDC_LIST);
    switch (msg) {
    case WM_INITDIALOG: {
        LVCOLUMNW col; RECT rc;
        ListView_SetExtendedListViewStyle(list, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT);
        GetClientRect(list, &rc);
        ZeroMemory(&col, sizeof(col)); col.mask = LVCF_WIDTH; col.cx = rc.right - GetSystemMetrics(SM_CXVSCROLL);
        SendMessageW(list, LVM_INSERTCOLUMNW, 0, (LPARAM)&col);
        }   // fall through
    case WM_APP:
        ListFill(list);
        CheckDlgButton(hwnd, IDC_NOTIFY, g_State.notify ? BST_CHECKED : BST_UNCHECKED);
        ExceptionsButtons(hwnd);
        return TRUE;
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_NOTIFY: g_State.notify = IsDlgButtonChecked(hwnd, IDC_NOTIFY) == BST_CHECKED; Changed(hwnd); return TRUE;
        case IDC_ADDAPP: case IDC_ADDPORT: {
            ITEM it; ZeroMemory(&it, sizeof(it));
            it.kind = LOWORD(wp) == IDC_ADDAPP ? KIND_APP : KIND_PORT; it.enabled = TRUE; it.protocol = NET_FW_IP_PROTOCOL_TCP; lstrcpyW(it.scope, L"*");
            if (DialogBoxParamW(g_hInst, MAKEINTRESOURCEW(it.kind == KIND_APP ? IDD_ADDAPP : IDD_ADDPORT), hwnd, ItemDlgProc, (LPARAM)&it) == IDOK) {
                // (a program or port that is in the list already is that entry)
                ITEM* to = NULL;
                for (int i = 0; i < g_State.count; i++) {
                    ITEM* o = &g_State.items[i];
                    if (o->kind != it.kind) continue;
                    if (it.kind == KIND_APP ? lstrcmpiW(o->path, it.path) == 0 : (o->port == it.port && o->protocol == it.protocol)) { to = o; break; }
                }
                if (to == NULL) to = AddItem();
                if (to != NULL) {
                    BOOL existed = to->existed; WCHAR op[MAX_PATH]; LONG oport = to->origPort; NET_FW_IP_PROTOCOL oproto = to->origProtocol;
                    lstrcpyW(op, to->origPath);
                    *to = it; to->existed = existed; lstrcpyW(to->origPath, op); to->origPort = oport; to->origProtocol = oproto;
                    ListFill(list); ExceptionsButtons(hwnd); Changed(hwnd);
                }
            }
            return TRUE; }
        case IDC_EDIT: {
            ITEM* it = ListSelected(list);
            if (it == NULL) return TRUE;
            if (it->kind == KIND_SERVICE) {
                if (DialogBoxParamW(g_hInst, MAKEINTRESOURCEW(IDD_SCOPE), hwnd, ScopeDlgProc, (LPARAM)it->scope) == IDOK) Changed(hwnd);
            } else {
                ITEM copy = *it;
                if (DialogBoxParamW(g_hInst, MAKEINTRESOURCEW(it->kind == KIND_APP ? IDD_ADDAPP : IDD_ADDPORT), hwnd, ItemDlgProc, (LPARAM)&copy) == IDOK) {
                    *it = copy; ListFill(list); ExceptionsButtons(hwnd); Changed(hwnd);
                }
            }
            return TRUE; }
        case IDC_DELETE: {
            ITEM* it = ListSelected(list);
            if (it != NULL && it->kind != KIND_SERVICE) { it->deleted = TRUE; ListFill(list); ExceptionsButtons(hwnd); Changed(hwnd); }
            return TRUE; }
        }
        break;
    case WM_NOTIFY: {
        NMHDR* nm = (NMHDR*)lp;
        if (nm->idFrom == IDC_LIST && nm->code == LVN_ITEMCHANGED && !g_Filling) {
            NMLISTVIEW* lv = (NMLISTVIEW*)lp;
            if (lv->uChanged & LVIF_STATE) {
                if ((lv->uNewState ^ lv->uOldState) & LVIS_STATEIMAGEMASK) {
                    g_State.items[lv->lParam].enabled = ListView_GetCheckState(list, lv->iItem) != 0;
                    Changed(hwnd);
                }
                ExceptionsButtons(hwnd);
            }
            return TRUE;
        }
        if (nm->idFrom == IDC_LIST && nm->code == NM_DBLCLK && g_State.admin) { SendMessageW(hwnd, WM_COMMAND, IDC_EDIT, 0); return TRUE; }
        if (nm->code == PSN_APPLY) { SetWindowLongPtrW(hwnd, DWLP_MSGRESULT, PSNRET_NOERROR); return TRUE; }
        break; }
    }
    return FALSE;
}

static void IcmpFill(HWND list)
{
    g_Filling = TRUE;
    ListView_DeleteAllItems(list);
    for (int i = 0; i < 9; i++) {
        LVITEMW lv; WCHAR text[128];
        LoadStringW(g_hInst, IDS_ICMP_BASE + i, text, ARRAYSIZE(text));
        ZeroMemory(&lv, sizeof(lv)); lv.mask = LVIF_TEXT | LVIF_PARAM; lv.iItem = i; lv.pszText = text; lv.lParam = i;
        SendMessageW(list, LVM_INSERTITEMW, 0, (LPARAM)&lv);
        ListView_SetCheckState(list, i, g_State.icmp[i]);
    }
    g_Filling = FALSE;
}

static INT_PTR CALLBACK AdvancedDlgProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    HWND list = GetDlgItem(hwnd, IDC_ICMP);
    switch (msg) {
    case WM_INITDIALOG: {
        LVCOLUMNW col; RECT rc;
        ListView_SetExtendedListViewStyle(list, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT);
        GetClientRect(list, &rc);
        ZeroMemory(&col, sizeof(col)); col.mask = LVCF_WIDTH; col.cx = rc.right - GetSystemMetrics(SM_CXVSCROLL);
        SendMessageW(list, LVM_INSERTCOLUMNW, 0, (LPARAM)&col);
        EnableWindow(list, g_State.admin); EnableWindow(GetDlgItem(hwnd, IDC_RESTORE), g_State.admin);
        }   // fall through
    case WM_APP:
        IcmpFill(list);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == IDC_RESTORE) {
            WCHAR text[512], title[64]; INetFwMgr* mgr;
            LoadStringW(g_hInst, IDS_RESTORE, text, ARRAYSIZE(text)); LoadStringW(g_hInst, IDS_NAME, title, ARRAYSIZE(title));
            if (MessageBoxW(hwnd, text, title, MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) return TRUE;
            if (SUCCEEDED(GetMgr(&mgr))) {
                if (FAILED(mgr->RestoreDefaults())) Message(hwnd, IDS_FAILED, MB_OK | MB_ICONEXCLAMATION);
                mgr->Release();
            }
            LoadState();
            for (int i = 0; i < 3; i++) { HWND h = PropSheet_IndexToHwnd(GetParent(hwnd), i); if (h) SendMessageW(h, WM_APP, 0, 0); }
            PropSheet_CancelToClose(GetParent(hwnd));
            return TRUE;
        }
        break;
    case WM_NOTIFY: {
        NMHDR* nm = (NMHDR*)lp;
        if (nm->idFrom == IDC_ICMP && nm->code == LVN_ITEMCHANGED && !g_Filling) {
            NMLISTVIEW* lv = (NMLISTVIEW*)lp;
            if ((lv->uChanged & LVIF_STATE) && ((lv->uNewState ^ lv->uOldState) & LVIS_STATEIMAGEMASK)) {
                g_State.icmp[lv->lParam] = ListView_GetCheckState(list, lv->iItem) != 0;
                Changed(hwnd);
            }
            return TRUE;
        }
        if (nm->code == PSN_APPLY) { SetWindowLongPtrW(hwnd, DWLP_MSGRESULT, PSNRET_NOERROR); return TRUE; }
        break; }
    }
    return FALSE;
}

static void ShowSheet(HWND owner)
{
    PROPSHEETPAGEW pages[3]; PROPSHEETHEADERW head; INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_LISTVIEW_CLASSES };
    static const struct { UINT id; DLGPROC proc; } c_Pages[3] = {
        { IDD_GENERAL, GeneralDlgProc }, { IDD_EXCEPTIONS, ExceptionsDlgProc }, { IDD_ADVANCED, AdvancedDlgProc } };
    HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);

    InitCommonControlsEx(&icc);
    g_State.admin = IsAdmin();
    LoadState();
    ZeroMemory(pages, sizeof(pages));
    for (int i = 0; i < 3; i++) {
        pages[i].dwSize = sizeof(PROPSHEETPAGEW); pages[i].hInstance = g_hInst;
        pages[i].pszTemplate = MAKEINTRESOURCEW(c_Pages[i].id); pages[i].pfnDlgProc = c_Pages[i].proc;
    }
    ZeroMemory(&head, sizeof(head));
    head.dwSize = sizeof(head); head.dwFlags = PSH_PROPSHEETPAGE | PSH_USEICONID | PSH_NOCONTEXTHELP;
    head.hwndParent = owner; head.hInstance = g_hInst; head.pszIcon = MAKEINTRESOURCEW(IDI_FIREWALL);
    head.pszCaption = MAKEINTRESOURCEW(IDS_NAME); head.nPages = 3; head.ppsp = pages;
    PropertySheetW(&head);
    if (g_State.items) { LocalFree(g_State.items); g_State.items = NULL; g_State.count = 0; }
    if (SUCCEEDED(hr)) CoUninitialize();
}

extern "C" LONG APIENTRY CPlApplet(HWND hwnd, UINT msg, LPARAM lp1, LPARAM lp2)
{
    switch (msg) {
    case CPL_INIT: return TRUE;
    case CPL_GETCOUNT: return 1;
    case CPL_INQUIRE: {
        CPLINFO* info = (CPLINFO*)lp2;
        info->idIcon = IDI_FIREWALL; info->idName = IDS_NAME; info->idInfo = IDS_INFO; info->lData = 0;
        return 0; }
    case CPL_DBLCLK: ShowSheet(hwnd); return 0;
    }
    return 0;
}

// ---------------------------------------------------------------------------------------------------------
// A program the firewall has blocked, shown to its user. An administrator may unblock it (the program becomes
// an exception), keep it blocked (an exception that is not ticked, so that it is not asked about again), or
// decide later. Anybody else is told whom to ask.

static INT_PTR CALLBACK BlockedDlgProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    LPCWSTR path = (LPCWSTR)GetWindowLongPtrW(hwnd, DWLP_USER);
    switch (msg) {
    case WM_INITDIALOG: {
        WCHAR name[128], company[128]; SHFILEINFOW fi;
        path = (LPCWSTR)lp; SetWindowLongPtrW(hwnd, DWLP_USER, lp);
        FileStrings(path, name, ARRAYSIZE(name), company, ARRAYSIZE(company));
        if (company[0] == 0) LoadStringW(g_hInst, IDS_UNKNOWN, company, ARRAYSIZE(company));
        SetDlgItemTextW(hwnd, IDC_B_NAME, name); SetDlgItemTextW(hwnd, IDC_B_PUBLISHER, company); SetDlgItemTextW(hwnd, IDC_B_PATH, path);
        ZeroMemory(&fi, sizeof(fi));
        if (SHGetFileInfoW(path, 0, &fi, sizeof(fi), SHGFI_ICON | SHGFI_LARGEICON) && fi.hIcon) SendDlgItemMessageW(hwnd, IDC_B_ICON, STM_SETICON, (WPARAM)fi.hIcon, 0);
        if (!IsAdmin()) {
            WCHAR text[400];
            LoadStringW(g_hInst, IDS_BLOCKED_USER, text, ARRAYSIZE(text)); SetDlgItemTextW(hwnd, IDC_B_TEXT, text);
            ShowWindow(GetDlgItem(hwnd, IDC_KEEP), SW_HIDE); ShowWindow(GetDlgItem(hwnd, IDC_UNBLOCK), SW_HIDE);
            SetDlgItemTextW(hwnd, IDC_LATER, L"OK");
            SendMessageW(hwnd, DM_SETDEFID, IDC_LATER, 0);
        }
        SetForegroundWindow(hwnd);
        return TRUE; }
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_KEEP: case IDC_UNBLOCK: {
            INetFwProfile* p; INetFwAuthorizedApplications* apps; INetFwAuthorizedApplication* a; HRESULT hr;
            WCHAR name[128];
            FileStrings(path, name, ARRAYSIZE(name), NULL, 0);
            hr = GetProfile(&p);
            if (SUCCEEDED(hr)) {
                hr = p->get_AuthorizedApplications(&apps);
                if (SUCCEEDED(hr)) {
                    hr = CoCreateInstance(CLSID_NetFwAuthorizedApplication, NULL, CLSCTX_INPROC_SERVER, IID_INetFwAuthorizedApplication, (void**)&a);
                    if (SUCCEEDED(hr)) {
                        BSTR bp = SysAllocString(path), bn = SysAllocString(name);
                        hr = a->put_ProcessImageFileName(bp);
                        if (SUCCEEDED(hr)) hr = a->put_Name(bn);
                        if (SUCCEEDED(hr)) hr = a->put_Enabled(LOWORD(wp) == IDC_UNBLOCK ? VARIANT_TRUE : VARIANT_FALSE);
                        if (SUCCEEDED(hr)) hr = apps->Add(a);
                        SysFreeString(bp); SysFreeString(bn);
                        a->Release();
                    }
                    apps->Release();
                }
                p->Release();
            }
            if (FAILED(hr)) { Message(hwnd, IDS_FAILED, MB_OK | MB_ICONEXCLAMATION); return TRUE; }
            EndDialog(hwnd, LOWORD(wp));
            return TRUE; }
        case IDC_LATER: case IDCANCEL: EndDialog(hwnd, IDC_LATER); return TRUE;
        }
        break;
    }
    return FALSE;
}

extern "C" void CALLBACK FwBlockedProgramW(HWND hwnd, HINSTANCE hinst, LPWSTR cmdLine, int show)
{
    WCHAR path[MAX_PATH]; HRESULT hr;
    UNREFERENCED_PARAMETER(hinst); UNREFERENCED_PARAMETER(show);
    if (cmdLine == NULL) return;
    lstrcpynW(path, cmdLine, MAX_PATH); StrTrimW(path, L" \"");
    if (path[0] == 0) return;
    hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    DialogBoxParamW(g_hInst, MAKEINTRESOURCEW(IDD_BLOCKED), hwnd, BlockedDlgProc, (LPARAM)path);
    if (SUCCEEDED(hr)) CoUninitialize();
}

extern "C" BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID reserved)
{
    UNREFERENCED_PARAMETER(reserved);
    if (reason == DLL_PROCESS_ATTACH) { g_hInst = hinst; DisableThreadLibraryCalls(hinst); }
    return TRUE;
}
