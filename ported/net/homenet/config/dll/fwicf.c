// fwicf.c: how a program tells the firewall service that it listens (fwrpc.idl), for the PiXP Firewall.
// PiXP: written for the port.
//
// XP SP2's hnetcfg.dll has these exports and its Winsock provider calls them; what they take is not
// documented. Here they are what the port's own Winsock provider needs: a connection to the service
// (local RPC), and a port opened and closed on it. A caller keeps the cookie of an opened port to close it.
// Every function gives a Win32 error code; when the service does not run, the one of RPC.

#include <winsock2.h>
#include <windows.h>
#include <rpc.h>
#include <fwrpc.h>

void __RPC_FAR * __RPC_USER MIDL_user_allocate(size_t size) { return HeapAlloc(GetProcessHeap(), 0, size); }
void __RPC_USER MIDL_user_free(void __RPC_FAR * p) { HeapFree(GetProcessHeap(), 0, p); }

DWORD WINAPI
IcfConnect(
    HANDLE* Icf
    )
{
    unsigned short* text = NULL; RPC_BINDING_HANDLE binding = NULL; RPC_STATUS st;

    if (Icf == NULL) return ERROR_INVALID_PARAMETER;
    *Icf = NULL;
    st = RpcStringBindingComposeW(NULL, (unsigned short*)L"ncalrpc", NULL, (unsigned short*)L"PiXPFirewall", NULL, &text);
    if (st != RPC_S_OK) return st;
    st = RpcBindingFromStringBindingW(text, &binding);
    RpcStringFreeW(&text);
    if (st != RPC_S_OK) return st;
    *Icf = (HANDLE)binding;
    return NO_ERROR;
}

DWORD WINAPI
IcfDisconnect(
    HANDLE Icf
    )
{
    RPC_BINDING_HANDLE binding = (RPC_BINDING_HANDLE)Icf;
    if (binding == NULL) return ERROR_INVALID_PARAMETER;
    return RpcBindingFree(&binding);
}

// The calling process listens on Port (host order) of Protocol (6 TCP, 17 UDP). Address and Reserved are not
// used: the policy has no exception for one local address. *Cookie is for IcfCloseDynamicFwPort.
DWORD WINAPI
IcfOpenDynamicFwPortWithoutSocket(
    HANDLE Icf,
    ULONG Protocol,
    ULONG Port,
    ULONG Address,
    ULONG* Cookie
    )
{
    DWORD e;

    UNREFERENCED_PARAMETER(Address);
    if (Icf == NULL || (Protocol != IPPROTO_TCP && Protocol != IPPROTO_UDP) || Port == 0 || Port > 65535)
        return ERROR_INVALID_PARAMETER;
    RpcTryExcept {
        e = FwRpcOpenPort((handle_t)Icf, Protocol, Port);
    } RpcExcept(EXCEPTION_EXECUTE_HANDLER) {
        e = RpcExceptionCode();
    } RpcEndExcept
    if (e == NO_ERROR && Cookie != NULL) *Cookie = (Protocol << 16) | Port;
    return e;
}

// The same for a socket that is bound: its protocol and port are asked of it.
DWORD WINAPI
IcfOpenDynamicFwPort(
    HANDLE Icf,
    SOCKET Socket,
    ULONG* Cookie
    )
{
    struct sockaddr_in name; int len = sizeof(name), type = 0, tlen = sizeof(type);

    if (getsockname(Socket, (struct sockaddr*)&name, &len) != 0) return WSAGetLastError();
    if (name.sin_family != AF_INET) return ERROR_NOT_SUPPORTED;
    if (getsockopt(Socket, SOL_SOCKET, SO_TYPE, (char*)&type, &tlen) != 0) return WSAGetLastError();
    return IcfOpenDynamicFwPortWithoutSocket(Icf, type == SOCK_DGRAM ? IPPROTO_UDP : IPPROTO_TCP,
                                             ntohs(name.sin_port), name.sin_addr.s_addr, Cookie);
}

DWORD WINAPI
IcfCloseDynamicFwPort(
    HANDLE Icf,
    ULONG Cookie
    )
{
    DWORD e;

    if (Icf == NULL || Cookie == 0) return ERROR_INVALID_PARAMETER;
    RpcTryExcept {
        e = FwRpcClosePort((handle_t)Icf, Cookie >> 16, Cookie & 0xFFFF);
    } RpcExcept(EXCEPTION_EXECUTE_HANDLER) {
        e = RpcExceptionCode();
    } RpcEndExcept
    return e;
}
