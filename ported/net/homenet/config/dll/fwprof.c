// fwprof.c: which of the firewall's two profiles is in use (fwcom.h). A file of its own, and C: the list of
// adapters with their DNS suffixes needs the second Winsock header, and the C++ files of the module all start
// with its precompiled header, which has the first.
// PiXP: written for the port.

#include <winsock2.h>
#include <windows.h>
#include <iphlpapi.h>
#include <lm.h>
#include <icftypes.h>
#include <stdlib.h>

// The profile in use. The domain profile is for a computer that is a member of a domain and is on that
// domain's network: the network on which group policy was last applied (the engine of SP2 records its name;
// that of SP1 does not, and a member of a domain then always has the domain profile).
NET_FW_PROFILE_TYPE FwCurrentProfile(void)
{
    LPWSTR name = NULL; NETSETUP_JOIN_STATUS st = NetSetupUnknownStatus;
    WCHAR net[256]; DWORD cb = sizeof(net) - sizeof(WCHAR), type = 0; HKEY k;
    NET_FW_PROFILE_TYPE t = NET_FW_PROFILE_STANDARD;
    ULONG size = 16384, flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST;
    IP_ADAPTER_ADDRESSES *a, *p;

    if (NetGetJoinInformation(NULL, &name, &st) != NERR_Success) return NET_FW_PROFILE_STANDARD;
    if (name != NULL) NetApiBufferFree(name);
    if (st != NetSetupDomainName) return NET_FW_PROFILE_STANDARD;

    net[0] = 0;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Group Policy\\History",
                      0, KEY_READ, &k) == ERROR_SUCCESS) {
        if (RegQueryValueExW(k, L"NetworkName", NULL, &type, (LPBYTE)net, &cb) != ERROR_SUCCESS || type != REG_SZ) net[0] = 0;
        else net[cb / sizeof(WCHAR)] = 0;
        RegCloseKey(k);
    }
    if (net[0] == 0) return NET_FW_PROFILE_DOMAIN;

    a = (IP_ADAPTER_ADDRESSES*)malloc(size);
    if (a != NULL) {
        ULONG e = GetAdaptersAddresses(AF_INET, flags, NULL, a, &size);
        if (e == ERROR_BUFFER_OVERFLOW) {
            free(a); a = (IP_ADAPTER_ADDRESSES*)malloc(size);
            e = a != NULL ? GetAdaptersAddresses(AF_INET, flags, NULL, a, &size) : ERROR_OUTOFMEMORY;
        }
        if (e != ERROR_SUCCESS) { free(a); a = NULL; }
    }
    for (p = a; p != NULL; p = p->Next)
        if (p->OperStatus == IfOperStatusUp && p->DnsSuffix != NULL && lstrcmpiW(p->DnsSuffix, net) == 0) { t = NET_FW_PROFILE_DOMAIN; break; }
    free(a);
    return t;
}
