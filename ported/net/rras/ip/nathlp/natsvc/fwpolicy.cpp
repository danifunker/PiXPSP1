// fwpolicy.cpp: the policy of the PiXP Firewall in the firewall service. PiXP: written for the port.
//
// XP SP1's service firewalls the connections that are marked so one by one. With the policy of SP2 (kept in
// the registry by the programming interface in hnetcfg.dll, INetFwMgr) the firewall is one switch for every
// connection, with a list of exceptions. This module is what knows the policy in the service:
//
// - whether the firewall is on (natconn.cpp then takes every connection that can be firewalled), and the
//   ICMP messages the policy lets in, for every connection;
// - the ports the policy opens, given to the driver (net\inc\ipnatfw.h): the open ports of the policy, those
//   of remote administration, and the ports on which an authorized application listens;
// - the programs that listen. A program says so through its Winsock provider and hnetcfg.dll (fwrpc.idl,
//   local RPC); the service knows it by its process. A program that is in no list and runs for a user is
//   shown to that user once (firewall.cpl), who may unblock it.
//
// One thread does all of it: it waits for a change of the policy's key and for a change among the listening
// programs, and then reads the policy and works out everything again. The policy is read through INetFwMgr,
// so that its layout in the registry is known in one place only.

#include "precomp.h"
#pragma hdrstop

#include <netfw.h>
#include <ipnatfw.h>
#include <psapi.h>
#ifndef SECURITY_MAX_SID_SIZE
#define SECURITY_MAX_SID_SIZE 68
#endif
#include "fwpolicy.h"

extern "C" {
#include <fwrpc.h>
void __RPC_FAR * __RPC_USER MIDL_user_allocate(size_t size) { return HeapAlloc(GetProcessHeap(), 0, size); }
void __RPC_USER MIDL_user_free(void __RPC_FAR * p) { HeapFree(GetProcessHeap(), 0, p); }
}

#define FWP_POLICY_KEY      L"SYSTEM\\CurrentControlSet\\Services\\SharedAccess\\Parameters\\FirewallPolicy"
#define FWP_ENDPOINT        L"PiXPFirewall"
#define FWP_MAX_LISTENERS   1024        // of one process

extern HANDLE NatConfigurationChangedEvent;

// A program that listens, and a port it listens on.
typedef struct _FWP_PROCESS {
    LIST_ENTRY Link;
    DWORD Pid;
    HANDLE Process;
    HANDLE Wait;
    WCHAR Image[MAX_PATH];
    BOOLEAN Service;            // runs as the system or a service account: nobody to ask
    BOOLEAN Prompted;           // its user was shown it once
    BOOLEAN Dead;
    ULONG Listeners;
} FWP_PROCESS, *PFWP_PROCESS;

typedef struct _FWP_LISTENER {
    LIST_ENTRY Link;
    PFWP_PROCESS Process;
    UCHAR Protocol;
    USHORT Port;                // host order
    ULONG References;
} FWP_LISTENER, *PFWP_LISTENER;

// An authorized application of the policy, as read.
typedef struct _FWP_APP {
    WCHAR Image[MAX_PATH];
    BOOLEAN Enabled;
    WCHAR Scope[512];
} FWP_APP, *PFWP_APP;

static CRITICAL_SECTION FwpLock;
static BOOLEAN FwpInitialized = FALSE;
static BOOLEAN FwpRpcRegistered = FALSE;
static BOOLEAN FwpOn = FALSE;
static DWORD FwpIcmpFlags = 0;
static HANDLE FwpStopEvent = NULL;
static HANDLE FwpChangeEvent = NULL;
static HANDLE FwpThread = NULL;
static LIST_ENTRY FwpProcesses;
static LIST_ENTRY FwpListeners;
static PIP_NAT_FW_POLICY FwpPolicy = NULL;      // what the driver was last given, or is to be given
static ULONG FwpPolicyLength = 0;

BOOLEAN
FwPolicyFirewallOn(
    VOID
    )
{
    return FwpOn;
}

DWORD
FwPolicyIcmpFlags(
    VOID
    )
{
    return FwpIcmpFlags;
}

// ---------------------------------------------------------------------------------------------------------
// The list for the driver.

typedef struct _FWP_RULES {
    PIP_NAT_FW_RULE Rules;
    ULONG Count;
    ULONG Room;
} FWP_RULES;

static VOID
FwpAddRule(
    FWP_RULES* r,
    UCHAR Protocol,
    USHORT Port,            // host order
    UCHAR Scope,
    ULONG Address,
    ULONG Mask
    )
{
    if (r->Count >= IP_NAT_FW_MAX_RULES) { return; }
    if (r->Count == r->Room) {
        ULONG room = r->Room ? r->Room * 2 : 32;
        PIP_NAT_FW_RULE p = (PIP_NAT_FW_RULE)(r->Rules
            ? HeapReAlloc(GetProcessHeap(), 0, r->Rules, room * sizeof(IP_NAT_FW_RULE))
            : HeapAlloc(GetProcessHeap(), 0, room * sizeof(IP_NAT_FW_RULE)));
        if (p == NULL) { return; }
        r->Rules = p; r->Room = room;
    }
    r->Rules[r->Count].Protocol = Protocol;
    r->Rules[r->Count].Scope = Scope;
    r->Rules[r->Count].Port = htons(Port);
    r->Rules[r->Count].Address = Address;
    r->Rules[r->Count].Mask = Mask;
    r->Count++;
}

// a.b.c.d at *p (moved past it), in network order
static BOOLEAN
FwpDotted(
    LPCWSTR* p,
    ULONG* Address
    )
{
    LPCWSTR s = *p; ULONG a = 0;
    for (int i = 0; i < 4; i++) {
        ULONG v = 0; int d = 0;
        while (*s >= L'0' && *s <= L'9' && d < 4) { v = v * 10 + (*s - L'0'); s++; d++; }
        if (d == 0 || d > 3 || v > 255) { return FALSE; }
        a |= v << (8 * i);
        if (i < 3) { if (*s != L'.') { return FALSE; } s++; }
    }
    *p = s; *Address = a;
    return TRUE;
}

// The rules of one port for a scope of the policy: "*", or a list with commas of LocalSubnet, an address, an
// address with a mask or with a count of bits. A scope that cannot be read opens nothing.
static VOID
FwpAddScope(
    FWP_RULES* r,
    UCHAR Protocol,
    USHORT Port,
    LPCWSTR Scope
    )
{
    LPCWSTR s = Scope;
    if (Port == 0) { return; }
    if (s == NULL || s[0] == 0 || lstrcmpW(s, L"*") == 0) {
        FwpAddRule(r, Protocol, Port, IP_NAT_FW_SCOPE_ANY, 0, 0);
        return;
    }
    for (;;) {
        ULONG Address, Mask = 0xFFFFFFFF;
        while (*s == L' ') { s++; }
        if (_wcsnicmp(s, L"LocalSubnet", 11) == 0) {
            s += 11;
            FwpAddRule(r, Protocol, Port, IP_NAT_FW_SCOPE_LOCAL_SUBNET, 0, 0);
        } else {
            if (!FwpDotted(&s, &Address)) { return; }
            if (*s == L'/') {
                LPCWSTR m = s + 1;
                if (!FwpDotted(&m, &Mask)) {
                    ULONG bits = 0; int d = 0;
                    m = s + 1;
                    while (*m >= L'0' && *m <= L'9' && d < 3) { bits = bits * 10 + (*m - L'0'); m++; d++; }
                    if (d == 0 || bits > 32) { return; }
                    Mask = bits == 0 ? 0 : htonl(0xFFFFFFFF << (32 - bits));
                }
                s = m;
            }
            FwpAddRule(r, Protocol, Port, IP_NAT_FW_SCOPE_RANGE, Address, Mask);
        }
        while (*s == L' ') { s++; }
        if (*s != L',') { return; }
        s++;
    }
}

// The list of open ports given to the driver, when it is loaded. Also called when it has been loaded anew.
VOID
FwPolicyPush(
    VOID
    )
{
    IP_NAT_FW_POLICY Empty;
    PIP_NAT_FW_POLICY Policy;
    ULONG Length;
    IO_STATUS_BLOCK IoStatus;
    NTSTATUS Status;
    HANDLE Event;

    if (!FwpInitialized) { return; }
    Event = CreateEvent(NULL, FALSE, FALSE, NULL);
    if (Event == NULL) { return; }

    EnterCriticalSection(&NatInterfaceLock);
    EnterCriticalSection(&FwpLock);
    if (NatFileHandle != NULL) {
        if (FwpPolicy != NULL) { Policy = FwpPolicy; Length = FwpPolicyLength; }
        else {
            Empty.Version = IP_NAT_FW_POLICY_VERSION; Empty.RuleCount = 0;
            Policy = &Empty; Length = FIELD_OFFSET(IP_NAT_FW_POLICY, Rules);
        }
        Status =
            NtDeviceIoControlFile(
                NatFileHandle,
                Event,
                NULL,
                NULL,
                &IoStatus,
                IOCTL_IP_NAT_SET_FW_POLICY,
                (PVOID)Policy,
                Length,
                NULL,
                0
                );
        if (Status == STATUS_PENDING) {
            WaitForSingleObject(Event, INFINITE);
            Status = IoStatus.Status;
        }
        if (!NT_SUCCESS(Status)) {
            NhTrace(TRACE_FLAG_NAT, "FwPolicyPush: status %08x", Status);
        }
    }
    LeaveCriticalSection(&FwpLock);
    LeaveCriticalSection(&NatInterfaceLock);
    CloseHandle(Event);
}

// ---------------------------------------------------------------------------------------------------------
// The programs that listen.

static PFWP_PROCESS
FwpFindProcess(
    DWORD Pid
    )
{
    for (PLIST_ENTRY Link = FwpProcesses.Flink; Link != &FwpProcesses; Link = Link->Flink) {
        PFWP_PROCESS p = CONTAINING_RECORD(Link, FWP_PROCESS, Link);
        if (p->Pid == Pid && !p->Dead) { return p; }
    }
    return NULL;
}

// The process has ended: the thread takes it and its ports out.
static VOID CALLBACK
FwpProcessEnded(
    PVOID Context,
    BOOLEAN TimedOut
    )
{
    PFWP_PROCESS p = (PFWP_PROCESS)Context;
    UNREFERENCED_PARAMETER(TimedOut);
    p->Dead = TRUE;
    if (FwpChangeEvent != NULL) { SetEvent(FwpChangeEvent); }
}

static BOOLEAN
FwpIsServiceAccount(
    HANDLE Process
    )
{
    HANDLE Token; BOOLEAN Service = TRUE;
    BYTE Buffer[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE]; DWORD Length;
    static const SID_IDENTIFIER_AUTHORITY Nt = SECURITY_NT_AUTHORITY;

    if (!OpenProcessToken(Process, TOKEN_QUERY, &Token)) { return TRUE; }
    if (GetTokenInformation(Token, TokenUser, Buffer, sizeof(Buffer), &Length)) {
        PSID Sid = ((PTOKEN_USER)Buffer)->User.Sid;
        PSID_IDENTIFIER_AUTHORITY a = GetSidIdentifierAuthority(Sid);
        DWORD first = *GetSidSubAuthorityCount(Sid) >= 1 ? *GetSidSubAuthority(Sid, 0) : 0;
        Service = (BOOLEAN)(memcmp(a, &Nt, sizeof(Nt)) == 0 && *GetSidSubAuthorityCount(Sid) == 1 &&
                            (first == SECURITY_LOCAL_SYSTEM_RID || first == SECURITY_LOCAL_SERVICE_RID ||
                             first == SECURITY_NETWORK_SERVICE_RID));
    }
    CloseHandle(Token);
    return Service;
}

static PFWP_PROCESS
FwpCreateProcess(
    DWORD Pid
    )
{
    PFWP_PROCESS p = (PFWP_PROCESS)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*p));
    if (p == NULL) { return NULL; }
    p->Pid = Pid;
    p->Process = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, Pid);
    if (p->Process == NULL) { HeapFree(GetProcessHeap(), 0, p); return NULL; }
    if (GetModuleFileNameExW(p->Process, NULL, p->Image, MAX_PATH) == 0) { p->Image[0] = 0; }
    p->Service = FwpIsServiceAccount(p->Process);
    InsertTailList(&FwpProcesses, &p->Link);
    if (!RegisterWaitForSingleObject(&p->Wait, p->Process, FwpProcessEnded, p, INFINITE, WT_EXECUTEONLYONCE)) {
        p->Wait = NULL;
    }
    return p;
}

static DWORD
FwpCallerPid(
    handle_t Binding,
    DWORD* Pid
    )
{
    unsigned long pid = 0;
    RPC_STATUS st = I_RpcBindingInqLocalClientPID(Binding, &pid);
    if (st != RPC_S_OK) { return st; }
    *Pid = pid;
    return NO_ERROR;
}

extern "C"
unsigned long
FwRpcOpenPort(
    handle_t Binding,
    unsigned long Protocol,
    unsigned long Port
    )
{
    DWORD Pid, Error;
    PFWP_PROCESS p;
    PFWP_LISTENER l = NULL;

    if ((Protocol != NAT_PROTOCOL_TCP && Protocol != NAT_PROTOCOL_UDP) || Port == 0 || Port > 65535) {
        return ERROR_INVALID_PARAMETER;
    }
    Error = FwpCallerPid(Binding, &Pid);
    if (Error != NO_ERROR) { return Error; }

    EnterCriticalSection(&FwpLock);
    if (!FwpInitialized) { LeaveCriticalSection(&FwpLock); return ERROR_SERVICE_NOT_ACTIVE; }
    p = FwpFindProcess(Pid);
    if (p == NULL) { p = FwpCreateProcess(Pid); }
    if (p == NULL) { LeaveCriticalSection(&FwpLock); return ERROR_NOT_ENOUGH_MEMORY; }
    for (PLIST_ENTRY Link = FwpListeners.Flink; Link != &FwpListeners; Link = Link->Flink) {
        PFWP_LISTENER q = CONTAINING_RECORD(Link, FWP_LISTENER, Link);
        if (q->Process == p && q->Protocol == Protocol && q->Port == Port) { l = q; break; }
    }
    if (l != NULL) { l->References++; }
    else if (p->Listeners >= FWP_MAX_LISTENERS) { Error = ERROR_TOO_MANY_OPEN_FILES; }
    else {
        l = (PFWP_LISTENER)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*l));
        if (l == NULL) { Error = ERROR_NOT_ENOUGH_MEMORY; }
        else {
            l->Process = p; l->Protocol = (UCHAR)Protocol; l->Port = (USHORT)Port; l->References = 1;
            InsertTailList(&FwpListeners, &l->Link);
            p->Listeners++;
        }
    }
    LeaveCriticalSection(&FwpLock);
    if (Error == NO_ERROR) { SetEvent(FwpChangeEvent); }
    return Error;
}

extern "C"
unsigned long
FwRpcClosePort(
    handle_t Binding,
    unsigned long Protocol,
    unsigned long Port
    )
{
    DWORD Pid, Error;
    PFWP_PROCESS p;

    Error = FwpCallerPid(Binding, &Pid);
    if (Error != NO_ERROR) { return Error; }
    Error = ERROR_NOT_FOUND;
    EnterCriticalSection(&FwpLock);
    if (FwpInitialized && (p = FwpFindProcess(Pid)) != NULL) {
        for (PLIST_ENTRY Link = FwpListeners.Flink; Link != &FwpListeners; Link = Link->Flink) {
            PFWP_LISTENER l = CONTAINING_RECORD(Link, FWP_LISTENER, Link);
            if (l->Process != p || l->Protocol != Protocol || l->Port != Port) { continue; }
            if (--l->References == 0) {
                RemoveEntryList(&l->Link);
                HeapFree(GetProcessHeap(), 0, l);
                p->Listeners--;
            }
            Error = NO_ERROR;
            break;
        }
    }
    LeaveCriticalSection(&FwpLock);
    if (Error == NO_ERROR) { SetEvent(FwpChangeEvent); }
    return Error;
}

// The processes that have ended, and their ports, taken out. Not called with FwpLock held: a wait that is
// being taken away may be running its callback.
static VOID
FwpRemoveDead(
    BOOLEAN All
    )
{
    for (;;) {
        PFWP_PROCESS Dead = NULL;
        EnterCriticalSection(&FwpLock);
        for (PLIST_ENTRY Link = FwpProcesses.Flink; Link != &FwpProcesses; Link = Link->Flink) {
            PFWP_PROCESS p = CONTAINING_RECORD(Link, FWP_PROCESS, Link);
            if (p->Dead || All) { Dead = p; break; }
        }
        if (Dead != NULL) {
            Dead->Dead = TRUE;
            RemoveEntryList(&Dead->Link);
            for (PLIST_ENTRY Link = FwpListeners.Flink; Link != &FwpListeners; ) {
                PFWP_LISTENER l = CONTAINING_RECORD(Link, FWP_LISTENER, Link);
                Link = Link->Flink;
                if (l->Process == Dead) { RemoveEntryList(&l->Link); HeapFree(GetProcessHeap(), 0, l); }
            }
        }
        LeaveCriticalSection(&FwpLock);
        if (Dead == NULL) { break; }
        if (Dead->Wait != NULL) { UnregisterWaitEx(Dead->Wait, INVALID_HANDLE_VALUE); }
        CloseHandle(Dead->Process);
        HeapFree(GetProcessHeap(), 0, Dead);
    }
}

// The user of a program that listens and is in no list is shown it: firewall.cpl, run as that user on the
// desktop, with the path of the program. What the user answers goes into the policy, whose change brings the
// thread back here.
static VOID
FwpPrompt(
    HANDLE Process,
    LPCWSTR Image
    )
{
    HANDLE Token = NULL, Primary = NULL;
    WCHAR Command[MAX_PATH * 2 + 64], System[MAX_PATH];
    STARTUPINFOW si; PROCESS_INFORMATION pi;

    if (!OpenProcessToken(Process, TOKEN_DUPLICATE | TOKEN_QUERY | TOKEN_ASSIGN_PRIMARY, &Token)) { return; }
    if (DuplicateTokenEx(Token, MAXIMUM_ALLOWED, NULL, SecurityImpersonation, TokenPrimary, &Primary)) {
        GetSystemDirectoryW(System, MAX_PATH);
        _snwprintf(Command, sizeof(Command) / sizeof(WCHAR) - 1,
                   L"\"%s\\rundll32.exe\" firewall.cpl,FwBlockedProgram %s", System, Image);
        Command[sizeof(Command) / sizeof(WCHAR) - 1] = 0;
        ZeroMemory(&si, sizeof(si)); si.cb = sizeof(si);
        si.lpDesktop = L"WinSta0\\Default";
        if (CreateProcessAsUserW(Primary, NULL, Command, NULL, NULL, FALSE, 0, NULL, System, &si, &pi)) {
            CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
        } else {
            NhTrace(TRACE_FLAG_NAT, "FwpPrompt: CreateProcessAsUser %d", GetLastError());
        }
        CloseHandle(Primary);
    }
    CloseHandle(Token);
}

// ---------------------------------------------------------------------------------------------------------
// The policy read and applied.

static BOOLEAN
FwpFlag(
    INetFwIcmpSettings* Icmp,
    HRESULT (STDMETHODCALLTYPE INetFwIcmpSettings::*Get)(VARIANT_BOOL*)
    )
{
    VARIANT_BOOL v = VARIANT_FALSE;
    return (BOOLEAN)(SUCCEEDED((Icmp->*Get)(&v)) && v != VARIANT_FALSE);
}

static VOID
FwpEvaluate(
    VOID
    )
{
    INetFwMgr* Mgr = NULL; INetFwPolicy* Policy = NULL; INetFwProfile* Profile = NULL;
    VARIANT_BOOL b;
    BOOLEAN On = TRUE, NoExceptions = FALSE, NoNotify = FALSE, FilePrint = FALSE, Admin = FALSE;
    DWORD Icmp = 0;
    FWP_RULES Rules = { NULL, 0, 0 };
    PFWP_APP Apps = NULL; ULONG AppCount = 0, AppRoom = 0;
    HRESULT hr;

    FwpRemoveDead(FALSE);

    hr = CoCreateInstance(CLSID_NetFwMgr, NULL, CLSCTX_INPROC_SERVER, IID_INetFwMgr, (void**)&Mgr);
    if (SUCCEEDED(hr)) { hr = Mgr->get_LocalPolicy(&Policy); }
    if (SUCCEEDED(hr)) { hr = Policy->get_CurrentProfile(&Profile); }
    if (FAILED(hr)) {
        // (the policy cannot be read: the firewall stays as it is, on when nothing was read before)
        NhTrace(TRACE_FLAG_NAT, "FwpEvaluate: the policy could not be read, %08x", hr);
        if (Policy != NULL) { Policy->Release(); }
        if (Mgr != NULL) { Mgr->Release(); }
        return;
    }

    if (SUCCEEDED(Profile->get_FirewallEnabled(&b))) { On = (BOOLEAN)(b != VARIANT_FALSE); }
    if (SUCCEEDED(Profile->get_ExceptionsNotAllowed(&b))) { NoExceptions = (BOOLEAN)(b != VARIANT_FALSE); }
    if (SUCCEEDED(Profile->get_NotificationsDisabled(&b))) { NoNotify = (BOOLEAN)(b != VARIANT_FALSE); }

    if (On && !NoExceptions) {
        // The open ports.
        INetFwOpenPorts* Ports = NULL; IUnknown* Unk = NULL; IEnumVARIANT* Enum = NULL;
        if (SUCCEEDED(Profile->get_GloballyOpenPorts(&Ports))) {
            if (SUCCEEDED(Ports->get__NewEnum(&Unk)) && SUCCEEDED(Unk->QueryInterface(IID_IEnumVARIANT, (void**)&Enum))) {
                VARIANT v; ULONG n;
                VariantInit(&v);
                while (Enum->Next(1, &v, &n) == S_OK) {
                    INetFwOpenPort* Port = NULL;
                    if (V_VT(&v) == VT_DISPATCH && V_DISPATCH(&v) != NULL &&
                        SUCCEEDED(V_DISPATCH(&v)->QueryInterface(IID_INetFwOpenPort, (void**)&Port))) {
                        LONG Number = 0; NET_FW_IP_PROTOCOL Proto = NET_FW_IP_PROTOCOL_TCP; BSTR Scope = NULL;
                        b = VARIANT_FALSE;
                        if (SUCCEEDED(Port->get_Enabled(&b)) && b != VARIANT_FALSE &&
                            SUCCEEDED(Port->get_Port(&Number)) && SUCCEEDED(Port->get_Protocol(&Proto)) &&
                            SUCCEEDED(Port->get_RemoteAddresses(&Scope))) {
                            FwpAddScope(&Rules, (UCHAR)Proto, (USHORT)Number, Scope);
                            if (Number == 445 && Proto == NET_FW_IP_PROTOCOL_TCP) { FilePrint = TRUE; }
                        }
                        SysFreeString(Scope);
                        Port->Release();
                    }
                    VariantClear(&v);
                }
                Enum->Release();
            }
            if (Unk != NULL) { Unk->Release(); Unk = NULL; }
            Ports->Release();
        }

        // Remote administration: the ports of RPC and of file sharing.
        INetFwRemoteAdminSettings* Ra = NULL;
        if (SUCCEEDED(Profile->get_RemoteAdminSettings(&Ra))) {
            BSTR Scope = NULL;
            b = VARIANT_FALSE;
            if (SUCCEEDED(Ra->get_Enabled(&b)) && b != VARIANT_FALSE && SUCCEEDED(Ra->get_RemoteAddresses(&Scope))) {
                FwpAddScope(&Rules, NAT_PROTOCOL_TCP, 135, Scope);
                FwpAddScope(&Rules, NAT_PROTOCOL_TCP, 445, Scope);
                Admin = TRUE;
            }
            SysFreeString(Scope);
            Ra->Release();
        }

        // The authorized applications.
        INetFwAuthorizedApplications* List = NULL; Enum = NULL;
        if (SUCCEEDED(Profile->get_AuthorizedApplications(&List))) {
            if (SUCCEEDED(List->get__NewEnum(&Unk)) && SUCCEEDED(Unk->QueryInterface(IID_IEnumVARIANT, (void**)&Enum))) {
                VARIANT v; ULONG n;
                VariantInit(&v);
                while (Enum->Next(1, &v, &n) == S_OK) {
                    INetFwAuthorizedApplication* App = NULL;
                    if (V_VT(&v) == VT_DISPATCH && V_DISPATCH(&v) != NULL &&
                        SUCCEEDED(V_DISPATCH(&v)->QueryInterface(IID_INetFwAuthorizedApplication, (void**)&App))) {
                        BSTR Path = NULL, Scope = NULL;
                        b = VARIANT_FALSE;
                        if (SUCCEEDED(App->get_ProcessImageFileName(&Path)) && SUCCEEDED(App->get_Enabled(&b)) &&
                            SUCCEEDED(App->get_RemoteAddresses(&Scope)) && Path != NULL) {
                            if (AppCount == AppRoom) {
                                ULONG room = AppRoom ? AppRoom * 2 : 16;
                                PFWP_APP p = (PFWP_APP)(Apps ? HeapReAlloc(GetProcessHeap(), 0, Apps, room * sizeof(FWP_APP))
                                                             : HeapAlloc(GetProcessHeap(), 0, room * sizeof(FWP_APP)));
                                if (p != NULL) { Apps = p; AppRoom = room; }
                            }
                            if (AppCount < AppRoom) {
                                lstrcpynW(Apps[AppCount].Image, Path, MAX_PATH);
                                lstrcpynW(Apps[AppCount].Scope, Scope ? Scope : L"*", 512);
                                Apps[AppCount].Enabled = (BOOLEAN)(b != VARIANT_FALSE);
                                AppCount++;
                            }
                        }
                        SysFreeString(Path); SysFreeString(Scope);
                        App->Release();
                    }
                    VariantClear(&v);
                }
                Enum->Release();
            }
            if (Unk != NULL) { Unk->Release(); Unk = NULL; }
            List->Release();
        }
    }

    // The ICMP messages let in (on every connection). An echo request is answered as well when file sharing
    // or remote administration is let in.
    INetFwIcmpSettings* Ic = NULL;
    if (On && SUCCEEDED(Profile->get_IcmpSettings(&Ic))) {
        if (FwpFlag(Ic, &INetFwIcmpSettings::get_AllowOutboundDestinationUnreachable)) { Icmp |= IP_NAT_ICMP_ALLOW_OB_DEST_UNREACH; }
        if (FwpFlag(Ic, &INetFwIcmpSettings::get_AllowOutboundSourceQuench)) { Icmp |= IP_NAT_ICMP_ALLOW_OB_SOURCE_QUENCH; }
        if (FwpFlag(Ic, &INetFwIcmpSettings::get_AllowRedirect)) { Icmp |= IP_NAT_ICMP_ALLOW_REDIRECT; }
        if (FwpFlag(Ic, &INetFwIcmpSettings::get_AllowInboundEchoRequest)) { Icmp |= IP_NAT_ICMP_ALLOW_IB_ECHO; }
        if (FwpFlag(Ic, &INetFwIcmpSettings::get_AllowInboundRouterRequest)) { Icmp |= IP_NAT_ICMP_ALLOW_IB_ROUTER; }
        if (FwpFlag(Ic, &INetFwIcmpSettings::get_AllowOutboundTimeExceeded)) { Icmp |= IP_NAT_ICMP_ALLOW_OB_TIME_EXCEEDED; }
        if (FwpFlag(Ic, &INetFwIcmpSettings::get_AllowOutboundParameterProblem)) { Icmp |= IP_NAT_ICMP_ALLOW_OB_PARAM_PROBLEM; }
        if (FwpFlag(Ic, &INetFwIcmpSettings::get_AllowInboundTimestampRequest)) { Icmp |= IP_NAT_ICMP_ALLOW_IB_TIMESTAMP; }
        if (FwpFlag(Ic, &INetFwIcmpSettings::get_AllowInboundMaskRequest)) { Icmp |= IP_NAT_ICMP_ALLOW_IB_MASK; }
        Ic->Release();
    }
    if (FilePrint || Admin) { Icmp |= IP_NAT_ICMP_ALLOW_IB_ECHO; }

    Profile->Release(); Policy->Release(); Mgr->Release();

    // The programs that listen: the port of one that is authorized is open to the scope of its entry; one
    // that is in no list is shown to its user, once.
    HANDLE PromptProcess[8]; WCHAR PromptImage[8][MAX_PATH]; ULONG PromptCount = 0;

    EnterCriticalSection(&FwpLock);
    for (PLIST_ENTRY Link = FwpListeners.Flink; Link != &FwpListeners; Link = Link->Flink) {
        PFWP_LISTENER l = CONTAINING_RECORD(Link, FWP_LISTENER, Link);
        PFWP_PROCESS p = l->Process;
        PFWP_APP App = NULL;
        if (p->Dead || p->Image[0] == 0) { continue; }
        for (ULONG i = 0; i < AppCount; i++) {
            if (lstrcmpiW(Apps[i].Image, p->Image) == 0) { App = &Apps[i]; break; }
        }
        if (App != NULL) {
            if (App->Enabled) { FwpAddScope(&Rules, l->Protocol, l->Port, App->Scope); }
        } else if (On && !NoExceptions && !NoNotify && !p->Service && !p->Prompted && PromptCount < 8) {
            p->Prompted = TRUE;
            if (DuplicateHandle(GetCurrentProcess(), p->Process, GetCurrentProcess(), &PromptProcess[PromptCount],
                                0, FALSE, DUPLICATE_SAME_ACCESS)) {
                lstrcpynW(PromptImage[PromptCount], p->Image, MAX_PATH);
                PromptCount++;
            }
        }
    }

    // What the driver gets.
    if (FwpPolicy != NULL) { HeapFree(GetProcessHeap(), 0, FwpPolicy); FwpPolicy = NULL; FwpPolicyLength = 0; }
    FwpPolicyLength = IP_NAT_FW_POLICY_SIZE(Rules.Count);
    FwpPolicy = (PIP_NAT_FW_POLICY)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, FwpPolicyLength);
    if (FwpPolicy != NULL) {
        FwpPolicy->Version = IP_NAT_FW_POLICY_VERSION;
        FwpPolicy->RuleCount = Rules.Count;
        if (Rules.Count != 0) { CopyMemory(FwpPolicy->Rules, Rules.Rules, Rules.Count * sizeof(IP_NAT_FW_RULE)); }
    } else {
        FwpPolicyLength = 0;
    }
    BOOLEAN Rebind = (BOOLEAN)(On != FwpOn || Icmp != FwpIcmpFlags);
    FwpOn = On; FwpIcmpFlags = Icmp;
    LeaveCriticalSection(&FwpLock);

    if (Rules.Rules != NULL) { HeapFree(GetProcessHeap(), 0, Rules.Rules); }
    if (Apps != NULL) { HeapFree(GetProcessHeap(), 0, Apps); }

    FwPolicyPush();

    // (the firewall switched on or off, or other ICMP messages let in: the connections are set up again)
    if (Rebind && NatConfigurationChangedEvent != NULL) { NtSetEvent(NatConfigurationChangedEvent, NULL); }

    for (ULONG i = 0; i < PromptCount; i++) {
        FwpPrompt(PromptProcess[i], PromptImage[i]);
        CloseHandle(PromptProcess[i]);
    }
}

static DWORD WINAPI
FwpThreadRoutine(
    LPVOID Context
    )
{
    HKEY Key = NULL; HANDLE KeyEvent; HANDLE Handles[3];
    BOOLEAN Com;

    UNREFERENCED_PARAMETER(Context);
    Com = (BOOLEAN)SUCCEEDED(CoInitializeEx(NULL, COINIT_MULTITHREADED | COINIT_DISABLE_OLE1DDE));
    KeyEvent = CreateEvent(NULL, FALSE, FALSE, NULL);
    RegCreateKeyExW(HKEY_LOCAL_MACHINE, FWP_POLICY_KEY, 0, NULL, 0, KEY_READ | KEY_NOTIFY, NULL, &Key, NULL);
    Handles[0] = FwpStopEvent; Handles[1] = FwpChangeEvent; Handles[2] = KeyEvent;
    for (;;) {
        DWORD Count = 2, w;
        if (Key != NULL && KeyEvent != NULL &&
            RegNotifyChangeKeyValue(Key, TRUE, REG_NOTIFY_CHANGE_NAME | REG_NOTIFY_CHANGE_LAST_SET, KeyEvent, TRUE) == ERROR_SUCCESS) {
            Count = 3;
        }
        w = WaitForMultipleObjects(Count, Handles, FALSE, INFINITE);
        if (w == WAIT_OBJECT_0 || w == WAIT_FAILED) { break; }
        // (several changes of one edit come one after the other: they are taken together)
        if (w == WAIT_OBJECT_0 + 2 && WaitForSingleObject(FwpStopEvent, 300) == WAIT_OBJECT_0) { break; }
        FwpEvaluate();
    }
    if (Key != NULL) { RegCloseKey(Key); }
    if (KeyEvent != NULL) { CloseHandle(KeyEvent); }
    if (Com) { CoUninitialize(); }
    return 0;
}

// Called once when the service starts, before it looks for connections: the policy is read, so that it is
// known whether the firewall is on; then the thread and the RPC interface start.
ULONG
FwPolicyInitialize(
    VOID
    )
{
    RPC_STATUS st;
    DWORD Tid;
    HRESULT hr;

    if (FwpInitialized) { return NO_ERROR; }
    __try { InitializeCriticalSection(&FwpLock); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return ERROR_NOT_ENOUGH_MEMORY; }
    InitializeListHead(&FwpProcesses);
    InitializeListHead(&FwpListeners);
    FwpStopEvent = CreateEvent(NULL, TRUE, FALSE, NULL);
    FwpChangeEvent = CreateEvent(NULL, FALSE, FALSE, NULL);
    if (FwpStopEvent == NULL || FwpChangeEvent == NULL) { return GetLastError(); }
    // (on until the policy says otherwise: a policy that cannot be read does not leave the computer open)
    FwpOn = TRUE;
    FwpInitialized = TRUE;

    hr = CoInitializeEx(NULL, COINIT_MULTITHREADED | COINIT_DISABLE_OLE1DDE);
    FwpEvaluate();
    if (SUCCEEDED(hr)) { CoUninitialize(); }

    FwpThread = CreateThread(NULL, 0, FwpThreadRoutine, NULL, 0, &Tid);

    // The programs reach the service by local RPC. The process it shares with other services listens already.
    st = RpcServerUseProtseqEpW((unsigned short*)L"ncalrpc", RPC_C_PROTSEQ_MAX_REQS_DEFAULT, (unsigned short*)FWP_ENDPOINT, NULL);
    if (st == RPC_S_OK || st == RPC_S_DUPLICATE_ENDPOINT) {
        st = RpcServerRegisterIfEx(FwRpc_v1_0_s_ifspec, NULL, NULL, RPC_IF_AUTOLISTEN, RPC_C_LISTEN_MAX_CALLS_DEFAULT, NULL);
    }
    if (st == RPC_S_OK) { FwpRpcRegistered = TRUE; }
    else { NhTrace(TRACE_FLAG_INIT, "FwPolicyInitialize: RPC %d", st); }
    return NO_ERROR;
}

VOID
FwPolicyShutdown(
    VOID
    )
{
    if (!FwpInitialized) { return; }
    if (FwpRpcRegistered) {
        RpcServerUnregisterIf(FwRpc_v1_0_s_ifspec, NULL, TRUE);
        FwpRpcRegistered = FALSE;
    }
    SetEvent(FwpStopEvent);
    if (FwpThread != NULL) { WaitForSingleObject(FwpThread, INFINITE); CloseHandle(FwpThread); FwpThread = NULL; }
    EnterCriticalSection(&FwpLock);
    FwpInitialized = FALSE;
    LeaveCriticalSection(&FwpLock);
    FwpRemoveDead(TRUE);
    EnterCriticalSection(&FwpLock);
    if (FwpPolicy != NULL) { HeapFree(GetProcessHeap(), 0, FwpPolicy); FwpPolicy = NULL; FwpPolicyLength = 0; }
    LeaveCriticalSection(&FwpLock);
    CloseHandle(FwpStopEvent); FwpStopEvent = NULL;
    CloseHandle(FwpChangeEvent); FwpChangeEvent = NULL;
    DeleteCriticalSection(&FwpLock);
}
