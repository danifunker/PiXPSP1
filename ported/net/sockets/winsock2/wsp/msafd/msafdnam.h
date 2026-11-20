/*++

Module Name:

    msafdnam.h

Abstract:

    The service provider of Windows 2000, msafd.dll, is linked into mswsock.dll
    here, as Windows XP has it (..\..\mswsock\mswsock). The two were written as
    DLLs of their own and give some of their functions and variables the same
    names; this header, included in every source of the provider by its sources
    file, sets the provider's apart. The exports of the same name (AcceptEx,
    GetAcceptExSockaddrs, TransmitFile) remain those of mswsock.dll, which
    reach the provider's through its extension function pointers.

    The names are those the two libraries both define (their external symbols
    compared); the XP tree has neither source, and this file is the port's.

--*/

#ifndef _MSAFDNAM_
#define _MSAFDNAM_

#define SockInitialize              Msafd_SockInitialize
#define SockThreadInitialize        Msafd_SockThreadInitialize
#define SockLoadTransportList       Msafd_SockLoadTransportList
#define SockModuleHandle            Msafd_SockModuleHandle
#define SockPrivateHeap             Msafd_SockPrivateHeap
#define SockProcessTerminating      Msafd_SockProcessTerminating
#define SockHelperDllListHead       Msafd_SockHelperDllListHead
#define SockReceiveBufferWindow     Msafd_SockReceiveBufferWindow
#define SockSendBufferWindow        Msafd_SockSendBufferWindow

#define AcceptEx                    Msafd_AcceptEx
#define GetAcceptExSockaddrs        Msafd_GetAcceptExSockaddrs
#define TransmitFile                Msafd_TransmitFile

#endif // _MSAFDNAM_
