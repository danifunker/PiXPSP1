/*++

Module Name:

    nslookup.c

Abstract:

    This is the nslookup command: it asks a name server about a name, once
    from the command line or command after command, and prints the records
    of the answer. The tree has no source of it (that of XP SP1 is the
    nslookup of BIND 4 with Windows Sockets); this one is written to the
    behaviour of the nslookup.exe of XP SP1: its command line, its commands
    and "set" options, the layout of what it prints and its message texts
    (localmsg.mc, and the formats that one has as strings).

    It makes its queries itself, over UDP (TCP with "set vc", or when an
    answer is truncated), to the server it is told or the first name server
    of the system (GetNetworkParams).

    Not in this one: "ls" (the transfer of a zone), "view" and "finger",
    the search list ("srchlist": the default domain alone is appended), and
    the "d2" level of debugging.

Environment:

    User mode, console.

--*/

#include <windows.h>
#include <winsock2.h>
#include <iphlpapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <io.h>
#include "localmsg.h"

//
// The record types and classes of the protocol.
//

#define T_A         1
#define T_NS        2
#define T_CNAME     5
#define T_SOA       6
#define T_MB        7
#define T_MG        8
#define T_MR        9
#define T_NULL      10
#define T_WKS       11
#define T_PTR       12
#define T_HINFO     13
#define T_MINFO     14
#define T_MX        15
#define T_TXT       16
#define T_RP        17
#define T_AFSDB     18
#define T_AAAA      28
#define T_SRV       33
#define T_AXFR      252
#define T_ANY       255

#define C_IN        1
#define C_ANY       255

#define DNS_PORT    53
#define PACKET_SIZE 4096
#define NAME_SIZE   256

static const struct { PCSTR Name; USHORT Type; } TypeNames[] = {
    { "A", T_A }, { "NS", T_NS }, { "CNAME", T_CNAME }, { "SOA", T_SOA }, { "MB", T_MB }, { "MG", T_MG },
    { "MR", T_MR }, { "NULL", T_NULL }, { "WKS", T_WKS }, { "PTR", T_PTR }, { "HINFO", T_HINFO },
    { "MINFO", T_MINFO }, { "MX", T_MX }, { "TXT", T_TXT }, { "RP", T_RP }, { "AFSDB", T_AFSDB },
    { "AAAA", T_AAAA }, { "SRV", T_SRV }, { "AXFR", T_AXFR }, { "ANY", T_ANY }
};

//
// The options ("set"), and the servers.
//

static BOOL OptDebug = FALSE;
static BOOL OptD2 = FALSE;
static BOOL OptDefname = TRUE;
static BOOL OptSearch = TRUE;
static BOOL OptRecurse = TRUE;
static BOOL OptVc = FALSE;
static BOOL OptIgnoreTc = FALSE;
static BOOL OptMsXfr = TRUE;
static ULONG OptIxfrVersion = 1;
static USHORT OptPort = DNS_PORT;
static USHORT OptType = T_A;
static USHORT OptClass = C_IN;
static ULONG OptTimeout = 2;
static ULONG OptRetry = 1;
static CHAR OptRoot[NAME_SIZE] = "A.ROOT-SERVERS.NET.";
static CHAR OptDomain[NAME_SIZE] = "";

static ULONG ServerAddress;
static CHAR ServerName[NAME_SIZE] = "UnKnown";
static ULONG InitialAddress;
static CHAR InitialName[NAME_SIZE] = "UnKnown";
static USHORT NextId = 1;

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

    fflush(stdout);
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
PSTR
MessageText (
    IN DWORD Message,
    OUT PSTR Buffer,
    IN DWORD Size,
    ...
    )
{
    va_list Arguments;

    va_start(Arguments, Size);
    if (FormatMessageA(FORMAT_MESSAGE_FROM_HMODULE, NULL, Message, 0, Buffer, Size, &Arguments) == 0) {
        Buffer[0] = 0;
    }

    va_end(Arguments);
    return Buffer;
}

static
PCSTR
TypeName (
    IN USHORT Type
    )
{
    static CHAR Number[16];
    ULONG Index;

    for (Index = 0; Index < sizeof(TypeNames) / sizeof(TypeNames[0]); Index += 1) {
        if (TypeNames[Index].Type == Type) {
            return TypeNames[Index].Name;
        }
    }

    sprintf(Number, "%u", Type);
    return Number;
}

static
PSTR
RcodeText (
    IN INT Rcode,
    OUT PSTR Buffer,
    IN DWORD Size
    )

/*++

Routine Description:

    This function gives the text of the result of a query: a response code
    of the protocol, or -1 for no answer in time and -2 for no records of
    the type asked for.

--*/

{
    DWORD Message;

    switch (Rcode) {
    case 0: Message = MSG_66; break;
    case 1: Message = MSG_67; break;
    case 2: Message = MSG_68; break;
    case 3: Message = MSG_69; break;
    case 4: Message = MSG_70; break;
    case 5: Message = MSG_71; break;
    case -1: Message = MSG_73; break;
    case -2: Message = MSG_74; break;
    case -3: Message = MSG_77; break;
    default: Message = MSG_75; break;
    }

    return MessageText(Message, Buffer, Size);
}

static
PSTR
TimeText (
    IN ULONG Seconds,
    OUT PSTR Buffer
    )

/*++

Routine Description:

    This function gives a number of seconds as days, hours, minutes and
    seconds, "1 day 2 hours".

--*/

{
    static const struct { ULONG Unit; DWORD One; DWORD Many; } Units[] = {
        { 86400, MSG_195, MSG_196 }, { 3600, MSG_197, MSG_198 }, { 60, MSG_199, MSG_200 }, { 1, MSG_201, MSG_202 }
    };

    CHAR Part[64];
    ULONG Index;

    Buffer[0] = 0;
    if (Seconds == 0) {
        return MessageText(MSG_194, Buffer, 64);
    }

    for (Index = 0; Index < 4; Index += 1) {
        ULONG Count = Seconds / Units[Index].Unit;

        Seconds %= Units[Index].Unit;
        if (Count != 0) {
            if (Buffer[0] != 0) {
                strcat(Buffer, " ");
            }

            strcat(Buffer, MessageText(Count == 1 ? Units[Index].One : Units[Index].Many, Part, sizeof(Part), Count));
        }
    }

    return Buffer;
}

static
INT
PutName (
    OUT PUCHAR Packet,
    IN PCSTR Name
    )

/*++

Routine Description:

    This function writes a name as the labels of a query.

Return Value:

    The length written, or -1 for a name that cannot be one.

--*/

{
    INT Length = 0;

    while (*Name != 0) {
        PCSTR Dot = strchr(Name, '.');
        size_t Label = Dot != NULL ? (size_t)(Dot - Name) : strlen(Name);

        if (Label == 0 || Label > 63 || Length + Label + 2 > NAME_SIZE) {
            return -1;
        }

        Packet[Length++] = (UCHAR)Label;
        memcpy(Packet + Length, Name, Label);
        Length += (INT)Label;
        Name += Label;
        if (*Name == '.') {
            Name += 1;
        }
    }

    Packet[Length++] = 0;
    return Length;
}

static
INT
GetName (
    IN PUCHAR Packet,
    IN INT PacketLength,
    IN INT Offset,
    OUT PSTR Name
    )

/*++

Routine Description:

    This function reads a name of an answer, following the pointers that
    compress it.

Return Value:

    The offset after the name where it stands in the packet, or -1.

--*/

{
    INT End = -1;
    INT Length = 0;
    INT Jumps = 0;

    Name[0] = 0;
    for (;;) {
        UCHAR Count;

        if (Offset >= PacketLength) {
            return -1;
        }

        Count = Packet[Offset];
        if ((Count & 0xc0) == 0xc0) {
            if (Offset + 1 >= PacketLength || ++Jumps > 64) {
                return -1;
            }

            if (End < 0) {
                End = Offset + 2;
            }

            Offset = ((Count & 0x3f) << 8) | Packet[Offset + 1];
            continue;
        }

        Offset += 1;
        if (Count == 0) {
            break;
        }

        if (Offset + Count > PacketLength || Length + Count + 2 > NAME_SIZE) {
            return -1;
        }

        if (Length != 0) {
            Name[Length++] = '.';
        }

        memcpy(Name + Length, Packet + Offset, Count);
        Length += Count;
        Name[Length] = 0;
        Offset += Count;
    }

    return End >= 0 ? End : Offset;
}

static
INT
Query (
    IN ULONG Server,
    IN PCSTR Name,
    IN USHORT Type,
    OUT PUCHAR Answer
    )

/*++

Routine Description:

    This function asks a server one question and waits for the answer: over
    UDP, sent again when none comes (the wait doubling), or over TCP if that
    is asked for or the answer over UDP is truncated.

Return Value:

    The length of the answer, or -1 for none in time, -4 for a name that
    cannot be asked about.

--*/

{
    UCHAR Packet[512];
    struct sockaddr_in To;
    USHORT Id = NextId++;
    INT Length;
    INT NameLength;
    ULONG Attempt;
    ULONG Timeout = OptTimeout;
    BOOL Tcp = OptVc;

    RtlZeroMemory(Packet, 12);
    Packet[0] = (UCHAR)(Id >> 8);
    Packet[1] = (UCHAR)Id;
    Packet[2] = OptRecurse ? 1 : 0;
    Packet[5] = 1;
    NameLength = PutName(Packet + 12, Name);
    if (NameLength < 0) {
        return -4;
    }

    Length = 12 + NameLength;
    Packet[Length++] = (UCHAR)(Type >> 8);
    Packet[Length++] = (UCHAR)Type;
    Packet[Length++] = (UCHAR)(OptClass >> 8);
    Packet[Length++] = (UCHAR)OptClass;
    RtlZeroMemory(&To, sizeof(To));
    To.sin_family = AF_INET;
    To.sin_port = htons(OptPort);
    To.sin_addr.s_addr = Server;

    for (Attempt = 0; Attempt <= OptRetry; Attempt += 1) {
        SOCKET Socket;
        fd_set Readable;
        struct timeval Time;
        INT Received = -1;

        if (Tcp) {
            UCHAR Prefix[2];
            INT Have = 0;
            INT Want;

            Socket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
            if (Socket == INVALID_SOCKET || connect(Socket, (struct sockaddr *)&To, sizeof(To)) != 0) {
                closesocket(Socket);
                continue;
            }

            Prefix[0] = (UCHAR)(Length >> 8);
            Prefix[1] = (UCHAR)Length;
            send(Socket, (PCHAR)Prefix, 2, 0);
            send(Socket, (PCHAR)Packet, Length, 0);
            if (recv(Socket, (PCHAR)Prefix, 2, 0) == 2) {
                Want = (Prefix[0] << 8) | Prefix[1];
                if (Want > PACKET_SIZE) {
                    Want = PACKET_SIZE;
                }

                while (Have < Want) {
                    INT Count = recv(Socket, (PCHAR)Answer + Have, Want - Have, 0);

                    if (Count <= 0) {
                        break;
                    }

                    Have += Count;
                }

                if (Have == Want) {
                    Received = Have;
                }
            }

            closesocket(Socket);
            if (Received >= 12) {
                return Received;
            }

            continue;
        }

        Socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (Socket == INVALID_SOCKET) {
            continue;
        }

        if (sendto(Socket, (PCHAR)Packet, Length, 0, (struct sockaddr *)&To, sizeof(To)) == Length) {
            for (;;) {
                FD_ZERO(&Readable);
                FD_SET(Socket, &Readable);
                Time.tv_sec = Timeout;
                Time.tv_usec = 0;
                if (select(0, &Readable, NULL, NULL, &Time) <= 0) {
                    break;
                }

                Received = recv(Socket, (PCHAR)Answer, PACKET_SIZE, 0);
                if (Received >= 12 && Answer[0] == Packet[0] && Answer[1] == Packet[1]) {
                    break;
                }

                Received = -1;
            }
        }

        closesocket(Socket);
        if (Received >= 12) {
            if ((Answer[2] & 2) != 0 && !OptIgnoreTc) {

                //
                // (truncated: once more, over a connection)
                //

                Tcp = TRUE;
                Attempt -= 1;
                continue;
            }

            return Received;
        }

        Timeout *= 2;
    }

    return -1;
}

static
VOID
PrintHeader (
    IN PUCHAR Packet
    )

/*++

Routine Description:

    This function prints the header of an answer, for "set debug".

--*/

{
    static const PCSTR Opcodes[] = { "QUERY", "IQUERY", "STATUS" };
    static const PCSTR Rcodes[] = { "NOERROR", "FORMERR", "SERVFAIL", "NXDOMAIN", "NOTIMP", "REFUSED" };
    ULONG Opcode = (Packet[2] >> 3) & 15;
    ULONG Rcode = Packet[3] & 15;

    printf("------------\nGot answer:\n    HEADER:\n");
    printf("\topcode = %s", Opcode < 3 ? Opcodes[Opcode] : "?");
    printf(", id = %d", (Packet[0] << 8) | Packet[1]);
    printf(", rcode = %s\n", Rcode < 6 ? Rcodes[Rcode] : "?");
    printf("\theader flags:  %s%s%s%s%s\n",
           (Packet[2] & 0x80) ? "response" : "query",
           (Packet[2] & 4) ? ", auth. answer" : "",
           (Packet[2] & 2) ? ", truncation" : "",
           (Packet[2] & 1) ? ", want recursion" : "",
           (Packet[3] & 0x80) ? ", recursion avail." : "");

    printf("\tquestions = %d", (Packet[4] << 8) | Packet[5]);
    printf(",  answers = %d", (Packet[6] << 8) | Packet[7]);
    printf(",  authority records = %d", (Packet[8] << 8) | Packet[9]);
    printf(",  additional = %d\n\n------------\n", (Packet[10] << 8) | Packet[11]);
}

static
INT
PrintRecord (
    IN PUCHAR Packet,
    IN INT Length,
    IN INT Offset,
    IN BOOL Print
    )

/*++

Routine Description:

    This function prints a resource record of an answer, as that nslookup
    prints one: the name, then what the type holds.

Return Value:

    The offset after the record, or -1.

--*/

{
    CHAR Name[NAME_SIZE];
    CHAR Other[NAME_SIZE];
    CHAR Time[96];
    USHORT Type;
    USHORT Class;
    USHORT DataLength;
    PUCHAR Data;
    INT DataOffset;
    struct in_addr In;

    Offset = GetName(Packet, Length, Offset, Name);
    if (Offset < 0 || Offset + 10 > Length) {
        return -1;
    }

    Type = (USHORT)((Packet[Offset] << 8) | Packet[Offset + 1]);
    Class = (USHORT)((Packet[Offset + 2] << 8) | Packet[Offset + 3]);
    DataLength = (USHORT)((Packet[Offset + 8] << 8) | Packet[Offset + 9]);
    DataOffset = Offset + 10;
    if (DataOffset + DataLength > Length) {
        return -1;
    }

    Data = Packet + DataOffset;
    if (!Print) {
        return DataOffset + DataLength;
    }

    printf("%s", Name[0] != 0 ? Name : ".");
    switch (Type) {
    case T_A:
        if (DataLength == 4 && Class == C_IN) {
            memcpy(&In, Data, 4);
            printf("\tinternet address = %s\n", inet_ntoa(In));

        } else {
            printf("\taddress, class = %d, len = %d\n", Class, DataLength);
        }

        break;

    case T_AAAA:
        if (DataLength == 16) {
            CHAR Text[48];
            PSTR Out = Text;
            ULONG Index;

            for (Index = 0; Index < 16; Index += 2) {
                Out += sprintf(Out, Index == 0 ? "%x" : ":%x", (Data[Index] << 8) | Data[Index + 1]);
            }

            printf("\tAAAA IPv6 address = %s\n", Text);
        }

        break;

    case T_NS:
        GetName(Packet, Length, DataOffset, Other);
        printf("\tnameserver = %s\n", Other);
        break;

    case T_CNAME:
        GetName(Packet, Length, DataOffset, Other);
        printf("\tcanonical name = %s\n", Other);
        break;

    case T_PTR:
        GetName(Packet, Length, DataOffset, Other);
        printf("\tname = %s\n", Other);
        break;

    case T_MB:
        GetName(Packet, Length, DataOffset, Other);
        printf("\tmail box = %s\n", Other);
        break;

    case T_MG:
        GetName(Packet, Length, DataOffset, Other);
        printf("\tmail group member = %s\n", Other);
        break;

    case T_MR:
        GetName(Packet, Length, DataOffset, Other);
        printf("\tmailbox rename = %s\n", Other);
        break;

    case T_MX:
        if (DataLength > 2) {
            GetName(Packet, Length, DataOffset + 2, Other);
            printf("\tMX preference = %u, mail exchanger = %s\n", (Data[0] << 8) | Data[1], Other);
        }

        break;

    case T_AFSDB:
        if (DataLength > 2) {
            GetName(Packet, Length, DataOffset + 2, Other);
            printf("\tAFSDB subtype = %d, AFS db server = %s\n", (Data[0] << 8) | Data[1], Other);
        }

        break;

    case T_SRV:
        if (DataLength > 6) {
            GetName(Packet, Length, DataOffset + 6, Other);
            printf("\tSRV service location:\n\t  priority       = %d\n\t  weight         = %d\n\t  port           = %d\n\t  svr hostname   = %s\n",
                   (Data[0] << 8) | Data[1], (Data[2] << 8) | Data[3], (Data[4] << 8) | Data[5], Other);
        }

        break;

    case T_HINFO:
        if (DataLength >= 2 && 1 + Data[0] < DataLength) {
            printf("\tHINFO CPU = %.*s", Data[0], Data + 1);
            printf("\tOS = %.*s\n", Data[1 + Data[0]], Data + 2 + Data[0]);
        }

        break;

    case T_TXT:
        {
            INT At = 0;

            printf("\ttext =\n\n");
            while (At < DataLength && At + 1 + Data[At] <= DataLength) {
                printf("\t\"%.*s\"\n", Data[At], Data + At + 1);
                At += 1 + Data[At];
            }
        }

        break;

    case T_SOA:
        {
            INT At;
            ULONG Values[5];
            ULONG Index;

            At = GetName(Packet, Length, DataOffset, Other);
            printf("\n\tprimary name server = %s\n", Other);
            if (At < 0) {
                break;
            }

            At = GetName(Packet, Length, At, Other);
            printf("\tresponsible mail addr = %s\n", Other);
            if (At < 0 || At + 20 > Length) {
                break;
            }

            for (Index = 0; Index < 5; Index += 1) {
                Values[Index] = ((ULONG)Packet[At] << 24) | (Packet[At + 1] << 16) | (Packet[At + 2] << 8) | Packet[At + 3];
                At += 4;
            }

            printf("\tserial  = %lu\n", Values[0]);
            printf("\trefresh = %lu (%s)\n", Values[1], TimeText(Values[1], Time));
            printf("\tretry   = %lu (%s)\n", Values[2], TimeText(Values[2], Time));
            printf("\texpire  = %lu (%s)\n", Values[3], TimeText(Values[3], Time));
            printf("\tdefault TTL = %lu (%s)\n", Values[4], TimeText(Values[4], Time));
        }

        break;

    case T_NULL:
        printf("\tNULL (dlen %d)\n", DataLength);
        break;

    default:
        printf("\t??? unknown type %d ???\n", Type);
        break;
    }

    return DataOffset + DataLength;
}

static
BOOL
ReverseName (
    IN PCSTR Text,
    OUT PSTR Name
    )

/*++

Routine Description:

    This function makes of an address in dotted form the name its pointer
    record is under.

--*/

{
    ULONG A, B, C, D;
    CHAR Extra;

    if (sscanf(Text, "%lu.%lu.%lu.%lu%c", &A, &B, &C, &D, &Extra) != 4 || A > 255 || B > 255 || C > 255 || D > 255) {
        return FALSE;
    }

    sprintf(Name, "%lu.%lu.%lu.%lu.in-addr.arpa.", D, C, B, A);
    return TRUE;
}

static
INT
Ask (
    IN ULONG Server,
    IN PCSTR Host,
    IN USHORT Type,
    OUT PUCHAR Answer,
    OUT PINT Rcode
    )

/*++

Routine Description:

    This function asks about a host: a name with no dot in it under the
    default domain first, if there is one ("set defname"), then as it is.

Return Value:

    The length of the answer (Rcode: its response code), or a negative
    result as Query gives it.

--*/

{
    CHAR Name[2 * NAME_SIZE];
    INT Length = -1;

    *Rcode = -1;
    if (OptDefname && OptDomain[0] != 0 && strchr(Host, '.') == NULL && strlen(Host) + strlen(OptDomain) + 2 < NAME_SIZE) {
        sprintf(Name, "%s.%s", Host, OptDomain);
        Length = Query(Server, Name, Type, Answer);
        if (Length >= 12) {
            *Rcode = Answer[3] & 15;
            if (*Rcode == 0 && ((Answer[6] << 8) | Answer[7]) != 0) {
                return Length;
            }
        }
    }

    Length = Query(Server, Host, Type, Answer);
    if (Length >= 12) {
        *Rcode = Answer[3] & 15;
    }

    return Length;
}

static
BOOL
ResolveAddress (
    IN ULONG Server,
    IN PCSTR Host,
    OUT PULONG Address,
    OUT PSTR Name,
    OUT PINT Rcode
    )

/*++

Routine Description:

    This function finds the address of a host (a server to be): the address
    itself if it is written as one, else the first address record of the
    answer of a server.

--*/

{
    static UCHAR Answer[PACKET_SIZE];
    CHAR Owner[NAME_SIZE];
    INT Length;
    INT Offset;
    ULONG Count;
    ULONG Index;

    *Rcode = 0;
    *Address = inet_addr(Host);
    if (*Address != INADDR_NONE && strspn(Host, "0123456789.") == strlen(Host)) {
        strcpy(Name, Host);
        return TRUE;
    }

    Length = Ask(Server, Host, T_A, Answer, Rcode);
    if (Length < 12 || *Rcode != 0) {
        return FALSE;
    }

    Offset = GetName(Answer, Length, 12, Owner);
    if (Offset < 0) {
        return FALSE;
    }

    Offset += 4;
    Count = (Answer[6] << 8) | Answer[7];
    for (Index = 0; Index < Count; Index += 1) {
        INT At = GetName(Answer, Length, Offset, Owner);

        if (At < 0 || At + 10 > Length) {
            break;
        }

        if (((Answer[At] << 8) | Answer[At + 1]) == T_A && ((Answer[At + 8] << 8) | Answer[At + 9]) == 4) {
            memcpy(Address, Answer + At + 10, 4);
            strcpy(Name, Owner);
            return TRUE;
        }

        Offset = At + 10 + ((Answer[At + 8] << 8) | Answer[At + 9]);
    }

    *Rcode = -2;
    return FALSE;
}

static
VOID
NameOfAddress (
    IN ULONG Server,
    IN ULONG Address,
    OUT PSTR Name
    )

/*++

Routine Description:

    This function finds the name of a server by its address (its pointer
    record); "UnKnown" where there is none.

--*/

{
    static UCHAR Answer[PACKET_SIZE];
    CHAR Reverse[64];
    CHAR Owner[NAME_SIZE];
    struct in_addr In;
    INT Length;
    INT Offset;
    INT Rcode;

    strcpy(Name, "UnKnown");
    In.s_addr = Address;
    if (!ReverseName(inet_ntoa(In), Reverse)) {
        return;
    }

    Length = Query(Server, Reverse, T_PTR, Answer);
    Rcode = Length >= 12 ? (Answer[3] & 15) : -1;
    if (Length >= 12 && Rcode == 0 && ((Answer[6] << 8) | Answer[7]) != 0) {
        Offset = GetName(Answer, Length, 12, Owner);
        if (Offset >= 0) {
            Offset = GetName(Answer, Length, Offset + 4, Owner);
            if (Offset >= 0 && Offset + 10 <= Length && ((Answer[Offset] << 8) | Answer[Offset + 1]) == T_PTR &&
                GetName(Answer, Length, Offset + 10, Owner) >= 0) {

                strcpy(Name, Owner);
                return;
            }
        }
    }

    {
        CHAR Text[64];

        PutMsg(2, MSG_44, inet_ntoa(In), RcodeText(Rcode < 0 ? -1 : (Rcode == 0 ? -2 : Rcode), Text, sizeof(Text)));
    }
}

static
VOID
PrintServer (
    IN DWORD Label,
    IN PCSTR Name,
    IN ULONG Address
    )
{
    struct in_addr In;

    In.s_addr = Address;
    PutMsg(1, Label);
    printf("  %s", Name);
    PutMsg(1, MSG_61);
    printf("  %s\n\n", inet_ntoa(In));
    fflush(stdout);
}

static
INT
Lookup (
    IN PCSTR Host,
    IN ULONG Server,
    IN PCSTR ServerNameText
    )

/*++

Routine Description:

    This function looks a host up and prints the answer: the name with its
    addresses and aliases for an address query, the records one by one for
    another.

--*/

{
    static UCHAR Answer[PACKET_SIZE];
    CHAR Name[NAME_SIZE];
    CHAR Text[96];
    USHORT Type = OptType;
    INT Length;
    INT Rcode;
    INT Offset;
    ULONG Answers;
    ULONG Authority;
    ULONG Additional;
    ULONG Index;

    PrintServer(MSG_56, ServerNameText, Server);

    //
    // (an address asked about as a host is the question for its name)
    //

    if ((Type == T_A || Type == T_PTR) && ReverseName(Host, Name)) {
        Type = T_PTR;
        Host = Name;
    }

    Length = Ask(Server, Host, Type, Answer, &Rcode);
    if (Length < 12) {
        if (Length == -4) {
            PutMsg(2, MSG_49, Host);

        } else {
            PutMsg(2, MSG_54, ServerNameText);
        }

        return 1;
    }

    if (OptDebug) {
        PrintHeader(Answer);
    }

    Answers = (Answer[6] << 8) | Answer[7];
    Authority = (Answer[8] << 8) | Answer[9];
    Additional = (Answer[10] << 8) | Answer[11];
    if (Rcode != 0) {
        PutMsg(2, MSG_55, ServerNameText, Host, RcodeText(Rcode, Text, sizeof(Text)));
        return 1;
    }

    Offset = GetName(Answer, Length, 12, Name);
    if (Offset < 0) {
        return 1;
    }

    Offset += 4;
    if (Answers == 0) {

        //
        // No record of the type: the start of authority of the zone, if
        // the server gave it, says there is none.
        //

        if (Type == T_A) {
            PutMsg(2, MSG_53, MessageText(MSG_79, Text, sizeof(Text)), TypeName(Type), Host);
            PutMsg(2, MSG_55, ServerNameText, Host, RcodeText(-2, Text, sizeof(Text)));
            return 1;
        }

        printf("%s\n", Name);
        for (Index = 0; Index < Authority && Offset >= 0; Index += 1) {
            Offset = PrintRecord(Answer, Length, Offset, TRUE);
        }

        printf("\n");
        fflush(stdout);
        return 0;
    }

    if ((Answer[2] & 4) == 0) {
        PutMsg(1, MSG_205);
    }

    if (Type == T_A) {
        CHAR Canonical[NAME_SIZE];
        CHAR Addresses[1024];
        CHAR Aliases[1024];
        ULONG AddressCount = 0;
        ULONG AliasCount = 0;
        struct in_addr In;

        strcpy(Canonical, Name);
        Addresses[0] = 0;
        Aliases[0] = 0;
        for (Index = 0; Index < Answers; Index += 1) {
            CHAR Owner[NAME_SIZE];
            INT At = GetName(Answer, Length, Offset, Owner);
            USHORT Each;
            USHORT DataLength;

            if (At < 0 || At + 10 > Length) {
                break;
            }

            Each = (USHORT)((Answer[At] << 8) | Answer[At + 1]);
            DataLength = (USHORT)((Answer[At + 8] << 8) | Answer[At + 9]);
            if (Each == T_CNAME) {
                if (strlen(Aliases) + strlen(Owner) + 4 < sizeof(Aliases)) {
                    if (AliasCount++ != 0) {
                        strcat(Aliases, ", ");
                    }

                    strcat(Aliases, Owner);
                }

                GetName(Answer, Length, At + 10, Canonical);

            } else if (Each == T_A && DataLength == 4) {
                memcpy(&In, Answer + At + 10, 4);
                if (strlen(Addresses) + 20 < sizeof(Addresses)) {
                    if (AddressCount++ != 0) {
                        strcat(Addresses, ", ");
                    }

                    strcat(Addresses, inet_ntoa(In));
                }

                strcpy(Canonical, Owner);
            }

            Offset = At + 10 + DataLength;
        }

        PutMsg(1, MSG_52);
        printf("    %s", Canonical);
        PutMsg(1, AddressCount > 1 ? MSG_60 : MSG_61);
        printf("  %s", Addresses);
        if (AliasCount != 0) {
            PutMsg(1, MSG_62);
            printf("  %s", Aliases);
        }

        printf("\n\n");
        fflush(stdout);
        return 0;
    }

    for (Index = 0; Index < Answers && Offset >= 0; Index += 1) {
        Offset = PrintRecord(Answer, Length, Offset, TRUE);
    }

    if (Offset >= 0 && Authority + Additional != 0) {
        printf("\n");
        for (Index = 0; Index < Authority + Additional && Offset >= 0; Index += 1) {
            Offset = PrintRecord(Answer, Length, Offset, TRUE);
        }
    }

    printf("\n");
    fflush(stdout);
    return 0;
}

static
BOOL
SetOption (
    IN PSTR Option
    )

/*++

Routine Description:

    This function sets an option: "set OPTION", or -OPTION on the command
    line.

--*/

{
    PSTR Value = strchr(Option, '=');
    BOOL On = TRUE;
    ULONG Index;
    CHAR Text[64];

    if (Value != NULL) {
        *Value++ = 0;
    }

    if (_stricmp(Option, "all") == 0) {
        struct in_addr In;

        In.s_addr = ServerAddress;
        PutMsg(1, MSG_46);
        printf("  %s", ServerName);
        PutMsg(1, MSG_61);
        printf("  %s\n\n", inet_ntoa(In));
        PutMsg(1,
               MSG_101,
               OptDebug ? "" : "no", OptDefname ? "" : "no", OptSearch ? "" : "no", OptRecurse ? "" : "no",
               OptD2 ? "" : "no", OptVc ? "" : "no", OptIgnoreTc ? "" : "no", (ULONG)OptPort,
               TypeName(OptType), OptClass == C_ANY ? "ANY" : "IN", OptTimeout, OptRetry, OptRoot, OptDomain,
               OptMsXfr ? "" : "no", OptIxfrVersion);

        printf("  srchlist=%s\n\n", OptDomain);
        fflush(stdout);
        return TRUE;
    }

    if (Value == NULL && _strnicmp(Option, "no", 2) == 0) {
        On = FALSE;
        Option += 2;
    }

    if (Value == NULL) {
        if (_strnicmp(Option, "deb", 3) == 0) { OptDebug = On; if (!On) OptD2 = FALSE; }
        else if (_stricmp(Option, "d2") == 0) { OptD2 = On; if (On) OptDebug = TRUE; }
        else if (_strnicmp(Option, "def", 3) == 0) { OptDefname = On; }
        else if (_strnicmp(Option, "sea", 3) == 0) { OptSearch = On; }
        else if (_strnicmp(Option, "rec", 3) == 0) { OptRecurse = On; }
        else if (_stricmp(Option, "vc") == 0) { OptVc = On; }
        else if (_strnicmp(Option, "ig", 2) == 0) { OptIgnoreTc = On; }
        else if (_strnicmp(Option, "msx", 3) == 0) { OptMsXfr = On; }
        else { PutMsg(2, MSG_58, Option); return FALSE; }
        return TRUE;
    }

    if (_strnicmp(Option, "ty", 2) == 0 || _strnicmp(Option, "q", 1) == 0) {
        for (Index = 0; Index < sizeof(TypeNames) / sizeof(TypeNames[0]); Index += 1) {
            if (_stricmp(Value, TypeNames[Index].Name) == 0) {
                OptType = TypeNames[Index].Type;
                return TRUE;
            }
        }

        PutMsg(2, MSG_65, Value);
        return FALSE;
    }

    if (_strnicmp(Option, "cl", 2) == 0) {
        if (_stricmp(Value, "IN") == 0) { OptClass = C_IN; }
        else if (_stricmp(Value, "ANY") == 0) { OptClass = C_ANY; }
        else { PutMsg(2, MSG_64, Value); return FALSE; }
        return TRUE;
    }

    if (_strnicmp(Option, "do", 2) == 0 || _strnicmp(Option, "srchl", 5) == 0) {
        PSTR Slash = strchr(Value, '/');

        if (Slash != NULL) {
            *Slash = 0;
        }

        strncpy(OptDomain, Value, sizeof(OptDomain) - 1);
        return TRUE;
    }

    if (_strnicmp(Option, "ro", 2) == 0) { strncpy(OptRoot, Value, sizeof(OptRoot) - 1); return TRUE; }
    if (_strnicmp(Option, "po", 2) == 0) { OptPort = (USHORT)atoi(Value); return TRUE; }
    if (_strnicmp(Option, "ti", 2) == 0) { OptTimeout = atoi(Value) > 0 ? atoi(Value) : 1; return TRUE; }
    if (_strnicmp(Option, "ret", 3) == 0) { OptRetry = atoi(Value) >= 0 ? atoi(Value) : 0; return TRUE; }
    if (_strnicmp(Option, "ix", 2) == 0) { OptIxfrVersion = atoi(Value); return TRUE; }
    PutMsg(2, MSG_58, MessageText(MSG_78, Text, sizeof(Text)));
    return FALSE;
}

static
BOOL
ChangeServer (
    IN PCSTR Host,
    IN ULONG Through
    )

/*++

Routine Description:

    This function makes a host the default server, its address found
    through a server.

--*/

{
    ULONG Address;
    CHAR Name[NAME_SIZE];
    CHAR Text[64];
    INT Rcode;

    if (!ResolveAddress(Through, Host, &Address, Name, &Rcode)) {
        PutMsg(2, MSG_51, Host, RcodeText(Rcode, Text, sizeof(Text)));
        return FALSE;
    }

    ServerAddress = Address;
    if (inet_addr(Host) != INADDR_NONE && strspn(Host, "0123456789.") == strlen(Host)) {
        NameOfAddress(Address, Address, ServerName);

    } else {
        strcpy(ServerName, Name);
    }

    PrintServer(MSG_46, ServerName, ServerAddress);
    return TRUE;
}

static
BOOL
FindDefaultServer (
    VOID
    )

/*++

Routine Description:

    This function takes the first name server of the system for the default
    server, and the domain of the system for the default domain.

--*/

{
    FIXED_INFO *Info;
    ULONG Size = 0;
    BOOL Found = FALSE;

    if (GetNetworkParams(NULL, &Size) != ERROR_BUFFER_OVERFLOW) {
        return FALSE;
    }

    Info = (FIXED_INFO *)malloc(Size);
    if (Info == NULL) {
        PutMsg(2, MSG_102);
        exit(1);
    }

    if (GetNetworkParams(Info, &Size) == NO_ERROR) {
        IP_ADDR_STRING *Each;

        strncpy(OptDomain, Info->DomainName, sizeof(OptDomain) - 1);
        for (Each = &Info->DnsServerList; Each != NULL && !Found; Each = Each->Next) {
            ULONG Address = inet_addr(Each->IpAddress.String);

            if (Address != INADDR_NONE && Address != 0) {
                ServerAddress = Address;
                Found = TRUE;
            }
        }
    }

    free(Info);
    return Found;
}

static
VOID
Interactive (
    VOID
    )
{
    CHAR Line[1024];

    for (;;) {
        PSTR Word[3];
        ULONG Count = 0;
        PSTR Scan;

        printf("> ");
        fflush(stdout);
        if (fgets(Line, sizeof(Line), stdin) == NULL) {
            break;
        }

        if (strchr(Line, '\n') == NULL && strlen(Line) == sizeof(Line) - 1) {
            PutMsg(2, MSG_50);
            continue;
        }

        for (Scan = Line; Count < 3; ) {
            while (isspace((unsigned char)*Scan)) {
                Scan += 1;
            }

            if (*Scan == 0) {
                break;
            }

            Word[Count++] = Scan;
            while (*Scan != 0 && !isspace((unsigned char)*Scan)) {
                Scan += 1;
            }

            if (*Scan != 0) {
                *Scan++ = 0;
            }
        }

        if (Count == 0) {
            continue;
        }

        if (_stricmp(Word[0], "exit") == 0) {
            break;

        } else if (_stricmp(Word[0], "help") == 0 || strcmp(Word[0], "?") == 0) {
            PutMsg(1, MSG_209);

        } else if (_stricmp(Word[0], "set") == 0) {
            if (Count < 2) {
                PutMsg(2, MSG_57);

            } else {
                SetOption(Word[1]);
            }

        } else if (_stricmp(Word[0], "server") == 0 || _stricmp(Word[0], "lserver") == 0) {
            if (Count < 2) {
                PutMsg(2, MSG_49, "");

            } else {
                ChangeServer(Word[1], _stricmp(Word[0], "server") == 0 ? ServerAddress : InitialAddress);
            }

        } else if (_stricmp(Word[0], "root") == 0) {
            ChangeServer(OptRoot, ServerAddress);

        } else if (_stricmp(Word[0], "ls") == 0 || _stricmp(Word[0], "view") == 0 || _stricmp(Word[0], "finger") == 0) {
            PutMsg(2, MSG_1, Word[0]);

        } else if (Count >= 2) {

            //
            // NAME1 NAME2: about the first, of the second as the server.
            //

            ULONG Address;
            CHAR Name[NAME_SIZE];
            CHAR Text[64];
            INT Rcode;

            if (!ResolveAddress(ServerAddress, Word[1], &Address, Name, &Rcode)) {
                PutMsg(2, MSG_51, Word[1], RcodeText(Rcode, Text, sizeof(Text)));

            } else {
                Lookup(Word[0], Address, Name);
            }

        } else {
            Lookup(Word[0], ServerAddress, ServerName);
        }
    }
}

int
__cdecl
main (
    int argc,
    char **argv
    )
{
    WSADATA WsaData;
    INT Argument = 1;
    PSTR Host = NULL;
    PSTR Server = NULL;
    BOOL HaveDefault;
    CHAR Text[64];
    INT Rcode;

    if (WSAStartup(MAKEWORD(1, 1), &WsaData) != 0) {
        PutMsg(2, MSG_41);
        return 1;
    }

    HaveDefault = FindDefaultServer();

    //
    // The options, then the host ("-" for none: the commands are read) and
    // the server.
    //

    while (Argument < argc && argv[Argument][0] == '-' && argv[Argument][1] != 0) {
        if (argv[Argument][1] == '?' ) {
            PutMsg(2, MSG_48);
            return 1;
        }

        SetOption(argv[Argument] + 1);
        Argument += 1;
    }

    if (Argument < argc) {
        Host = argv[Argument++];
    }

    if (Argument < argc) {
        Server = argv[Argument++];
    }

    if (Argument < argc) {
        PutMsg(2, MSG_48);
        return 1;
    }

    if (Server != NULL) {
        ULONG Address;
        CHAR Name[NAME_SIZE];

        if (!ResolveAddress(ServerAddress, Server, &Address, Name, &Rcode)) {
            PutMsg(2, MSG_43, Server);
            fprintf(stderr, "%s\n", RcodeText(Rcode, Text, sizeof(Text)));
            if (!HaveDefault) {
                PutMsg(2, MSG_45);
                return 1;
            }

        } else {
            ServerAddress = Address;
            HaveDefault = TRUE;
            if (inet_addr(Server) != INADDR_NONE && strspn(Server, "0123456789.") == strlen(Server)) {
                NameOfAddress(Address, Address, ServerName);

            } else {
                strcpy(ServerName, Name);
            }
        }

    } else if (HaveDefault) {
        NameOfAddress(ServerAddress, ServerAddress, ServerName);
    }

    if (!HaveDefault) {
        PutMsg(2, MSG_45);
        return 1;
    }

    InitialAddress = ServerAddress;
    strcpy(InitialName, ServerName);
    if (Host != NULL && strcmp(Host, "-") != 0) {
        return Lookup(Host, ServerAddress, ServerName);
    }

    PrintServer(MSG_46, ServerName, ServerAddress);
    Interactive();
    return 0;
}
