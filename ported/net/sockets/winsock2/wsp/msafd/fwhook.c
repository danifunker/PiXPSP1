/*
    fwhook.c: the firewall service is told of a socket that listens, for the PiXP Firewall.
    PiXP: written for the port.

    As in XP SP2, whose Winsock provider calls hnetcfg.dll (IcfConnect, IcfOpenDynamicFwPort): the firewall
    knows by it which program listens on a port, lets the port in when the program is an authorized
    application of the policy, and shows the program to its user when it is in no list. Told are a TCP
    socket when it starts to listen and a UDP socket when it is bound to a port of the program's choice; not
    a socket of another address family, nor one bound to the loopback address, which nothing outside reaches.
    A UDP socket that sends from a port the system chose needs no opening: the answers to what it sends
    belong to a session the firewall saw begin.

    hnetcfg.dll is loaded the first time, and the connection to the service (local RPC) is kept. When the
    service does not run the call fails at once and nothing else happens.
*/

#include "winsockp.h"

typedef DWORD (WINAPI *PICF_CONNECT)(HANDLE *Icf);
typedef DWORD (WINAPI *PICF_DISCONNECT)(HANDLE Icf);
typedef DWORD (WINAPI *PICF_OPEN)(HANDLE Icf, ULONG Protocol, ULONG Port, ULONG Address, ULONG *Cookie);
typedef DWORD (WINAPI *PICF_CLOSE)(HANDLE Icf, ULONG Cookie);

static PVOID SockFwIcf = NULL;          // the connection to the service
static PICF_OPEN SockFwOpen = NULL;
static PICF_CLOSE SockFwClose = NULL;
static LONG SockFwUnavailable = 0;      // hnetcfg.dll has no such exports: not tried again

static BOOLEAN
SockFwConnect(
    VOID
    )
{
    HMODULE module;
    PICF_CONNECT connect;
    PICF_DISCONNECT disconnect;
    HANDLE icf = NULL;

    if ( SockFwIcf != NULL ) {
        return TRUE;
    }
    if ( SockFwUnavailable ) {
        return FALSE;
    }

    module = LoadLibraryW( L"hnetcfg.dll" );
    if ( module == NULL ) {
        return FALSE;
    }

    connect = (PICF_CONNECT)GetProcAddress( module, "IcfConnect" );
    disconnect = (PICF_DISCONNECT)GetProcAddress( module, "IcfDisconnect" );
    SockFwOpen = (PICF_OPEN)GetProcAddress( module, "IcfOpenDynamicFwPortWithoutSocket" );
    SockFwClose = (PICF_CLOSE)GetProcAddress( module, "IcfCloseDynamicFwPort" );

    if ( connect == NULL || disconnect == NULL || SockFwOpen == NULL || SockFwClose == NULL ) {
        InterlockedExchange( &SockFwUnavailable, 1 );
        FreeLibrary( module );
        return FALSE;
    }

    if ( connect( &icf ) != NO_ERROR || icf == NULL ) {
        FreeLibrary( module );
        return FALSE;
    }

    //
    // Another thread may have come first: its connection is the one kept.
    // (The module stays loaded: it was loaded once more, which does no harm.)
    //

    if ( InterlockedCompareExchangePointer( &SockFwIcf, icf, NULL ) != NULL ) {
        disconnect( icf );
    }

    return TRUE;

} // SockFwConnect


VOID
SockFwOpenPort(
    IN PSOCKET_INFORMATION Socket
    )

/*++

Routine Description:

    Tells the firewall service that this socket listens on the port it is
    bound to. Called without the lock of the socket held, after a listen
    or a bind that succeeded.

--*/

{
    PSOCKADDR_IN address;
    ULONG protocol;
    ULONG cookie = 0;

    if ( Socket->FwCookie != 0
         || Socket->AddressFamily != AF_INET
         || Socket->LocalAddress == NULL
         || Socket->LocalAddressLength < sizeof(SOCKADDR_IN) ) {
        return;
    }

    if ( Socket->SocketType == SOCK_STREAM ) {
        protocol = IPPROTO_TCP;
    } else if ( Socket->SocketType == SOCK_DGRAM ) {
        protocol = IPPROTO_UDP;
    } else {
        return;
    }

    address = (PSOCKADDR_IN)Socket->LocalAddress;

    if ( address->sin_port == 0
         || *(PUCHAR)&address->sin_addr.s_addr == 127 ) {
        return;
    }

    if ( !SockFwConnect() ) {
        return;
    }

    if ( SockFwOpen(
             (HANDLE)SockFwIcf,
             protocol,
             ntohs( address->sin_port ),
             address->sin_addr.s_addr,
             &cookie
             ) == NO_ERROR ) {
        Socket->FwCookie = cookie;
    }

} // SockFwOpenPort


VOID
SockFwClosePort(
    IN ULONG Cookie
    )

/*++

Routine Description:

    Tells the firewall service that a socket it was told of is closed.

--*/

{
    if ( Cookie == 0 || SockFwIcf == NULL ) {
        return;
    }

    SockFwClose( (HANDLE)SockFwIcf, Cookie );

} // SockFwClosePort
