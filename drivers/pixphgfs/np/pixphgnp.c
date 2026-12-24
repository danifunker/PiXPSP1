/*++

Module Name:

    pixphgnp.c

Abstract:

    The network provider of the shared-folders drive (drivers\pixphgfs): it
    answers one question, what the drive is connected to. Explorer asks
    that of every drive that is not a local disk, and calls a drive nobody
    answers for a "Disconnected Network Drive"; with this provider the
    drive is "Shared Folders on 'vmware-host'".

    Explorer takes what it shows of such a drive from the list of the
    connections there are, so the provider lists its one: the drive and
    that name. It makes and ends no connections: the drive is the file
    system driver's, there from the start of the system.

--*/

#include <windows.h>
#include <npapi.h>

#define REMOTE_NAME             L"\\\\vmware-host\\Shared Folders"
#define DEVICE_NAME             L"\\Device\\PixpHgfs"
#define PROVIDER_NAME           L"PiXP Shared Folders"

static WCHAR
FindDrive(
    VOID
    )

/*++

Routine Description:

    Finds the letter of the shared-folders drive: the one that leads to the
    driver's device.

Return Value:

    The letter, or 0 if there is no such drive (the machine is not VMware's).

--*/

{
    WCHAR Drive[3];
    WCHAR Target[MAX_PATH];

    Drive[1] = L':';
    Drive[2] = 0;
    for (Drive[0] = L'Z'; Drive[0] >= L'D'; Drive[0] -= 1) {
        if (QueryDosDeviceW(Drive, Target, MAX_PATH) != 0 && lstrcmpiW(Target, DEVICE_NAME) == 0) {
            return Drive[0];
        }
    }

    return 0;
}

DWORD APIENTRY
NPGetCaps(
    DWORD Index
    )
{
    switch (Index) {
    case WNNC_SPEC_VERSION:
        return WNNC_SPEC_VERSION51;

    case WNNC_NET_TYPE:
        return WNNC_NET_RDR2SAMPLE;

    case WNNC_DRIVER_VERSION:
        return 1;

    case WNNC_CONNECTION:
        return WNNC_CON_GETCONNECTIONS;

    case WNNC_ENUMERATION:
        return WNNC_ENUM_LOCAL;

    case WNNC_START:
        return 1;

    default:
        return 0;
    }
}

DWORD APIENTRY
NPGetConnection(
    LPWSTR LocalName,
    LPWSTR RemoteName,
    LPDWORD BufferLength
    )

/*++

Routine Description:

    Says what a drive letter is connected to, if it is the letter of the
    shared-folders drive: the letter that leads to the driver's device.

--*/

{
    WCHAR Drive[3];
    WCHAR Target[MAX_PATH];
    DWORD Needed = sizeof(REMOTE_NAME) / sizeof(WCHAR);

    if (LocalName == NULL || LocalName[0] == 0 || LocalName[1] != L':' || BufferLength == NULL) {
        return WN_BAD_LOCALNAME;
    }

    Drive[0] = LocalName[0];
    Drive[1] = L':';
    Drive[2] = 0;
    if (QueryDosDeviceW(Drive, Target, MAX_PATH) == 0 || lstrcmpiW(Target, DEVICE_NAME) != 0) {
        return WN_NOT_CONNECTED;
    }

    if (*BufferLength < Needed || RemoteName == NULL) {
        *BufferLength = Needed;
        return WN_MORE_DATA;
    }

    lstrcpyW(RemoteName, REMOTE_NAME);
    return WN_SUCCESS;
}

DWORD APIENTRY
NPOpenEnum(
    DWORD Scope,
    DWORD Type,
    DWORD Usage,
    LPNETRESOURCEW NetResource,
    LPHANDLE Enum
    )

/*++

Routine Description:

    Starts a listing: of the connections there are, the only listing this
    provider has. The handle is the count of the entries given so far.

--*/

{
    PDWORD Given;

    if (Scope != RESOURCE_CONNECTED || (Type != RESOURCETYPE_ANY && (Type & RESOURCETYPE_DISK) == 0)) {
        return WN_NOT_SUPPORTED;
    }

    Given = (PDWORD)LocalAlloc(LPTR, sizeof(DWORD));
    if (Given == NULL) {
        return WN_OUT_OF_MEMORY;
    }

    *Enum = (HANDLE)Given;
    return WN_SUCCESS;
}

DWORD APIENTRY
NPEnumResource(
    HANDLE Enum,
    LPDWORD Count,
    LPVOID Buffer,
    LPDWORD BufferSize
    )

/*++

Routine Description:

    Gives the next entries of a listing: the one connection, with its
    strings at the end of the buffer.

--*/

{
    PDWORD Given = (PDWORD)Enum;
    LPNETRESOURCEW Resource = (LPNETRESOURCEW)Buffer;
    DWORD Needed = sizeof(NETRESOURCEW) + 3 * sizeof(WCHAR) + sizeof(REMOTE_NAME) + sizeof(PROVIDER_NAME);
    PWCHAR Strings;
    WCHAR Letter = FindDrive();

    if (Given == NULL || Count == NULL || BufferSize == NULL) {
        return WN_BAD_HANDLE;
    }

    if (*Given != 0 || Letter == 0) {
        return WN_NO_MORE_ENTRIES;
    }

    if (*BufferSize < Needed || Buffer == NULL) {
        *BufferSize = Needed;
        return WN_MORE_DATA;
    }

    Strings = (PWCHAR)((PUCHAR)Buffer + *BufferSize - (Needed - sizeof(NETRESOURCEW)));
    ZeroMemory(Resource, sizeof(NETRESOURCEW));
    Resource->dwScope = RESOURCE_CONNECTED;
    Resource->dwType = RESOURCETYPE_DISK;
    Resource->dwDisplayType = RESOURCEDISPLAYTYPE_SHARE;
    Resource->dwUsage = RESOURCEUSAGE_CONNECTABLE;
    Resource->lpLocalName = Strings;
    Strings[0] = Letter;
    Strings[1] = L':';
    Strings[2] = 0;
    Strings += 3;
    Resource->lpRemoteName = Strings;
    lstrcpyW(Strings, REMOTE_NAME);
    Strings += sizeof(REMOTE_NAME) / sizeof(WCHAR);
    Resource->lpProvider = Strings;
    lstrcpyW(Strings, PROVIDER_NAME);
    *Count = 1;
    *Given = 1;
    return WN_SUCCESS;
}

DWORD APIENTRY
NPCloseEnum(
    HANDLE Enum
    )
{
    if (Enum != NULL) {
        LocalFree((HLOCAL)Enum);
    }

    return WN_SUCCESS;
}
