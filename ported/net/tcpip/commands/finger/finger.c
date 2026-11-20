/*++

Module Name:

    finger.c

Abstract:

    This is the finger command: it asks the Finger service of a host about
    a user, or about those logged on, and prints the answer. The tree has no
    source of it; this one is written to the behaviour of the finger.exe of
    XP SP1: "finger [-l] [user]@host ...", the name of the host in brackets
    before its answer, the long form asked with "/W ", and its message
    texts (localmsg.mc).

Environment:

    User mode, console.

--*/

#include <windows.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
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
    IN DWORD Message
    )

/*++

Routine Description:

    This function writes a message and, after it, the text of the last
    Windows Sockets error.

--*/

{
    DWORD Error = WSAGetLastError();
    CHAR Text[256];
    DWORD Length;

    PutMsg(2, Message);
    Length = FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, Error, 0, Text, sizeof(Text), NULL);
    if (Length == 0) {
        Length = sprintf(Text, "%lu\r\n", Error);
    }

    CharToOemBuffA(Text, Text, Length);
    _write(2, " ", 1);
    _write(2, Text, Length);
}

static
INT
Finger (
    IN PSTR Name,
    IN BOOL Long
    )

/*++

Routine Description:

    This function asks one host: Name is "user@host" or "@host".

--*/

{
    struct addrinfo Hints;
    struct addrinfo *Addresses;
    struct addrinfo *Each;
    SOCKET Socket = INVALID_SOCKET;
    PSTR Host;
    CHAR Buffer[512];
    INT Count;
    INT Index;
    INT Last = '\n';

    Host = strrchr(Name, '@');
    if (Host == NULL) {
        PutMsg(2, MSG_10001);
        return 1;
    }

    *Host++ = 0;
    RtlZeroMemory(&Hints, sizeof(Hints));
    Hints.ai_family = AF_INET;
    Hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(Host, "finger", &Hints, &Addresses) != 0 &&
        getaddrinfo(Host, "79", &Hints, &Addresses) != 0) {

        PutMsg(2, MSG_10000, Host);
        return 1;
    }

    PutMsg(1, MSG_10004, Host);
    for (Each = Addresses; Each != NULL; Each = Each->ai_next) {
        Socket = socket(Each->ai_family, Each->ai_socktype, Each->ai_protocol);
        if (Socket == INVALID_SOCKET) {
            PutError(MSG_10005);
            freeaddrinfo(Addresses);
            return 1;
        }

        if (connect(Socket, Each->ai_addr, (int)Each->ai_addrlen) == 0) {
            break;
        }

        if (Each->ai_next == NULL) {
            PutError(MSG_10007);
            closesocket(Socket);
            freeaddrinfo(Addresses);
            return 1;
        }

        closesocket(Socket);
    }

    freeaddrinfo(Addresses);

    //
    // The request: the user (none: those logged on), in the long form
    // after "/W ".
    //

    Count = sprintf(Buffer, "%s%.400s\r\n", Long ? "/W " : "", Name);
    if (send(Socket, Buffer, Count, 0) != Count) {
        PutError(MSG_10009);
        closesocket(Socket);
        return 1;
    }

    //
    // The answer, as text: a carriage return ends a line as a line feed
    // does (and one before a line feed is dropped), and what does not
    // print is not shown.
    //

    for (;;) {
        Count = recv(Socket, Buffer, sizeof(Buffer), 0);
        if (Count < 0) {
            PutError(MSG_10008);
            closesocket(Socket);
            return 1;
        }

        if (Count == 0) {
            break;
        }

        for (Index = 0; Index < Count; Index += 1) {
            INT Character = (unsigned char)Buffer[Index];

            if (Character == '\r') {
                Character = '\n';

            } else if (Character == '\n' && Last == '\r') {
                Last = '\n';
                continue;
            }

            if (Character == '\n' && Last == '\r' ) {
                continue;
            }

            Last = (unsigned char)Buffer[Index];
            if (isprint(Character) || isspace(Character)) {
                putchar(Character);
            }
        }
    }

    if (Last != '\n' && Last != '\r') {
        putchar('\n');
    }

    fflush(stdout);
    closesocket(Socket);
    return 0;
}

int
__cdecl
main (
    int argc,
    char **argv
    )
{
    WSADATA WsaData;
    BOOL Long = FALSE;
    INT Argument = 1;
    INT Result = 0;

    if (argc > 1 && (argv[1][0] == '-' || argv[1][0] == '/')) {
        if ((argv[1][1] != 'l' && argv[1][1] != 'L') || argv[1][2] != 0) {
            PutMsg(2, MSG_10001);
            return 1;
        }

        Long = TRUE;
        Argument = 2;
    }

    if (Argument >= argc) {
        PutMsg(2, MSG_10001);
        return 1;
    }

    if (WSAStartup(MAKEWORD(1, 1), &WsaData) != 0) {
        PutError(MSG_10010);
        return 1;
    }

    for (; Argument < argc; Argument += 1) {
        Result |= Finger(argv[Argument], Long);
    }

    return Result;
}
