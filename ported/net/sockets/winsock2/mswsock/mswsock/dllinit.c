/*++

Module Name:

    dllinit.c

Abstract:

    The entry point of mswsock.dll as Windows XP has it: one DLL of what
    Windows 2000 has as three, each with an entry point named SockInitialize:

        mswsock.dll  the extensions of Winsock, ..\init.c
        msafd.dll    the service provider, ..\..\wsp\msafd\init.c, a library
                     here whose global names are set apart (msafdnam.h there)
        rnr20.dll    the name space provider, ..\rnrprov\init.c; it differs
                     from ..\init.c in that it frees the state of the provider
                     when the process detaches (RnR2Cleanup of ..\rnr2ops.c)

    The XP tree has none of the three; this file is the port's.

--*/

#include <nt.h>
#include <ntrtl.h>
#include <nturtl.h>
#include <windows.h>

BOOL
SockInitialize (
    IN PVOID DllHandle,
    IN ULONG Reason,
    IN PVOID Context OPTIONAL
    );

BOOL
Msafd_SockInitialize (
    IN PVOID DllHandle,
    IN ULONG Reason,
    IN PVOID Context OPTIONAL
    );

VOID
RnR2Cleanup (
    VOID
    );

BOOL
MswsockDllEntry (
    IN PVOID DllHandle,
    IN ULONG Reason,
    IN PVOID Context OPTIONAL
    )
{
    switch (Reason) {
    case DLL_PROCESS_ATTACH:
        if (!SockInitialize(DllHandle, Reason, Context)) {
            return FALSE;
        }

        if (!Msafd_SockInitialize(DllHandle, Reason, Context)) {
            SockInitialize(DllHandle, DLL_PROCESS_DETACH, Context);
            return FALSE;
        }

        return TRUE;

    case DLL_PROCESS_DETACH:

        //
        // (the provider first: it was the last to come up)
        //

        Msafd_SockInitialize(DllHandle, Reason, Context);
        RnR2Cleanup();
        SockInitialize(DllHandle, Reason, Context);
        return TRUE;

    default:
        Msafd_SockInitialize(DllHandle, Reason, Context);
        SockInitialize(DllHandle, Reason, Context);
        return TRUE;
    }
}
