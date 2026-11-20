/*++

Module Name:

    route.c

Abstract:

    This is the route command: it prints the IP routing table and adds,
    deletes and changes routes, and keeps the routes that persist across
    restarts in the registry. The tree has no source of it; this one is
    written to the behaviour of the route.exe of XP SP1: its commands
    (PRINT, ADD, DELETE, CHANGE with MASK, METRIC and IF), its switches
    (-f, -p), the layout of what it prints and its message texts
    (localmsg.mc), over the same functions of iphlpapi.dll.

    The persistent routes are the value names of
    HKLM\System\CurrentControlSet\Services\Tcpip\Parameters\PersistentRoutes,
    "destination,mask,gateway,metric", which TCP/IP adds when it starts.

Environment:

    User mode, console.

--*/

#include <windows.h>
#include <winsock2.h>
#include <iphlpapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <io.h>
#include "localmsg.h"

#define PERSISTENT_ROUTES_KEY "System\\CurrentControlSet\\Services\\Tcpip\\Parameters\\PersistentRoutes"
#define ROUTE_SEPARATOR ','

#define STDOUT_HANDLE 1
#define STDERR_HANDLE 2

static PSTR ProgramName = "route";

static
VOID
PutMsg (
    IN INT Handle,
    IN DWORD Message,
    ...
    )

/*++

Routine Description:

    This function writes a message of the program's message table, with its
    inserts, in the code page of the console.

--*/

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
PSTR
ErrorText (
    IN DWORD Error,
    OUT PSTR Buffer,
    IN DWORD Size
    )

/*++

Routine Description:

    This function gives the text of a system error, on one line.

--*/

{
    DWORD Length;

    Length = FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                            NULL,
                            Error,
                            0,
                            Buffer,
                            Size,
                            NULL);

    if (Length == 0) {
        sprintf(Buffer, "%lu", Error);

    } else {
        while (Length != 0 && (Buffer[Length - 1] == '\n' || Buffer[Length - 1] == '\r')) {
            Buffer[--Length] = 0;
        }
    }

    return Buffer;
}

static
VOID
Usage (
    VOID
    )
{
    PutMsg(STDERR_HANDLE, MSG_10027);
    PutMsg(STDERR_HANDLE, MSG_10031);
    exit(1);
}

static
PSTR
AddressText (
    IN DWORD Address,
    OUT PSTR Buffer
    )
{
    struct in_addr In;

    In.s_addr = Address;
    strcpy(Buffer, inet_ntoa(In));
    return Buffer;
}

static
BOOL
ParseAddress (
    IN PSTR Text,
    IN BOOL Network,
    OUT PDWORD Address
    )

/*++

Routine Description:

    This function reads an address: dotted, with the missing octets of a
    network number zero ("157" is 157.0.0.0 as a destination), or a name,
    looked up as a host name.

--*/

{
    struct hostent *Host;
    DWORD Parts[4] = { 0, 0, 0, 0 };
    ULONG Count = 0;
    PSTR Scan = Text;
    PSTR End;
    BOOL Numeric = TRUE;

    if (*Scan == 0) {
        return FALSE;
    }

    while (Count < 4) {
        if (*Scan < '0' || *Scan > '9') {
            Numeric = FALSE;
            break;
        }

        Parts[Count] = strtoul(Scan, &End, 0);
        if (Parts[Count] > 255) {
            Numeric = FALSE;
            break;
        }

        Count += 1;
        if (*End == 0) {
            break;
        }

        if (*End != '.' || Count == 4) {
            Numeric = FALSE;
            break;
        }

        Scan = End + 1;
    }

    if (Numeric) {
        if (!Network && Count != 4) {

            //
            // (a host address of fewer parts: as inet_addr reads it)
            //

            *Address = inet_addr(Text);
            return *Address != INADDR_NONE || strcmp(Text, "255.255.255.255") == 0;
        }

        *Address = htonl((Parts[0] << 24) | (Parts[1] << 16) | (Parts[2] << 8) | Parts[3]);
        return TRUE;
    }

    Host = gethostbyname(Text);
    if (Host == NULL || Host->h_addrtype != AF_INET) {
        return FALSE;
    }

    *Address = *(PDWORD)Host->h_addr_list[0];
    return TRUE;
}

static
BOOL
Match (
    IN PCSTR Pattern,
    IN PCSTR Text
    )

/*++

Routine Description:

    This function matches a destination against a pattern with * and ?.

--*/

{
    for (;;) {
        if (*Pattern == '*') {
            Pattern += 1;
            if (*Pattern == 0) {
                return TRUE;
            }

            for (; *Text != 0; Text += 1) {
                if (Match(Pattern, Text)) {
                    return TRUE;
                }
            }

            return FALSE;
        }

        if (*Pattern == 0) {
            return *Text == 0;
        }

        if (*Text == 0 || (*Pattern != '?' && *Pattern != *Text)) {
            return FALSE;
        }

        Pattern += 1;
        Text += 1;
    }
}

static
PMIB_IPFORWARDTABLE
GetRoutes (
    VOID
    )
{
    PMIB_IPFORWARDTABLE Table = NULL;
    ULONG Size = 0;
    DWORD Error;

    Error = GetIpForwardTable(NULL, &Size, TRUE);
    while (Error == ERROR_INSUFFICIENT_BUFFER) {
        Table = (PMIB_IPFORWARDTABLE)realloc(Table, Size);
        if (Table == NULL) {
            PutMsg(STDERR_HANDLE, MSG_10009, ProgramName);
            exit(1);
        }

        Error = GetIpForwardTable(Table, &Size, TRUE);
    }

    if (Error != NO_ERROR) {
        free(Table);
        SetLastError(Error);
        return NULL;
    }

    return Table;
}

static
PMIB_IPADDRTABLE
GetAddresses (
    VOID
    )
{
    PMIB_IPADDRTABLE Table = NULL;
    ULONG Size = 0;
    DWORD Error;

    Error = GetIpAddrTable(NULL, &Size, FALSE);
    while (Error == ERROR_INSUFFICIENT_BUFFER) {
        Table = (PMIB_IPADDRTABLE)realloc(Table, Size);
        if (Table == NULL) {
            PutMsg(STDERR_HANDLE, MSG_10009, ProgramName);
            exit(1);
        }

        Error = GetIpAddrTable(Table, &Size, FALSE);
    }

    if (Error != NO_ERROR) {
        free(Table);
        return NULL;
    }

    return Table;
}

static
DWORD
InterfaceAddress (
    IN PMIB_IPADDRTABLE Addresses,
    IN DWORD Index
    )
{
    ULONG Entry;

    if (Addresses != NULL) {
        for (Entry = 0; Entry < Addresses->dwNumEntries; Entry += 1) {
            if (Addresses->table[Entry].dwIndex == Index && Addresses->table[Entry].dwAddr != 0) {
                return Addresses->table[Entry].dwAddr;
            }
        }
    }

    return 0;
}

static
VOID
PrintInterfaces (
    VOID
    )

/*++

Routine Description:

    This function prints the list of interfaces: the index, the physical
    address and the description of each.

--*/

{
    PMIB_IFTABLE Table = NULL;
    ULONG Size = 0;
    ULONG Entry;
    ULONG Byte;
    DWORD Error;

    PutMsg(STDOUT_HANDLE, MSG_10034);
    Error = GetIfTable(NULL, &Size, TRUE);
    while (Error == ERROR_INSUFFICIENT_BUFFER) {
        Table = (PMIB_IFTABLE)realloc(Table, Size);
        if (Table == NULL) {
            PutMsg(STDERR_HANDLE, MSG_10009, ProgramName);
            exit(1);
        }

        Error = GetIfTable(Table, &Size, TRUE);
    }

    if (Error == NO_ERROR && Table != NULL) {
        for (Entry = 0; Entry < Table->dwNumEntries; Entry += 1) {
            PMIB_IFROW Row = &Table->table[Entry];
            CHAR Description[MAXLEN_IFDESCR + 1];
            ULONG Length = Row->dwDescrLen < MAXLEN_IFDESCR ? Row->dwDescrLen : MAXLEN_IFDESCR;

            printf("0x%0x ", Row->dwIndex);
            printf("...");
            for (Byte = 0; Byte < Row->dwPhysAddrLen && Byte < 8; Byte += 1) {
                printf("%02x ", Row->bPhysAddr[Byte]);
            }

            for (; Byte < 8; Byte += 1) {
                printf("...");
            }

            memcpy(Description, Row->bDescr, Length);
            Description[Length] = 0;
            CharToOemBuffA(Description, Description, Length);
            printf(" %s\n", Description);
        }

        fflush(stdout);
    }

    free(Table);
    PutMsg(STDOUT_HANDLE, MSG_10035);
}

static
VOID
PrintPersistentRoutes (
    IN PCSTR Pattern OPTIONAL
    )
{
    HKEY Key;
    LONG Error;
    DWORD Index;
    BOOL Any = FALSE;
    CHAR Text[64];

    PutMsg(STDOUT_HANDLE, MSG_10021);
    Error = RegOpenKeyA(HKEY_LOCAL_MACHINE, PERSISTENT_ROUTES_KEY, &Key);
    if (Error == ERROR_FILE_NOT_FOUND) {
        PutMsg(STDOUT_HANDLE, MSG_10025);
        return;
    }

    if (Error != ERROR_SUCCESS) {
        PutMsg(STDOUT_HANDLE, MSG_10024, ErrorText(Error, Text, sizeof(Text)));
        return;
    }

    for (Index = 0; ; Index += 1) {
        CHAR Name[128];
        DWORD NameLength = sizeof(Name);
        PSTR Field[4];
        ULONG Count = 0;
        PSTR Scan;

        if (RegEnumValueA(Key, Index, Name, &NameLength, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) {
            break;
        }

        Field[0] = Name;
        for (Scan = Name; *Scan != 0 && Count < 3; Scan += 1) {
            if (*Scan == ROUTE_SEPARATOR) {
                *Scan = 0;
                Count += 1;
                Field[Count] = Scan + 1;
            }
        }

        if (Count != 3 || (Pattern != NULL && !Match(Pattern, Field[0]))) {
            continue;
        }

        if (!Any) {
            PutMsg(STDOUT_HANDLE, MSG_10023);
            Any = TRUE;
        }

        PutMsg(STDOUT_HANDLE, MSG_10022, Field[0], Field[1], Field[2], Field[3]);
    }

    RegCloseKey(Key);
    if (!Any) {
        PutMsg(STDOUT_HANDLE, MSG_10025);
    }
}

static
VOID
PrintRoutes (
    IN PCSTR Pattern OPTIONAL
    )
{
    PMIB_IPFORWARDTABLE Routes;
    PMIB_IPADDRTABLE Addresses;
    ULONG Entry;
    DWORD DefaultGateway = 0;
    DWORD DefaultMetric = 0xffffffff;
    BOOL Any = FALSE;
    CHAR Destination[16], Mask[16], Gateway[16], Interface[16];
    CHAR Text[128];

    PrintInterfaces();
    Routes = GetRoutes();
    if (Routes == NULL) {
        PutMsg(STDERR_HANDLE, MSG_10018, ErrorText(GetLastError(), Text, sizeof(Text)));
        exit(1);
    }

    Addresses = GetAddresses();
    PutMsg(STDOUT_HANDLE, MSG_10020);
    for (Entry = 0; Entry < Routes->dwNumEntries; Entry += 1) {
        PMIB_IPFORWARDROW Row = &Routes->table[Entry];
        DWORD Address;

        AddressText(Row->dwForwardDest, Destination);
        if (Pattern != NULL && !Match(Pattern, Destination)) {
            continue;
        }

        if (!Any) {
            PutMsg(STDOUT_HANDLE, MSG_10000);
            Any = TRUE;
        }

        //
        // (the interface by its address; the loopback interface has the
        // routes of the local addresses and is shown as 127.0.0.1)
        //

        Address = InterfaceAddress(Addresses, Row->dwForwardIfIndex);
        if (Address == 0 || (ntohl(Row->dwForwardNextHop) >> 24) == 127) {
            Address = htonl(INADDR_LOOPBACK);
        }

        PutMsg(STDOUT_HANDLE,
               MSG_10011,
               Destination,
               AddressText(Row->dwForwardMask, Mask),
               AddressText(Row->dwForwardNextHop, Gateway),
               AddressText(Address, Interface),
               Row->dwForwardMetric1);

        if (Row->dwForwardDest == 0 && Row->dwForwardMask == 0 && Row->dwForwardMetric1 < DefaultMetric) {
            DefaultGateway = Row->dwForwardNextHop;
            DefaultMetric = Row->dwForwardMetric1;
        }
    }

    if (Pattern == NULL || Any) {
        if (DefaultMetric != 0xffffffff) {
            PutMsg(STDOUT_HANDLE, MSG_10037, AddressText(DefaultGateway, Gateway));
        }
    }

    PutMsg(STDOUT_HANDLE, MSG_10036);
    PrintPersistentRoutes(Pattern);
    free(Addresses);
    free(Routes);
}

static
DWORD
DeletePersistentRoutes (
    IN PCSTR Pattern,
    IN PDWORD Mask OPTIONAL,
    IN PDWORD Gateway OPTIONAL
    )

/*++

Routine Description:

    This function deletes the persistent routes to a destination (a
    pattern), of a mask and a gateway if those are given.

Return Value:

    The number of routes deleted.

--*/

{
    HKEY Key;
    DWORD Index = 0;
    DWORD Deleted = 0;
    CHAR Text[16];

    if (RegOpenKeyA(HKEY_LOCAL_MACHINE, PERSISTENT_ROUTES_KEY, &Key) != ERROR_SUCCESS) {
        return 0;
    }

    for (;;) {
        CHAR Name[128], Copy[128];
        DWORD NameLength = sizeof(Name);
        PSTR Field[4];
        ULONG Count = 0;
        PSTR Scan;

        if (RegEnumValueA(Key, Index, Name, &NameLength, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) {
            break;
        }

        strcpy(Copy, Name);
        Field[0] = Copy;
        for (Scan = Copy; *Scan != 0 && Count < 3; Scan += 1) {
            if (*Scan == ROUTE_SEPARATOR) {
                *Scan = 0;
                Count += 1;
                Field[Count] = Scan + 1;
            }
        }

        if (Count == 3 && Match(Pattern, Field[0]) &&
            (Mask == NULL || strcmp(AddressText(*Mask, Text), Field[1]) == 0) &&
            (Gateway == NULL || strcmp(AddressText(*Gateway, Text), Field[2]) == 0) &&
            RegDeleteValueA(Key, Name) == ERROR_SUCCESS) {

            Deleted += 1;
            continue;
        }

        Index += 1;
    }

    RegCloseKey(Key);
    return Deleted;
}

static
DWORD
AddPersistentRoute (
    IN DWORD Destination,
    IN DWORD Mask,
    IN DWORD Gateway,
    IN DWORD Metric
    )
{
    HKEY Key;
    LONG Error;
    CHAR Name[128];
    CHAR D[16], M[16], G[16];

    Error = RegCreateKeyA(HKEY_LOCAL_MACHINE, PERSISTENT_ROUTES_KEY, &Key);
    if (Error != ERROR_SUCCESS) {
        return Error;
    }

    sprintf(Name, "%s%c%s%c%s%c%lu", AddressText(Destination, D), ROUTE_SEPARATOR, AddressText(Mask, M),
            ROUTE_SEPARATOR, AddressText(Gateway, G), ROUTE_SEPARATOR, Metric);

    Error = RegSetValueExA(Key, Name, 0, REG_SZ, (CONST BYTE *)"", 1);
    RegCloseKey(Key);
    return Error;
}

static
VOID
FlushRoutes (
    VOID
    )

/*++

Routine Description:

    This function clears the routing table of its gateway entries: the
    routes whose next hop is not on the link.

--*/

{
    PMIB_IPFORWARDTABLE Routes = GetRoutes();
    ULONG Entry;
    DWORD Error;
    CHAR Text[128];

    if (Routes == NULL) {
        PutMsg(STDERR_HANDLE, MSG_10016, ErrorText(GetLastError(), Text, sizeof(Text)));
        return;
    }

    for (Entry = 0; Entry < Routes->dwNumEntries; Entry += 1) {
        if (Routes->table[Entry].dwForwardType != MIB_IPROUTE_TYPE_INDIRECT) {
            continue;
        }

        Error = DeleteIpForwardEntry(&Routes->table[Entry]);
        if (Error != NO_ERROR) {
            PutMsg(STDERR_HANDLE, MSG_10016, ErrorText(Error, Text, sizeof(Text)));
        }
    }

    free(Routes);
}

static
BOOL
IsLocalAddress (
    IN DWORD Address
    )
{
    PMIB_IPADDRTABLE Addresses = GetAddresses();
    ULONG Entry;
    BOOL Local = FALSE;

    if (Addresses != NULL) {
        for (Entry = 0; Entry < Addresses->dwNumEntries; Entry += 1) {
            if (Addresses->table[Entry].dwAddr == Address) {
                Local = TRUE;
            }
        }

        free(Addresses);
    }

    return Local;
}

int
__cdecl
main (
    int argc,
    char **argv
    )
{
    WSADATA WsaData;
    BOOL Flush = FALSE;
    BOOL Persistent = FALSE;
    INT Argument = 1;
    PSTR Command;
    PSTR DestinationText = NULL;
    DWORD Destination = 0;
    DWORD Mask = 0xffffffff;
    DWORD Gateway = 0;
    DWORD Metric = 1;
    DWORD Interface = 0;
    BOOL MaskGiven = FALSE;
    BOOL GatewayGiven = FALSE;
    BOOL MetricGiven = FALSE;
    BOOL InterfaceGiven = FALSE;
    BOOL Wildcard;
    DWORD Error;
    CHAR Text[256];
    PSTR End;
    enum { Print, Add, Delete, Change } Operation;

    Error = WSAStartup(MAKEWORD(1, 1), &WsaData);
    if (Error != 0) {
        PutMsg(STDERR_HANDLE, MSG_10006, ProgramName, Error);
        return 1;
    }

    //
    // The switches, then the command.
    //

    while (Argument < argc && (argv[Argument][0] == '-' || argv[Argument][0] == '/')) {
        switch (argv[Argument][1]) {
        case 'f':
        case 'F':
            Flush = TRUE;
            break;

        case 'p':
        case 'P':
            Persistent = TRUE;
            break;

        default:
            Usage();
        }

        Argument += 1;
    }

    if (Flush) {
        FlushRoutes();
    }

    if (Argument >= argc) {
        if (Flush) {
            return 0;
        }

        Usage();
    }

    Command = argv[Argument++];
    if (_stricmp(Command, "print") == 0) {
        Operation = Print;

    } else if (_stricmp(Command, "add") == 0) {
        Operation = Add;

    } else if (_stricmp(Command, "delete") == 0) {
        Operation = Delete;

    } else if (_stricmp(Command, "change") == 0) {
        Operation = Change;

    } else {
        Usage();
    }

    if (Argument < argc) {
        DestinationText = argv[Argument++];
    }

    if (Operation == Print) {
        PrintRoutes(DestinationText);
        return 0;
    }

    if (DestinationText == NULL) {
        Usage();
    }

    Wildcard = strchr(DestinationText, '*') != NULL || strchr(DestinationText, '?') != NULL;
    if (!Wildcard || Operation != Delete) {
        if (!ParseAddress(DestinationText, TRUE, &Destination)) {
            PutMsg(STDERR_HANDLE, MSG_10003, ProgramName, DestinationText);
            return 1;
        }
    }

    //
    // MASK netmask, the gateway, METRIC metric, IF interface.
    //

    while (Argument < argc) {
        PSTR Word = argv[Argument++];

        if (_stricmp(Word, "mask") == 0) {
            if (Argument >= argc) {
                Usage();
            }

            if (!ParseAddress(argv[Argument], FALSE, &Mask)) {
                PutMsg(STDERR_HANDLE, MSG_10012, ProgramName, argv[Argument]);
                return 1;
            }

            MaskGiven = TRUE;
            Argument += 1;

        } else if (_stricmp(Word, "metric") == 0) {
            if (Argument >= argc) {
                Usage();
            }

            Metric = strtoul(argv[Argument], &End, 10);
            if (*End != 0 || Metric == 0 || Metric > 9999) {
                PutMsg(STDERR_HANDLE, MSG_10029, ProgramName, argv[Argument]);
                return 1;
            }

            MetricGiven = TRUE;
            Argument += 1;

        } else if (_stricmp(Word, "if") == 0) {
            if (Argument >= argc) {
                Usage();
            }

            Interface = strtoul(argv[Argument], &End, 0);
            if (*End != 0) {
                PutMsg(STDERR_HANDLE, MSG_10033, ProgramName, argv[Argument]);
                return 1;
            }

            InterfaceGiven = TRUE;
            Argument += 1;

        } else if (!GatewayGiven) {
            if (!ParseAddress(Word, FALSE, &Gateway)) {
                PutMsg(STDERR_HANDLE, MSG_10004, ProgramName, Word);
                return 1;
            }

            GatewayGiven = TRUE;

        } else {
            PutMsg(STDERR_HANDLE, MSG_10005, ProgramName, Word);
            return 1;
        }
    }

    if (!MaskGiven && Destination == 0) {
        Mask = 0;
    }

    if (Operation == Delete) {
        PMIB_IPFORWARDTABLE Routes = GetRoutes();
        ULONG Entry;
        ULONG Deleted = 0;
        ULONG Persisted;
        CHAR Pattern[64];

        if (Wildcard) {
            strncpy(Pattern, DestinationText, sizeof(Pattern) - 1);
            Pattern[sizeof(Pattern) - 1] = 0;

        } else {
            AddressText(Destination, Pattern);
        }

        if (Routes != NULL) {
            for (Entry = 0; Entry < Routes->dwNumEntries; Entry += 1) {
                PMIB_IPFORWARDROW Row = &Routes->table[Entry];
                CHAR Dest[16];

                if (!Match(Pattern, AddressText(Row->dwForwardDest, Dest)) ||
                    (MaskGiven && Row->dwForwardMask != Mask) ||
                    (GatewayGiven && Row->dwForwardNextHop != Gateway) ||
                    (InterfaceGiven && Row->dwForwardIfIndex != Interface)) {

                    continue;
                }

                Error = DeleteIpForwardEntry(Row);
                if (Error != NO_ERROR) {
                    PutMsg(STDERR_HANDLE, MSG_10015, ErrorText(Error, Text, sizeof(Text)));
                    PutMsg(STDERR_HANDLE, MSG_10032);

                } else {
                    Deleted += 1;
                }
            }

            free(Routes);
        }

        Persisted = DeletePersistentRoutes(Pattern, MaskGiven ? &Mask : NULL, GatewayGiven ? &Gateway : NULL);
        if (Deleted == 0) {
            PutMsg(STDERR_HANDLE, Persisted != 0 ? MSG_10026 : MSG_10010);
            return Persisted != 0 ? 0 : 1;
        }

        return 0;
    }

    //
    // ADD and CHANGE take a gateway; the destination must be a network of
    // its mask.
    //

    if (!GatewayGiven) {
        Usage();
    }

    if ((Destination & Mask) != Destination) {
        PutMsg(STDERR_HANDLE, Operation == Add ? MSG_10014 : MSG_10017, "");
        PutMsg(STDERR_HANDLE, MSG_10040);
        return 1;
    }

    if (Operation == Add) {
        MIB_IPFORWARDROW Row;

        if (!InterfaceGiven) {
            Error = GetBestInterface(Gateway, &Interface);
            if (Error != NO_ERROR) {
                PutMsg(STDERR_HANDLE, MSG_10014, "");
                PutMsg(STDERR_HANDLE, MSG_10041);
                return 1;
            }
        }

        RtlZeroMemory(&Row, sizeof(Row));
        Row.dwForwardDest = Destination;
        Row.dwForwardMask = Mask;
        Row.dwForwardNextHop = Gateway;
        Row.dwForwardIfIndex = Interface;
        Row.dwForwardType = IsLocalAddress(Gateway) ? MIB_IPROUTE_TYPE_DIRECT : MIB_IPROUTE_TYPE_INDIRECT;
        Row.dwForwardProto = MIB_IPPROTO_NETMGMT;
        Row.dwForwardMetric1 = Metric;
        Row.dwForwardMetric2 = (DWORD)-1;
        Row.dwForwardMetric3 = (DWORD)-1;
        Row.dwForwardMetric4 = (DWORD)-1;
        Row.dwForwardMetric5 = (DWORD)-1;
        Error = CreateIpForwardEntry(&Row);
        if (Error != NO_ERROR) {
            if (Error == ERROR_INVALID_PARAMETER) {
                PutMsg(STDERR_HANDLE, MSG_10014, "");
                PutMsg(STDERR_HANDLE, MSG_10041);

            } else {
                PutMsg(STDERR_HANDLE, MSG_10014, ErrorText(Error, Text, sizeof(Text)));
                PutMsg(STDERR_HANDLE, MSG_10032);
            }

            return 1;
        }

        if (Persistent) {
            Error = AddPersistentRoute(Destination, Mask, Gateway, Metric);
            if (Error != ERROR_SUCCESS) {
                PutMsg(STDERR_HANDLE, MSG_10019, Error);
                return 1;
            }
        }

        return 0;
    }

    //
    // CHANGE: the gateway and the metric of the route to the destination
    // (of the mask and the interface, if given). The gateway is part of
    // what names a route in the stack, so the route is replaced.
    //

    {
        PMIB_IPFORWARDTABLE Routes = GetRoutes();
        PMIB_IPFORWARDROW Found = NULL;
        MIB_IPFORWARDROW Row;
        ULONG Entry;

        if (Routes != NULL) {
            for (Entry = 0; Entry < Routes->dwNumEntries; Entry += 1) {
                PMIB_IPFORWARDROW Each = &Routes->table[Entry];

                if (Each->dwForwardDest == Destination &&
                    (!MaskGiven || Each->dwForwardMask == Mask) &&
                    (!InterfaceGiven || Each->dwForwardIfIndex == Interface)) {

                    Found = Each;
                    break;
                }
            }
        }

        if (Found == NULL) {
            PutMsg(STDERR_HANDLE, MSG_10030);
            return 1;
        }

        Row = *Found;
        Row.dwForwardNextHop = Gateway;
        Row.dwForwardType = IsLocalAddress(Gateway) ? MIB_IPROUTE_TYPE_DIRECT : MIB_IPROUTE_TYPE_INDIRECT;
        Row.dwForwardProto = MIB_IPPROTO_NETMGMT;
        if (MetricGiven) {
            Row.dwForwardMetric1 = Metric;
        }

        Error = CreateIpForwardEntry(&Row);
        if (Error == NO_ERROR && Found->dwForwardNextHop != Gateway) {
            DeleteIpForwardEntry(Found);

        } else if (Error == ERROR_OBJECT_ALREADY_EXISTS || (Error == NO_ERROR && MetricGiven)) {
            Error = SetIpForwardEntry(&Row);
        }

        if (Error != NO_ERROR) {
            PutMsg(STDERR_HANDLE, MSG_10017, ErrorText(Error, Text, sizeof(Text)));
            PutMsg(STDERR_HANDLE, MSG_10032);
            return 1;
        }

        //
        // (and the persistent route to the destination, if there is one)
        //

        {
            CHAR Pattern[16];

            if (DeletePersistentRoutes(AddressText(Destination, Pattern), MaskGiven ? &Mask : NULL, NULL) != 0) {
                AddPersistentRoute(Destination, Row.dwForwardMask, Gateway, Row.dwForwardMetric1);
            }
        }

        free(Routes);
    }

    return 0;
}
