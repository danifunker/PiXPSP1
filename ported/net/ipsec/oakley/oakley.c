/*++

Module Name:

    oakley.c

Abstract:

    The IKE module of the IPSEC Services, as the policy agent (net\ipsec\spd\server) calls it
    through net\ipsec\inc\oakdll.h. Microsoft's oakley is in none of the source trees the port
    is built from, so ipsecsvc.dll did not link and the service ended with "the specified
    module could not be found" (error 126) at every start.

    This module is the port's own, and it is NOT an implementation of IKE. What it does:

      - it lets the policy agent start and run: the security policy database, its RPC
        interface (winipsec.dll: ipseccmd, the IP Security Monitor), the policy store and
        the filters it plumbs into ipsec.sys. Filters that permit or block need no
        negotiation and work.
      - it keeps the notify clients the agent registers, and answers the queries with what
        is true of it: no main mode associations, no negotiations, statistics of zero.

    What it does not do: negotiate. A request to negotiate (IKEInitiateIKENegotiation), and
    the adding of associations with keys of a negotiation (IKEAddSAs), fail with
    ERROR_NOT_SUPPORTED; an acquire of ipsec.sys for a filter with a negotiate action is
    answered by nobody, and that traffic does not flow, as when IKE finds no peer. A real
    IKE (ISAKMP/Oakley, RFC 2407 to 2409, with Kerberos, certificate and preshared key
    authentication) is the piece still to be written: GAPS.md.

--*/

#include <nt.h>
#include <ntrtl.h>
#include <nturtl.h>
#include <windows.h>
#include <oakdll.h>

typedef struct _IKE_NOTIFY_CLIENT {
    struct _IKE_NOTIFY_CLIENT *Next;
    DWORD ProcessId;
    HANDLE Event;
    IPSEC_QM_SA QMInfo;
} IKE_NOTIFY_CLIENT, *PIKE_NOTIFY_CLIENT;

static CRITICAL_SECTION IkeLock;
static BOOL IkeRunning;
static PIKE_NOTIFY_CLIENT IkeNotifyClients;

DWORD WINAPI
IKEInit (
    VOID
    )
{
    if (IkeRunning) {
        return ERROR_SUCCESS;
    }

    __try {
        InitializeCriticalSection(&IkeLock);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return ERROR_OUTOFMEMORY;
    }

    IkeNotifyClients = NULL;
    IkeRunning = TRUE;
    return ERROR_SUCCESS;
}

DWORD WINAPI
IKEShutdown (
    VOID
    )
{
    PIKE_NOTIFY_CLIENT Client;

    if (!IkeRunning) {
        return ERROR_SUCCESS;
    }

    EnterCriticalSection(&IkeLock);
    IkeRunning = FALSE;
    while ((Client = IkeNotifyClients) != NULL) {
        IkeNotifyClients = Client->Next;
        LocalFree(Client);
    }
    LeaveCriticalSection(&IkeLock);
    DeleteCriticalSection(&IkeLock);
    return ERROR_SUCCESS;
}

DWORD WINAPI
IKEInitiateIKENegotiation (
    PIPSEC_QM_FILTER Filter,
    DWORD dwClientProcessId,
    HANDLE hClientEvent,
    DWORD dwFlags,
    PHANDLE phNegotiationHandle
    )
{
    UNREFERENCED_PARAMETER(Filter);
    UNREFERENCED_PARAMETER(dwClientProcessId);
    UNREFERENCED_PARAMETER(hClientEvent);
    UNREFERENCED_PARAMETER(dwFlags);

    if (phNegotiationHandle != NULL) {
        *phNegotiationHandle = NULL;
    }

    //
    // There is no negotiator (see the head of the file).
    //

    return ERROR_NOT_SUPPORTED;
}

DWORD WINAPI
IKEQueryIKENegotiationStatus (
    HANDLE hNegotiationHandle,
    SA_NEGOTIATION_STATUS_INFO *NegotiationStatus,
    DWORD dwFlags
    )
{
    UNREFERENCED_PARAMETER(hNegotiationHandle);
    UNREFERENCED_PARAMETER(NegotiationStatus);
    UNREFERENCED_PARAMETER(dwFlags);

    //
    // No negotiation was ever begun, so no handle of one is valid.
    //

    return ERROR_INVALID_HANDLE;
}

DWORD WINAPI
IKECloseIKENegotiationHandle (
    HANDLE hNegotiationHandle
    )
{
    UNREFERENCED_PARAMETER(hNegotiationHandle);
    return ERROR_INVALID_HANDLE;
}

DWORD WINAPI
IKEQueryStatistics (
    PIKE_STATISTICS IKEStatistics
    )
{
    if (IKEStatistics == NULL) {
        return ERROR_INVALID_PARAMETER;
    }

    RtlZeroMemory(IKEStatistics, sizeof(*IKEStatistics));
    return ERROR_SUCCESS;
}

DWORD WINAPI
IKEDeleteAssociation (
    IPSEC_MM_SA *MMTemplate,
    DWORD dwFlags
    )
{
    UNREFERENCED_PARAMETER(MMTemplate);
    UNREFERENCED_PARAMETER(dwFlags);

    //
    // There are no main mode associations: every one that matches is deleted.
    //

    return ERROR_SUCCESS;
}

DWORD WINAPI
IKERegisterNotifyClient (
    DWORD dwClientProcessId,
    HANDLE hClientEvent,
    IPSEC_QM_SA QMInfo,
    PHANDLE phNotifyHandle
    )
{
    PIKE_NOTIFY_CLIENT Client;

    if (phNotifyHandle == NULL) {
        return ERROR_INVALID_PARAMETER;
    }

    *phNotifyHandle = NULL;
    if (!IkeRunning) {
        return ERROR_NOT_READY;
    }

    Client = (PIKE_NOTIFY_CLIENT)LocalAlloc(LPTR, sizeof(IKE_NOTIFY_CLIENT));
    if (Client == NULL) {
        return ERROR_OUTOFMEMORY;
    }

    Client->ProcessId = dwClientProcessId;
    Client->Event = hClientEvent;
    Client->QMInfo = QMInfo;

    EnterCriticalSection(&IkeLock);
    Client->Next = IkeNotifyClients;
    IkeNotifyClients = Client;
    LeaveCriticalSection(&IkeLock);

    *phNotifyHandle = (HANDLE)Client;
    return ERROR_SUCCESS;
}

DWORD WINAPI
IKEQuerySpiChange (
    HANDLE hNotifyHandle,
    LPDWORD dwListCount,
    IPSEC_QM_SA **FilterSpiList
    )
{
    UNREFERENCED_PARAMETER(hNotifyHandle);

    if (dwListCount == NULL || FilterSpiList == NULL) {
        return ERROR_INVALID_PARAMETER;
    }

    //
    // No association is ever made here, so none has changed.
    //

    *dwListCount = 0;
    *FilterSpiList = NULL;
    return ERROR_SUCCESS;
}

DWORD WINAPI
IKECloseIKENotifyHandle (
    HANDLE hNotifyHandle
    )
{
    PIKE_NOTIFY_CLIENT *Link;
    PIKE_NOTIFY_CLIENT Client;
    DWORD Error = ERROR_INVALID_HANDLE;

    if (!IkeRunning) {
        return ERROR_INVALID_HANDLE;
    }

    EnterCriticalSection(&IkeLock);
    for (Link = &IkeNotifyClients; (Client = *Link) != NULL; Link = &Client->Next) {
        if ((HANDLE)Client == hNotifyHandle) {
            *Link = Client->Next;
            LocalFree(Client);
            Error = ERROR_SUCCESS;
            break;
        }
    }
    LeaveCriticalSection(&IkeLock);
    return Error;
}

DWORD WINAPI
IKEInterfaceChange (
    VOID
    )
{
    //
    // IKE would open its port (UDP 500) on the new addresses; nothing listens here.
    //

    return ERROR_SUCCESS;
}

DWORD WINAPI
IKEEnumMMs (
    IPSEC_MM_SA *MMTemplate,
    IPSEC_MM_SA **MMArray,
    LPDWORD pdwNumEntries,
    LPDWORD pdwTotalMMsAvailable,
    LPDWORD pdwEnumHandle,
    DWORD dwFlags
    )
{
    UNREFERENCED_PARAMETER(MMTemplate);
    UNREFERENCED_PARAMETER(pdwEnumHandle);
    UNREFERENCED_PARAMETER(dwFlags);

    if (MMArray == NULL || pdwNumEntries == NULL || pdwTotalMMsAvailable == NULL) {
        return ERROR_INVALID_PARAMETER;
    }

    *MMArray = NULL;
    *pdwNumEntries = 0;
    *pdwTotalMMsAvailable = 0;
    return ERROR_NO_DATA;
}

DWORD WINAPI
IKENotifyPolicyChange (
    GUID *pPolicyGuid,
    POLICY_GUID_TYPE GuidType
    )
{
    UNREFERENCED_PARAMETER(pPolicyGuid);
    UNREFERENCED_PARAMETER(GuidType);

    //
    // IKE would drop the associations made under the changed policy; there are none.
    //

    return ERROR_SUCCESS;
}

DWORD WINAPI
IKEAddSAs (
    PIPSEC_QM_OFFER pQMOffer,
    PIPSEC_QM_FILTER pQMFilter,
    HANDLE *hLarvalContext,
    DWORD dwInboundKeyMatLen,
    BYTE *InboundKeyMat,
    DWORD dwOutboundKeyMatLen,
    BYTE *OutboundKeyMat,
    BYTE *ContextInfo,
    DWORD dwFlags
    )
{
    UNREFERENCED_PARAMETER(pQMOffer);
    UNREFERENCED_PARAMETER(pQMFilter);
    UNREFERENCED_PARAMETER(hLarvalContext);
    UNREFERENCED_PARAMETER(dwInboundKeyMatLen);
    UNREFERENCED_PARAMETER(InboundKeyMat);
    UNREFERENCED_PARAMETER(dwOutboundKeyMatLen);
    UNREFERENCED_PARAMETER(OutboundKeyMat);
    UNREFERENCED_PARAMETER(ContextInfo);
    UNREFERENCED_PARAMETER(dwFlags);

    return ERROR_NOT_SUPPORTED;
}
