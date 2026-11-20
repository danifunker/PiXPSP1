/*++

Module Name:

    hostname.c

Abstract:

    This is the hostname command: it prints the name of the host as Windows
    Sockets gives it. The tree has no source of it; this one is written to
    the behaviour of the hostname.exe of XP SP1: the name on a line, the
    usage for any argument, and the refusal of -s (the name of a system is
    set elsewhere), with its message texts (localmsg.mc).

Environment:

    User mode, console.

--*/

#include <windows.h>
#include <winsock2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <io.h>
#include "localmsg.h"

static
VOID
PutMsg (
    IN INT Handle,
    IN DWORD Message,
    ...
    )
{
    va_list Arguments;
    PSTR Text;
    DWORD Length;

    va_start(Arguments, Message);
    Length = FormatMessageA(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_HMODULE,
                            NULL,
                            Message,
                            0,
                            (PSTR)&Text,
                            0,
                            &Arguments);

    va_end(Arguments);
    if (Length == 0) {
        return;
    }

    CharToOemBuffA(Text, Text, Length);
    _write(Handle, Text, Length);
    LocalFree(Text);
}

static
VOID
PutError (
    IN DWORD Message,
    IN DWORD Error
    )

/*++

Routine Description:

    This function writes a message and the text of a Windows Sockets error
    after it, "message: text".

--*/

{
    CHAR Text[256];
    DWORD Length;

    PutMsg(2, Message);
    Length = FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, Error, 0, Text, sizeof(Text), NULL);
    if (Length == 0) {
        Length = sprintf(Text, "%lu\r\n", Error);
    }

    CharToOemBuffA(Text, Text, Length);
    _write(2, ": ", 2);
    _write(2, Text, Length);
}

int
__cdecl
main (
    int argc,
    char **argv
    )
{
    WSADATA WsaData;
    CHAR Name[256];
    DWORD Error;

    if (argc > 1) {
        if ((argv[1][0] == '-' || argv[1][0] == '/') && (argv[1][1] == 's' || argv[1][1] == 'S')) {
            PutMsg(2, MSG_10004);

        } else {
            PutMsg(2, MSG_10000);
        }

        return 1;
    }

    Error = WSAStartup(MAKEWORD(1, 1), &WsaData);
    if (Error != 0) {
        PutError(MSG_10003, Error);
        return 1;
    }

    if (gethostname(Name, sizeof(Name)) != 0) {
        PutError(MSG_10002, WSAGetLastError());
        return 1;
    }

    CharToOemBuffA(Name, Name, strlen(Name));
    puts(Name);
    return 0;
}
