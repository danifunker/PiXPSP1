/*++

Module Name:

    arp.c

Abstract:

    This is the arp command: it prints the address resolution tables of the
    interfaces (the physical addresses TCP/IP has for IP addresses) and adds
    and deletes entries. The tree has no source of it; this one is written
    to the behaviour of the arp.exe of XP SP1: its switches (-a, -g, -N,
    -d, -s), the layout of what it prints and its message texts
    (localmsg.mc). That one reads and writes the table through the SNMP
    extension agent of TCP/IP (inetmib1.dll, the ipNetToMediaTable); this
    one through the functions of iphlpapi.dll for the same table.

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

#define STDOUT_HANDLE 1
#define STDERR_HANDLE 2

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
VOID
MessageText (
    IN DWORD Message,
    OUT PSTR Buffer,
    IN DWORD Size
    )
{
    if (FormatMessageA(FORMAT_MESSAGE_FROM_HMODULE | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, Message, 0, Buffer, Size, NULL) == 0) {
        Buffer[0] = 0;
    }
}

static
VOID
Usage (
    VOID
    )
{
    PutMsg(STDERR_HANDLE, MSG_10000);
    exit(1);
}

static
PVOID
GetTable (
    IN BOOL Net
    )

/*++

Routine Description:

    This function reads the address resolution table (Net) or the table of
    the addresses of the interfaces.

--*/

{
    PVOID Table = NULL;
    ULONG Size = 0;
    DWORD Error;

    Error = Net ? GetIpNetTable(NULL, &Size, TRUE) : GetIpAddrTable(NULL, &Size, TRUE);
    while (Error == ERROR_INSUFFICIENT_BUFFER) {
        Table = realloc(Table, Size);
        if (Table == NULL) {
            PutMsg(STDERR_HANDLE, MSG_10004);
            exit(1);
        }

        Error = Net ? GetIpNetTable((PMIB_IPNETTABLE)Table, &Size, TRUE) : GetIpAddrTable((PMIB_IPADDRTABLE)Table, &Size, TRUE);
    }

    if (Error != NO_ERROR && Error != ERROR_NO_DATA) {
        free(Table);
        if (Net) {
            PutMsg(STDERR_HANDLE, MSG_10015, Error);

        } else {
            PutMsg(STDERR_HANDLE, MSG_10014, Error);
        }

        exit(1);
    }

    if (Error == ERROR_NO_DATA) {
        free(Table);
        Table = NULL;
    }

    return Table;
}

static
BOOL
ParseAddress (
    IN PSTR Text,
    OUT PDWORD Address
    )
{
    *Address = inet_addr(Text);
    if (*Address == INADDR_NONE) {
        PutMsg(STDERR_HANDLE, MSG_10001, "ARP", Text);
        return FALSE;
    }

    return TRUE;
}

static
BOOL
InterfaceOfAddress (
    IN PMIB_IPADDRTABLE Addresses,
    IN DWORD Address,
    OUT PDWORD Index
    )
{
    ULONG Entry;

    if (Addresses != NULL) {
        for (Entry = 0; Entry < Addresses->dwNumEntries; Entry += 1) {
            if (Addresses->table[Entry].dwAddr == Address) {
                *Index = Addresses->table[Entry].dwIndex;
                return TRUE;
            }
        }
    }

    return FALSE;
}

static
INT
PrintTable (
    IN PDWORD Only OPTIONAL,
    IN PDWORD InterfaceAddress OPTIONAL
    )
{
    PMIB_IPNETTABLE Table = (PMIB_IPNETTABLE)GetTable(TRUE);
    PMIB_IPADDRTABLE Addresses = (PMIB_IPADDRTABLE)GetTable(FALSE);
    ULONG Interface;
    ULONG Entry;
    ULONG Byte;
    BOOL Any = FALSE;
    DWORD OnlyIndex = 0;
    CHAR Types[5][32];
    struct in_addr In;

    if (InterfaceAddress != NULL && !InterfaceOfAddress(Addresses, *InterfaceAddress, &OnlyIndex)) {
        PutMsg(STDERR_HANDLE, MSG_10018);
        return 1;
    }

    MessageText(MSG_10005, Types[1], sizeof(Types[1]));
    MessageText(MSG_10006, Types[2], sizeof(Types[2]));
    MessageText(MSG_10007, Types[3], sizeof(Types[3]));
    MessageText(MSG_10008, Types[4], sizeof(Types[4]));
    strcpy(Types[0], Types[1]);

    //
    // The entries of each interface, under the address and the index of
    // the interface.
    //

    for (Interface = 0; Addresses != NULL && Table != NULL && Interface < Addresses->dwNumEntries; Interface += 1) {
        DWORD Index = Addresses->table[Interface].dwIndex;
        BOOL Header = FALSE;

        if (InterfaceAddress != NULL && Index != OnlyIndex) {
            continue;
        }

        for (Entry = 0; Entry < Table->dwNumEntries; Entry += 1) {
            PMIB_IPNETROW Row = &Table->table[Entry];
            CHAR Physical[3 * MAXLEN_PHYSADDR + 1];
            CHAR Name[64];
            PSTR Out = Physical;

            if (Row->dwIndex != Index || (Only != NULL && Row->dwAddr != *Only)) {
                continue;
            }

            if (!Header) {
                In.s_addr = Addresses->table[Interface].dwAddr;
                sprintf(Name, "%s --- 0x%x", inet_ntoa(In), Index);
                PutMsg(STDOUT_HANDLE, MSG_10003, Name);
                Header = TRUE;
            }

            Physical[0] = 0;
            for (Byte = 0; Byte < Row->dwPhysAddrLen && Byte < MAXLEN_PHYSADDR; Byte += 1) {
                Out += sprintf(Out, Byte == 0 ? "%02x" : "-%02x", Row->bPhysAddr[Byte]);
            }

            In.s_addr = Row->dwAddr;
            PutMsg(STDOUT_HANDLE, MSG_10013, inet_ntoa(In), Physical, Types[Row->dwType <= 4 ? Row->dwType : 1]);
            Any = TRUE;
        }
    }

    free(Table);
    free(Addresses);
    if (!Any) {
        PutMsg(STDOUT_HANDLE, MSG_10018);
    }

    return 0;
}

static
INT
DeleteEntries (
    IN PSTR AddressText,
    IN PDWORD InterfaceAddress OPTIONAL
    )
{
    PMIB_IPNETTABLE Table = (PMIB_IPNETTABLE)GetTable(TRUE);
    PMIB_IPADDRTABLE Addresses = (PMIB_IPADDRTABLE)GetTable(FALSE);
    BOOL All = strcmp(AddressText, "*") == 0;
    DWORD Address = 0;
    DWORD OnlyIndex = 0;
    ULONG Entry;
    ULONG Deleted = 0;
    DWORD Error;

    if (!All && !ParseAddress(AddressText, &Address)) {
        return 1;
    }

    if (InterfaceAddress != NULL && !InterfaceOfAddress(Addresses, *InterfaceAddress, &OnlyIndex)) {
        PutMsg(STDERR_HANDLE, MSG_10012);
        return 1;
    }

    for (Entry = 0; Table != NULL && Entry < Table->dwNumEntries; Entry += 1) {
        PMIB_IPNETROW Row = &Table->table[Entry];

        if ((!All && Row->dwAddr != Address) || (InterfaceAddress != NULL && Row->dwIndex != OnlyIndex)) {
            continue;
        }

        Error = DeleteIpNetEntry(Row);
        if (Error != NO_ERROR) {
            PutMsg(STDERR_HANDLE, MSG_10017, Error);
            return 1;
        }

        Deleted += 1;
    }

    free(Table);
    free(Addresses);
    if (Deleted == 0 && !All) {
        PutMsg(STDERR_HANDLE, MSG_10012);
        return 1;
    }

    return 0;
}

static
INT
AddEntry (
    IN PSTR AddressText,
    IN PSTR PhysicalText,
    IN PDWORD InterfaceAddress OPTIONAL
    )
{
    PMIB_IPADDRTABLE Addresses = (PMIB_IPADDRTABLE)GetTable(FALSE);
    MIB_IPNETROW Row;
    ULONG Bytes[6];
    ULONG Entry;
    DWORD Error;
    CHAR Extra;

    RtlZeroMemory(&Row, sizeof(Row));
    if (!ParseAddress(AddressText, &Row.dwAddr)) {
        return 1;
    }

    if (sscanf(PhysicalText, "%2x-%2x-%2x-%2x-%2x-%2x%c", &Bytes[0], &Bytes[1], &Bytes[2], &Bytes[3], &Bytes[4], &Bytes[5], &Extra) != 6) {
        PutMsg(STDERR_HANDLE, MSG_10002, "ARP", PhysicalText);
        return 1;
    }

    for (Entry = 0; Entry < 6; Entry += 1) {
        Row.bPhysAddr[Entry] = (UCHAR)Bytes[Entry];
    }

    Row.dwPhysAddrLen = 6;
    Row.dwType = MIB_IPNET_TYPE_STATIC;

    //
    // The interface named, or the one on whose network the address is, or
    // the first that is not the loopback.
    //

    if (InterfaceAddress != NULL) {
        if (!InterfaceOfAddress(Addresses, *InterfaceAddress, &Row.dwIndex)) {
            PutMsg(STDERR_HANDLE, MSG_10012);
            return 1;
        }

    } else {
        BOOL Found = FALSE;

        for (Entry = 0; Addresses != NULL && Entry < Addresses->dwNumEntries && !Found; Entry += 1) {
            PMIB_IPADDRROW Each = &Addresses->table[Entry];

            if (Each->dwAddr != 0 && Each->dwMask != 0 && (Each->dwAddr & Each->dwMask) == (Row.dwAddr & Each->dwMask) &&
                (ntohl(Each->dwAddr) >> 24) != 127) {

                Row.dwIndex = Each->dwIndex;
                Found = TRUE;
            }
        }

        for (Entry = 0; Addresses != NULL && Entry < Addresses->dwNumEntries && !Found; Entry += 1) {
            if (Addresses->table[Entry].dwAddr != 0 && (ntohl(Addresses->table[Entry].dwAddr) >> 24) != 127) {
                Row.dwIndex = Addresses->table[Entry].dwIndex;
                Found = TRUE;
            }
        }

        if (!Found) {
            PutMsg(STDERR_HANDLE, MSG_10016, (DWORD)ERROR_NOT_FOUND);
            return 1;
        }
    }

    free(Addresses);
    Error = SetIpNetEntry(&Row);
    if (Error != NO_ERROR) {
        Error = CreateIpNetEntry(&Row);
    }

    if (Error != NO_ERROR) {
        PutMsg(STDERR_HANDLE, MSG_10016, Error);
        return 1;
    }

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
    DWORD Error;
    DWORD Address;
    DWORD InterfaceAddress;
    CHAR Option[2];

    Error = WSAStartup(MAKEWORD(1, 1), &WsaData);
    if (Error != 0) {
        PutMsg(STDERR_HANDLE, MSG_10009, "ARP", Error);
        return 1;
    }

    if (argc < 2 || (argv[1][0] != '-' && argv[1][0] != '/') || argv[1][1] == 0 || argv[1][2] != 0) {
        Usage();
    }

    switch (tolower((unsigned char)argv[1][1])) {
    case 'a':
    case 'g':

        //
        // -a [inet_addr] [-N if_addr]
        //

        {
            PDWORD Only = NULL;
            PDWORD OnInterface = NULL;
            INT Argument = 2;

            if (Argument < argc && argv[Argument][0] != '-' && argv[Argument][0] != '/') {
                if (!ParseAddress(argv[Argument], &Address)) {
                    return 1;
                }

                Only = &Address;
                Argument += 1;
            }

            if (Argument < argc) {
                if ((argv[Argument][0] != '-' && argv[Argument][0] != '/') ||
                    toupper((unsigned char)argv[Argument][1]) != 'N' || Argument + 2 != argc) {

                    Usage();
                }

                if (!ParseAddress(argv[Argument + 1], &InterfaceAddress)) {
                    return 1;
                }

                OnInterface = &InterfaceAddress;
            }

            return PrintTable(Only, OnInterface);
        }

    case 'd':
        if (argc < 3 || argc > 4) {
            Usage();
        }

        if (argc == 4 && !ParseAddress(argv[3], &InterfaceAddress)) {
            return 1;
        }

        return DeleteEntries(argv[2], argc == 4 ? &InterfaceAddress : NULL);

    case 's':
        if (argc < 4 || argc > 5) {
            Usage();
        }

        if (argc == 5 && !ParseAddress(argv[4], &InterfaceAddress)) {
            return 1;
        }

        return AddEntry(argv[2], argv[3], argc == 5 ? &InterfaceAddress : NULL);

    case '?':
        Usage();

    default:
        Option[0] = argv[1][1];
        Option[1] = 0;
        PutMsg(STDERR_HANDLE, MSG_10002, "ARP", argv[1]);
        Usage();
    }

    return 0;
}
