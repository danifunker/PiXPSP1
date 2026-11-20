/*++

Module Name:

    tftp.c

Abstract:

    This is the tftp command: it gets a file from, or puts one to, a host
    that runs the Trivial File Transfer Protocol service (RFC 1350). The
    tree has no source of it; this one is written to the behaviour of the
    tftp.exe of XP SP1: "tftp [-i] host [GET | PUT] source [destination]",
    the text mode ("netascii") unless -i asks for the binary one ("octet"),
    "-" for the standard input or output, the line of statistics at the
    end, and its message texts (localmsg.mc).

Environment:

    User mode, console.

--*/

#include <windows.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <io.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/stat.h>
#include "localmsg.h"

//
// The protocol: the operations, the size of a block of data, and how long
// and how often an answer is waited for.
//

#define TFTP_RRQ    1
#define TFTP_WRQ    2
#define TFTP_DATA   3
#define TFTP_ACK    4
#define TFTP_ERROR  5

#define BLOCK_SIZE  512
#define PACKET_SIZE (BLOCK_SIZE + 4)
#define TIMEOUT_SECONDS 1
#define MAXIMUM_TIMEOUT 5
#define TOTAL_SECONDS 25

static PSTR ProgramName = "tftp";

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
INT
Exchange (
    IN SOCKET Socket,
    IN PCHAR Send,
    IN INT SendLength,
    IN OUT struct sockaddr_in *Peer,
    IN OUT PBOOL PeerKnown,
    OUT PCHAR Receive,
    IN USHORT Operation,
    IN USHORT Block
    )

/*++

Routine Description:

    This function sends a packet and waits for the answer to it: a packet
    of an operation and a block number, from the port the server answered
    the request from. The packet is sent again when no answer comes, the
    wait doubling, until the transfer has stood still too long.

Arguments:

    Socket - Supplies the socket.

    Send, SendLength - Supply the packet to send.

    Peer, PeerKnown - Supply the address of the server; its port is that of
        the first answer, kept from then on.

    Receive - Receives the answer (PACKET_SIZE bytes).

    Operation, Block - Supply what the answer must be.

Return Value:

    The length of the answer; -1 if none came (a message is written), -2 if
    the server answered with an error (written).

--*/

{
    INT Timeout = TIMEOUT_SECONDS;
    INT Waited = 0;

    for (;;) {
        fd_set Readable;
        struct timeval Time;
        struct sockaddr_in From;
        INT FromLength;
        INT Length;
        USHORT Op;
        USHORT Number;

        if (sendto(Socket, Send, SendLength, 0, (struct sockaddr *)Peer, sizeof(*Peer)) != SendLength) {
            PutMsg(2, MSG_10004);
            return -1;
        }

        for (;;) {
            FD_ZERO(&Readable);
            FD_SET(Socket, &Readable);
            Time.tv_sec = Timeout;
            Time.tv_usec = 0;
            if (select(0, &Readable, NULL, NULL, &Time) <= 0) {
                break;
            }

            FromLength = sizeof(From);
            Length = recvfrom(Socket, Receive, PACKET_SIZE, 0, (struct sockaddr *)&From, &FromLength);
            if (Length < 4) {
                continue;
            }

            if (*PeerKnown && From.sin_port != Peer->sin_port) {
                continue;
            }

            Op = ntohs(*(USHORT UNALIGNED *)Receive);
            Number = ntohs(*(USHORT UNALIGNED *)(Receive + 2));
            if (Op == TFTP_ERROR) {
                Receive[Length < PACKET_SIZE ? Length : PACKET_SIZE - 1] = 0;
                PutMsg(2, MSG_23, Receive + 4);
                return -2;
            }

            if (Op == Operation && Number == Block) {
                if (!*PeerKnown) {
                    Peer->sin_port = From.sin_port;
                    *PeerKnown = TRUE;
                }

                return Length;
            }
        }

        Waited += Timeout;
        if (Waited >= TOTAL_SECONDS) {
            PutMsg(2, MSG_4);
            return -1;
        }

        if (Timeout < MAXIMUM_TIMEOUT) {
            Timeout *= 2;
        }
    }
}

static
INT
MakeRequest (
    OUT PCHAR Packet,
    IN USHORT Operation,
    IN PSTR File,
    IN PSTR Mode
    )
{
    INT Length = 2;

    *(USHORT UNALIGNED *)Packet = htons(Operation);
    strcpy(Packet + Length, File);
    Length += (INT)strlen(File) + 1;
    strcpy(Packet + Length, Mode);
    Length += (INT)strlen(Mode) + 1;
    return Length;
}

static
VOID
PrintStatistics (
    IN ULONG Bytes,
    IN time_t Start
    )
{
    ULONG Seconds = (ULONG)(time(NULL) - Start);

    if (Seconds == 0) {
        Seconds = 1;
    }

    PutMsg(1, MSG_10013, Bytes, Seconds, Seconds == 1 ? "" : "s", Bytes / Seconds);
}

static
INT
Get (
    IN SOCKET Socket,
    IN struct sockaddr_in *Server,
    IN PSTR Remote,
    IN PSTR Local,
    IN BOOL Binary
    )

/*++

Routine Description:

    This function gets a file: the read request, then each block of data
    acknowledged as it comes, the last being the one that is not full. In
    the text mode a line ends CR LF on the network (and a CR alone is CR
    NUL); the file is written as text.

--*/

{
    CHAR Send[PACKET_SIZE];
    CHAR Receive[PACKET_SIZE];
    struct sockaddr_in Peer = *Server;
    BOOL PeerKnown = FALSE;
    FILE *File;
    INT SendLength;
    INT Length;
    INT Index;
    USHORT Block = 1;
    ULONG Bytes = 0;
    BOOL PendingReturn = FALSE;
    time_t Start = time(NULL);

    if (strcmp(Local, "-") == 0) {
        File = stdout;
        if (Binary) {
            _setmode(_fileno(stdout), _O_BINARY);
        }

    } else {
        File = fopen(Local, Binary ? "wb" : "w");
        if (File == NULL) {
            PutMsg(2, MSG_10003, ProgramName, Local);
            return 1;
        }
    }

    SendLength = MakeRequest(Send, TFTP_RRQ, Remote, Binary ? "octet" : "netascii");
    for (;;) {
        Length = Exchange(Socket, Send, SendLength, &Peer, &PeerKnown, Receive, TFTP_DATA, Block);
        if (Length < 0) {
            if (File != stdout) {
                fclose(File);
                _unlink(Local);
            }

            if (Length == -1) {
                PutMsg(2, MSG_10015, ProgramName);
            }

            return 1;
        }

        Length -= 4;
        Bytes += Length;
        if (Binary) {
            if (Length != 0 && fwrite(Receive + 4, 1, Length, File) != (size_t)Length) {
                PutMsg(2, MSG_10017);
                PutMsg(2, MSG_10015, ProgramName);
                return 1;
            }

        } else {
            for (Index = 0; Index < Length; Index += 1) {
                CHAR Character = Receive[4 + Index];

                if (PendingReturn) {
                    PendingReturn = FALSE;
                    if (Character == '\n') {
                        putc('\n', File);
                        continue;
                    }

                    putc('\r', File);
                    if (Character == 0) {
                        continue;
                    }
                }

                if (Character == '\r') {
                    PendingReturn = TRUE;

                } else {
                    putc(Character, File);
                }
            }
        }

        //
        // The acknowledgement: the request for the next block, or the last
        // word of the transfer.
        //

        *(USHORT UNALIGNED *)Send = htons(TFTP_ACK);
        *(USHORT UNALIGNED *)(Send + 2) = htons(Block);
        SendLength = 4;
        if (Length < BLOCK_SIZE) {
            sendto(Socket, Send, SendLength, 0, (struct sockaddr *)&Peer, sizeof(Peer));
            break;
        }

        Block += 1;
    }

    if (File != stdout) {
        fclose(File);

    } else {
        fflush(File);
    }

    PrintStatistics(Bytes, Start);
    return 0;
}

static
INT
Put (
    IN SOCKET Socket,
    IN struct sockaddr_in *Server,
    IN PSTR Local,
    IN PSTR Remote,
    IN BOOL Binary
    )

/*++

Routine Description:

    This function puts a file: the write request, then each block of data
    when the one before it is acknowledged, the last being one that is not
    full (an empty one, after a file of whole blocks).

--*/

{
    CHAR Send[PACKET_SIZE];
    CHAR Receive[PACKET_SIZE];
    struct sockaddr_in Peer = *Server;
    BOOL PeerKnown = FALSE;
    struct _stat Status;
    FILE *File;
    INT SendLength;
    INT Length;
    USHORT Block = 0;
    ULONG Bytes = 0;
    INT Pending = -1;
    time_t Start = time(NULL);

    if (strcmp(Local, "-") == 0) {
        File = stdin;
        if (Binary) {
            _setmode(_fileno(stdin), _O_BINARY);
        }

    } else {
        if (_stat(Local, &Status) == 0 && (Status.st_mode & _S_IFDIR)) {
            PutMsg(2, MSG_10007, ProgramName, Local);
            return 1;
        }

        File = fopen(Local, Binary ? "rb" : "r");
        if (File == NULL) {
            PutMsg(2, MSG_10002, ProgramName, Local);
            return 1;
        }
    }

    SendLength = MakeRequest(Send, TFTP_WRQ, Remote, Binary ? "octet" : "netascii");
    for (;;) {
        Length = Exchange(Socket, Send, SendLength, &Peer, &PeerKnown, Receive, TFTP_ACK, Block);
        if (Length < 0) {
            if (Length == -1) {
                PutMsg(2, MSG_10015, ProgramName);
            }

            if (File != stdin) {
                fclose(File);
            }

            return 1;
        }

        if (Block != 0 && SendLength - 4 < BLOCK_SIZE) {
            break;
        }

        //
        // The next block: the bytes of the file, or in the text mode its
        // characters with a line end as CR LF and a CR as CR NUL.
        //

        Block += 1;
        *(USHORT UNALIGNED *)Send = htons(TFTP_DATA);
        *(USHORT UNALIGNED *)(Send + 2) = htons(Block);
        Length = 0;
        if (Binary) {
            Length = (INT)fread(Send + 4, 1, BLOCK_SIZE, File);

        } else {
            while (Length < BLOCK_SIZE) {
                INT Character;

                if (Pending >= 0) {
                    Send[4 + Length++] = (CHAR)Pending;
                    Pending = -1;
                    continue;
                }

                Character = getc(File);
                if (Character == EOF) {
                    break;
                }

                if (Character == '\n') {
                    Send[4 + Length++] = '\r';
                    Pending = '\n';

                } else if (Character == '\r') {
                    Send[4 + Length++] = '\r';
                    Pending = 0;

                } else {
                    Send[4 + Length++] = (CHAR)Character;
                }
            }
        }

        if (ferror(File)) {
            PutMsg(2, MSG_10019);
            PutMsg(2, MSG_10015, ProgramName);
            return 1;
        }

        Bytes += Length;
        SendLength = Length + 4;
    }

    if (File != stdin) {
        fclose(File);
    }

    PrintStatistics(Bytes, Start);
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
    struct addrinfo Hints;
    struct addrinfo *Addresses;
    struct sockaddr_in Server;
    struct sockaddr_in Local;
    SOCKET Socket;
    BOOL Binary = FALSE;
    BOOL IsPut;
    INT Argument = 1;
    PSTR Host;
    PSTR Source;
    PSTR Destination;
    INT Result;

    if (Argument < argc && (_stricmp(argv[Argument], "-i") == 0 || _stricmp(argv[Argument], "/i") == 0)) {
        Binary = TRUE;
        Argument += 1;
    }

    if (argc - Argument < 3 || argc - Argument > 4) {
        PutMsg(2, MSG_10005);
        return 1;
    }

    Host = argv[Argument];
    if (_stricmp(argv[Argument + 1], "get") == 0) {
        IsPut = FALSE;

    } else if (_stricmp(argv[Argument + 1], "put") == 0) {
        IsPut = TRUE;

    } else {
        PutMsg(2, MSG_10005);
        return 1;
    }

    //
    // (the destination is the name of the source unless one is given)
    //

    Source = argv[Argument + 2];
    Destination = argc - Argument == 4 ? argv[Argument + 3] : Source;
    if (WSAStartup(MAKEWORD(1, 1), &WsaData) != 0) {
        PutMsg(2, MSG_10020);
        return 1;
    }

    RtlZeroMemory(&Hints, sizeof(Hints));
    Hints.ai_family = AF_INET;
    Hints.ai_socktype = SOCK_DGRAM;
    if (getaddrinfo(Host, "69", &Hints, &Addresses) != 0) {
        PutMsg(2, MSG_10001, ProgramName, Host);
        return 1;
    }

    Server = *(struct sockaddr_in *)Addresses->ai_addr;
    freeaddrinfo(Addresses);
    Socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    RtlZeroMemory(&Local, sizeof(Local));
    Local.sin_family = AF_INET;
    if (Socket == INVALID_SOCKET || bind(Socket, (struct sockaddr *)&Local, sizeof(Local)) != 0) {
        PutMsg(2, MSG_10004);
        return 1;
    }

    Result = IsPut ? Put(Socket, &Server, Source, Destination, Binary) : Get(Socket, &Server, Source, Destination, Binary);
    closesocket(Socket);
    return Result;
}
